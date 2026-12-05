#pragma once
#include <stdint.h>
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
int64_t k_uptime_get(void);
