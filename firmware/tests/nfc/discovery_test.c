#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>
#include "scale_adapter.h"
#include "service.h"

/* Drive the real worker and its queue with a reader that can acquire a tag
 * between scale observations. No RF timing or power is simulated. */
static atomic_t reads, writes, tag_present;

int nfc_discover(unsigned seen, struct nfc_result *result)
{
	ARG_UNUSED(seen);
	atomic_inc(&reads);
	*result = (struct nfc_result){.selected = true, .formatted = true,
				      .full_g = 1000, .empty_g = 200, .remaining_g = 600};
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
	ARG_UNUSED(request);
	ARG_UNUSED(result);
	atomic_inc(&writes);
	return -EIO;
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
	k_msleep(100);
	zassert_true(atomic_get(&reads) > count);
	atomic_set(&tag_present, 1);
	k_msleep(100);
	count = atomic_get(&reads);
	k_msleep(300);
	zassert_equal(atomic_get(&reads), count);
	zassert_equal(nfc_observe_weight(true, 800), 600);
	stable_weight(0);
	zassert_equal(atomic_get(&reads), count);
	stable_weight(800);
	zassert_equal(atomic_get(&reads), count + 1);
	zassert_equal(atomic_get(&writes), 0);
}
ZTEST_SUITE(discovery_worker, NULL, NULL, NULL, NULL, NULL);
