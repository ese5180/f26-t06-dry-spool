#include "scale_trigger.h"

#define WEIGHT_MAX_AGE_MS 6000

bool mount_should_scan(const struct mount_state *s, int64_t now)
{
	return s->mounted && !s->identified && s->load_present &&
	       now - s->last_ms <= WEIGHT_MAX_AGE_MS;
}

enum mount_event mount_observe(struct mount_state *s, bool valid, int grams, int64_t now)
{
	const bool in_range = valid && grams >= 0 && grams <= 5000;
	s->load_present = in_range && grams > 20;
	if (!in_range) return MOUNT_NONE;
	s->last_ms = now;
	s->empty = grams <= 20;
	if (s->empty && s->mounted) {
		s->mounted = false;
		s->identified = false;
		return MOUNT_REMOVED;
	}
	if (s->mounted || grams < 80) return MOUNT_NONE;
	s->mounted = true;
	s->identified = false;
	return MOUNT_SCAN;
}
