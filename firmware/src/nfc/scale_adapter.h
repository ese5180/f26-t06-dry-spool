#pragma once
#include <stdbool.h>
#include <stdint.h>
struct nfc_binding_status { bool identified, bound, present, changing, empty, tare_invalid; uint32_t mount_id; bool sync_ready; int material_code, tag_remaining_g; double nominal_g, empty_g; uint8_t uid[7]; char color[10]; };
void nfc_manual_material(uint32_t mount_id, int material);
struct nfc_result;
int nfc_sync_weight(const uint8_t uid[7], struct nfc_result *result);
void nfc_get_binding_status(struct nfc_binding_status *out);
void nfc_begin_spool_change(void);
/* Returns live net grams for the acknowledged observation, or a negative value if unavailable. */
int nfc_observe_weight(bool valid, int gross_g);
void nfc_wait_for_scale(void);
