# DrySpool web Dashboard

Event-driven cloud transport and Vercel push setup: [implementation and activation guide](../docs/EVENT_DRIVEN_COMMUNICATION.md). CoAP and browser polling remain the default until the opt-in profiles are enabled.

The Dashboard reads each box's temperature, humidity, filament remaining, fan
and firmware state from nRF Cloud. Sign in with your DrySpool account. **Monitor** shows readings,
**Devices** manages boxes, and **Settings** contains account controls. The
server checks ownership for readings, settings and fan commands.

The Carbon interface uses a desktop sidebar and phone bottom navigation.
Monitor opens the first box. Use Choose box to switch devices or select All
boxes for the overview. Humidity, temperature, and filament remaining share
the same visual emphasis. Product artwork is illustrative. Readings and
controls continue to follow the selected device's reported state.

### Edit filament material and color

Select a real box in **Monitor**, then choose **Filament → Edit filament**.
With a readable tag, **Save & write to tag** saves the profile to the box's cloud record, then asks the box to write and verify the same physical UID. Without a readable tag, **Save profile** saves the edit online. A missed device confirmation leaves the saved profile available and offers **Retry write**. Retry checks the tag contents first.

The authenticated `PUT /api/devices/:serial/filament` endpoint checks ownership
and validates the profile before merging only `desired.config.filament` in the
box's nRF Cloud shadow. No database migration is needed. Cloud write access is
required; a rejected save keeps the draft and shows an error. Stored profiles
contain `material`, `color`, optional `colorHex`/`brand`, server-set `source: manual`,
`version: 1`, and `updatedMs`. The editor also supports product name, labeled and empty-spool weights, diameter, and nozzle/bed temperature ranges. In **Monitor**, a successful automatic mount scan can select the tagged spool and update its displayed profile and illustration color. Manual edits are associated with the current UID when available.

Storage guidance is shown for supported materials, with humidity warnings only
when a fresh reading is available. Custom materials do not receive guessed limits.

### Physical spool tags

On boxes with automatic spool identification, mounting a tagged spool updates the selected box’s Filament profile with the confirmed material, product name, color, brand and available weight and printing specifications. A successful read persists across refreshes. For a blank tag on NFC API v3 or newer, edit the filament and enter the labeled net weight of the new spool. Ordinary edits preserve its remaining weight. Boxes without automatic identification retain **Read from tag**. Open **Reuse this tag** to overwrite a recognized tag for a different spool. The box automatically reconciles remaining mass after a tare change when the tag is reachable and weight is stable. Estimated print time uses live net mass and a visible, editable example consumption rate (15 g/h). Use the slicer's grams divided by print hours for a job-specific estimate. In Auto, the box follows the mounted material. **Use custom thresholds** explicitly enables saved manual limits. See the [reader setup and hardware checks](../docs/ntag215.md).

## Configure a development or staging instance

