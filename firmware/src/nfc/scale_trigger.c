#include "scale_trigger.h"
#include <stdlib.h>

enum mount_event mount_observe(struct mount_state *s, bool valid, int grams, int64_t now)
{
	if (!valid || grams < 0 || grams > 5000 || now - s->last_ms > 6000) {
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
	return s->mounted ? MOUNT_SCAN : MOUNT_REMOVED;
}
