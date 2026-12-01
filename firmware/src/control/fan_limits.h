#pragma once
#include "spool/profile.h"
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
#include "nfc/scale_adapter.h"
#endif

struct fan_limits { int off, on; const char *source; };

static inline struct fan_limits fan_limits_for(const struct profile *profile, int material)
{
	if (profile->custom_rh) return (struct fan_limits){profile->rh_off, profile->rh_on, "custom"};
	/* OpenPrintTag material_type_enum. The upper limit follows the storage
	 * guide in mobile/lib/storage.mjs; the 5 point hysteresis is device policy. */
	switch (material) {
	case 0: case 3: case 4: /* PLA, ABS, ASA */
		return (struct fan_limits){25, 30, "material"};
	case 1: case 2: case 5: case 20: /* PETG, TPU, PC, PVA */
		return (struct fan_limits){15, 20, "material"};
	default:
		return (struct fan_limits){30, 40, "default"};
	}
}

static inline struct fan_limits current_fan_limits(const struct profile *profile)
{
	int material = -1;
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
	struct nfc_binding_status binding;
	nfc_get_binding_status(&binding);
	material = binding.material_code - 1;
#endif
	return fan_limits_for(profile, material);
}
