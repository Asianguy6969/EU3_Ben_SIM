# EU3 main project reference

Documentation revision 7 — 27 November 2026. Test firmware: **panel bEn5 / Tuya 5.0.0**.

Use this guide as the starting point for development, operation and acceptance. The target is editable C that behaves like the selected working `EU3_r3.04_EXPERIMENTAL_v2_ANALOG_PRIMING.MTP`, with the requested reporting/clock changes and BEN startup/reset indication. **BEN5 5.0.0 is a test build with known behavior differences. It is not an accepted equivalent or a production release.** Start this build's board checks with [BEN5_RETEST.md](BEN5_RETEST.md); reporting retains [REPORTING_BEN4.md](REPORTING_BEN4.md).

BEN5 corrects the held external din preset at power-on and keeps STOP priority during startup. The reported 4–20 mA physical fault remains unresolved; a separate raw-input diagnostic is supplied. BEN4 introduced percentage/floor measurement thresholds that trigger outside control activity, removes fast energy bursts, and displayed bEn4; this release displays bEn5. The shared early-report pool, persistent 3,200-attempt cap with 1,000 reserved control credits, five-minute recovery refresh, startup-only clock acquisition, failed-send backoff and AP handling are retained. Physical WBR3/Smart Life acceptance is still required; module firmware and applied cloud-rule versions remain unknown.

The user-selected MTP and explicit user requirements define expected behavior. The older menu picture and manuals support that definition; the current C implementation does not define what is correct. Where evidence is incomplete, record the gap instead of assuming a match. In particular, do not treat all existing rewrite differences as approved changes.

Reference MTP SHA-256:
`0ef5aa4b30991dd451a2cf1b2da980f14eb765b6ff5cfaf1f1c5393f3d6c20c8`

Historical r3.11 MTP SHA-256 (not the BEN image):
`3a2cb1f30b08822ee02f5110209f86210d54f5dec697b157974110ee8307f482`

Release image: [EU3_C_BEN5_5.0.0.MTP](../prebuilt/EU3_C_BEN5_5.0.0.MTP). Use its manifest and accompanying native-build reports for the exact hash, compiler result and validation scope. The workspace delivery folder is `deliverables/EU3_C_BEN5_5.0.0_2026-11-27`, with a sibling ZIP of the same name.

Historical BEN 3.12 MTP SHA-256 (not the 3.13 image): `a35068e75328f586a23ae266d43f6a8ded05eb0d606058a1c5647966ffdd7eaf`.

## 1. System block diagram

This project replaces the **EU3 control-board firmware**. The existing motor-driver board keeps its own firmware. WBR3 module firmware and driver firmware versions are currently unknown.

<!-- diagram: diagrams/system.mmd -->
```mermaid
flowchart LR
    K["Eight buttons and four-digit display"] <--> UI["Panel and menus<br/>ui.c / board_ht66f2370.c"]
    DI["Digital contacts"] --> APP["Control state and settings<br/>application.c / settings.c"]
    AI["0-10 V / 4-20 mA"] --> ADC["ADC and filtering<br/>adc_filter.c"]
    ADC --> APP
    UI <--> APP
    RTC["RTC<br/>rtc.c"] <--> APP
    EE["EEPROM journals<br/>storage.c"] <--> APP
    APP <--> MOTOR["Motor protocol<br/>motor.c"]
    MOTOR <-->|"UART1: 2400 baud, 8N1"| DRIVE["Existing motor-driver board"]
    DRIVE <--> PUMP["Motor and pump"]
    APP <--> TUYA["DP commands, state replies and report budget<br/>tuya.c"]
    TUYA -->|"Validated connection status: exit AP"| UI
    TUYA <-->|"UART2: 9600 baud, 8N1"| WBR["WBR3 Wi-Fi module"]
    WBR <--> CLOUD["Tuya Cloud"]
    CLOUD <--> PHONE["Smart Life"]
```

`main.c` coordinates these services. The target is **HT66F2370 / 64LQFP**, using Holtek C Compiler V3. There are ten C files and the required `startup0_l.asm` startup file. Nominal firmware timing is a 4 ms board tick, 20 ms UI/motor/storage work and 100 ms analogue-demand processing. Those values describe software scheduling, not a completed electrical timing test.

