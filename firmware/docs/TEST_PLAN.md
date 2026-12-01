# EU3 comparison and test instructions

Documentation revision 4 — 26 November 2026. Candidate: panel bEn / Tuya 3.13.0. Main specification: [MAIN_REFERENCE.md](MAIN_REFERENCE.md). Begin this build with the [3.13 reporting, clock and frequency-setting checks](REPORTING_3_13.md).

This is a planned comparison, not a record of successful board testing. The user does not need to discover the next bugs by trial and error: K01–K04 are already reproduced offline and can be developed without another board test. Real signals, motor behavior and Smart Life/cloud results remain a later test stage.

The app freeze persisted in earlier firmware; the latest user observation is five changes before stale feedback. The supplied configuration shows 20/hour measurement limits and 5/minute limits on several controls; the user states the remainder also use 5/minute. This candidate changes reporting/clock policy, but its physical communication result remains NOT TESTED. Distinguish configured rules from rules confirmed loaded on WBR3. Host C results cannot prove the app freeze is fixed.

## Record before testing

Record the candidate and reference MTP hashes, control-board revision, driver version if known, WBR3 version if known, settings, clock, connected inputs and programmed EEPROM regions. Use the selected ANALOG_PRIMING reference, not an arbitrary older r3.04 file. Compare with the same starting state; old and new EEPROM layouts cannot simply be assumed interchangeable.

For each event record: key/app/contact/signal input, timing, physical display and LEDs, Power/Speed mode, source, preset/Auto, controller run request, normal target, remaining prime, emitted motor command where captured, actual motor observation, app display and stored settings after restart. Keep requested run distinct from measured RPM.

## Offline acceptance procedure

1. Establish expected output from the selected MTP or an explicit user requirement. Document conflicting/incomplete evidence before changing code.
2. Reproduce the complete failing sequence on the old candidate. Check subsequent service calls and recovery, not only the first event.
3. Implement the smallest correction that preserves the surrounding control rules.
4. Build with HT-IDE3000. Execute relevant paths from the newly compiled MTP against the same reference inputs, with peripheral/timing assumptions recorded.
5. Retain the old candidate as a negative control and run adjacent mode/source/Stop/priming cases. PC C tests are supporting evidence, not a substitute for compiler-output checks.
6. Update the acceptance status and exact source/MTP hashes. Package only the claims the evidence supports; keep unresolved cases visibly open.

Audit reports and their development runners are in the full workspace under `analysis/preferred-v2`, `analysis/handoff_oracle_v114`, `analysis/compiled_handoff_v114` and `analysis/r3.11`. The portable package includes release tests/reports and compact historical acceptance records; it does not include the complete instruction-interpreter development workspace. Records under `docs/evidence` retain their original 1.1.3/reference scope.

## Planned board comparison

Run each applicable sequence first on the selected reference, then on the candidate using the same inputs and settings. Use the existing pump test setup and approved programming procedure. Do not create electrical fault conditions merely to satisfy a software test row.

