#include <zephyr/kernel.h>

#include "readings.h"
#include "control/fan_worker.h"
#ifdef CONFIG_DRYSPOOL_CLOUD
#include "cloud/cloud_session.h"
#endif

static void notify(void)
{
#ifdef CONFIG_DRYSPOOL_CLOUD
	dryspool_cloud_notify();
#endif
}

/* Only copy data under this lock. No I2C, flash, logging or network I/O. */
static struct k_spinlock sample_lock;
static struct dryspool_sample latest;
static bool have_sample;
static struct fan_request applied_request;
static bool applied_valid, applied_on;

bool dryspool_read_latest(struct dryspool_sample *out)
{
	k_spinlock_key_t key = k_spin_lock(&sample_lock);
	bool valid = have_sample;

	*out = latest;
	out->fan_request = applied_request;
	out->fan_valid = applied_valid;
	out->fan_on = applied_on;
	k_spin_unlock(&sample_lock, key);
	return valid;
}

void dryspool_publish_sample(struct dryspool_sample *sample)
{
	sample->uptime_ms = k_uptime_get();
	k_spinlock_key_t key = k_spin_lock(&sample_lock);

 if (sample->grams_valid) {
  sample->last_weight_g = sample->filament_g;
  sample->last_weight_ms = sample->uptime_ms;
  sample->last_weight_valid = true;
 } else {
  sample->last_weight_g = latest.last_weight_g;
  sample->last_weight_ms = latest.last_weight_ms;
  sample->last_weight_valid = latest.last_weight_valid;
 }
 latest = *sample;
	have_sample = true;
	sample->fan_request = applied_request;
	sample->fan_valid = applied_valid;
	sample->fan_on = applied_on;
	k_spin_unlock(&sample_lock, key);
	notify();
}

void dryspool_publish_fan(struct fan_request request, bool valid, bool on)
{
	k_spinlock_key_t key = k_spin_lock(&sample_lock);
	bool changed = request.id != applied_request.id || request.mode != applied_request.mode ||
		valid != applied_valid || on != applied_on;
	applied_request = request;
	applied_valid = valid;
	applied_on = on;
	k_spin_unlock(&sample_lock, key);
	if (changed) { notify(); }
}

static struct fan_request requested; /* Starts in automatic mode. */

static struct fan_request queued;
static int64_t deadline;

void dryspool_queue_fan_request(struct fan_request request, int64_t deadline_ms)
{
	k_spinlock_key_t key = k_spin_lock(&sample_lock);
	queued = request;
	deadline = deadline_ms;
	k_spin_unlock(&sample_lock, key);
	fan_control_wake();
}

struct fan_request dryspool_get_fan_request(void)
{
	k_spinlock_key_t key = k_spin_lock(&sample_lock);
	if (deadline && k_uptime_get() < deadline) {
		requested = queued;
	}
	deadline = 0;
	struct fan_request request = requested;
	k_spin_unlock(&sample_lock, key);
	return request;
}
