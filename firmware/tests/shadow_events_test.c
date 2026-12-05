#include <assert.h>
#include <string.h>
#include "readings.h"
#include "ota/memfault_update.h"
#include "spool/profile.h"
#include <cJSON.h>
#include "nfc/scale_adapter.h"
static struct nfc_binding_status binding={.empty=true};
void nfc_manual_material(uint32_t mount_id, int material) { (void)mount_id; (void)material; }
void nfc_get_binding_status(struct nfc_binding_status *out) { *out=binding; }
static int64_t uptime = 1000;
static struct dryspool_sample snapshot = {.uptime_ms=1000,.env_valid=true,.fan_valid=true};
static struct fan_request queued;
static int queued_count, nfc_count;
static char report[4097];
static struct profile stored={.rh_off=30,.rh_on=40,.channel={{.zero=123,.span=456}}};
static int saves, save_error, wakes;
uint32_t profile_get(struct profile *p) { *p=stored; return 1; }
int profile_save(const struct profile *p,uint32_t revision) {
 assert(revision==1); assert(p->channel[0].zero==123 && p->channel[0].span==456);
 saves++; if(save_error) return save_error; stored=*p; return 0;
}
void fan_control_wake(void) { wakes++; }

int64_t k_uptime_get(void) { return uptime; }
int date_time_now(int64_t *ms) { *ms=100000+uptime; return 0; }
int date_time_uptime_to_unix_time_ms(int64_t *ms) { *ms+=100000; return 0; }
bool dryspool_read_latest(struct dryspool_sample *out) { *out=snapshot; return true; }
void dryspool_queue_fan_request(struct fan_request q,int64_t deadline)
{ assert(deadline>uptime); queued=q; queued_count++; }
void nfc_shadow_command(const cJSON *cmd) { if(cmd) { assert(queued_count>0); nfc_count++; } }
int nfc_shadow_report(void) { return 0; }
static int fota_count;
void memfault_fota_status(struct web_fota_status *out) { *out=(struct web_fota_status){.boot=123,.request=77}; }
int memfault_fota_request(int id,uint32_t expiry,uint32_t boot) { assert(id==77 && expiry==140 && boot==123); fota_count++; return 0; }
const char *memfault_fota_phase(void) { return "idle"; }
int dryspool_cloud_report(const char *json) { assert(strlen(json)<sizeof(report)); strcpy(report,json); return 0; }
#include "../src/cloud/box_shadow.c"
int main(void)
{
  cJSON *root=cJSON_Parse("{\"config\":{\"fan\":{\"mode\":\"on\",\"request\":42,\"expires\":140},\"nfc\":{\"op\":\"scan\"}}}");
  dryspool_shadow_command(root,true,true);
  assert(queued_count==1 && queued.id==42 && queued.mode==FAN_ON && nfc_count==1);
  dryspool_shadow_command(root,true,false);
  assert(queued_count==1); // duplicate desired state does not re-execute
  dryspool_shadow_sync();
  assert(!strstr(report,"\"config\"")); // receipt is not GPIO success
  snapshot.fan_request=queued; snapshot.fan_on=true;
  dryspool_shadow_sync();
  assert(strstr(report,"\"config\":{\"fan\""));
  assert(strstr(report,"\"sample_ms\":101000"));
  assert(strstr(report,"\"platform_empty\":true"));
  assert(strstr(report,"\"spool_bound\":false"));
  dryspool_shadow_sync();
  assert(strstr(report,"\"config\":{\"fan\"")); // MQTT receipt survives retransmit/reconnect
  cJSON_Delete(root);
  root=cJSON_Parse("{\"config\":{\"fan\":{\"mode\":\"off\",\"request\":43,\"expires\":100}}}");
  dryspool_shadow_command(root,true,false);
  assert(queued_count==1); // old desired command cannot execute
  cJSON_Delete(root);
  snapshot.grams_valid=false; snapshot.last_weight_valid=true;
  snapshot.last_weight_g=989; snapshot.last_weight_ms=900;
  dryspool_shadow_sync();
  assert(strstr(report,"\"grams_valid\":false"));
  assert(strstr(report,"\"last_weight_g\":989"));
  assert(strstr(report,"\"last_weight_ms\":100900"));
  assert(strstr(report,"\"tag_saved_g\":-1"));
  binding=(struct nfc_binding_status){.identified=true, .material_code=2, .color="#4466aa",
                                      .uid={4,1,2,3,4,5,6}};
  dryspool_shadow_sync();
  assert(strstr(report,"\"binding_api\":2"));
  assert(strstr(report,"\"identified\":true"));
  assert(strstr(report,"\"tag_color\":\"#4466aa\""));
  assert(strstr(report,"\"tag_material\":1"));
  assert(strstr(report,"\"bound_uid\":\"04010203040506\""));
  assert(strstr(report,"\"spool_bound\":false"));
  assert(strstr(report,"\"grams_valid\":false"));
  binding=(struct nfc_binding_status){.bound=true,.tag_remaining_g=620,.nominal_g=1000,.empty_g=200};
  snapshot.grams_valid=true; snapshot.filament_g=570;
  dryspool_shadow_sync();
  assert(strstr(report,"\"tag_saved_g\":620"));
  assert(strstr(report,"\"bound_nominal_g\":1000"));
  assert(strstr(report,"\"bound_empty_g\":200"));
  assert(strstr(report,"\"filament_g\":570"));
  root=cJSON_Parse("{\"config\":{\"humidity\":{\"custom\":true,\"off\":35,\"on\":45,\"request\":91,\"expires\":140}}}");
  dryspool_shadow_command(root,false,false); assert(saves==0);
  dryspool_shadow_sync(); assert(saves==1 && stored.rh_off==35 && stored.rh_on==45 && wakes==1);
  assert(stored.custom_rh==1 && strstr(report,"\"rh_source\":\"custom\""));
  assert(strstr(report,"\"humidity_request\":91")); assert(strstr(report,"\"humidity_error\":0"));
  dryspool_shadow_command(root,false,false); dryspool_shadow_sync(); assert(saves==1); cJSON_Delete(root);
  root=cJSON_Parse("{\"config\":{\"humidity\":{\"custom\":true,\"off\":60,\"on\":50,\"request\":92,\"expires\":140}}}");
  dryspool_shadow_command(root,false,false); dryspool_shadow_sync(); assert(saves==1); cJSON_Delete(root);
  root=cJSON_Parse("{\"config\":{\"humidity\":{\"custom\":true,\"off\":20,\"on\":30,\"request\":93,\"expires\":140}}}");
  save_error=-5; dryspool_shadow_command(root,false,false); dryspool_shadow_sync();
  assert(stored.rh_off==35 && stored.rh_on==45); assert(strstr(report,"\"humidity_error\":-5")); cJSON_Delete(root);
  const char *commands[]={
    "{\"config\":{\"fota\":{\"op\":\"install\",\"request\":77,\"expires\":140,\"boot\":123}}}",
    "{\"config\":{\"fota\":{\"op\":\"erase\",\"request\":77,\"expires\":140,\"boot\":123}}}",
    "{\"config\":{\"fota\":{\"op\":\"install\",\"request\":77.5,\"expires\":140,\"boot\":123}}}",
    "{\"config\":{\"fota\":{\"op\":\"install\",\"request\":77,\"expires\":140}}}"};
  for(unsigned i=0;i<sizeof(commands)/sizeof(commands[0]);i++) { root=cJSON_Parse(commands[i]); dryspool_shadow_command(root,false,false); cJSON_Delete(root); }
  assert(fota_count==1); dryspool_shadow_sync();
  assert(strstr(report,"\"ota_api\":1")); assert(strstr(report,"\"ota_boot\":123"));
  assert(strstr(report,"\"ota_request\":77"));
  return 0;
}
