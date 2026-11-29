#pragma once
#include <stdbool.h>
/* Queue a calibrated gross observation. Returns remaining grams from a
 * UID-bound fixed baseline, or a negative value while unconfirmed/invalid. */
int nfc_observe_weight(bool valid, int gross_g);