**Excluded from this project:** RS485, bootloader and OTA. The separate earlier OTA project is not part of this baseline comparison and is not the image to flash for these tests.

## 2. Buttons and normal operation

Physical layout:

| Top row | Middle row | Bottom row |
|---|---|---|
| 1 — 2 — 3 | DOWN — OK — UP | SET — OFF |

| Action | Required behavior |
|---|---|
| Normal power-on | Show `rE5.` with all six LEDs for 1 second, then `bEn5` for 1.5 seconds. This is an indication only: retain saved settings and do not request Tuya reset/pairing. |
| Press 1, 2 or 3 with an Off/digital input source | When no configured external Stop is active, select that manual preset. From Auto, leave Auto and select the preset. |
| Press OFF | Stop; leave Auto. With an analogue source, disable analogue permission and show OFF. |
| Short SET from normal status | Select Auto when permitted. Auto is unavailable with an analogue source. |
| Hold SET for 3 seconds | Enter setup at Pri. Release when setup appears. |
| Continue holding SET to 10 seconds | Actual factory reset: restore control defaults, show `rE5.` and all six indicator LEDs for 1 second, then `bEn5` for 1.5 seconds. The older diagram's 15-second threshold is superseded. |
| Hold both arrows for about 5 seconds | Request Wi-Fi pairing; display AP. Valid cloud-connected status after request dispatch clears AP automatically. OFF clears AP and any unsent request; it does not undo an already executed WBR3 Wi-Fi reset. |
| Hold OK in normal status | Show HH:MM with the separator. Remove the clock immediately on release. |
| Select a manual preset in Speed or Power | Display its configured target, rather than measured RPM or a preset index. |
| Adjust a normal preset | After the editing interval expires, the first arrow activates editing; subsequent arrows change the value. Arrows are ignored during priming. **First-arrow behavior is still wrong in r3.11.** |
| Accepted app control after the display has gone dark | Wake the physical display. Heartbeats and status queries are not user controls. |

These include the user's explicit OFF/Auto and preset-takeover requirements. Their presence in the guide is not a claim that every sequence has passed comparison with the reference. See the [test plan](TEST_PLAN.md) for evidence levels and remaining checks. Exact glyph shapes and timing must be checked on the four-digit display; printed labels below describe navigation.

Both startup and factory indications are nonblocking, so background services and OFF remain active. Other keys held through the indication must be released before a new action; releasing them must not cause an accidental Auto start. **The normal startup indication does not perform a factory reset.** Only the 10-second SET factory reset restores control defaults and sends the Tuya reset request; it preserves the MCU report-credit ledger, accumulated energy records and RTC, but Wi-Fi pairing may be needed again. **Leave power on for at least 10 seconds after an actual reset or settings change before power cycling.** The display sequence is not confirmation that the deferred EEPROM save has finished.

## 3. Setup menu block diagrams

UP moves through `Pri → SCHE → Cloc → StoP → Cont → Pri`; DOWN reverses the direction. **Skip SCHE for 0–10 V and 4–20 mA.** SET at a root label exits setup and commits a pending local mode selection.

<!-- diagram: diagrams/menu.mmd -->
```mermaid
flowchart TD
    NORMAL["Normal status"] -->|"Hold SET 3 seconds"| ROOT["Setup root: Pri / SCHE / Cloc / StoP / Cont"]
    ROOT -->|"Select Pri, OK"| PT["Priming target<br/>Power 5-100% or Speed 1000-2850 RPM"]
    PT -->|"OK"| PM["Priming duration 00-10 minutes<br/>Two middle digits"]
    PM -->|"OK"| ROOT
    ROOT -->|"Select SCHE, OK<br/>Off/digital sources only"| S["Select S1 / S2 / S3"]
    S -->|"OK"| EN["On / Off"]
    EN -->|"OK"| ST["Schedule target"]
    ST -->|"OK"| OH["ON hour"]
    OH -->|"OK"| OM["ON minute"]
    OM -->|"OK"| FH["OFF hour"]
    FH -->|"OK"| FM["OFF minute"]
    FM -->|"OK"| S
    S -->|"SET"| ROOT
    ROOT -->|"Select Cloc, OK"| CH["Clock hour"]
    CH -->|"OK"| CM["Clock minute"]
    CM -->|"OK"| ROOT
    ROOT -->|"Select StoP, OK"| STOP["CL / OP / NOT"]
    STOP -->|"OK or SET"| ROOT
    ROOT -->|"Select Cont, OK"| MODE["n = Speed / P = Power<br/>Pending local mode"]
    MODE -->|"OK or SET"| INPUT["OFF / din / 0-10 / 4-20<br/>Input changes apply immediately"]
    INPUT -->|"OK or SET"| ROOT
    ROOT -->|"Final SET: apply local mode and reevaluate Auto"| NORMAL
```

