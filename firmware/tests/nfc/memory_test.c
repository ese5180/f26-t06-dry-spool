#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include "rfal_t2t.h"
#include "tag_memory.h"

/* The card disappears on demand. Reject every physical write outside its
 * CC and record the publication order independently of the driver. */
static uint8_t card[135 * 4], trace_pages[130];
static unsigned writes;
static bool lost_ack;
static struct ntag215 active;
static uint8_t old[T2_CAPACITY], proposed[T2_CAPACITY];
static struct tag_record rec;

void nfc_delay_ms(uint32_t ms)
{
	ARG_UNUSED(ms);
}
void ntag215_close(void)
{
}
int ntag215_select(struct ntag215 *tag)
{
	*tag = active;
	return 0;
}
ReturnCode rfalT2TPollerRead(uint8_t page, uint8_t *data, uint16_t size, uint16_t *got)
{
	if (size != 16 || page + 3 >= 135) {
		return RFAL_ERR_PARAM;
	}
	memcpy(data, card + page * 4, 16);
	*got = 16;
	return RFAL_ERR_NONE;
}
ReturnCode rfalT2TPollerWrite(uint8_t page, const uint8_t *data)
{
	zassert_true(page >= 4 && page < 4 + T2_CAPACITY / 4);
	zassert_true(writes < sizeof(trace_pages));
	trace_pages[writes++] = page;
	memcpy(card + 4 * page, data, 4);
	return lost_ack ? RFAL_ERR_TIMEOUT : RFAL_ERR_NONE;
}
ReturnCode rfalTransceiveBlockingTxRx(uint8_t *tx, uint16_t txlen, uint8_t *rx, uint16_t limit,
				      uint16_t *got, uint32_t flags, uint32_t fwt)
{
	ARG_UNUSED(flags);
	ARG_UNUSED(fwt);
	if (txlen != 3 || tx[0] != 0x3a || tx[1] < 4 || tx[2] >= 4 + T2_CAPACITY / 4 ||
	    tx[2] < tx[1] || limit != (tx[2] - tx[1] + 1) * 4) {
		return RFAL_ERR_PARAM;
	}
	memcpy(rx, card + 4 * tx[1], limit);
	*got = limit;
	return 0;
}
static void setup(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(card, 0, sizeof(card));
	writes = 0;
	lost_ack = false;
	active = (struct ntag215){.uid = {4, 1, 2, 3, 4, 5, 6}, .cc = {0xe1, 0x10, 0x3e, 0}};
	memcpy(card, active.uid, 3);
	memcpy(card + 4, active.uid + 3, 4);
	memcpy(card + 12, active.cc, 4);
	card[0x83 * 4 + 3] = 0xff;
	card[16] = 3;
	card[18] = 0xfe;
	zassert_ok(tag_read_image(&active, old));
	memcpy(proposed, old, sizeof(old));
	zassert_ok(type2_format(proposed, sizeof(proposed), &rec));
}
ZTEST_SUITE(physical_pages, NULL, NULL, setup, NULL, NULL);
ZTEST(physical_pages, test_verify_even_when_ack_drops)
{
	lost_ack = true;
	zassert_ok(tag_commit_image(&active, active.uid, old, proposed, &rec));
	zassert_mem_equal(card + 16, proposed, sizeof(proposed));
	zassert_equal(trace_pages[0], 4);
	zassert_equal(trace_pages[writes - 1], 4);
	zassert_true(writes < 20);
	unsigned count = writes;
	zassert_ok(tag_commit_image(&active, active.uid, proposed, proposed, &rec));
	zassert_equal(writes, count);
}
ZTEST(physical_pages, test_no_mutation_on_uid_lock_or_stale_bytes)
{
	zassert_equal(tag_commit_image(&active, (uint8_t[7]){0}, old, proposed, &rec), -ESTALE);
	card[10] = 1;
	zassert_equal(tag_commit_image(&active, active.uid, old, proposed, &rec), -EACCES);
	card[10] = 0;
	card[0x82 * 4] = 1;
	zassert_equal(tag_commit_image(&active, active.uid, old, proposed, &rec), -EACCES);
	card[0x82 * 4] = 0;
	card[100] = 7;
	zassert_equal(tag_commit_image(&active, active.uid, old, proposed, &rec), -ESTALE);
	zassert_equal(writes, 0);
}
