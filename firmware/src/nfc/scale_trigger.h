#pragma once
#include <stdbool.h>
#include <stdint.h>
enum mount_event {
	MOUNT_NONE,
	MOUNT_SCAN,
	MOUNT_RETRY,
	MOUNT_REMOVED
};
struct mount_state {
	bool mounted, identified, long_retry;
	int anchor, count;
	int64_t last_ms, next_scan_ms;
};
/* Input is platform-tared spool + filament, in grams. */
enum mount_event mount_observe(struct mount_state *state, bool valid, int grams, int64_t now);