### Pri

Use arrows to adjust the priming target: Power 5–100% in steps of 1%, or Speed 1000–2850 RPM in steps of 50 RPM. Press OK for duration, adjust 00–10 minutes, then OK to return. Duration is shared between Speed and Power. It uses exactly the two middle digits: `blank 05 blank`. Numeric edits blink.

Target and duration edits apply live and survive an explicit SET exit. SET is **not** a universal Cancel button. Inactivity is different: the reference restores a stopped Speed priming-target edit after 30 seconds in the recorded case. That timeout behavior remains incorrect in r3.11; rollback of every other editor is not yet established.

### SCHE

Select S1, S2 or S3. Work through On/Off, target, start hour/minute and end hour/minute with OK. UP selects On; DOWN selects Off. After the last field, press SET from S1/S2/S3 to return to SCHE, then SET again to leave setup.

While editing, Auto holds its current interval selection. Changing On/Off or times must not immediately stop or switch the active interval; reevaluate it on final setup exit. The active interval's target can change live. **Do not describe all schedule fields as uncommitted drafts.** SET inside the schedule fields does not cancel or exit them.

### Cloc

Edit hour, then minute with OK. The selected pair blinks and the separator remains visible. The reference also retains an hour edit followed by SET; r3.11 still incorrectly discards that edit. Example: 12:34 → hour UP → SET must retain 13:34 and request an RTC write.

### StoP

CL stops when the dedicated stop contact is closed; OP stops when it is open. NOT disables that dedicated stop-contact action, but digital preset-release rules still apply. Changes apply live and survive SET. In the recovered digital sequences, CL/OP can retain a preset after its contact is released; NOT stops when an active preset contact is released. Releasing a stop contact alone does not restart the controller.

### Cont

Choose `n` (Speed) or `P` (Power), advance to the input selection with OK or SET, then return to Cont. **The local mode choice takes effect on final SET at the root.** Input-source arrows change the selected source immediately, but fresh analogue-demand processing is held during setup and resumes on exit. `Cont → OFF` means external input source Off; it is not the red OFF/Stop command.

Local and app mode changes are different in the recorded reference running sequences: local confirmation preserves the running request and ends the old priming interval; changing mode through Smart Life stops and clears selection/priming. This does not override external-stop or fault rules. The app should then show the new mode and Stop. Its actual feedback remains unresolved.

## 4. Control state and source changes

Keep these concepts separate: selected preset/Auto, controller run request, normal demand, temporary priming demand, external stop, communication inhibition, and measured motor state. DP101 is the **controller requested-run state**, not proof that the rotor is turning.

<!-- diagram: diagrams/control.mmd -->
```mermaid
flowchart TD
    EVENT["Button, app command, schedule or external-input event"] --> STATE["Resolve control state<br/>source, selection, permission and run request"]
    STATE --> DEMAND["Normal demand<br/>preset, schedule, analogue or retained demand"]
    DEMAND --> PRIME{"Priming still active?"}
    PRIME -->|"Yes"| PT["Use priming target temporarily"]
    PRIME -->|"No"| NT["Use normal demand"]
    PT --> COMM{"Communication output inhibited?"}
    NT --> COMM
    COMM -->|"Yes"| ZERO["Transmit zero target<br/>Retain reference request and remaining prime"]
    COMM -->|"No"| CMD["Generate motor request"]
    ZERO --> DRIVE["Separate motor-driver board<br/>Physical protection is outside this model"]
    CMD --> DRIVE
    STATE --> VIEW["Panel and Tuya state projection"]
    DRIVE --> FEEDBACK["Measured values and driver fault indication"]
    FEEDBACK --> VIEW
```

