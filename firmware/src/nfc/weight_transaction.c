#include "weight_transaction.h"
#include <zephyr/kernel.h>
K_MUTEX_DEFINE(weight_transaction);
static atomic_t generation;
static int64_t reset_ms;
int64_t nfc_weight_reset_ms(void) { return reset_ms; }
unsigned nfc_weight_generation(void) { return (unsigned)atomic_get(&generation); }
int nfc_weight_lock_timeout(int32_t ms) { return k_mutex_lock(&weight_transaction, K_MSEC(ms)); }
void nfc_weight_lock(void) { k_mutex_lock(&weight_transaction, K_FOREVER); }
void nfc_weight_unlock(void) { k_mutex_unlock(&weight_transaction); }
void nfc_weight_invalidated(void) { reset_ms = k_uptime_get(); atomic_inc(&generation); }
