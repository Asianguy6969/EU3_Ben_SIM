# EU3 BEN5 / Tuya 5.0.2 test-candidate verification scope

Updated 1 December 2026. Panel label remains `bEn5`. This candidate changes SET to Cancel/Back: from an editor or schedule selector it discards unfinished values and returns to the root without issuing Stop; from the root it exits setup and releases the menu hold. Red OFF stops, discards the unfinished editor and exits directly to normal status. Final OK still commits the open editor and returns to the root. Schedule directions, Speed/Power labels and the 180-second AP window retain the 5.0.1 contract.

A SET press that starts inside setup performs one Cancel/Back action on release, using its starting screen. Holding it must not navigate, save or factory-reset. A preset, app-mode exit or red OFF must invalidate any pending SET release so it cannot later select Auto or navigate another level. Normal-status short SET, three-second entry and the same initial ten-second factory hold remain separate gestures; releasing the entry hold does not cancel setup. Leaving the root resumes normal Auto/analogue processing; absence of a Stop command does not guarantee an unchanged target after that processing resumes.

Use [MENU_5_0_2_RETEST.md](docs/MENU_5_0_2_RETEST.md) for current acceptance, including pending-save/reload checks, committed-edit retention, held-key/chord checks and physical Stop. Validation belongs to the 5.0.2 package's freshly bound host/native reports and manifest. Earlier image hashes, resource counts and test results must not be relabeled as evidence for this image. No board, cloud, programmer-verification or production acceptance is claimed. The test branch `codex/ben5-set-cancel` does not merge the candidate into main.

The remaining 4–20 mA, analogue handoff/preset behavior and original settings/history migration issues are outside this change. Bootloader/OTA is excluded.

---

# Historical EU3 BEN5 / Tuya 5.0.1 test-candidate verification scope

Updated 1 December 2026. Panel label remains `bEn5`. This candidate changes schedule-selector direction, setup confirmation/cancellation, per-editor drafts and the AP display timeout to 180 seconds. OK advances and saves the final editor step; a new SET press inside setup has no action; red OFF cancels the unfinished editor, returns to the root and still stops the pump. Red OFF at the root exits setup. Cont confirms Speed/Power and input together. See [MENU_5_0_1_RETEST.md](docs/MENU_5_0_1_RETEST.md).

These are requested changes to the menu contract. Historical comparisons that require live edits, SET confirmation or SET retaining clock edits do not define acceptance for 5.0.1. The new draft must stay separate from live settings even when another action has already requested an EEPROM save. Previously confirmed editors must survive cancellation of a later editor.

Current validation belongs to the 5.0.1 package's source-bound host reports, native-build report and image manifest. Do not transfer an earlier image's compiler/resource counts, instruction-test results or hash to this version. Fresh software results do not establish physical-board behavior, successful HOPE verification, actual WBR3 pairing, cloud counts or production acceptance. The reported 4–20 mA fault, remaining analogue handoff/preset behavior and original settings/history migration remain outside this menu change.

Board acceptance requires the menu, physical STOP, pending-save/power-cycle and 180-second AP checks in the new checklist, plus the retained external-contact startup checks. No board or cloud acceptance is claimed.

---

# Historical EU3 BEN5 / Tuya 5.0.0 verification status

Updated 27 November 2026. Current release scope: external din preset held across power-on, with STOP classification before a restored manual run. The startup regression reproduces the fault in preserved BEN4; current-source and compiled-image results are in the release `prebuilt` reports. The firmware retains BEN4 reporting rules and uses the bEn5 label.

The 4–20 mA bench fault remains **unresolved**. The native ADC investigation executes actual board setup, conversion, filtering and calibrated demand code with modeled analogue signals; it passes on BEN4 and is rerun on BEN5. It proves only those modeled inputs. The separate diagnostic provides raw physical readings needed for the next step.

Hardware acceptance, complete reference parity, successful HOPE programming, and actual daily cloud counts are not claimed. Historical results below retain their original version scope.

---

# EU3 BEN4 / Tuya 4.0.0 verification status

Updated 26 November 2026. Panel bEn4. Current policy: [REPORTING_BEN4.md](docs/REPORTING_BEN4.md). Release evidence is in prebuilt/verification.json and hash-bound reports. No physical board, cloud billing, full reference-equivalence or production acceptance is claimed.

Current host tests cover tolerance boundaries/directions, gradual drift, wide power values, no-control triggering, measured run/stop transitions, zero-noise filtering, pacing/latest coalescing, failed-send cache behavior, periodic energy, persistence/daily quota and all retained firmware contracts. Quiet day 1,504 DP attempts; noisy/continuous activity 1,876; stress 3,200. Startup 37 sequences/382 assertions and factory 9 sequences/181 assertions verify the bEn4 frame and retained reset semantics. See the release manifest for native compiler, instruction-test and memory/stack results.

