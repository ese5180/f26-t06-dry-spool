/* Exercise the actual MQTT worker with deterministic time/SDK callbacks. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#define CONFIG_WIFI_NRF_CLOUD_LOG_LEVEL 3
#define CONFIG_CLOUD_CONNECTION_RETRY_TIMEOUT_SECONDS 30
#define CONFIG_SENSOR_SAMPLE_INTERVAL_SECONDS 60
#define CONFIG_APP_VERSION "test"
#include "../src/cloud/mqtt_worker.c"
static int64_t now, stop_at;
static int requests, reports, telemetry, disconnects, commands, report_error, telemetry_error;
static int query_error, response_mode, allocations, live_allocations;
static bool reject_alloc, upload, link_loss, recover_query, feedback;
static unsigned waits;
static void *allocate(size_t n)
{
	allocations++;
	if (reject_alloc)
		return NULL;
	void *p = malloc(n);
	if (p)
		live_allocations++;
	return p;
}
static void release(void *p)
{
	if (p)
		live_allocations--;
	free(p);
}
void test_log(const char *s, ...) { (void)s; }
int64_t k_uptime_get(void) { return now; }
void k_sleep(k_timeout_t n) { now += n; }
void memfault_zephyr_port_periodic_upload_enable(bool b) { upload = b; }
uint32_t k_event_wait(struct k_event *e, uint32_t mask, bool reset, k_timeout_t timeout)
{
	assert(!reset);
	++waits;
	assert(waits < 1000);
	if (e->bits & mask)
		return e->bits & mask;
	if (!timeout)
		return 0;
	now += timeout;
	if (recover_query && now >= 60000) {
		recover_query = false;
		response_mode = 1;
		k_event_post(e, QUERY);
	}
	if (now >= stop_at) {
		if (link_loss)
			link_changed(NULL, NET_EVENT_L4_DISCONNECTED, NULL);
		else
			k_event_post(e, STOP);
	}
	return e->bits & mask;
}
int nrf_cloud_connect(void)
{
	cloud_event(&(struct nrf_cloud_evt){.type = NRF_CLOUD_EVT_READY});
	return 0;
}
int nrf_cloud_disconnect(void)
{
	disconnects++;
	return 0;
}
void dryspool_shadow_command(const cJSON *p, bool fan, bool nfc)
{
	assert(cJSON_IsObject(p));
	if (nfc)
		commands++;
	(void)fan;
}
static void deliver_delta(const char *json)
{
	struct delta delta = {.state.json = cJSON_Parse(json)};
	assert(delta.state.json);
	struct nrf_cloud_obj_shadow_data s = {.type = NRF_CLOUD_OBJ_SHADOW_TYPE_DELTA,
					      .delta = &delta};
	cloud_event(&(struct nrf_cloud_evt){.type = NRF_CLOUD_EVT_RX_DATA_SHADOW, .shadow = &s});
	cJSON_Delete(delta.state.json);
}
int dryspool_shadow_sync(void)
{
	reports++;
	if (feedback)
		deliver_delta("{\"config\":{\"fan\":{\"request\":1}}}");
	return report_error;
}
int dryspool_telemetry_send_latest(bool (*ready)(void))
{
	assert(ready());
	telemetry++;
	return telemetry_error;
}
static void deliver(const char *json, bool error)
{
	struct transform tf = {.is_err = error, .error.code = 400};
	tf.result.obj.json = cJSON_Parse(json);
	assert(tf.result.obj.json);
	struct nrf_cloud_obj_shadow_data s = {.type = NRF_CLOUD_OBJ_SHADOW_TYPE_TF,
					      .transform = &tf};
	int count = allocations;
	reject_alloc = true;
	cloud_event(&(struct nrf_cloud_evt){.type = NRF_CLOUD_EVT_RX_DATA_SHADOW, .shadow = &s});
	reject_alloc = false;
	assert(allocations == count);	  /* callback ownership transfer allocates nothing */
	cJSON_Delete(tf.result.obj.json); /* SDK frees its wrapper after callback */
}
int nrf_cloud_shadow_transform_request(const char *s, size_t n)
{
	assert(strstr(s, "dryspool") && n == 4096);
	requests++;
	if (query_error)
		return query_error;
	if (response_mode == 1)
		deliver("{\"dryspool\":{\"config\":{\"fan\":{\"request\":1}}}}", false);
	if (response_mode == 2)
		deliver("{}", true);
	if (response_mode == 3)
		deliver("{\"dryspool\":null}", false);
	return 0;
}
static void reset(void)
{
	cJSON_Delete(take_desired());
	assert(live_allocations == 0);
	events.bits = LINK;
	now = 0;
	stop_at = 120000;
	requests = reports = telemetry = disconnects = commands = 0;
	query_error = report_error = telemetry_error = response_mode = 0;
	waits = 0;
	upload = false;
	link_loss = false;
	recover_query = false;
	feedback = false;
	memset(command_seen, 0, sizeof(command_seen));
}
static void run(void)
{
	run_session();
	assert(disconnects == 1 && !upload && !inbox && live_allocations == 0);
}
int main(void)
{
	cJSON_Hooks hooks = {allocate, release};
	cJSON_InitHooks(&hooks);
	reset();
	response_mode = 1;
	run();
	assert(commands == 1 && now >= stop_at && requests == 1);
	reset();
	response_mode = 1;
	feedback = true;
	run();
	assert(requests == 1 && now >= stop_at);
	reset();
	run();
	assert(requests == 3 && now >= stop_at && telemetry >= 2); /* response timeouts */
	reset();
	recover_query = true;
	run();
	assert(requests == 4 && commands == 1 && now >= stop_at);
	reset();
	response_mode = 2;
	run();
	assert(requests == 3 && now >= stop_at); /* transform errors */
	reset();
	response_mode = 3;
	run();
	assert(requests == 3 && now >= stop_at && !commands);
	reset();
	query_error = -ENOMEM;
	run();
	assert(requests == 3 && now >= stop_at);
	reset();
	response_mode = 1;
	report_error = -ENOMEM;
	run();
	assert(now >= stop_at && reports > 1 && reports <= 25);
	reset();
	response_mode = 1;
	telemetry_error = -ENOMEM;
	run();
	assert(now >= stop_at && telemetry >= 2);
	reset();
	report_error = -ENOTCONN;
	run();
	assert(now == 0); /* real transport failure */
	reset();
	query_error = -ECONNRESET;
	run();
	assert(now == 0);
	reset();
	telemetry_error = -EPIPE;
	run();
	assert(now == 0);
	reset();
	response_mode = 1;
	link_loss = true;
	run();
	assert(!(events.bits & LINK));
	reset();
	deliver("{\"dryspool\":{\"value\":1}}", false);
	deliver("{\"dryspool\":{\"value\":2}}", false); /* replace pending, free old */
	cJSON *root = take_desired();
	assert(cJSON_GetObjectItemCaseSensitive(root, "value")->valueint == 2);
	cJSON_Delete(root);
	deliver("{\"pairing\":{}}", false);
	assert(!inbox); /* unrelated SDK response */
	reset();
	deliver_delta("{\"config\":{\"fan\":{\"request\":7}}}");
	assert(events.bits & QUERY);
	k_event_clear(&events, QUERY);
	deliver_delta("{\"config\":{\"fan\":{\"request\":7}}}");
	assert(!(events.bits & QUERY));
	deliver_delta("{\"config\":{\"fan\":{\"request\":8}}}");
	assert(events.bits & QUERY);
	k_event_clear(&events, QUERY);
	deliver_delta("{\"config\":{\"nfc\":{\"request\":8}}}");
	assert(events.bits & QUERY);
	k_event_clear(&events, QUERY);
	deliver_delta("{\"config\":{\"fan\":{\"mode\":\"on\"}}}");
	assert(events.bits & QUERY);
	k_event_clear(&events, QUERY);
	deliver_delta("{\"config\":{\"fan\":{\"mode\":\"on\"}}}");
	assert(!(events.bits & QUERY));
	deliver_delta("{\"config\":{\"fan\":{\"mode\":\"off\"}}}");
	assert(events.bits & QUERY);
	assert(live_allocations == 0);
	puts("MQTT worker: ownership, low-memory, retry, delta deduplication, timeout, "
	     "transport-loss and stop tests passed");
}
