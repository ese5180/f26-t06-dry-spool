# DrySpool MVP firmware

Event-driven cloud transport and Vercel push setup: [implementation and activation guide](../docs/EVENT_DRIVEN_COMMUNICATION.md). CoAP and browser polling remain the default until the opt-in profiles are enabled.

The nRF7002 DK reads enclosure temperature and humidity from a BME280, estimates remaining filament from two load cells connected to channels A and B of one NAU7802, supporting one spool, and controls the circulation fan. With Wi-Fi, it sends readings to nRF Cloud over CoAP/DTLS (default) or MQTT/TLS (opt-in) and downloads signed firmware updates over HTTPS through Memfault Release Management. Weighing, calibration, fan control, and the serial shell also work offline.

## Phone dashboard

Each fully provisioned MVP box runs a connected build and joins Wi-Fi directly. A board running the standalone BME-only bench image outputs to UART only. The [mobile dashboard](../mobile/README.md) reads each board’s own cloud shadow for temperature, humidity, filament remaining, fan controls and firmware state. Start with one box and add the others as they are provisioned.

## Firmware layout

The local loop in [main.c](src/main.c) reads the sensors and publishes a sample. A [dedicated fan worker](src/control/fan_worker.c) applies the GPIO output when humidity changes or a command arrives. Each channel carries its own validity flag, so a scale error leaves humidity control available.

| Feature                                            | Implementation                                                                                                                  |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| Temperature and relative humidity                  | [BME280 sensor](src/sensors/bme280.c)                                                                                            |
| NFC spool identity, material and remaining weight  | [Independent reader and optional scale trigger](../docs/ntag215.md)                                                              |
| Load cell sampling                                 | [NAU7802 ADC](src/sensors/nau7802.c)                                                                                             |
| Humidity thresholds and fan output                 | [Fan hysteresis](src/control/fan.h) and [GPIO driver](src/control/fan.c)                                                          |
| Tare, calibration and conversion to net grams      | [Calibration](src/spool/calibration.c)                                                                                           |
| Serial commands and saved spool settings           | [Shell commands](src/shell/commands.c) and [persistent profile](src/spool/profile.c)                                              |
| Wi-Fi link and nRF Cloud session                   | [Connection and retry loop](src/cloud/cloud.c)                                                                                   |
| Measurement uploads                                | [Telemetry sender](src/cloud/telemetry.c), [CoAP/MQTT transport](src/cloud/transport.c) and [latest sensor sample](src/readings.c) |
| Trial image confirmation after an update           | [Local health check and confirmation](src/ota/trial_image.c)                                                                     |
| Dashboard fan commands and acknowledgements        | [Device shadow](src/cloud/box_shadow.c)                                                                                          |
| OTA download events and reboot                     | [Memfault update callback](src/ota/memfault_update.c) and [delayed reboot](src/ota/update_reboot.c)                               |
| Memfault heartbeat measurements                    | [Metric definitions](src/diagnostics/memfault_metrics_heartbeat_config.def)                                                      |
| Optional DK buttons for diagnostics and OTA checks | [Button actions](src/diagnostics/memfault_buttons.c)                                                                             |
| Phone dashboard and account-owned devices          | [Box cards and controls](../mobile/app/dashboard.js) and [device inventory and command routing](../mobile/lib/cloud.mjs)          |
| Firmware image storage                             | [MCUboot primary and download slots](boards/mcuboot-image-slots.dtsi)                                                            |

Both builds use the board pin routing in [dryspool-peripherals.dtsi](boards/dryspool-peripherals.dtsi) and the shared
defaults in [prj.conf](prj.conf). The connected sysbuild also loads the
Wi-Fi, TF-M, the selected cloud transport, Memfault, and OTA settings from [config/](config).
The deployed MCUboot configuration lives in [sysbuild/mcuboot/](sysbuild/mcuboot).
The connected image uses the device certificate and hardware-derived ID.
Memfault release identifiers are `dryspool-wifi-box` (software type) and
`nrf7002dk-rev1` (hardware version).

## Wiring