| Test | Sequence | Expected result / acceptance condition |
|---|---|---|
| T01 Startup and link | Save a distinctive setting, wait at least 10 s, power-cycle without touching keys; repeat with a held key | `rE5.` plus all six LEDs for 1 s, then `bEn` for 1.5 s. Retain saved settings; no factory reset or Tuya reset/pairing request. Held-key release must not start Auto. Compare normal motor/link behavior independently. |
| T02 Physical keys | Check top 1/2/3, middle DOWN/OK/UP, bottom SET/OFF | Every key performs its named action. Check the physical scanner, not only logical software inputs. |
| T03 Auto takeover | With source OFF or the configured external Stop cleared, select Auto, then each physical preset; repeat Auto → OFF | Preset exits Auto and selects manual operation. OFF stops and exits Auto per the user requirement. |
| T04 Preset display | Select each preset in both Power and Speed | Show the configured target immediately. After edit expiry, first arrow activates; next changes it. K04 remains a known failure in r3.11. |
| T05 Setup/menu | Hold SET for 3 seconds and release; traverse roots in both directions | Correct root order, glyphs and numeric blinking. Analogue source skips SCHE. |
| T06 Priming | Set target and duration; start; observe expiry; repeat with 0-minute prime | Target/duration and transition to normal demand match reference. Duration is centered as two digits; status arrows do not change presets during prime. |
| T07 Pri editing | Explicit edit then SET; separately test stopped Speed 1500 → UP → 30 s inactivity | Explicit SET retains edit. Recorded reference inactivity restores 1500 and closes editor. K03 remains a known failure in r3.11. |
| T08 Clock | Hold/release OK; edit hour/minute; repeat 12:34 → hour UP → SET | Colon and immediate release; edits/RTC write match. K02 remains a known failure in r3.11. |
| T09 Schedule commit | Run Auto in an active interval; turn that schedule off; finish fields and exit setup | No immediate interval reselection during edit. Reevaluate on final SET. Check the separate live-target behavior. |
| T10 Schedule boundaries | Compare start/end, midnight-spanning intervals, overlaps and invalid clock | Record the exact reference choice; do not invent priority from schedule numbers or treat missing coverage as a pass. |
| T11 Local mode | While running, change Power ↔ Speed through Cont and finish with final SET | Preserve a running request, end old prime and apply correct destination demand. No accidental stop/reprime. Repeat after analogue handoff for K01. |
| T12 App mode | While running, change Power ↔ Speed in Smart Life | Controller stops, prime/selection clear, app shows new mode and Stop. A reacting motor with stale app state fails. |
| T13 Analogue | Set priming duration to 0 to isolate signal conversion. For both sources/modes: no demand, several valid values, Stop, physical 1 resume, app Stop/resume | Enabled no-demand shows 0; disabled shows OFF; resumed target follows signal. Compare lower Speed running range and actual calibration. T06/T14 cover the temporary priming target. |
| T14 Analogue handoff | While running with and without remaining prime, change source to OFF/din; continue services through prime expiry | Retain reference normal demand/request/remaining prime. K01 remains open; this release does not change the failing application rules. Include later local/app mode and explicit Stop/start. |
| T15 Digital inputs | Compare each preset/contact, release and configured Stop for CL/OP/NOT | Reference latch/release and stop rules match. Repeat contact takeover after analogue→din. |
| T16 Display sleep | Let panel blank, then issue an accepted app control | Physical display wakes; app and board state agree. Separate this from heartbeat/query traffic. |
| T17 Save/restart | Change one preset, wait at least 10 s, power-cycle; repeat relevant settings, budget and energy cases | New-format state restores as recorded. After factory reset also wait at least 10 s; animation is not save confirmation. Do not mark original-settings migration passed; it is absent. |
| T18 Communication/fault recovery | Use a controlled protocol test or existing approved diagnostic setup | Compare display, request, transmitted command, remaining prime and recovery separately. Actual driver protection needs its own evidence. |
| T19 Pairing/reset | Separately hold SET continuously for 10 s; retain/release held keys; follow the current main guide | Actual reset restores control defaults, then `rE5.` plus all six LEDs for 1 s and `bEn` for 1.5 s; no accidental Auto from release. RTC, reporting allowance and energy records are preserved. Tuya reset may require pairing again; wait at least 10 s before power-cycle. |
| T20 Tuya traffic | Apply and confirm the 3.13 frequency rules; measure at least one full cloud reporting day, including quiet/running/control/reconnect periods | Actual Device Message Statistics total is at most 3500 while app feedback remains usable. Do not substitute device-log event totals or the MCU's 3200 guard. Verify day boundary and energy acknowledgments. |
| T21 Adaptive measurements | Make one effective preset/target change, watch 30 s, repeat unchanged command, then continue changes/noise | Changed A/V/W/RPM/percent become eligible about every 5 s while fast credits remain; running energy about every 10 s. Identical commands do not extend the window; finite pool prevents continuous fast uploads. Normal eligibility is 300/600 s. Control replies stay prompt. |
| T22 Startup network clock | Capture startup, failed/malformed time reply if using a protocol fixture, reconnect and explicit time set/query | One 0x1C acquisition per MCU boot after five cloud-connected seconds. Valid time reaches local RTC; local schedules keep running. No periodic DP123 or reconnect retry; explicit clock changes/query replies still work. This does not fix K02's menu exit behavior. |
| T23 Energy stop | Run with nonzero measured power, stop, then observe stopped operation and later restart | One eligible pending-energy flush on stop; no continuous stopped upload from stale/nonzero power. Acknowledgment prevents blind increment replay; ambiguous sends pause uploads while local accumulation continues. |

## Tuya diagnosis and information to collect

Use the frequency table in [REPORTING_3_13.md](REPORTING_3_13.md): global blank; DPs 3/4/5/103/104/166 and existing numeric 101–141/156–165 at 60/minute; catalogue strings 142–155 may remain 5/minute. Record old/new rules and when they applied. Tuya documents re-pairing or automatic 24-hour refresh for activation; ordinary restarting is not sufficient evidence. Avoid additional rule edits or repeated factory resets during the comparison.

After activation, perform ten distinct preset/Stop/Auto selections and compare every app update with actual controller state, including selections after the fifth. If it becomes stale, record timestamps, pause 90 seconds without rebooting, then issue a different selection. Capture its sent command and reported DP121/101/102. The observation may support frequency limiting, but a successful changed-rule retest and matching reports are stronger evidence.

- WBR3 firmware version and the tested device's Device ID; product PID is `rgpbhqstxhof72bg`.
- For T12, sent and reported DP102, DP121 and DP101 values with timestamps, plus visible app state. Reported state must agree with the controller after the command.
- Per-DP daily reporting counts, device total, configured report limits and cloud day boundary.
- Exact global report-frequency field and every relevant per-DP field, including value, unit (per minute/hour/day), DP ID and whether blank; especially check DP101, 102, 105–107, 113–115, 121, 122, 156 and 157. Record the applied rule/version and when it took effect. The stated 3500/day allowance is not this configuration.
- Sent and reported logs spanning a working command, the first frozen command, the optional 90-second pause and the next command; if captured, the corresponding Holtek/WBR3 UART traffic. Record whether only the MCU or both MCU and WBR3 were power-cycled.
- Energy acknowledgment behavior for DP166; distinguish acknowledged increments from uncertain sends.

Mark the earlier observed app freeze as FAIL and 3.13 communication resolution as NOT TESTED until observed. Billed-message totals remain unverified. Do not change DP enum meanings, remove state replies or declare the issue resolved just because local packet tests pass. Existing adaptive PC integrations report 1647 noisy steady and 1774 sustained-activity DP attempts/day; a separate core model reports 68 quiet. These modeled counts are not the board/cloud result requested by T20.

## Result format

Use `PASS within stated scope`, `FAIL`, or `NOT TESTED`. For a failure, record starting state, exact actions, reference output, candidate output and logs/photos if available. An unavailable observation is not a pass. Model results, compiled comparisons and physical observations must remain distinguishable.

Release acceptance requires resolving known differences in the claimed scope, binding reports to the exact source/binary, and completing the outstanding board/cloud checks before production. Bounded responsive reporting, startup clock acquisition and the explicitly requested BEN startup/reset indication are the requested changes; altered storage restoration, malformed-command policy or control transitions require explicit review rather than being hidden inside those exceptions.
