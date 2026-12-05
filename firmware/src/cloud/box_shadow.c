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
#include "spool/profile.h"
#include "control/fan_worker.h"
#include "control/fan_limits.h"
#ifdef CONFIG_DRYSPOOL_NFC
#include "nfc_shadow.h"
#include "nfc/scale_adapter.h"
#endif
#include "ota/memfault_update.h"

/* The cloud worker owns the report buffer; MQTT callbacks can queue fan commands. */
static char buffer[4097];
static const char *const modes[] = {"auto", "on", "off"};
static struct fan_request command;
static uint32_t expires;
static K_MUTEX_DEFINE(fan_command_lock);
static K_MUTEX_DEFINE(humidity_lock);
struct humidity_command { int off, on, request; uint32_t expires; bool custom; };
static struct humidity_command humidity_pending, humidity_ack;
static int humidity_error;

static void humidity_command_receive(const cJSON *root)
{
 const cJSON *cfg=cJSON_GetObjectItemCaseSensitive(root,"config");
 const cJSON *h=cJSON_GetObjectItemCaseSensitive(cfg,"humidity");
 const cJSON *custom=cJSON_GetObjectItemCaseSensitive(h,"custom");
 const cJSON *off=cJSON_GetObjectItemCaseSensitive(h,"off");
 const cJSON *on=cJSON_GetObjectItemCaseSensitive(h,"on");
 const cJSON *id=cJSON_GetObjectItemCaseSensitive(h,"request");
 const cJSON *until=cJSON_GetObjectItemCaseSensitive(h,"expires");
 int64_t now;
 if (!cJSON_IsBool(custom) || !cJSON_IsNumber(off) || !cJSON_IsNumber(on) || !cJSON_IsNumber(id) || !cJSON_IsNumber(until) ||
     off->valuedouble<0 || on->valuedouble>100 || off->valuedouble>=on->valuedouble ||
     off->valuedouble!=(int)off->valuedouble || on->valuedouble!=(int)on->valuedouble ||
     id->valuedouble<1 || id->valuedouble>INT32_MAX || id->valuedouble!=(int)id->valuedouble ||
     until->valuedouble<1 || until->valuedouble>UINT32_MAX || until->valuedouble!=(uint32_t)until->valuedouble ||
     date_time_now(&now)) return;
 int64_t left=(int64_t)until->valuedouble*1000-now;
 if (left<=0 || left>60000) return;
 k_mutex_lock(&humidity_lock,K_FOREVER);
 if (id->valueint!=humidity_ack.request && id->valueint!=humidity_pending.request)
  humidity_pending=(struct humidity_command){off->valueint,on->valueint,id->valueint,(uint32_t)until->valuedouble,cJSON_IsTrue(custom)};
 k_mutex_unlock(&humidity_lock);
}

/* Cloud worker only: never write flash in the MQTT receive callback. */
static void humidity_apply(void)
{
 k_mutex_lock(&humidity_lock,K_FOREVER);
 struct humidity_command q=humidity_pending;
 bool todo=q.request && q.request!=humidity_ack.request;
 k_mutex_unlock(&humidity_lock);
 if (!todo) return;
 struct profile p; uint32_t revision=profile_get(&p);
 int64_t now; int rc=0;
 if (date_time_now(&now) || now>=(int64_t)q.expires*1000) rc=-ETIMEDOUT;
 else if (!revision) rc=-EAGAIN;
 else if (p.rh_off!=q.off || p.rh_on!=q.on || p.custom_rh!=q.custom) {
  p.rh_off=q.off; p.rh_on=q.on; p.custom_rh=q.custom;
  rc=profile_save(&p,revision);
 }
 if (!rc) fan_control_wake();
 k_mutex_lock(&humidity_lock,K_FOREVER);
 humidity_ack=q; humidity_error=rc;
 k_mutex_unlock(&humidity_lock);
}

#ifdef CONFIG_SAMPLE_MEMFAULT_FOTA
static void fota_command_receive(const cJSON *root)
{
 const cJSON *f=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root,"config"),"fota");
 const cJSON *op=cJSON_GetObjectItemCaseSensitive(f,"op");
 const cJSON *id=cJSON_GetObjectItemCaseSensitive(f,"request");
 const cJSON *until=cJSON_GetObjectItemCaseSensitive(f,"expires");
 const cJSON *boot=cJSON_GetObjectItemCaseSensitive(f,"boot");
 if (!cJSON_IsString(op) || strcmp(op->valuestring,"install") ||
     !cJSON_IsNumber(id) || id->valuedouble<1 || id->valuedouble>INT32_MAX || id->valuedouble!=id->valueint ||
     !cJSON_IsNumber(until) || until->valuedouble<1 || until->valuedouble>UINT32_MAX || until->valuedouble!=(uint32_t)until->valuedouble ||
     !cJSON_IsNumber(boot) || boot->valuedouble<1 || boot->valuedouble>UINT32_MAX || boot->valuedouble!=(uint32_t)boot->valuedouble) return;
 (void)memfault_fota_request(id->valueint,(uint32_t)until->valuedouble,(uint32_t)boot->valuedouble);
}
#endif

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
 humidity_command_receive(root);
#ifdef CONFIG_SAMPLE_MEMFAULT_FOTA
 fota_command_receive(root);
#endif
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
		#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
		const cJSON *profile = cJSON_GetObjectItemCaseSensitive(config,"filament");
		const cJSON *mount = cJSON_GetObjectItemCaseSensitive(profile,"mountId");
		const cJSON *type = cJSON_GetObjectItemCaseSensitive(profile,"materialType");
		if (positive_integer(mount,INT32_MAX) && cJSON_IsNumber(type) &&
		    type->valuedouble==type->valueint && type->valueint>=-1 && type->valueint<=65535)
			nfc_manual_material(mount->valueint,type->valueint);
