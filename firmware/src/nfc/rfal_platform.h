#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* RFAL is used synchronously by one caller with exclusive radio ownership. */
#define ST25R_POLL_IRQ
#define RFAL_FEATURE_NFCA true
#define RFAL_FEATURE_T2T  true
#define RFAL_USE_I2C      0
uint32_t nfc_time_ms(void);
void nfc_delay_ms(uint32_t ms);
void nfc_chip_select(bool selected);
void nfc_spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t count);
#define platformSpiSelect()               nfc_chip_select(true)
#define platformSpiDeselect()             nfc_chip_select(false)
#define platformSpiTxRx(tx, rx, len)      nfc_spi_transfer(tx, rx, len)
#define platformTimerCreate(ms)           (nfc_time_ms() + (ms))
#define platformTimerIsExpired(end)       ((int32_t)(nfc_time_ms() - (end)) >= 0)
#define platformTimerDestroy(end)         ((void)0)
#define platformGetSysTick()              nfc_time_ms()
#define platformDelay(ms)                 nfc_delay_ms(ms)
#define platformProtectST25RComm()        ((void)0)
#define platformUnprotectST25RComm()      ((void)0)
#define platformProtectST25RIrqStatus()   ((void)0)
#define platformUnprotectST25RIrqStatus() ((void)0)
bool nfc_irq(void);
void nfc_watch_worker(void);
#define platformProtectWorker()         nfc_watch_worker()
#define platformUnprotectWorker()       nfc_delay_ms(1)
#define platformIrqST25RPinInitialize() ((void)0)
#define platformIrqST25RSetCallback(cb) ((void)0)
#define platformErrorHandle()           ((void)0)
#define platformLedsInitialize()        ((void)0)
