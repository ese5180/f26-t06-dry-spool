#pragma once
#include "type2.h"
#include <stdbool.h>

enum spool_key {
	SPOOL_CLASS = 8,
	SPOOL_TYPE = 9,
	SPOOL_NAME = 10,
	SPOOL_BRAND = 11,
	SPOOL_PROTECTION = 13,
	SPOOL_NOMINAL = 16,
	SPOOL_FULL = 17,
	SPOOL_EMPTY = 18,
	SPOOL_COLOR = 19,
	SPOOL_DIAMETER = 30,
	SPOOL_NOZZLE_MIN = 34,
	SPOOL_NOZZLE_MAX = 35,
	SPOOL_BED_MIN = 37,
	SPOOL_BED_MAX = 38
};
struct tag_slice {
	uint8_t *data;
	size_t size;
};
struct spool_tag {
	struct tag_record record;
	struct tag_slice main, aux;
};

int spool_tag_open(uint8_t *data, size_t size, struct spool_tag *tag);
int spool_tag_number(struct tag_slice map, unsigned key, double *value);
int spool_tag_bytes(struct tag_slice map, unsigned key, bool text, struct tag_slice *value);
int spool_clear_empty(struct spool_tag *tag);
int spool_set_number(struct spool_tag *tag, enum spool_key key, double value);
int spool_set_bytes(struct spool_tag *tag, enum spool_key key, const void *value, size_t size);
int spool_validate_temperatures(const struct spool_tag *tag);
int spool_set_remaining_value(struct spool_tag *tag, double remaining_g);
int spool_get_remaining(struct spool_tag *tag, double *value);
