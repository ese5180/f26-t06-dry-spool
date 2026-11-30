/* Opt-in MQTT transport. The SDK socket thread receives subscriptions; only this
 * worker runs application JSON/NFC work. No periodic shadow GET in this mode. */
#include <errno.h>
#include <date_time.h>
#include <memfault/ports/zephyr/periodic_upload.h>
#include <net/nrf_cloud.h>
#include <net/nrf_cloud_codec.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/conn_mgr_connectivity.h>
#include <zephyr/net/conn_mgr_monitor.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/net_mgmt.h>
#include "cloud_session.h"
#include "telemetry.h"
#include "transport.h"
#if defined(CONFIG_SAMPLE_MEMFAULT_BUTTONS)
#include "diagnostics/memfault_buttons.h"
#endif

LOG_MODULE_REGISTER(dryspool_mqtt, CONFIG_WIFI_NRF_CLOUD_LOG_LEVEL);
#define LINK BIT(0)
#define LOST BIT(1)
#define READY BIT(2)
#define STOP BIT(3)
#define REPORT BIT(4)
#define QUERY BIT(5)
#define RECEIVED BIT(6)
#define RETRY K_SECONDS(CONFIG_CLOUD_CONNECTION_RETRY_TIMEOUT_SECONDS)
static K_EVENT_DEFINE(events);
static K_MUTEX_DEFINE(inbox_lock);
static char inbox[4097];
static struct net_mgmt_event_callback l4_cb;

