# ESE5180: IoT Venture

**Team Number: T06**

**Team Name: DrySpool**

| Team Member Name | Email Address                |
| ---------------- | ---------------------------- |
| Sirui Wu         | wu40@engineering.upenn.edu   |
| Zicong Zhang     | zhang89@seas.upenn.edu       |
| Deepa Lokesha     | deepasr1@engineering.upenn.edu  |

### Team contributions

- **Sirui Wu** · Developed embedded firmware, integrated and calibrated dual load cells, and implemented BME280 temperature and humidity sensing, filament tracking, fan control, MQTT communication and cloud synchronization. Debugged sensors and automated tests.
- **Zicong Zhang** · Integrated Wi-Fi and nRF Cloud, implemented secure OTA updates, NFC and OpenPrintTag support, and developed the full-stack dashboard and interactive website. Designed the enclosure in SOLIDWORKS and conducted AI-assisted hardware-in-the-loop testing and power analysis.
- **Deepa Lokesha** · Integrated Memfault fleet management, monitored heartbeat metrics and power status, and analyzed device telemetry and reboots. Managed firmware releases, prepared project documentation and developed the initial project website.

**GitHub Repository URL:** https://github.com/ese5180/f26-t06-dry-spool

**MVP submission branch:** [feature/nfc-ntag215](https://github.com/ese5180/f26-t06-dry-spool/tree/feature/nfc-ntag215) — our latest MVP code and README.

## Project layout

| Location | What to find there |
| --- | --- |
| [firmware/](firmware/README.md) | Zephyr application for the nRF7002 DK, with offline and connected build profiles |
| [mobile/](mobile/README.md) | Account backend, device ownership, and web Dashboard |
| [docs/](docs/TEAM_SETUP_AND_DEMO.md) | Team setup, provisioning, release, and demo guide |
| [docs/history/](docs/history/COURSE_EVIDENCE.md) | Course evidence for wireless updates and fleet management, including the [original demo report](docs/history/IoT%20Venture%20-%20Wireless%20Demo%20%26%20Secure%20Firmware%20Updates.pdf) |

Our MVP reads temperature and humidity directly from a BME280 and reads
two load cells through one NAU7802 (A/B channels) for one spool. It controls the circulation fan,
and saves the active spool, calibration, and thresholds locally. Connected
builds report to nRF Cloud and support signed updates through Memfault. The [illustrated demo answers](#312-mvp-demo-questions) explain the system. The [MVP demo guide](docs/MVP_DEMO.md) maps our current requirements to evidence and gives the single-DK, multiple-spool walkthrough.


## Implemented functions

We have implemented the following functions:

- BME280 temperature and humidity sensing.
- Two load cells on NAU7802 channels A/B, independently calibrated and summed for one spool.
- Local fan control, spool selection, calibration and persistent thresholds.
- Wi-Fi telemetry and fan control through nRF Cloud, with CoAP/DTLS by default or MQTT/TLS selected at build time.
- Signed firmware updates and diagnostics through Memfault.
- Account-scoped web Dashboard with manual filament editing, event-driven Dashboard updates through Supabase Realtime and polling fallback.
- ST25R200 reader enabled in our MVP for NTAG215 spool identity, verified tag reads/writes, blank-tag setup and confirmed replacement. Our NFC weight-trigger profile tracks remaining mass against a persistent per-spool baseline; the firmware also supports builds without NFC.

**Earlier bench record.** In our latest recorded five-minute run, DK `1050783542` delivered 67 BME readings and 68 complete scale samples. A fan command that kept the current mode received a matching acknowledgement in 580 ms. We have since completed our live MVP demonstration with the TA; these figures are from our earlier single-device bench measurements. [MQTT hardware results](firmware/README.md#mqtt-session-recovery-2026-12-01)

See [firmware setup](firmware/README.md) for wiring, calibration and Wi-Fi configuration,
and [dashboard setup](mobile/README.md) for accounts and device assignment.

## Concept Development

### Product Function

Our DrySpool MVP measures remaining filament, temperature and humidity for one mounted spool at a time. We use fan circulation with replaceable desiccant, NFC spool identification, and a web Dashboard for readings and fan control. The assembled prototype uses one DK and supports exchanging tagged spools. Heated drying, a multi-spool enclosure and automatic spool switching are future development plans.

### Target Market & Demographics

- **Users:** Students and makers choosing a spool before printing, and staff managing shared filament inventory.
- **Buyers:** University makerspace managers, small businesses and print farms operating printer fleets.
- **Initial market:** University laboratories and campus makerspaces, with a campus pilot as our next planned step.
- **Planned sales channels:** Direct sales to labs, small businesses and print farms; accessory bundles through 3D-printer brands and resellers.

### Market sizing — final pitch estimates

Our final pitch uses first-year revenue of approximately **$239 per box**: **$179 hardware + $60 annual Pro subscription**, rounding $4.99 × 12 = $59.88. This model assumes Pro adoption for each counted box; the free tier does not generate that subscription revenue.

| Segment | Pitch assumption | Estimated boxes |
| --- | --- | ---: |
| University labs | 3,633 universities × 10 boxes | 36,330 |
| Small businesses and print farms | Approximately 20,000 sites × 5 boxes | 100,000 |
| Makers with two or more printers | Approximately 150,000 users × 1 box | 150,000 |

- **TAM:** Approximately **286,000 boxes / $68M**, covering all three segments.
- **SAM:** Approximately **136,000 boxes / $33M**, covering university labs and small businesses/print farms.
- **SOM, year 3:** A target of approximately **1,360 boxes**, or **1% of SAM**, generating about **$325K** at $239 per box. We use this as a year-3 sales-revenue scenario including hardware and one year of Pro for those boxes, not subscription-only annual recurring revenue.

The final pitch attributes the 3,633-institution count to **NCES 2022–23**. Business and maker counts, boxes per customer and adoption are **our planning assumptions**. These estimates describe a revenue opportunity, not committed sales.

### Pricing, cost and planned service tiers

| Item | Final pitch figure | Scope |
| --- | --- | --- |
| Hardware price | **$179 per box** | Proposed selling price for weighing, humidity sensing, fan/desiccant storage, NFC and Wi-Fi. |
| Build cost | **Approximately $105 per box** | Pitch estimate including the NFC reader. |
| Hardware gross profit | **$74 per box, approximately 41%** | $179 − $105; gross profit divided by hardware selling price. |
| Pro subscription | **$4.99 per box per month** | Proposed optional service plan. |
| Cloud cost | **Approximately $0.10 per box per month** | Pitch estimate for nRF Cloud and Memfault, not a measured total operating cost. |
| Three-year customer revenue | **Approximately $359 per box** | $179 + $4.99 × 36 = $358.64, assuming continuous Pro subscription. |

Our proposed **free tier** includes live grams, humidity and fan control. Our proposed **Pro tier** packages low-filament alerts, history, a fleet dashboard and NFC inventory. This is our commercial packaging plan: existing Dashboard/NFC functionality is described under **Implemented functions**, and this pricing proposal does not claim that billing, paid-tier enforcement or every proposed Pro feature is implemented.

### Competitive positioning

Our final pitch compares **Bambu AMS 2 Pro, SUNLU S4 and SpoolEase**:

| Product | Comparison focus in our pitch | Our intended differentiation |
| --- | --- | --- |
| Bambu AMS 2 Pro | Integrated filament handling and drying in the Bambu ecosystem. | A standalone box intended for use across printer brands, with weighing and tagged-spool records. |
| SUNLU S4 | Heated filament drying. | Remaining-mass tracking, NFC identity and a shared Dashboard alongside fan/desiccant storage. |
| SpoolEase | Spool identification and inventory/weight tracking. | Combining those workflows with an enclosure, humidity sensing and local fan control. |

These are the comparison categories used in our final pitch. Our current MVP has **no heater**; heated drying belongs to the roadmap below.

### Stakeholder feedback

In our final pitch, **Tex Kang, our Penn makerspace contact**, asks: **“Show grams remaining and flag high humidity.”** We prioritize remaining mass and humidity visibility in our Dashboard and use humidity thresholds for local fan control. This feedback motivates the proposed alert service; it does not establish willingness to pay or an implemented paid notification service.

### Future development

Our next planned steps are a **campus pilot**, **heated drying**, **multi-spool boxes** and **automatic spool switching**. These are future milestones. The current assembled MVP holds one spool at a time, identifies exchanged spools through NFC, and uses fan circulation with desiccant without a heater.

### System-Level Diagrams

Device system:

![sys](./image/system-diagram.png)

Filament path: **Spool in box → PTFE outlet → Printer extruder.** The printer pulls the filament; the spool turns freely.

We have printed and assembled the enclosure, integrating the spool rollers, electronics and wiring. Our moisture-control design uses fan circulation with replaceable desiccant. The [enclosure documentation](docs/ENCLOSURE.md) includes our CAD design views and assembled-prototype photographs.

Wireless data paths in our implemented system:

```mermaid
flowchart LR
    DK["DrySpool box<br/>nRF7002 DK"]
    NRF["nRF Cloud<br/>Device shadow and sensor history"]
    VERCEL["Vercel<br/>Authenticated API and webhook"]
    SUPA["Supabase<br/>Auth, device ownership and Realtime"]
    UI["Dashboard<br/>Phone or laptop browser"]

    DK -->|"Wi-Fi: reported state and history"| NRF
    NRF -->|"Desired state / commands"| DK
    NRF -->|"Shadow-change webhook"| VERCEL
    VERCEL <-->|"Read shadow / write desired state"| NRF
    VERCEL <-->|"Check ownership / record change event"| SUPA
    SUPA -->|"Realtime: device changed"| UI
    UI <-->|"Sign-in / session"| SUPA
    UI <-->|"HTTPS: read data / send commands"| VERCEL
```

- **Device connection:** We select **CoAP/DTLS** or **MQTT/TLS** at build time. The DK reports measurements and applied fan state to nRF Cloud; commands return through a CoAP desired-state check or MQTT subscription.
- **Dashboard refresh:** nRF Cloud routes a shadow change to our authenticated Vercel webhook. Vercel records a device-change event in Supabase; Realtime notifies the owning browser, which retrieves fresh readings through the Vercel API after an ownership check. The event identifies which box changed; sensor readings are fetched from nRF Cloud rather than delivered in the notification.
- **Remote control:** The Dashboard sends a command to Vercel, which checks ownership and writes the desired state in nRF Cloud. The DK applies the command and reports its acknowledgement, triggering the same refresh path. If Realtime is unavailable, the visible Dashboard falls back to polling the API every **5 s**.

See the [detailed communication flow](docs/EVENT_DRIVEN_COMMUNICATION.md) and [message sequence](#6-how-does-a-dk-reading-reach-the-dashboard-and-how-does-a-command-get-back).


### Power distribution

Our final pitch specifies a **5 V DC / 4 A wall adapter** through a **2.1 mm center-positive barrel jack**. The DK is supplied from 5 V, as are the circulation fan and NFC main supply. **TLV62569 buck conversion** provides the **3.3 V rail** for the BME280, NAU7802 and NFC I/O. The DK's **5 V power input is separate from its default 1.8 V GPIO logic level**. We share a common ground and use appropriate level conversion between the DK and 3.3 V peripheral interfaces; the sensor I²C bus uses a bidirectional open-drain level shifter. See the [wiring guide](firmware/README.md#wiring). HRS-05 captures this supply arrangement.

### Security Requirements Specification

- **SEC-01:** Our devices shall accept only trusted, signed firmware updates and handle failed updates safely.
- **SEC-02:** Our private signing keys and service credentials shall remain outside the public repository.
- **SEC-03:** Our network services shall use authenticated access and protected communication, including TLS certificate verification for cloud connections.

### Hardware Requirements Specification

We define our hardware requirements below, including measurable criteria, their purpose and the impact of failure.

- **HRS-01 — One controller, multiple tagged spools.** **Criterion:** Our system shall use **1 nRF7002 DK** to identify and manage multiple spools, each equipped with **1 NTAG215 NFC tag with a 7-byte UID**, read and written through our **ST25R200 reader**. The box shall identify the currently mounted spool and associate its readings with that spool's record. **Why:** We need to reuse one controller and weighing platform across different spools while maintaining separate inventory records. **Failure impact:** Incorrect identification associates measurements with the wrong spool and makes inventory records unreliable.
- **HRS-02 — Spool capacity and weighing accuracy.** **Criterion:** Each box shall support **1 mounted spool with a total mass up to 10 kg (spool body plus filament)**, using **2 load cells on channels A/B of 1 NAU7802**, with a **static weighing accuracy of ±5 g when the spool is stationary**. Both channels shall be independently calibrated, and a total shall be accepted only when **both channels are valid**. **Why:** We need both supports to contribute to the total spool mass, with a 10 kg hardware capacity and ±5 g static error limit for remaining-filament estimation. **Failure impact:** Overloading the platform or exceeding the ±5 g static weighing error limit makes the remaining-filament estimate unreliable; an invalid channel prevents a valid total.
- **HRS-03 — Environment sensing and fan actuation.** **Criterion:** Each box shall provide **2 environmental measurements (temperature and relative humidity)** from its BME280 and **1 controllable fan output**. We shall verify physical fan start and stop against the GPIO command. **Why:** Our local humidity-control loop needs a humidity input and a working actuator. **Failure impact:** Invalid humidity prevents valid feedback control; a disconnected or stalled fan prevents circulation even if the command is acknowledged. We do not have fan-speed feedback.
- **HRS-04 — Enclosure and spool dimensions.** **Criterion:** Our enclosure shall accommodate **1 spool with an outer diameter up to approximately 250 mm and a width up to approximately 100 mm**, with clearance for rotation on the rollers without contact with the enclosure or wiring. We use a **200 mm** reference spool diameter plus approximately **50 mm** of additional diameter capacity; Bambu Lab's [PLA Basic technical data sheet](https://store.bblcdn.com/s7/default/3df0c03989c349d082e758e5d62c813b/Bambu_PLA_Basic_Technical_Data_Sheet_bf3411ce-be39-4db7-9669-1b4671d2196b.pdf) lists a **200 mm diameter and 67 mm width**. **Why:** We need room for common spool formats and larger spools within this dimensional envelope. **Failure impact:** An oversized spool cannot fit or rotate freely, causing feeding interference and disturbing weighing. Both the dimensional limits and HRS-02's mass limit apply.
- **HRS-05 — Power distribution.** **Criterion:** Our system shall use an external **5 V DC, 4 A rated adapter**. Power shall enter through a **2.1 mm, center-positive DC barrel jack**. The DK, circulation fan and NFC main supply shall use the **5 V rail**; **TLV62569 buck conversion** shall provide regulated **3.3 V** for the BME280, NAU7802 and NFC I/O. The system shall remain powered without unintended resets when the fan and other peripherals operate. **Why:** We need the appropriate supply voltage for each component and stable operation under changing loads. **Failure impact:** Incorrect voltage or supply droop can reset the DK, interrupt sensor/NFC communication or stop fan control.

### Software Requirements Specification

We group the implemented software behavior into seven requirements. NFC weight binding and automatic write-back apply to the `CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER` profile.

- **SRS-01 — Sensor sampling and valid measurements.** **Requirement:** Each loop shall read temperature, humidity and both weight channels. Each weight channel shall discard **1 pending conversion** and average **5 fresh conversions**. After processing, the loop shall wait **2 s**, with early wake-up allowed for NFC identification; acquisition and processing add to the cycle time. A failed weight channel shall prevent a new valid total. During ADC acquisition, NFC RF shall be paused under mutual exclusion; if the quiet window cannot be acquired, weighing shall be deferred. **Why:** We need consistent measurements without partial values or conflicting radio operations. **Failure impact:** Incorrect or stale measurements can distort remaining mass and control decisions.
- **SRS-02 — Spool detection and weight binding.** **Requirement:** A valid gross load of **80 g or more** shall trigger mounting from the unmounted state; **20 g or less** shall release the binding. A changed **7-byte UID** shall suspend the previous binding and require **2 matching scans at least 100 ms apart**. Binding shall use **3 valid weight observations within 3 g of a common anchor**, with gaps no longer than **6 s**. We shall restore that UID's compatible baseline or create a new one, preserving sensor calibration. Remaining mass shall be gross minus known empty-spool mass, or initial remaining mass plus the change from baseline gross mass. **Why:** We need each reading associated with the correct, stably mounted spool. **Failure impact:** A transient load or wrong baseline can corrupt the remaining-mass estimate.
- **SRS-03 — NFC updates, tag reuse and persistence.** **Requirement:** With stable weight and a freshly confirmed in-range tag, regular automatic writes shall require a **60 s interval** and at least **2 g change**; reacquired contact may trigger reconciliation at **3 g change**. Writes shall check the UID and verify the result by reading it back. Blank-tag setup shall accept **1–5000 g** initial filament mass; explicit same-UID tag reuse shall accept **0–5000 g**, no greater than nominal capacity. Ordinary metadata edits shall preserve remaining mass. Calibration and saved thresholds shall persist across restart; replacing a tag shall invalidate only its own baseline. Pending-write and reset records shall support same-UID recovery after interruption. **Why:** We need portable spool records without accidental resets or cross-spool changes. **Failure impact:** Failed or misdirected writes can lose inventory accuracy or damage another spool's record.
- **SRS-04 — Local humidity control.** **Requirement:** We shall provide **On, Off and Auto** modes. Auto shall switch on at the upper RH limit, off at the lower limit and retain its state between them. Off/on limits shall be **30/40% RH** for an unknown material, **25/30%** for PLA/ABS/ASA and **15/20%** for PETG/TPU/PC/PVA. Saved custom thresholds shall override the material policy. Invalid humidity shall request fan-off in Auto; local sensing and control shall continue without Wi-Fi. **Why:** We need material-specific control without rapid switching or cloud dependence. **Failure impact:** Wrong limits or invalid inputs can cause inappropriate or unstable fan operation.
- **SRS-05 — Cloud reporting and fresh Dashboard data.** **Requirement:** We shall report **temperature, humidity, remaining mass and applied fan state**, retaining sensor timestamps independently of command acknowledgements. Valid sensor history shall upload at the default **60 s interval**. The visible Dashboard shall refresh on events, check after **15 s of event silence**, and use **5 s fallback polling** without subscriptions. A sample age of **45 s or more** shall mark the box offline and disable remote fan controls. Last recorded weight may remain visible with its original timestamp but shall not be marked live. **Why:** We need users to distinguish current data from stale or unavailable values. **Failure impact:** Old measurements may be mistaken for current inventory or environmental conditions.
- **SRS-06 — Authorized and traceable remote control.** **Requirement:** Each device read, rename or control request shall check both **user ID and device serial** against ownership; another account's box shall return **HTTP 404**. Fan commands shall carry a request ID and **45 s validity**. The server shall block another command while an unexpired request remains pending; firmware shall reject repeated IDs and expired commands. GPIO success shall be acknowledged with the matching ID, mode and expiry. **Why:** We need account isolation and clear confirmation of the intended command. **Failure impact:** Unauthorized users or delayed messages may change the fan, or the UI may acknowledge the wrong operation. The receipt confirms the electrical command, not measured fan rotation.
- **SRS-07 — Signed updates and remote diagnostics.** **Requirement:** Firmware updates shall use **ECDSA-P256 signature verification**. A trial image shall be confirmed only after settings load, valid environmental and raw A/B readings, and successful fan GPIO operation; a reset before confirmation shall allow rollback. Memfault shall report the software version, receive and decode coredumps, and collect at least **1 critical product metric: humidity**. **Why:** We need trusted firmware, recovery from an unhealthy update and remote fault diagnosis. **Failure impact:** A faulty update can interrupt operation, and missing diagnostics prevent identification of the cause.

**Current software range:** The current firmware has a **5 kg measurement range**, including calibration, weight conversion and NFC remaining-mass calculations. NFC stable-weight binding accepts gross measurements from **80 to 5000 g**. HRS-02 specifies **10 kg hardware load capacity**, not a 10 kg software measurement range. The **3 g stability window** is a software trigger threshold, separate from the **±5 g static accuracy requirement**.

Implementation references: [main sampling loop](firmware/src/main.c), [NAU7802 acquisition](firmware/src/sensors/nau7802.c), [NFC identity, stability and write-back](firmware/src/nfc/scale_adapter.c), [baseline calculation](firmware/src/nfc/weight_baseline.c), [verified tag writes](firmware/src/nfc/tag_memory.c), [fan thresholds](firmware/src/control/fan_limits.h), [fan switching](firmware/src/control/fan.h), [cloud upload interval](firmware/Kconfig), and [Dashboard behavior](mobile/README.md), [mount thresholds](firmware/src/nfc/scale_trigger.c), [tag setup and retry handling](mobile/lib/nfc.mjs), [ownership checks](mobile/lib/ownership.mjs), [Dashboard freshness and commands](mobile/lib/cloud.mjs), [firmware command handling](firmware/src/cloud/box_shadow.c), and [NFC/ADC locking](firmware/src/nfc/service.c).

## MVP demonstration and submission status

**We have completed our live MVP demonstration to the TA.** We retain our earlier bench measurements below as supporting engineering records.

| Manual 3.12 item | Implementation and supporting record |
| --- | --- |
| At least two devices | We have completed our live demonstration to the TA. Our current architecture uses 1 DK with multiple NFC-tagged spools. |
| Key data sent to a cloud server | We report temperature, humidity, remaining mass and applied fan state through nRF Cloud to our Dashboard. See question 6 and the communication record. |
| OTA with signed images | MCUboot verifies ECDSA-P256 images. Historical releases advanced from 0.1.2 to 0.1.4 through Memfault; see question 3 and the fleet evidence. |
| Git Hooks running unit tests | Our local pre-commit hook runs our existing firmware and Dashboard tests, changed-file formatting checks and Clang static analysis before a commit. [Local setup and test evidence](docs/DEVELOPMENT_CHECKS.md) |
| Memfault / AWS IoT device management | We use Memfault to record software versions, heartbeats, reboot reasons, decoded coredumps and cohort releases. |
| Peripheral functionality and integration | We have integrated BME280, NAU7802 A/B load cells, fan GPIO and NFC in our MVP; we describe our implementation and measurements below. |

### Unit tests and development evidence

Our [firmware tests](firmware/tests/) cover fan control, calibration, telemetry, commands, NFC, MQTT recovery and OTA-related logic. Our [Dashboard tests](mobile/test/) cover ownership, API behavior, events, filament, weight status and NFC. We run the Dashboard tests with `pnpm test` from `mobile/`; [NFC test instructions](docs/ntag215.md) include the Zephyr QEMU test commands. Our [pre-commit hook](.githooks/pre-commit) runs changed-file formatting checks, 14 host C test executables, Clang static analysis, Dashboard tests and both NFC QEMU Ztest suites through one shared runner. [Local setup and test evidence](docs/DEVELOPMENT_CHECKS.md)

## 3.12 MVP demo questions

### 1. Why Wi-Fi, and which wireless protocols do we use?

A DrySpool box stays beside a printer and needs to report after the user leaves. Each DK connects directly to the site's Wi-Fi, so it can update the Dashboard without a phone nearby. The default connected build uses **CoAP over DTLS**. The push-demo build uses **MQTT over TLS** so the box can receive fan commands through a subscription. We choose the transport when building the firmware. Both builds use HTTPS for Memfault diagnostics and firmware downloads. **NFC-A** serves a different purpose: a nearby passive NTAG215 identifies the spool when it reaches the reader antenna. [Transport selection](firmware/sysbuild.cmake) · [Tag protocol](docs/ntag215.md)

### 2. How do we secure a box, its data and its updates?

A user signs in through Supabase Auth. Before reading a box or sending it a command, the Dashboard server checks both the signed-in user ID and the requested box serial against the ownership table. An owner mismatch stops the request before it reaches nRF Cloud. Each DK authenticates separately using its own credentials. The cloud webhook checks a routing token, and Supabase row-level security limits change notifications to the owner. We keep the firmware signing key within our release team; MCUboot uses its trusted public key on the DK. [Ownership checks](mobile/lib/ownership.mjs) · [Webhook](mobile/app/api/webhooks/nrfcloud/route.js) · [Realtime access policy](mobile/db/002_device_events.sql)

![Security checks for user requests, DK connections, cloud notifications and firmware updates](image/mvp/security.svg)

### 3. How do bootloading and OTA work, and what happens if an update fails?

The **running application** checks for a release for its cohort and downloads the signed image over HTTPS into external QSPI flash. A completed download triggers a reboot. **MCUboot** checks the candidate's SHA-256 hash and ECDSA-P256 signature before starting a trial. An interrupted download leaves the current image bootable. To confirm the trial, DrySpool requires saved settings to load, valid BME and raw A/B scale readings, and a successful fan GPIO operation. A reset before confirmation allows MCUboot to revert. A disconnected scale can therefore block confirmation even after a successful download. [Download handling](firmware/src/ota/memfault_update.c) · [Application health check](firmware/src/main.c)

![OTA from release through external staging, signature verification, trial boot, confirmation or rollback](image/mvp/boot-and-ota.svg)

The 896 KiB internal primary slot begins at `0x10000` and contains 128 KiB for the secure image and 768 KiB for the non-secure application. The final 64 KiB of internal flash includes TF-M storage, application settings and the Memfault coredump area. The external secondary slot has its own address space. [Slot sizes](firmware/boards/mcuboot-image-slots.dtsi) · [Security split and storage](firmware/boards/nrf7002dk_nrf5340_cpuapp_ns.overlay)

![Flash memory map showing MCUboot, the secure and non-secure regions of internal slot 0, persistent storage, and external OTA slot 1](image/mvp/flash-memory-map.svg)

### 4. How did we use closed-loop AI development?

We gave the coding agent a measurable task: switch the BME280 to forced sampling and determine whether the box used less power. After it changed and built the firmware, UART showed the readings, a logic analyzer verified the sensor response at address `0x77` (chip ID `0x60`), and a PPK2 measured current at the whole-board input. In one matched five-minute pair at 3.6 V, mean current went from **18.426 mA to 18.086 mA**. With the first 30 seconds excluded, the difference fell to **0.44%**, and the forced run showed two initializations. We need to repeat the experiment before claiming a battery-life improvement. The product itself uses a separate local control loop: in Auto, high humidity turns the fan on, low humidity turns it off, and the gap between thresholds prevents rapid switching. [Power comparison](https://github.com/ese5180/f26-t06-dry-spool/blob/485eb22f634df05601945d82f9ee3391cc624f21/GeneratedFiles/bme-power/long-comparison.json) · [Fan control logic](firmware/src/control/fan.h)

### 5. How do we manage a fleet with Memfault?

We use Memfault to select a device and inspect its software version, heartbeat metrics and reboot reasons. After a fault, a flash-backed coredump can survive reboot and upload over HTTPS. Memfault uses symbols from the matching firmware build to show the failing stack. We also activate signed releases by cohort. In our recorded canary test, the single device in `deepa-test` advanced from **0.1.2 → 0.1.3 → 0.1.4**, while devices in `default` kept their release. [Fleet evidence and screenshots](docs/history/COURSE_EVIDENCE.md#fleet-management-with-memfault-311)

![Parallel Memfault workflows for device diagnostics and cohort-based firmware rollout](image/mvp/fleet-management.svg)

### 6. How does a DK reading reach the Dashboard, and how does a command get back?

The DK timestamps each sample and tracks its validity. It publishes current measurements and applied fan state to the **nRF Cloud device shadow**. A separate history upload sends valid channels every 60 seconds by default. For the live Dashboard, nRF Cloud routes a shadow change to a Vercel webhook. Supabase Realtime tells the owner's browser **which box changed**. The browser then asks the Vercel API for fresh readings, and the API checks ownership before reading the shadow. If Realtime is unavailable, the Dashboard falls back to polling every five seconds. [Device telemetry](firmware/src/cloud/telemetry.c) · [Browser refresh path](docs/EVENT_DRIVEN_COMMUNICATION.md)

![Data flow among the DK, nRF Cloud, Vercel, Supabase and the browser, including a fan command and its acknowledgement](image/mvp/data-flow.svg)

For **On**, **Off** or **Auto**, the server writes a desired mode with a request ID and expiry. The DK receives the change, applies the GPIO and reports the matching ID. That receipt confirms the electrical command. We check physical fan motion separately from the electrical acknowledgement. Sensor timestamps advance on new samples, so acknowledging a fan command cannot make an old humidity reading look fresh. [Fan worker](firmware/src/control/fan_worker.c) · [Shadow reporting](firmware/src/cloud/box_shadow.c)

## Earlier course work and supporting evidence

### Wireless and signed FOTA foundation (3.5)

Our common Zephyr/NCS firmware integrates Wi-Fi telemetry, MCUboot, external QSPI staging and Memfault release management. In our earlier hardware verification, we demonstrated a signed 0.1.0-to-0.1.1 update, confirmation and persistence after reset. The current sensor backend reads physical BME280 and NAU7802 devices. See the [full wireless and fleet evidence](docs/history/COURSE_EVIDENCE.md).

### Closed-loop AI development (3.6)

In question 4, we describe our BME280 forced-sampling experiment, UART and logic-analyzer checks, and PPK2 power comparison. We do not treat the measured 0.44% difference after excluding startup as a validated battery-life improvement. We link the raw comparison as supporting evidence.

### Fleet-management results

Our earlier hardware tests recorded cohort-isolated OTA 0.1.2 to 0.1.3 to 0.1.4, a decoded assert coredump, reboot reasons and heartbeats carrying product metrics including humidity. We retain these results from earlier firmware versions; we have not rerun them for this documentation revision.

![Historical Memfault OTA releases and cohort coverage](image/fleet/ota-releases.png)

![Historical decoded assert coredump in Memfault](image/fleet/coredump-trace.png)

![Historical DrySpool heartbeat metrics on the device](image/fleet/metrics-dump.png)

## Enclosure

Our [CAD design views](docs/ENCLOSURE.md#cad-design-views) show the assembly layout, roller/weighing support and filament outlet.

We have printed and assembled our physical prototype. Our photographs below show the spool mounted on rollers inside the black enclosure frame, with the development board, breadboard and wiring installed in a separate electronics area.

![Assembled DrySpool prototype with filament spool and roller support](image/enclosure/prototype-spool-view.jpg)

*Spool-side view of the assembled prototype, with panels open to show the internal layout.*

![DrySpool prototype interior showing the development board, breadboard, wiring and spool](image/enclosure/prototype-electronics-view.jpg)

*Interior view showing the electronics installation beside the spool compartment.*

- **Mechanical integration:** our prototype accommodates one spool on a roller support and provides access to the electronics and wiring.
- **Weighing system:** our firmware reads two load cells through NAU7802 A/B channels for one spool.
- **Moisture-control design:** fan circulation with desiccant; no heater in version 1. The open-panel photographs document assembly, not enclosure sealing or measured drying performance.
- **Enclosure CAD and design** by Zicong Zhang.
- **Details:** [Enclosure documentation and original design](docs/ENCLOSURE.md) · CAD repository: [dryspool-casework](https://github.com/zhang89-spec/dryspool-casework) (private, team access)
