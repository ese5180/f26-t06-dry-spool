#include <zephyr/ztest.h>
#include <errno.h>
#include "spool_tag.h"
#include <string.h>

static uint8_t bytes[T2_CAPACITY];
static struct spool_tag tag;
static void fresh(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(bytes, 0, sizeof(bytes));
	struct tag_record rec;
	zassert_ok(type2_format(bytes, sizeof(bytes), &rec));
	zassert_ok(spool_tag_open(bytes, sizeof(bytes), &tag));
}
ZTEST_SUITE(ntag, NULL, NULL, fresh, NULL, NULL);
ZTEST(ntag, test_metadata_round_trip)
{
	uint8_t blue[] = {0, 0x40, 0xff};
	zassert_ok(spool_set_bytes(&tag, SPOOL_COLOR, blue, 3));
	zassert_ok(spool_set_bytes(&tag, SPOOL_NAME, "Test", 4));
	zassert_ok(spool_set_bytes(&tag, SPOOL_BRAND, "Lab", 3));
	zassert_ok(spool_set_number(&tag, SPOOL_TYPE, 1));
	zassert_ok(spool_set_number(&tag, SPOOL_DIAMETER, 1.75));
	zassert_ok(spool_set_number(&tag, SPOOL_NOZZLE_MIN, 210));
	zassert_ok(spool_set_number(&tag, SPOOL_BED_MAX, 65));
	zassert_ok(spool_tag_open(bytes, sizeof(bytes), &tag));
	double v;
	zassert_ok(spool_tag_number(tag.main, SPOOL_DIAMETER, &v));
	zassert_true(v == 1.75);
	struct tag_slice s;
	zassert_ok(spool_tag_bytes(tag.main, SPOOL_COLOR, false, &s));
	zassert_equal(s.size, 3);
	zassert_mem_equal(s.data, blue, 3);
}
ZTEST(ntag, test_scale_independent_remaining)
{
	zassert_equal(spool_set_remaining_value(&tag, 620), -ENOENT);
	zassert_ok(spool_set_number(&tag, SPOOL_NOMINAL, 1000));
	zassert_ok(spool_set_number(&tag, SPOOL_FULL, 990));
	zassert_ok(spool_set_number(&tag, SPOOL_EMPTY, 200));
	zassert_ok(spool_set_remaining_value(&tag, 620));
	double v;
	zassert_ok(spool_get_remaining(&tag, &v));
	zassert_true(v == 620);
	zassert_ok(spool_tag_number(tag.aux, 0, &v));
	zassert_true(v == 370);
	zassert_equal(spool_set_remaining_value(&tag, -1), -ERANGE);
	zassert_equal(spool_set_remaining_value(&tag, 991), -ERANGE);
}
ZTEST(ntag, test_remaining_without_empty_spool_mass)
{
	zassert_ok(spool_set_number(&tag, SPOOL_FULL, 1000));
	zassert_ok(spool_set_remaining_value(&tag, 500));
	double value;
	zassert_ok(spool_get_remaining(&tag, &value));
	zassert_equal(value, 500);
	zassert_ok(spool_set_remaining_value(&tag, 475));
	zassert_ok(spool_get_remaining(&tag, &value));
	zassert_equal(value, 475);
	zassert_equal(spool_tag_number(tag.main, SPOOL_EMPTY, &value), -ENOENT);
	zassert_equal(spool_set_remaining_value(&tag, -1), -ERANGE);
	zassert_equal(spool_set_remaining_value(&tag, 1001), -ERANGE);
}
ZTEST(ntag, test_unknown_fields_and_neighbor_records)
{
	const uint8_t map[] = {0xa2, 0x18, 100, 0x82, 0x42, 0xf1, 0xf2, 0x21, 8, 0};
	memcpy(tag.main.data, map, sizeof(map));
	zassert_ok(spool_set_number(&tag, SPOOL_TYPE, 1));
	zassert_ok(spool_set_number(&tag, SPOOL_TYPE, 2));
	zassert_mem_equal(tag.main.data + 1, map + 1, sizeof(map) - 1);
	memmove(bytes + 4, bytes, sizeof(bytes) - 4);
	memcpy(bytes, (uint8_t[]){0xfd, 2, 0xab, 0xcd}, 4);
	zassert_ok(spool_tag_open(bytes, sizeof(bytes), &tag));
	zassert_ok(spool_set_number(&tag, SPOOL_FULL, 1000));
	zassert_equal(bytes[2], 0xab);
}
ZTEST(ntag, test_malformed_and_protected)
{
	struct tag_record rec;
	zassert_equal(type2_format(bytes, sizeof(bytes), &rec), -EEXIST);
	zassert_equal(type2_find(bytes, 8, &rec), -EBADMSG);
	tag.main.data[0] = 0xa2;
	tag.main.data[3] = SPOOL_PROTECTION;
	tag.main.data[4] = 1;
	zassert_equal(spool_set_number(&tag, SPOOL_TYPE, 1), -EACCES);
	tag.main.data[4] = 0;
	tag.main.data[0] = 0xff;
	zassert_equal(spool_tag_open(bytes, sizeof(bytes), &tag), -EBADMSG);
	memset(bytes, 0, sizeof(bytes));
	bytes[0] = 3;
	bytes[1] = 255;
	bytes[2] = 255;
	bytes[3] = 255;
	zassert_equal(type2_find(bytes, sizeof(bytes), &rec), -EBADMSG);
}
ZTEST(ntag, test_resume_only_matching_blank_format)
{
	struct tag_record rec = tag.record;
	bytes[1] = 0;
	memset(bytes + 8, 0, 4);
	zassert_ok(type2_format(bytes, sizeof(bytes), &rec));
	bytes[1] = 0;
	bytes[15] ^= 0x42;
	zassert_equal(type2_format(bytes, sizeof(bytes), &rec), -EEXIST);
}

