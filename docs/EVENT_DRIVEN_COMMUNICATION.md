# Event-driven cloud communication

This change preserves nRF Cloud, Memfault HTTPS diagnostics/signed OTA, the
ST25R200/NTAG215 reader, weight-triggered NFC, A/B calibration, platform zeros,
and persisted NFC weight baselines. It does not change the scale driver or
sampling cadence. Source changes alone do not activate the deployed system.

## Paths

- CoAP remains the default firmware profile. It still checks desired state on
  its timed compatibility path, but new samples and fan results wake reporting.
- The opt-in MQTT profile subscribes through Nordic's MQTT library. The receive
  callback can queue a complete fan command. On connection or a changed command,
  the worker fetches full desired state to recover fields omitted from a delta.
  It remembers command IDs and the contents of partial deltas so repeated
  notifications do not trigger another fetch. A failed query gets up to three
  attempts per cycle, five seconds apart. NFC work runs outside the callback.
  [MQTT recovery and hardware results](../firmware/README.md#mqtt-session-recovery-2026-12-01)
- A dedicated fan worker owns GPIO writes. Commands wake it immediately;
  humidity observations wake automatic control. Network/NFC/ADC waits do not
  run in that worker. Expired queued commands are discarded. Command TTL is
  not a timer that resets an already-applied manual mode.
- Sensor publication and fan-result publication are independent. A fan result
  does not advance sensor timestamps. Command IDs are acknowledged only after
  successful GPIO application; GPIO state is not tachometer feedback.
- MQTT reported state and history remain in nRF Cloud. MQTT acknowledgements
  are retained for resending after reconnect, since socket-send success alone
  does not prove the cloud stored the state.
- Browser updates use nRF Cloud Message Routing -> Vercel webhook -> Supabase
  Postgres Changes -> browser. Realtime sends only an invalidation (serial and
  nonce); the browser then performs an ownership-checked REST read. This is
  event-triggered retrieval, not periodic REST polling in the healthy path.
- Initial load, reconnect, foreground return and explicit UI mutations refresh
  once. Multiple notifications during a read coalesce into one trailing read.
  A failed read is retried; broken/disabled Realtime retains the old five-second
  polling fallback, labelled in the UI. JWT renewal and WebSocket keepalives
  are connection maintenance, not sensor-data polling.
- NFC's existing bounded server-side wait for a specific operation receipt is
  retained. It is not a continuous dashboard polling loop.

## Build and rollback

Use an NCS 3.4.0 toolchain terminal from the repository root. Use different build
directories for the transports: sysbuild caches the configuration-file list.

```sh
west build --sysbuild -b nrf7002dk/nrf5340/cpuapp/ns \
  -d build-mqtt-push firmware -- -DDRYSPOOL_TRANSPORT=mqtt \
  '-DEXTRA_CONF_FILE=local.conf;config/nfc.conf;config/nfc-scale.conf' \
  -DEXTRA_DTC_OVERLAY_FILE=config/nfc.overlay
```

For CoAP, use a separate directory and `-DDRYSPOOL_TRANSPORT=coap` (the default).
Existing private configuration and signing keys are consumed by the build;
never copy them into reports or browser assets. Do not mass erase the device:
calibration, Wi-Fi credentials, cloud certificates and NFC baselines must remain.

MQTT uses `mqtt.nrfcloud.com:8883` with the Nordic SDK's TLS credential handling.
Verify the actual device certificate, root CA, cloud association and network
allow MQTT before switching the demo board. A successful compile does not prove
that a certificate provisioned for the current CoAP endpoint has the required
MQTT trust chain/permissions. CoAP and MQTT are build alternatives, not two
simultaneous connections or an automatic runtime protocol failover.

## Vercel / Supabase / nRF Cloud activation

1. Apply `mobile/db/002_device_events.sql` after migration 001 in Supabase.
   It is safe to rerun this migration when the event table already exists.
   It creates a small invalidation table in the `supabase_realtime` publication.
   Row Level Security permits users to read only their currently owned devices;
   browser inserts/updates are forbidden. Service-role access stays server-side.
2. Deploy mobile to Vercel. Initially leave `DRYSPOOL_REALTIME_ENABLED` unset.
3. Configure server-only `DRYSPOOL_ROUTING_TOKEN` with a newly generated random
   token of at least 32 characters. Automatic verification echoes the authenticated
   request's `x-nrfcloud-team-id` header. `DRYSPOOL_ROUTING_TEAM_ID` is an optional
   explicit override. On the deployed organization, verification required this
   override using the Team ID reported by the SDK; echoing only the incoming
   header returned HTTP 200 but left the destination unverified.
   Tokens are not logged; existing Supabase settings remain.
4. In nRF Cloud Message Routing create an HTTPS destination at
   `https://<your-dashboard>/api/webhooks/nrfcloud`, select the `shadow` category,
   and enter the same routing token in the destination's Token field (sent as
   `x-api-key`). Keep SSL verification enabled. Confirm destination verification
   and a successful test delivery. Do not use the cloud organization auth token
   as the webhook token.
5. Verify that a real shadow update creates/updates an invalidation row. Test
   and verification envelopes intentionally do not create device rows. Unknown
   devices and unrelated topics are ignored; malformed/oversize batches and
   invalid authentication are rejected. Duplicate/out-of-order notifications
   cannot overwrite sensor state because they only trigger a fresh shadow read.