## Historical evidence follows

Everything below retains its original firmware/version scope and must not be treated as a new BEN5 5.0.2 result.

# EU3 BEN 3.14.0 verification status

Updated 26 November 2026. Panel `bEn`; Tuya version `3.14.0`.
Current behavior/settings: [REPORTING_3_14.md](docs/REPORTING_3_14.md).
Current release evidence is in `prebuilt/verification.json` and the accompanying hash-bound reports. No physical board/cloud acceptance is claimed. The unresolved programming verify failures are not fixed by this revision.

The Holtek build has zero errors and warnings, 19,352 ROM words, 1,134 RAM bytes, and a static stack bound of 12/16 including interruption. Current image SHA-256: `072daf5719c9371c0b60a5a8cebd3aaf6cf8ab9af81642a991e103703f1295f5`.

The adaptive host suite now includes nine groups: all-five stable-value recovery after modeled downstream loss, failed UART retry pacing, quiet/noisy/activity day counts, bursts, energy, persistent quota and startup-only clock. Current simulated totals: quiet 1,504; noisy steady 1,647; continuous activity 1,774; stress ceiling 3,200. UART failure for 30 minutes produces 30 attempts; heartbeat/downlinks continue. These tests do not model WBR3 or cloud billing.

The missing-status reproduction and AP display regressions distinguish the new behavior from preserved 3.13 code. Consult the current compiled-target reports for machine-code coverage; historical reports below do not validate this image.

AP success and cancellation of a queued request are implemented. Restoring previous Wi-Fi after the module has entered AP remains unestablished for unknown WBR3 firmware. Existing analogue handoff and three UI parity differences remain open. Full baseline equivalence and production acceptance remain false.

## Historical 3.13 evidence (earlier image only)

# EU3 BEN 3.13.0 verification status

Updated 26 November 2026. Current test firmware displays **bEn** and advertises **3.13.0** to Tuya. **It is not accepted as equivalent to the selected working MTP or as a production release.** Existing releases remain unchanged.

Release image: [prebuilt/EU3_C_BEN_3.13.0.MTP](prebuilt/EU3_C_BEN_3.13.0.MTP). Its release manifest and accompanying native-build reports identify the exact hash, compiler result and resource checks. Do not use a historical hash or test count as validation of this binary. The PC results below are not native-build or hardware claims.

## Current reporting and clock evidence

3.13 adds bounded 30-second fast-update windows, a shared finite early-report pool, slower normal telemetry, a 3,200 persistent attempt allowance with 1,000 credits protected for controls/state/faults, and once-per-boot local-time acquisition. There is no periodic DP123 clock upload. See [REPORTING_3_13.md](docs/REPORTING_3_13.md) for precise behavior, matching Tuya rules and test instructions.

The adaptive host integration harness compiles actual application, settings, Tuya, RTC and persistent storage C. UART, physical EEPROM and I2C registers are modeled. Its six groups/eight cases pass: a noisy steady 24-hour run emits **1,647** DP reports; continuous analogue target changes/noise emit **1,774**. The separate core model's quiet stopped day emits **68**. These are simulated outgoing DP counts, not measured Tuya billing or evidence of a physical app refresh.

The same integration harness checks prompt command feedback, bounded early measurement/energy updates, no window extension for identical effective commands, one final energy flush after stopping, no continuous stopped flush from stale power, the **2,200 background + 1,000 priority** allocation, **3,200 actual UART DP attempts** under repeated commands, continued local control after exhaustion, and no refill after journal reload. It also checks startup time requests, malformed/impossible/unsolicited/duplicate clock replies, no periodic clock DP, explicit clock commands/query responses, and no reconnect or ambiguous-send time-request retry. Inputs and limitations are bound in `reporting_adaptive_host.json`.

The screenshot now confirms configured **20/hour** measurement limits and **5/minute** limits on several control fields; the user states remaining fields also use 5/minute and observes five changes before stale feedback. Applied five-report rules are a strong suspect, but the module's loaded configuration and a successful retest remain necessary. The underlying MCU cache records successful UART sending, not cloud acceptance. **The app freeze is not marked fixed by passing host tests.**

The prior `rE5.` then `bEn` startup/reset behavior is retained. These reporting changes do not alter the four known control/menu mismatch groups below or migrate original EEPROM history. A full board/cloud day remains necessary for production acceptance.

## Current compiled-image evidence

The 3.13 source build completed in HT-IDE3000 with zero errors and warnings. It uses 19,095 ROM words and 1,128 RAM bytes; the static call-stack bound including an interrupt is 12 of 16 levels. Image SHA-256: `b4099ab310d05cb1fc800ff1d9861f21efd919f8affefe6a345022a350b25425`. Packaging requires an identical MTP from a second build in the portable delivery folder.