#include "scale_trigger.h"
ZTEST(ntag, test_weight_mount_hysteresis)
{
	struct mount_state state = {0};
	zassert_equal(mount_observe(&state, true, 820, 0), MOUNT_SCAN);
	zassert_equal(mount_observe(&state, true, 822, 2000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 819, 4000), MOUNT_NONE);
	state.identified = true;
	for (int i = 0; i < 5; ++i) {
		zassert_equal(mount_observe(&state, true, 815 - i, 6000 + i * 2000), MOUNT_NONE);
	}
	zassert_equal(mount_observe(&state, true, 4, 16000), MOUNT_REMOVED);
	zassert_equal(mount_observe(&state, false, 0, 18000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 2, 20000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 4, 22000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 2, 24000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 705, 26000), MOUNT_SCAN);
	zassert_equal(mount_observe(&state, true, 703, 28000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 704, 30000), MOUNT_NONE);
}

ZTEST(ntag, test_unread_spool_retries_until_identified_or_removed)
{
	struct mount_state state = {0};
	zassert_equal(mount_observe(&state, true, 79, 0), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 80, 10), MOUNT_SCAN);
	mount_observe(&state, true, 800, 2000);
	zassert_equal(mount_observe(&state, true, 800, 4000), MOUNT_NONE);
	zassert_true(mount_should_scan(&state, 4000));
	zassert_true(mount_should_scan(&state, 4010));
	zassert_false(mount_should_scan(&state, 10001)); /* Scale stopped reporting. */
	for (int64_t ms = 6000; ms <= 3604000; ms += 2000) {
		zassert_equal(mount_observe(&state, true, 795, ms), MOUNT_NONE);
		zassert_true(mount_should_scan(&state, ms + 100));
	}
	state.identified = true;
	zassert_false(mount_should_scan(&state, 3604100));
	zassert_equal(mount_observe(&state, true, 790, 3610000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 3, 3612000), MOUNT_REMOVED);
	zassert_equal(mount_observe(&state, true, 2, 3614000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 2, 3616000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 0, 3630000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 800, 3632000), MOUNT_SCAN);
	mount_observe(&state, true, 800, 3634000);
	zassert_equal(mount_observe(&state, true, 800, 3636000), MOUNT_NONE);
	zassert_false(state.identified);
	zassert_equal(mount_observe(&state, false, 800, 3640000), MOUNT_NONE);
	zassert_false(mount_should_scan(&state, 3640000));
	zassert_equal(mount_observe(&state, true, 6000, 3642000), MOUNT_NONE);
	zassert_false(mount_should_scan(&state, 3642000));
	zassert_equal(mount_observe(&state, true, 35, 3644000), MOUNT_NONE);
	zassert_true(mount_should_scan(&state, 3644000));
	zassert_equal(mount_observe(&state, true, 0, 3650000), MOUNT_REMOVED);
	zassert_false(mount_should_scan(&state, 3650000));
	zassert_equal(mount_observe(&state, true, 0, 3652000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 0, 3654000), MOUNT_NONE);
	zassert_equal(mount_observe(&state, true, 0, 3660000), MOUNT_NONE);
}

