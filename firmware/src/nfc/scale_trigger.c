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
 if (!valid || grams < 0 || grams > 5000) {
  s->count = s->unload_count = 0; s->empty = false;
  return MOUNT_NONE;
 }
 if (now - s->last_ms > WEIGHT_MAX_AGE_MS) {
  s->count = s->unload_count = 0; s->empty = false;
 }
 if ((s->count || s->unload_count) && now - s->last_ms < 1000)
  return MOUNT_NONE;
 s->last_ms = now;
 if (grams <= 20) {
  s->count = 0;
  if (s->unload_count < 3) s->unload_count++;
  s->empty = s->unload_count >= 3;
  if (s->empty && s->mounted) {
   s->mounted = s->identified = false;
   return MOUNT_REMOVED;
  }
  return MOUNT_NONE;
 }
 s->empty = false; s->unload_count = 0;
 if (s->mounted || grams < 80) { s->count = 0; return MOUNT_NONE; }
 if (!s->count || abs(grams - s->anchor) > 5) {
  s->anchor = grams; s->count = 1; return MOUNT_NONE;
 }
 if (++s->count < 3) return MOUNT_NONE;
 s->count = 0; s->mounted = true; s->identified = false;
 return MOUNT_SCAN;
}
