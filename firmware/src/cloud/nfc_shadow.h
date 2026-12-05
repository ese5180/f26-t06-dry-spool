#pragma once
#include <cJSON.h>
void nfc_shadow_command(const cJSON *command);
int nfc_shadow_report(void);