void dryspool_cloud_notify(void) { k_event_post(&events, REPORT); }
bool await_cloud_ready(k_timeout_t timeout)
{
	return k_event_wait(&events, READY, false, timeout) &&
	       !k_event_test(&events, LOST | STOP);
}
static bool session_ready(void) { return await_cloud_ready(K_NO_WAIT); }
void disconnect_cloud(void)
{
	k_event_post(&events, STOP | LOST);
	k_event_clear(&events, READY);
	(void)nrf_cloud_disconnect();
}
static void link_changed(struct net_mgmt_event_callback *cb, uint64_t event,
			 struct net_if *iface)
{
	if (event == NET_EVENT_L4_CONNECTED) {
		LOG_INF("Network ready for MQTT");
		k_event_post(&events, LINK);
	} else if (event == NET_EVENT_L4_DISCONNECTED) {
		k_event_set_masked(&events, LOST, LINK | READY | LOST);
	}
}
static void cloud_event(const struct nrf_cloud_evt *evt)
{
	switch (evt->type) {
	case NRF_CLOUD_EVT_READY:
		LOG_INF("MQTT ready; subscribed to cloud commands");
		k_event_post(&events, READY | QUERY | REPORT);
		break;
	case NRF_CLOUD_EVT_TRANSPORT_DISCONNECTED:
	case NRF_CLOUD_EVT_TRANSPORT_CONNECT_ERROR:
	case NRF_CLOUD_EVT_ERROR:
		LOG_WRN("MQTT session event %d, status %d", evt->type, evt->status);
		k_event_clear(&events, READY);
		k_event_post(&events, LOST);
		break;
	case NRF_CLOUD_EVT_RX_DATA_SHADOW: {
		struct nrf_cloud_obj_shadow_data *s = evt->shadow;
		if (!s) { break; }
		if (s->type == NRF_CLOUD_OBJ_SHADOW_TYPE_DELTA && s->delta && !s->delta->is_err) {
			/* Complete fan deltas can execute even while the worker is doing NFC I/O.
			 * Partial deltas fall through to the one-shot full-state request below. */
			dryspool_shadow_command(s->delta->state.json, true, false);
			const cJSON *cfg = cJSON_GetObjectItemCaseSensitive(s->delta->state.json, "config");
			if (cJSON_GetObjectItemCaseSensitive(cfg, "fan") ||
			    cJSON_GetObjectItemCaseSensitive(cfg, "nfc") ||
                cJSON_GetObjectItemCaseSensitive(cfg, "humidity") ||
                cJSON_GetObjectItemCaseSensitive(cfg, "fota")) {
				/* Delta may omit unchanged mode/UID fields. Fetch full desired once. */
				k_event_post(&events, QUERY);
			}
		} else if (s->type == NRF_CLOUD_OBJ_SHADOW_TYPE_TF && s->transform) {
			if (s->transform->is_err) { k_event_post(&events, LOST); break; }
			/* SDK already detaches the wire-level "tf" wrapper when decoding. */
			const cJSON *desired = cJSON_GetObjectItemCaseSensitive(
				s->transform->result.obj.json, "dryspool");
			if (!desired) { break; } /* SDK pairing transform is unrelated. */
			dryspool_shadow_command(desired, true, false);
			k_mutex_lock(&inbox_lock, K_FOREVER);
			bool ok = cJSON_PrintPreallocated((cJSON *)desired, inbox, sizeof(inbox), false);
			k_mutex_unlock(&inbox_lock);
			k_event_post(&events, ok ? RECEIVED : LOST);
		}
		break;
	}
	default: break;
	}
}
static int receive_desired(void)
{
	k_mutex_lock(&inbox_lock, K_FOREVER);
	cJSON *root = cJSON_Parse(inbox);
	k_mutex_unlock(&inbox_lock);
	if (!root) { return -EBADMSG; }
	dryspool_shadow_command(root, false, true);
	cJSON_Delete(root);
	return 0;
}
static void run_session(void)
{
	k_event_clear(&events, READY | QUERY | RECEIVED);
	int rc = nrf_cloud_connect();
	if (rc) { LOG_WRN("MQTT connect failed: %d", rc); return; }
	uint32_t start = k_event_wait(&events, READY | LOST, false, K_SECONDS(60));
	if (!(start & READY) || !session_ready()) { goto done; }
	memfault_zephyr_port_periodic_upload_enable(true);
	int64_t next_history = 0, query_deadline = 0;
	while (session_ready()) {
		uint32_t work = k_event_test(&events, QUERY | RECEIVED | REPORT);
		if (work & RECEIVED) {
			k_event_clear(&events, RECEIVED);
			query_deadline = 0;
			if (receive_desired()) { break; }
			work |= REPORT;
		}
		if (!query_deadline && (work & QUERY)) {
			k_event_clear(&events, QUERY);
			rc = nrf_cloud_shadow_transform_request("{\"dryspool\": $exists(state.desired) ? state.desired : {}}", 4096);
			if (rc) { LOG_WRN("Desired-state request failed: %d", rc); break; }
			query_deadline = k_uptime_get() + 15000;
		}
		if (work & REPORT) {
			k_event_clear(&events, REPORT);
			rc = dryspool_shadow_sync();
			if (rc) { LOG_WRN("Shadow report failed: %d", rc); break; }
		}
		int64_t now = k_uptime_get();
		if (now >= next_history) {
			if (dryspool_telemetry_send_latest(session_ready)) { break; }
			next_history = k_uptime_get() + CONFIG_SENSOR_SAMPLE_INTERVAL_SECONDS * 1000;
		}
		now = k_uptime_get();
		if (query_deadline && now >= query_deadline) {
			LOG_WRN("Desired-state response timed out");
			break;
		}
		int64_t until = query_deadline ? MIN(query_deadline, next_history) : next_history;
		uint32_t mask = LOST | STOP | RECEIVED | REPORT;
		if (!query_deadline) { mask |= QUERY; }
		k_event_wait(&events, mask, false, K_MSEC(MAX(1, until - now)));
	}
 done:
	memfault_zephyr_port_periodic_upload_enable(false);
	k_event_clear(&events, READY);
	(void)nrf_cloud_disconnect();
}
static void worker(void *a, void *b, void *c)
{
	net_mgmt_init_event_callback(&l4_cb, link_changed,
		NET_EVENT_L4_CONNECTED | NET_EVENT_L4_DISCONNECTED);
	net_mgmt_add_event_callback(&l4_cb);
	const struct nrf_cloud_init_param init = {
		.event_handler = cloud_event, .application_version = CONFIG_APP_VERSION,
	};
	int rc;
	while ((rc = nrf_cloud_init(&init))) {
		LOG_WRN("MQTT initialization failed: %d", rc);
		k_sleep(RETRY);
	}
	LOG_INF("MQTT initialized; waiting for network and clock");
	conn_mgr_all_if_connect(true);
	conn_mgr_mon_resend_status();
	while (!k_event_test(&events, STOP)) {
		if (!k_event_wait(&events, LINK, false, RETRY)) {
			conn_mgr_all_if_connect(true);
			continue;
		}
		k_event_clear(&events, LOST);
		if (!k_event_test(&events, LINK)) { continue; }
		if (!date_time_is_valid()) {
			LOG_INF("Waiting for clock synchronization before MQTT TLS");
			date_time_update_async(NULL);
		}
		else { run_session(); }
		k_sleep(RETRY);
	}
}
K_THREAD_DEFINE(cloud_thread, CONFIG_CONNECTION_THREAD_STACK_SIZE, worker,
		NULL, NULL, NULL, 5, 0, 0);
#if defined(CONFIG_SAMPLE_MEMFAULT_BUTTONS)
static void button_worker(void *a, void *b, void *c) { memfault_buttons_thread_fn(); }
K_THREAD_DEFINE(button_thread, CONFIG_SAMPLE_MEMFAULT_BUTTONS_THREAD_STACK_SIZE,
		button_worker, NULL, NULL, NULL, 5, 0, 0);
#endif
