# 3.11 MVP demo

**Submission update:** We have completed our live MVP demonstration to the TA. This guide describes our current single-DK architecture and the requirements in the root README. The walkthrough is a repeatable operating guide; the historical bench results retain their original device IDs and measurements.

DrySpool helps a printer user answer two questions before starting a job: “Is there enough filament?” and “How humid is this box?” Each MVP box holds one spool. Its two load cells support opposite sides of the same holder.

## Single-DK, multiple-spool demonstration

We use **1 nRF7002 DK with an ST25R200 reader** and multiple spools, each carrying its own NTAG215 tag. One spool is mounted and weighed at a time. The cloud device ID identifies the box, the NFC UID identifies the spool, and the J-Link serial selects the USB debugger. Match the DK's boot identity to its Dashboard entry.

The manual's separate requirement for at least two functional devices remains documented in the [submission summary](../README.md#mvp-demonstration-and-submission-status); multiple passive tags do not establish two devices performing those functions.

### Historical bench evidence

The following records include tests on different DKs over time. They do not describe two controllers in our current box.

| Evidence | What it establishes |
| --- | --- |
| DK 1050794921, BME-only build `0b489d7` | 60 valid UART readings in 120 s, zero errors. Temperature 23.94–24.69 °C, RH 26.09–38.71%. |
| DK 1050783542 (cloud ID ending BAB1), same BME-only image and duration | Zero valid samples and 51 errors. The physical cause remains open. This bench image predates the runtime BME recovery change in the connected branch. |
| Connected firmware and hosted Dashboard | The team recorded physical fan start/stop, a blank NTAG215 setup and an existing-tag reset with read-back on one DK. A later sampling record shows 40 successful BME samples and six failed NAU7802 acquisitions in three minutes. [Tag and scale evidence](../firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) · [Cloud and fan observations](EVENT_DRIVEN_COMMUNICATION.md#local-validation-2026-11-29) |
| DK 1050783542, MQTT recovery build | In a 300 s capture, BME succeeded 67 times and the scale delivered 68 complete A/B samples. After MQTT became ready, the session stayed connected for the remaining 263 s. A same-mode fan command was acknowledged in 580 ms. The fan stayed off throughout that command. [Hardware acceptance](../firmware/README.md#mqtt-session-recovery-2026-12-01) |

The earlier two-DK bench comparison used standalone UART images. Our integrated box uses the connected MCUboot/TF-M sysbuild, matching device credentials and the selected transport profile. A BME-only flash starts at address zero and replaces the application-core bootloader; use the [team guide](TEAM_SETUP_AND_DEMO.md) to restore the connected bootloader and signed application while preserving settings.

### Operating walkthrough

1. Open the real box in Monitor. Observe fresh temperature/humidity and A/B readings, and follow the measurements into its Dashboard card.
2. Mount one tagged spool on the calibrated holder. Show the confirmed UID, material/color and remaining mass. Remove it and mount a second tagged spool; show the identity change and restoration or creation of that UID's baseline without recalibrating the load cells.
3. Keep the mounted spool still and its tag in range. Observe stable-weight binding and, when the write conditions are met, verified remaining-mass write-back. Use a designated demo tag for blank-tag setup or explicit tag reuse.
4. Select **On**, **Off**, then **Auto**. Compare physical fan motion with the command acknowledgement and demonstrate the selected humidity thresholds. Disconnect Wi-Fi to observe continued local control and the Dashboard's offline/last-recorded state, then reconnect.
5. Show the signed-update flow, firmware version, Memfault heartbeat and decoded issue. Distinguish historical release evidence from the version currently running on the DK.

## Requirement coverage

The IDs and titles below match the current [hardware requirements](../README.md#hardware-requirements-specification) and [software requirements](../README.md#software-requirements-specification). This table maps requirements to the relevant components and behavior; it is not a new measurement log.

| Requirement | Components and behavior |
| --- | --- |
| HRS-01 · One controller, multiple tagged spools | One nRF7002 DK and ST25R200 identify NTAG215 tags by their 7-byte UIDs; spools share the weighing platform one at a time. |
| HRS-02 · Spool capacity and weighing accuracy | Two load cells feed one NAU7802 through A/B channels. Hardware requirements specify 10 kg total spool mass and ±5 g static accuracy; the current NFC software accepts at most 5000 g. |
| HRS-03 · Environment sensing and fan actuation | BME280 provides temperature and RH; one GPIO controls the fan. Physical motion and electrical acknowledgement are distinct. |
| HRS-04 · Enclosure and spool dimensions | The assembled enclosure targets a spool envelope of approximately 250 mm outer diameter by 100 mm width. [CAD and prototype views](ENCLOSURE.md) show the layout. |
| HRS-05 · Power distribution | A 5 V / 4 A adapter supplies the DK at 5 V; buck converters supply regulated 3.3 V rails to applicable components. |
| SRS-01 · Sensor sampling and valid measurements | Each weight channel averages five fresh conversions after discarding one; NFC RF is excluded during ADC acquisition. The loop waits two seconds after processing, with NFC early wake-up. |
| SRS-02 · Spool detection and weight binding | Mount/unload thresholds are 80/20 g. Two matching UID observations at least 100 ms apart confirm a change; three stable observations establish or restore a per-UID baseline. |
| SRS-03 · NFC updates, tag reuse and persistence | Stable in-range writes use UID checks and read-back verification; regular writes require 60 s and at least 2 g change. Tag reuse clears only that UID's baseline and preserves calibration/settings. |
| SRS-04 · Local humidity control | On/Off/Auto, material-specific hysteresis and custom thresholds control the fan locally, including without Wi-Fi. |
| SRS-05 · Cloud reporting and fresh Dashboard data | History uploads default to 60 s; Dashboard events, a 15 s event-silence check and 5 s fallback polling refresh data. Data aged 45 s marks the box offline. |
| SRS-06 · Authorized and traceable remote control | Ownership checks isolate accounts. Fan commands use request IDs, 45 s expiry and matching electrical acknowledgements. |
| SRS-07 · Signed updates and remote diagnostics | ECDSA-P256 validation, startup health checks and rollback support OTA; Memfault retains versions, coredumps and product metrics. [Fleet evidence](history/COURSE_EVIDENCE.md) records earlier results. |

## Six short answers to practice

The [illustrated answers in the project README](../README.md#311-mvp-demo-questions) include four system diagrams and the flash memory map. To demonstrate an update on a physical DK, follow the [Windows OTA walkthrough](../firmware/README.md#windows-dashboard-demo-mqtt-nfc-and-scale).

**1. Why Wi-Fi, and which protocol runs over it?** Each stationary box joins the site's Wi-Fi and reports directly to nRF Cloud, so the user's phone can leave. CoAP over DTLS is the default. For the push demo we build MQTT over TLS: a subscription delivers a desired-state change without waiting for the next timed check. The transport is selected at build time. Memfault diagnostics and release downloads use HTTPS in both builds. NFC-A is the short-range link to the passive spool tag. [Transport profiles](../firmware/sysbuild.cmake)

**2. How do you prevent an unauthorized command or firmware update?** Each box has its own device credentials. The user signs in with Supabase Auth, the web server checks device ownership, and row-level security limits which update events a browser can see. The webhook authenticates routed events. MCUboot verifies an update against the team's trusted signing key. The private signing key and cloud service credentials stay outside Git. A tag UID selects a spool; account authorization controls web writes. [Dashboard security and provisioning](../mobile/README.md) · [Signing setup](../firmware/keys/README.md)

**3. What happens if OTA fails?** The running application downloads a signed image over HTTPS into the 896 KiB external QSPI secondary slot. At boot MCUboot validates the SHA-256 hash and ECDSA-P256 signature and trial-boots the update. Internal flash starts with the 64 KiB bootloader, then the 896 KiB primary slot at 0x10000 (128 KiB secure and 768 KiB non-secure). The last 64 KiB includes TF-M storage, application settings and the coredump area. The trial confirms only after settings load, the BME and both raw scale channels are valid, and fan GPIO succeeds. A reset before confirmation lets MCUboot revert. An intermittent scale can therefore block confirmation even when Wi-Fi works. [Slot map](../firmware/boards/mcuboot-image-slots.dtsi) · [Health gate](../firmware/src/main.c)

**4. What did closed-loop AI development actually change?** We used the agent to edit, build and flash, then checked its changes against independent instruments. UART gave the readings, a logic analyzer verified address 0x77 and chip ID 0x60, and a PPK2 measured the whole board. We tried BME forced sampling. In one matched five-minute pair, mean board current moved from 18.426 to 18.086 mA (1.84% lower). Excluding startup, the difference was 0.44%; the forced run also had two sensor initializations. That is a measured board-level comparison with a repeatability limit. Separately, the product's own feedback loop is deterministic: humidity controls the fan locally. [Raw comparison summary](https://github.com/ese5180/f26-t06-dry-spool/blob/485eb22f634df05601945d82f9ee3391cc624f21/GeneratedFiles/bme-power/long-comparison.json)

**5. Why Memfault as well as a customer Dashboard?** The Dashboard tells the user which spool to use. Memfault tells the engineering team which device and release had a problem. We track software versions, heartbeats, reboot reasons and flash-backed coredumps. Matching ELF symbols turn a captured fault into a stack trace. The fleet record shows a canary cohort advancing from 0.1.2 to 0.1.4 while the default cohort stayed on its release. Those are historical OTA results. [Fleet evidence](history/COURSE_EVIDENCE.md#fleet-management-with-memfault-311)

**6. How does a physical reading reach the screen?** The BME280 and NAU7802 share I²C. The device timestamps samples and tracks validity independently. With a verified tagged spool, remaining grams equal gross mass minus known empty-spool mass, or the saved initial remainder plus the change in calibrated gross mass when empty-spool mass is unavailable. The box reports current state to its cloud shadow and sends valid history channels on a separate interval (60 s by default). A routed shadow event reaches the Vercel webhook; Supabase Realtime wakes the browser, which fetches the latest authorized state. A fan command travels back via desired state; the device reports its command ID after applying the GPIO. The browser falls back to five-second polling if Realtime is unavailable. [Communication flow and measurements](EVENT_DRIVEN_COMMUNICATION.md)
