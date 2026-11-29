#include <assert.h>
#include <string.h>
#include "readings.h"
#include <cJSON.h>
static int64_t uptime = 1000;
static struct dryspool_sample snapshot = {.uptime_ms=1000,.env_valid=true,.fan_valid=true};
static struct fan_request queued;
static int queued_count, nfc_count;
static char report[4097];
int64_t k_uptime_get(void) { return uptime; }
int date_time_now(int64_t *ms) { *ms=100000+uptime; return 0; }
int date_time_uptime_to_unix_time_ms(int64_t *ms) { *ms+=100000; return 0; }
bool dryspool_read_latest(struct dryspool_sample *out) { *out=snapshot; return true; }
void dryspool_queue_fan_request(struct fan_request q,int64_t deadline)
{ assert(deadline>uptime); queued=q; queued_count++; }
void nfc_shadow_command(const cJSON *cmd) { if(cmd) { assert(queued_count>0); nfc_count++; } }
int nfc_shadow_report(void) { return 0; }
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
  dryspool_shadow_sync();
  assert(strstr(report,"\"config\":{\"fan\"")); // MQTT receipt survives retransmit/reconnect
  cJSON_Delete(root);
  root=cJSON_Parse("{\"config\":{\"fan\":{\"mode\":\"off\",\"request\":43,\"expires\":100}}}");
  dryspool_shadow_command(root,true,false);
  assert(queued_count==1); // old desired command cannot execute
  cJSON_Delete(root);
  return 0;
}