Actual compiled RTC instructions pass 33 cases: 13 valid dates, 14 invalid inputs and six I2C failure positions. Only I2C boundaries are replaced in that harness. The native quota/date suite passes nine cases, including rejection of the old BEN unknown-date refill defect, preserved prepaid/reserved spending, reboot, exhaustion and interrupted EEPROM transactions. The native EEPROM trigger audit covers 131,840 modeled pointer/interrupt states. Reports bind the tested source and image hashes.

Seven compiled reporting cases also pass: the five-second measurement gate, window expiry and five-minute fallback, depleted-pool blocking and three-minute refill, shared measurement/energy credits, one stop-energy flush, silent clock progression with one explicit-edit report, and one startup time request without a reconnect repeat. This harness runs all firmware functions and models peripheral registers; it supplies selected ages/credits to check boundaries rather than replaying 24 hours of native instructions.

These are bounded instruction-execution/static checks. They do not execute the motor hardware, WBR3, Smart Life or Tuya billing. See the release's `prebuilt` reports for detailed fixtures and limitations.

## Historical BEN 3.12 evidence

The preserved 3.12.0 MTP SHA-256 is `a35068e75328f586a23ae266d43f6a8ded05eb0d606058a1c5647966ffdd7eaf`. Its startup-only scope passed 37 host startup cases, 9 host factory cases, 32 compiled startup cases, 5 compiled held-key/OFF cases and 4 compiled factory cases. It used 18088 ROM words and 1113 RAM bytes, static stack bound 10. Those are **3.12 results**, not a new 3.13 native check. [BEN_RETEST.md](docs/BEN_RETEST.md) remains the historical 3.12 test guide.

## Historical r3.11 focused evidence

The following results belong to the preserved r3.11 image, SHA-256 `3a2cb1f30b08822ee02f5110209f86210d54f5dec697b157974110ee8307f482`; they are not new BEN runs.

- New host Tuya regression tests cover **90 cases**: both legacy preset-DP families without a handshake, coherent selector/run/preset feedback, unchanged companion suppression, repeated online controls, rapid inputs, timer wrap, paced UART retry, quota failure/recovery and replies carrying actual retained state for rejected owner commands. Byte-identical 1.1.3 fails the two relevant negative controls. UART and credit allocation are modeled in these tests; they do not execute the cloud.
- Factory-reset host tests pass **9 cases**. Actual compiled reset-display checks pass **4 cases** and reject the unchanged older image in **4 matching negative cases**. They check the reset indication, all-six-indicator pattern, r3.11 version display, timing boundaries and held-key handling within their recorded scope.
- The r3.11 compiled UI passes **20 regression sequences** and fails the **three already-known UI parity sequences** below. BEN does not claim to fix those issues.
- Actual compiled Tuya checks complete 48 repeated DP121 commands correctly on r3.11 and 26 correctly on 1.1.3, crossing all eight quota slots and timer wrap. **The connected MCU freeze was not reproduced on either image.** In the first 26 equivalent commands after warmup, reports fall from 206 to 155 (about 25%): DP101 repeats fall from 26 to 1 and DP157 from 26 to 0. These counts describe that sequence, not a daily billing estimate.
- A native 20-command rapid Stop/Auto/preset burst converges and drains its pending replies. Six native legacy-preset fallback commands converge on r3.11 where the old image fails. Compiled storage, mode-reply and partial-credit checks pass within their models.
- r3.11 compiled ADC checks cover 608 points and motor-target checks 2952 points with no new mismatches. Exact inputs, hashes, build/container checks and native scope remain with that release. A local outgoing packet does not prove WBR3/cloud acceptance or correct Smart Life rendering.

The missing-handshake legacy-preset feedback gap and repeated unchanged companion reports were reproduced defects. Correcting them did not resolve the user's observed freeze. Global or DP-specific frequency limiting remains one possible cause requiring the actual product configuration and logs; it is not a confirmed diagnosis.

The historical r3.11 reset animation showed `rE5.` plus all six indicators for 1 second, then `r3.11` for 1.5 seconds. BEN substitutes `bEn` and also presents the indication on ordinary startup. An actual factory reset preserves RTC, report allowance and energy records; settings use the existing deferred save, so wait at least 10 seconds before power cycling. The animation does not acknowledge a completed EEPROM write. Only an actual factory reset sends the Tuya reset request and can require pairing again.

## Historical 1.1.3 evidence

