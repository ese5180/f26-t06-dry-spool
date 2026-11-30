#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define K_FOREVER -1
#define K_NO_WAIT 0
#define ARG_UNUSED(a) (void)(a)
#define K_MUTEX_DEFINE(n) int n
#define K_SEM_DEFINE(n,a,b) int n=a
#define K_THREAD_DEFINE(...)
typedef int k_timeout_t;
typedef int atomic_t;
static inline int atomic_get(int *a){return *a;}
static inline void atomic_set(int *a,int v){*a=v;}
static inline void atomic_clear(int *a){*a=0;}
static inline bool atomic_cas(int *a,int old,int v){if(*a!=old)return false;*a=v;return true;}
static inline void k_mutex_lock(int *m,int t){(void)t;assert(!*m);*m=1;}
static inline void k_mutex_unlock(int *m){assert(*m);*m=0;}
static inline void k_sem_give(int *s){*s=1;}
static inline int k_sem_take(int *s,int t){(void)t;assert(*s);*s=0;return 0;}
int64_t k_uptime_get(void);
