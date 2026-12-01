#include "scale_adapter.h"
#include "weight_transaction.h"
#include "scale_trigger.h"
#include "service.h"
#ifdef CONFIG_DRYSPOOL_CLOUD
#include "cloud/cloud_session.h"
#endif
#include "weight_baseline.h"
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/logging/log.h>
#include <stdlib.h>
#include <string.h>

LOG_MODULE_REGISTER(dryspool_nfc_weight, LOG_LEVEL_INF);
#define WRITE_INTERVAL_MS 60000
#define MAX_AGE_MS 6000
#define PRESENT_POLL_MS 100
#define REENTRY_CHANGE_G 3
#define CONTINUOUS_CHANGE_G 2

struct observation { int gross; bool valid; int64_t ms; unsigned seq; };
K_MUTEX_DEFINE(observation_mutex);
K_SEM_DEFINE(observation_done, 0, 1);
static atomic_t completed_seq;
/* A verified UID can wake main even when it arrives between scale samples. */
K_SEM_DEFINE(scale_wake, 0, 1);
void nfc_wait_for_scale(void)
{
	k_sem_take(&scale_wake, K_SECONDS(2));
}
static unsigned observation_seq;
K_MSGQ_DEFINE(samples, sizeof(struct observation), 4, 4);
static struct k_spinlock published_lock;
static struct weight_baseline published;
static int published_empty_g, sync_grams;
static int64_t published_ms;
static bool published_valid;
static unsigned published_generation;
static struct nfc_binding_status binding_status;
static atomic_t manual_change;
static uint32_t manual_mount;
static int manual_type;
void nfc_manual_material(uint32_t mount_id, int material)
{
	k_spinlock_key_t key = k_spin_lock(&published_lock);
	if (mount_id && binding_status.mount_id == mount_id) {
		manual_mount = mount_id;
		manual_type = material;
	}
	k_spin_unlock(&published_lock,key);
}

void nfc_begin_spool_change(void)
{
 nfc_weight_lock();
 atomic_set(&manual_change, 1);
 nfc_weight_invalidated();
 nfc_weight_unlock();
}
void nfc_get_binding_status(struct nfc_binding_status *out)
{
 k_spinlock_key_t key=k_spin_lock(&published_lock);
 *out=binding_status;
 if (out->mount_id && out->mount_id==manual_mount && !out->material_code && !out->changing)
  out->material_code=manual_type+1;
 if (published_generation!=nfc_weight_generation()) {
  out->identified=false; out->bound=false; out->changing=true; out->material_code=0; out->sync_ready=false;
 }
 if (k_uptime_get()-published_ms > MAX_AGE_MS) out->sync_ready=false;
 k_spin_unlock(&published_lock,key);
}

/* Only the device's own recent, stable scale observation can authorize a sync. */
int nfc_sync_weight(const uint8_t uid[7], struct nfc_result *result)
{
	nfc_weight_lock();
	struct nfc_binding_status binding;
	nfc_get_binding_status(&binding);
	int rc = -EAGAIN;
	if (memcmp(binding.uid, uid, 7)) {
		rc = -ESTALE;
	} else if (binding.sync_ready) {
		struct profile p;
		if (profile_get(&p) && !memcmp(p.channel, published.calibration, sizeof(p.channel))) {
			struct nfc_request write = {.action=NFC_REMAINING, .expected_uid=uid,
				.remaining_g=sync_grams, .expected_remaining_g=binding.tag_remaining_g,
				.expected_full_g=published.full_g, .check_tare=true,
				.expected_empty_g=published_empty_g};
			rc = nfc_execute(&write, result);
		}
	}
	nfc_weight_unlock();
	return rc;
}

static void publish_baseline(const struct weight_baseline *b, int64_t ms, int empty_g)
{
	k_spinlock_key_t key = k_spin_lock(&published_lock);
	published_valid = b != NULL;
	published_generation = nfc_weight_generation();
	if (b) {
		published = *b;
		published_empty_g = empty_g;
		published_ms = ms;
	}
	k_spin_unlock(&published_lock, key);
}

