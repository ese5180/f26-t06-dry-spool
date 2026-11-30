#pragma once
#include <stdint.h>
struct net_mgmt_event_callback { int unused; };
struct net_if { int unused; };
static inline void net_mgmt_init_event_callback(struct net_mgmt_event_callback *c,void (*f)(struct net_mgmt_event_callback *,uint64_t,struct net_if *),uint64_t e) { (void)c;(void)f;(void)e; }
static inline void net_mgmt_add_event_callback(struct net_mgmt_event_callback *c) { (void)c; }
