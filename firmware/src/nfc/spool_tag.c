#include "spool_tag.h"
#include <errno.h>
#include <math.h>
#include <string.h>
#include <zcbor_decode.h>
#include <zcbor_encode.h>

/* Track only the requested entry. Everything else (including nested values)
 * stays in its original encoding when an individual field is edited. */
struct entry {
	struct tag_slice value;
	size_t used, header, key_offset;
};

/* Bound recursive CBOR nesting to the shell/cloud worker stack budget. */
static bool skip_value(zcbor_state_t *d, unsigned depth)
{
	if (depth > 6 || d->payload >= d->payload_end) {
		return false;
	}
	unsigned major = *d->payload >> 5;
	if (major == 6) {
		uint32_t id;
		return zcbor_tag_decode(d, &id) && skip_value(d, depth + 1);
	}
	if (major != 4 && major != 5) {
		return zcbor_any_skip(d, NULL) && d->payload <= d->payload_end;
	}
	if (!(major == 4 ? zcbor_list_start_decode(d) : zcbor_map_start_decode(d))) {
		return false;
	}
	unsigned count = 0;
	while (!zcbor_array_at_end(d)) {
		if (!skip_value(d, depth + 1)) {
			return false;
		}
		count++;
	}
	return major == 4 ? zcbor_list_end_decode(d) : !(count % 2) && zcbor_map_end_decode(d);
}
static int lookup(struct tag_slice map, unsigned key, struct entry *out)
{
	*out = (struct entry){0};
	ZCBOR_STATE_D(d, 8, map.data, map.size, 1, 0);
	if (!zcbor_map_start_decode(d)) {
		return -EBADMSG;
	}
	out->header = d->payload - map.data;
	while (!zcbor_array_at_end(d)) {
		uint32_t k;
		size_t key_offset = d->payload - map.data;
		if (!zcbor_uint32_decode(d, &k)) {
			return -EBADMSG;
		}
		const uint8_t *start = d->payload;
		if (!skip_value(d, 0)) {
			return -EBADMSG;
		}
		if (k == key) {
			if (out->value.data) {
				return -EBADMSG;
			}
			out->key_offset = key_offset;
			out->value = (struct tag_slice){map.data + (start - map.data),
							d->payload - start};
		}
	}
	if (!zcbor_map_end_decode(d)) {
		return -EBADMSG;
	}
	out->used = d->payload - map.data;
	return out->value.data ? 0 : -ENOENT;
}

int spool_tag_number(struct tag_slice map, unsigned key, double *value)
{
	struct entry e;
	int rc = lookup(map, key, &e);
	if (rc) {
		return rc;
	}
	ZCBOR_STATE_D(d, 0, e.value.data, e.value.size, 1, 0);
	int32_t integer;
	if (zcbor_int32_decode(d, &integer)) {
		*value = integer;
		return 0;
	}
	if (!zcbor_float_decode(d, value) || !isfinite(*value)) {
		return -EBADMSG;
	}
	return 0;
}

int spool_tag_bytes(struct tag_slice map, unsigned key, bool text, struct tag_slice *value)
{
	struct entry e;
	struct zcbor_string s;
	int rc = lookup(map, key, &e);
	if (rc) {
		return rc;
	}
	ZCBOR_STATE_D(d, 0, e.value.data, e.value.size, 1, 0);
	if (!(text ? zcbor_tstr_decode(d, &s) : zcbor_bstr_decode(d, &s))) {
		return -EBADMSG;
	}
	*value = (struct tag_slice){e.value.data + (s.value - e.value.data), s.len};
	return 0;
}

