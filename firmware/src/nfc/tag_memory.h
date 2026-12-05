#pragma once
#include "ntag215.h"
#include "type2.h"

/* All calls use the currently selected tag and one exclusive RF session. */
int tag_check_writable(const uint8_t uid[7]);
int tag_read_image(const struct ntag215 *tag, uint8_t image[T2_CAPACITY]);
int tag_commit_image(const struct ntag215 *tag, const uint8_t expected_uid[7],
		     const uint8_t before[T2_CAPACITY], const uint8_t after[T2_CAPACITY],
		     const struct tag_record *record);
