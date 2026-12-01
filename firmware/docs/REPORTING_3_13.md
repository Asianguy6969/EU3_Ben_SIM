# BEN 3.13.0 reporting and clock guide

26 November 2026. Panel identity stays `bEn`; Tuya software version is `3.13.0`. This is a test candidate, not a claim of full baseline equivalence or production acceptance.

## What the app can show

This version provides **short fast updates after effective control changes**, followed by slower background measurements. It cannot provide continuous five-second cloud readings all day within 3,500 messages: even one combined cloud message every five seconds would be 17,280/day. The physical pump's control loop and local display are not slowed by cloud-report intervals.

| Information | Firmware behavior |
|---|---|
| DP3 current, DP4 voltage, DP5 electrical power, DP103 RPM, DP104 percent | Latest changed value; normally eligible every 300 seconds per DP |
| Same measurements during a fast window | Changed values eligible every 5 seconds, while extra-report credit remains |
| DP166 energy | Accumulate Wh locally; normally report an increment every 600 seconds when nonzero |
| Energy during a fast window | Eligible every 10 seconds while running, subject to the same extra-report pool and successful acknowledgment handling |
| Stopping | One eligible pending-energy flush; stale nonzero power while stopped does not trigger a continuous flush loop |
| Controls, mode, selection, state and actual faults | Prompt finite replies/changes; no five-minute telemetry delay |
| DP123 clock | Initial valid value and explicit query/clock-setting replies; no periodic clock upload |
| Full status and error descriptions | Necessary initial/reconnect/query snapshots; overlapping outstanding requests share a snapshot |

Intervals use the MCU's nominal one-second work cadence. Actual UART send times have scheduling phase variation and depend on controls, pending snapshots, network state and available credits. They are eligibility intervals, not promises that unchanged values are retransmitted.

A change in effective mode, input source, selected preset, run request or target opens a 30-second fast window. This includes applicable app, button and analogue changes. Repeating the same effective command still gets a command reply but does not extend the window. Merely opening the app is not treated as a confirmed activity signal. This release does not negotiate the optional module-specific panel-open query feature.

Extra early measurements and energy share **30 fast credits**, replenished by **one credit per 180 seconds**, up to 30. Controls cannot instantly refill this pool. Persistent activity therefore cannot maintain a five-second stream indefinitely. Exhausting fast credits returns measurements to their normal eligibility intervals; it does not stop control acknowledgments. The pool is RAM state; reboot resets it, while the separate persistent daily allowance remains enforced.

A burst updating all five measurements can use the entire fast pool. Refilling from empty takes 90 minutes without additional early reports; individual credits become available every three minutes. Fast updates after every command are therefore not guaranteed.

## Startup clock acquisition

Once the module reports cloud-connected state, the MCU waits five seconds and sends one standard local-time request (`0x1C`) per MCU boot. It accepts one valid successful reply, checks calendar/time/weekday fields, and writes the board's battery-backed RTC. Unsolicited, malformed and duplicate replies cannot replace the clock.

There is no periodic network-time request, reconnect retry, or blind retry after an ambiguous UART send. If the request receives no usable reply, the existing local RTC is retained; an invalid local RTC stays invalid until explicitly set or a subsequent boot obtains time. Battery charging remains disabled. This does not add automatic daylight-saving/time-zone changes while the MCU remains powered.

Getting the time is separate from uploading clock DP123. The local RTC is still serviced for schedules and the physical clock display. Explicit app/local clock editing is retained, including its already-known menu-parity limitation. Startup synchronization does not fix that separate menu issue.

## Daily allowance

All attempted MCU DP reports, including queries, command replies, energy and error descriptions, share **3,200 credits per controller RTC day**. Every DP is counted conservatively, even if included in a combined frame. Failed or ambiguous UART attempts keep their charge.

The final **1,000 credits** are reserved for controls/state/faults; background telemetry, energy, catalogues and full snapshots can consume at most **2,200**. Reboot and factory reset do not refill the journal. First acquiring a valid date binds it to existing spending instead of granting a second allowance. A valid later RTC date renews the day; a backwards date does not. Programming erased EEPROM starts new journals, so repeated full reflashes are not a valid daily-budget endurance test.

A finite hard ceiling cannot guarantee unlimited app feedback. At total exhaustion, local controls and heartbeats continue but cloud replies can be deferred. The reserve reduces the likelihood; it does not eliminate that limit. Frequent reconnects/queries also consume background allowance.