6. Set `DRYSPOOL_REALTIME_ENABLED=true` and redeploy Vercel. Sign in, check the
   Live updates label, and inspect that data requests follow notifications.
   `/api/realtime` supplies only the signed-in user's short-lived access JWT and
   Supabase public connection settings. No refresh token, service-role key or
   nRF Cloud token is sent to the browser. The JWT is held in memory, not storage.
7. Test/flash the MQTT firmware separately after preserving a known-good image.
   Browser push can be validated with the existing CoAP firmware first.

Rollback: disable the Realtime flag to resume the existing webpage polling;
flash the retained CoAP profile without erasing settings to restore that
transport. The new database table can stay in place.

## Required hardware / hosted acceptance checks

- Timestamp click, MQTT desired receipt, GPIO result, reported state and browser
  receipt. Test On/Off/Auto, duplicate delivery, expired commands and failed GPIO.
- Confirm that commands execute while scale acquisition or NFC operations are
  in progress, and that automatic fan hysteresis remains correct.
- Confirm the browser does not query `/api/devices` every five seconds while
  Live updates is healthy. Verify initial/reconnect reconciliation and fallback.
- Disconnect Wi-Fi and restore it. Confirm local control continues, expired
  commands are not executed, and retained MQTT receipts converge in the shadow.
- Mount/remove/change tags, read/write a tag, compare remaining mass, reboot,
  and verify A/B gains, platform zeros and NFC baseline persistence unchanged.
- Confirm user A cannot subscribe to user B's event rows or operate B's device.
- Measure RAM high-water marks during MQTT reconnect + NFC + HTTPS OTA. Linker
  allocations do not establish peak runtime memory or sustained reliability.

Actual latency still includes Internet RTT and message-routing batching. New
measurements arrive at the unchanged sensor cadence; push does not increase
sensor sampling rate. No end-to-end latency claim is made without a hardware
and hosted run.

## References

- nRF Cloud command transport distinction:
  https://docs.nrfcloud.com/docs/legacy-nrfcloud/device-messages
- Message Routing envelopes and shadow updates:
  https://docs.nrfcloud.com/docs/best-practices/mrs-quickstart
- Webhook authentication and verification:
  https://docs.nrfcloud.com/docs/legacy-nrfcloud/receiving-messages
- Supabase Postgres Changes:
  https://supabase.com/docs/guides/realtime/postgres-changes

## Local validation (2026-11-29)

- Mobile: 27 Node tests pass, including routing authentication/batching, RLS
  owner isolation/write denial, Realtime subscription/fallback/cleanup and the
  existing fan/NFC/ownership behavior. Next.js production webpack build passes.
- Host C: fan hysteresis, telemetry validity, calibration, A two-point
  calibration, profile migration, shell commands, NFC weight baseline,
  event-driven snapshots and cloud command receipts pass (9 executables).
- Both connected CoAP and MQTT profiles build with NFC and weight trigger,
  producing signed firmware and DFU archives. MQTT application after runtime
  diagnostics and transform decoding fix: 755,440 / 778,090 bytes Flash and
  387,512 / 409,600 bytes RAM. CoAP application: 759,416 bytes Flash and
  388,104 bytes RAM. Runtime stack high-water marks remain unverified. Hosted end-to-end measurements follow below.
- Production web deployment, realtime environment flags and authenticated
  webhook are configured. The administrator applied the event migration;
  an authenticated invalidation write returned 200. The nRF Cloud Shadow
  destination is Verified and Enabled. The signed-in dashboard subscribed
  successfully and displays Live updates. Actual routed shadow notifications
  returned HTTP 200 and updated the signed-in page without manual refresh.
  After the firmware correction, three measured click-to-visible-confirmation
  runs were Off 1.441 s, On 1.142 s and Auto 1.023 s. Serial logs confirmed the
  corresponding GPIO applications; these are small-sample cloud round trips,
  not motor tachometer measurements or a long-term latency guarantee.
- DK 1050783542 (cloud ID 3D01A0FA7D2FBAB1) was backed up before programming.
  Range-only programming preserved all 64 KiB at 0xf0000..0xfffff byte for byte
  before reboot. After boot, NVS metadata changed, but decoded dryspool/v2
  (72 bytes) and NFC baseline (64 bytes) still matched the original backup.
- Runtime testing exposed an SDK integration bug: transform results have
  already had the wire-level `tf` property detached. The MQTT callback now
  reads `dryspool` directly from `transform->result.obj.json`.
- The pre-flash firmware already reported unavailable BME280 and NAU7802
  readings. Do not claim valid sensor telemetry or physical fan rotation based
  on a successful cloud connection or a GPIO acknowledgement alone.
- At the user's request, MCUboot and the application were then fully overwritten
  across 0x00000..0xeffff using range erase and read verification. The entire
  64 KiB persistent region matched immediately before/after this operation.
  Startup briefly produced BME readings around 23.4 C / 30% RH, then I2C errors
  returned; load-cell acquisition remained unavailable. The user then reported
  cycling external power. The page briefly received about 22.5 C / 75.4% RH
  and Auto turned the fan on, but subsequent I2C failures returned the page to
  No reading and the fan to its fail-safe off state. Sustained sensor recovery
  and a complete DK cold-reconnect test are not established by this run.
  The user confirmed physical fan start/stop during the command tests.
  No tare/calibration/NFC-write was performed.

The new host tests are `firmware/tests/readings_events_test.c` and
`firmware/tests/shadow_events_test.c`. The latter uses cJSON from NCS and the
`cloud_fakes` and `fakes` include directories. On this workstation host C tests
need `-isysroot /Library/Developer/CommandLineTools/SDKs/MacOSX15.4.sdk` because
of the installed compiler's incompatibility with the default macOS 27 SDK.
