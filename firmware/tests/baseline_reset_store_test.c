#include "nfc/weight_baseline.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <sys/types.h>
static struct { char key[80]; unsigned char bytes[100]; size_t size; } slots[4];
static int slot(const char *key) {
 for(int i=0;i<4;i++)if(!strcmp(slots[i].key,key))return i;
 for(int i=0;i<4;i++)if(!slots[i].key[0]){strcpy(slots[i].key,key);return i;}
 assert(0);return -1;
}
ssize_t settings_load_one(const char *key,void *buf,size_t n) {
 int i=slot(key);if(!slots[i].size)return -ENOENT;
 assert(n>=slots[i].size);memcpy(buf,slots[i].bytes,slots[i].size);return slots[i].size;
}
int settings_save_one(const char *key,const void *buf,size_t n) {
 int i=slot(key);assert(n<=sizeof(slots[i].bytes));memcpy(slots[i].bytes,buf,n);slots[i].size=n;return 0;
}
int settings_delete(const char *key){slots[slot(key)].size=0;return 0;}
int main(void) {
 struct profile p={.channel={{.zero=20,.span=100,.reference_g=100,.tared=1},{.zero=30,.span=100,.reference_g=100,.tared=1}},.rh_off=35,.rh_on=40};
 const unsigned char a[7]={4,1,2,3,4,5,6},b[7]={4,1,2,3,4,5,7};
 struct weight_baseline first,other,got;
 assert(!weight_baseline_create(&first,a,1200,1000,1000,&p));
 assert(!weight_baseline_create(&other,b,800,600,1000,&p));
 assert(!settings_save_one("dryspool/v2",&p,sizeof(p)));
 assert(!weight_baseline_save(&first));assert(!weight_baseline_save(&other));
 assert(!weight_baseline_reset_begin(a));
 assert(weight_baseline_load(a,&got)==-EINPROGRESS);
 assert(!weight_baseline_load(b,&got));assert(!memcmp(&got,&other,sizeof(got)));
 assert(!weight_baseline_reset_finish(a));assert(weight_baseline_load(a,&got)==-ENOENT);
 assert(!weight_baseline_load(b,&got));assert(!memcmp(&got,&other,sizeof(got)));
 struct profile preserved;assert(settings_load_one("dryspool/v2",&preserved,sizeof(p))==sizeof(p));
 assert(!memcmp(&p,&preserved,sizeof(p)));
 puts("Reset marker, target-only deletion, other UID and calibration/zero/threshold preservation passed");
}
