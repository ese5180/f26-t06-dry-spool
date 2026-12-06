# 3.11 MVP demo

**Submission update:** The team has completed the live MVP demonstration to the TA. The walkthrough and bench evidence below are retained as engineering records; historical open checks do not describe the scheduling status of the live demonstration. See the root README for the submission summary.

DrySpool helps a printer user answer two questions before starting a job: “Is there enough filament?” and “How humid is this box?” Each MVP box holds one spool. Its two load cells support opposite sides of the same holder.

## Two-unit demonstration

Use two physical nRF7002 DK boxes. Identify each by the device ID printed at boot, associate it with its Dashboard label, and check that its last-report timestamp advances. The cloud ID identifies the box, the NFC UID identifies the spool, and the J-Link serial selects the USB debugger. A virtual Dashboard box is useful for UI testing and does not count toward the two-unit requirement.

| Evidence | What it establishes |
| --- | --- |
| DK 1050794921, BME-only build `0b489d7` | 60 valid UART readings in 120 s, zero errors. Temperature 23.94–24.69 °C, RH 26.09–38.71%. |
| DK 1050783542 (cloud ID ending BAB1), same BME-only image and duration | Zero valid samples and 51 errors. The physical cause remains open. This bench image predates the runtime BME recovery change in the connected branch. |
| Connected firmware and hosted Dashboard | The team recorded physical fan start/stop, a blank NTAG215 setup and an existing-tag reset with read-back on one DK. A later sampling record shows 40 successful BME samples and six failed NAU7802 acquisitions in three minutes. [Tag and scale evidence](../firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) · [Cloud and fan observations](EVENT_DRIVEN_COMMUNICATION.md#local-validation-2026-11-29) |
| DK 1050783542, MQTT recovery build | In a 300 s capture, BME succeeded 67 times and the scale delivered 68 complete A/B samples. After MQTT became ready, the session stayed connected for the remaining 263 s. A same-mode fan command was acknowledged in 580 ms. The fan stayed off throughout that command. [Hardware acceptance](../firmware/README.md#mqtt-session-recovery-2026-12-01) |

The two-DK bench test used a standalone UART image. The integrated demo requires the connected MCUboot/TF-M sysbuild, matching credentials and the chosen transport on both DKs. A BME-only flash starts at address zero and replaces the application-core bootloader. Restore the connected bootloader and signed application using the [team guide](TEAM_SETUP_AND_DEMO.md), preserving settings. Record the actual version and profile on each device before presenting.

1. Open both real boxes in Monitor. Change humidity at one sensor; follow a fresh UART reading into the corresponding web card and check the other box independently.
2. On each calibrated holder, add an independently weighed reference or spool. Show both raw channels and the resulting grams. Record reference, displayed value and error. Mount a tagged spool and show the detected material/color and remaining mass. For a write demonstration use a designated demo tag and read the result back.
3. On one box, select **On**, **Off**, then **Auto**. Show physical fan motion and the matching device confirmation. Cross both configured RH thresholds in Auto; compare the local response with the Dashboard. Acknowledge any missing readings on stage.
4. Disconnect one box from Wi-Fi. Show local sensing/control and the last-reported/offline state on the web, then reconnect and verify fresh reports. Show the relevant Memfault release, heartbeat and decoded issue for an identified device.

## Requirement coverage

The IDs below are from the team's [course requirements](https://github.com/ese5180/f26-t06-dry-spool/blob/a4cf432618135ece4e5d254ef73909814d4fbb12/README.md). At the time of these bench records, the two-unit end-to-end run and independent-weight sign-off were open. The team has since completed its live MVP demonstration to the TA; no new item-by-item measurement log is added by this status update.

| Requirement | What exists and how to close the demo check |
| --- | --- |
| HRS-01 · Nordic hardware and wireless | Two DKs have individual bench records. Show two assembled units online together and responding independently. |
| HRS-02 · Remaining mass and accuracy | NAU7802 A/B calibration and per-tag baseline are implemented. Weigh an independent reference at left, center and right, then during feeding. Report observed error and dropped samples. |
| HRS-03 · Environment and moisture control | BME280 readings and physical fan control have been demonstrated. Log both thresholds and a humidity trend in the assembled enclosure before claiming drying performance. |
| HRS-04 · Power, interfaces and update storage | I²C sensors, SPI reader, fan GPIO and external QSPI update storage are documented. Verify stable supply and shared I²C operation with all peripherals on each box. |
| SRS-01 · Common firmware | Both connected transport profiles have recorded NCS 3.4.0 builds. Each teammate should retain an independent build/flash record. |
| SRS-02 · Spool identity and replacement | Manual profiles, automatic NTAG215 identification and UID-checked writes exist. Demo a swap, an absent tag and an unavailable weight. |
| SRS-03 · Dashboard and local alerts | Compare temperature, RH, grams, freshness and firmware state per device. Verify the local high-RH and low-filament indications for the selected profile. |
| SRS-04 · Feedback and faults | Auto uses local RH hysteresis; invalid RH commands the fan off in Auto. Test both thresholds, manual maintenance controls, loss of a sensor and operation without Wi-Fi. |
| SRS-05 · Signed OTA, diagnostics and development evidence | Show the version change, symbolized issue and cohort history. Retain peripheral tests, build logs and required CI evidence for the revision presented. [Fleet record](history/COURSE_EVIDENCE.md) |

## Six short answers to practice

The [illustrated answers in the project README](../README.md#311-mvp-demo-questions) include four system diagrams and the flash memory map. To demonstrate an update on a physical DK, follow the [Windows OTA walkthrough](../firmware/README.md#windows-dashboard-demo-mqtt-nfc-and-scale).

**1. Why Wi-Fi, and which protocol runs over it?** Each stationary box joins the site's Wi-Fi and reports directly to nRF Cloud, so the user's phone can leave. CoAP over DTLS is the default. For the push demo we build MQTT over TLS: a subscription delivers a desired-state change without waiting for the next timed check. The transport is selected at build time. Memfault diagnostics and release downloads use HTTPS in both builds. NFC-A is the short-range link to the passive spool tag. [Transport profiles](../firmware/sysbuild.cmake)

**2. How do you prevent an unauthorized command or firmware update?** Each box has its own device credentials. The user signs in with Supabase Auth, the web server checks device ownership, and row-level security limits which update events a browser can see. The webhook authenticates routed events. MCUboot verifies an update against the team's trusted signing key. The private signing key and cloud service credentials stay outside Git. A tag UID selects a spool; account authorization controls web writes. [Dashboard security and provisioning](../mobile/README.md) · [Signing setup](../firmware/keys/README.md)

**3. What happens if OTA fails?** The running application downloads a signed image over HTTPS into the 896 KiB external QSPI secondary slot. At boot MCUboot validates the SHA-256 hash and ECDSA-P256 signature and trial-boots the update. Internal flash starts with the 64 KiB bootloader, then the 896 KiB primary slot at 0x10000 (128 KiB secure and 768 KiB non-secure). The last 64 KiB includes TF-M storage, application settings and the coredump area. The trial confirms only after settings load, the BME and both raw scale channels are valid, and fan GPIO succeeds. A reset before confirmation lets MCUboot revert. An intermittent scale can therefore block confirmation even when Wi-Fi works. [Slot map](../firmware/boards/mcuboot-image-slots.dtsi) · [Health gate](../firmware/src/main.c)

**4. What did closed-loop AI development actually change?** We used the agent to edit, build and flash, then checked its changes against independent instruments. UART gave the readings, a logic analyzer verified address 0x77 and chip ID 0x60, and a PPK2 measured the whole board. We tried BME forced sampling. In one matched five-minute pair, mean board current moved from 18.426 to 18.086 mA (1.84% lower). Excluding startup, the difference was 0.44%; the forced run also had two sensor initializations. That is a measured board-level comparison with a repeatability limit. Separately, the product's own feedback loop is deterministic: humidity controls the fan locally. [Raw comparison summary](https://github.com/ese5180/f26-t06-dry-spool/blob/485eb22f634df05601945d82f9ee3391cc624f21/GeneratedFiles/bme-power/long-comparison.json)

**5. Why Memfault as well as a customer Dashboard?** The Dashboard tells the user which spool to use. Memfault tells the engineering team which device and release had a problem. We track software versions, heartbeats, reboot reasons and flash-backed coredumps. Matching ELF symbols turn a captured fault into a stack trace. The fleet record shows a canary cohort advancing from 0.1.2 to 0.1.4 while the default cohort stayed on its release. Those are historical OTA results. [Fleet evidence](history/COURSE_EVIDENCE.md#fleet-management-with-memfault-311)

**6. How does a physical reading reach the screen?** The BME280 and NAU7802 share I²C. The device timestamps samples and tracks validity independently. With a verified tagged spool, remaining grams equal the saved initial remainder plus the change in calibrated gross mass. The box reports current state to its cloud shadow and sends valid history channels on a separate interval (60 s by default). A routed shadow event reaches the Vercel webhook; Supabase Realtime wakes the browser, which fetches the latest authorized state. A fan command travels back via desired state; the device reports its command ID after applying the GPIO. The browser falls back to five-second polling if Realtime is unavailable. [Communication flow and measurements](EVENT_DRIVEN_COMMUNICATION.md)
