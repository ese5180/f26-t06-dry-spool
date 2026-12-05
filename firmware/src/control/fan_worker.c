/* GPIO ownership stays in this worker; neither cloud nor sensor I/O blocks it. */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "fan.h"
#include "fan_limits.h"
#include "fan_worker.h"
#include "spool/profile.h"

LOG_MODULE_REGISTER(dryspool_fan, LOG_LEVEL_INF);

static K_SEM_DEFINE(started, 0, 1);
static K_SEM_DEFINE(changed, 0, 1);
static struct k_spinlock lock;
static bool env_valid;
static int32_t humidity;
static int64_t observed;

void fan_control_start(void) { k_sem_give(&started); }
void fan_control_wake(void) { k_sem_give(&changed); }
void fan_control_environment(bool valid, int32_t humidity_mpct)
{
	k_spinlock_key_t key = k_spin_lock(&lock);
	env_valid = valid;
	humidity = humidity_mpct;
	observed = k_uptime_get();
	k_spin_unlock(&lock, key);
	fan_control_wake();
}

static void worker(void *a, void *b, void *c)
{
	k_sem_take(&started, K_FOREVER);
	bool on = false;
	for (;;) {
		/* Timeout only enforces stale-sensor fail-safe; commands wake immediately. */
		k_sem_take(&changed, K_SECONDS(10));
		k_spinlock_key_t key = k_spin_lock(&lock);
		bool valid = env_valid && k_uptime_get() - observed < 10000;
		int32_t rh = humidity;
		k_spin_unlock(&lock, key);
		struct profile p;
		profile_get(&p);
		struct fan_request request = dryspool_get_fan_request();
		struct fan_limits limits = current_fan_limits(&p);
		bool target = fan_mode_output(request.mode, on, valid, rh, limits.off, limits.on);
		bool applied = fan_apply(target) == 0;
		if (applied) {
			on = target;
			LOG_INF("Fan command: %s (%s), request %d", on ? "On" : "Off",
				request.mode == FAN_AUTO ? "Auto" : "Manual", request.id);
		} else {
			LOG_ERR("Fan output unavailable: GPIO command failed");
		}
		dryspool_publish_fan(request, applied, on);
	}
}
K_THREAD_DEFINE(fan_thread, 1536, worker, NULL, NULL, NULL, 4, 0, 0);
