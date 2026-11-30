#include <assert.h>
#include "readings.h"
static int64_t now;
static int wakes, reports;
int64_t k_uptime_get(void) { return now; }
void fan_control_wake(void) { wakes++; }
void dryspool_cloud_notify(void) { reports++; }
#include "../src/readings.c"
int main(void)
{
  struct dryspool_sample sensor = {.env_valid=true,.humidity_mpct=35000,.grams_valid=true,.filament_g=476};
  struct dryspool_sample out;
  assert(!dryspool_read_latest(&out));
  now=1000; dryspool_publish_sample(&sensor);
  assert(reports==1);
  dryspool_queue_fan_request((struct fan_request){FAN_ON,42},2000);
  assert(wakes==1);
  struct fan_request request=dryspool_get_fan_request();
  assert(request.id==42 && request.mode==FAN_ON);
  now=1500; dryspool_publish_fan(request,true,true);
  assert(reports==2);
  assert(dryspool_read_latest(&out));
  assert(out.fan_request.id==42 && out.fan_on && out.fan_valid);
  assert(out.uptime_ms==1000 && out.filament_g==476); // fan ACK cannot refresh old weight
  dryspool_publish_fan(request,true,true);
  assert(reports==2); // identical result does not flood transport
  now=1800; dryspool_publish_sample(&sensor); // sensor started before command
  dryspool_read_latest(&out);
  assert(out.fan_request.id==42 && out.fan_on); // stale sensor struct cannot revert GPIO state
  dryspool_queue_fan_request((struct fan_request){FAN_OFF,43},1900);
  now=2000; request=dryspool_get_fan_request();
  assert(request.id==42); // expired request does not execute or reset manual mode
  dryspool_publish_fan(request,false,true);
  dryspool_read_latest(&out);
  assert(!out.fan_valid && out.uptime_ms==1800);
  sensor.grams_valid=false; sensor.filament_g=0;
  now=2500; dryspool_publish_sample(&sensor); dryspool_read_latest(&out);
  assert(!out.grams_valid && out.last_weight_valid);
  assert(out.last_weight_g==476 && out.last_weight_ms==1800);
  return 0;
}
