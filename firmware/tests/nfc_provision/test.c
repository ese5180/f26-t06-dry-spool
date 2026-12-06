#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include "service.h"
#include "weight_baseline.h"
#include "tag_memory.h"

static uint8_t card[T2_CAPACITY];
static const uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6};
static unsigned commits;
static int commit_error, reset_pending, reset_count, writable_error;
int tag_check_writable(const uint8_t id[7])
{
	ARG_UNUSED(id);
	return writable_error;
}
static uint8_t reset_uid[7];
int weight_baseline_load(const uint8_t id[7], struct weight_baseline *b)
{
	ARG_UNUSED(b);
	return reset_pending && !memcmp(id, reset_uid, 7) ? -EINPROGRESS : -ENOENT;
}
int weight_baseline_reset_begin(const uint8_t id[7])
{
	memcpy(reset_uid, id, 7);
	reset_pending = 1;
	reset_count++;
	return 0;
}
int weight_baseline_reset_finish(const uint8_t id[7])
{
	zassert_mem_equal(id, reset_uid, 7);
	reset_pending = 0;
	return 0;
}
int nfc_radio_init(void) { return 0; }
static int quiet_error;
int nfc_radio_quiet(void) { return quiet_error; }
int ntag215_select(struct ntag215 *tag)
{
	memcpy(tag->uid, uid, 7);
	return 0;
}
void ntag215_close(void) {}
int tag_read_image(const struct ntag215 *tag, uint8_t image[T2_CAPACITY])
{
	ARG_UNUSED(tag);
	memcpy(image, card, sizeof(card));
	return 0;
}
int tag_commit_image(const struct ntag215 *tag, const uint8_t expected[7],
		     const uint8_t before[T2_CAPACITY], const uint8_t after[T2_CAPACITY],
		     const struct tag_record *record)
{
	ARG_UNUSED(tag);
	ARG_UNUSED(record);
	zassert_mem_equal(expected, uid, 7);
	zassert_mem_equal(before, card, sizeof(card));
	commits++;
	if (commit_error)
		return commit_error;
	memcpy(card, after, sizeof(card));
	return 0;
}
static const uint8_t color[] = {0x12, 0x34, 0x56};
static const struct nfc_edit edits[] = {{.key = SPOOL_TYPE, .number = 0},
					{.key = SPOOL_NAME, .bytes = "New PLA", .length = 7},
					{.key = SPOOL_COLOR, .bytes = color, .length = 3},
					{.key = SPOOL_NOMINAL, .number = 1000}};
