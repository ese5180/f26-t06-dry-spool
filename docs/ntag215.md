# DrySpool NTAG215 Implementation Based on the OpenPrintTag Data Format

The box reads a single NTAG215 over NFC-A. It carries spool metadata in an NFC Forum Type 2 NDEF MIME record. The tag UID identifies the physical tag. Read, initialize, edit and update weight work from a serial shell with no scale, network or account. Prusa NFC-V tags and native printer setup are outside this build.

## Build on nRF Connect SDK 3.4.0

From the repo root in an NCS toolchain terminal, initialize the pinned C implementation of ST RFAL once.

```sh
git submodule update --init firmware/vendor/st25rx00
west build --no-sysbuild -b nrf7002dk/nrf5340/cpuapp -d build-reader firmware/tests/nfc_reader
```

The stand-alone reader is a RAM-linked application for the application core. A debugger must start its reset vector in RAM. Reset returns control to the installed firmware. From the SDK terminal, start an interactive session (use your own UART and probe serial):

```powershell
python firmware/tests/nfc_reader/run_ram.py build-reader/zephyr/zephyr.elf --port COM7 --probe 1050794921
```

Enter `nfc scan`, or enter `quit` to reset. For a single scan, append `--command "nfc scan"`. The helper uses SEGGER J-Link Commander and the SDK Python packages pyserial and pyelftools. For a regular bench firmware image with the same shell, build the existing offline app.

```sh
west build --no-sysbuild -b nrf7002dk/nrf5340/cpuapp -d build-nfc firmware -- -DEXTRA_CONF_FILE=config/nfc.conf -DEXTRA_DTC_OVERLAY_FILE=config/nfc.overlay
```

For the signed connected app, use the private configuration and signing material from the [firmware guide](../firmware/README.md). In an NCS PowerShell terminal:

```powershell
west build --sysbuild -b nrf7002dk/nrf5340/cpuapp/ns -d build-nfc-cloud firmware -- "-DEXTRA_CONF_FILE=local.conf;config/nfc.conf" "-DEXTRA_DTC_OVERLAY_FILE=config/nfc.overlay"
```

To enable the optional scale adapter, append `config/nfc-scale.conf` to the same semicolon-separated configuration list. NFC is opt-in for both board targets.

## Wiring used on the bench

| nRF7002 DK | X-NUCLEO-NFC10A1 | Direction |
|---|---|---|
| P1.15 | CN5 pin 5, SCLK | DK to reader |
| P1.14 | CN5 pin 6, MISO | Reader to DK |
| P1.13 | CN5 pin 7, MOSI | DK to reader |
| P1.12 | CN5 pin 8, /SS | DK to reader |
| P0.05 | CN8 pin 1, IRQ_MCU | Reader to DK |

