#include "rfal_platform.h"

/* RFAL's polling port checks the pin, then drains status in a while loop.
 * Sample one latched status per worker call so a disconnected/stuck IRQ
 * cannot hold a shell, cloud or scale worker inside that loop. The next
 * worker pass picks up any new IRQ that arrived during the SPI transfer. */
static bool pending;

static bool irq_low(void)
{
	pending = nfc_irq();
	return !pending;
}

static bool take_pending(void)
{
	bool sampled = pending;
	pending = false;
	return sampled;
}

#define platformGpioIsLow(port, pin) irq_low()
#define platformGpioIsHigh(port, pin) take_pending()
#include "st25r200_irq.c"
