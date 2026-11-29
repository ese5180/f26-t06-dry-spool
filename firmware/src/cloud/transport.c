#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <net/nrf_cloud.h>
#ifdef CONFIG_NRF_CLOUD_COAP
#include <net/nrf_cloud_coap.h>
#endif
#include "transport.h"

int dryspool_cloud_report(const char *json)
{
#ifdef CONFIG_NRF_CLOUD_COAP
	return nrf_cloud_coap_shadow_state_update(json);
#else
	/* Single application transport worker owns this buffer. */
	static char wrapped[4224];
	int n = snprintf(wrapped, sizeof(wrapped), "{\"state\":{\"reported\":%s}}", json);
	if (n < 0 || n >= sizeof(wrapped)) { return -ENOBUFS; }
	struct nrf_cloud_tx_data tx = {
		.data = {.ptr = wrapped, .len = n}, .topic_type = NRF_CLOUD_TOPIC_STATE,
		.qos = MQTT_QOS_1_AT_LEAST_ONCE,
	};
	return nrf_cloud_send(&tx);
#endif
}
int dryspool_cloud_sensor_send(const char *app_id, double value, int64_t timestamp)
{
#ifdef CONFIG_NRF_CLOUD_COAP
	return nrf_cloud_coap_sensor_send(app_id, value, timestamp, true);
#else
	char json[192];
	int n = snprintf(json, sizeof(json),
		"{\"appId\":\"%s\",\"messageType\":\"DATA\",\"data\":%.3f,\"ts\":%lld}",
		app_id, value, (long long)timestamp);
	if (n < 0 || n >= sizeof(json)) { return -ENOBUFS; }
	struct nrf_cloud_tx_data tx = {
		.data = {.ptr = json, .len = n}, .topic_type = NRF_CLOUD_TOPIC_MESSAGE,
		.qos = MQTT_QOS_1_AT_LEAST_ONCE,
	};
	return nrf_cloud_send(&tx);
#endif
}
