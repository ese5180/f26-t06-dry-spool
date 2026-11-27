#include "scale_trigger.h"
#include <stdlib.h>

#define WEIGHT_MAX_AGE_MS 6000

bool mount_should_scan(const struct mount_state *s, int64_t now)
{
	return s->mounted && !s->identified && s->load_present &&
	       now - s->last_ms <= WEIGHT_MAX_AGE_MS;
}

enum mount_event mount_observe(struct mount_state *s, bool valid, int grams, int64_t now)
{
	s->load_present = valid && grams > 20 && grams <= 5000;
	if (!valid || grams < 0 || grams > 5000 || now - s->last_ms > WEIGHT_MAX_AGE_MS) {
		s->count = 0;
	}
	if (!valid || grams < 0 || grams > 5000) {
		return MOUNT_NONE;
	}
	if (s->count && now - s->last_ms < 1000) {
		return MOUNT_NONE;
	}
	s->last_ms = now;
	bool transition = s->mounted ? grams <= 20 : grams >= 80;
	if (!transition) {
		s->count = 0;
		return MOUNT_NONE;
	}
	if (!s->count || abs(grams - s->anchor) > 5) {
		s->anchor = grams;
		s->count = 1;
		return MOUNT_NONE;
	}
	if (++s->count < 3) {
		return MOUNT_NONE;
	}
	s->count = 0;
	s->mounted = !s->mounted;
	s->identified = false;
	return s->mounted ? MOUNT_SCAN : MOUNT_REMOVED;
}
