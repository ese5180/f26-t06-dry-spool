#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sensors/scale.h"

/* One completed pass of the local control loop. Missing data is explicitly
 * marked, so losing one sensor doesn't invalidate the other sensor's data.
 */
enum fan_mode { FAN_AUTO, FAN_ON, FAN_OFF };

struct fan_request {
	enum fan_mode mode;
	int32_t id;
};

struct dryspool_sample {
	struct fan_request fan_request;
	int64_t uptime_ms;
	int32_t temperature_mc;
	int32_t humidity_mpct;
	int32_t raw_counts[SCALE_CHANNELS];
	int32_t filament_g;
	int32_t last_weight_g;
	int64_t last_weight_ms; /* uptime of last confirmed reading; history, not current validity */
	bool last_weight_valid;
	bool env_valid;
	bool raw_valid;
	bool grams_valid;
	bool fan_valid;
	bool fan_on; /* GPIO command, not a tachometer reading */
};

/* Stamps the completed cycle with uptime and publishes it for other threads. */
void dryspool_publish_sample(struct dryspool_sample *sample);

/* Copies a consistent snapshot. False before the first pass completes. */
bool dryspool_read_latest(struct dryspool_sample *out);

/* Updates fan state without refreshing the age of sensor readings. */
void dryspool_publish_fan(struct fan_request request, bool valid, bool on);

void dryspool_queue_fan_request(struct fan_request request, int64_t deadline_ms);
struct fan_request dryspool_get_fan_request(void);
