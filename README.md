# DrySpool | ESE 5180 IoT Venture

**Team Number: T06**

**Team Name: DrySpool**

| Team Member Name | Email Address                |
| ---------------- | ---------------------------- |
| Sirui Wu         | wu40@engineering.upenn.edu   |
| Zicong Zhang     | zhang89@seas.upenn.edu       |
| Deepa Lokesha     | deepasr1@engineering.upenn.edu  |

**GitHub Repository URL:** https://github.com/ese5180/f26-t06-dry-spool

**Submission branch:** [main](https://github.com/ese5180/f26-t06-dry-spool/tree/main) — integrated firmware, Dashboard and final-report evidence.

## Final report

DrySpool helps a makerspace user decide whether a spool has enough filament for a print and whether its storage humidity needs attention. The assembled box weighs one spool on two supports. An NFC tag identifies the spool when it is exchanged. Users can see grams remaining and humidity on their phone and control the circulation fan. The prototype uses desiccant and has no heater.

[Assembled hardware](#enclosure) · [Hardware validation](#hardware-requirements-specification) · [Software validation](#software-requirements-specification) · [Retrospective](#retrospective) · [Build and run](#project-layout) · [Demo and diagrams](#311-mvp-demo-questions)

### Hardware Requirements Specification

The table compares our final hardware targets with tests on real equipment. Each observation applies to the board, load and build in its linked record.

| ID and target | How we tested | Result and limits |
| --- | --- | --- |
| HRS-01 · One DK identifies interchangeable spools by their 7-byte NTAG215 UIDs | On DK 1050783542, reset a used tag to white PLA, then initialized a different blank tag as blue PETG. Read each tag again through the Dashboard and inspected the per-UID baseline. | **Demonstrated on two tags.** The two baselines were 1159 g and 1162 g gross, each with 1000 g initial filament. The other stored baselines survived blank-tag setup. [Hardware record](firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) · [Dashboard capture](image/ntag215-dashboard.png) |
| HRS-02 · Two independently calibrated weight channels, ±5 g static error, up to 10 kg total | Checked the A support with 616 g after a 178 g calibration. In a separate mounted-platform test, applied nominal masses of 616 + 180 + 25 g. | **Partial.** A read 614.26 g (−1.74 g). The platform read 826 g against 821 g nominal (+5 g). These points leave off-center loads, repeatability and full capacity open. The NFC software profile currently accepts up to 5000 g. [Calibration record](firmware/README.md#fit-two-independently-measured-reference-loads) · [Platform record](firmware/README.md#nfc-remaining-mass-from-a-fixed-first-weight-baseline) |
| HRS-03 · Two BME280 outputs and one physical fan | Logged temperature and RH for 300 s on the connected DK. In an earlier command test, an observer checked physical fan start and stop. | **Sensing and actuation demonstrated.** The 300 s run produced 67 BME samples. The 580 ms acknowledgement in that run kept the existing fan mode. The separate physical-motion check verifies actuation. RH accuracy and moisture removal over time remain unquantified. [Sampling record](firmware/README.md#mqtt-session-recovery-2026-12-01) · [Physical fan observation](docs/EVENT_DRIVEN_COMMUNICATION.md#local-validation-2026-11-29) |
| HRS-04 · One freely rotating spool, target envelope about 250 mm diameter × 100 mm wide | Assembled the enclosure, placed a spool on its rollers and photographed the spool and electronics compartments. | **One-spool fit documented.** The maximum envelope still needs a dimensioned clearance and rotation test. [CAD and final photos](docs/ENCLOSURE.md) |
| HRS-05 · 5 V / 4 A input and regulated 3.3 V peripherals with compatible logic levels | Compared the supply design with the wiring and the operating prototype. | **Integrated operation documented.** Bench sampling alone does not qualify the barrel input, regulator margin or rail droop under worst-case load. [Power distribution](#power-distribution) · [Wiring](firmware/README.md#wiring) |

### Software Requirements Specification

| ID and target | How we tested | Result and limits |
| --- | --- | --- |
| SRS-01 · Discard one conversion per weight channel, average five fresh ones and publish a total only when both channels are valid | Exercised the acquisition driver, then counted complete pairs alongside BME samples on the DK. | **68 complete pairs in 300 s.** A separate three-minute capture had 34 pairs and six failed acquisitions. Invalid measurements must remain unavailable in the UI. [Acquisition tests](firmware/tests/nau7802_test.c) · [Error counts](firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) · [300 s run](firmware/README.md#mqtt-session-recovery-2026-12-01) |
| SRS-02 · Detect mounting at ≥80 g and unloading at ≤20 g, confirm the UID twice ≥100 ms apart, then bind after three stable weights within 3 g | Exercised identity and stability transitions in Zephyr tests. Compared live net mass on BAB1 with the stored tare and Dashboard during a stationary run. | **State transitions tested in simulation, net mass observed on hardware.** With 145 g empty-spool mass, gross values of 190–191 g yielded 45–46 g live. For an unknown tare, the firmware adds the change in gross weight to the tag's initial remaining mass. [Discovery tests](firmware/tests/nfc/discovery_test.c) · [Scale binding rules](docs/ntag215.md#weight-trigger) · [Capture](docs/evidence/bab1-remaining-mass.csv) |
| SRS-03 · Preserve grams during metadata edits, verify the UID and read back writes. Under continuous contact, write stable changes of ≥2 g after ≥60 s | Edited a real tag's color, rescanned after restart, checked absent-tag behavior and independently read back a separate automatic weight update. | **Hardware read-back passed.** The edited tag retained 620 g after reboot. Two scans and one attempted write with the tag removed returned no device. In a separate run an automatic write was read back as 299 g. The BAB1 capture varied by only 1 g, so it could not establish the 2 g / 60 s boundary on that box. [Bench results](docs/ntag215.md#bench-results-november-25-2026) · [Automatic write record](firmware/README.md#nfc-remaining-mass-from-a-fixed-first-weight-baseline) |
| SRS-04 · Auto uses separate upper/lower RH limits and requests fan-off on invalid humidity. On/Off remain available | Exercised threshold crossings, the band between thresholds and invalid samples in the local controller. Compared the behavior with a recorded I²C fault. | **Control logic tested.** Auto turned the fan on with valid input, then returned to fail-safe off when readings failed. Material and saved custom limits are implemented. [Fan tests](firmware/tests/fan_test.c) · [Field observation](docs/EVENT_DRIVEN_COMMUNICATION.md#local-validation-2026-11-29) |
| SRS-05 · Show fresh readings, mark data ≥45 s old offline, refresh on events with 5 s polling fallback | Tested freshness/event handling and compared UTC capture times at UART and the rendered Dashboard. | **One observed transition:** 45 g appeared at UART at 22:16:03.022 and on screen at 22:16:03.690 (0.668 s). The tag still showed 46 g. This measures one observed UART-to-screen change and does not establish a latency bound. [Timestamped readings](docs/evidence/bab1-remaining-mass.csv) · [Refresh tests](mobile/test/live-updates.test.mjs) |
| SRS-06 · Enforce account ownership on read/write and match fan commands to acknowledgements before 45 s expiry | Requested another account's readings, settings and actions in API tests. Sent a same-mode command to a real DK and matched its acknowledgement. | **Cross-account requests returned HTTP 404 in tests.** The physical DK acknowledged the same-mode request in 580 ms. [Two-account tests](mobile/test/api.test.mjs) · [DK result](firmware/README.md#mqtt-session-recovery-2026-12-01) |
| SRS-07 · Verify signed firmware, confirm a healthy trial boot, support recovery and report fleet diagnostics | Performed signed OTA, reset after confirmation, ran a canary rollout, and decoded a device assert with matching symbols. | **Earlier releases demonstrated.** The canary progressed from 0.1.2 to 0.1.3 to 0.1.4 while the default cohort stayed on its release. The evidence applies to those releases. [Wireless report and cohort records](docs/history/COURSE_EVIDENCE.md) · [Coredump screenshot](image/fleet/coredump-trace.png) |

The [BAB1 capture](docs/evidence/bab1-remaining-mass.csv) contains the weight observations from the November 30 UART and browser logs. Times are UTC on the capturing computer. All 44 UART net readings are included (38 at 46 g, six at 45 g), along with 11 browser screen observations. A blank field means the UART line did not report the tag value. Browser rows record displayed changes and are not a periodic sensor sample.

### How the requirements evolved

The [initial specification](https://github.com/ese5180/f26-t06-dry-spool/blob/6ee7e97613d025f1c0c8df844228e9c96ce5296b/README.md) and the [team's detailed final criteria](https://github.com/ese5180/f26-t06-dry-spool/blob/11cda0f6d8918456ece4453204ac14b3d4816a43/README.md#hardware-requirements-specification) use different numbering. Three scope decisions matter when interpreting the results.

- **Units and weighing.** Original HRS-01 targeted two working boxes for the MVP and four at final. The team records a completed TA demo with one assembled box and interchangeable spools. Separate tests on two DKs document board bring-up. The original unit-count target remains unmet in the available evidence. Original HRS-02–04 carry through to weighing, environment, power and update storage in final HRS-02–05 and SRS-07.
- **Identity and user interface.** Original SRS-02–04 proposed manual spool selection, a Dashboard, alerts and local control. The final build adds NTAG215 identity and weight binding, live inventory, humidity guidance and fan control. Paid alerts and automatic printer configuration remain product proposals.
- **Reproducibility.** Original SRS-01/05 called for a common Zephyr build, secure updates, diagnostics and automated checks. The repository contains the build profiles, signing workflow and a reproducible local test hook. Hosted CI was removed. Per-member build sign-off is not documented. [Local test and build record](docs/DEVELOPMENT_CHECKS.md)

### Retrospective

**What worked (§3.13.4).** Keeping spool identity separate from box identity let one reader serve multiple spools without recalibrating the platform. Resetting one real tag and registering another preserved the unrelated settings records. Reporting live mass and tag mass separately also made it possible to see a 1 g scale change on the Dashboard without wearing the tag EEPROM on every sample. [Two-tag acceptance](firmware/README.md#nfc-api-v4-hardware-acceptance-2026-11-30) · [Weight capture](docs/evidence/bab1-remaining-mass.csv)

**What fell short (§3.13.5).** Success with individual sensors did not guarantee reliable sampling after assembly. Six failed NAU7802 reads in three minutes interrupted the displayed weight. We localized those failures to I²C transactions, but did not isolate a physical cause. We also lack a full-range accuracy test, a controlled moisture-removal trial and a demonstrated four-box fleet. [Driver diagnostics](firmware/README.md#nau7802-failure-stage-diagnostics-2026-11-29)

**What we would do with the same budget (§3.13.6).** We would reserve two reference loads and one known-good wired fixture from the start. Before each integration, we would record an offset load on each roller, a full five-minute mixed-peripheral run, and a remove/remount cycle. This would have made intermittent errors cheaper to isolate before enclosure assembly. We would spend the next test session on a closed-box humidity comparison against desiccant alone before purchasing heating hardware.

**What we would redesign (§3.13.7).** Mains power and existing campus Wi-Fi make Wi-Fi a practical cloud link. We would keep fan control and measurement on the device so a dropped connection cannot stop the control loop. For the next enclosure, we would shorten peripheral wiring, verify the I²C rails under load and test reader placement through an entire spool rotation. Our makerspace contact asked for remaining grams and high-humidity visibility. A pilot should measure weighing accuracy and missed humidity events before we invest in heated drying or automatic switching. [Stakeholder feedback](#stakeholder-feedback) · [Hardware integration](docs/ENCLOSURE.md)

### Final deliverables and credits

| F26 manual item | Repository evidence or remaining deliverable |
| --- | --- |
| §3.13.1 · Report website | The course requires GitHub Pages published from this repository. Website publication and its URL are pending. The operational web Dashboard is a separate product. |
| §3.13.2–7 · Validation and retrospective | Hardware and software targets, observed results, evidence and design decisions are given above. |
| §3.13.8 · Final hardware images | [Assembled prototype and electronics](#enclosure) and [mechanical design](docs/ENCLOSURE.md). |
| §3.13.9 · Demo video | A video of at most five minutes must introduce the product, show sensing, actuation and algorithm behavior, and demonstrate cloud data and fleet management. The repository has bench evidence and a [demo walkthrough](docs/MVP_DEMO.md). A final video link is pending. |
| §3.13.10 · Source | [DK firmware](firmware/), [Dashboard UI and server endpoints](mobile/app/), [cloud and ownership logic](mobile/lib/), [database migrations and schema](mobile/db/) and [local development checks](scripts/checks/). |
| §3.13.11 · AI disclosure | We used a coding agent to help implement and debug firmware, support tests and organize this report. In the BME280 power experiment the agent helped change the sampling mode. UART, logic-analyzer traces and PPK2 captures supplied the measurements. Excluding startup reduced the mean current difference to 0.44%, too small in that trial to claim a battery-life gain. [Experiment and raw comparison](#4-how-did-we-use-closed-loop-ai-development) |

**Third-party work.** The firmware builds on Nordic nRF Connect SDK and Zephyr, MCUboot, Trusted Firmware-M and the Memfault SDK. The NFC reader uses ST RFAL through the pinned ST25Rx00 source, SDK zcbor, and the OpenPrintTag field definitions adapted for NTAG215. The Dashboard uses Next.js, React and Supabase. PGlite is used in tests. [NFC revisions and licenses](docs/ntag215.md#references-and-reproduction) · [Firmware configuration](firmware/prj.conf) · [Web dependencies](mobile/package.json)

## Project layout

| Location | What to find there |
| --- | --- |
| [firmware/](firmware/README.md) | Zephyr application for the nRF7002 DK, with offline and connected build profiles |
| [mobile/](mobile/README.md) | Account backend, device ownership, and web Dashboard |
| [docs/](docs/TEAM_SETUP_AND_DEMO.md) | Team setup, provisioning, release, and demo guide |
| [docs/ENCLOSURE.md](docs/ENCLOSURE.md) | Assembled prototype, CAD views and original enclosure design records |
| [docs/history/](docs/history/COURSE_EVIDENCE.md) | Course evidence for wireless updates and fleet management, including the [original demo report](docs/history/IoT%20Venture%20-%20Wireless%20Demo%20%26%20Secure%20Firmware%20Updates.pdf) |

Our MVP reads temperature and humidity directly from a BME280 and reads
two load cells through one NAU7802 (A/B channels) for one spool. It controls the circulation fan,
and saves the active spool, calibration, and thresholds locally. Connected
builds report to nRF Cloud and support signed updates through Memfault. The [illustrated demo answers](#311-mvp-demo-questions) explain the system. The [MVP demo guide](docs/MVP_DEMO.md) maps our current requirements to evidence and gives the single-DK, multiple-spool walkthrough.


## Implemented functions

We have implemented the following functions:

- BME280 temperature and humidity sensing.
- Two load cells on NAU7802 channels A/B, independently calibrated and summed for one spool.
- Local fan control, spool selection, calibration and persistent thresholds.
- Wi-Fi telemetry and fan control through nRF Cloud, with CoAP/DTLS by default or MQTT/TLS selected at build time.
- Signed firmware updates and diagnostics through Memfault.
- Account-scoped web Dashboard with manual filament editing, event-driven Dashboard updates through Supabase Realtime and polling fallback.
- ST25R200 reader enabled in our MVP for NTAG215 spool identity, verified tag reads/writes, blank-tag setup and confirmed replacement. Our NFC weight-trigger profile tracks remaining mass against a persistent per-spool baseline; the firmware also supports builds without NFC.

**Earlier bench record.** In the December 1 five-minute run, DK `1050783542` delivered 67 BME readings and 68 complete scale samples. A fan command that kept the current mode received a matching acknowledgement in 580 ms. We have since completed our live MVP demonstration with the TA; these figures are from our earlier single-device bench measurements. [MQTT hardware results](firmware/README.md#mqtt-session-recovery-2026-12-01)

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

## MVP demonstration and submission status

**We have completed our live MVP demonstration to the TA.** We retain our earlier bench measurements below as supporting engineering records.

| MVP and supporting development evidence | Implementation and supporting record |
| --- | --- |
| Device count (manual §3.11) | The team reports demonstrating one integrated DK with multiple tagged spools. The manual defaults to at least two units. We found no recorded one-unit exception or two simultaneous integrated boxes. |
| Key data sent to a cloud server | We report temperature, humidity, remaining mass and applied fan state through nRF Cloud to our Dashboard. See question 6 and the communication record. |
| OTA with signed images | MCUboot verifies ECDSA-P256 images. Historical releases advanced from 0.1.2 to 0.1.4 through Memfault; see question 3 and the fleet evidence. |
| Git Hooks running unit tests | Our local pre-commit hook runs our existing firmware and Dashboard tests, changed-file formatting checks and Clang static analysis before a commit. [Local setup and test evidence](docs/DEVELOPMENT_CHECKS.md) |
| Memfault / AWS IoT device management | We use Memfault to record software versions, heartbeats, reboot reasons, decoded coredumps and cohort releases. |
| Peripheral functionality and integration | We have integrated BME280, NAU7802 A/B load cells, fan GPIO and NFC in our MVP; we describe our implementation and measurements below. |

### Unit tests and development evidence

Our [firmware tests](firmware/tests/) cover fan control, calibration, telemetry, commands, NFC, MQTT recovery and OTA-related logic. Our [Dashboard tests](mobile/test/) cover ownership, API behavior, events, filament, weight status and NFC. We run the Dashboard tests with `pnpm test` from `mobile/`; [NFC test instructions](docs/ntag215.md) include the Zephyr QEMU test commands. Our [pre-commit hook](.githooks/pre-commit) runs changed-file formatting checks, 14 host C test executables, Clang static analysis, Dashboard tests and both NFC QEMU Ztest suites through one shared runner. [Local setup and test evidence](docs/DEVELOPMENT_CHECKS.md)

<a id="312-mvp-demo-questions"></a>

## 3.11 MVP demo questions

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

Build the integrated box from `main`. The snapshots below preserve the evidence produced at each stage and let a reviewer reproduce the context of a measurement.

| Development snapshot | Evidence carried into the final report |
| --- | --- |
| [Wireless and secure update](https://github.com/ese5180/f26-t06-dry-spool/blob/f0df5fa/README.md) | First signed update on hardware, boot confirmation and reset check. |
| [Fleet management](https://github.com/ese5180/f26-t06-dry-spool/blob/a4cf432/README.md) | Release cohorts, coredumps, heartbeats and early enclosure work. |
| [Closed-loop HIL experiment](https://github.com/ese5180/f26-t06-dry-spool/blob/485eb22/README.md) | Matched BME280 power runs, logic-analyzer capture and PPK2 data. |
| [MVP Dashboard](https://github.com/ese5180/f26-t06-dry-spool/blob/fe708e1/mobile/README.md) | Account-scoped web UI, device ownership and setup flow. |
| [Integrated NFC MVP](https://github.com/ese5180/f26-t06-dry-spool/tree/86ed9de) | Per-spool identity and mass, MQTT recovery, local development checks and assembled hardware photos. |

### Wireless and signed FOTA foundation (3.5)

Our common Zephyr/NCS firmware integrates Wi-Fi telemetry, MCUboot, external QSPI staging and Memfault release management. In our earlier hardware verification, we demonstrated a signed 0.1.0-to-0.1.1 update, confirmation and persistence after reset. The current sensor backend reads physical BME280 and NAU7802 devices. See the [full wireless and fleet evidence](docs/history/COURSE_EVIDENCE.md).

### Closed-loop AI development (3.7)

In question 4, we describe our BME280 forced-sampling experiment, UART and logic-analyzer checks, and PPK2 power comparison. We do not treat the measured 0.44% difference after excluding startup as a validated battery-life improvement. We link the raw comparison as supporting evidence.

### Fleet-management results (3.6)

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
- **Roles:** Zicong Zhang (CAD and design); Deepa (test prints, fit checks, sealing tests and assembly).
- **Details:** [Enclosure documentation and original design](docs/ENCLOSURE.md) · CAD repository: [dryspool-casework](https://github.com/zhang89-spec/dryspool-casework) (private, team access)