Use the existing common ground and level-shifted wiring between the DK I/O reference and the shield’s 3.3 V domain. The shield uses its 3V3 and 5V inputs. The driver samples the IRQ line during a command and turns the RF field off after each session. [ST board manual, schematic and connector tables](https://www.st.com/resource/en/user_manual/um3414-getting-started-with-the-nfc-card-reader-expansion-board-based-on-st25r200-for-stm32-nucleos-stmicroelectronics.pdf)

## Serial acceptance without a scale

Open the DK application UART at 115200, 8N1. Place one tag flat over the reader antenna. In these examples replace `UID` with the 14 hex digits returned by your own scan. Use an expendable blank tag for initialization.

```text
nfc scan
nfc init UID
nfc set UID type 1
nfc set UID name "Bench PETG"
nfc set UID brand "DrySpool test"
nfc set UID color 186CB4
nfc set UID diameter 1.75
nfc set UID full 1000
nfc set UID empty 200
nfc set UID nozzle_min 230
nfc set UID bed_min 65
nfc remaining UID 620
nfc scan
```

The expected result is PETG (enum 1), color #186CB4 and 620 g remaining. The shell also accepts `nozzle_max` and `bed_max`. An absent numeric field prints as -1 except for the optional diameter, whose displayed micrometer value defaults to 0. `remaining` sets an explicit initial remaining mass; no empty-spool weight is needed. The tag stores 380 g consumed, using actual full weight when available and nominal full weight as the fallback. Reboot and scan again to check persistence. Remove the tag and scan to check absence, then place a different tag and verify the UID changes. Sending a write for the original UID must fail before changing the replacement tag.

## Using the Dashboard

Sign in to the owner account and open the box detail. On the next Dashboard refresh, a successful mount scan with a populated tag shows that spool’s profile and illustration color automatically. This also works when the page opens after detection. The server uses the tag UID to keep manual edits associated with their spool. A blank or missing tag keeps the saved box profile available. Web refreshes read the cloud report without issuing NFC commands. **Read from tag** copies the confirmed material type, full product name, color, brand, labeled filament weight, empty spool weight, diameter, and nozzle and bed temperature limits into the selected box’s Filament profile. A successful read persists across refreshes. A blank tag on API v3 firmware offers **Set up new spool**: enter its unused filament net mass, then write the saved profile, nominal mass and initial remaining mass in one verified operation. API v1/v2 devices require a firmware update for this flow. **Write to tag** copies the saved profile to the scanned UID and verifies the write on the box. Weight is preserved. A color swatch is identified by its hex value. Save or cancel an open edit to enable the tag buttons. Optional fields left blank in the editor are cleared from the box profile. When writing to an existing tag, an explicitly cleared empty spool weight is removed on API v5; other blank specifications, product name and brand keep the values already on the tag. The labeled weight is the net filament weight printed on the packaging. The stored actual full weight takes precedence for remaining-weight calculations. Changing the labeled weight preserves the last known remainder and rejects an impossible reduction. Remaining weight is read-only in the profile editor. NFC API v2 firmware enables writes of numeric specifications.

## Weight trigger

The optional adapter receives calibrated gross mass, independent of the NFC API. Tare the empty platform and calibrate both channels using the [firmware guide](../firmware/README.md). From firmware 0.2.7, the first valid platform measurement of 80 g or more starts NFC discovery. Two reads of the same UID at least 100 ms apart confirm identity. The dashboard can then show material and color while the scale settles. Live remaining mass requires a usable weighing profile and three fresh gross measurements within 3 g of the first. A confirmed unload rearms discovery. Starting with firmware 0.2.8, one valid, calibrated A/B observation of 0–20 g releases the binding immediately, including a brief physical lift. An invalid channel or out-of-range value cannot confirm removal. After two matching UID reads on a newly identified spool, the scale can skip up to three normal idle intervals while acquiring the stable initial net weight. The full ADC settling, channel averages, RF quiet window and tag-write checks still apply. While a mounted spool is unidentified, the worker runs consecutive discovery transactions independently of scale sampling. An empty poll releases the RF field and allows an 8 ms recovery pause before the next transaction; reader errors or contention use a 250 ms retry pause. These pauses are in addition to driver and transaction time. Fresh weight observations wake the worker immediately. After a successful read the worker continues checking presence, with a 100 ms pause between checks. Lost contact followed by reacquisition triggers a stable-weight update for a change of at least 3 g, without waiting for the periodic check. Invalid weights, samples at or below the unload threshold, and a scale report more than six seconds old suspend attempts. Manual scans remain available. From 0.2.9 a continuously readable tag is eligible after 60 seconds and a change of at least 2 g. Binding with a valid tare also reconciles any whole-gram discrepancy once stable. On API v5, a confirmed empty-spool weight selects direct subtraction from calibrated gross mass. When the tag has no tare, remaining mass uses the first stable gross weight and the tag’s initial remaining value as a fixed baseline, stored per UID across reboots. Updates require three observations within 3 g and preserve A/B calibration and platform zero. See the [current bench results and limitations](../firmware/README.md#nfc-remaining-mass-from-a-fixed-first-weight-baseline); fast rotation is not guaranteed.

## Tag memory and updates

The NXP NTAG215 has 504 physical user bytes. The factory capability container on the bench tag is `E1 10 3E 00`, exposing 496 bytes for Type 2 data. The physical write path is confined to pages 4–127, checks static/dynamic locks and password configuration and reads back changed pages. A freshly initialized tag gets an FFF main region and a separate 32-byte auxiliary region inside the 208-byte MIME payload. Existing records are found by MIME type. Unknown CBOR entries and neighboring NDEF records are preserved. This version declines writes to protected tags, TLV length fields that span two physical pages and layouts containing reserved-memory or lock-control TLVs. Unrecognized nonempty content cannot be initialized as blank.

Writes stage a zero NDEF length, verify changed pages, then publish the length. Interrupted blank initialization can resume when every affected page matches the known empty-format template. A failed edit can resume within the active transaction after reselecting the same UID. Loss of power during a multi-page edit can leave an unpublished record. Preserve a separate copy of valuable tag data before editing. UID, capability container, OTP, dynamic locks and configuration pages have no application write API.

## Sources and tests

### Bench results, November 25, 2026

One X002VLT55X NTAG215 on a real X-NUCLEO-NFC10A1 was initialized from factory blank. The reader returned IC identity `A9`. The tag returned UID `042E28186F6181` and GET_VERSION `00 04 04 02 01 00 11 03`. The Zephyr shell on COM7 read back the test profile after the RF field was turned off and the DK was reset.

| Test | Observed result |
|---|---|
| Profile | PETG, Bench PETG, DrySpool test, #186CB4, 1.75 mm, minimum nozzle 230 °C and bed 65 °C |
| Write with a different expected UID | Rejected with `-ESTALE` |
| Move the tag about 15 cm away | Two scans and a write addressed to the previous UID returned `-ENODEV`. The reader returned no cached profile. |
| Return the same tag to the antenna | Two scans returned the original UID and 620 g. An intervening write with the wrong UID was rejected. |
| Supply 819 g and then 820 g through the shell, with a 200 g empty spool | Separate physical scans returned 619 g and 620 g. Other profile fields persisted. Both gross weights were manual test inputs. |
| Firmware unit tests | Nine Zephyr tests passed on Cortex-M3 QEMU, including a published OpenPrintTag fixture, neighboring records, mount hysteresis, lost write acknowledgement, protected pages and changed UID. |
| Dashboard | Sixteen Node tests passed and the Next.js production build succeeded. |
| Firmware builds with the optional scale adapter | Offline app: 114,040 B flash and 25,696 B RAM. Connected nonsecure app: 752,912 / 778,090 B flash and 386,824 / 409,600 B RAM. The MCUboot/TF-M sysbuild generated a signed application and a DFU ZIP. |

The initial tests ran in RAM. For the connected acceptance, the installed application slot was backed up and its signature verified. The newly signed firmware was flashed only to the application slot. The DK reconnected to Wi-Fi and nRF Cloud with its stored credentials.

In Chromium, **Scan tag** returned the physical tag and its original blue swatch. The demo account then saved PETG with an amber swatch (`#D77B22`). **Write saved profile to tag** returned “Filament written and verified.” A second scan returned amber and 620 g. After a DK reset, an independent COM7 scan returned the same UID, amber, 620 g, diameter and temperatures. The browser test loaded the locally built Dashboard and called its production API handlers in process using the signed-in account. The test used real Supabase ownership, nRF Cloud and the physical DK. [Dashboard scan result](../image/ntag215-dashboard.png)

All physical writes targeted one authorized tag. Blank initialization was tested on hardware through the reader, and the browser write was tested on the initialized tag. Automatic removal and mounting of two distinct spools on a calibrated weighing platform remains to be verified.

### References and reproduction

- [OpenPrintTag specification at the reviewed revision](https://github.com/OpenPrintTag/openprinttag-specification/tree/979482192cd38f98066d4e64377c224d47810b14) provides the MIME type, CBOR field definitions, material enums, units and region semantics under the MIT license. The [license copy](../mobile/lib/OpenPrintTag-LICENSE) accompanies the enum table.
- [NXP NTAG213/215/216 data sheet](https://www.nxp.com/docs/en/data-sheet/NTAG213_215_216.pdf) defines GET_VERSION, FAST_READ, page writes, lock and authentication configuration.
- [Pinned ST25Rx00 source](https://github.com/CrabLabsLLC/ST25Rx00/tree/97d841ee273950187739cd829b7d045ed926c578) supplies C RFAL. The wrapper repository has a Crab Labs MIT license. Original ST source files retain their separate ST copyright and license notices. DrySpool provides the Zephyr SPI/IRQ port and a bounded worker wait. CBOR uses the SDK's Apache-2.0 zcbor module.
- Run `west build --no-sysbuild -b qemu_cortex_m3 -d build-nfc-tests firmware/tests/nfc`, then `west build -d build-nfc-tests -t run`. From `mobile/`, run `pnpm test` and `pnpm build`.

### New-spool setup (NFC API v3)

The authenticated dashboard sends `op: provision`, the scanned UID, saved filament metadata/specifications and integer `initialG` (1–5000). For a new unused spool, `specs.nominalG` equals `initialG`. The firmware checks expiry and UID, accepts only a blank supported Type 2 tag, prepares metadata and remaining mass before committing, and reports success only after the existing page-write verification. This is not a claim of atomic multi-page writes across power failure.

The command does not call calibration, tare, zero or baseline deletion. The existing scale worker subsequently establishes and persists the new UID's fixed baseline after stable calibrated weighing; no initial empty-spool mass is required. Keep the spool on the holder and tag in range. A tag-write acknowledgement alone does not prove baseline creation.

Run the dedicated service tests with `west build --no-sysbuild -b qemu_cortex_m3 -d build-provision-tests firmware/tests/nfc_provision`, then `west build -d build-provision-tests -t run`. They exercise the real NFC service/model with simulated tag storage, not physical RF hardware.

### Confirmed replacement (NFC API v4)

`op: replace` supplies a fresh profile, capacity, initial remaining and both `uid` and `confirmUid`. The server requires ownership, a fresh device report, matching confirmation and supported firmware. A normal reset accepts a recognized existing spool; a pending UID-specific reset marker also permits recovery after interrupted tag writes.

Firmware takes the same outer transaction mutex as the scale worker (before the NFC reader mutex), prepares fresh metadata, persists an in-progress marker for exactly `dryspool/nfc-baseline-v1/<UID>`, invalidates the cached baseline generation, writes and verifies the tag, then deletes that one baseline record. The worker discards cached stability and reloads before creating a new baseline. On failure the marker remains and prevents automatic rebuilding against old data, including after reboot. No `dryspool/v2` calibration or other UID record is modified. The physical UID and tag configuration/lock pages remain outside the writable region.

### Dashboard weight sync (API v6)

**Save & write to tag** acknowledges the profile write. With a modified tare, the box subsequently recalculates net mass from stable gross weight and automatically verifies the remaining-weight write on the same tag. If write confirmation is lost, **Retry write** reads the physical tag before repeating the operation.