This is the **required reference state model**, not a claim that BEN already implements every branch. BEN retains the application rules of r3.11.

| Transition | Required/reference result | Current status |
|---|---|---|
| Analogue enabled, no signal demand | Display 0; show input-derived target when there is demand | Selected software comparisons pass; physical inputs need confirmation |
| Red OFF in analogue; then physical 1 | OFF disables permission; 1 resumes input control. A fresh start can prime first; afterward, or with zero-minute priming, show 0 or the signal target | Selected software comparisons pass |
| Analogue selected; physical 2 or 3 | Do not substitute a manual preset | Implemented; broader interaction coverage remains |
| Running analogue → input OFF/din | Retain controller request, normal demand and remaining prime; use normal demand after prime expires | **Confirmed failure: C stops** |
| Local mode change after that handoff | Keep the request, end priming and use destination-mode preset 1, even with selector 0 | **Part of the unresolved handoff difference** |
| App changes Power ↔ Speed | Stop; clear selection/priming; report new mode and stopped state | Local command tests exist; **Smart Life feedback unresolved** |
| Communication timeout/recovery | Zero transmitted target and E66 while retaining reference request/demand. Priming continues counting down; recover to its remaining interval or normal demand if it expired, without a fresh prime | **State handling differs; full timing check remains** |
| Driver fault | Compare indication and control requests separately from physical drive protection | **Not accepted as equivalent** |

The bounded original-instruction driver-fault trace can retain a nonzero control-board request. That observation does not establish rotor behavior and is not an instruction to remove protection. The installed driver revision and its protective response still need confirmation.

## 5. Tuya controls and reduced reporting

Product PID: **`rgpbhqstxhof72bg`**. A device's Device ID is a different identifier. This candidate advertises **4.0.0** to Tuya and retains **bEn4** after startup/factory-reset indications. Its reporting rules implement the new traffic request; they are not a reconstruction of the baseline's reporting schedule.

| DP | Meaning |
|---|---|
| 3 / 4 / 5 | Current in 0.01 A / voltage in 0.1 V / electrical power in 0.1 W; report only |
| 101 | Boolean controller requested-run state; report only |
| 102 | Mode enum: Power 0, Speed 1 |
| 103 / 104 | Measured RPM / power in percent; report only |
| 108–110 / 116–118 | Speed / Power preset targets |
| 111 / 119 | Shared priming duration, 0–10 minutes |
| 112 / 120 | Speed / Power priming target |
| 121 | Selection: Stop 0, preset 1/2/3, Auto 4 |
| 122 | Legacy selection status; no write handler in the selected-image dispatch |
| 123 | Clock in minutes since midnight |
| 156 | Input: Off 0, digital 1, 0–10 V 2, 4–20 mA 3 |
| 157 | Analogue permission; effective false outside analogue control |
| 158 | Error enum; report only |
| 165 | Stop-contact selection: CL 0, OP 1, NOT 2 |
| 166 | Accumulated energy increment in Wh; schema presents kWh with scale 3 |

The legacy preset booleans 105–107 and 113–115 are not general run switches; false is a no-op, and true requests have additional ownership conditions. Do not treat DP101 as a writable start command. In r3.11, legacy preset commands also queue effective selector/run and changed preset-indicator feedback when the earlier module handshake was missed; the old implementation could echo only the commanded boolean. This finite fallback does not enable continuous offline reporting. The supplied workbook, `settings.c` and recovered native dispatch remain the detailed DP mapping evidence.

| Report group | Current reporting policy |
|---|---|
| DP3/4/5/103/104 normal measurements | Latest measurement refreshed at nominal 300-second intervals, including unchanged values |
| Change-driven measurements | I max(0.10 A,10%); U max(2 V,2%); W max(5 W,10%); RPM max(50,3%); actual power level 5 percentage points. Significant changes are eligible without a preceding control, at least 5 seconds apart per DP, while early credits remain. |
| DP123 clock | Initial valid value, explicit clock-set and status-query replies only; no periodic clock upload |
| Local-time acquisition | One 0x1C request per MCU boot, after five cloud-connected seconds; validate one reply and update the board RTC |
| DP166 energy | Nonzero accumulated increments normally every 600 seconds, plus one eligible final stop flush; acknowledgment required. No fast energy bursts. |
| Mode, selector, settings, state and faults | Changes and finite command replies |
| Full status | Initialization/reconnect/request; repeated requests during an outstanding snapshot are combined |
| Error-description catalogue | Initial/query snapshot; no continuous catalogue loop |
| Heartbeat | Protocol response, independent of the DP allowance |

