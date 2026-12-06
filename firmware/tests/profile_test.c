#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include "../src/spool/profile.c"

static struct profile saved;
static struct profile_v1 legacy = {.empty_g = 210,
				   .low_g = 80,
				   .rh_off = 25,
				   .rh_on = 45,
				   .zero = 10,
				   .span = 100,
				   .reference_g = 500,
				   .tared = 1,
				   .spool = "PLA01"};
static bool has_v2, has_v3, save_fail;
static int writes;
int settings_subsys_init(void) { return 0; }
ssize_t settings_load_one(const char *key, void *buf, size_t n)
{
	if (!strcmp(key, "dryspool/v3")) {
		if (!has_v3)
			return -ENOENT;
		assert(n == sizeof(saved));
		memcpy(buf, &saved, n);
		return n;
	}
	if (!strcmp(key, "dryspool/v2")) {
		if (!has_v2) {
			return -ENOENT;
		}
		assert(n == offsetof(struct profile, custom_rh));
		memcpy(buf, &saved, n);
		return n;
	}
	assert(!strcmp(key, "dryspool/v1") && n == sizeof(legacy));
	memcpy(buf, &legacy, n);
	return n;
}
int settings_save_one(const char *key, const void *buf, size_t n)
{
	assert(!strcmp(key, "dryspool/v3") && n == sizeof(saved));
	if (save_fail) {
		return -EIO;
	}
	memcpy(&saved, buf, n);
	has_v3 = true;
	writes++;
	return 0;
}
int main(void)
{
	save_fail = true;
	assert(profile_init() == -EIO && revision == 0);
	save_fail = false;
	assert(profile_init() == 0 && writes == 1);
	struct profile p;
	uint32_t rev = profile_get(&p);
	assert(p.empty_g == 210 && p.low_g == 80 && !p.channel[0].tared && !p.channel[1].tared);
	calibration_tare(&p, 0, 100);
	calibration_set_reference(&p, 0, 1100, 500);
	calibration_tare(&p, 1, 200);
	calibration_set_reference(&p, 1, -1800, 500);
	p.custom_rh = 1;
	assert(profile_save(&p, rev) == 0);
	assert(profile_save(&p, rev) == -EAGAIN);
	revision = 0; /* reboot: v2 wins over legacy */
	assert(profile_init() == 0 && writes == 2);
	struct profile loaded;
	profile_get(&loaded);
	assert(memcmp(&p, &loaded, sizeof(p)) == 0);
	has_v3 = false;
	has_v2 = true;
	revision = 0;
	assert(profile_init() == 0);
	rev = profile_get(&loaded);
	assert(loaded.custom_rh == 0 && loaded.channel[1].span == p.channel[1].span &&
	       loaded.rh_on == p.rh_on);
	p.low_g = 90;
	save_fail = true;
	assert(profile_save(&p, rev) == -EIO);
	profile_get(&loaded);
	assert(loaded.low_g == 80);
	p.channel[1].tared = 0;
	assert(profile_save(&p, rev) == -EINVAL);
	assert(legacy.span == 100 && legacy.reference_g == 500);
	puts("v1 migration, v2 persistence and failed/stale save tests passed");
}
