#pragma once
#include <stdbool.h>
#include <stdint.h>
struct nfc_binding_status { bool bound, present, changing, empty; uint8_t uid[7]; };
void nfc_get_binding_status(struct nfc_binding_status *out);
void nfc_begin_spool_change(void);
/* Queue a calibrated gross observation. Returns remaining grams from a
 * UID-bound fixed baseline, or a negative value while unconfirmed/invalid. */
int nfc_observe_weight(bool valid, int gross_g);