1. Prepare a Supabase project with email/password authentication. Apply
   [the ownership migration](db/001_device_ownership.sql) using the project's
   SQL editor or migrations process. Enable email confirmation. Allow
   `<dashboard-origin>/auth/callback` as an Auth redirect URL and configure
   email delivery for the intended test accounts.
   Also allow `<dashboard-origin>/auth/callback?next=/reset-password` for
   password recovery. Confirm sign-up and recovery emails return to the public
   HTTPS dashboard. The built-in sender restricts recipients, so configure
   custom SMTP before accepting registrations from customers. See
   [Supabase email delivery](https://supabase.com/docs/guides/auth/auth-smtp).
2. Copy `.env.example` to `.env.local` for local testing. Configure staging
   variables in Vercel if the team uses a staging project.

| Variable | Value |
| --- | --- |
| `NRF_ORG`, `NRF_PROJECT` | Organization and project slugs for the registered DrySpool boxes |
| `DRYSPOOL_OAT` | Server-only nRF Cloud Organization Auth Token with device shadow read/write permissions |
| `SUPABASE_URL`, `SUPABASE_PUBLISHABLE_KEY` | Supabase project URL and its publishable authentication key |
| `SUPABASE_SERVICE_ROLE_KEY` | Server-only key for ownership queries |
| `DRYSPOOL_WEB_ORIGIN` | Dashboard origin for email confirmation links, e.g. `https://your-staging-dashboard.example` |
| `NEXT_PUBLIC_NRF_CLOUD_RELEASES_URL`, `NEXT_PUBLIC_NRF_CLOUD_METRICS_URL` | Optional links to existing team cloud tools |

Use Node 24 and the pnpm version in `package.json`.

```sh
pnpm install --frozen-lockfile
pnpm test
pnpm build
pnpm start --hostname 127.0.0.1
```

Open `http://127.0.0.1:3000`.

## Customer account and first setup

Customers register and sign in through DrySpool. The team maintains Supabase,
nRF Cloud, device certificates, and hosting. The customer does not create a
provider account or enter service keys.

The account screen supports email confirmation, resending confirmation, and
password recovery. Email links currently use PKCE, so open the link in the same
browser where the request started. An expired link returns to a retry screen.
Test actual inbox delivery and recovery before inviting external customers.

## Assign and verify a box

1. Register the device in nRF Cloud using the [team guide](../docs/TEAM_SETUP_AND_DEMO.md#4-add-a-new-dk-to-nrf-cloud), then configure Wi-Fi through the [serial shell](../firmware/README.md#connect-to-wi-fi-and-nrf-cloud).
2. Create and confirm the dashboard account. In Supabase's SQL editor, insert its Auth user UUID and the registered device serial into `public.dryspool_devices` (`serial`, `owner_id`, `label`). Device assignment is an administrator operation; the application service role can only read and rename existing rows.
3. Sign in and compare temperature and humidity against the serial output. Calibrate both load cells and set empty-spool mass before checking filament weight.
4. Send a fan command and wait for confirmation from that box. Power it off; after 45 seconds the dashboard disables controls and marks readings as last recorded.
5. Verify a second account cannot read or operate the first account's box.

See [firmware verification](../firmware/README.md#verify-a-signed-firmware-update) for signed updates.

### Set up a new, unused spool without UART

1. Place the new spool on the calibrated holder with its blank tag in range. Wait for automatic detection. On boxes without automatic identification, choose **Read from tag**.
2. In **Edit filament**, select the material and a color swatch.
3. Enter **Labeled filament weight** (for example 1000 g, excluding the spool) and choose **Save & write to tag**.
4. Wait for the verified tag receipt. The command writes metadata, nominal capacity and initial remaining mass together. Keep the spool still: the existing weight worker automatically saves its UID-specific baseline after three stable calibrated observations.
5. The tag confirmation is not a baseline confirmation. **Live remaining** appears only when valid weight telemetry arrives; otherwise the page asks the user to wait for stable calibrated weighing.

This operation is only for blank tags and requires NFC API v3. It does not expose arbitrary resets of used-spool remaining mass. The server checks ownership, freshness, pending requests, the scanned UID, material/color and integer mass (1–5000 g). Firmware independently checks the physical UID and blank state before writing. Existing tag edits still preserve remaining mass. No calibration, platform zero, fan setting or other UID's baseline is changed. After a timeout, **Retry write** checks whether the first write already initialized the tag.

Software validation (2026-11-30): 30 mobile tests, production web build, signed MQTT/NFC firmware build, four QEMU service tests and existing fixed-baseline tests passed. The subsequent API v4 hardware run initialized a blank tag through the production Dashboard and confirmed the result with a separate read.

### Replace an existing spool (NFC API v4)

After the tag is identified, open **Filament → Reuse this tag**. The reset form starts with fresh fields rather than copying the old spool: fill material, color, optional product/brand/printing specifications, labeled capacity, and initial remaining mass. For a new 1 kg spool, use 1000 g for both; for a used spool, enter its actual remaining mass. Empty optional fields are cleared. Check the confirmation naming the current UID, then choose **Reset and save new details**. Cancel does not write anything.

Reset replaces the recognized tag's user data and invalidates only that UID's stored weighing baseline. The hardware UID, calibration, platform zero, fan thresholds and other UIDs' baselines are retained. The new baseline is established by stable calibrated weighing after the verified reset; the tag receipt alone is not a baseline confirmation. Firmware v1–v3 devices show an upgrade notice and cannot receive reset commands from this UI.

A persistent per-UID reset marker blocks automatic weight writes if reset is interrupted. Keep the same tag in range, read again and retry reset with explicit UID confirmation. The firmware can recover a partially written tag only when that UID has its own pending reset marker. It does not blindly erase arbitrary unsupported tags. Multi-page tag writes are not atomic on power loss.

Validation: 33 mobile tests; 7 real-service QEMU cases; 13 NFC/worker regression cases (including resetting a still-mounted UID); host settings test proving selected-UID deletion and byte-identical other baseline/calibration/zero/threshold records. Production web and signed firmware builds pass. The [API v4 hardware acceptance record](../firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) documents a verified physical reset and blank-tag setup on one DK. It also records intermittent scale errors.

The Monitor page refreshes its authorized device snapshot on routed Supabase events.
A visible tab also checks after 15 seconds of event silence. If subscriptions are
unavailable it polls every five seconds, briefly every 1.2 seconds while an online
box is identifying a spool or waiting for live weight. Hidden tabs suspend polling.