int nfc_observe_weight(bool valid, int gross_g)
{
 k_mutex_lock(&observation_mutex, K_FOREVER);
 struct observation o = {gross_g, valid, k_uptime_get(), ++observation_seq};
 k_sem_reset(&observation_done);
 k_sem_reset(&scale_wake);
	if (k_msgq_put(&samples, &o, K_NO_WAIT)) {
		k_msgq_purge(&samples);
		k_msgq_put(&samples, &o, K_NO_WAIT);
	}
 int64_t deadline = k_uptime_get() + 3000;
 while ((unsigned)atomic_get(&completed_seq) != o.seq) {
  int64_t left = deadline - k_uptime_get();
  if (left <= 0 || k_sem_take(&observation_done, K_MSEC(left))) {
   k_mutex_unlock(&observation_mutex);
   return -1;
  }
 }
 struct profile p;
 if (!valid || gross_g <= 20 || !profile_get(&p)) {
		k_mutex_unlock(&observation_mutex);
		return -1;
	}
	k_spinlock_key_t key = k_spin_lock(&published_lock);
	int result = published_valid && published_generation == nfc_weight_generation() && o.ms - published_ms <= MAX_AGE_MS &&
		!memcmp(p.channel, published.calibration, sizeof(p.channel))
		? spool_remaining(&published, gross_g, published_empty_g) : -1;
	k_spin_unlock(&published_lock, key);
	k_mutex_unlock(&observation_mutex);
	return result;
}

