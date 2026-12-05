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
| [docs/ENCLOSURE.md](docs/ENCLOSURE.md) | Enclosure design, roles and test-print log |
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

**Demo readiness.** In the latest recorded five-minute run, DK `1050783542` delivered 67 BME readings and 68 complete scale samples. A fan command that kept the current mode received a matching acknowledgement in 580 ms. The two-box demo still needs a recorded run with both connected boxes operating together. [MQTT hardware results](firmware/README.md#mqtt-session-recovery-2026-12-01)

See [firmware setup](firmware/README.md) for wiring, calibration and Wi-Fi configuration,
and [dashboard setup](mobile/README.md) for accounts and device assignment.

## Concept Development

### Product Function

DrySpool is a connected filament box that knows how much filament is left on a spool and keeps it dry. Two load cells weigh any brand of spool, a BME280 measures humidity and temperature, and a fan pushes air through desiccant in a sealed box. An NFC tag identifies each spool, and a web dashboard shows every box in one place. The working prototype runs on the nRF7002 DK; heated drying is planned for the next version.

### Target Market & Demographics

- **Users:** students, makers and staff who share 3D printers.
- **Buyers:** university lab and makerspace managers, small businesses and print farms, and makers with two or more printers.
- **Channels:** sold directly, and as an accessory that 3D-printer brands and resellers can bundle.
- **Price:** $179 per box (including the NFC reader); optional Pro plan at $4.99 per box per month (alerts, history, fleet dashboard, NFC inventory). Estimated build cost about $105.
- **Market:** TAM about **$68M** (~286,000 boxes at $239 of value in year 1); SAM about **$33M** (university labs and small businesses that run printer fleets); SOM about **$325K per year** by year 3 (1% of SAM). University counts from [NCES 2022–23](https://nces.ed.gov/pubs2024/2024144.pdf); business and maker counts are team estimates.
- **Competitors:** Bambu AMS 2 Pro (drying and spool ID, Bambu printers only), SUNLU S4 (drying only), [SpoolEase](https://www.spoolease.io/) (weight and NFC, Bambu add-on). DrySpool combines weight, humidity, NFC and a multi-box dashboard for any printer.

### Stakeholders

| Stakeholder                              | Organization / role                | Feedback focus                                                 |
| ---------------------------------------- | ---------------------------------- | -------------------------------------------------------------- |
| Tex Kang | Penn makerspace contact | Filament handling, useful alerts, and staff/student workflows. |
| Hive76 staff | Hive76 community hackerspace | Shared inventory, spool identification, and maintenance needs. |

Tex Kang asked us to "show grams remaining and flag high humidity." Both conversations pointed to remaining-filament alerts, humidity information and NFC spool identification.

### System-Level Diagrams

Device system:

![sys](./image/system-diagram.png)

Filament path: **Spool in box → PTFE outlet → Printer extruder.** The printer pulls the filament; the spool turns freely.

The fan circulates air through replaceable desiccant in the sealed box. See [Enclosure](#enclosure) for the printed design.

Wireless data paths:

![wifi](./image/wifi-diagram.png)

### Security Requirements Specification

- **SEC-01:** Devices shall accept only trusted, signed firmware updates and handle failed updates safely.
- **SEC-02:** Private signing keys and service credentials shall remain outside the public repository.
- **SEC-03:** Network services shall use authenticated access and protected communication, including TLS certificate verification for cloud connections.

### Hardware Requirements Specification

Each requirement states the component, the measurable target, why we need it and what breaks without it.

| ID | Requirement (metric) | Why it is needed | If it fails |
| --- | --- | --- | --- |
| **HRS-01 Controller** | nRF7002 DK (nRF5340 + nRF7002) connects to 2.4 GHz Wi-Fi; at least **2 working boxes** at MVP. | Runs the firmware and sends data to the cloud. | No readings or updates reach the dashboard. |
| **HRS-02 Weighing** | **2 load cells** (5 kg each) on one **NAU7802** 24-bit ADC, channels A and B, I²C address **0x2A**. Range **0–5 kg**; target error **±10 g** after calibration. | Measures grams of filament left on the spool. | Wrong grams: a print may run out of filament. |
| **HRS-03 Humidity / temperature** | **BME280**, I²C 0x76/0x77. Range **0–100 % RH** (±3 %) and **−40 to 85 °C** (±1 °C). | Detects damp filament and drives the fan. | The fan cannot react; filament absorbs moisture. |
| **HRS-04 Drying** | **5 V fan** switched by a transistor from **P0.04**, pushing air through **desiccant** in a sealed box. | Lowers humidity around the spool. | Humidity stays high; prints fail with wet filament. |
| **HRS-05 Spool ID** | **ST25R200** NFC reader on SPI reads/writes **NTAG215** tags (504 bytes) at **≤ 2 cm**. | Identifies the spool and its material without typing. | Spool details must be entered by hand. |
| **HRS-06 Power** | One **5 V / 4 A** adapter through a DC barrel jack; buck converter gives **3.3 V** for the sensors. | Powers board, fan, sensors and NFC from one supply. | Brown-outs, resets or dead sensors. |
| **HRS-07 Update storage** | **8 MB external flash (MX25R64)** holds the second firmware image. | Lets an update download without overwriting the running firmware. | No safe over-the-air updates. |
| **HRS-08 Enclosure** | Printed ASA box, each part **≤ 250 mm**; lid gasket, front desiccant drawer, side electronics tray. | Keeps the spool sealed and the electronics serviceable. | Moist air leaks in; electronics are hard to reach. |

### Software Requirements Specification

| ID | Requirement (metric) | Why it is needed | If it fails |
| --- | --- | --- | --- |
| **SRS-01 Sampling** | Read humidity, temperature and both load cells every **≈ 4 s** (2 s loop + ADC settling); average **5 ADC samples** per channel. | Fresh, low-noise local readings. | The dashboard and fan act on stale or noisy data. |
| **SRS-02 Weight** | grams = (A + B calibrated) − empty spool mass. Reject any reading **> 5 kg** or a failed channel; show **"No reading"** instead of a wrong value. | Never report a misleading weight. | Users trust a wrong number and the print runs short. |
| **SRS-03 Fan (Auto)** | Fan **ON at ≥ 60 % RH**, **OFF at ≤ 55 % RH**; between them it **keeps its state** (5-point margin stops flicker). Thresholds adjustable from the dashboard; firmware default 40 % / 30 %. | Keeps the box dry without constant switching. | The fan chatters on/off, or never turns on. |
| **SRS-04 Fan fail-safe** | If humidity data is **older than 10 s** or the sensor fails, Auto mode turns the fan **OFF** and the dashboard shows the fault. | Never runs the fan on bad data. | The fan runs blind or the fault is hidden. |
| **SRS-05 Manual control** | Dashboard **Auto / On / Off** reaches the box within **≤ 5 s** while online; a manual command expires after **60 s** unless renewed. | Lets staff override drying remotely. | No remote control, or an old command sticks. |
| **SRS-06 Cloud data** | Send grams, humidity, temperature and fan state to **nRF Cloud every 60 s** over TLS/DTLS. | Live dashboard for every box. | The dashboard shows old or no data. |
| **SRS-07 Network loss** | Sensing, weighing and fan control keep running **without Wi-Fi**; reconnect and resume reporting automatically. | The box must keep filament dry offline. | Drying stops whenever Wi-Fi drops. |
| **SRS-08 Data history** | Memfault heartbeat every **5 min** stores grams, humidity, temperature and fan state per box; settings (calibration, thresholds) saved in **flash** and kept across reboots. | Shows trends and survives power loss. | No history; recalibration after every reboot. |
| **SRS-09 Spool ID** | Reading an NFC tag fills in material, colour and labelled weight; remaining grams are saved **per tag UID** across reboots. | The spool's data follows it between boxes. | Wrong spool details or remaining grams. |
| **SRS-10 Alerts** | Mark the spool **low** at **≤ 100 g** (adjustable) and humidity **high** at or above the fan-on threshold. | Warn users before printing. | Shortages and damp filament go unnoticed. |
| **SRS-11 Secure updates** | Firmware signed with **ECDSA-P256**; MCUboot rejects unsigned images. A new image must **confirm itself** only after sensors, settings and fan work; otherwise it **rolls back**. | Only trusted, working firmware runs. | A bad or malicious update disables the box. |
| **SRS-12 Diagnostics** | Memfault records **reboot reasons, core dumps, firmware version** and failure counters (sensor reads, cloud sends). | Find and fix field problems quickly. | Crashes and faults cannot be diagnosed. |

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

Full closed-loop write-up, with the Logic 2 capture, UART boot checks and PPK2 data: [3.7 closed-loop section](https://github.com/ese5180/f26-t06-dry-spool/blob/closed-loop-bme-power/README.md#closed-loop-development-bme280-and-power-37).

### 5. How do we manage a fleet with Memfault?

An engineer can select a device and see its software version, heartbeat metrics and reboot reasons. After a fault, a flash-backed coredump can survive reboot and upload over HTTPS. Memfault uses symbols from the matching firmware build to show the failing stack. We also activate signed releases by cohort. In our recorded canary test, the single device in `deepa-test` advanced from **0.1.2 → 0.1.3 → 0.1.4**, while devices in `default` kept their release. [Fleet evidence and screenshots](docs/history/COURSE_EVIDENCE.md#fleet-management-with-memfault-311)

![Parallel Memfault workflows for device diagnostics and cohort-based firmware rollout](image/mvp/fleet-management.svg)

### 6. How does a DK reading reach the Dashboard, and how does a command get back?

The DK timestamps each sample and tracks its validity. It publishes current measurements and applied fan state to the **nRF Cloud device shadow**. A separate history upload sends valid channels every 60 seconds by default. For the live Dashboard, nRF Cloud routes a shadow change to a Vercel webhook. Supabase Realtime tells the owner's browser **which box changed**. The browser then asks the Vercel API for fresh readings, and the API checks ownership before reading the shadow. If Realtime is unavailable, the Dashboard falls back to polling every five seconds. [Device telemetry](firmware/src/cloud/telemetry.c) · [Browser refresh path](docs/EVENT_DRIVEN_COMMUNICATION.md)

![Data flow among the DK, nRF Cloud, Vercel, Supabase and the browser, including a fan command and its acknowledgement](image/mvp/data-flow.svg)

For **On**, **Off** or **Auto**, the server writes a desired mode with a request ID and expiry. The DK receives the change, applies the GPIO and reports the matching ID. That receipt confirms the electrical command. During the demo, show the physical fan as well. Sensor timestamps advance on new samples, so acknowledging a fan command cannot make an old humidity reading look fresh. [Fan worker](firmware/src/control/fan_worker.c) · [Shadow reporting](firmware/src/cloud/box_shadow.c)

## Enclosure

![DrySpool Concept 03 concept render](image/enclosure/concept-03-render.jpg)

- **Design:** split-printed black ASA box (each part ≤ 250 mm) with a gasketed hinged lid, a front pull-out desiccant drawer and a side cover that doubles as the electronics tray.
- **Weighing:** two Adafruit 4541 load cells under a floating spool platform with rollers, read by one NAU7802.
- **Power and filament:** external 5 V DC adapter into a barrel jack; filament exits through a PC4-M6 fitting and PTFE tube. No heater in version 1 (fan + desiccant).
- **Roles:** Zicong Zhang (CAD and design); Deepa (test prints, fit checks, sealing tests and assembly).
- **Details:** [docs/ENCLOSURE.md](docs/ENCLOSURE.md) · CAD repository: [dryspool-casework](https://github.com/zhang89-spec/dryspool-casework) (private, team access)
