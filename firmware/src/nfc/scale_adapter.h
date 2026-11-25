#pragma once
#include <stdbool.h>
/* Queue a calibrated gross observation. Returns known tag-derived filament
 * grams for telemetry, or -1 while the UID/tare or weight is unconfirmed. */
int nfc_observe_weight(bool valid, int gross_g);
