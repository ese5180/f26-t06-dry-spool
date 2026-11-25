#pragma once
#include <stdint.h>

struct ntag215 {
	uint8_t uid[7];
	uint8_t version[8];
	uint8_t cc[4];
};

/* Begin a single-tag session; close it even if selection fails. */
int ntag215_select(struct ntag215 *tag);
void ntag215_close(void);
