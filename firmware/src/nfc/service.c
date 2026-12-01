#include "service.h"
#include "weight_transaction.h"
#include "weight_baseline.h"
#include "tag_memory.h"
#include <errno.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(dryspool_nfc_quiet, LOG_LEVEL_INF);
static unsigned completed_scans;
static int64_t quiet_started;
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/printk.h>

int nfc_radio_init(void);
int nfc_radio_quiet(void);
static bool radio_ready;
K_MUTEX_DEFINE(reader_mutex);
K_MUTEX_DEFINE(state_mutex);
static struct nfc_result last_result;
static int last_error;
static unsigned generation;

static void publish(const struct nfc_result *out, int rc)
{
	k_mutex_lock(&state_mutex, K_FOREVER);
	/* Repeated empty polls have the same reported shadow. Explicit commands
	 * still receive their own request acknowledgement in nfc_shadow_report. */
	if (!rc || rc != last_error || out->selected != last_result.selected ||
	    (out->selected && memcmp(out->uid, last_result.uid, sizeof(out->uid)))) {
		last_result = *out;
		last_error = rc;
		generation++;
	}
	k_mutex_unlock(&state_mutex);
}

unsigned nfc_last(struct nfc_result *out, int *error)
{
	k_mutex_lock(&state_mutex, K_FOREVER);
	*out = last_result;
	*error = last_error;
	unsigned revision = generation;
	k_mutex_unlock(&state_mutex);
	return revision;
}

void nfc_clear_last(void)
{
	publish(&(struct nfc_result){0}, -ENODEV);
}

static uint8_t original[T2_CAPACITY], updated[T2_CAPACITY];

int nfc_parse_uid(const char *s, uint8_t uid[7])
{
	return s && strlen(s) == 14 && hex2bin(s, 14, uid, 7) == 7 ? 0 : -EINVAL;
}

static int number_or_absent(struct tag_slice map, unsigned key)
{
	double value;
	return !spool_tag_number(map, key, &value) && value >= 0 && value <= 65535
		       ? (int)(value + 0.5)
		       : -1;
}

static void read_text(struct tag_slice map, unsigned key, char *out, size_t size)
{
	struct tag_slice text;
	if (!spool_tag_bytes(map, key, true, &text) && text.size < size) {
		for (size_t i = 0; i < text.size; ++i) {
			if (text.data[i] < 0x20 || text.data[i] == 0x7f) {
				return;
			}
		}
		memcpy(out, text.data, text.size);
		out[text.size] = 0;
	}
}

static void describe(struct spool_tag *tag, struct nfc_result *r)
{
	r->formatted = true;
	r->type = number_or_absent(tag->main, SPOOL_TYPE);
	r->nominal_g = r->tare_g = -1;
	(void)spool_tag_number(tag->main, SPOOL_NOMINAL, &r->nominal_g);
	(void)spool_tag_number(tag->main, SPOOL_EMPTY, &r->tare_g);
	r->empty_g = number_or_absent(tag->main, SPOOL_EMPTY);
	r->full_g = number_or_absent(tag->main, SPOOL_FULL);
	if (r->full_g < 0) {
		r->full_g = number_or_absent(tag->main, SPOOL_NOMINAL);
	}
	double remaining;
	r->remaining_g = -1;
	if (!spool_get_remaining(tag, &remaining) && remaining <= 65535) {
		r->remaining_g = (int)(remaining + 0.5);
	}
	read_text(tag->main, SPOOL_NAME, r->name, sizeof(r->name));
	read_text(tag->main, SPOOL_BRAND, r->brand, sizeof(r->brand));
	struct tag_slice color;
	if (!spool_tag_bytes(tag->main, SPOOL_COLOR, false, &color) &&
	    (color.size == 3 || color.size == 4)) {
		r->color[0] = '#';
		bin2hex(color.data, color.size, r->color + 1, sizeof(r->color) - 1);
	}
	double diameter;
	if (!spool_tag_number(tag->main, SPOOL_DIAMETER, &diameter) && diameter > 0 &&
	    diameter <= 100) {
		r->diameter = diameter;
	}
	r->nozzle_min = number_or_absent(tag->main, SPOOL_NOZZLE_MIN);
	r->nozzle_max = number_or_absent(tag->main, SPOOL_NOZZLE_MAX);
	r->bed_min = number_or_absent(tag->main, SPOOL_BED_MIN);
	r->bed_max = number_or_absent(tag->main, SPOOL_BED_MAX);
}

