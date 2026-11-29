#include <errno.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "environment.h"

LOG_MODULE_REGISTER(dryspool_environment, LOG_LEVEL_INF);

static const struct device *const bme_76 = DEVICE_DT_GET(DT_NODELABEL(env_76));
static const struct device *const bme_77 = DEVICE_DT_GET(DT_NODELABEL(env_77));

static const struct device *environment_device(void)
{
	static int64_t next_retry_ms;
	const struct device *devices[] = {bme_76, bme_77};

	for (size_t i = 0; i < ARRAY_SIZE(devices); ++i) {
		if (device_is_ready(devices[i])) {
			return devices[i];
		}
	}
	int64_t now = k_uptime_get();
	if (now < next_retry_ms) {
		return NULL;
	}
	next_retry_ms = now + 5000;
	for (size_t i = 0; i < ARRAY_SIZE(devices); ++i) {
		const struct device *dev = devices[i];

		/* NCS 3.4.0 marks even failed boot init as initialized, so
		 * device_init() returns EALREADY. Its BME280 init is repeatable:
		 * it checks the bus/ID, resets the chip and reloads calibration.
		 * Retry only these failed instances, from the sole main-loop
		 * consumer. Publish readiness only after complete success; do
		 * not clear the failure state first or reset working devices.
		 */
		if (dev->state->initialized && dev->ops.init && !dev->ops.init(dev)) {
			dev->state->init_res = 0;
			LOG_INF("%s recovered after initialization or communication failure", dev->name);
			return dev;
		}
	}
	return NULL;
}

int environment_read(int32_t *temperature_mc, int32_t *humidity_mpct)
{
	const struct device *bme = environment_device();
	struct sensor_value temperature, humidity;

	if (bme == NULL) {
		return -ENODEV;
	}

	int rc = sensor_sample_fetch(bme);
	if (rc == -EIO || rc == -ETIMEDOUT) {
		/* A brownout/bus failure can leave a previously initialized sensor
		 * unusable. Route it through the existing bounded retry path instead
		 * of trusting the boot-time ready flag forever. The main loop is the
		 * sole BME consumer; do not touch calibration/settings in flash. */
		bme->state->init_res = (uint8_t)-rc;
		LOG_WRN("%s communication failed (%d); reinitialization scheduled", bme->name, rc);
	}
	if (rc == 0) {
		rc = sensor_channel_get(bme, SENSOR_CHAN_AMBIENT_TEMP, &temperature);
	}
	if (rc == 0) {
		rc = sensor_channel_get(bme, SENSOR_CHAN_HUMIDITY, &humidity);
	}
	if (rc == 0) {
		*temperature_mc = sensor_value_to_milli(&temperature);
		*humidity_mpct = sensor_value_to_milli(&humidity);
	}
	return rc;
}
