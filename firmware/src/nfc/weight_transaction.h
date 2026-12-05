#pragma once
#include <stdint.h>
int64_t nfc_weight_reset_ms(void); /* Caller holds weight lock. */
unsigned nfc_weight_generation(void);
void nfc_weight_lock(void);
int nfc_weight_lock_timeout(int32_t timeout_ms);
void nfc_weight_unlock(void);
void nfc_weight_invalidated(void); /* Caller holds weight lock. */