The original 1.1.3 reports cover source/portable HT-IDE3000 builds, programming-container checksums/target/options, source hashes, memory/stack bounds, selected UART/key/EEPROM instructions, PC C tests, main-loop peripheral-delay models and Tuya schema/packet/reporting models. The recorded native build used 17670 ROM words and 1109 RAM bytes, with zero errors/warnings.

- Actual compiled ADC-to-target checks match at 608 boundary/state points; unchanged 1.1.2 reproduces 14 failures. Wider PC C checks cover all filtered 12-bit ADC values in the recorded combinations.
- Actual compiled motor-target arithmetic matches 2952 reference points. Fifteen power-response conversions were checked against intended C arithmetic; that is not a full native reference telemetry comparison.
- Five corrected menu groups have 104 native key cases and PC C regressions that reject unchanged 1.1.2.
- Compiled saved-record reads check settings, report-credit and energy journals, including the corrected compiler argument-overlap defect.
- Local Tuya tests check accepted commands, state projection and separate ordered replies. They do not execute Smart Life or the cloud.
- Simulated noisy/quiet days produce 2628/92 DP reports. A background request flood stops at 3200 with reserved credits for controls/faults. These are not billed cloud totals.

Original 1.1.3 reports remain in its preserved delivery. The copied records under `docs/evidence` are historical snapshots, not reports newly rebound to BEN. They certify only their recorded scopes and inputs; current release checks are separate.

## Known parity gaps retained from the earlier comparison

| Area | Finding |
|---|---|
| Analogue-to-Off/digital handoff and subsequent events | 120 reference scenarios / 2744 compiled-candidate observations; 1600 mismatching observations in actual 1.1.3 |
| UI regression subset | 20 bounded sequences passed on compiled r3.11; see BEN reports for any rerun |
| Clock edit then SET | Confirmed failure remains in r3.11: reference retains edited hour and requests RTC write; candidate discards it |
| Stopped Speed Pri timeout | Confirmed failure remains in r3.11: reference restores prior value/closes editor in the recorded case; candidate does not |
| First preset arrow after edit expiry | Confirmed failure remains in r3.11: reference activates without incrementing; candidate increments immediately |

The 1600 observations are repeated/correlated state comparisons of 1.1.3, **not 1600 distinct bugs or a new r3.11 test count**. The expanded handoff work includes local/app mode changes, digital contacts, priming expiry, Stop/resume, communication loss/recovery and a driver-fault response. Earlier notes saying those paths were not mapped are superseded within this bounded model. This release does not change those application rules to match the reference.

Compiled UI checks supply logical keys and explicit ticks; they do not run the physical key scanner or full interrupt/main-loop timing. The handoff model supplies initial state, filtered inputs and driver responses. It checks ordinary motor-command bytes but does not simulate drive electronics, rotor motion or the cloud. Communication loss and driver fault remain separate concepts; a retained reference request during a fault is not a claim about the physical motor.

## Accepted reporting exception and other differences

Reduced normal reporting, unchanged-value suppression and accounting are the intended exception. Required controls, state meanings, panel behavior and motor behavior still need to match the specified reference/requirements. Finite status/command replies can repeat unchanged values and consume credits.

The requested BEN startup/reset indication is a separate display change. It does not authorize other menu, motor or storage-restoration differences.

Different malformed-command responses and absent migration of original settings/history are **not automatically approved** by the reporting request. The new journal works in the tested save/reload cases but uses a different format; programming erased EEPROM restores C defaults. DP122 is present in legacy status replies but has no write handler in the selected-image dispatch, despite the older workbook.

At total report-budget exhaustion cloud feedback may be deferred. EEPROM credit-reservation failure can also prevent a transmission; neither cause has been observed on the user's board. The ordinary DP cache records successful UART transmission, not confirmed cloud reception. Reopening the app does not guarantee a fresh module query, and query snapshots also use background credits. The 3200 controller-day allowance does not prove the cloud's day boundary/counting or removal of account risk control. WBR3 energy acknowledgments remain unconfirmed.

## Acceptance records and remaining work

See the [main guide](docs/MAIN_REFERENCE.md), [test plan](docs/TEST_PLAN.md), [acceptance record](docs/evidence/EU3_ACCEPTANCE.json), [UI coverage record](docs/evidence/ui_acceptance_coverage.json) and [reference handoff contract](docs/evidence/STATE_CONTRACT.txt). Copies of the audit records retain their original full-workspace paths. They do not imply that all development runners are included in this portable package.

Offline work can continue on the four confirmed mismatch groups. Physical UART/ADC timing, calibration, driver revision/scaling, RTC/power restoration, actual Smart Life feedback, energy acknowledgments and one full day of cloud statistics remain board/cloud checks. The provisional instruction interpreter and bounded tests cannot establish untested paths. Production acceptance requires both completed behavior coverage and the remaining physical/cloud observations.
