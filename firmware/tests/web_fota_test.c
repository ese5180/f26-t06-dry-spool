#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <zephyr/kernel.h>
static int64_t clock_ms=10000;
static bool online=true,confirmed=true;
static int starts,notifies,reboots,disconnects,result;
int64_t k_uptime_get(void){return clock_ms;}
int date_time_now(int64_t *out){*out=1000000+clock_ms;return 0;}
uint32_t sys_rand32_get(void){return 1234567;}
bool boot_is_img_confirmed(void){return confirmed;}
int boot_write_img_confirmed(void){confirmed=true;return 0;}
bool await_cloud_ready(k_timeout_t t){(void)t;return online;}
void disconnect_cloud(void){disconnects++;}
void dryspool_cloud_notify(void){notifies++;}
void reboot_after_update(void){reboots++;}
int __real_memfault_zephyr_fota_start(void){starts++;return result;}
#include "../src/ota/memfault_update.c"
static uint32_t expiry(void){return (1000000+clock_ms)/1000+45;}
int main(void){
 struct web_fota_status s;memfault_fota_status(&s);assert(s.boot==1234567);
 assert(memfault_fota_request(1,expiry(),s.boot+1)==-EINVAL);
 assert(memfault_fota_request(1,1000,s.boot)==-ETIMEDOUT);
 assert(memfault_fota_request(1,expiry()+20,s.boot)==-ETIMEDOUT);
 online=false;assert(memfault_fota_request(1,expiry(),s.boot)==-EBUSY);online=true;
 confirmed=false;assert(memfault_fota_request(1,expiry(),s.boot)==-EBUSY);confirmed=true;
 assert(!memfault_fota_request(1,expiry(),s.boot));assert(starts==0);
 assert(!memfault_fota_request(1,expiry(),s.boot));assert(starts==0);
 assert(memfault_fota_request(2,expiry(),s.boot)==-EBUSY);
 assert(__wrap_memfault_zephyr_fota_start()==-EBUSY);
 process_request();assert(starts==1);assert(!strcmp(memfault_fota_phase(),"up_to_date"));
 assert(!memfault_fota_request(1,expiry(),s.boot));assert(starts==1);
 clock_ms+=6000;result=-EIO;
 assert(!memfault_fota_request(2,expiry(),s.boot));process_request();
 memfault_fota_status(&s);assert(s.request==2 && s.error==-EIO);assert(!strcmp(memfault_fota_phase(),"failed"));
 clock_ms+=6000;result=1;
 assert(!memfault_fota_request(3,expiry(),s.boot));process_request();
 assert(!strcmp(memfault_fota_phase(),"transferring"));
 assert(__wrap_memfault_zephyr_fota_start()==-EBUSY);
 assert(memfault_fota_request(4,expiry(),s.boot)==-EBUSY);
 struct fota_download_evt evt={.id=FOTA_DOWNLOAD_EVT_ERROR};memfault_fota_download_callback(&evt);
 clock_ms+=6000;assert(!memfault_fota_request(4,expiry(),s.boot));clock_ms+=46000;int before=starts;process_request();
 assert(starts==before);memfault_fota_status(&s);assert(s.error==-ETIMEDOUT);
 clock_ms+=6000;assert(!memfault_fota_request(5,expiry(),s.boot));online=false;process_request();
 memfault_fota_status(&s);assert(s.error==-ENETDOWN);assert(starts==before);online=true;
 clock_ms+=6000;assert(__wrap_memfault_zephyr_fota_start()==1);
 assert(memfault_fota_request(6,expiry(),s.boot)==-EBUSY);
 evt.id=FOTA_DOWNLOAD_EVT_FINISHED;memfault_fota_download_callback(&evt);
 assert(reboots==1 && disconnects==1);assert(!strcmp(memfault_fota_phase(),"restarting"));
 assert(memfault_fota_request(6,expiry(),s.boot)==-EBUSY);
 puts("web FOTA expiry, boot binding, idempotency, concurrency and download lifecycle tests passed");
}
