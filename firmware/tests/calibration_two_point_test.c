#include "spool/calibration.h"
#include "spool/profile.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
	struct profile p = {0};
	assert(calibration_tare(&p, SCALE_A, -521261) == 0);
	assert(calibration_tare(&p, SCALE_B, 349609) == 0);
	assert(calibration_set_reference(&p, SCALE_B, 422574, 178) == 0);
	struct scale_calibration b = p.channel[SCALE_B];
	assert(calibration_set_two_references(&p, SCALE_A, -448030, 178, -268549, 616) == 0);
	assert(p.channel[0].zero == -521261 && p.channel[0].span == 252767);
	assert(p.channel[0].reference_g == 616 && p.channel[0].tared == 1);
	assert(!memcmp(&b, &p.channel[1], sizeof(b)));
	int32_t raw[2] = {-268549, 349609}, grams;
	assert(profile_filament_g(&p, raw, &grams) == 0 && grams == 615);
	struct profile before = p;
	assert(calibration_set_two_references(&p, 2, 1, 178, 2, 616) == -EINVAL);
	assert(calibration_set_two_references(&p, 0, -448030, 0, -268549, 616) == -EINVAL);
	assert(calibration_set_two_references(&p, 0, -448030, 178, -268549, 178) == -EINVAL);
	assert(calibration_set_two_references(&p, 0, -448030, 178, -268549, 5001) == -EINVAL);
	assert(calibration_set_two_references(&p, 0, -521261, 178, -268549, 616) == -ERANGE);
	assert(calibration_set_two_references(&p, 0, -600000, 178, -268549, 616) == -ERANGE);
	assert(calibration_set_two_references(&p, 0, -268549, 178, -448030, 616) == -ERANGE);
	assert(!memcmp(&p, &before, sizeof(p)));
	assert(calibration_set_two_references(&p, 0, -268549, 616, -448030, 178) == 0);
	assert(!memcmp(&p, &before, sizeof(p))); /* Point order does not matter. */
	calibration_tare(&p, 0, 1000);
	assert(calibration_set_two_references(&p, 0, -1000, 200, -5000, 600) == 0);
	assert(p.channel[0].span == -6000 && p.channel[0].reference_g == 600);
	calibration_tare(&p, 0, INT32_MIN);
	before = p;
	assert(calibration_set_two_references(&p, 0, INT32_MAX, 200, 0, 600) == -ERANGE);
	assert(!memcmp(&p, &before, sizeof(p)));
	calibration_tare(&p, 0, 0);
	assert(calibration_set_two_references(&p, 0, INT32_MAX - 500000, 4999,
					      INT32_MAX, 5000) == 0);
	puts("two-point calibration tests passed");
}
