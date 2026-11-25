#include "type2.h"
#include <errno.h>
#include <stdbool.h>
#include <string.h>

static const char mime[] = "application/vnd.openprinttag";

static int records(const uint8_t *d, size_t p, size_t end, struct tag_record *out)
{
	bool first = true, found = false;
	while (p < end) {
		if (end - p < 3) {
			return -EBADMSG;
		}
		uint8_t h = d[p++], type = d[p++];
		bool short_record = h & 0x10, last = h & 0x40;
		if (!!(h & 0x80) != first || (h & 0x20)) {
			return -ENOTSUP;
		}
		first = false;
		size_t n = 0, id = 0;
		unsigned width = short_record ? 1 : 4;
		if (end - p < width) {
			return -EBADMSG;
		}
		for (unsigned i = 0; i < width; ++i) {
			n = (n << 8) | d[p++];
		}
		if (h & 8) {
			if (p == end) {
				return -EBADMSG;
			}
			id = d[p++];
		}
		if (end - p < type + id || n > end - p - type - id) {
			return -EBADMSG;
		}
		if ((h & 7) == 2 && type == sizeof(mime) - 1 && !memcmp(d + p, mime, type)) {
			if (found) {
				return -EBADMSG;
			}
			found = true;
			out->payload = p + type + id;
			out->size = n;
		}
		p += type + id + n;
		if (last != (p == end)) {
			return -EBADMSG;
		}
	}
	return found ? 0 : -ENODATA;
}

int type2_find(const uint8_t *d, size_t size, struct tag_record *out)
{
	size_t p = 0;
	bool seen = false;
	int rc = -ENODATA;
	while (p < size) {
		unsigned type = d[p++];
		if (type == 0) {
			continue;
		}
		if (type == 0xfe) {
			break;
		}
		/* A reserved-memory/lock control TLV needs a non-contiguous mapping. */
		if (type == 1 || type == 2) {
			return -ENOTSUP;
		}
		if (p == size) {
			return -EBADMSG;
		}
		size_t length_byte = p, n = d[p++];
		unsigned width = 1;
		if (n == 255) {
			if (size - p < 2) {
				return -EBADMSG;
			}
			n = (d[p] << 8) | d[p + 1];
			width = 3;
			p += 2;
		}
		if (n > size - p) {
			return -EBADMSG;
		}
		if (type == 3) {
			if (seen) {
				return -EBADMSG;
			}
			seen = true;
			out->length_byte = length_byte;
			out->length_bytes = width;
			rc = records(d, p, p + n, out);
			if (rc && rc != -ENODATA) {
				return rc;
			}
		}
		p += n;
	}
	return rc;
}

static int make_empty_record(uint8_t *d, size_t size, struct tag_record *out)
{
	enum {
		payload_size = 208
	};
	const size_t start = 5 + sizeof(mime) - 1;
	if (start + payload_size >= size) {
		return -ENOSPC;
	}
	d[0] = 3;
	d[1] = 3 + sizeof(mime) - 1 + payload_size;
	d[2] = 0xd2;
	d[3] = sizeof(mime) - 1;
	d[4] = payload_size;
	memcpy(d + 5, mime, sizeof(mime) - 1);
	uint8_t *payload = d + start;
	const uint8_t meta[] = {0xa2, 0, 8, 2, 0x18, 176};
	memcpy(payload, meta, sizeof(meta));
	payload[8] = 0xa1;
	payload[9] = 8; /* material_class = FFF */
	payload[10] = 0;
	payload[176] = 0xbf;
	payload[177] = 0xff;
	d[start + payload_size] = 0xfe;
	return type2_find(d, size, out);
}

int type2_format(uint8_t *d, size_t size, struct tag_record *out)
{
	uint8_t target[T2_CAPACITY] = {0};
	if (size != sizeof(target)) {
		return -EINVAL;
	}
	int rc = make_empty_record(target, size, out);
	if (rc) {
		return rc;
	}
	const uint8_t zero[4] = {0}, factory[4] = {3, 0, 0xfe, 0};
	uint8_t staged[4];
	memcpy(staged, target, 4);
	staged[1] = 0;
	bool resume = !memcmp(d, staged, 4);
	if (!resume && memcmp(d, zero, 4) && memcmp(d, factory, 4)) {
		return -EEXIST;
	}
	for (size_t i = 4; i < size; i += 4) {
		if (memcmp(d + i, zero, 4) && (!resume || memcmp(d + i, target + i, 4))) {
			return -EEXIST;
		}
	}
	memcpy(d, target, size);
	return 0;
}
