#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <cJSON.h>
int dryspool_cloud_report(const char *reported_json);
int dryspool_cloud_sensor_send(const char *app_id, double value, int64_t timestamp);
void dryspool_shadow_command(const cJSON *root, bool fan_changed, bool nfc_changed);