/* Official encode_decode/02 NDEF message, without the NFC-V capability
 * container. Copyright 2025 PRUSA RESEARCH A.S. (MIT; see docs/ntag215.md). */
ZTEST(ntag,test_official_payload_with_uri_and_unknown_keys)
{
	static const char vector[] =
		"03ff012f910117550433647461672e6f72672f732f3761623261636235303952"
		"1cf56170706c69636174696f6e2f766e642e6f70656e7072696e74746167a102"
		"18d2bf041b000007d0fcab465c056a37616232616362353039080009010a6e50"
		"455447204a657420426c61636b0b6950727573616d656e740e1a68c01ae71019"
		"03e81119041a12190118134324292a181c9fff181df93d14182218f018231901"
		"04182418aa182518461826185a1827121828183c18291823182a1840182b18c8"
		"182c1864182d1834ff0000000000000000000000000000000000000000000000"
		"0000000000000000000000000000000000000000000000000000000000000000"
		"00000000000000000000000000000000a0000000000000000000000000000000"
		"00000000000000000000000000000000000000fe"
	;
	memset(bytes,0,sizeof(bytes));
	zassert_true(hex2bin(vector,sizeof(vector)-1,bytes,sizeof(bytes))>0);
	zassert_ok(spool_tag_open(bytes,sizeof(bytes),&tag));
	zassert_equal(tag.record.length_bytes,3);
	struct tag_slice name;
	zassert_ok(spool_tag_bytes(tag.main,SPOOL_NAME,true,&name));
	zassert_equal(name.size,14); zassert_mem_equal(name.data,"PETG Jet Black",14);
	double v;
	zassert_ok(spool_tag_number(tag.main,SPOOL_FULL,&v)); zassert_true(v==1050);
	zassert_ok(spool_set_remaining_value(&tag,620));
	zassert_ok(spool_get_remaining(&tag,&v)); zassert_true(v==620);
	zassert_equal(bytes[4],0x91); /* Earlier URI record keeps MB. */
}

ZTEST(ntag, test_profile_edits_preserve_measured_weight_and_validate_ranges)
{
	double remaining;
	zassert_ok(spool_set_number(&tag, SPOOL_NOMINAL, 1000));
	zassert_ok(spool_set_number(&tag, SPOOL_EMPTY, 200));
	zassert_ok(spool_set_remaining_value(&tag, 620));
	zassert_ok(spool_set_number(&tag, SPOOL_NOMINAL, 750));
	zassert_equal(spool_set_number(&tag, SPOOL_NOMINAL, 500), -ERANGE);
	zassert_ok(spool_get_remaining(&tag, &remaining));
	zassert_true(remaining == 620);
	zassert_ok(spool_clear_empty(&tag));
	zassert_ok(spool_clear_empty(&tag));
	zassert_equal(spool_tag_number(tag.main, SPOOL_EMPTY, &remaining), -ENOENT);
	zassert_ok(spool_get_remaining(&tag, &remaining));
	zassert_true(remaining == 620);
	zassert_ok(spool_set_number(&tag, SPOOL_EMPTY, 0));
	zassert_ok(spool_tag_number(tag.main, SPOOL_EMPTY, &remaining));
	zassert_true(remaining == 0);
	zassert_ok(spool_set_number(&tag, SPOOL_NOZZLE_MIN, 235));
	zassert_ok(spool_set_number(&tag, SPOOL_NOZZLE_MAX, 245));
	zassert_ok(spool_validate_temperatures(&tag));
	zassert_ok(spool_set_number(&tag, SPOOL_NOZZLE_MAX, 210));
	zassert_equal(spool_validate_temperatures(&tag), -ERANGE);
}

ZTEST(ntag, test_one_valid_empty_observation_releases_spool)
{
	struct mount_state s = {0};
	zassert_equal(mount_observe(&s, true, 80, 0), MOUNT_SCAN);
	zassert_equal(mount_observe(&s, false, 0, 1000), MOUNT_NONE);
	zassert_equal(mount_observe(&s, true, -1, 2000), MOUNT_NONE);
	zassert_equal(mount_observe(&s, true, 21, 3000), MOUNT_NONE);
	zassert_true(s.mounted);
	zassert_equal(mount_observe(&s, true, 20, 4000), MOUNT_REMOVED);
	zassert_true(s.empty);
	zassert_false(s.mounted);
	zassert_equal(mount_observe(&s, true, 0, 5000), MOUNT_NONE);
	zassert_equal(mount_observe(&s, true, 80, 6000), MOUNT_SCAN);
	zassert_false(s.empty);
}