static int run(const struct nfc_request *req, struct nfc_result *out)
{
	struct ntag215 tag;
	int rc = ntag215_select(&tag);
	if (rc) {
		return rc;
	}
	out->selected = true;
	memcpy(out->uid, tag.uid, 7);
	if (req->action != NFC_SCAN &&
	    (!req->expected_uid || memcmp(req->expected_uid, tag.uid, 7))) {
		return -ESTALE;
	}
	rc = tag_read_image(&tag, original);
	if (rc) {
		return rc;
	}
	memcpy(updated, original, sizeof(updated));
	struct spool_tag model;
	rc = spool_tag_open(updated, sizeof(updated), &model);
	if (rc && (req->action == NFC_INITIALIZE || req->action == NFC_PROVISION || req->action == NFC_SCAN)) {
		struct tag_record record;
		int blank = type2_format(updated, sizeof(updated), &record);
		if (blank) {
			return rc;
		}
		out->blank = true;
		if (req->action == NFC_SCAN) {
			return 0;
		}
		rc = spool_tag_open(updated, sizeof(updated), &model);
	}
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
	if (rc && req->action == NFC_REPLACE) {
		struct weight_baseline pending;
		if (weight_baseline_load(tag.uid, &pending) == -EINPROGRESS) rc = 0;
	}
#endif
	if (rc) {
		return rc;
	}
	/* Never reset an existing spool, even if a stale cloud request says blank. */
	if (req->action == NFC_PROVISION && !out->blank) {
		return -ESTALE;
	}
	if (req->action == NFC_REPLACE) {
#ifndef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
		return -ENOTSUP;
#else
		/* Only replace a recognized spool record; never format unrelated data. */
		memset(updated, 0, sizeof(updated));
		struct tag_record fresh;
		rc = type2_format(updated, sizeof(updated), &fresh);
		if (!rc) rc = spool_tag_open(updated, sizeof(updated), &model);
		if (rc) return rc;
#endif
	}
	int old_tare = req->action == NFC_EDIT ? number_or_absent(model.main, SPOOL_EMPTY) : -1;
	switch (req->action) {
	case NFC_INITIALIZE:
	case NFC_SCAN:
		break;
	case NFC_REPLACE:
	case NFC_PROVISION:
	case NFC_EDIT:
		if (!req->count || !req->edits) {
			return -EINVAL;
		}
		for (size_t i = 0; i < req->count && !rc; ++i) {
			const struct nfc_edit *e = &req->edits[i];
			if (e->clear_empty) {
				rc = req->action == NFC_EDIT && e->key == SPOOL_EMPTY ? spool_clear_empty(&model) : -EINVAL;
				continue;
			}
			rc = e->bytes ? spool_set_bytes(&model, e->key, e->bytes, e->length)
				      : spool_set_number(&model, e->key, e->number);
		}
		if (!rc) {
			rc = spool_validate_temperatures(&model);
		}
		if (!rc && (req->action == NFC_PROVISION || req->action == NFC_REPLACE)) {
			rc = req->remaining_g >= (req->action == NFC_REPLACE ? 0 : 1) && req->remaining_g <= 5000
				? spool_set_remaining_value(&model, req->remaining_g) : -ERANGE;
		}
		break;
	case NFC_REMAINING:
		/* Reject external edits; a previously completed identical write is
		 * safe to retry after an interrupted local confirmation save. */
		describe(&model, out);
		if ((req->check_tare && out->empty_g != req->expected_empty_g) ||
		    out->full_g != req->expected_full_g ||
		    (out->remaining_g != req->expected_remaining_g &&
		     out->remaining_g != req->remaining_g)) {
			return -ESTALE;
		}
		rc = spool_set_remaining_value(&model, req->remaining_g);
		break;
	default:
		return -EINVAL;
	}
	if (rc) {
		return rc;
	}
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
	if (req->action == NFC_REPLACE) {
		rc = tag_check_writable(req->expected_uid);
		if (rc) return rc;
		rc = weight_baseline_reset_begin(req->expected_uid);
		if (rc) return rc;
		nfc_weight_invalidated();
	}
#endif
	if (req->action != NFC_SCAN) {
		rc = tag_commit_image(&tag, req->expected_uid, original, updated, &model.record);
		if (rc) {
			return rc;
		}
	}
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
	if (req->action == NFC_REPLACE) {
		rc = weight_baseline_reset_finish(req->expected_uid);
		if (rc) return rc;
	}
#endif
	out->blank = false;
	describe(&model, out);
	if (req->action == NFC_EDIT && old_tare != out->empty_g) nfc_weight_invalidated();
	return 0;
}

static int execute_locked(const struct nfc_request *request, struct nfc_result *out)
{
	*out = (struct nfc_result){.type = -1, .remaining_g = -1, .full_g = -1, .empty_g = -1};
	radio_ready = true;
	int rc = nfc_radio_init();
	if (!rc) {
		radio_ready = true;
		rc = run(request, out);
		ntag215_close();
	}
	if (request->action == NFC_SCAN) completed_scans++;
	publish(out, rc);
	return rc;
}

int nfc_quiet_begin(void)
{
 if (nfc_weight_lock_timeout(2000)) return -EBUSY;
 if (k_mutex_lock(&reader_mutex, K_MSEC(2000))) {
  nfc_weight_unlock();
  return -EBUSY;
 }
 int rc = radio_ready ? nfc_radio_quiet() : 0;
 if (rc) {
  k_mutex_unlock(&reader_mutex);
  nfc_weight_unlock();
  return rc;
 }
 quiet_started = k_uptime_get();
 LOG_INF("NFC quiet begin: RF off; completed scans=%u", completed_scans);
 return 0;
}
void nfc_quiet_end(void)
{
 LOG_INF("NFC quiet end: duration=%lld ms", (long long)(k_uptime_get()-quiet_started));
 k_mutex_unlock(&reader_mutex);
 nfc_weight_unlock();
}

int nfc_execute(const struct nfc_request *request, struct nfc_result *out)
{
	bool weight_edit = request->action == NFC_REPLACE || request->action == NFC_EDIT;
	if (weight_edit) nfc_weight_lock();
	if (k_mutex_lock(&reader_mutex, K_MSEC(300))) {
		if (weight_edit) nfc_weight_unlock();
		*out = (struct nfc_result){.type = -1, .remaining_g = -1, .full_g = -1, .empty_g = -1};
		return -EBUSY;
	}
	int rc = execute_locked(request, out);
	k_mutex_unlock(&reader_mutex);
	if (weight_edit) nfc_weight_unlock();
	return rc;
}

int nfc_discover(unsigned seen, struct nfc_result *out)
{
	if (k_mutex_lock(&reader_mutex, K_NO_WAIT)) {
		return -EBUSY;
	}
	int rc;
	unsigned revision = nfc_last(out, &rc);
	if (revision == seen || rc || !out->selected) {
		const struct nfc_request scan = {.action = NFC_SCAN};
		rc = execute_locked(&scan, out);
	}
	k_mutex_unlock(&reader_mutex);
	return rc;
}