Disconnect power before wiring. The DK uses **1.8 V GPIO** by default. Power the two sensor breakouts from a regulated 3.3 V supply and connect their ground to the DK ground. Use a bidirectional level shifter designed for open-drain I²C, with its low side referenced to 1.8 V and its high side to 3.3 V. Do not connect an I²C bus pulled up to 3.3 V directly to the DK’s default GPIO. [Nordic hardware guide](https://docs.nordicsemi.com/r/bundle/ug_nrf7002_dk/page/ug/nrf7002_dk/intro.html)

| DK pins                              | Connection                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    |
| ------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D14 / P1.02 (SDA), D15 / P1.03 (SCL) | Connect both the NAU7802 (0x2A) and the BME280 on the sensor side of the level shifter. The firmware accepts BME280 address 0x76 or 0x77 and uses 0x76 when both are present.                                                                                                                                                                                                                                                                                                                                                                                                 |
| A0 / P0.04 (digital output)          | Connect directly through 560 ohms to the 2N3904 base, bypassing the TXS0108E. Both firmware builds configure S0H1 (standard-drive LOW, high-drive HIGH), retaining 1.8 V logic and initializing the output LOW. Connect the 2N3904 emitter to ground and its collector through 220 ohms to the 2N2907A base. Connect 10 kohms between the 2N2907A base and emitter; connect that emitter to external +5 V and its collector to the fan positive lead. Connect the fan negative lead, external supply negative, and DK ground together. GPIO supplies the control signal only. |

Connect two four-wire load cells to the same NAU7802: share E+/E− excitation, connect the first signal pair to A+/A−, and the second signal pair to B+/B−. On the Adafruit cells, red is E+, black E−, green signal + and white signal −. Use secure splices if the E terminals cannot clamp two wires. Do not parallel the signal pairs. The JST/I²C wiring is unchanged; the ADC still has one address, 0x2A.

Both cells support **one holder and one spool**. Fix each beam's fixed end and let its loaded end carry the holder; walls, cables and other supports must not bypass the cells. The firmware keeps a conservative **5 kg combined measurement limit**; two cells do not automatically make this a 10 kg scale. Respect each cell's rating including holder preload. Check the combined bridge excitation current against the NAU7802 AVDD limit (10 mA) and verify E+ to E− remains near the configured 3.0 V under both loads. For two equal bridges of resistance R, excitation current is approximately 2 × 3.0 / R amperes. Do not bypass the ADC excitation/reference circuit with an arbitrary supply.

[Load cell #4541](https://www.adafruit.com/product/4541) · [NAU7802 breakout #4538](https://www.adafruit.com/product/4538) · [Terminal diagram](https://learn.adafruit.com/adafruit-nau7802-24-bit-adc-stemma-qt-qwiic/pinouts) · [NAU7802 datasheet](https://www.nuvoton.com/export/resource-files/en-us--DS_NAU7802_DataSheet_EN_Rev2.7.pdf)

## Build, flash, and open the serial shell

On Windows, keep the checkout on the same drive as the NCS workspace if
West reports a drive mismatch. A checkout inside the workspace also lets
West locate its manifest automatically.

Run the following commands from the DrySpool repository root in an nRF Connect SDK v3.4.0 toolchain terminal. The cloud build uses the team’s Memfault Project Key from `firmware/local.conf` and its MCUboot signing key from `firmware/keys/dryspool-signing.pem`. On a new workstation, obtain the files from the project maintainer and keep them at those Git-ignored paths. [Team configuration guide](../docs/TEAM_SETUP_AND_DEMO.md#1-shared-project-configuration)

```powershell
$localConfig = (Resolve-Path firmware/local.conf).Path.Replace('\', '/')
west build -p always --sysbuild -b nrf7002dk/nrf5340/cpuapp/ns `
  -d build-wifi-box firmware -- "-DEXTRA_CONF_FILE=$localConfig"
nrfutil device list
west flash --no-rebuild -d build-wifi-box --dev-id JLINK_SERIAL
```

For a POSIX shell:

```sh
west build -p always --sysbuild -b nrf7002dk/nrf5340/cpuapp/ns \
  -d build-wifi-box firmware -- "-DEXTRA_CONF_FILE=$PWD/firmware/local.conf"
```

Repeat the flash command for each board, substituting its J-Link serial number. All boxes use the same compiled image. When installing the Wi-Fi baseline, flash MCUboot and the application over USB, then check the calibration and spool ID.

For sensor bench testing, build the standalone firmware with:

```sh
west build --no-sysbuild -p always -b nrf7002dk/nrf5340/cpuapp -d build-mvp-local firmware
```

To test the bench image, flash it to a bench DK with `west flash --no-rebuild -d build-mvp-local --dev-id JLINK_SERIAL`.

Open the application core’s USB virtual serial port at **115200 baud, 8N1**. The application samples A then B, prints each set of readings and waits two seconds before the next sampling cycle (typically about 4.2 seconds per complete cycle). After each channel selection it waits 600 ms, discards the pending conversion and averages five fresh conversions at 10 SPS. Internal ADC offset calibration is performed for both channels at initialization and after recovery from an ADC error. The serial log displays temperature and relative humidity as `Temperature: 22.59 °C | Humidity: 37.30% RH` and adds `(high)` at or above the fan-on threshold.

## Calibrate the scale and select a spool

Each channel has its own zero point and counts-to-grams factor. Total holder load is the sum of the two calibrated readings; empty spool mass is subtracted **once**. Calibration must use the known force on the selected cell, not an assumed equal split of the holder load.

1. In a fixture where a reference weight is carried entirely by cell A, remove that weight, wait for stable readings and run `dryspool tare A`. Add a known 500 g load entirely to A, let it settle, then run `dryspool cal A 500`. Substitute the actual reference mass. The other support must not carry part of this calibration load.
2. Repeat independently for B: unloaded `dryspool tare B`, then `dryspool cal B 500` with the reference weight entirely on B. If the assembled holder cannot isolate the load, calibrate the cells separately before assembling it. Do not run both calibration commands against one shared 500 g load: neither cell necessarily carries 500 g.
3. After assembly, keep the holder installed and remove the spool and reference weights. Use `dryspool zero` to update **both holder zeros while retaining the independently measured gains**. This command requires both channels to be calibrated. In contrast, `dryspool tare` resets both zeros and **invalidates both gains**; `dryspool tare A` or `B` invalidates only the selected gain, so use these only when recalibrating that cell.
4. Select the spool and its measured empty mass, for example `dryspool spool PLA01 210`, then load that spool. Displayed filament weight subtracts the holder zeros and the 210 g empty spool once from the summed load. Enter the new ID and empty mass each time you switch spools. The board stores one current spool.
5. Use `dryspool limits 30 40 100` to set fan-off humidity, fan-on humidity (% RH), and low-filament threshold (g). These remain the initial defaults. Between humidity thresholds the fan keeps its previous state. If a humidity sample fails, the firmware requests fan-off. The `Fan command` line reports the GPIO command; there is no fan speed feedback.

A successful command prints `Saved.` and writes its settings to flash. The old ambiguous `dryspool cal 500` is rejected; specify A or B. Before both calibrations and empty spool mass are set, the log displays `Scale A: ... counts | B: ... counts` and marks filament grams unavailable. I²C errors, timeouts or saturated accepted ADC readings invalidate the whole weight sample; a partial/stale channel is never reported as a total. A disconnected analog bridge may float to plausible counts, so raw-read success alone is not proof that a cell is attached: verify each cell's load response.

Dual-channel settings use `dryspool/v2`. On first boot with only a valid `dryspool/v1` record, the firmware retains spool ID, empty mass and thresholds, but clears both calibrations and zeros. It saves the migrated v2 record and leaves v1 untouched for rollback. Old firmware will see its old v1 settings, not subsequent v2 changes. Wi-Fi credentials and certificates are unaffected.

### Fit two independently measured reference loads

The diagnostic command `dryspool calpoints A <g1> <raw1> <g2> <raw2>`
fits counts versus known mass through the currently saved zero, using
both measured points. Use B instead of A for the other channel. The
weights must be different, positive and within 5000 g; the raw values
must be signed integers measured on that channel using the same zero,
mounting and load position. Opposite-polarity or non-monotonic responses
are rejected. The command imports recorded measurements; it does not
sample the current load. Preserve the measurements if repeating the fit.

Only the selected channel's gain is changed. Its zero, the other channel,
spool identity and empty mass are retained; storage remains compatible
with the existing v2 record. The fit uses least squares of raw count
change against mass, with zero fixed, and stores the resulting slope as
an integer span/reference pair. It is not a piecewise/nonlinear correction.
Use a third independently weighed item to validate accuracy after fitting.

On 2026-11-29, independent 178 g calibrations were saved for both cells:
A zero -521261, span 73231; B zero 349609, span 72965.
A's measured 616 g check gave median raw -268549, equivalent to about
614.26 g under the 178 g calibration. At the user's request, the A points
(178 g, -448030 counts) and (616 g, -268549 counts) were selected for a
joint fit while retaining zero -521261. Expected fitted span is 252767
at reference 616 g, yielding about 178.47 g and 615.87 g at those points.
Input/backup data: `/tmp/dryspool-i2c/calibration-A-two-points.json`.

Both fits were saved successfully using `calpoints`, then read back from
RAM to verify the persisted-profile publication: A zero -521261, span
252767, reference 616 g; B zero 349609, span 252464, reference 616 g.
B used its original 178 g point at raw 422574 and a median 616 g point at
raw 602069 from seven valid full A/B samples. The fitted B points evaluate
to about 178.03 g and 615.99 g. These are fit residuals, not independent
accuracy validation. No holder zero or empty-spool mass was set.

B acquisition also exposed intermittent NAU7802 errors: two channel-A I/O
errors in the initial capture and one channel-B timeout (-116) in the
later capture. Failed samples were excluded. Valid later B samples ranged
601890–602169 counts; seven complete samples were used. Calibration does
not resolve these communication/sampling errors, and they remain an open
reliability issue. Raw logs: `cal-B-616-before.log` and
`cal-B-616-settled.log` under `/tmp/dryspool-i2c/`; save receipts:
`cal-A-two-points-saved.log` and `cal-B-two-points-saved.log`.

Validation: existing calibration/migration and shell-command tests passed;
`firmware/tests/calibration_two_point_test.c` additionally checks the
measured fit, negative polarity, point-order invariance, invalid inputs,
non-monotonic data, unchanged state on failure and large-value arithmetic.
The NFC firmware built and was programmed with range erase/read verify;
all existing zeros and gains survived the update before fitting.

## Bench checks

- Move a fixed reference mass between the left, center and right of the assembled holder. The summed mass should remain consistent even though A/B contributions change. Then check the net weight with a different reference mass from the one used for calibration. Record the error with the spool stationary, rotating, and feeding filament to the printer. Use those observations to choose a margin for the low-filament alert.
- Exercise both humidity thresholds. Compare the serial fan command, driver input, and physical fan as humidity crosses each threshold, then restore the desired thresholds.
- Start the DK without Wi-Fi and verify that the current spool ID, calibration, and thresholds still apply. Power off and disconnect one sensor at a time, then boot and check that the other function still works. After restoring the BME280 connection, watch for reinitialization and fresh temperature/humidity samples. Startup failures and sample-fetch I/O errors or timeouts enter the bounded retry path. Verify cold boot separately.

## Connect to Wi-Fi and nRF Cloud

At 115200 baud, reset each DK and record its `Device Wi-Fi MAC` for network registration and its `nRF Cloud device ID` to identify the box. The J-Link serial selects the USB debugger. Each DK has its own TLS credentials. For a new certificate set `--id-str` to the device ID printed by this DK when running the installer. For a previously onboarded DK, check its existing connection first. For a new board, follow step 4 of the team guide to install the board’s credentials through the application UART using `tls_cred_shell` and register the device in the team’s nRF Cloud project. Keep certificates, private keys, Wi-Fi passwords, and release tokens in restricted local storage. [Device onboarding instructions](../docs/TEAM_SETUP_AND_DEMO.md#4-add-a-new-dk-to-nrf-cloud)

Save a WPA2-Personal network and connect from the application shell:

```text
wifi cred add -s YOUR_SSID -k 1 -p YOUR_PASSWORD
wifi cred auto_connect
```

## Cloud telemetry

After clock sync and cloud connection, new samples and fan results wake shadow reporting. CoAP also checks for desired changes on a timed path. MQTT receives desired deltas through its subscription and requests the full desired state when needed. Sensor history uploads run every 60 seconds by default. Reports include valid measurements; raw A/B counts are available before calibration. During an outage the board keeps the latest sample in RAM and resumes with fresh readings after reconnecting.

| Message appId                   | Value                                                                                                                                                                                                   |
| ------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `DRYSPOOL_TEMPERATURE_C`      | BME280 temperature in °C                                                                                                                                                                               |
| `DRYSPOOL_HUMIDITY_PCT`       | Relative humidity in % RH                                                                                                                                                                               |
| `DRYSPOOL_LOAD_CELL_A_COUNTS` | Channel A signed ADC counts, averaged over five conversions                                                                                                                                             |
| `DRYSPOOL_LOAD_CELL_B_COUNTS` | Channel B signed ADC counts, averaged over five conversions                                                                                                                                             |
| `DRYSPOOL_FILAMENT_G`         | Ordinary weighing uses calibrated gross minus empty-spool mass. In the NFC weight-trigger profile, remaining mass uses the identified spool’s saved baseline plus the change in calibrated gross mass. |
| `DRYSPOOL_DEHUMIDIFIER_ON`    | Fan GPIO command: 1 on, 0 off                                                                                                                                                                           |

## Memory budget

The connected NFC + scale-trigger build retains Wi-Fi, WPA authentication,
IPv4/IPv6, nRF Cloud CoAP/DTLS, Memfault HTTPS diagnostics and signed OTA,
NFC read/write, weighing, fan control and the serial shell. The nRF7002 DK
profile enables size-focused compilation with LTO. CoAP reserves one extra
option per request: nRF Cloud uses Accept and no custom options; Memfault
uses HTTPS. Keep the two request slots, since completed CoAP exchanges can
remain reserved while waiting for late responses.
Keep TLS PSK and ECDHE-PSK enabled in this NCS 3.4 PSA client build even
though the selected cipher suites use certificate-based ECDHE. With the
actual build flags, `MBEDTLS_ECP_MAX_BYTES` evaluates to 1: disabling both
PSK modes shrinks `MBEDTLS_PREMASTER_SIZE` from 68 bytes to 1 byte. P-256
ECDH needs 32 bytes; its PSA call then fails and TLS reports -0x7f80
(`MBEDTLS_ERR_SSL_HW_ACCEL_FAILED`). Restoring only the PSK settings fixed
the repeated DTLS failure on DK 1050783542, activated DTLS CID and restored
fresh cloud telemetry. The final guarded build
(`62165d6d6edb76a4823e2ef80348b414eebc259a`) was flashed and verified,
reconnected after reboot, and passed three cloud reads 10 seconds apart
with fresh advancing timestamps. A subsequent short serial observation
showed no DTLS errors or faults. `cloud.c` asserts a minimum 32-byte premaster buffer;
a compiler check verified that the bad configuration is rejected. WPA2-PSK
and WPA3-SAE Wi-Fi authentication are separate and remain unchanged.

The Wi-Fi driver data/control pools reserve 92,856 + 20,000 bytes of RAM;
the TLS heap reserves another 49,152 bytes. These pools and the existing
thread stacks are unchanged. Reducing them requires measuring peak usage
during reconnects, concurrent cloud traffic, NFC operations and OTA.
The nRF70 firmware patch also occupies 87,522 bytes of application Flash.
AP, P2P, WPS and enterprise authentication are already disabled.

Measured on 2026-11-29 with NCS v3.4.0, `nrf7002dk/nrf5340/cpuapp/ns`,
sysbuild and `local.conf;config/nfc.conf;config/nfc-scale.conf` plus
`config/nfc.overlay` (fan S0H1 drive retained):

| Application region              |  Before |   After |     Change |
| ------------------------------- | ------: | ------: | ---------: |
| Flash (778,090 bytes available) | 754,000 | 754,016 |  +16 bytes |
| RAM (409,600 bytes available)   | 386,888 | 386,120 | -768 bytes |

These are linker allocations, not measured runtime high-water marks.
The signed application and DFU archive build successfully; all six host test
programs and twelve NFC QEMU tests pass. The runtime-tested configuration was flashed and read-back verified on DK
1050783542. Wi-Fi joined using WPA2 on 5 GHz and obtained a DHCP address;
P0.04 PIN_CNF read back as 0x203 (S0H1 output). Subsequent peripheral testing read a blank NTAG215 successfully after
the user placed it over the antenna; the scan did not modify the tag.
Cloud fan On and Off commands were acknowledged, matched serial logs,
and the user confirmed physical rotation and stopping. The fan was left
in manual Off. During this session a CoAP shadow request timed out; the
firmware reconnected with DTLS CID and cloud control resumed.
Temperature/humidity and scale sensors still did not respond. NFC writing
and OTA have not been validated by these read-only/fan switching tests.
TF-M and MCUboot usage are unchanged. Trying GCC `-Oz` alone yielded no
size saving, so the existing `-Os` optimization is retained.

## I2C bench diagnostics

The BME recovery path also invalidates its boot-time ready flag after a runtime
I/O error or timeout, so subsequent reads use the existing five-second
initialization retry gate. Failed reads still publish unavailable data; no
saved scale calibration or NFC baseline is changed. Host tests cover runtime
failure, unsuccessful reinitialization, rate limiting, and eventual recovery.
This improves recovery after a transient fault; it does not prove that the
electrical cause of a persistent bus failure has been fixed.

Follow-up with the MQTT push firmware (2026-11-29): fan fixed Off for 30 seconds
gave 1 valid BME sample and 11 failures, with 12 failed ADC samples. After the
user physically disconnected fan power and restarted the original firmware,
45 seconds yielded 17 failures from each sensor and no valid samples. The fan
and sensors share an external supply, so motor interference remains possible,
but motor load alone does not explain the persistent disconnected failure.
The BME recovery fix plus optional I2C shell were then programmed with range
erase/read verification; all 64 KiB of persistent storage remained identical.
Two direct probes of BME IDs at 0x76/0x77 and NAU register 0 at 0x2a failed.
These failures bypass measurement calculations and calibration. Hardware bus
isolation is required before assigning a definitive root cause.
With the fan supply and NAU7802 VCC/SDA/SCL subsequently disconnected by the
user, both BME ID addresses still failed twice and nine BME samples failed.
Read-only GPIO inspection showed P1.02/P1.03 PIN_CNF 0x600 (open drain) and
P1.IN 0x0d (both I2C inputs high at that instant). This does not establish
analog levels, pull-up quality, or valid timing. BME supply, TXS0108E VCCA/VCCB
and OE voltage measurements are the next required hardware evidence.

The user subsequently measured BME VCC=3.3 V, TXS VCCA=1.8 V, VCCB=3.3 V,
OE=1.8 V. Direct BME ID reads still failed. At the user's reminder of the
earlier successful rollback, repeated the old/current comparison on unchanged
BME-only wiring (fan and NAU7802 disconnected): the retained fe708e1 image
failed both BME ID addresses twice and all 9 sampled readings; restoring the
current MQTT/NFC diagnostic image failed both IDs twice and all 6 samples.
The old build's archived 44 C/header/device-tree files match fe708e1, and the
sensor/I2C/pinctrl Kconfig values match the current diagnostic build. This run
does not reproduce rollback-only recovery and does not identify the electrical
fault. The current MQTT/NFC image was restored, and decoded calibration and
NFC baseline settings match the pre-comparison backup. Logs are
`/tmp/dryspool-push-validation/ab-old-fe708e1.log` and
`/tmp/dryspool-push-validation/ab-current-restored.log`.

Append `config/i2c-diagnostics.conf` to `EXTRA_CONF_FILE` to expose the
I2C shell without changing the production profile. The sensor bus is
`i2c@b000` (TWIM2), SDA P1.02 and SCL P1.03, at 100 kHz. Read the BME280
ID with `i2c read_byte i2c@b000 76 d0` and the same command at address `77`;
a BME280 should return `60`. NAU7802 uses address `2a`.

On 2026-11-29, with only BME280 attached through TXS0108E, both direct
reads and ID reads failed at 0x76/0x77. The user measured idle SDA at
approximately 1.8 V on A and 3.3 V on B. A temporary stronger open-drain
GPIO setting did not help and was restored. An independent GPIO/software
I2C build on the same pins also failed the ID reads; repeated scans
reported 21, 16 and 12 inconsistent addresses. These are not valid sensor
identifications. This points toward electrical connectivity/signal problems,
but does not identify a failed component. Validate the translator channels,
short wiring and sensor hardware before changing application calculations.
The original hardware-I2C diagnostic image is used after the comparison.

### Follow-up bench checks (2026-11-29)

- Completed earlier: rebuilt pre-high-drive commit `fe708e1` with I2C shell,
  flashed and verified it, and confirmed fan P0.04 `PIN_CNF=0x00000003`.
  Both BME280 ID addresses failed twice. Restoring and verifying the current
  image restored `PIN_CNF=0x00000203`, without restoring sensor reads.
  This does not support fan drive strength alone as the cause.
- Resumed session: confirmed branch `feature/nfc-ntag215`, J-Link 1050783542,
  and application UART `/dev/cu.usbmodem0010507835423` at 115200.
  Runtime lists TWIM2 READY and both BME280 devices DISABLED; application
  reports sensor error -19. Read-only GPIO checks found P1.02/P1.03
  `PIN_CNF=0x00000600` (standard open-drain, input connected, no internal
  pull), P1.IN `0x0000000c` (both lines high at that sample), and fan P0.04
  `PIN_CNF=0x00000203`. Digital high does not establish voltage or waveform quality.
- User reported replacing the module with a known-good BME280 directly
  connected to the DK. Both ID reads at 0x76/0x77 still failed. No firmware
  was changed or flashed during these follow-up checks. This makes a fault
  unique to the original module less likely, but does not identify the cause.
  Next establish replacement-module pin mapping and voltage at its actual
  terminals before considering an alternate GPIO pair.
- Follow-up logs: `/tmp/dryspool-i2c/resume-state.log` and
  `/tmp/dryspool-i2c/replacement-bme-id.log`. Earlier A/B logs are
  `ab-current-before.log`, `ab-pre-high-runtime.log`, and
  `ab-current-restored.log` in the same directory.
- Replacement DK test: user connected the same model DK, J-Link
  `1050794921`, UART `/dev/cu.usbmodem0010507949213`. Its existing DrySpool
  application reported -19 and lacked the I2C shell. Programmed the current
  `build-nfc-high-drive/firmware/zephyr/zephyr.signed.hex` with
  ERASE_RANGES_TOUCHED_BY_FIRMWARE, VERIFY_READ and RESET_SYSTEM; command
  exited successfully. After reboot the diagnostic shell was available,
  TWIM2 was READY, both BME280 nodes were DISABLED, and both ID reads failed.
  Log: `/tmp/dryspool-i2c/replacement-dk-1050794921.log`.
  A fault unique to the first DK is less likely; module-terminal voltage
  and physical wiring on the replacement setup remain unverified.

### Requested rollback: sensor reads restored (2026-11-29)

The user requested rollback to before the NFC branch switch (`fe708e1`).
After reconnecting, the detected board was the original DK `1050783542`,
not replacement `1050794921`. Programmed
`build-before-high-drive-diagnostic/firmware/zephyr/zephyr.signed.hex`
with ERASE_RANGES_TOUCHED_BY_FIRMWARE, VERIFY_READ, RESET_SYSTEM; command
completed successfully. This image adds only I2C shell to the older source.
The board remains on this rollback image; repository branch and existing
uncommitted implementation changes were retained.

Observed after rollback: `bme280@77` READY, register 0xd0 at 0x77 returned
`0x60`, with repeated temperature readings around 23.5–23.7 C and humidity
around 34–39% RH. P0.04 PIN_CNF was `0x00000003` (old standard drive).
The NAU7802 still reports unavailable, consistent with the reported
sensor-only setup. Log:
`/tmp/dryspool-i2c/rollback-fe708e1-1050783542.log`.
This establishes a working current setup, but not the root cause: hardware
was exchanged/reconnected since the earlier failed A/B comparison. Do not
attribute recovery solely to firmware or fan drive without a controlled
comparison on unchanged wiring.

### NFC regression investigation on the working wiring (2026-11-29)

Compared `fe708e1` against the current NFC branch and the actual generated
build outputs. The environment reader, BME280 driver selection, TWIM2,
I2C pinctrl and sensor nodes were unchanged. After removing generated DTS
comments, the device-tree differences were only fan drive flags and the NFC
GPIO properties. NFC uses P1.12–P1.15 and P0.05, distinct from I2C P1.02/P1.03.
BME280 initializes at POST_KERNEL; NFC radio initialization is called on
reader requests, not during that device initialization phase.

Controlled test on original DK `1050783542`, with no requested wiring or
power changes between images:

- Old image before comparison: bme280@77 READY, ID 0x60, valid readings.
- Current NFC/high-drive image: bme280@77 READY, ID 0x60, repeated readings
  approximately 23.7 C and 33–35% RH; fan PIN_CNF confirmed 0x00000203.
- Restored old image: bme280@77 READY, ID 0x60, repeated readings around
  23.5 C and 33–34% RH; fan PIN_CNF 0x00000003. Final board state remains
  the requested old image. Log: `/tmp/dryspool-i2c/controlled-old-restored.log`.

Logs: `/tmp/dryspool-i2c/controlled-old-before.log` and
`/tmp/dryspool-i2c/controlled-nfc.log`. Both images can read the sensor on
this setup, so a deterministic NFC-merge or high-drive regression was not
reproduced. This does not test an attached, actively scanning NFC reader.
Historical failures remain unexplained; wiring/contact, power and startup
conditions are hypotheses, not measured root causes.

The persistent -19 is explained by `environment_read()` returning ENODEV
when neither sensor is ready; it does not retry a failed device init.
That behavior predates NFC. It can preserve a startup failure after the bus
recovers, but cannot alone explain earlier direct shell ID-read failures.
No functional source changes were made based on this unconfirmed cause.

### All modules connected: old vs NFC firmware (2026-11-29)

User reported reconnecting all modules. On DK `1050783542`, initial old
firmware state had both BME280 nodes DISABLED and application error -19,
but a direct read of 0x77 register 0xd0 returned 0x60. NAU7802 A/B raw counts
were available. A system reset, without changing firmware or requesting
wiring changes, restored bme280@77 READY and temperature/humidity readings
(about 23.1 C / 33.7% RH). This directly demonstrates a failed startup init
persisting after ID communication becomes available; it does not establish
why that startup init failed.

The current NFC/high-drive image was then programmed with range erase,
read verification and system reset. BME280 returned ID 0x60 and repeated
readings (about 22.7–22.8 C / 34–35% RH); NAU7802 returned A/B raw counts.
A read-only `nfc scan` successfully detected an empty NTAG215. After the
scan, BME280 still returned ID 0x60 and continued publishing readings.
No tag initialization, edits, scale calibration, or fan actuation test was
requested or performed. Raw scale communication does not validate load
response or calibrated mass; the application still requests calibration.

Logs in `/tmp/dryspool-i2c/`: `all-connected-old-before.log`,
`all-connected-old-reset.log`, and `all-connected-nfc.log`.
Final state: restored `fe708e1` diagnostic firmware with verified programming.
BME280 remained READY (ID 0x60, about 22.55 C / 35–36% RH), with NAU7802
A/B counts available. Final log: `all-connected-old-restored.log`.

### BME280 startup recovery in the NFC firmware (2026-11-29)

`src/sensors/bme280.c` now retries failed BME280 initialization when neither
address is ready. Attempts are at least five seconds apart, on the next
main-loop sampling call. A healthy instance is used immediately and is not
reset; failed reads remain errors and do not publish stale output values.
Successful recovery is logged by `dryspool_environment`.

This is scoped to the NCS 3.4.0 BME280 driver and the sole main-loop caller.
Zephyr marks a failed boot init as initialized, so `device_init()` would
return EALREADY. The wrapper invokes this driver's repeatable init callback
and clears its stored init error only after complete success. It does not
change SDK files or mark a failing device ready. Device PM and sensor shell
are disabled in this build; revisit this integration if the SDK, PM policy,
or number of sensor consumers changes. The current branch also retries initialization after a sample fetch returns EIO or ETIMEDOUT. A persistent bus fault can still leave the reading unavailable.

Host regression tests cover failed initialization, retry throttling, 0x77
fallback, recovery at 0x76, preserving failed-state visibility during init,
not resetting a healthy sensor, and keeping output values untouched after
sample/channel errors:

```sh
cc -std=c11 -Wall -Wextra -Werror -I firmware/tests/environment_fakes \
  -I firmware/src firmware/tests/environment_test.c \
  firmware/src/sensors/bme280.c -o /tmp/dryspool-environment-test
/tmp/dryspool-environment-test
```

On the current Mac, the default macOS 27 SDK has a linker compatibility
problem; the successful test command used
`-isysroot /Library/Developer/CommandLineTools/SDKs/MacOSX15.4.sdk`.
The NFC firmware build passed with PSK, the premaster assertion, memory
optimizations and fan drive changes retained.

On DK `1050783542`, all modules connected, the repaired image read BME280
ID 0x60, temperature/humidity, NAU7802 A/B counts and an NTAG215. A controlled
RAM-only fault injection changed the BME280 init result from success to EIO.
The firmware logged recovery, resumed readings and returned ID 0x60 without
reset. This exercises recovery software; it is not an induced electrical
power failure. Logs: `/tmp/dryspool-i2c/recovery-fault-injection-jlink.log`
and `/tmp/dryspool-i2c/recovery-fault-injection-runtime.log`.

Final validation of the repaired NFC image: three system resets each
produced valid temperature/humidity and A/B counts with no sensor errors.
A separate 120-second continuous run produced 29 environment samples,
29 A/B count samples and three successful NTAG215 scans, with zero
reported environment, ADC-read or NFC errors. Summary:
`/tmp/dryspool-i2c/recovery-stability-summary.json`; runtime logs:
`recovery-restart-1.log` through `recovery-restart-3.log` and
`recovery-stability-120s.log` in the same directory. These are short-run
and warm-reset checks, not long-duration or electrical cold-start testing.
The board is now left on the repaired NFC/high-drive image at the user's
request. Its SHA-256 is recorded in `recovery-image-sha256.txt`.
Scale calibration is still required for meaningful mass readings.

### NAU7802 failure-stage diagnostics (2026-11-29)

User confirmed NAU7802 is powered at 3.3 V through a TXS0108E I2C path.
On original DK 1050783542, backed up the complete active 72-byte profile to
`/tmp/dryspool-i2c/profile-before-nau-debug.hex` before flashing. The
post-flash `profile-after-nau-debug.hex` compared identical byte for byte.
Preserved A zero -505884, span 252767/reference 616 g; B zero 373898,
span 252464/reference 616 g. No tare, zero or calibration command was run.

Added failure-only logging for I2C register read/write/update, conversion
burst reads, and ADC status polling. Logs identify channel (0=A, 1=B),
sample (0=discarded conversion, 1–5=accepted conversions), register and
errno; ADC-ready timeouts also report last status and elapsed time.
Initialization/recovery is logged. Sampling delays, timeouts, error
propagation and reset/recovery policy are unchanged. The mux/failure/
recovery driver test and firmware build passed. This is diagnostic
instrumentation, not a demonstrated fix of the historical failures.

Original firmware baseline: 60 seconds, 14 valid pairs, no scale or
environment errors. Instrumented firmware: 180 seconds, 43 valid pairs,
no scale or environment errors. Three manual NFC discovery attempts over
36 seconds produced eight valid pairs and no scale errors; no NFC tag was
detected, so successful tag read/write concurrency was not tested here.
Logs: `nau-baseline.log`, `nau-diagnostic-runtime.log` and
`nau-diagnostic-nfc-scans.log` under `/tmp/dryspool-i2c/`.
The intermittent fault was not reproduced in this run. The board remains
on the diagnostic NFC firmware; saved calibration and platform zeros are
unchanged. Do not infer a wiring fix or change calibration from this run.

### NFC remaining mass from a fixed first-weight baseline

With firmware 0.2.4+0, a confirmed spool with an empty weight on its tag
uses calibrated gross mass minus empty spool mass. This works without a
previously saved remaining value. A negative result suppresses live weight
and writes. A missing full/nominal capacity or a net mass over capacity
still permits live weighing but prevents a remaining-mass write.
The Filament card separates the tag's last stored value from the live scale.
Use **Save & write to tag** to apply a changed tare.
Clearing the tare on the tag selects the fixed-baseline method below.

For a spool without a known tare, the box reads the tag's initial remaining mass on identification.
It binds that value to a stable platform-tared total after three valid weight observations.
Thereafter:

`remaining = initial_tag_remaining + current_total - initial_total`

The initial pair never shifts after a successful update; this avoids
accumulating sequential deltas. The tag must already have valid remaining
and full/nominal mass metadata. Blank tags, missing remaining values,
out-of-range estimates and invalid/stale scale samples do not trigger writes.
NFC mode suppresses the legacy empty-spool-based telemetry until its own
baseline is confirmed. Platform tare and A/B calibration are not changed.

Baselines are stored separately at `dryspool/nfc-baseline-v1/<UID>` with a
snapshot of both channels' zeros and gains. Reboot and remount of the same
UID restore the fixed pair. Different UIDs use separate records. Changed
calibration, changed capacity or an externally edited remaining value
requires a new stable baseline from the tag's current value. A save failure
prevents tag writes. A pending value is persisted before each tag update,
so either the old or verified new tag value can be reconciled after power
loss without applying the delta twice. Partial/corrupt tag data remains an
error; do not claim arbitrary interrupted tag writes are atomic.

Automatic updates require three stable observations (within 3 g), no older
than six seconds. While a load is present, the worker keeps polling NFC
(100 ms between successful checks, 8 ms after no-tag results; RF transaction
time is additional). A tag returning after lost contact triggers an update
without waiting for the periodic check, including between scale samples, when the
remaining mass changed by at least 3 g. Smaller differences are ignored to
avoid writing measurement noise on every rotation. A tag held continuously
in range can update after 60 seconds for a difference of at least 2 g on 0.2.9. Binding with a known tare reconciles even a 1 g discrepancy once stable. Failed write attempts have
a one-second minimum retry interval. UID and prior remaining/capacity are
checked again before write; per-page read-back verification is retained.
Invalid weight resets stability. Lost contact clears the live estimate;
reacquiring the same UID restores its fixed baseline, not a new zero.
A short RF window may be enough to detect a tag but not complete and verify
a write; a successful update is reported only after verification.

For an explicitly authorized initial value without an empty-spool mass,
scan the tag (or set its full capacity), then use
`nfc remaining UID GRAMS`. The command uses the last read value/capacity as
an optimistic concurrency check; a changed tag must be scanned again.
Normal automatic updates use the same checked remaining-value operation.
The obsolete `nfc gross` command has been removed; use `nfc remaining` for
initial tag setup and the fixed-baseline worker for measured updates.

Validation: host `weight_baseline_test.c` covers fixed deltas, bounds, UID
and calibration matching, and both sides of an interrupted confirmation.
The QEMU NFC suite passes 13 tests, including no-empty-mass tag encoding,
the actual worker's discovery/stability/minimum-change behavior, repeated
updates with a fixed anchor, invalid samples and write failure recovery.
The worker test uses the production five-minute interval and verifies that
loss/reentry updates sooner, with no duplicate write while continuously
present and no write for a 1 g fluctuation.

Bench observation (2026-11-29, UID `04fc92728f6180`, BENCH-TEST):
616 + 180 + 25 g objects produced a first measured baseline of 826 g
with simulated initial remaining 500 g. After removing 25 g, repeated live
estimates were 476 g (occasional 477–478 g readings). The original five-minute
worker logged `NFC remaining verified: 476 g` at uptime 00:07:31.835;
a subsequent independent `nfc scan` confirmed remaining 476 g, full 1000 g,
and empty mass unset. These are simulated contents, not actual filament.
Rotation/reentry changes pass 13 QEMU tests and were flashed with touched-range
erase and read verification. After reboot the board logged restoration of
the original 826 g / 500 g baseline; the 72-byte active profile matched the
pre-flash read byte for byte. In a physical reentry test the user removed
the tag, removed the 180 g object, waited and returned the tag with only
616 g remaining. Contact loss was logged at uptime 00:00:42.662 and
reacquisition at 00:01:01.318. NAU7802 I2C -5 errors interrupted the stable
sample sequence; at 00:01:30.521 the worker verified 297 g, and an independent
scan confirmed 297 g. Thus reentry bypassed five minutes, but this run took
about 29 seconds after reacquisition due to unstable/failed measurements.
Continuous fast rotation (short RF dwell) is not yet verified. NAU7802
errors remain unresolved: observed register 0x00 reads on both channels
and a register 0x02 update on B failed. Invalid readings were not written.
Logs: `/tmp/dryspool-i2c/nfc-reentry-boot.log` and
`/tmp/dryspool-i2c/nfc-reentry-physical.log`.

Manual moving-tag test (2026-11-29; no real spool available): with
616 + 25 g on the platform and the same BENCH-TEST tag, the user reported
one continuous approximately two-second pass, followed by three further
continuous passes. Logs recorded four acquisitions. The first acquisition
at 00:09:30.810 did not produce a verified update: the stable-weight gate
was not satisfied and an A-channel I2C -5 followed. At 00:10:18.132 the
original 826 g / 500 g baseline was restored, and at 00:10:18.559 an automatic
write was verified at 326 g (about 427 ms after acquisition; this excludes
initial discovery). No manual scan/write command was sent during these
passes. Subsequent passes reused the same unchanged load, so this is not
a four-trial write-success-rate measurement. The approximately 320 g
nominal expectation differed from the written 326 g: scale fluctuations
and I2C failures remain a separate unresolved problem. Actual RF dwell,
rotation RPM and real-spool geometry were not measured. This establishes
one verified write during a user-reported moving pass, not guaranteed
updates on every revolution. Log: `/tmp/dryspool-i2c/rotation-pass1.log`.
Calibration, platform zero and firmware were unchanged during this test.

Cleanup firmware hardware check (2026-11-29, DK 1050783542): programmed
`build-nfc-high-drive/firmware/zephyr/zephyr.signed.hex` with touched-range
erase, read verification and system reset. The 72-byte active profile was
identical before flashing, after boot and after the load-change test;
A/B gains and platform zeros were preserved. The original 826 g / 500 g
NFC baseline restored after reboot. With 616 + 25 g present, automatic
write verification reported 319 g. After removing the tag and 25 g, then
returning the tag with 616 g present, automatic verification reported
299 g at uptime 00:01:04.109; independent `nfc scan` confirmed 299 g.
The remaining delta was 20 g instead of the nominal 25 g. NAU7802 I2C -5
errors and measurement fluctuation persist; this validates the update path,
not measurement accuracy or uninterrupted reliability. Logs/backups are
`/tmp/dryspool-i2c/cleanup-flash-runtime.log`, `cleanup-link-remove25.log`,
`profile-before-cleanup-flash.hex`, `profile-after-cleanup-flash.hex`,
and `profile-after-cleanup-link.hex` in the same directory.

## Verify telemetry and offline operation

Run these tests from the repository root with a C compiler. They check telemetry units and validity, fan switching at both humidity thresholds, and scale calibration with either load-cell polarity.

```sh
cc -std=c11 -I firmware/src firmware/tests/telemetry_test.c -o /tmp/dryspool-telemetry-test
/tmp/dryspool-telemetry-test
cc -std=c11 -I firmware/src firmware/tests/fan_test.c -o /tmp/dryspool-fan-test
/tmp/dryspool-fan-test
cc -std=c11 -I firmware/src firmware/tests/calibration_test.c \
  firmware/src/spool/calibration.c -o /tmp/dryspool-calibration-test
/tmp/dryspool-calibration-test
cc -std=c11 -I firmware/tests/fakes -I firmware/src \
  firmware/tests/nau7802_test.c -o /tmp/dryspool-adc-test
/tmp/dryspool-adc-test
cc -std=c11 -I firmware/tests/fakes -I firmware/src \
  firmware/tests/profile_test.c firmware/src/spool/calibration.c -o /tmp/dryspool-profile-test
/tmp/dryspool-profile-test
cc -std=c11 -I firmware/tests/fakes -I firmware/src \
  firmware/tests/commands_test.c firmware/src/spool/calibration.c -o /tmp/dryspool-commands-test
/tmp/dryspool-commands-test
```

Use the same DK for the online and offline checks:

1. Calibrate the scale, set the empty spool mass, and connect the DK. Check the timestamps and values in the device’s nRF Cloud messages. Add a known weight and leave it in place through the next upload. Compare the change in grams with the serial output.
2. Switch off the access point while the DK is running. Add and remove weight. Adjust the humidity thresholds from the serial shell so the measured humidity is first above the on threshold, then below the off threshold. Verify that serial readings continue to change and that the physical fan follows the commands.
3. With the access point still off, reboot the DK and repeat the scale and fan checks. Restore the access point and compare incoming cloud readings with the current serial output. Restore the original humidity thresholds.

## Verify a signed firmware update

### Windows Dashboard demo (MQTT, NFC and scale)

1. On the physical test box, record the current version, device ID and cohort. Open the box in Monitor and check for fresh sensor reports and **Check & install update**. Leave both scale channels and the BME connected. The starting image must support web FOTA and already be confirmed.
2. Set `firmware/VERSION` to a higher, unused demo version. From the repo root run the following with the team's local signing key and Memfault project configuration in place. Choose a fresh short build path. The script verifies the signature, version and debug Build ID before writing the two release files to a versioned folder under `-OutputDir`.

   ```powershell
   nrfutil toolchain-manager launch --ncs-version v3.4.0 -- powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\firmware\scripts\build_ota_demo.ps1 -BuildDir C:\ncs\tmp\demo-build-022 -OutputDir D:\DrySpool-OTA
   ```
3. In nRF Cloud create the release for the exact version printed by the script. Upload `zephyr.signed.bin` as the OTA payload and the matching `zephyr.elf` as symbols from that version's output folder. Use the software type and hardware version reported by the test DK. Check its actual cohort membership. Activate the release for the one-box cohort immediately before clicking the button; the existing periodic firmware check can also start an assigned release.
4. In the box detail view click **Check & install update**, then **Confirm update**. Keep the box powered. Watch for download, reboot and a fresh report of the new version. Wait for the UART image-confirmation message before resetting the board. After another reset, show the new version and a fresh sensor reading. A clean `up_to_date` result demonstrates a working release check; a version change that survives reset demonstrates an installation.

### Serial demonstration

1. Flash version N to the test DK. Run `mflt get_device_info` and record the software version, software type, hardware version, and device ID. Record the current spool ID, calibration, and a set of serial readings.
2. Increment `firmware/VERSION` for N+1 and repeat the cloud build with the same team signing key. The application version is derived from that file. From the repository root, verify the signed image:

   ```sh
   python "$ZEPHYR_BASE/../bootloader/mcuboot/scripts/imgtool.py" verify \
     -k firmware/keys/dryspool-signing.pem \
     build-wifi-box/firmware/zephyr/zephyr.signed.bin
   ```
3. In the target cloud project, upload `build-wifi-box/firmware/zephyr/zephyr.signed.bin` as the release payload and `build-wifi-box/firmware/zephyr/zephyr.elf` from the same build for debug symbols. Create the N+1 release with the software and hardware identifiers reported by the test DK, then deploy it to a cohort containing only that board. A, B and C use the same software type `dryspool-wifi-box` and hardware type `nrf7002dk-rev1`. Check cohort membership by serial before activation. [Release upload commands](../docs/TEAM_SETUP_AND_DEMO.md#6-publish-a-new-fota-release)
4. The device checks for updates periodically. For a manual check, run `mflt get_latest_url` in the UART shell, then `mflt get_latest_release` to download the available release. Watch the HTTPS download, reboot, MCUboot image validation, and application startup. Record the confirmation log. The trial image confirms once settings load, the BME280 readings and both A/B raw NAU7802 readings are valid, and the fan GPIO command succeeds. Confirmation works offline and before scale calibration. If the image is still unconfirmed at the next reset, MCUboot rolls back.
5. Run `mflt get_device_info` to confirm N+1. Reboot once more, check that the version and calibration persist, and compare the live serial readings with cloud telemetry.

### NFC API v4 hardware acceptance (2026-11-30)

Programmed the tested signed MQTT/NFC application on DK 1050783542 using range erase and read verification. The entire 64 KiB region at 0xf0000 matched the pre-flash backup byte-for-byte; the saved RH thresholds remained 35/40. No tare, zero or calibration command was issued.

Using the production dashboard, reset the explicitly authorized existing UID `042e28186f6181` from its test PETG profile to white PLA, nominal/initial remaining 1000 g. The device reported a verified replacement; a separate webpage Read from tag confirmed the physical contents. The worker saved a new fixed baseline at gross 1159 g / initial remaining 1000 g. All non-target settings matched the pre-reset snapshot.

Then initialized a separately supplied blank UID `04fdf11a6f6180` through Set up new spool as blue PETG (#0000FF), nominal/initial remaining 1000 g. A separate webpage read confirmed the tag. A new baseline at gross 1162 g / initial remaining 1000 g was persisted. All three pre-existing settings records (profile and two other UID baselines) remained byte-identical. Serial was used only to observe the baseline logs; tag mutations were sent from the webpage.

Limitation: the 90 s boot capture had 16 valid scale pairs / 3 failures, the 90 s reset capture 19 / 2, and the 60 s initialization capture 11 / 2. BME reads had no failures in these captures. Scale failures included channel A I/O error -5, and the webpage intermittently showed No reading. Tag workflows and stored-data preservation passed; continuous sampling reliability and assembled-system weight accuracy are not signed off by these tests. Evidence is under /tmp/dryspool-push-validation/api4-* and before/after-*-settings.hex; flash dumps may contain sensitive settings and must not be published.

Follow-up local sampling on 2026-11-30: a three-minute capture recorded 34 complete A/B pairs, three failures during A sampling and three during B sampling. All six failures were I2C reads of the NAU7802 status register 0x00 returning -5; BME had 40 successful reads and no failures. Earlier captures also recorded an ADC data-register transfer failure. These are local register-transaction failures, not evidence that a valid reading was lost on the cloud path or that one load cell alone is faulty. The driver samples A before B and skips B when A fails, so failure counts are not independent per-channel reliability measurements. Inspect the shared I2C path, level conversion and supply/ground; the physical root cause is not confirmed. No firmware, calibration, platform-zero or tag configuration was changed during these captures.

### RF quiet windows and dated weight history (2026-11-30, local changes)

NAU single-channel and A/B reads now acquire the NFC weight transaction and
reader mutex before the ADC mutex. An active NFC transaction finishes normally;
RF is turned off before any ADC work. All ADC return paths release the quiet
window. Acquisition/RF-off failures defer weighing instead of issuing ADC I/O.
The worker is blocked at its transaction boundary, so planned pauses do not
publish tag-loss events or reset the bound baseline. Background retry scheduling
respects the existing 100 ms interval. Each submitted weight waits (up to 3 s)
for its own worker acknowledgment and an actual post-sampling tag scan; a changed
tag cannot reuse the old baseline as a live result. The follow-up below changes
contact-loss handling to retain an already confirmed identity.

Confirmed weight and its original timestamp are retained separately from live
validity in RAM and reported to the cloud. The dashboard displays this history
with an explicit previous-reading label when current weight is invalid/offline;
it does not mark historical values live or infer a weight before any reading.
Historical fields are omitted before the first confirmed reading after boot,
allowing the cloud's previously reported history to remain. No new persistent
settings format or calibration/tag reset was introduced.

Validation: ADC quiet-window/failure/recovery host test, readings history host
test, shadow history host test, 13 NFC worker/tag QEMU tests, 9 NFC service QEMU
tests, and 34 web tests passed; signed firmware and production web builds passed.
Application-only range erase/read verification was used on DK 1050783542.
The full persistent 64 KiB at 0xf0000 was byte-identical before flashing,
after flashing, and after runtime testing (4 DrySpool records, 3 NFC baselines).

Stationary loaded spool, aligned tag, no probes or dangling wires: 300.19 s
starting 2026-11-30 14:12:52 Asia/Shanghai. BME 68 successes/0 failures; NAU
67 complete A/B successes/0 failures; NFC 3 contact losses and 3 reacquisitions;
67 valid remaining readings, 988–990 g. Reader scan counter advanced 42 to 443
between measured quiet-window starts. Quiet windows lasted 2108–2194 ms;
median weight interval was 4.393 s. The final window is clipped by the capture
boundary, not a held debug breakpoint. This is one short trial, not proof of
hardware root cause or long-term reliability. Real NFC read failures remain.
Evidence: /tmp/dryspool-push-validation/quiet-firmware-no-probes-300s-20261130-141221.json
No git push was performed.

### Retained spool identity and web humidity settings (2026-11-30, local changes)

A confirmed UID now remains bound across temporary NFC contact loss. Valid ADC
samples continue to update remaining weight using that UID's saved baseline.
A different UID immediately suspends the previous live result and must be seen
twice before switching. A valid observed gross weight at or below 20 g releases
the binding on the first complete A/B sample (0.2.8+); discovery starts on the first valid gross reading of at least 80 g. Binding API v2 reports material and color after two matching UID reads; live net grams require three stable loaded readings. A newly confirmed tag may wake up to three full scale measurements early while waiting for the initial stable value. Invalid ADC samples
do not imply unloading. Reboot requires identification again. Change spool only
releases the RAM binding and requires unloading before re-identification; it does
not erase calibration or saved NFC baselines. NFC writes require current contact
and the existing expected-UID verification. RF quiet windows remain in use.

The dashboard distinguishes live weight from dated history and exposes Auto-mode
humidity on/off thresholds, validating 0 <= off < on <= 100. Authenticated device
commands expire and require firmware acknowledgment; persistence runs in the
cloud worker, not the MQTT callback, and changes only the two humidity fields.
Manual fan mode remains independent. Filament details/storage guidance are now
collapsed by default. Storage advice is separate from the adjustable fan limits.

Validation: 13 NFC worker/tag QEMU tests and 38 web tests passed, along with the
shadow host test, firmware/web builds and firmware signature verification.
Firmware was programmed with touched-range erase and read verification. The full
64 KiB persistence area matched immediately before/after flashing. After runtime,
the profile and all three baseline identities, origins and calibration fields
were unchanged; one baseline's normal tag-write synchronization fields changed.
No zero, recalibration, saved-baseline reset or git push was performed.

A 60.02 s stationary loaded capture beginning 14:31:07 Asia/Shanghai recorded
13 complete A/B pairs, 13 BME successes and no ADC/BME failures. Two NFC contact
losses and reacquisitions occurred; the bound identity was retained and remaining
weight continued publishing (993–994 g). This does not establish that NFC physical
read failures are fixed. Deliberate tag-away, unloading and different-UID hardware
checks were deferred at the user's request to keep the setup unchanged; their
state transitions are covered by automated tests. Evidence: binding-aligned-
20261130-143107.json and binding-preservation.json under the local validation folder.

### Empty-platform negative-drift follow-up (2026-11-30)

Hardware unloading exposed a gap in the retained-UID change: an empty support
measured about -13.5 g on A and +4.5 g on B, so the normal -5 g lower range check
rejected the observation and the UID could not be released. Mount detection now
has a separate, read-only near-zero exception: each support must be within
+/-30 g and their sum within +/-20 g. It emits only an empty candidate and cannot
produce live remaining weight. Normal mass validation and stored zeros/gains
are unchanged. Three consecutive valid empty observations, at least 1 s apart
and with no gap exceeding 6 s, confirm empty/unbind. Errors break confirmation;
a brief lift does not unbind. Manual Change spool uses the same confirmation.

The cloud reports platform_empty; the dashboard says Platform empty / no spool
bound, or identity retained / current weight unavailable as appropriate. A UID
alone no longer produces an active-weighing message. Historical grams retain
the original timestamp and are never labeled as live on an empty platform.

Regression validation: calibration tests include the observed negative drift,
large cancelling signals, loaded negative-support readings, invalid calibration
and unchanged profile bytes. All 14 NFC QEMU tests and 39 web tests passed; shadow
host tests include the empty/binding fields. Firmware/web builds and signature
verification passed. Range-only flash/read verification completed on DK1050783542.
The entire 64 KiB persistent area was byte-identical before flashing, immediately
after flashing and after runtime. All four DrySpool records (including three NFC
baselines) and current 55% off / 60% on limits were retained. No git push.

Empty-platform boot capture at 14:46:03 Asia/Shanghai for 60.07 s: 14 NAU A/B
successes, 15 BME successes, no failures, no live remaining-weight publications.
At device uptime 13.999 s the worker confirmed three valid empty observations.
The production dashboard at 14:47:19 showed Platform empty / no spool bound,
and last confirmed 982 g explicitly dated 14:40:33. This validates empty startup;
it does NOT constitute the physical bound-to-unbound transition test, since the
board rebooted empty. The latter is covered by QEMU and still needs a loaded
identify/remove hardware sequence. Evidence: unload-* in the local validation
folder. Sensitive persistence backups must not be published.

Physical bound-to-empty acceptance followed without reboot or UI commands:
120.04 s capture starting 2026-11-30 14:49:34 Asia/Shanghai. Seven loaded
observations reported gross 1153 g / remaining 991 g. After removal, the first
empty candidate arrived at capture +35.166 s; the third at +43.550 s produced
both Platform empty confirmed and Platform unloaded: UID binding released.
Thus confirmation took about 8.4 s from the first empty observation. All 28 NAU
pairs and 27 BME reads succeeded; one NFC contact-loss -5 occurred around the
physical removal, distinct from ADC errors. No live remaining weight was
published after the first empty candidate. The dashboard at 14:50:16 showed
Platform empty / no spool bound and last confirmed 991 g dated 14:50:04.
Serial closed automatically after capture. Evidence: bound-to-empty-transition-
20261130-144934.json and bound-to-empty-dashboard.png in the validation folder.

Deliberate tag-away acceptance, without lifting the spool or rebooting:
120.06 s capture starting 2026-11-30 14:53:42 Asia/Shanghai. The final NFC
contact-loss event was at +20.381 s, with no reacquisition for the remaining
99.679 s. The bound UID was retained and 23 new remaining-weight readings
followed, about every 4.2 s, with no unload/unbind event. A transient 923 g
reading occurred near the physical transition; subsequent readings settled at
990–991 g. The transient's mechanical cause was not independently established.
All 28 NAU A/B pairs and 28 BME reads succeeded; NFC loss codes are not NAU I/O
failures. Dashboard reports advanced from 14:54:19 (990 g) to 14:54:56 (991 g),
with Tag out of range / weighing continues, not a historical-weight label.
This verifies continued sampling/publication during sustained tag absence;
it does not measure consumption accuracy. Serial released. Evidence:
deliberate-tag-away-20261130-145342.json and deliberate-tag-away-dashboard.png.

### Full-capacity drift tolerance (2026-11-30)

After a user reset established gross 1153 g / remaining 1000 g / capacity 1000 g,
a subsequent gross 1155 g calculated 1002 g and previously invalidated live weight.
The upper bound now clamps calculated remaining values within 10 g above capacity
to capacity; +11 g and larger remain invalid. Negative remaining and gross/calibration
validation are unchanged. No baseline, calibration or nominal capacity is modified.
Regression tests cover +1/+5/+10/+11 g, consumption below capacity, invalid gross,
invalid baseline, and unchanged stored anchor. Host tests and all 14 NFC QEMU tests
passed; signed image verified and flashed with application-range erase/read verify.
Before/after flash and after runtime full 64 KiB persistence snapshots are identical.
One-minute boot trial at 15:08:55 Asia/Shanghai: 13 NAU pairs, 13 BME successes,
no sensor failures; after UID confirmation/restoring the existing baseline, 10 live
remaining samples at 1000 g. Four NFC contact losses recovered without losing weight.
Web at 15:10:01 showed Filament left 1000 g / weighing active. No git push.
Evidence: cap10-* in the local validation folder; flash dumps remain private.

### Web-triggered FOTA (2026-11-30)

The dashboard's **Check & install update** button sends an authenticated,
owned-device `config.fota` command after confirmation. It uses the existing
Memfault release assignment and signed MCUboot download path; it cannot supply
an arbitrary firmware URL. Commands expire after 45 seconds and carry a random
per-boot nonce to prevent replay after reboot. Accepted request IDs are reported
alongside queued/checking/transferring/restarting/up-to-date/failed status.

A dedicated 4096-byte worker performs the network check. One reservation covers
web, shell, and periodic FOTA starts through the complete download lifecycle.
The SDK FOTA implementation is compiled without LTO so its callers cannot bypass
the link-time wrapper; final ELF disassembly verifies both SDK call paths use it.
Normal sensing continues during checks; applying an update necessarily reboots.

Validation: 40 web tests and production build passed; host FOTA lifecycle tests
cover expiration, boot binding, idempotency, concurrent starts, failures and
completion; shadow tests cover command validation and existing fan/humidity/NFC
reporting. Signed image verification passed. Firmware build uses 764832 bytes
of application flash and 392152 bytes of RAM. The first USB programming attempt
failed with a J-Link/NVMC access error; retry completed successfully. All 65536
bytes of persistent storage were identical before and after programming.

Live acceptance: the first 60 seconds after boot recorded 14 BME successes,
13 complete NAU A/B samples, no sensor errors and no NFC contact loss. The web
command was acknowledged, and a later web request (1652086192) completed with
`up_to_date`, error 0, matching its desired request ID. Two earlier web checks
returned SDK error -1; retry succeeded. MQTT ping errors -128/reconnections were
observed during network checks, so uninterrupted cloud connectivity during FOTA
is not claimed. Two 35-second capture windows around the successful web check
contained 15 BME and 15 NAU A/B successes, no sensor errors or NFC contact loss.
The complete 64KiB persistent area also remained identical after runtime checks.
The cloud offered no release: actual version-to-version OTA installation and
rollback were not exercised in this acceptance run. Web production alias:
https://dryspool-dashboard.vercel.app/ . No git push was performed.

### MQTT session recovery (2026-12-01)

The MQTT worker now detaches the application's `dryspool` subtree from the SDK
transform response and transfers ownership to its single consumer. It no longer
serializes into a 4097-byte inbox and parses a second heap-allocated JSON tree
while the SDK still owns the original response. Replacement, consumption and
session cleanup release the owned object exactly once. Unrelated SDK pairing
responses remain ignored; command expiry and fan/humidity/NFC/FOTA validation
are unchanged.

Malformed/failed desired-state responses and response timeouts no longer close
a healthy MQTT session. Queries get at most three attempts, separated by five
seconds; after exhaustion a new command or reconnect can trigger another query.
Local report failures retry after five seconds without blocking sensor work.
Explicit transport errors, network loss and stop requests still end the session.
Every session exit now logs its reason and event bits; failed operations log the
error and system heap statistics. No JSON contents or credentials are logged.

Host regression tests exercise the actual MQTT worker with simulated SDK events,
clock and transport failures. Coverage includes JSON ownership with allocations
disabled during handoff, SDK wrapper destruction, replacement/cleanup, malformed
responses, transform errors, timeouts, bounded query retry, report backoff,
telemetry failure, real transport loss, network loss and stop. Run from the repo:

```sh
SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX15.4.sdk \
  firmware/tests/run-mqtt-worker-test.sh
```

`NCS_ROOT` and `CC` can be overridden. The test uses AddressSanitizer and
UndefinedBehaviorSanitizer. MQTT, existing shadow-command and FOTA lifecycle
host tests passed. The MQTT profile reuses the freed 4096-byte static inbox
space as extra SDK heap (40144 -> 44240 bytes); the CoAP profile is unchanged.
Firmware build/signature verification passed: FLASH 766496 / 778090 bytes,
RAM 392216 / 409600 bytes, 64 bytes above the pre-fix image for command deduplication.
Actual field disconnections were previously observed shortly after
Ready with status `USER_REQUEST`; peak heap headroom was small. The original
silent exit had no reason log, so heap exhaustion remains a suspected trigger,
not an independently proven historical cause.

An intermediate device run with only ownership/retry changes stayed connected
but still showed SDK JSON decode errors. A second run with more heap exposed
254 desired-state responses in a short capture: shadow reports caused repeated
unacknowledged deltas, each of which requested and reported full desired again.
The worker now remembers request IDs separately for fan, NFC, humidity and FOTA.
Identical commands do not request another full state. Partial deltas without an
ID are fingerprinted without allocation; changed partial contents still trigger
a query. The cache is reset for every new MQTT session. Command execution still
uses the existing expiry, ID, boot nonce and validation checks.

The regression suite includes a simulated report/delta feedback loop that must
produce one initial query rather than loop, independent IDs for different
command categories, repeated/changed partial deltas, and a new query succeeding
after retry exhaustion. The original historical silent disconnect cannot be
attributed to a specific failed allocation retroactively; the feedback loop and
SDK decode failures were directly observed during this investigation.

Final hardware acceptance (2026-12-01 Asia/Shanghai, DK 1050783542, USB power):
300-second serial capture contained 68 complete A/B scale samples and 67 BME
successes, no sensor failures and no error-level messages. MQTT became Ready at
uptime 41.151 s and remained connected through the last log at 303.890 s
(262.739 s observed after Ready): zero session exits/disconnect events, ping
errors, SDK decode errors, report failures or desired-response timeouts. Exactly
two desired responses were applied: initial synchronization and a new same-mode
fan command. That command retained auto mode/fan off and received its matching
request receipt in 580 ms. RH thresholds remained 55/60.

NFC was initially not detected; acquisition occurred at uptime 144.610 s and the
existing fixed baseline restored at 172.422 s. Final cloud reads were Online,
1000 g live, spool bound and tag present, with advancing fresh sample timestamps.
This is a bounded MQTT/command acceptance run, not a claim that prior intermittent
NFC/I2C hardware issues are eliminated. Cold startup still took about 41 seconds;
the existing clock synchronization/reconnect timing was not changed.

Each programming pass used touched-range erase, no external-memory erase and
VERIFY_READ. Final signed HEX SHA256:
`8a671893b4f9e2bd5d33ec2c8df9c50dbe1bb1508cb4d100ed3eae501770639d`, range
`0x10000..0xeb2b7` (end exclusive), below the `0xf0000` settings area.
All 65536 settings bytes matched immediately before/after the final flash and
again after runtime. During an earlier diagnostic pass, the running firmware
appended pending/confirmed weight-write tracking records; their fixed anchors
and A/B calibration were unchanged. No tare, recalibration, reset-spool or manual
NFC write command was issued. Private backups and filtered runtime evidence are
local under `/tmp/dryspool-mqtt-fix`; flash backups must never be committed.

### Material-aware fan and manual weight sync (0.2.5+0)

Auto selects on/off thresholds of 30/25% RH for PLA, ABS and ASA, or 20/15% for PETG, TPU, PC and PVA. Unknown materials use the box fallback of 40/30%. Enabling custom thresholds overrides the material until the user switches back. The settings migration keeps previously stored thresholds available for opt-in. Forced On and Off retain their existing behavior.

NFC API v6 accepts a UID-scoped weight sync. The device reads its stable calibrated gross measurement, subtracts the current tag's verified empty-spool weight and verifies the updated remainder. The browser supplies the UID only. Leave the tag in range while syncing. Firmware reports humidity policy API v2 independently of NFC.