static struct nfc_request request(void)
{
	return (struct nfc_request){.action = NFC_PROVISION,
				    .expected_uid = uid,
				    .edits = edits,
				    .count = ARRAY_SIZE(edits),
				    .remaining_g = 1000};
}
static void reset(void *unused)
{
	ARG_UNUSED(unused);
	memset(card, 0, sizeof(card));
	commits = 0;
	commit_error = 0;
	reset_pending = reset_count = writable_error = 0;
}
ZTEST(provision, test_new_spool_metadata_and_weight_share_one_commit)
{
	struct nfc_request q = request();
	struct nfc_result r;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(commits, 1);
	zassert_true(r.formatted);
	zassert_false(r.blank);
	zassert_equal(r.remaining_g, 1000);
	zassert_equal(r.full_g, 1000);
	zassert_equal(r.empty_g, -1);
	zassert_equal(r.type, 0);
	zassert_equal(strcmp(r.name, "New PLA"), 0);
	q.action = NFC_SCAN;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(r.remaining_g, 1000);
	zassert_equal(commits, 1);
	/* Even a duplicate or delayed setup request must not reset existing data. */
	q.action = NFC_PROVISION;
	q.remaining_g = 900;
	zassert_equal(nfc_execute(&q, &r), -ESTALE);
	zassert_equal(commits, 1);
	q.action = NFC_SCAN;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(r.remaining_g, 1000);
}
ZTEST(provision, test_tare_edit_guards_automatic_writes_and_preserves_tag_mass)
{
	struct nfc_result result;
	struct nfc_request setup = request();
	zassert_ok(nfc_execute(&setup, &result));
	struct nfc_edit tare = {.key = SPOOL_EMPTY, .number = 200};
	struct nfc_request edit = {
	    .action = NFC_EDIT, .expected_uid = uid, .edits = &tare, .count = 1};
	zassert_ok(nfc_execute(&edit, &result));
	zassert_equal(result.empty_g, 200);
	struct nfc_request stale = {.action = NFC_REMAINING,
				    .expected_uid = uid,
				    .remaining_g = 620,
				    .expected_remaining_g = 1000,
				    .expected_full_g = 1000,
				    .check_tare = true,
				    .expected_empty_g = -1};
	zassert_equal(nfc_execute(&stale, &result), -ESTALE);
	zassert_equal(commits, 2);
	stale.expected_empty_g = 200;
	zassert_ok(nfc_execute(&stale, &result));
	tare.clear_empty = true;
	zassert_ok(nfc_execute(&edit, &result));
	zassert_equal(result.empty_g, -1);
	zassert_equal(result.remaining_g, 620);
	zassert_equal(result.full_g, 1000);
}
ZTEST(provision, test_invalid_mass_or_wrong_uid_never_writes)
{
	struct nfc_request q = request();
	struct nfc_result r;
	int invalid[] = {-1, 0, 1001, 5001};
	for (unsigned i = 0; i < ARRAY_SIZE(invalid); i++) {
		q.remaining_g = invalid[i];
		zassert_true(nfc_execute(&q, &r) < 0);
		zassert_equal(commits, 0);
	}
	const uint8_t other[7] = {4, 7, 7, 7, 7, 7, 7};
	q = request();
	q.expected_uid = other;
	zassert_equal(nfc_execute(&q, &r), -ESTALE);
	zassert_equal(commits, 0);
}
ZTEST(provision, test_failed_commit_is_not_reported_as_success)
{
	struct nfc_request q = request();
	struct nfc_result r;
	commit_error = -EIO;
	zassert_equal(nfc_execute(&q, &r), -EIO);
	int error;
	nfc_last(&r, &error);
	zassert_equal(error, -EIO);
	commit_error = 0;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(r.remaining_g, 1000);
}
ZTEST(provision, test_foreign_nonblank_tag_unchanged)
{
	memset(card, 0x55, sizeof(card));
	struct nfc_request q = request();
	struct nfc_result r;
	zassert_true(nfc_execute(&q, &r) < 0);
	zassert_equal(commits, 0);
}
ZTEST(provision, test_replace_clears_optional_fields_and_invalidates_only_selected_uid)
{
	struct nfc_request q = request();
	struct nfc_result r;
	zassert_ok(nfc_execute(&q, &r));
	struct nfc_edit brand = {.key = SPOOL_BRAND, .bytes = "Old", .length = 3};
	q.action = NFC_EDIT;
	q.edits = &brand;
	q.count = 1;
	zassert_ok(nfc_execute(&q, &r));
	q = request();
	q.action = NFC_REPLACE;
	q.remaining_g = 800;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(r.remaining_g, 800);
	zassert_equal(r.brand[0], 0);
	zassert_equal(reset_count, 1);
	zassert_equal(reset_pending, 0);
	zassert_mem_equal(reset_uid, uid, 7);
}
ZTEST(provision, test_interrupted_replace_blocks_baseline_until_retry)
{
	struct nfc_request q = request();
	struct nfc_result r;
	zassert_ok(nfc_execute(&q, &r));
	q.action = NFC_REPLACE;
	commit_error = -EIO;
	zassert_equal(nfc_execute(&q, &r), -EIO);
	zassert_equal(reset_pending, 1);
	/* Simulate a partial tag image plus reboot: persisted marker permits retry. */
	memset(card, 0x55, sizeof(card));
	commit_error = 0;
	zassert_ok(nfc_execute(&q, &r));
	zassert_equal(reset_pending, 0);
	zassert_equal(r.remaining_g, 1000);
}
ZTEST(provision, test_locked_tag_preserves_old_baseline)
{
	struct nfc_request q = request();
	struct nfc_result r;
	zassert_ok(nfc_execute(&q, &r));
	q.action = NFC_REPLACE;
	writable_error = -EACCES;
	zassert_equal(nfc_execute(&q, &r), -EACCES);
	zassert_equal(reset_count, 0);
	zassert_equal(commits, 1);
}
ZTEST_SUITE(provision, NULL, NULL, reset, NULL, NULL);

static K_THREAD_STACK_DEFINE(quiet_stack, 2048);
static struct k_thread quiet_thread;
static int blocked_rc;
static void competing_scan(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	struct nfc_result r;
	blocked_rc = nfc_discover(0, &r);
}
ZTEST(provision, test_quiet_window_blocks_reader_without_publishing_loss)
{
	struct nfc_result before, after;
	struct nfc_request q = {.action = NFC_SCAN};
	(void)nfc_execute(&q, &before);
	int old_error, error;
	unsigned gen = nfc_last(&before, &old_error);
	zassert_ok(nfc_quiet_begin());
	k_tid_t tid =
	    k_thread_create(&quiet_thread, quiet_stack, K_THREAD_STACK_SIZEOF(quiet_stack),
			    competing_scan, NULL, NULL, NULL, 5, 0, K_NO_WAIT);
	zassert_ok(k_thread_join(tid, K_SECONDS(1)));
	zassert_equal(blocked_rc, -EBUSY);
	zassert_equal(nfc_last(&after, &error), gen);
	zassert_equal(error, old_error);
	nfc_quiet_end();
	zassert_not_equal(nfc_execute(&q, &after), -EBUSY);
}

ZTEST(provision, test_rf_off_failure_releases_both_locks)
{
	struct nfc_request q = {.action = NFC_SCAN};
	struct nfc_result r;
	(void)nfc_execute(&q, &r);
	quiet_error = -EIO;
	zassert_equal(nfc_quiet_begin(), -EIO);
	quiet_error = 0;
	zassert_ok(nfc_quiet_begin());
	nfc_quiet_end();
	zassert_not_equal(nfc_execute(&q, &r), -EBUSY);
}