int spool_tag_open(uint8_t *data, size_t size, struct spool_tag *tag)
{
	*tag = (struct spool_tag){0};
	int rc = type2_find(data, size, &tag->record);
	if (rc) {
		return rc;
	}
	struct tag_slice meta = {data + tag->record.payload, tag->record.size};
	struct entry e;
	rc = lookup(meta, 0, &e);
	if (rc && rc != -ENOENT) {
		return rc;
	}
	size_t offsets[] = {e.used, 0, meta.size, 0};
	bool present[4] = {false};
	for (unsigned i = 0; i < 4; ++i) {
		rc = lookup(meta, i, &e);
		if (rc == -ENOENT) {
			continue;
		}
		if (rc) {
			return rc;
		}
		ZCBOR_STATE_D(d, 0, e.value.data, e.value.size, 1, 0);
		if (!zcbor_size_decode(d, &offsets[i]) || offsets[i] > meta.size) {
			return -EBADMSG;
		}
		present[i] = true;
	}
	size_t main = offsets[0], aux = offsets[2];
	size_t main_size = present[1] ? offsets[1] : (aux > main ? aux : meta.size) - main;
	size_t aux_size = present[3] ? offsets[3] : (main > aux ? main : meta.size) - aux;
	if (main < e.used || !main_size || main_size > meta.size - main ||
	    (present[3] && !present[2])) {
		return -EBADMSG;
	}
	tag->main = (struct tag_slice){meta.data + main, main_size};
	if (present[2]) {
		if (aux < e.used || aux_size < 16 || aux_size > meta.size - aux ||
		    (main < aux + aux_size && aux < main + main_size)) {
			return -EBADMSG;
		}
		tag->aux = (struct tag_slice){meta.data + aux, aux_size};
		rc = lookup(tag->aux, 0, &e);
		if (rc && rc != -ENOENT) {
			return rc;
		}
	}
	double material_class;
	rc = spool_tag_number(tag->main, SPOOL_CLASS, &material_class);
	if (rc) {
		return rc == -ENOENT ? -EBADMSG : rc;
	}
	return material_class == 0 ? 0 : -ENOTSUP;
}

static int patch(struct tag_slice map, unsigned key, const uint8_t *value, size_t n)
{
	if (!map.data) {
		return -ENOSPC;
	}
	struct entry e;
	int rc = lookup(map, key, &e);
	if (!rc) {
		size_t pos = e.value.data - map.data;
		if (n > map.size - e.used + e.value.size) {
			return -ENOSPC;
		}
		memmove(map.data + pos + n, e.value.data + e.value.size,
			e.used - pos - e.value.size);
		memcpy(map.data + pos, value, n);
		return 0;
	}
	if (rc != -ENOENT) {
		return rc;
	}
	/* Convert a definite map to an indefinite one so insertion never
	 * changes unrelated entries, keys, tags, or their representation. */
	size_t body = e.used - e.header - (map.data[0] == 0xbf);
	uint8_t encoded_key[5];
	ZCBOR_STATE_E(enc, 0, encoded_key, sizeof(encoded_key), 1);
	if (!zcbor_uint32_put(enc, key)) {
		return -EINVAL;
	}
	size_t k = enc->payload - encoded_key;
	if (2 + body + k + n > map.size) {
		return -ENOSPC;
	}
	memmove(map.data + 1, map.data + e.header, body);
	map.data[0] = 0xbf;
	memcpy(map.data + 1 + body, encoded_key, k);
	memcpy(map.data + 1 + body + k, value, n);
	map.data[1 + body + k + n] = 0xff;
	return 0;
}

static int writable(struct spool_tag *tag)
{
	double flag;
	int rc = spool_tag_number(tag->main, SPOOL_PROTECTION, &flag);
	return rc == -ENOENT ? 0 : rc ? rc : flag == 0 ? 0 : -EACCES;
}

int spool_clear_empty(struct spool_tag *tag)
{
	int rc = writable(tag);
	if (rc) return rc;
	struct tag_slice map = tag->main;
	struct entry e;
	rc = lookup(map, SPOOL_EMPTY, &e);
	if (rc == -ENOENT) return 0;
	if (rc) return rc;
	/* Drop only this key/value. Leave all other encoded fields and regions intact. */
	size_t after = e.value.data + e.value.size - map.data;
	size_t tail = e.used - (map.data[0] == 0xbf) - after;
	size_t before = e.key_offset - e.header;
	memmove(map.data + 1, map.data + e.header, before);
	memmove(map.data + 1 + before, map.data + after, tail);
	map.data[0] = 0xbf;
	map.data[1 + before + tail] = 0xff;
	memset(map.data + 2 + before + tail, 0, e.used - (2 + before + tail));
	return 0;
}