#endif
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
	bool changed = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "config"), "fota") != NULL || fan_changed || cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "config"), "humidity") != NULL;
#ifdef CONFIG_DRYSPOOL_NFC
	const cJSON *config = cJSON_GetObjectItemCaseSensitive(root, "config");
	bool nfc_changed = cJSON_GetObjectItemCaseSensitive(config, "nfc") || cJSON_GetObjectItemCaseSensitive(config,"filament");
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
	humidity_apply();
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
 char ack[400] = "", fan_ack[120] = "", humidity_fields[180] = "";
 k_mutex_lock(&humidity_lock,K_FOREVER);
 struct humidity_command h=humidity_ack; int h_error=humidity_error;
 k_mutex_unlock(&humidity_lock);
 struct profile humidity_profile; uint32_t humidity_ready=profile_get(&humidity_profile);
 if (h.request) snprintf(humidity_fields,sizeof(humidity_fields),
  "\"humidity\":{\"off\":%d,\"on\":%d,\"request\":%d,\"expires\":%u,\"custom\":%s}",h.off,h.on,h.request,h.expires,h.custom?"true":"false");
	if (ack_expires && s.fan_valid && s.fan_request.id == ack_command.id &&
	    s.fan_request.mode == ack_command.mode) {
		snprintf(fan_ack, sizeof(fan_ack),
    "\"fan\":{\"mode\":\"%s\",\"request\":%d,\"expires\":%u}",
			 modes[ack_command.mode], ack_command.id, ack_expires);
	}
 if (fan_ack[0] || humidity_fields[0]) snprintf(ack,sizeof(ack),",\"config\":{%s%s%s}",
  fan_ack,fan_ack[0] && humidity_fields[0] ? "," : "",humidity_fields);
 struct fan_limits effective=current_fan_limits(&humidity_profile);
 char humidity_report[260];
 snprintf(humidity_report,sizeof(humidity_report),
  "\"humidity_api\":%d,\"rh_off\":%d,\"rh_on\":%d,\"custom_off\":%d,\"custom_on\":%d,\"rh_source\":\"%s\",\"humidity_request\":%d,\"humidity_error\":%d,",
  humidity_ready ? 2 : 0,effective.off,effective.on,humidity_profile.rh_off,humidity_profile.rh_on,effective.source,h.request,h_error);
 char fota_report[160]="";
#ifdef CONFIG_SAMPLE_MEMFAULT_FOTA
 struct web_fota_status fota; memfault_fota_status(&fota);
 snprintf(fota_report,sizeof(fota_report),"\"ota_api\":1,\"ota_boot\":%u,\"ota_request\":%d,\"ota_error\":%d,\"ota_expires\":%u,",
  fota.boot,fota.request,fota.error,fota.expires);
#endif
 char nfc_stamp[48] = "";
 char binding_report[400]="";
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
 struct nfc_binding_status binding; nfc_get_binding_status(&binding);
 snprintf(binding_report,sizeof(binding_report),
  "\"binding_api\":2,\"identified\":%s,\"tag_material\":%d,\"tag_color\":\"%s\",\"spool_bound\":%s,\"tag_present\":%s,\"spool_changing\":%s,\"platform_empty\":%s,\"mount_id\":%u,\"sync_ready\":%s,\"tag_saved_g\":%d,\"bound_nominal_g\":%d,\"bound_empty_g\":%d,\"tare_invalid\":%s,\"bound_uid\":\"%02x%02x%02x%02x%02x%02x%02x\",",
  binding.identified?"true":"false",binding.identified ? binding.material_code-1 : -1,binding.color,
  binding.bound?"true":"false",binding.present?"true":"false",binding.changing?"true":"false",binding.empty?"true":"false",
  binding.mount_id,binding.sync_ready?"true":"false",binding.bound ? binding.tag_remaining_g : -1,
  binding.bound && binding.nominal_g >= 0 && binding.nominal_g <= 65535 ? (int)(binding.nominal_g+0.5) : -1,
  binding.bound && binding.empty_g >= 0 && binding.empty_g <= 65535 ? (int)(binding.empty_g+0.5) : -1,
  binding.tare_invalid?"true":"false",
  binding.uid[0],binding.uid[1],binding.uid[2],binding.uid[3],binding.uid[4],binding.uid[5],binding.uid[6]);
#endif
#ifdef CONFIG_DRYSPOOL_NFC
	snprintf(nfc_stamp, sizeof(nfc_stamp), "\"nfc_ms\":%lld,", (long long)ts);
#endif
 char history[120] = "";
 int64_t weight_ts = s.last_weight_ms;
 if (s.last_weight_valid && !date_time_uptime_to_unix_time_ms(&weight_ts)) {
  snprintf(history, sizeof(history), "\"last_weight_g\":%d,\"last_weight_ms\":%lld,",
   s.last_weight_g, (long long)weight_ts);
 }
 int n = snprintf(
  buffer, sizeof(buffer),
		"{\"dryspool\":{%s%s%s%s%s\"fan_api\":1,\"sample_ms\":%lld,\"env_valid\":%s,\"temperature_"
		"mc\":%d,"
		"\"humidity_mpct\":%d,\"grams_valid\":%s,\"filament_g\":%d,\"fan_valid\":%s,"
		"\"fan_on\":%s,\"mode\":\"%s\",\"request\":%d,\"firmware\":\"%s\",\"ota\":\"%s\"}%"
		"s}",
		nfc_stamp, history, humidity_report, binding_report, fota_report, (long long)ts, s.env_valid ? "true" : "false", s.temperature_mc, s.humidity_mpct,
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
