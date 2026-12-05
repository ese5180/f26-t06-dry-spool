/* Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef MEMFAULT_UPDATE_H
#define MEMFAULT_UPDATE_H
#include <stdint.h>

/**
 * @brief Confirm the running MCUboot image.
 *
 * Confirms the running image (if not already confirmed) so that MCUboot does not roll back
 * after a successful FOTA update.
 */
void memfault_confirm_running_image(void);
const char *memfault_fota_phase(void);
struct web_fota_status { uint32_t boot, expires; int request, error; };
void memfault_fota_status(struct web_fota_status *out);
int memfault_fota_request(int request, uint32_t expires, uint32_t boot);

#endif /* MEMFAULT_UPDATE_H */
