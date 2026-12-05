#include "weight_baseline.h"
#include <errno.h>
#include <string.h>

bool weight_baseline_valid(const struct weight_baseline *b)
{
	if (b->version != 1 || b->gross_g < 80 || b->gross_g > 5000 ||
	    b->remaining_g < 0 || b->remaining_g > b->gross_g + 5 ||
	    b->full_g < b->remaining_g || b->full_g > 65535 ||
	    b->confirmed_g < 0 || b->confirmed_g > b->full_g ||
	    b->pending_g < -1 || b->pending_g > b->full_g) {
		return false;
	}
	for (unsigned i = 0; i < SCALE_CHANNELS; ++i) {
		const struct scale_calibration *c = &b->calibration[i];
		if (c->tared != 1 || !c->span || c->reference_g < 1 || c->reference_g > 5000) {
			return false;
		}
	}
	return true;
}

int weight_baseline_create(struct weight_baseline *b, const uint8_t uid[7],
			  int gross, int remaining, int full, const struct profile *p)
{
	struct weight_baseline next = {
		.version = 1, .gross_g = gross, .remaining_g = remaining,
		.full_g = full, .confirmed_g = remaining, .pending_g = -1};
	memcpy(next.uid, uid, sizeof(next.uid));
	memcpy(next.calibration, p->channel, sizeof(next.calibration));
	if (!weight_baseline_valid(&next)) {
		return -EINVAL;
	}
	*b = next;
	return 0;
}

bool weight_baseline_matches(const struct weight_baseline *b, const uint8_t uid[7],
			     int remaining, int full, const struct profile *p)
{
	return weight_baseline_valid(b) && !memcmp(b->uid, uid, sizeof(b->uid)) &&
		!memcmp(b->calibration, p->channel, sizeof(b->calibration)) &&
		b->full_g == full && (remaining == b->confirmed_g ||
		(b->pending_g >= 0 && remaining == b->pending_g));
}

int weight_baseline_remaining(const struct weight_baseline *b, int gross)
{
	if (!weight_baseline_valid(b) || gross < 0 || gross > 5000) {
		return -EINVAL;
	}
	int remaining = b->remaining_g + gross - b->gross_g;
	/* A full spool can drift slightly above its initial mass. Clamp only
	 * this narrow upper margin; preserve the fixed anchor and lower bound. */
	if (remaining < 0 || remaining > b->full_g + 10) return -ERANGE;
	return remaining > b->full_g ? b->full_g : remaining;
}

int spool_remaining(const struct weight_baseline *baseline, int gross_g, int empty_g)
{
	if (empty_g < 0) return weight_baseline_remaining(baseline, gross_g);
	if (gross_g < empty_g || gross_g > 5000) return -ERANGE;
	return gross_g - empty_g;
}
