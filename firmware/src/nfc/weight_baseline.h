#pragma once
#include "spool/profile.h"
#include <stdbool.h>
#include <stdint.h>

/* Separate settings record; never changes dryspool/v2 calibration. */
struct weight_baseline {
	uint32_t version;
	uint8_t uid[7], reserved; /* Persisted alignment byte; retain the v1 layout. */
	int32_t gross_g, remaining_g, full_g;
	int32_t confirmed_g, pending_g;
	struct scale_calibration calibration[SCALE_CHANNELS];
};
bool weight_baseline_valid(const struct weight_baseline *b);
int weight_baseline_create(struct weight_baseline *b, const uint8_t uid[7],
			  int gross, int remaining, int full, const struct profile *p);
bool weight_baseline_matches(const struct weight_baseline *b, const uint8_t uid[7],
			     int remaining, int full, const struct profile *p);
int weight_baseline_remaining(const struct weight_baseline *b, int gross);
int spool_remaining(const struct weight_baseline *baseline, int gross_g, int empty_g);
int weight_baseline_load(const uint8_t uid[7], struct weight_baseline *b);
int weight_baseline_reset_begin(const uint8_t uid[7]);
int weight_baseline_reset_finish(const uint8_t uid[7]);
int weight_baseline_save(const struct weight_baseline *b);
