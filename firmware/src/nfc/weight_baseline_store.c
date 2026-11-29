#include "weight_baseline.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/settings/settings.h>

static void baseline_key(char key[48], const uint8_t uid[7])
{
	snprintf(key, 48, "dryspool/nfc-baseline-v1/%02x%02x%02x%02x%02x%02x%02x",
		uid[0], uid[1], uid[2], uid[3], uid[4], uid[5], uid[6]);
}
int weight_baseline_load(const uint8_t uid[7], struct weight_baseline *b)
{
	char key[48];
	baseline_key(key, uid);
	/* profile_init() initializes settings before valid scale observations. */
	ssize_t n = settings_load_one(key, b, sizeof(*b));
	if (n == -ENOENT || n == 0) {
		return -ENOENT;
	}
	if (n < 0) {
		return (int)n;
	}
	return n == sizeof(*b) && weight_baseline_valid(b) && !memcmp(b->uid, uid, 7)
		? 0 : -EBADMSG;
}
int weight_baseline_save(const struct weight_baseline *b)
{
	char key[48];
	baseline_key(key, b->uid);
	return weight_baseline_valid(b) ? settings_save_one(key, b, sizeof(*b)) : -EINVAL;
}