Applicable critical replies are sent separately in order **102 ->121 ->101 ->156 ->157 ->122**, with at least 252 ms between frames. The commanded field is acknowledged; known unchanged companion fields are skipped. Controls do not wait for measurement tolerance/timing. Early measurement reports share 30 credits, refilling one every 180 seconds. Controls do not refill or consume this pool. Confirmed measured run/stop transitions bypass tolerance for current/watts/RPM/power level but retain timing and budget. Full queries may repeat unchanged values and still consume budget.

The persistent budget is **3200 DP attempts per controller RTC day**, counting every DP even in a grouped packet. Background traffic can consume at most **2200**, preserving the final **1000 credits** for commands/state/faults. Failed or ambiguous sends remain charged. Reboot, factory reset, first acquisition of a valid date and backward clock changes do not refill the budget. A valid later date renews it. At total exhaustion cloud replies can be delayed; local operation and heartbeat continue. Programming erased EEPROM starts new journals.

Missing or ambiguous energy acknowledgments pause further energy uploads while accumulation continues. WBR3 acknowledgment support still needs confirmation. Ordinary DP reporting updates its cache after successful UART transmission; it does not receive cloud confirmation. EEPROM credit-reservation failure can block reports, and reopening the app does not guarantee a fresh query. These mechanisms need diagnosis on the board; none is yet established as the freeze cause. See [TUYA_REPORTING.txt](../TUYA_REPORTING.txt) for the full policy.

Current host integration simulations produce 1,504 reports on a quiet day and 1,876 during noisy steady operation or continuous activity. These are outgoing MCU DP attempts with mocked hardware, not billed cloud totals. The 3200 MCU guard does not establish the cloud day boundary/counting or removal of account risk control. A complete board/cloud reporting day below 3,500 and useful app feedback remain required.

For BEN4, measurement DPs 3/4/5/103/104 use a 15/minute platform ceiling to permit five-second change reports. Existing interactive controls/state/settings use 60/minute. Energy166 can keep 5/minute and clock123 can keep 6/hour. A 3,400/day global guard is optional and will also block feedback if reached; it is not a verified billed-message cap. Do not apply the previously proposed 360/day per-measurement budgets to this shared-budget firmware. See [BEN4 instructions](REPORTING_BEN4.md) and [Tuya rule semantics](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct).

## 6. Open, build and flash

1. Extract the complete updated source package into a writable folder. Keep `include`, `tests`, `docs`, `prebuilt`, the project/options files and `startup0_l.asm` together.
2. Open **`EU3_C.pjtx` in HT-IDE3000**. Confirm target HT66F2370 / 64LQFP and Holtek C Compiler V3.
3. Select **Build → Rebuild All**. The output is `EU3_C.MTP` in the project folder. A successful build proves it compiles; use the test plan to assess behavior.
4. Load that MTP directly into **HOPE3000 for e-Link**, or use **[prebuilt/EU3_C_BEN5_5.0.0.MTP](../prebuilt/EU3_C_BEN5_5.0.0.MTP)** to reproduce this candidate. **No conversion to another format is needed.**
5. Program the **EU3 control board**, using the established target/connection settings, then verify programming. This does not replace the separate motor-driver firmware.
6. Fully power-cycle the controller and WBR3. Check the indication, retained settings and reporting with [REPORTING_BEN4.md](REPORTING_BEN4.md), then [TEST_PLAN.md](TEST_PLAN.md). A startup animation is not proof of correct Smart Life feedback, and restarting does not itself prove updated Tuya rules have applied.

Keep the working reference image and record current settings. The C project uses a different EEPROM format and **does not migrate original settings/history**. Its MTP contains erased EEPROM; programming that region restores C defaults. Preserve the existing project options and record which memory regions the programmer writes. Calibration constants came from the supplied image, not a live measurement of each board. These are outstanding acceptance issues, not silently approved behavior changes.

