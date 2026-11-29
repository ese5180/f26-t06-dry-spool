#include "scale_adapter.h"
#include "weight_transaction.h"
#include "scale_trigger.h"
#include "service.h"
#include "weight_baseline.h"
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <stdlib.h>
#include <string.h>

LOG_MODULE_REGISTER(dryspool_nfc_weight, LOG_LEVEL_INF);
#define WRITE_INTERVAL_MS 300000
#define MAX_AGE_MS 6000
#define PRESENT_POLL_MS 100
#define REENTRY_CHANGE_G 3

struct observation { int gross; bool valid; int64_t ms; };
K_MSGQ_DEFINE(samples, sizeof(struct observation), 4, 4);
static struct k_spinlock published_lock;
static struct weight_baseline published;
static int64_t published_ms;
static bool published_valid;
static unsigned published_generation;

static void publish_baseline(const struct weight_baseline *b, int64_t ms)
{
	k_spinlock_key_t key = k_spin_lock(&published_lock);
	published_valid = b != NULL;
	published_generation = nfc_weight_generation();
	if (b) {
		published = *b;
		published_ms = ms;
	}
	k_spin_unlock(&published_lock, key);
}

int nfc_observe_weight(bool valid, int gross_g)
{
	struct observation o = {gross_g, valid, k_uptime_get()};
	if (k_msgq_put(&samples, &o, K_NO_WAIT)) {
		k_msgq_purge(&samples);
		k_msgq_put(&samples, &o, K_NO_WAIT);
	}
	struct profile p;
	if (!valid || gross_g <= 20 || !profile_get(&p)) {
		return -1;
	}
	k_spinlock_key_t key = k_spin_lock(&published_lock);
	int result = published_valid && published_generation == nfc_weight_generation() && o.ms - published_ms <= MAX_AGE_MS &&
		!memcmp(p.channel, published.calibration, sizeof(p.channel))
		? weight_baseline_remaining(&published, gross_g) : -1;
	k_spin_unlock(&published_lock, key);
	return result;
}

