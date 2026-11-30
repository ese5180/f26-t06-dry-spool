#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>
#include "scale_adapter.h"
#include "service.h"
#include "weight_baseline.h"
#include "weight_transaction.h"

/* Drive the real worker and its queue with a reader that can acquire a tag
 * between scale observations. No RF timing or power is simulated. */
static atomic_t reads, writes, tag_present;
static int tag_remaining = 600, write_error;
static uint8_t tag_uid[7];
static struct weight_baseline saved;
uint32_t profile_get(struct profile *p)
{
	*p = (struct profile){.channel = {{.span = 100, .reference_g = 100, .tared = 1},
		{.span = 100, .reference_g = 100, .tared = 1}}};
	return 1;
}
int weight_baseline_load(const uint8_t uid[7], struct weight_baseline *b)
{
	ARG_UNUSED(uid);
	*b = saved;
	return saved.version ? 0 : -ENOENT;
}
int weight_baseline_save(const struct weight_baseline *b) { saved = *b; return 0; }

int nfc_discover(unsigned seen, struct nfc_result *result)
{
	ARG_UNUSED(seen);
	atomic_inc(&reads);
	*result = (struct nfc_result){.selected = true, .formatted = true,
				      .full_g = 1000, .empty_g = -1, .remaining_g = tag_remaining};
	memcpy(result->uid,tag_uid,7);
	return atomic_get(&tag_present) ? 0 : -ENODEV;
}

unsigned nfc_last(struct nfc_result *result, int *error)
{
	*result = (struct nfc_result){0};
	*error = -ENODEV;
	return 0;
}

void nfc_clear_last(void) {}

int nfc_execute(const struct nfc_request *request, struct nfc_result *result)
{
	if (request->action == NFC_SCAN) return nfc_discover(0, result);
	atomic_inc(&writes);
	zassert_equal(request->action, NFC_REMAINING);
	zassert_equal(request->expected_remaining_g, tag_remaining);
	zassert_equal(request->expected_full_g, 1000);
	if (write_error) {
		return write_error;
	}
	zassert_mem_equal(request->expected_uid,tag_uid,7);
	tag_remaining = request->remaining_g;
	*result = (struct nfc_result){.selected = true, .formatted = true,
		.full_g = 1000, .empty_g = -1, .remaining_g = tag_remaining};
	memcpy(result->uid,tag_uid,7);
	return 0;
}

static void stable_weight(int grams)
{
	for (int i = 0; i < 3; ++i) {
		nfc_observe_weight(true, grams);
		k_msleep(1050);
	}
}

ZTEST(discovery_worker, test_rotating_tag_between_weight_samples)
{
 stable_weight(800);
 int count = atomic_get(&reads);
 zassert_true(count > 1);
 atomic_set(&tag_present, 1);
 k_msleep(300);
 zassert_equal(nfc_observe_weight(true, 800), 600);
 count = atomic_get(&reads);
 k_msleep(300);
 zassert_true(atomic_get(&reads) > count); /* Keep checking presence. */
 zassert_equal(atomic_get(&writes), 0);

 /* Stable changed weight alone must not bypass the five-minute timer. */
 stable_weight(775);
 zassert_equal(atomic_get(&writes), 0);
 atomic_set(&tag_present, 0);
 k_msleep(300);
 zassert_equal(nfc_observe_weight(true, 775),575); /* cached UID remains bound */
 k_msleep(100);
 atomic_set(&tag_present, 1);
 k_msleep(300); /* Reentry writes between weight samples, without five minutes. */
 zassert_equal(tag_remaining, 575);
 zassert_equal(saved.gross_g, 800);
 zassert_equal(saved.remaining_g, 600);
 zassert_equal(saved.confirmed_g, 575);
 zassert_equal(saved.pending_g, -1);
 int written = atomic_get(&writes);
 stable_weight(775);
 zassert_equal(atomic_get(&writes), written);

 /* No write for a 1 g fluctuation on another rotation. */
 atomic_set(&tag_present, 0);
 stable_weight(774);
 atomic_set(&tag_present, 1);
 k_msleep(300);
 zassert_equal(atomic_get(&writes), written);

 /* Invalid data cannot be written on return. */
 atomic_set(&tag_present, 0);
 k_msleep(300);
 zassert_true(nfc_observe_weight(false, 750) < 0);
 k_msleep(100);
 atomic_set(&tag_present, 1);
 k_msleep(300);
 zassert_equal(atomic_get(&writes), written);
 write_error = -EIO;
 stable_weight(750);
 zassert_equal(tag_remaining, 575);
 write_error = 0;
 stable_weight(750);
 zassert_equal(tag_remaining, 550);
 zassert_equal(saved.gross_g, 800);
 zassert_equal(saved.remaining_g, 600);
 /* Reset must discard RAM state as well as the selected persisted baseline,
  * even when the same UID and nominal capacity remain mounted. */
 nfc_weight_lock();
 memset(&saved,0,sizeof(saved));tag_remaining=1000;nfc_weight_invalidated();
 nfc_weight_unlock();
 zassert_true(nfc_observe_weight(true,1200)<0);
 k_msleep(10); /* Baseline must use observations after the reset. */
 stable_weight(1200);
 zassert_equal(nfc_observe_weight(true,1200),1000);
 zassert_equal(saved.gross_g,1200);zassert_equal(saved.remaining_g,1000);
 /* Tag absence must not freeze live consumption or cause tag writes. */
 atomic_set(&tag_present,0); k_msleep(300); int before_writes=atomic_get(&writes);
 zassert_equal(nfc_observe_weight(true,1197),997);
 zassert_equal(atomic_get(&writes),before_writes);
 struct nfc_binding_status status; nfc_get_binding_status(&status);
 zassert_true(status.bound); zassert_false(status.present);
 /* Empty candidates stop live weight immediately, but unbind only after confirmation. */
 zassert_true(nfc_observe_weight(true,0)<0);
 nfc_get_binding_status(&status); zassert_true(status.bound);
 stable_weight(0); nfc_get_binding_status(&status);
 zassert_false(status.bound); zassert_true(status.empty);
 stable_weight(1197); zassert_true(nfc_observe_weight(true,1197)<0);
 atomic_set(&tag_present,1); k_msleep(350); stable_weight(1197);
 zassert_equal(nfc_observe_weight(true,1197),997);
 /* First different UID blocks the old baseline, then confirms new identity. */
 tag_uid[0]=4; tag_remaining=700;
 zassert_true(nfc_observe_weight(true,1197)<0);
 k_msleep(350); stable_weight(1197);
 nfc_get_binding_status(&status); zassert_true(status.bound); zassert_equal(status.uid[0],4);
 zassert_equal(nfc_observe_weight(true,1197),700);
 /* Explicit change keeps settings, and cannot instantly rebind the same tag. */
 struct weight_baseline keep=saved;
 nfc_begin_spool_change(); k_msleep(350);
 zassert_true(nfc_observe_weight(true,1197)<0);
 nfc_get_binding_status(&status); zassert_false(status.bound); zassert_true(status.changing);
 zassert_mem_equal(&keep,&saved,sizeof(keep));
 k_msleep(1050); stable_weight(0);
 nfc_get_binding_status(&status); zassert_true(status.empty); zassert_false(status.changing);
 stable_weight(1197); k_msleep(350);
 zassert_equal(nfc_observe_weight(true,1197),700);

}
ZTEST_SUITE(discovery_worker, NULL, NULL, NULL, NULL, NULL);