static int put_number(struct tag_slice map, unsigned key, double value)
{
	uint8_t raw[9];
	ZCBOR_STATE_E(enc, 0, raw, sizeof(raw), 1);
	if (!isfinite(value) || value < 0 || value > 65535) {
		return -ERANGE;
	}
	uint32_t n = (uint32_t)value;
	if (!(n == value ? zcbor_uint32_put(enc, n) : zcbor_float32_put(enc, (float)value))) {
		return -EINVAL;
	}
	return patch(map, key, raw, enc->payload - raw);
}

int spool_set_number(struct spool_tag *tag, enum spool_key key, double v)
{
	switch (key) {
	case SPOOL_TYPE:
	case SPOOL_NOZZLE_MIN:
	case SPOOL_NOZZLE_MAX:
	case SPOOL_BED_MIN:
	case SPOOL_BED_MAX:
		if (!(v >= 0 && v <= 65535 && v == (uint32_t)v)) {
			return -ERANGE;
		}
		break;
	case SPOOL_DIAMETER:
		if (!(v > 0 && v <= 100)) {
			return -ERANGE;
		}
		break;
	case SPOOL_EMPTY:
	case SPOOL_FULL:
	case SPOOL_NOMINAL:
		break;
	default:
		return -EINVAL;
	}
	int rc = writable(tag);
	if (rc) {
		return rc;
	}
	/* Changing the labeled capacity must not change the last measured remainder.
	 * An actual full weight, when present, already takes precedence. */
	double actual, remaining;
	if (key == SPOOL_NOMINAL &&
	    spool_tag_number(tag->main, SPOOL_FULL, &actual) == -ENOENT &&
	    !spool_get_remaining(tag, &remaining)) {
		if (v < remaining) {
			return -ERANGE;
		}
		rc = put_number(tag->main, key, v);
		return rc ? rc : put_number(tag->aux, 0, v - remaining);
	}
	return put_number(tag->main, key, v);
}

int spool_validate_temperatures(const struct spool_tag *tag)
{
	const unsigned pairs[][2] = {{SPOOL_NOZZLE_MIN, SPOOL_NOZZLE_MAX},
				     {SPOOL_BED_MIN, SPOOL_BED_MAX}};
	for (size_t i = 0; i < 2; i++) {
		double low, high;
		if (!spool_tag_number(tag->main, pairs[i][0], &low) &&
		    !spool_tag_number(tag->main, pairs[i][1], &high) && low > high) {
			return -ERANGE;
		}
	}
	return 0;
}

int spool_set_bytes(struct spool_tag *tag, enum spool_key key, const void *value, size_t size)
{
	bool text = key == SPOOL_NAME || key == SPOOL_BRAND;
	if (text ? size > (key == SPOOL_NAME ? 63u : 31u)
		 : (key != SPOOL_COLOR || (size != 3 && size != 4))) {
		return -EINVAL;
	}
	int rc = writable(tag);
	if (rc) {
		return rc;
	}
	uint8_t raw[66];
	ZCBOR_STATE_E(enc, 0, raw, sizeof(raw), 1);
	struct zcbor_string s = {.value = value, .len = size};
	if (!(text ? zcbor_tstr_encode(enc, &s) : zcbor_bstr_encode(enc, &s))) {
		return -EINVAL;
	}
	return patch(tag->main, key, raw, enc->payload - raw);
}

static int full_weight(struct spool_tag *tag, double *full)
{
	int rc = spool_tag_number(tag->main, SPOOL_FULL, full);
	if (rc == -ENOENT) {
		rc = spool_tag_number(tag->main, SPOOL_NOMINAL, full);
	}
	return rc ? rc : *full >= 0 ? 0 : -ERANGE;
}

int spool_set_remaining_value(struct spool_tag *tag, double remaining_g)
{
	double full;
	int rc = full_weight(tag, &full);
	if (rc) {
		return rc;
	}
	if (!isfinite(remaining_g) || remaining_g < 0 || remaining_g > full) {
		return -ERANGE;
	}
	return put_number(tag->aux, 0, full - remaining_g);
}

int spool_get_remaining(struct spool_tag *tag, double *result)
{
	double full, used;
	int rc = full_weight(tag, &full);
	if (!rc && !tag->aux.data) {
		rc = -ENOENT;
	}
	if (!rc) {
		rc = spool_tag_number(tag->aux, 0, &used);
	}
	if (rc) {
		return rc;
	}
	if (used < 0 || used > full) {
		return -ERANGE;
	}
	*result = full - used;
	return 0;
}