The 3,200 MCU counter is **not proof of a 3,500 maximum billed cloud total**: module retries/cache behavior, applied platform rules, the account's counting method and day boundary must be checked. A full Tuya reporting day is required for acceptance. Do not rely on these rules to remove existing account risk control automatically.

## Tuya Report Frequency Limit settings

These settings permit the firmware's bounded bursts and control replies. They are ceilings, not periodic send instructions. Apply them to this test firmware and record the change time and tested device.

| Setting / DP IDs | Value | Unit |
|---|---:|---|
| Global Report Frequency Limit | Leave blank | No global frequency rule |
| Measurement DPs 3, 4, 5, 103, 104 | 60 | times/minute |
| Energy DP166 | 60 | times/minute |
| Numeric state/configuration DPs 101–141 and 156–165 that exist in this product | 60 | times/minute |
| Error-description strings 142–155 | Can remain 5 | times/minute |

The numeric range includes **DP121, the selected Stop/1/2/3/Auto state**, and legacy selector DP122. DP108–110 are stored RPM preset targets, not that selector. It also includes 101 (requested run), 102 (Power/Speed), legacy preset indicators 105–107/113–115, and source/analogue permission 156/157. DP123 is included so explicit clock changes and query replies are not suppressed; do not set it to one report/day. Configure only DPs actually present; do not create new DPs or change types/enum meanings.

The old 20/hour measurement limits would suppress a fast burst after their hourly allowance was used. The old 5/minute selector/state limits are a strong suspect for the reported five-change app freeze. This version and these settings still require a measured retest; no cloud settings have been changed automatically.

Tuya documents that rules apply when the device is paired again or through its automatic 24-hour rule refresh. An ordinary power cycle is not documented as sufficient to fetch new rules. Wait for application or re-pair a test unit using the established procedure before comparing results. Re-pairing is separate from reflashing and may change device/account state.

## Checks before acceptance

1. Record exact MTP hash, software version, Device ID, applied rules and time zone. Keep the preferred reference image available.
2. Confirm `rE5.` then `bEn` at startup, retained settings and normal local operation. This banner is not a factory reset.
3. With applied limits, perform ten distinct preset/Stop/Auto changes. Each effective command must be reflected in the app, including changes after the fifth tap. Capture sent and reported DP121/101/102 if a mismatch appears.
4. Make one effective preset/target change and watch A/V/W/RPM/percent for about 30 seconds. Changed values should become eligible on the fast cadence. Repeated unchanged commands must not restart an endless stream. After continued activity consumes fast credits, expect slower measurement updates while control replies remain prompt.
5. Check nonzero kWh increments, the module's energy acknowledgment, one final stop flush and continued stopped operation. An ambiguous energy acknowledgment pauses further increments rather than blindly double-uploading; local accumulation continues.
6. Capture one startup `0x1C` request after cloud connection; verify correct local clock/schedules, no periodic DP123 reports, and no repeat acquisition on network reconnect. Check explicit clock-setting and status queries independently.
7. Run through one complete **Tuya** reporting day with normal operation, controls and reconnects. Check Device Message Statistics and per-DP counts, not the sum of every device-log event. Accept only if actual total is at most 3,500 and state feedback remains usable.

Host integration checks use real C application, settings, Tuya, RTC and EEPROM-journal code with mocked physical interfaces. Recorded simulations: noisy steady running **1,647** DP reports/day, continuous analogue target activity/noise **1,774**, and quiet stopped behavior **68** in the separate core model. The adaptive integration tests also exercise the finite burst pool, prompt commands, energy stop handling, 2,200/1,000 allowance split, 3,200 wire-attempt ceiling, reboot retention and startup-only time. They do not execute WBR3, Smart Life, the cloud or motor electronics. Consult release-specific native-build reports separately; these counts are not billed cloud totals.

## Sources and evidence scope

- [Tuya report-frequency configuration and activation timing](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct)
- [Tuya Device Message Statistics](https://developer.tuya.com/en/docs/iot/message-reporting-total?id=Kbuemg6s7vkej)
- [Tuya Wi-Fi MCU protocol](https://developer.tuya.com/en/docs/mcu-standard-protocol/MCUSDK-wifi-base?id=Kd2bxu84567gk)

The user's partial settings screenshot and statement that remaining DPs use 5/minute are configuration evidence, not proof of the rules currently loaded on every WBR3. The 08:37–09:39 export contained 316 Report rows, including 185 around resets/reconnections; those observations belong to the earlier test firmware. Historical BEN 3.12/r3.11 results remain historical. No complete reference equivalence, physical app-freeze resolution or production readiness is claimed.
