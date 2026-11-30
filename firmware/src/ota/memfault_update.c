/* Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <zephyr/dfu/mcuboot.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <memfault/components.h>
#include <net/fota_download.h>
#include <date_time.h>
#include <errno.h>
#include <zephyr/random/random.h>
#include "cloud/transport.h"

#include "ota/memfault_update.h"
#include "cloud/cloud_session.h"
#include "ota/update_reboot.h"

LOG_MODULE_REGISTER(memfault_update, CONFIG_WIFI_NRF_CLOUD_LOG_LEVEL);

enum phase { IDLE, TRANSFERRING, RESTARTING, FAILED, QUEUED, CHECKING, UP_TO_DATE };
static atomic_t phase, active;
static K_MUTEX_DEFINE(request_lock);
static K_SEM_DEFINE(request_ready, 0, 1);
static struct web_fota_status web;
static int64_t retry_at;

const char *memfault_fota_phase(void)
{
 static const char *const names[] = {"idle", "transferring", "restarting", "failed",
                                    "queued", "checking", "up_to_date"};
 return names[atomic_get(&phase)];
}

void memfault_fota_status(struct web_fota_status *out)
{
 k_mutex_lock(&request_lock, K_FOREVER);
 if (!web.boot) web.boot = sys_rand32_get() ?: 1;
 *out = web;
 k_mutex_unlock(&request_lock);
}

/* Serialize web, shell and periodic checks: the SDK owns a shared download URL.
 * The active reservation is retained throughout a download, not just its start. */
#ifdef CONFIG_SAMPLE_MEMFAULT_FOTA
int __real_memfault_zephyr_fota_start(void);
static int start_reserved(void)
{
 atomic_set(&phase, CHECKING);
 dryspool_cloud_notify();
 int rc = __real_memfault_zephyr_fota_start();
 k_mutex_lock(&request_lock,K_FOREVER);
 if (rc <= 0 || atomic_get(&phase)==CHECKING) web.error = rc < 0 ? rc : 0;
 if (rc <= 0) {
  atomic_set(&phase, rc < 0 ? FAILED : UP_TO_DATE);
  retry_at = k_uptime_get() + 5000;
  atomic_clear(&active);
 } else {
  atomic_cas(&phase, CHECKING, TRANSFERRING);
 }
 k_mutex_unlock(&request_lock);
 dryspool_cloud_notify();
 return rc;
}
int __wrap_memfault_zephyr_fota_start(void)
{
 k_mutex_lock(&request_lock,K_FOREVER);
 bool ready = boot_is_img_confirmed() && k_uptime_get() >= retry_at && atomic_cas(&active,0,1);
 k_mutex_unlock(&request_lock);
 return ready ? start_reserved() : -EBUSY;
}

int memfault_fota_request(int request, uint32_t expires, uint32_t boot)
{
 struct web_fota_status state;
 memfault_fota_status(&state);
 int64_t now;
 if (request <= 0 || boot != state.boot || date_time_now(&now)) return -EINVAL;
 int64_t left = (int64_t)expires * 1000 - now;
 if (left <= 0 || left > 60000) return -ETIMEDOUT;
 k_mutex_lock(&request_lock,K_FOREVER);
 if (request == web.request) { k_mutex_unlock(&request_lock); return 0; }
 if (!boot_is_img_confirmed() || !await_cloud_ready(K_NO_WAIT) ||
     k_uptime_get() < retry_at || !atomic_cas(&active,0,1)) {
  k_mutex_unlock(&request_lock); return -EBUSY;
 }
 web.request=request; web.expires=expires; web.error=0;
 atomic_set(&phase,QUEUED);
 k_mutex_unlock(&request_lock);
 k_sem_give(&request_ready);
 dryspool_cloud_notify();
 return 0;
}

static void process_request(void)
{
 struct web_fota_status state; memfault_fota_status(&state);
 int64_t now;
 int rc = date_time_now(&now);
 if (!rc && now >= (int64_t)state.expires*1000) rc=-ETIMEDOUT;
 if (!rc && !await_cloud_ready(K_NO_WAIT)) rc=-ENETDOWN;
 if (!rc) { (void)start_reserved(); return; }
 k_mutex_lock(&request_lock,K_FOREVER);
 web.error=rc; atomic_set(&phase,FAILED); atomic_clear(&active);
 retry_at=k_uptime_get()+5000;
 k_mutex_unlock(&request_lock);
 dryspool_cloud_notify();
}
static void web_fota_worker(void *a, void *b, void *c)
{
 ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
 for (;;) { k_sem_take(&request_ready,K_FOREVER); process_request(); }
}
K_THREAD_DEFINE(web_fota_thread,4096,web_fota_worker,NULL,NULL,NULL,14,0,0);
#endif

static void download_failed(int error)
{
 k_mutex_lock(&request_lock,K_FOREVER);
 web.error=error; atomic_set(&phase,FAILED);
 retry_at=k_uptime_get()+5000;
 atomic_clear(&active);
 k_mutex_unlock(&request_lock);
 dryspool_cloud_notify();
}

/* Custom FOTA download callback (enabled through CONFIG_MEMFAULT_FOTA_DOWNLOAD_CALLBACK_CUSTOM)
 * so that the sample can cleanly disconnect from nRF Cloud before rebooting to apply the update.
 */
void memfault_fota_download_callback(const struct fota_download_evt *evt)
{
	switch (evt->id) {
	case FOTA_DOWNLOAD_EVT_PROGRESS:
		atomic_set(&phase, TRANSFERRING);
		break;
	case FOTA_DOWNLOAD_EVT_FINISHED:
		atomic_set(&phase, RESTARTING);
		LOG_INF("FOTA update downloaded, rebooting to apply it");
		disconnect_cloud();
		reboot_after_update();
		break;
	case FOTA_DOWNLOAD_EVT_ERROR:
		LOG_ERR("FOTA download failed, cause: %d", evt->cause);
        download_failed(-EIO);
		break;
	case FOTA_DOWNLOAD_EVT_CANCELLED:
		LOG_ERR("FOTA download cancelled");
        download_failed(-ECANCELED);
		break;
	default:
		break;
	}
}

void memfault_confirm_running_image(void)
{
	/* Confirm the running image */
	if (!boot_is_img_confirmed()) {
		int err;

		LOG_INF("Confirming FOTA update image");

		err = boot_write_img_confirmed();
		if (err) {
			LOG_ERR("Failed to confirm FOTA update image, error: %d", err);
		}
	}
}
