# ESE5180: IoT Venture

**Team Number: T06**

**Team Name: DrySpool**

| Team Member Name | Email Address                |
| ---------------- | ---------------------------- |
| Sirui Wu         | wu40@engineering.upenn.edu   |
| Zicong Zhang     | zhang89@seas.upenn.edu       |
| Deepa Lokesha     | deepasr1@engineering.upenn.edu  |

**GitHub Repository URL:** https://github.com/ese5180/f26-t06-dry-spool

## Project layout

| Location | What to find there |
| --- | --- |
| [firmware/](firmware/README.md) | Zephyr application for the nRF7002 DK, with offline and connected build profiles |
| [mobile/](mobile/README.md) | Account backend, device ownership, and web Dashboard |
| [docs/](docs/TEAM_SETUP_AND_DEMO.md) | Team setup, provisioning, release, and demo guide |
| [docs/history/](docs/history/COURSE_EVIDENCE.md) | Course evidence for wireless updates and fleet management, including the [original demo report](docs/history/IoT%20Venture%20-%20Wireless%20Demo%20%26%20Secure%20Firmware%20Updates.pdf) |

The MVP reads a BME280 and two load cells through one NAU7802 (A/B channels)
for one spool, controls the circulation fan,
and saves the active spool, calibration, and thresholds locally. Connected
builds report to nRF Cloud and support signed updates through Memfault. The [illustrated demo answers](#311-mvp-demo-questions) explain the system. The [MVP demo guide](docs/MVP_DEMO.md) maps requirements to evidence and gives the two-box walkthrough.


## Implemented functions

- BME280 temperature and humidity sensing.
- Two load cells on NAU7802 channels A/B, independently calibrated and summed for one spool.
- Local fan control, spool selection, calibration and persistent thresholds.
- Wi-Fi telemetry and fan control through nRF Cloud, with CoAP/DTLS by default or MQTT/TLS selected at build time.
- Signed firmware updates and diagnostics through Memfault.
- Account-scoped web Dashboard with manual filament editing, cloud push notifications and polling fallback.
- Optional ST25R200 reader for NTAG215 spool identity, verified tag reads/writes, blank-tag setup and confirmed replacement. The optional scale adapter tracks remaining mass against a persistent per-spool baseline.

**Earlier bench record.** In the latest recorded five-minute run, DK `1050783542` delivered 67 BME readings and 68 complete scale samples. A fan command that kept the current mode received a matching acknowledgement in 580 ms. The live MVP demonstration has since been completed with the TA; these figures remain the earlier single-device bench measurements. [MQTT hardware results](firmware/README.md#mqtt-session-recovery-2026-12-01)

See [firmware setup](firmware/README.md) for wiring, calibration and Wi-Fi configuration,
and [dashboard setup](mobile/README.md) for accounts and device assignment.

## Concept Development

### Product Function

DrySpool is a proposed connected filament-storage system that monitors remaining filament and alerts users when supplies run low. It measures temperature and humidity and automatically controls a dehumidification module to reduce moisture in the enclosure. RFID/NFC links spools to inventory records, and a dashboard brings together filament, environment, and device status for makerspace users and staff.

### Target Market & Demographics

- **Users:** Students, makers, and staff sharing 3D printers in university laboratories and makerspaces.
- **Purchasers:** Laboratory or makerspace managers responsible for filament supplies and equipment maintenance.
- **Initial market:** U.S. higher-education printing laboratories and makerspaces, with stakeholder outreach in the Philadelphia area.
- **Pitch planning estimates:** TAM $68M, SAM $33M and SOM $325K, as reported in the team's updated pitch. These are market-sizing assumptions, not measured revenue or committed orders.
- **Proposed pricing:** $179 hardware, with an optional Pro subscription at $4.99 per month, as reported in the team's updated pitch.
- **Competitors:** [SpoolEase](https://www.spoolease.io/docs/full-guide/spool-weight-tracking) addresses filament tracking, and [SpoolSense](https://spoolsense.org/) uses NFC for spool identification. DrySpool proposes combining inventory monitoring, humidity control, and shared-space alerts.

### Stakeholders

| Stakeholder                              | Organization / role                | Feedback focus                                                 |
| ---------------------------------------- | ---------------------------------- | -------------------------------------------------------------- |
| **Tex Kang**                       | **UPenn makerspace contact** | Filament handling, useful alerts, and staff/student workflows. |
| **Hive76 staff member or manager** | **Hive76 community hackerspace** | Shared inventory, spool identification, and maintenance needs. |

Team-reported conversations indicate interest in remaining-filament alerts, humidity-related functions, and RFID identification. These are preliminary qualitative inputs; prototype feedback and willingness to pay remain to be established.

### System-Level Diagrams

Device system:

![sys](./image/system-diagram.png)

Filament path: **Spool in box → PTFE outlet → Printer extruder.** The printer pulls the filament; the spool turns freely.

The fan circulates air through replaceable desiccant to support humidity control. This is a proposed arrangement; final components and enclosure layout remain subject to prototype testing.

Wireless data paths:

![wifi](./image/wifi-diagram.png)

### Security Requirements Specification

- **SEC-01:** Devices shall accept only trusted, signed firmware updates and handle failed updates safely.
- **SEC-02:** Private signing keys and service credentials shall remain outside the public repository.
- **SEC-03:** Network services shall use authenticated access and protected communication, including TLS certificate verification for cloud connections.

### Hardware Requirements Specification

The following requirements preserve the original project scope. They are design requirements, not a claim that every target has been verified. Current hardware uses BME280 sensing, two load cells on one NAU7802, fan control, and an optional ST25R200/NTAG215 interface.

- **HRS-01:** The system shall use course-compatible Nordic hardware and wireless connectivity, with at least two working devices at MVP and four at final.
- **HRS-02:** The hardware shall support remaining-filament estimation for the selected spool and feeding setup, with calibration and observed accuracy documented.
- **HRS-03:** The system shall measure temperature and humidity and support controlled moisture removal. Environmental sensing and control may be shared across spools where practical.
- **HRS-04:** The hardware shall provide suitable power, compatible interfaces, and external Flash for firmware-update staging.

### Software Requirements Specification

- **SRS-01:** Firmware shall use Zephyr / NCS 3.4.x, and each team member shall be able to build and flash the common project.
- **SRS-02:** The system shall associate readings with the correct spool, support manual identification with implemented optional NTAG215 NFC assistance, and handle spool replacement and unavailable data clearly.
- **SRS-03:** The system shall display filament, environment, and device status on a dashboard and provide basic local alerts. Thresholds and update intervals may be adjusted during testing.
- **SRS-04:** The system shall control humidity using sensor feedback, handle maintenance and sensor faults, and retain essential local functions during network loss.
- **SRS-05:** The system shall support signed wireless updates and course-required cloud diagnostics, including software versions, core dumps, and critical data. Development shall include peripheral-driver TDD and the required CI checks.

## MVP demonstration and submission status

**The team has completed the live MVP demonstration to the TA.** This status was confirmed by the team for this submission. The retained bench logs below document earlier engineering measurements; they are not a replacement for the live demonstration or a claim of a TA grade.

| Manual 3.11 item | Implementation and supporting record |
| --- | --- |
| At least two devices | The live MVP demonstration is complete. Earlier individual records identify DKs 1050794921 and 1050783542; a dated, item-by-item two-device checkoff is not stored in this repository. |
| Key data sent to a cloud server | Temperature, humidity, remaining mass and applied fan state are reported through nRF Cloud to the Dashboard. See question 6 and the communication record. |
| OTA with signed images | MCUboot verifies ECDSA-P256 images. Historical releases advanced from 0.1.2 to 0.1.4 through Memfault; see question 3 and the fleet evidence. |
| Git Hooks / CI running unit tests | Firmware and Dashboard unit tests are present. This checkout does not contain a tracked CI workflow or Git hook, or an automatic-run result; that evidence is not asserted here. |
| Memfault / AWS IoT device management | Memfault records software versions, heartbeats, reboot reasons, decoded coredumps and cohort releases. |
| Peripheral functionality and integration | BME280, NAU7802 A/B load cells, fan GPIO and optional NFC are integrated; the current implementation and retained measurements are described below. |

### Unit tests and development evidence

[Firmware tests](firmware/tests/) cover fan control, calibration, telemetry, commands, NFC, MQTT recovery and OTA-related logic. [Dashboard tests](mobile/test/) cover ownership, API behavior, events, filament, weight status and NFC. The documented Dashboard command is `pnpm test` from `mobile/`; [NFC test instructions](docs/ntag215.md) include the Zephyr QEMU test commands. Test-source availability and manual test results are distinct from a recorded Git Hook / CI run.

## 3.11 MVP demo questions

### 1. Why Wi-Fi, and which wireless protocols do we use?

A DrySpool box stays beside a printer and needs to report after the user leaves. Each DK connects directly to the site's Wi-Fi, so it can update the Dashboard without a phone nearby. The default connected build uses **CoAP over DTLS**. The push-demo build uses **MQTT over TLS** so the box can receive fan commands through a subscription. We choose the transport when building the firmware. Both builds use HTTPS for Memfault diagnostics and firmware downloads. **NFC-A** serves a different purpose: a nearby passive NTAG215 identifies the spool when it reaches the reader antenna. [Transport selection](firmware/sysbuild.cmake) · [Tag protocol](docs/ntag215.md)

### 2. How do we secure a box, its data and its updates?

A user signs in through Supabase Auth. Before reading a box or sending it a command, the Dashboard server checks both the signed-in user ID and the requested box serial against the ownership table. An owner mismatch stops the request before it reaches nRF Cloud. Each DK authenticates separately using its own credentials. The cloud webhook checks a routing token, and Supabase row-level security limits change notifications to the owner. The firmware signing key stays with the release team; MCUboot uses its trusted public key on the DK. [Ownership checks](mobile/lib/ownership.mjs) · [Webhook](mobile/app/api/webhooks/nrfcloud/route.js) · [Realtime access policy](mobile/db/002_device_events.sql)

![Security checks for user requests, DK connections, cloud notifications and firmware updates](image/mvp/security.svg)

### 3. How do bootloading and OTA work, and what happens if an update fails?

The **running application** checks for a release for its cohort and downloads the signed image over HTTPS into external QSPI flash. A completed download triggers a reboot. **MCUboot** checks the candidate's SHA-256 hash and ECDSA-P256 signature before starting a trial. An interrupted download leaves the current image bootable. To confirm the trial, DrySpool requires saved settings to load, valid BME and raw A/B scale readings, and a successful fan GPIO operation. A reset before confirmation allows MCUboot to revert. A disconnected scale can therefore block confirmation even after a successful download. [Download handling](firmware/src/ota/memfault_update.c) · [Application health check](firmware/src/main.c)

![OTA from release through external staging, signature verification, trial boot, confirmation or rollback](image/mvp/boot-and-ota.svg)

The 896 KiB internal primary slot begins at `0x10000` and contains 128 KiB for the secure image and 768 KiB for the non-secure application. The final 64 KiB of internal flash includes TF-M storage, application settings and the Memfault coredump area. The external secondary slot has its own address space. [Slot sizes](firmware/boards/mcuboot-image-slots.dtsi) · [Security split and storage](firmware/boards/nrf7002dk_nrf5340_cpuapp_ns.overlay)

![Flash memory map showing MCUboot, the secure and non-secure regions of internal slot 0, persistent storage, and external OTA slot 1](image/mvp/flash-memory-map.svg)

### 4. How did we use closed-loop AI development?

We gave the coding agent a measurable task: switch the BME280 to forced sampling and determine whether the box used less power. After it changed and built the firmware, UART showed the readings, a logic analyzer verified the sensor response at address `0x77` (chip ID `0x60`), and a PPK2 measured current at the whole-board input. In one matched five-minute pair at 3.6 V, mean current went from **18.426 mA to 18.086 mA**. With the first 30 seconds excluded, the difference fell to **0.44%**, and the forced run showed two initializations. That evidence supports repeating the experiment before claiming a battery-life improvement. The product itself uses a separate local control loop: in Auto, high humidity turns the fan on, low humidity turns it off, and the gap between thresholds prevents rapid switching. [Power comparison](https://github.com/ese5180/f26-t06-dry-spool/blob/485eb22f634df05601945d82f9ee3391cc624f21/GeneratedFiles/bme-power/long-comparison.json) · [Fan control logic](firmware/src/control/fan.h)

### 5. How do we manage a fleet with Memfault?

An engineer can select a device and see its software version, heartbeat metrics and reboot reasons. After a fault, a flash-backed coredump can survive reboot and upload over HTTPS. Memfault uses symbols from the matching firmware build to show the failing stack. We also activate signed releases by cohort. In our recorded canary test, the single device in `deepa-test` advanced from **0.1.2 → 0.1.3 → 0.1.4**, while devices in `default` kept their release. [Fleet evidence and screenshots](docs/history/COURSE_EVIDENCE.md#fleet-management-with-memfault-311)

![Parallel Memfault workflows for device diagnostics and cohort-based firmware rollout](image/mvp/fleet-management.svg)

### 6. How does a DK reading reach the Dashboard, and how does a command get back?

The DK timestamps each sample and tracks its validity. It publishes current measurements and applied fan state to the **nRF Cloud device shadow**. A separate history upload sends valid channels every 60 seconds by default. For the live Dashboard, nRF Cloud routes a shadow change to a Vercel webhook. Supabase Realtime tells the owner's browser **which box changed**. The browser then asks the Vercel API for fresh readings, and the API checks ownership before reading the shadow. If Realtime is unavailable, the Dashboard falls back to polling every five seconds. [Device telemetry](firmware/src/cloud/telemetry.c) · [Browser refresh path](docs/EVENT_DRIVEN_COMMUNICATION.md)

![Data flow among the DK, nRF Cloud, Vercel, Supabase and the browser, including a fan command and its acknowledgement](image/mvp/data-flow.svg)

For **On**, **Off** or **Auto**, the server writes a desired mode with a request ID and expiry. The DK receives the change, applies the GPIO and reports the matching ID. That receipt confirms the electrical command. During the demo, show the physical fan as well. Sensor timestamps advance on new samples, so acknowledging a fan command cannot make an old humidity reading look fresh. [Fan worker](firmware/src/control/fan_worker.c) · [Shadow reporting](firmware/src/cloud/box_shadow.c)

## Earlier course work and supporting evidence

The earlier report is retained in full in the [November 21 README archive](docs/history/README-2026-11-21.md). Its firmware versions, measurements, planned features and open items describe that historical snapshot. The current implementation is described above and in the firmware guide.

### Wireless and signed FOTA foundation (3.5)

The common Zephyr/NCS firmware integrates Wi-Fi telemetry, MCUboot, external QSPI staging and Memfault release management. Earlier hardware verification demonstrated a signed 0.1.0-to-0.1.1 update, confirmation and persistence after reset. The current sensor backend reads physical BME280 and NAU7802 devices. See the [full wireless and fleet evidence](docs/history/COURSE_EVIDENCE.md).

### Closed-loop AI development (3.7)

Question 4 preserves the measured BME280 forced-sampling experiment, UART and logic-analyzer checks, and PPK2 power comparison. The measured 0.44% difference after excluding startup is not treated as a validated battery-life improvement. The linked raw comparison is the retained supporting record.

### Fleet-management results

Historical hardware evidence records cohort-isolated OTA 0.1.2 to 0.1.3 to 0.1.4, a decoded assert coredump, reboot reasons and heartbeats carrying product metrics including humidity. These are historical results, not a new test run of the submission revision.

![Historical Memfault OTA releases and cohort coverage](image/fleet/ota-releases.png)

![Historical decoded assert coredump in Memfault](image/fleet/coredump-trace.png)

![Historical DrySpool heartbeat metrics on the device](image/fleet/metrics-dump.png)

## Enclosure

![DrySpool Concept 03 concept render](image/enclosure/concept-03-render.jpg)

- **Design:** split-printed black ASA box (each part ≤ 250 mm) with a gasketed hinged lid, a front pull-out desiccant drawer and a side cover that doubles as the electronics tray.
- **Weighing:** two Adafruit 4541 load cells under a floating spool platform with rollers, read by one NAU7802.
- **Power and filament:** external 5 V DC adapter into a barrel jack; filament exits through a PC4-M6 fitting and PTFE tube. No heater in version 1 (fan + desiccant).
- **Roles:** Zicong Zhang (CAD and design); Deepa (test prints, fit checks, sealing tests and assembly).
- **Details:** [docs/ENCLOSURE.md](docs/ENCLOSURE.md) · CAD repository: [dryspool-casework](https://github.com/zhang89-spec/dryspool-casework) (private, team access)

The illustration above is the retained Concept 03 design render, not a photograph of the completed demonstration. Enclosure construction and fit-test status are recorded separately in the linked historical enclosure document.
