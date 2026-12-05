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
static int tag_empty = -1, tag_full = 1000;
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
int weight_baseline_reset_finish(const uint8_t uid[7]) { ARG_UNUSED(uid); saved = (struct weight_baseline){0}; return 0; }
int weight_baseline_save(const struct weight_baseline *b) { saved = *b; return 0; }

int nfc_discover(unsigned seen, struct nfc_result *result)
{
	ARG_UNUSED(seen);
	atomic_inc(&reads);
	*result = (struct nfc_result){.selected = true, .formatted = true,
				      .full_g = tag_full, .empty_g = tag_empty, .remaining_g = tag_remaining};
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
	zassert_equal(request->expected_full_g, tag_full);
	if (write_error) {
		return write_error;
	}
	zassert_mem_equal(request->expected_uid,tag_uid,7);
	tag_remaining = request->remaining_g;
	*result = (struct nfc_result){.selected = true, .formatted = true,
		.full_g = tag_full, .empty_g = tag_empty, .remaining_g = tag_remaining};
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
 zassert_true(nfc_observe_weight(true,800)<0);
 zassert_true(atomic_get(&reads)>0); /* First valid load started discovery. */
 struct nfc_binding_status first;
 nfc_get_binding_status(&first); zassert_true(first.mount_id>0);
 nfc_manual_material(first.mount_id,1);
 nfc_get_binding_status(&first); zassert_equal(first.material_code,2);
 int count = atomic_get(&reads);
 zassert_true(count >= 1);
 atomic_set(&tag_present, 1);
 k_msleep(800);
 nfc_get_binding_status(&first);
 zassert_true(first.identified);
 zassert_false(first.bound);
 zassert_false(first.sync_ready);
 zassert_equal(atomic_get(&writes),0);
 int64_t start=k_uptime_get();
 nfc_wait_for_scale();
 zassert_true(k_uptime_get()-start<100); /* Async identity woke the scale. */
 zassert_true(nfc_observe_weight(true,800)<0);
 start=k_uptime_get(); nfc_wait_for_scale(); zassert_true(k_uptime_get()-start<100);
 zassert_equal(nfc_observe_weight(true, 800), 600);
 start=k_uptime_get(); nfc_wait_for_scale(); zassert_true(k_uptime_get()-start>=1990);
 count = atomic_get(&reads);
 k_msleep(300);
 zassert_true(atomic_get(&reads) > count); /* Keep checking presence. */
 zassert_equal(atomic_get(&writes), 0);

 /* Stable changed weight alone must not bypass the periodic timer. */
 stable_weight(775);
 zassert_equal(atomic_get(&writes), 0);
 atomic_set(&tag_present, 0);
 k_msleep(300);
 zassert_equal(nfc_observe_weight(true, 775),575); /* cached UID remains bound */
 k_msleep(100);
 atomic_set(&tag_present, 1);
 k_msleep(300); /* Reentry writes between weight samples, without the periodic delay. */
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
 /* One fresh low reading immediately releases both UID and weight. */
 zassert_true(nfc_observe_weight(true,0)<0);
 nfc_get_binding_status(&status);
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
 /* Changing the same tag to known tare starts direct weighing without a saved remainder. */
 tag_empty=200; tag_remaining=-1;
 stable_weight(900); k_msleep(350);
 zassert_equal(nfc_observe_weight(true,900),700);
 nfc_get_binding_status(&status); zassert_equal(status.tag_remaining_g,700);
 zassert_equal(saved.version,0);
 struct nfc_result sync_result;
 uint8_t wrong_uid[7]={9};
 zassert_equal(nfc_sync_weight(wrong_uid,&sync_result),-ESTALE);
 stable_weight(880);
 zassert_ok(nfc_sync_weight(tag_uid,&sync_result));
 zassert_equal(sync_result.remaining_g,680);

 atomic_set(&tag_present,0); k_msleep(300);
 zassert_equal(nfc_observe_weight(true,880),680);
 zassert_true(nfc_observe_weight(true,180)<0);
 nfc_get_binding_status(&status); zassert_true(status.tare_invalid);
 atomic_set(&tag_present,1); tag_empty=-1;
 stable_weight(850); k_msleep(350);
 zassert_equal(nfc_observe_weight(true,850),680);
 zassert_equal(nfc_observe_weight(true,830),660);
 zassert_equal(nfc_sync_weight(tag_uid,&sync_result),-EAGAIN);
 /* A capacity is needed to encode consumed mass, but not to weigh a spool with a tare. */
 int writes_before = atomic_get(&writes);
 tag_empty=150; tag_full=-1; tag_remaining=-1;
 stable_weight(850); k_msleep(350);
 zassert_equal(nfc_observe_weight(true,850),700);
 zassert_equal(atomic_get(&writes), writes_before);
 tag_full=600;
 stable_weight(850); k_msleep(350);
 zassert_equal(nfc_observe_weight(true,850),700);
 zassert_equal(atomic_get(&writes), writes_before);
 struct nfc_binding_status empty_status;
 zassert_true(nfc_observe_weight(false,0)<0);
 nfc_get_binding_status(&empty_status); zassert_false(empty_status.empty);
 zassert_true(nfc_observe_weight(true,20)<0);
 nfc_get_binding_status(&empty_status);
 zassert_true(empty_status.empty); zassert_false(empty_status.bound);
 zassert_false(empty_status.identified); zassert_false(empty_status.sync_ready);

 /* A late tag cannot bind a pre-contact plateau. Unstable handling has a
  * bounded burst, then resumes normal sampling without publishing grams. */
 atomic_set(&tag_present,0); tag_empty=200; tag_full=1000;
 stable_weight(800);
 atomic_set(&tag_present,1); k_msleep(600);
 nfc_get_binding_status(&status);
 zassert_true(status.identified); zassert_false(status.bound);
 const int moving[] = {830, 860, 890};
 for (size_t i=0; i<ARRAY_SIZE(moving); ++i) {
  start=k_uptime_get(); nfc_wait_for_scale(); zassert_true(k_uptime_get()-start<100);
  zassert_true(nfc_observe_weight(true,moving[i])<0);
 }
 start=k_uptime_get(); nfc_wait_for_scale(); zassert_true(k_uptime_get()-start>=1990);
 zassert_true(nfc_observe_weight(true,890)<0);
 zassert_equal(nfc_observe_weight(true,890),690);
 /* Editing the tare reconciles even a single gram after stabilization. */
 tag_empty=201;
 nfc_observe_weight(true,890); /* Observe the new tare and discard pre-edit stability. */
 stable_weight(890);
 zassert_equal(tag_remaining,689);
 int after_tare=atomic_get(&writes);
 int64_t since_tare=k_uptime_get();
 /* Keep the same UID in the RF field and feed fresh weights across a minute. */
 while (k_uptime_get()-since_tare < 54000) {
  nfc_observe_weight(true,888); k_msleep(1000);
 }
 zassert_equal(atomic_get(&writes),after_tare);
 while (k_uptime_get()-since_tare < 64000) {
  nfc_observe_weight(true,888); k_msleep(1000);
 }
 zassert_equal(tag_remaining,687);
 zassert_equal(atomic_get(&writes),after_tare+1);
}
ZTEST_SUITE(discovery_worker, NULL, NULL, NULL, NULL, NULL);
