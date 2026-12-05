#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
struct device;
struct device_state { uint8_t init_res; bool initialized; };
struct device { const char *name; struct device_state *state; struct { int (*init)(const struct device *); } ops; };
extern const struct device fake_76, fake_77;
#define DT_NODELABEL(n) n
#define DEVICE_DT_GET(n) DEVICE_DT_GET_(n)
#define DEVICE_DT_GET_(n) DEVICE_##n
#define DEVICE_env_76 (&fake_76)
#define DEVICE_env_77 (&fake_77)
static inline bool device_is_ready(const struct device *d) { return d && d->state->initialized && !d->state->init_res; }
struct sensor_value { int32_t val1, val2; };
enum sensor_channel { SENSOR_CHAN_AMBIENT_TEMP, SENSOR_CHAN_HUMIDITY };
int sensor_sample_fetch(const struct device *);
int sensor_channel_get(const struct device *, enum sensor_channel, struct sensor_value *);
static inline int32_t sensor_value_to_milli(const struct sensor_value *v) { return v->val1 * 1000 + v->val2 / 1000; }
