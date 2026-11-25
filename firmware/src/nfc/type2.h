#pragma once
#include <stddef.h>
#include <stdint.h>

#define T2_CAPACITY 496
struct tag_record {
	size_t length_byte, payload, size;
	unsigned length_bytes;
};
int type2_find(const uint8_t *data, size_t size, struct tag_record *record);
int type2_format(uint8_t *data, size_t size, struct tag_record *record);
