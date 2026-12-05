#include "tag_memory.h"
#include "rfal_t2t.h"
#include <errno.h>
#include <string.h>

static int read_four(unsigned page, uint8_t data[16])
{
	uint16_t len = 0;
	return rfalT2TPollerRead(page, data, 16, &len) || len != 16 ? -EIO : 0;
}

static int reselect(const uint8_t uid[7])
{
	struct ntag215 actual;
	ntag215_close();
	nfc_delay_ms(8);
	int rc = ntag215_select(&actual);
	if (rc) {
		return rc;
	}
	return memcmp(actual.uid, uid, 7) ? -ESTALE : 0;
}

static int read_image_once(uint8_t *image)
{
	/* NTAG215 FAST_READ. Each response fits the reader FIFO. */
	for (size_t offset = 0; offset < T2_CAPACITY; offset += 64) {
		unsigned bytes = T2_CAPACITY - offset < 64 ? T2_CAPACITY - offset : 64;
		uint8_t cmd[] = {0x3a, 4 + offset / 4, 4 + (offset + bytes) / 4 - 1};
		uint16_t got = 0;
		if (rfalTransceiveBlockingTxRx(cmd, sizeof(cmd), image + offset, bytes, &got,
					       RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(10)) ||
		    got != bytes) {
			return -EIO;
		}
	}
	return 0;
}

int tag_read_image(const struct ntag215 *tag, uint8_t image[T2_CAPACITY])
{
	if (tag->cc[0] != 0xe1 || tag->cc[1] >> 4 != 1 || tag->cc[2] != T2_CAPACITY / 8 ||
	    tag->cc[3] >> 4) {
		return -ENOTSUP;
	}
	int rc = read_image_once(image);
	for (int retry = 0; rc == -EIO && retry < 2; ++retry) {
		rc = reselect(tag->uid);
		if (!rc) {
			rc = read_image_once(image);
		}
	}
	return rc;
}

static int write_verified_page(unsigned offset, const uint8_t data[4])
{
	if (offset % 4 || offset >= T2_CAPACITY) {
		return -EINVAL;
	}
	unsigned page = 4 + offset / 4;
	uint8_t check[16];
	/* The ACK can be lost after EEPROM programming. Read the stored page
	 * before deciding whether it needs another WRITE. */
	rfalT2TPollerWrite(page, data);
	nfc_delay_ms(6);
	return read_four(page, check) || memcmp(check, data, 4) ? -EIO : 0;
}

int tag_check_writable(const uint8_t uid[7])
{
	uint8_t id[16], locks[16];
	if (read_four(0, id) || read_four(0x82, locks)) {
		return -EIO;
	}
	if (memcmp(id, uid, 3) || memcmp(id + 4, uid + 3, 4)) {
		return -ESTALE;
	}
	if (id[10] || id[11] || locks[0] || locks[1] || locks[2] || locks[7] != 0xff ||
	    memcmp(id + 12, (uint8_t[]){0xe1, 0x10, 0x3e, 0}, 4)) {
		return -EACCES;
	}
	return 0;
}

static int commit_once(const uint8_t uid[7], const uint8_t *before, const uint8_t *after,
		       const struct tag_record *record, bool resume)
{
	uint8_t current[T2_CAPACITY];
	int checked = tag_check_writable(uid);
	if (checked) return checked;
	int rc = read_image_once(current);
	if (rc) {
		return rc;
	}
	unsigned header = record->length_byte & ~3u;
	uint8_t staged[4];
	memcpy(staged, after + header, 4);
	staged[record->length_byte - header] = 0;
	if (record->length_bytes == 3) {
		staged[record->length_byte - header + 1] = 0xfe;
		staged[record->length_byte - header + 2] = 0;
	}
	for (unsigned i = 0; i < T2_CAPACITY; i += 4) {
		if (!memcmp(current + i, before + i, 4)) {
			continue;
		}
		if (resume && (!memcmp(current + i, after + i, 4) ||
			       (i == header && !memcmp(current + i, staged, 4)))) {
			continue;
		}
		return -ESTALE;
	}
	if (!memcmp(current, after, T2_CAPACITY)) {
		return 0;
	}
	if (memcmp(current + header, staged, 4)) {
		rc = write_verified_page(header, staged);
		if (rc) {
			return rc;
		}
	}
	for (unsigned i = 0; i < T2_CAPACITY; i += 4) {
		if (i != header && memcmp(current + i, after + i, 4)) {
			rc = write_verified_page(i, after + i);
			if (rc) {
				return rc;
			}
		}
	}
	return write_verified_page(header, after + header);
}

int tag_commit_image(const struct ntag215 *tag, const uint8_t expected_uid[7],
		     const uint8_t before[T2_CAPACITY], const uint8_t after[T2_CAPACITY],
		     const struct tag_record *record)
{
	if (!expected_uid || memcmp(tag->uid, expected_uid, 7)) {
		return -ESTALE;
	}
	if (tag->cc[3] || record->length_byte >= T2_CAPACITY ||
	    (record->length_bytes != 1 && record->length_bytes != 3) ||
	    (record->length_byte % 4) + record->length_bytes > 4) {
		return -ENOTSUP;
	}
	if (!memcmp(before, after, T2_CAPACITY)) {
		return 0;
	}
	int rc = commit_once(expected_uid, before, after, record, false);
	for (int retry = 0; rc == -EIO && retry < 3; ++retry) {
		rc = reselect(expected_uid);
		if (!rc) {
			rc = commit_once(expected_uid, before, after, record, true);
		}
	}
	return rc;
}
