#include "nfc/weight_baseline.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
	struct profile p = {.channel = {{.zero = -505884, .span = 252767, .reference_g = 616, .tared = 1},
		{.zero = 373898, .span = 252464, .reference_g = 616, .tared = 1}}};
	const uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6}, other[7] = {4, 1, 2, 3, 4, 5, 7};
	struct weight_baseline b = {0};
	assert(weight_baseline_remaining(&b, 821) < 0);
	assert(!weight_baseline_create(&b, uid, 821, 500, 1000, &p));
	assert(weight_baseline_remaining(&b, 821) == 500);
	assert(weight_baseline_remaining(&b, 796) == 475);
	assert(weight_baseline_remaining(&b, 616) == 295);
	assert(weight_baseline_remaining(&b, 821) == 500); /* No accumulated deltas. */
	assert(weight_baseline_remaining(&b, 321) == 0);
	assert(weight_baseline_remaining(&b, 320) == -ERANGE);
	assert(weight_baseline_remaining(&b, 1322) == -ERANGE);
	assert(weight_baseline_matches(&b, uid, 500, 1000, &p));
	assert(!weight_baseline_matches(&b, other, 500, 1000, &p));
	assert(!weight_baseline_matches(&b, uid, 450, 1000, &p));
	assert(!weight_baseline_matches(&b, uid, 500, 900, &p));
	b.pending_g = 475;
	struct weight_baseline rebooted = b;
	assert(weight_baseline_matches(&rebooted, uid, 500, 1000, &p)); /* before tag commit */
	assert(weight_baseline_matches(&rebooted, uid, 475, 1000, &p)); /* after tag commit */
	rebooted.confirmed_g = 475; rebooted.pending_g = -1;
	assert(weight_baseline_remaining(&rebooted, 616) == 295); /* Original anchor survives writes. */
	p.channel[0].zero++;
	assert(!weight_baseline_matches(&b, uid, 500, 1000, &p));
	p.channel[0].zero--;
	struct weight_baseline before = b;
	assert(weight_baseline_create(&b, uid, 821, -1, 1000, &p) == -EINVAL);
	assert(weight_baseline_create(&b, uid, 616, 1000, 1000, &p) == -EINVAL);
	assert(!memcmp(&b, &before, sizeof(b)));
	p.channel[0].span = 0;
	assert(weight_baseline_create(&b, uid, 821, 500, 1000, &p) == -EINVAL);
	puts("fixed-baseline identity, persistence, bounds and calibration-binding tests passed");
}
