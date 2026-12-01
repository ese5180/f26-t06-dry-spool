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
	assert(spool_remaining(&b, 821, -1) == 500);
	assert(spool_remaining(&b, 821, 200) == 621);
	assert(spool_remaining(&b, 821, 0) == 821);
	assert(spool_remaining(&b, 200, 200) == 0);
	assert(spool_remaining(&b, 199, 200) < 0);
	assert(weight_baseline_remaining(&b, 821) == 500);
	assert(weight_baseline_remaining(&b, 796) == 475);
	assert(weight_baseline_remaining(&b, 616) == 295);
	assert(weight_baseline_remaining(&b, 821) == 500); /* No accumulated deltas. */
	assert(weight_baseline_remaining(&b, 321) == 0);
	assert(weight_baseline_remaining(&b, 320) == -ERANGE);
	struct weight_baseline unchanged = b;
	assert(weight_baseline_remaining(&b, 1321) == 1000);
	assert(weight_baseline_remaining(&b, 1322) == 1000); /* +1 g */
	assert(weight_baseline_remaining(&b, 1326) == 1000); /* +5 g */
	assert(weight_baseline_remaining(&b, 1331) == 1000); /* +10 g */
	assert(weight_baseline_remaining(&b, 1332) == -ERANGE); /* +11 g */
	assert(weight_baseline_remaining(&b, 5001) == -EINVAL);
	assert(weight_baseline_remaining(&b, -1) == -EINVAL);
	assert(!memcmp(&b, &unchanged, sizeof(b)));
	struct weight_baseline full;
	assert(!weight_baseline_create(&full, uid, 1153, 1000, 1000, &p));
	assert(weight_baseline_remaining(&full, 1155) == 1000); /* observed reset case */
	assert(weight_baseline_remaining(&full, 1158) == 1000);
	assert(weight_baseline_remaining(&full, 1163) == 1000);
	assert(weight_baseline_remaining(&full, 1164) == -ERANGE);
	assert(weight_baseline_remaining(&full, 1152) == 999); /* consumption still updates */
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
