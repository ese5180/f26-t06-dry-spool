#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define BIT(n) (1u << (n))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define K_NO_WAIT 0
#define K_FOREVER -1
#define K_SECONDS(n) ((n)*1000LL)
#define K_MSEC(n) (n)
#define K_THREAD_DEFINE(...)
#define K_MUTEX_DEFINE(n) int n
#define K_EVENT_DEFINE(n) struct k_event n
struct k_event { uint32_t bits; };
typedef int64_t k_timeout_t;
static inline void k_mutex_lock(int *m, k_timeout_t t) { (void)t; assert(!*m); *m=1; }
static inline void k_mutex_unlock(int *m) { assert(*m); *m=0; }
static inline void k_event_post(struct k_event *e,uint32_t b) { e->bits|=b; }
static inline void k_event_clear(struct k_event *e,uint32_t b) { e->bits&=~b; }
static inline void k_event_set_masked(struct k_event *e,uint32_t b,uint32_t m) { e->bits=(e->bits&~m)|(b&m); }
static inline uint32_t k_event_test(struct k_event *e,uint32_t m) { return e->bits&m; }
uint32_t k_event_wait(struct k_event *,uint32_t,bool,k_timeout_t);
int64_t k_uptime_get(void);
void k_sleep(k_timeout_t);
