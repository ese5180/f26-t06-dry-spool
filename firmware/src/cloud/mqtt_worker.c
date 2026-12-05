/* Opt-in MQTT transport. The SDK socket thread receives subscriptions; only this
 * worker runs application JSON/NFC work. No periodic shadow GET in this mode. */
#include <errno.h>
#include <string.h>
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
#define QUERY_FAILED BIT(7)
#define QUERY_RETRY_MS 5000
#define QUERY_MAX_ATTEMPTS 3
#define RETRY K_SECONDS(CONFIG_CLOUD_CONNECTION_RETRY_TIMEOUT_SECONDS)
static K_EVENT_DEFINE(events);
static K_MUTEX_DEFINE(inbox_lock);
/* Transfer ownership of the decoded subtree: never allocate a second JSON tree. */
static cJSON *inbox;
static struct net_mgmt_event_callback l4_cb;

/* Shadow reports can cause the cloud to resend the same unacknowledged delta
 * (including expired commands). Fetch full desired only for a changed command,
 * otherwise response -> report -> delta creates an unbounded query loop. */
static const char *const command_keys[] = {"fan", "nfc", "humidity", "fota", "filament"};
static struct {
	int request;
	uint64_t partial_hash;
	bool have_request, have_partial;
} command_seen[sizeof(command_keys)/sizeof(command_keys[0])];

static uint64_t hash_bytes(uint64_t hash, const void *data, size_t len)
{
	const unsigned char *p = data;
	while (len--) { hash = (hash ^ *p++) * UINT64_C(1099511628211); }
	return hash;
}
static uint64_t command_hash(const cJSON *item, uint64_t hash, unsigned depth)
{
	if (!item || depth > 16) { return hash; }
	int type = item->type & 255;
	hash = hash_bytes(hash, &type, sizeof(type));
	if (item->string) { hash = hash_bytes(hash, item->string, strlen(item->string) + 1); }
	if (cJSON_IsString(item) && item->valuestring) {
		hash = hash_bytes(hash, item->valuestring, strlen(item->valuestring) + 1);
	} else if (cJSON_IsNumber(item)) {
		hash = hash_bytes(hash, &item->valuedouble, sizeof(item->valuedouble));
	}
	for (const cJSON *child = item->child; child; child = child->next) {
		hash = command_hash(child, hash, depth + 1);
	}
	return hash;
}
static bool desired_query_needed(const cJSON *root, bool full_state)
{
	const cJSON *cfg = cJSON_GetObjectItemCaseSensitive(root, "config");
	bool changed = false;
	for (unsigned i = 0; i < sizeof(command_keys)/sizeof(command_keys[0]); ++i) {
		const cJSON *cmd = cJSON_GetObjectItemCaseSensitive(cfg, command_keys[i]);
		if (!cmd) { continue; }
		const cJSON *id = cJSON_GetObjectItemCaseSensitive(cmd, "request");
		if (cJSON_IsNumber(id) && id->valuedouble >= 1 &&
		    id->valuedouble <= INT32_MAX && id->valuedouble == id->valueint) {
			changed |= !command_seen[i].have_request || command_seen[i].request != id->valueint;
			command_seen[i].request = id->valueint;
			command_seen[i].have_request = true;
		} else if (!full_state) {
			/* A partial delta may omit an unchanged request ID. Remember its
			 * contents too; a different partial delta must still be fetched. */
			uint64_t hash = command_hash(cmd, UINT64_C(14695981039346656037), 0);
			changed |= !command_seen[i].have_partial || command_seen[i].partial_hash != hash;
			command_seen[i].partial_hash = hash;
			command_seen[i].have_partial = true;
		}
	}
	return changed;
}

void dryspool_cloud_notify(void) { k_event_post(&events, REPORT); }
bool await_cloud_ready(k_timeout_t timeout)
{
	return k_event_wait(&events, READY, false, timeout) &&
	       !k_event_test(&events, LOST | STOP);
}
static bool session_ready(void) { return await_cloud_ready(K_NO_WAIT); }
void disconnect_cloud(void)
{
	LOG_INF("MQTT stop requested");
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
		LOG_WRN("Network lost; ending MQTT session");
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
			if (desired_query_needed(s->delta->state.json, false)) {
				k_event_post(&events, QUERY);
			}
		} else if (s->type == NRF_CLOUD_OBJ_SHADOW_TYPE_TF && s->transform) {
			if (s->transform->is_err) {
				LOG_WRN("Desired-state transform error: %d", s->transform->error.code);
				k_event_post(&events, QUERY_FAILED);
				break;
			}
			/* SDK already detaches the wire-level "tf" wrapper when decoding. */
			cJSON *desired = cJSON_DetachItemFromObjectCaseSensitive(
				s->transform->result.obj.json, "dryspool");
			if (!desired) { break; } /* SDK pairing transform is unrelated. */
			if (!cJSON_IsObject(desired)) {
				cJSON_Delete(desired);
				LOG_WRN("Desired-state result is not an object");
				k_event_post(&events, QUERY_FAILED);
				break;
			}
			(void)desired_query_needed(desired, true);
			dryspool_shadow_command(desired, true, false);
			k_mutex_lock(&inbox_lock, K_FOREVER);
			cJSON *old = inbox;
			inbox = desired;
			k_mutex_unlock(&inbox_lock);
			cJSON_Delete(old);
			k_event_post(&events, RECEIVED);
		}
		break;
	}
	default: break;
	}
}
static cJSON *take_desired(void)
{
	k_mutex_lock(&inbox_lock, K_FOREVER);
	cJSON *root = inbox;
	inbox = NULL;
	k_mutex_unlock(&inbox_lock);
	return root;
}