static void scale_nfc_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	struct mount_state state = {0};
	struct nfc_result mounted = {0};
	struct weight_baseline baseline = {0};
	bool loaded = false, have_tag = false, bound = false;
	bool encounter_pending = false;
	unsigned seen = 0, reset_generation = 0;
	int anchor = 0, stable = 0;
	int64_t next_write = 0, next_bind = 0, last_weight = 0, next_probe = 0;
	int64_t retry_after = 0, reset_after = -1;
	k_timeout_t wait = K_FOREVER;
	struct observation o = {0};
	for (;;) {
		struct observation incoming;
		bool new_weight = k_msgq_get(&samples, &incoming, wait) == 0;
		nfc_weight_lock();
		if (reset_generation != nfc_weight_generation()) {
			reset_generation = nfc_weight_generation();
			reset_after = nfc_weight_reset_ms();
			have_tag = bound = loaded = false;
			stable = 0;
			next_bind = 0;
			publish_baseline(NULL, 0);
		}
		wait = K_FOREVER;
		if (new_weight && incoming.ms <= reset_after) goto cycle_done;
		enum mount_event event = MOUNT_NONE;
		if (new_weight) {
			o = incoming;
			event = mount_observe(&state, o.valid, o.gross, o.ms);
			if (!o.valid || o.gross < 80 || o.gross > 5000 ||
			    o.ms - last_weight > MAX_AGE_MS) {
				stable = 0;
			}
			if (o.valid && o.gross >= 80 && o.gross <= 5000) {
				if (!stable || abs(o.gross - anchor) > 3) {
					anchor = o.gross;
					stable = 1;
				} else if (stable < 3) {
					stable++;
				}
			}
			last_weight = o.ms;
		}
		struct nfc_result recent;
		int last_error;
		unsigned revision = nfc_last(&recent, &last_error);
		if (event == MOUNT_REMOVED || event == MOUNT_SCAN) {
			have_tag = bound = false;
			encounter_pending = false;
			next_probe = 0;
			publish_baseline(NULL, 0);
			seen = revision;
			next_bind = 0;
			next_write = o.ms + WRITE_INTERVAL_MS;
			if (event == MOUNT_REMOVED) {
				mounted = (struct nfc_result){0};
				stable = 0;
				nfc_clear_last();
			}
		}
		if (!state.mounted || !state.load_present ||
		    k_uptime_get() - o.ms > MAX_AGE_MS) {
			publish_baseline(NULL, 0);
			goto cycle_done;
		}
		wait = K_MSEC(PRESENT_POLL_MS);
		bool found = revision != seen && !last_error && recent.selected;
		if (revision != seen && last_error) {
			have_tag = bound = state.identified = false;
			next_bind = 0;
			publish_baseline(NULL, 0);
		}
		seen = revision;
		if (!found && (mount_should_scan(&state, k_uptime_get()) ||
		    k_uptime_get() >= next_probe)) {
			int rc = nfc_discover(seen, &recent);
			found = rc == 0;
			next_probe = k_uptime_get() + PRESENT_POLL_MS;
			if (!found) {
				if (have_tag && rc != -EBUSY) {
					LOG_INF("NFC contact lost (%d); waiting for return", rc);
					have_tag = bound = state.identified = false;
					next_bind = 0;
					publish_baseline(NULL, 0);
				}
				wait = rc == -ENODEV ? K_MSEC(8) : K_MSEC(250);
			}
		}
		if (found) {
			if (!have_tag || memcmp(mounted.uid, recent.uid, 7)) {
				loaded = false;
				encounter_pending = true;
				LOG_INF("NFC contact acquired; stable weight update pending");
			}
			if (have_tag && (memcmp(mounted.uid, recent.uid, 7) ||
			    mounted.remaining_g != recent.remaining_g || mounted.full_g != recent.full_g)) {
				stable = 0;
				bound = false;
				next_write = k_uptime_get() + WRITE_INTERVAL_MS;
			}
			mounted = recent;
			have_tag = state.identified = true;
		}
		struct profile p;
		if (!have_tag || !mounted.formatted || mounted.remaining_g < 0 ||
		    mounted.full_g < mounted.remaining_g || !profile_get(&p)) {
			publish_baseline(NULL, 0);
			goto cycle_done;
		}
		if (bound && memcmp(p.channel, baseline.calibration, sizeof(p.channel))) {
			bound = false;
			stable = 0;
		}
		if (!bound) {
			publish_baseline(NULL, 0);
			if (stable < 3 || k_uptime_get() < next_bind) {
				goto cycle_done;
			}
			next_bind = k_uptime_get() + 5000;
			if (!loaded) {
				int rc = weight_baseline_load(mounted.uid, &baseline);
				if (rc && rc != -ENOENT && rc != -EBADMSG) {
					LOG_WRN("Baseline load failed (%d); no tag write", rc);
					goto cycle_done;
				}
				loaded = true;
				if (rc) {
					memset(&baseline, 0, sizeof(baseline));
				}
			}
			bool reuse = weight_baseline_matches(&baseline, mounted.uid,
				mounted.remaining_g, mounted.full_g, &p);
			struct weight_baseline next = baseline;
			int rc = 0;
			if (!reuse) {
				rc = weight_baseline_create(&next, mounted.uid, o.gross,
					mounted.remaining_g, mounted.full_g, &p);
			} else {
				/* Reconcile either side of an interrupted verified tag write. */
				next.confirmed_g = mounted.remaining_g;
				next.pending_g = -1;
			}
			if (!rc && (!reuse || memcmp(&next, &baseline, sizeof(next)))) {
				rc = weight_baseline_save(&next);
			}
			if (rc) {
				LOG_WRN("Baseline unavailable (%d); check initial tag mass/storage", rc);
				goto cycle_done;
			}
			baseline = next;
			bound = true;
			LOG_INF("Baseline %s: gross=%d g initial remaining=%d g; fixed weight delta",
				reuse ? "restored" : "saved", baseline.gross_g, baseline.remaining_g);
		}
		int remaining = weight_baseline_remaining(&baseline, o.gross);
		if (remaining < 0) {
			publish_baseline(NULL, 0);
			goto cycle_done;
		}
		publish_baseline(&baseline, o.ms);
		bool encounter_update = encounter_pending &&
			abs(remaining - baseline.confirmed_g) >= REENTRY_CHANGE_G;
		if (stable >= 3 && !encounter_update) {
			encounter_pending = false;
		}
		if (k_uptime_get() < retry_after || stable < 3 || (!encounter_update &&
		    (!new_weight || o.ms < next_write ||
		     abs(remaining - baseline.confirmed_g) < 10))) {
			goto cycle_done;
		}
		/* Persist intent before touching the tag, so a restart can recognize
		 * either the old value or the successfully written pending value. */
		struct weight_baseline next = baseline;
		next.pending_g = remaining;
		next_write = o.ms + WRITE_INTERVAL_MS;
		int rc = weight_baseline_save(&next);
		if (rc) {
			LOG_WRN("Baseline intent save failed (%d); tag unchanged", rc);
			goto cycle_done;
		}
		baseline = next;
		retry_after = k_uptime_get() + 1000;
		struct nfc_request write = {.action = NFC_REMAINING, .expected_uid = baseline.uid,
			.remaining_g = remaining, .expected_remaining_g = baseline.confirmed_g,
			.expected_full_g = baseline.full_g};
		struct nfc_result result;
		rc = nfc_execute(&write, &result);
		if (!rc) {
			next.confirmed_g = result.remaining_g;
			next.pending_g = -1;
			rc = weight_baseline_save(&next);
			if (!rc) {
				baseline = next;
				mounted = result;
				encounter_pending = false;
				LOG_INF("NFC remaining verified: %d g", result.remaining_g);
			}
		}
		if (rc) {
			LOG_WRN("NFC remaining update failed (%d); rediscover before retry", rc);
			have_tag = bound = state.identified = false;
			next_bind = 0;
			publish_baseline(NULL, 0);
		}
cycle_done:
		nfc_weight_unlock();
	}
}
K_THREAD_DEFINE(nfc_scale_thread, 4096, scale_nfc_worker, NULL, NULL, NULL, 8, 0, 0);
