#include "scale_adapter.h"
#include "scale_trigger.h"
#include "service.h"
#include <zephyr/kernel.h>
#include <stdlib.h>
#include <string.h>

struct observation {
	int gross;
	bool valid;
	int64_t ms;
};
K_MSGQ_DEFINE(samples, sizeof(struct observation), 4, 4);
static atomic_t tare_plus_one;
int nfc_observe_weight(bool valid, int gross_g)
{
	struct observation o = {gross_g, valid, k_uptime_get()};
	if (k_msgq_put(&samples, &o, K_NO_WAIT)) {
		k_msgq_purge(&samples);
		k_msgq_put(&samples, &o, K_NO_WAIT);
	}
	int tare = atomic_get(&tare_plus_one) - 1;
	return valid && tare >= 0 && gross_g >= tare ? gross_g - tare : -1;
}

static void scale_nfc_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	struct mount_state state = {0};
	struct nfc_result mounted = {0};
	unsigned seen = 0;
	int attempts = 0, anchor = -1, stable = 0;
	int64_t next_scan = 0, next_write = 0;
	for (;;) {
		struct observation o;
		k_msgq_get(&samples, &o, K_FOREVER);
		enum mount_event event = mount_observe(&state, o.valid, o.gross, o.ms);
		if (event == MOUNT_REMOVED) {
			mounted = (struct nfc_result){0};
			attempts = 0;
			stable = 0;
			atomic_clear(&tare_plus_one);
			nfc_clear_last();
		} else if (event == MOUNT_SCAN) {
			attempts = 3;
			next_scan = o.ms;
			next_write = o.ms + 300000;
		}
		if (!o.valid || !state.mounted || o.gross < 80) {
			stable = 0;
			continue;
		}
		if (attempts && o.ms >= next_scan) {
			struct nfc_request scan = {.action = NFC_SCAN};
			if (!nfc_execute(&scan, &mounted)) {
				attempts = 0;
				if (mounted.formatted && mounted.empty_g >= 0) {
					atomic_set(&tare_plus_one, mounted.empty_g + 1);
				}
			} else {
				attempts--;
				next_scan = o.ms + 6000;
			}
		}
		/* Reuse a successful shell/web scan or edit on the mounted spool.
		 * A later manual read can also identify a spool after our bounded retries. */
		struct nfc_result recent;
		int last_error;
		unsigned revision = nfc_last(&recent, &last_error);
		if (revision != seen && !last_error && recent.selected) {
			mounted = recent;
			attempts = 0;
			atomic_set(&tare_plus_one, recent.formatted && recent.empty_g >= 0
							   ? recent.empty_g + 1
							   : 0);
		}
		seen = revision;
		if (!mounted.formatted || mounted.full_g < 0 || mounted.empty_g < 0) {
			continue;
		}
		if (!stable || abs(o.gross - anchor) > 3) {
			anchor = o.gross;
			stable = 1;
			continue;
		}
		if (stable < 3) {
			stable++;
		}
		int remaining = o.gross - mounted.empty_g;
		if (stable < 3 || o.ms < next_write || remaining < 0 ||
		    remaining > mounted.full_g ||
		    (mounted.remaining_g >= 0 && abs(remaining - mounted.remaining_g) < 10)) {
			continue;
		}
		struct nfc_request write = {
			.action = NFC_GROSS, .expected_uid = mounted.uid, .gross_g = o.gross};
		struct nfc_result result;
		next_write = o.ms + 300000;
		if (!nfc_execute(&write, &result)) {
			mounted = result;
			atomic_set(&tare_plus_one, result.empty_g + 1);
		} else {
			atomic_clear(&tare_plus_one);
		}
	}
}
K_THREAD_DEFINE(nfc_scale_thread, 4096, scale_nfc_worker, NULL, NULL, NULL, 8, 0, 0);