static void log_failure(const char *operation, int rc)
{
	LOG_WRN("%s failed: %d", operation, rc);
#if defined(CONFIG_SYS_HEAP_RUNTIME_STATS)
	extern struct k_heap _system_heap;
	struct sys_memory_stats stats;
	if (!sys_heap_runtime_stats_get(&_system_heap.heap, &stats)) {
		LOG_WRN("MQTT heap free=%zu allocated=%zu peak=%zu",
			stats.free_bytes, stats.allocated_bytes, stats.max_allocated_bytes);
	}
#endif
}

static bool transport_failed(int rc)
{
	return rc == -ENOTCONN || rc == -ENETDOWN || rc == -ECONNRESET ||
	       rc == -EPIPE || rc == -ETIMEDOUT;
}

/* Retry a failed query without tearing down a healthy transport. After three
 * attempts wait for a new command/reconnect rather than polling indefinitely. */
static void query_failed(unsigned *attempts, int64_t *retry_at)
{
	if (*attempts < QUERY_MAX_ATTEMPTS) {
		*retry_at = k_uptime_get() + QUERY_RETRY_MS;
		k_event_post(&events, QUERY);
	} else {
		LOG_WRN("Desired-state retries exhausted; MQTT remains connected");
		*attempts = 0;
		*retry_at = 0;
	}
}

static void run_session(void)
{
	const char *exit_reason = "transport or network lost";
	k_event_clear(&events, READY | QUERY | RECEIVED | QUERY_FAILED);
	cJSON_Delete(take_desired());
	memset(command_seen, 0, sizeof(command_seen));
	int rc = nrf_cloud_connect();
	if (rc) { log_failure("MQTT connect", rc); return; }
	uint32_t start = k_event_wait(&events, READY | LOST | STOP, false, K_SECONDS(60));
	if (!(start & READY) || !session_ready()) {
		exit_reason = "connection did not become ready";
		goto done;
	}
	memfault_zephyr_port_periodic_upload_enable(true);
	int64_t next_history = 0, query_deadline = 0, query_retry_at = 0, report_retry_at = 0;
	unsigned query_attempts = 0;
	while (session_ready()) {
		uint32_t work = k_event_test(&events, QUERY | RECEIVED | REPORT | QUERY_FAILED);
		if (work & RECEIVED) {
			k_event_clear(&events, RECEIVED);
			cJSON *root = take_desired();
			if (root) {
				query_deadline = 0;
				query_retry_at = 0;
				query_attempts = 0;
				dryspool_shadow_command(root, false, true);
				cJSON_Delete(root);
				LOG_INF("Desired-state response applied");
				work |= REPORT;
			}
		}
		if (work & QUERY_FAILED) {
			k_event_clear(&events, QUERY_FAILED);
			if (query_deadline) {
				query_deadline = 0;
				query_failed(&query_attempts, &query_retry_at);
			}
		}
		if (!query_deadline && (work & QUERY) && k_uptime_get() >= query_retry_at) {
			k_event_clear(&events, QUERY);
			query_attempts++;
			rc = nrf_cloud_shadow_transform_request("{\"dryspool\": $exists(state.desired) ? state.desired : {}}", 4096);
			if (rc) {
				log_failure("Desired-state request", rc);
				if (transport_failed(rc)) { exit_reason = "query transport failure"; break; }
				query_failed(&query_attempts, &query_retry_at);
			} else {
				query_deadline = k_uptime_get() + 15000;
			}
		}
		if ((work & REPORT) && k_uptime_get() >= report_retry_at) {
			k_event_clear(&events, REPORT);
			rc = dryspool_shadow_sync();
			if (rc) {
				log_failure("Shadow report", rc);
				if (transport_failed(rc)) { exit_reason = "report transport failure"; break; }
				report_retry_at = k_uptime_get() + QUERY_RETRY_MS;
				k_event_post(&events, REPORT);
			} else {
				report_retry_at = 0;
			}
		}
		int64_t now = k_uptime_get();
		if (now >= next_history) {
			rc = dryspool_telemetry_send_latest(session_ready);
			if (rc) {
				log_failure("Telemetry", rc);
				if (transport_failed(rc)) { exit_reason = "telemetry transport failure"; break; }
			}
			next_history = k_uptime_get() + CONFIG_SENSOR_SAMPLE_INTERVAL_SECONDS * 1000;
		}
		now = k_uptime_get();
		if (query_deadline && now >= query_deadline) {
			log_failure("Desired-state response timeout (MQTT retained)", -ETIMEDOUT);
			query_deadline = 0;
			query_failed(&query_attempts, &query_retry_at);
		}
		int64_t until = next_history;
		uint32_t mask = LOST | STOP | RECEIVED | QUERY_FAILED;
		if (query_deadline) {
			until = MIN(until, query_deadline);
		} else if (query_retry_at > now) {
			until = MIN(until, query_retry_at);
		} else {
			mask |= QUERY;
		}
		if (report_retry_at > now) {
			until = MIN(until, report_retry_at);
		} else {
			mask |= REPORT;
		}
		k_event_wait(&events, mask, false, K_MSEC(MAX(1, until - now)));
	}
 done:
	LOG_WRN("MQTT session ending: %s (events=0x%x)", exit_reason,
		k_event_test(&events, LINK | READY | LOST | STOP));
	memfault_zephyr_port_periodic_upload_enable(false);
	k_event_clear(&events, READY);
	(void)nrf_cloud_disconnect();
	cJSON_Delete(take_desired());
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
