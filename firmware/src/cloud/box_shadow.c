#include <cJSON.h>
#include <date_time.h>
#include <errno.h>
#ifdef CONFIG_NRF_CLOUD_COAP
#include <net/nrf_cloud_coap.h>
#endif
#include "transport.h"
#include <stdio.h>
#include <string.h>
#include <zephyr/app_version.h>
#include <zephyr/kernel.h>

#include "telemetry.h"
#ifdef CONFIG_DRYSPOOL_NFC
#include "nfc_shadow.h"
#endif
#include "ota/memfault_update.h"

/* The cloud worker owns the report buffer; MQTT callbacks can queue fan commands. */
static char buffer[4097];
static const char *const modes[] = {"auto", "on", "off"};
static struct fan_request command;
static uint32_t expires;
static K_MUTEX_DEFINE(fan_command_lock);

static const cJSON *fan_config(const cJSON *root)
{
	return cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "config"),
						"fan");
}

static bool positive_integer(const cJSON *item, uint32_t max)
{
	return cJSON_IsNumber(item) && item->valuedouble >= 1 && item->valuedouble <= max &&
	       (double)(uint32_t)item->valuedouble == item->valuedouble;
}

void dryspool_shadow_command(const cJSON *root, bool fan_changed, bool nfc_changed)
{
	k_mutex_lock(&fan_command_lock, K_FOREVER);
	const cJSON *fan = fan_changed ? fan_config(root) : NULL;
	const cJSON *mode = cJSON_GetObjectItemCaseSensitive(fan, "mode");
	const cJSON *id = cJSON_GetObjectItemCaseSensitive(fan, "request");
	const cJSON *until = cJSON_GetObjectItemCaseSensitive(fan, "expires");
	int64_t now;
	if (cJSON_IsString(mode) && positive_integer(id, INT32_MAX) &&
	    positive_integer(until, UINT32_MAX) && id->valueint != command.id && !date_time_now(&now)) {
		int64_t remaining = (int64_t)until->valuedouble * 1000 - now;
		for (int i = FAN_AUTO; remaining > 0 && remaining <= 60000 && i <= FAN_OFF;
		     i++) {
			if (!strcmp(mode->valuestring, modes[i])) {
				command =
					(struct fan_request){.mode = i, .id = id->valueint};
				expires = (uint32_t)until->valuedouble;
				dryspool_queue_fan_request(command,
							   k_uptime_get() + remaining);
				break;
			}
		}
	}
	k_mutex_unlock(&fan_command_lock);
#ifdef CONFIG_DRYSPOOL_NFC
	if (nfc_changed) {
		const cJSON *config = cJSON_GetObjectItemCaseSensitive(root, "config");
		nfc_shadow_command(cJSON_GetObjectItemCaseSensitive(config, "nfc"));
	}
#endif
}

#ifdef CONFIG_NRF_CLOUD_COAP
static int get_shadow(bool delta, cJSON **result)
{
	size_t len = sizeof(buffer) - 1;
	*result = NULL;
	int rc = nrf_cloud_coap_shadow_get(buffer, &len, delta, COAP_CONTENT_FORMAT_APP_JSON);
	if (rc || len == 0) {
		return rc;
	}
	buffer[len] = 0;
	*result = cJSON_Parse(buffer);
	return *result ? 0 : -EBADMSG;
}

static int receive_command(void)
{
	cJSON *root;
	int rc = get_shadow(true, &root);
	bool fan_changed = fan_config(root) != NULL;
	bool changed = fan_changed;
#ifdef CONFIG_DRYSPOOL_NFC
	const cJSON *config = cJSON_GetObjectItemCaseSensitive(root, "config");
	bool nfc_changed = cJSON_GetObjectItemCaseSensitive(config, "nfc") != NULL;
	changed |= nfc_changed;
#endif
	cJSON_Delete(root);
	if (rc || !changed) {
		return rc;
	}

	/* A delta can contain just the new ID when the mode is unchanged. */
	rc = get_shadow(false, &root);
	if (!rc) {
		dryspool_shadow_command(root, fan_changed,
#ifdef CONFIG_DRYSPOOL_NFC
					 nfc_changed
#else
					 false
#endif
		);
	}
	cJSON_Delete(root);
	return rc;
}

#endif

int dryspool_shadow_sync(void)
{
	int rc;
#ifdef CONFIG_NRF_CLOUD_COAP
	rc = receive_command();
	if (rc) { return rc; }
#endif
	int nfc_rc = 0;
#ifdef CONFIG_DRYSPOOL_NFC
	nfc_rc = nfc_shadow_report();
#endif
	struct dryspool_sample s;
	if (!dryspool_read_latest(&s) || !dryspool_sample_is_fresh(&s, k_uptime_get())) {
		return nfc_rc;
	}
	int64_t ts = s.uptime_ms;
	if (date_time_uptime_to_unix_time_ms(&ts)) {
		return nfc_rc;
	}
	k_mutex_lock(&fan_command_lock, K_FOREVER);
	struct fan_request ack_command = command;
	uint32_t ack_expires = expires;
	k_mutex_unlock(&fan_command_lock);
	char ack[120] = "";
	if (ack_expires && s.fan_valid && s.fan_request.id == ack_command.id &&
	    s.fan_request.mode == ack_command.mode) {
		snprintf(ack, sizeof(ack),
			 ",\"config\":{\"fan\":{\"mode\":\"%s\",\"request\":%d,\"expires\":%u}}",
			 modes[ack_command.mode], ack_command.id, ack_expires);
	}
	char nfc_stamp[48] = "";
#ifdef CONFIG_DRYSPOOL_NFC
	snprintf(nfc_stamp, sizeof(nfc_stamp), "\"nfc_ms\":%lld,", (long long)ts);
#endif
	int n = snprintf(
		buffer, sizeof(buffer),
		"{\"dryspool\":{%s\"fan_api\":1,\"sample_ms\":%lld,\"env_valid\":%s,\"temperature_"
		"mc\":%d,"
		"\"humidity_mpct\":%d,\"grams_valid\":%s,\"filament_g\":%d,\"fan_valid\":%s,"
		"\"fan_on\":%s,\"mode\":\"%s\",\"request\":%d,\"firmware\":\"%s\",\"ota\":\"%s\"}%"
		"s}",
		nfc_stamp, (long long)ts, s.env_valid ? "true" : "false", s.temperature_mc, s.humidity_mpct,
		s.grams_valid ? "true" : "false", s.filament_g, s.fan_valid ? "true" : "false",
		s.fan_on ? "true" : "false", modes[s.fan_request.mode], s.fan_request.id,
		APP_VERSION_EXTENDED_STRING, memfault_fota_phase(), ack);
	if (n < 0 || n >= sizeof(buffer)) {
		return -ENOBUFS;
	}
	rc = dryspool_cloud_report(buffer);
	if (!rc && ack[0]) {
#ifdef CONFIG_NRF_CLOUD_COAP
		k_mutex_lock(&fan_command_lock, K_FOREVER);
		if (command.id == ack_command.id) { expires = 0; }
		k_mutex_unlock(&fan_command_lock);
#endif
		/* MQTT send success is not cloud receipt: retain ACK for reconnect. */
	}
	return rc ? rc : nfc_rc;
}
