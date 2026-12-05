#pragma once
#include <stdbool.h>
#include <stdint.h>
void fan_control_start(void);
void fan_control_wake(void);
void fan_control_environment(bool valid, int32_t humidity_mpct);
