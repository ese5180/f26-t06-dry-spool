#pragma once
#include <cJSON.h>
struct obj { cJSON *json; };
struct delta { bool is_err; struct obj state; };
struct transform { bool is_err; struct { int code; } error; struct { struct obj obj; } result; };
struct nrf_cloud_obj_shadow_data { int type; struct delta *delta; struct transform *transform; };
struct nrf_cloud_evt { int type,status; struct nrf_cloud_obj_shadow_data *shadow; };
enum { NRF_CLOUD_EVT_READY, NRF_CLOUD_EVT_TRANSPORT_DISCONNECTED, NRF_CLOUD_EVT_TRANSPORT_CONNECT_ERROR, NRF_CLOUD_EVT_ERROR, NRF_CLOUD_EVT_RX_DATA_SHADOW };
enum { NRF_CLOUD_OBJ_SHADOW_TYPE_DELTA, NRF_CLOUD_OBJ_SHADOW_TYPE_TF };
struct nrf_cloud_init_param { void (*event_handler)(const struct nrf_cloud_evt *); const char *application_version; };
int nrf_cloud_connect(void);
int nrf_cloud_disconnect(void);
static inline int nrf_cloud_init(const struct nrf_cloud_init_param *p) { (void)p;return 0; }
int nrf_cloud_shadow_transform_request(const char *,size_t);