Python supports development checks on the PC; it is not required for HT-IDE3000 compilation and does not run on the controller. BEN4 changes reporting thresholds and the boot label. Platform configuration and actual board/cloud acceptance are separate checks.

## 7. Known differences and acceptance

| ID | Open issue | Evidence/status |
|---|---|---|
| K01 | Analogue-to-Off/digital retained demand, priming and later mode/contact/fault transitions | Confirmed against compiled 1.1.3; this release does not change those application rules |
| K02 | Clock hour edit followed by SET is discarded | Reference 12:34 → 13:34 and RTC write; C stays 12:34 without write |
| K03 | Stopped Speed Pri edit does not roll back/close after inactivity | Recorded reference 1500 → 1550 → timeout restores 1500; C keeps 1550/editor |
| K04 | First normal preset arrow changes value instead of only activating editing | Reference 60 → 60 → 61; C 60 → 61 → 62 |
| K05 | Smart Life retains stale state after several commands while the motor still responds | Latest user test reports five changes; configured 5/minute limits are a strong suspect; 3.13 plus applied rules still needs board/cloud validation |
| K06 | Original stored settings/history are not migrated | Different storage implementation; acceptance unresolved |
| K07 | Physical signal calibration/timing, driver revision, RTC, energy acknowledgments and actual daily traffic | Board/cloud checks outstanding |

The historical 1.1.3 handoff comparison covers **120 scenarios and 2744 observations**, with **1600 mismatching observations**. They are correlated observations, not 1600 separate bugs or a BEN test count. Historical compiled r3.11 UI checks recorded 20 passing regression sequences and three failing parity sequences. Neither comparison is a complete system simulation.

Historical r3.11 host tests cover 90 Tuya cases and 9 factory-reset cases, including reporting actual retained state when an owner command is rejected. Its compiled factory check covers 4 cases and rejects the old image in 4 negative cases. Those checks establish their recorded local state/display behavior, not the physical WBR3/Smart Life outcome. BEN release reports under `prebuilt` separately identify the exact inputs, hashes and checks run on the new build.

Historical BEN 3.12 startup/reset checks passed 37 host startup and 9 host factory cases, with 32 compiled startup, 5 compiled held-key/OFF and 4 compiled factory cases. That build used 18088 ROM words and 1113 RAM bytes with a static stack bound of 10. These are 3.12 results, not 3.13 native-build checks. Consult the new release's bound reports separately.

Historical compiled Tuya comparisons completed 48 repeated DP121 commands on r3.11 and 26 on the older image without reproducing the connected MCU freeze. Across the first 26 equivalent commands after warmup, reports decreased from 206 to 155, about 25%; this is a sequence measurement, not a daily cloud total. Native fallback and rapid-command checks also passed on r3.11. The later physical report confirms that those local checks did not resolve the actual app freeze.

Use three distinct evidence levels: **PC C tests**, **actual compiled instruction comparisons**, and **board/cloud observations**. Mark an area matched only within the recorded scope. The copied [acceptance record](evidence/EU3_ACCEPTANCE.json), [UI coverage record](evidence/ui_acceptance_coverage.json) and [handoff contract](evidence/STATE_CONTRACT.txt) are historical audit snapshots and retain their original 1.1.3/reference scope. Their internal paths refer to the full development workspace; that workspace is larger than this portable project. They must not be presented as newly validated BEN reports.

Communication acceptance for K05 requires confirming applied Tuya rules and matching command/report/app traces. The new traffic policy does not itself prove a fix. K01–K04 can continue through offline comparison. For each fix, run the same ordered events against the selected image and newly compiled candidate, compare intermediate display/state/commands, and keep the old failing image as a regression control. Record reporting/clock exceptions separately. Do not call a candidate equivalent while known differences in its claimed scope remain.

## 8. Keeping this as the main reference

Start future work from this guide and the acceptance record, not an older release README. Update requirements, diagrams, known issues and test evidence together when behavior changes. Keep diagram source in `docs/diagrams`; the embedded Mermaid blocks must match those files. Keep original evidence and prior releases unchanged.

For GitHub, put `README.md`, `EU3_C.pjtx`, source and supporting folders at the repository root. Use a private repository for the company project. This BEN package has a new firmware identity and its own manifest. Older releases and copied audit records retain their original scope; do not relabel an old report as validation of a new binary.
