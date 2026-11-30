#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include "rfal_platform.h"
#include "rfal_rf.h"
#include "rfal_analogConfig.h"
#include <errno.h>

#define PIN(property) GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), property)
static const struct gpio_dt_spec cs = PIN(nfc_cs_gpios), clk = PIN(nfc_clk_gpios),
				 mosi = PIN(nfc_mosi_gpios), miso = PIN(nfc_miso_gpios),
				 irq = PIN(nfc_irq_gpios);

uint32_t nfc_time_ms(void)
{
	return k_uptime_get_32();
}
void nfc_delay_ms(uint32_t ms)
{
	k_msleep(ms);
}
bool nfc_irq(void)
{
	return gpio_pin_get_dt(&irq) > 0;
}

void nfc_chip_select(bool active)
{
	gpio_pin_set_dt(&cs, active);
	k_busy_wait(2);
}

void nfc_spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t count)
{
	while (count--) {
		uint8_t out = tx ? *tx++ : 0, in = 0;
		for (unsigned bit = 0x80; bit; bit >>= 1) {
			gpio_pin_set_dt(&mosi, !!(out & bit));
			gpio_pin_set_dt(&clk, 1);
			k_busy_wait(2);
			in = (in << 1) | (gpio_pin_get_dt(&miso) > 0);
			gpio_pin_set_dt(&clk, 0);
			k_busy_wait(2);
		}
		if (rx) {
			*rx++ = in;
		}
	}
}

static bool pins_ready;

int nfc_radio_quiet(void)
{
 return !pins_ready ? -ENODEV : (rfalFieldOff() ? -EIO : 0);
}

int nfc_radio_init(void)
{

	if (!pins_ready) {
		const struct gpio_dt_spec *pins[] = {&cs, &clk, &mosi, &miso, &irq};
		for (size_t i = 0; i < ARRAY_SIZE(pins); ++i) {
			if (!gpio_is_ready_dt(pins[i])) {
				return -ENODEV;
			}
			int rc = gpio_pin_configure_dt(pins[i],
						       i < 3 ? GPIO_OUTPUT_INACTIVE : GPIO_INPUT);
			if (rc) {
				return rc;
			}
		}
		pins_ready = true;
	}
	rfalAnalogConfigInitialize();
	return rfalInitialize() ? -EIO : 0;
}
