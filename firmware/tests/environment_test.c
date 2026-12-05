#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <zephyr/drivers/sensor.h>
#include "sensors/environment.h"

static int64_t now;
static int init_result[2] = {-EIO, -EIO}, calls[2];
static int fetch_result, humidity_result;
static struct device_state states[2] = {{EIO, true}, {EIO, true}};
static int initialize(const struct device *d);
const struct device fake_76 = {"bme280@76", &states[0], {initialize}};
const struct device fake_77 = {"bme280@77", &states[1], {initialize}};
static const struct device *sampled;
int64_t k_uptime_get(void) { return now; }
static int initialize(const struct device *d)
{
 int i = d == &fake_77;
 assert(!device_is_ready(d)); /* Must remain unavailable during init. */
 calls[i]++;
 return init_result[i];
}
int sensor_sample_fetch(const struct device *d)
{
 assert(device_is_ready(d)); sampled = d; return fetch_result;
}
int sensor_channel_get(const struct device *d, enum sensor_channel c, struct sensor_value *v)
{
 assert(d == sampled);
 if (c == SENSOR_CHAN_HUMIDITY && humidity_result) return humidity_result;
 *v = c == SENSOR_CHAN_AMBIENT_TEMP ? (struct sensor_value){23, 500000} : (struct sensor_value){34, 250000};
 return 0;
}
int main(void)
{
 int32_t t = -1, h = -1;
 assert(environment_read(&t, &h) == -ENODEV);
 assert(calls[0] == 1 && calls[1] == 1 && t == -1 && h == -1);
 init_result[1] = 0; now = 4999;
 assert(environment_read(&t, &h) == -ENODEV);
 assert(calls[0] == 1 && calls[1] == 1);
 now = 5000;
 assert(!environment_read(&t, &h));
 assert(sampled == &fake_77 && t == 23500 && h == 34250);
 assert(calls[0] == 2 && calls[1] == 2 && states[0].init_res == EIO);
 now = 20000;
 assert(!environment_read(&t, &h));
 assert(calls[0] == 2 && calls[1] == 2); /* No reset of healthy sensor. */
 fetch_result = -EIO; t = h = -7;
 assert(environment_read(&t, &h) == -EIO && t == -7 && h == -7);
 assert(!device_is_ready(&fake_77));
 /* Runtime failure must trigger reinitialization, not just retry fetching
  * against a stale boot-time ready flag. Failed init remains rate limited. */
 init_result[1] = -EIO;
 now = 20001;
 assert(environment_read(&t, &h) == -ENODEV);
 assert(calls[0] == 3 && calls[1] == 3);
 now = 24999;
 assert(environment_read(&t, &h) == -ENODEV);
 assert(calls[0] == 3 && calls[1] == 3);
 init_result[1] = 0; fetch_result = 0; now = 25001;
 assert(!environment_read(&t, &h));
 assert(device_is_ready(&fake_77) && calls[1] == 4);
 t = h = -7;
 fetch_result = 0; humidity_result = -EIO;
 assert(environment_read(&t, &h) == -EIO && t == -7 && h == -7);
 humidity_result = 0;
 fetch_result = -ETIMEDOUT;
 assert(environment_read(&t, &h) == -ETIMEDOUT && !device_is_ready(&fake_77));
 fetch_result = 0; init_result[0] = 0; now = 30001;
 assert(!environment_read(&t, &h));
 assert(sampled == &fake_76 && calls[0] == 5 && calls[1] == 4);
 puts("environment recovery tests passed");
}
