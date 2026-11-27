#include "scale_adapter.h"
#include "scale_trigger.h"
#include "service.h"
#include <errno.h>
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
	int anchor = -1, stable = 0;
	int64_t next_write = 0;
	k_timeout_t wait = K_FOREVER;
	struct observation o = {0};
	for (;;) {
		struct observation incoming;
		bool new_weight = k_msgq_get(&samples, &incoming, wait) == 0;
		wait = K_FOREVER;
		enum mount_event event = MOUNT_NONE;
		if (new_weight) {
			o = incoming;
			event = mount_observe(&state, o.valid, o.gross, o.ms);
		}
		struct nfc_result recent;
		int last_error;
		unsigned revision = nfc_last(&recent, &last_error);
		if (event == MOUNT_REMOVED) {
			mounted = (struct nfc_result){0};
			stable = 0;
			atomic_clear(&tare_plus_one);
			nfc_clear_last();
		} else if (event == MOUNT_SCAN) {
			/* A manual read from before mounting belongs to the previous session. */
			seen = revision;
			next_write = o.ms + 300000;
		}
		if (!state.mounted || !state.load_present) {
			stable = 0;
			continue;
		}
		bool found = revision != seen && !last_error && recent.selected;
		seen = revision;
		if (!found && mount_should_scan(&state, k_uptime_get())) {
			int rc = nfc_discover(seen, &recent);
			found = rc == 0;
			if (!found) {
				/* Allow the tag to power down between RF transactions.
				 * Reader faults and contention back off; weight events wake us early. */
				wait = rc == -ENODEV ? K_MSEC(8) : K_MSEC(250);
			}
		}
		if (found) {
			mounted = recent;
			state.identified = true;
			atomic_set(&tare_plus_one, recent.formatted && recent.empty_g >= 0
							   ? recent.empty_g + 1
							   : 0);
		}
		if (!new_weight) {
			continue;
		}
		if (o.gross < 80 || !mounted.formatted || mounted.full_g < 0 || mounted.empty_g < 0) {
			stable = 0;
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