static void scale_nfc_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	struct mount_state state = {0};
	uint32_t mount_id = 0;
	struct nfc_result mounted = {0};
	struct weight_baseline baseline = {0};
	bool loaded = false, have_tag = false, bound = false;
	bool encounter_pending = false;
	bool reconcile_tare = false;
 bool contact=false, candidate_pending=false, waiting_unload=false;
 uint8_t candidate_uid[7]={0};
 unsigned candidate_count=0;
 int64_t candidate_ms=0;
	unsigned seen = 0, reset_generation = 0;
	int anchor = 0, stable = 0;
	unsigned fast_reads_left = 0;
	int64_t next_write = 0, next_bind = 0, last_weight = 0, next_probe = 0;
	int64_t retry_after = 0, reset_after = -1;
	k_timeout_t wait = K_FOREVER;
	struct observation o = {0};
	for (;;) {
		struct observation incoming;
		bool just_confirmed = false;
		bool new_weight = k_msgq_get(&samples, &incoming, wait) == 0;
		nfc_weight_lock();
		if (reset_generation != nfc_weight_generation()) {
			reset_generation = nfc_weight_generation();
			reset_after = nfc_weight_reset_ms();
   have_tag = bound = loaded = contact = candidate_pending = false;
   candidate_count=0;
   state=(struct mount_state){0};
   fast_reads_left=0;
   mount_id=0;
   waiting_unload=atomic_get(&manual_change)!=0;
   atomic_set(&manual_change,0);
			stable = 0;
			next_bind = 0;
			publish_baseline(NULL, 0, -1);
		}
		wait = K_FOREVER;
		if (new_weight && incoming.ms <= reset_after) goto cycle_done;
		enum mount_event event = MOUNT_NONE;
		if (new_weight) {
   o = incoming;
   bool was_empty=state.empty;
   event = mount_observe(&state, o.valid, o.gross, o.ms);
   if (state.empty && !was_empty) LOG_INF("Platform empty confirmed: valid A/B reading <=20 g");
   if (waiting_unload) {
    if (state.empty) waiting_unload=false;
    else { publish_baseline(NULL, 0, -1); wait=K_MSEC(PRESENT_POLL_MS); goto cycle_done; }
   }
			if (!o.valid || o.gross < 80 || o.gross > 5000 ||
			    o.ms - last_weight > MAX_AGE_MS) {
				stable = 0;
			}
			if (o.valid && o.gross >= 80 && o.gross <= 5000) {
				if (!stable || abs(o.gross - anchor) > 3) {
					anchor = o.gross;
					stable = 1;
				} else if (stable < 3) {
					stable++;
				}
			}
			last_weight = o.ms;
		}
		struct nfc_result recent;
		int last_error;
		unsigned revision = nfc_last(&recent, &last_error);
		if (event == MOUNT_REMOVED || event == MOUNT_SCAN) {
			fast_reads_left = 0;
			mount_id = event == MOUNT_SCAN ? ((sys_rand32_get() & INT32_MAX) ?: 1) : 0;
			have_tag = bound = loaded = contact = candidate_pending = false;
   candidate_count=0;
			encounter_pending = false;
			next_probe = 0;
			publish_baseline(NULL, 0, -1);
			seen = revision;
			next_bind = 0;
			next_write = o.ms + WRITE_INTERVAL_MS;
			if (event == MOUNT_REMOVED) {
    LOG_INF("Platform unloaded: UID binding released");
				mounted = (struct nfc_result){0};
				stable = 0;
				nfc_clear_last();
			}
		}
		if (!state.mounted || !state.load_present ||
		    k_uptime_get() - o.ms > MAX_AGE_MS) {
			publish_baseline(NULL, 0, -1);
			goto cycle_done;
		}
		wait = K_MSEC(PRESENT_POLL_MS);
		bool found = false;
		seen = revision;
		if (!found && (new_weight || k_uptime_get() >= next_probe)) {
   /* RF reads run only outside the ADC quiet window. Missing RF does not unbind a spool. */
   const struct nfc_request scan = {.action = NFC_SCAN};
   int rc = new_weight ? nfc_execute(&scan, &recent) : nfc_discover(seen, &recent);
			found = rc == 0;
			next_probe = k_uptime_get() + PRESENT_POLL_MS;
			if (!found) {
    if (rc != -EBUSY) {
     if (contact) LOG_INF("NFC contact lost (%d); bound UID retained",rc);
     contact=false;
     candidate_count=0; /* Different UID still requires two successful observations. */
    }
				wait = rc == -ENODEV ? K_MSEC(8) : K_MSEC(250);
			}
		}
  if (found) {
   bool different=!have_tag || memcmp(mounted.uid,recent.uid,7);
   if (different || candidate_pending) {
    /* Suspend the old baseline immediately; confirm with two separate scans. */
    candidate_pending=true; bound=false; publish_baseline(NULL, 0, -1);
    if (!candidate_count || memcmp(candidate_uid,recent.uid,7)) {
     memcpy(candidate_uid,recent.uid,7); candidate_count=1; candidate_ms=k_uptime_get();
     contact=false; goto cycle_done;
    }
    if (k_uptime_get()-candidate_ms<PRESENT_POLL_MS) goto cycle_done;
    candidate_count++;
    if (candidate_count<2) goto cycle_done;
    candidate_pending=false; candidate_count=0; loaded=false; next_bind=0;
    just_confirmed=true;
    fast_reads_left=3;
    if (have_tag) stable=0;
    encounter_pending=true;
    LOG_INF("NFC UID confirmed; stable weight binding pending");
   }
   if (!contact) {
    LOG_INF("NFC contact acquired; confirmed UID available");
    encounter_pending=true;
   }
   if (have_tag && !different && (mounted.remaining_g!=recent.remaining_g || mounted.full_g!=recent.full_g || mounted.empty_g!=recent.empty_g)) {
    encounter_pending=true;
    stable=0; bound=false; loaded=false; next_bind=0;
    next_write=k_uptime_get()+WRITE_INTERVAL_MS;
   }
   mounted=recent;
   have_tag=state.identified=contact=true;
  }
  if (candidate_pending) { publish_baseline(NULL, 0, -1); goto cycle_done; }
		struct profile p;
		bool direct = mounted.empty_g >= 0;
		if (!have_tag || !mounted.formatted || (!direct && (mounted.remaining_g < 0 ||
		    mounted.full_g < mounted.remaining_g)) || !profile_get(&p)) {
			bound = false;
			publish_baseline(NULL, 0, -1);
			goto cycle_done;
		}
		if (bound && memcmp(p.channel, baseline.calibration, sizeof(p.channel))) {
			bound = false;
			stable = 0;
		}
		if (!bound) {
			publish_baseline(NULL, 0, -1);
   /* Bind on a fresh A/B measurement, never on a cached pre-identification weight. */
   if (!new_weight || !contact || !o.valid) goto cycle_done;
			if (stable < 3 || k_uptime_get() < next_bind) {
				goto cycle_done;
			}
			next_bind = k_uptime_get() + 5000;
			if (!loaded) {
				int rc = weight_baseline_load(mounted.uid, &baseline);
				/* A future switch back to delta mode must start from the tag's
				 * confirmed mass, never from an anchor predating its tare. */
				if (direct && !rc) {
					rc = weight_baseline_reset_finish(mounted.uid);
					if (rc) goto cycle_done;
				}
				if (rc && rc != -ENOENT && rc != -EBADMSG) {
					LOG_WRN("Baseline load failed (%d); no tag write", rc);
					goto cycle_done;
				}
				loaded = true;
				if (rc) {
					memset(&baseline, 0, sizeof(baseline));
				}
			}
			if (direct) {
				memcpy(baseline.uid, mounted.uid, sizeof(baseline.uid));
				memcpy(baseline.calibration, p.channel, sizeof(p.channel));
				baseline.confirmed_g = mounted.remaining_g;
				baseline.full_g = mounted.full_g;
			} else {
				bool reuse = weight_baseline_matches(&baseline, mounted.uid,
					mounted.remaining_g, mounted.full_g, &p);
				struct weight_baseline next = baseline;
				int rc = 0;
				if (!reuse) {
					rc = weight_baseline_create(&next, mounted.uid, o.gross,
						mounted.remaining_g, mounted.full_g, &p);
				} else {
					/* Reconcile either side of an interrupted verified tag write. */
					next.confirmed_g = mounted.remaining_g;
					next.pending_g = -1;
				}
				if (!rc && (!reuse || memcmp(&next, &baseline, sizeof(next)))) {
					rc = weight_baseline_save(&next);
				}
				if (rc) {
					LOG_WRN("Baseline unavailable (%d); check initial tag mass/storage", rc);
					goto cycle_done;
				}
				baseline = next;
				LOG_INF("Baseline %s: gross=%d g initial remaining=%d g; fixed weight delta",
					reuse ? "restored" : "saved", baseline.gross_g, baseline.remaining_g);
			}
			reconcile_tare = direct;
			bound = true;
			fast_reads_left = 0;
		}
		int remaining = spool_remaining(&baseline, o.gross, mounted.empty_g);
		if (remaining < 0) {
			publish_baseline(NULL, 0, -1);
			goto cycle_done;
		}
  if (!o.valid) { publish_baseline(NULL, 0, -1); goto cycle_done; }
  publish_baseline(&baseline, o.ms, mounted.empty_g);
  /* Never attempt a tag write using cached contact or identity alone. */
  if (!found || !contact || remaining > mounted.full_g) goto cycle_done;
		int difference = abs(remaining - baseline.confirmed_g);
		bool encounter_update = (reconcile_tare && remaining != baseline.confirmed_g) ||
			(encounter_pending && (baseline.confirmed_g < 0 || difference >= REENTRY_CHANGE_G));
		if (stable < 3 || k_uptime_get() < retry_after) goto cycle_done;
		if (!encounter_update) {
			encounter_pending = false;
			reconcile_tare = false;
			if (!new_weight || o.ms < next_write || difference < CONTINUOUS_CHANGE_G)
				goto cycle_done;
		}
		/* Persist intent before touching the tag, so a restart can recognize
		 * either the old value or the successfully written pending value. */
		struct weight_baseline next = baseline;
		next.pending_g = remaining;
		next_write = o.ms + WRITE_INTERVAL_MS;
		int rc = direct ? 0 : weight_baseline_save(&next);
		if (rc) {
			LOG_WRN("Baseline intent save failed (%d); tag unchanged", rc);
			goto cycle_done;
		}
		baseline = next;
		retry_after = k_uptime_get() + 1000;
		struct nfc_request write = {.action = NFC_REMAINING, .expected_uid = baseline.uid,
			.remaining_g = remaining, .expected_remaining_g = baseline.confirmed_g,
			.expected_full_g = baseline.full_g, .check_tare = true, .expected_empty_g = mounted.empty_g};
		struct nfc_result result;
		rc = nfc_execute(&write, &result);
		if (!rc) {
			next.confirmed_g = result.remaining_g;
			next.pending_g = -1;
			rc = direct ? 0 : weight_baseline_save(&next);
			if (!rc) {
				baseline = next;
				mounted = result;
				reconcile_tare = false;
				encounter_pending = false;
				LOG_INF("NFC remaining verified: %d g", result.remaining_g);
			}
		}
		if (rc) {
			LOG_WRN("NFC remaining update failed (%d); rediscover before retry", rc);
   contact=false;
   if (rc == -ESTALE) {
    bound=loaded=false; candidate_pending=true; candidate_count=0; next_bind=0;
    publish_baseline(NULL, 0, -1);
   }
		}
cycle_done:
  {
   k_spinlock_key_t key=k_spin_lock(&published_lock);
   bool identified=have_tag && state.load_present && !candidate_pending && !waiting_unload;
#ifdef CONFIG_DRYSPOOL_CLOUD
   bool identity_changed=identified != binding_status.identified || (identified && memcmp(binding_status.uid,mounted.uid,7));
#endif
   binding_status=(struct nfc_binding_status){.identified=identified,.bound=have_tag && bound && !candidate_pending && !waiting_unload,
    .present=contact && state.load_present,.changing=candidate_pending || waiting_unload, .empty=state.empty,
    .mount_id=state.load_present && !candidate_pending && !waiting_unload ? mount_id : 0,
    .tag_remaining_g=have_tag && mounted.formatted ? mounted.remaining_g : -1,
    .nominal_g=mounted.nominal_g,.empty_g=mounted.tare_g,
    .tare_invalid=bound && o.valid && state.load_present && mounted.empty_g > o.gross};
   /* Offset by one so the zero-initialized state means unknown (PLA is type 0). */
   if (have_tag && mounted.formatted && !candidate_pending && !waiting_unload && state.load_present)
    {
     binding_status.material_code=mounted.type+1;
     memcpy(binding_status.color,mounted.color,sizeof(binding_status.color));
    }
   if (have_tag) {
    manual_mount=0;
    memcpy(binding_status.uid,mounted.uid,7);
   }
   sync_grams=o.valid && o.gross>=0 && o.gross<=5000 && mounted.empty_g>=0 ? o.gross-mounted.empty_g : -1;
   binding_status.sync_ready=binding_status.bound && binding_status.present && o.valid &&
    published_valid && stable>=3 && mounted.empty_g>=0 && sync_grams>=0 && sync_grams<=mounted.full_g;
   k_spin_unlock(&published_lock,key);
   if (fast_reads_left && (just_confirmed || new_weight) && identified && !bound &&
       contact && o.valid && o.gross >= 80 && mounted.formatted &&
       (mounted.empty_g >= 0 || (mounted.remaining_g >= 0 && mounted.full_g >= mounted.remaining_g))) {
    fast_reads_left--;
    k_sem_give(&scale_wake);
   }
#ifdef CONFIG_DRYSPOOL_CLOUD
   /* New weights already wake the reporter when main publishes the sample. */
   if (identity_changed && !new_weight) dryspool_cloud_notify();
#endif
  }
  nfc_weight_unlock();
  if (new_weight) {
   atomic_set(&completed_seq, incoming.seq);
   k_sem_give(&observation_done);
  }
	}
}
K_THREAD_DEFINE(nfc_scale_thread, 4096, scale_nfc_worker, NULL, NULL, NULL, 8, 0, 0);
