# BEN 3.14.0: measurement recovery and AP display

26 November 2026. Native C for HT66F2370; panel identity remains `bEn`.
This is a test candidate. Board/cloud acceptance and full r3.04 equivalence remain open.

## Required Tuya settings

The user confirmed DP3/4/5/103/104 are still limited to **20 reports/hour**. Those limits can suppress the permitted fast bursts. They are separate from the 3,500/day allowance.

| Field | Set to |
|---|---|
| Global Report Frequency Limit | Leave blank |
| DP3 I, DP4 U, DP5 P1, DP103 RPM, DP104 P.lvl | **60 times/minute** |
| DP166 energy | **60 times/minute** |
| Existing numeric state/settings DPs 101–141 and 156–165 | **60 times/minute** |
| Error-description strings 142–155 | Keep **5 times/minute** |

These are permitted maxima; changing them does not generate reports. The controller still decides when to send and charges each DP against its persistent daily ledger. DP121 is the selected Stop/1/2/3/Auto state; DP108–110 are stored RPM targets.

Tuya documents rule activation through pairing and an automatic 24-hour refresh. Do not assume a Holtek reflash immediately applies the new WBR3 rules. Record when the rules were changed and allow their application before evaluating cloud updates. [Tuya frequency-limit documentation](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct)

## Firmware changes

- All five measurements get a recovery refresh at the existing nominal **300-second** interval, even when unchanged. Successful UART transmission is not proof of cloud delivery; the former cache could suppress a stable value indefinitely after a downstream loss.
- Changed measurements remain eligible every **5 seconds during a 30-second activity window**, using the existing shared pool of 30 early-report credits, replenished one per 180 seconds. No continuous live stream is enabled.
- When initial Wi-Fi status is missing, the controller makes at most **two network-status requests (`0x2B`) per boot**, five seconds apart after communication is ready. It now accepts the standard one-byte response. No extra acknowledgment is sent for that response.
- Accepted controls while network status is unknown permit a **finite 30-second measurement window**, using the same pacing and allowance. This does not mark the cloud connected, enable energy uploads, or start an endless offline stream. Known disconnected/pairing states do not receive this fallback.
- A failed DP UART transmission starts a **60-second retry delay**. Failed attempts remain charged; pending values are retained. Heartbeat and incoming commands remain processed, and the single startup clock request is retained. With a recovered UART, the next DP retry occurs within 60 nominal seconds; draining several pending fields can take a few seconds longer.
- The AP overlay now clears on validated cloud-connected status after dispatch of the pairing request. OFF clears the overlay, countdown and an unsent pairing request.

The `0x2B` request is optional on some module firmware. Unsupported firmware receives only the two bounded probes; standard `0x03` status handling and finite command feedback remain available. [Tuya Wi-Fi MCU protocol](https://developer.tuya.com/en/docs/mcu-standard-protocol/MCUSDK-wifi-base?id=Kd2bxu84567gk)

## Daily allowance

The persistent cap remains **3,200 attempted DPs per controller RTC day**, leaving 300 below the requested 3,500. Every measurement, command reply, query reply, error description and energy DP is charged individually. The final 1,000 credits remain protected from background reporting. Failed sends, reboot and factory reset do not refund credits; the first valid date does not refill a spent ledger.

Quota exhaustion or failed EEPROM reservations can still defer reporting. No finite daily cap can supply unlimited control feedback. Programming erased EEPROM starts new journals, so repeated complete reflashes are not a valid daily-cap test.

Current host integration simulations: **1,504** reports for a quiet day, **1,647** for noisy steady operation, and **1,774** for continuous analogue activity. A separate stress case stops all DP attempts at **3,200** and retains that limit across journal reload. These are MCU UART counts with mocked peripherals, not measured cloud billing. Confirm the actual Tuya Device Message Statistics total is at most 3,500 over a complete reporting day; cloud accounting, module behavior and the day boundary are not independently verified.

Clock handling is unchanged: one local-time request after five cloud-connected seconds per boot, no periodic DP123 clock upload. Energy remains accumulated locally, normally sent every 600 seconds with acknowledgment handling; ambiguous energy acknowledgments are not blindly replayed.

## AP cancellation limit

Entering AP sends Tuya command `0x05`, which resets Wi-Fi into pairing mode. OFF does not send another reset. Once that request has reached WBR3, clearing the display cannot itself restore the previous connection. Restoration after cancellation is **not implemented or established** for the unknown WBR3 firmware; no documented cancel/restore command was identified. The fix cancels a request still queued locally and exits the AP display after successful pairing. It does not claim to undo an already executed Wi-Fi reset.

## Focused board checks

1. Apply the measurement limits above. Record their activation and the installed 3.14.0 image.
2. Change preset/run state with the app. Compare I/U/P1/P.lvl/RPM over the next 30 seconds. Changing values should update while fast credits remain. After the fast window, allow about five minutes for the normal refresh. The original readings 381.1 V and 25.2 W are not replaced by invented values; the motor telemetry remains the source.
3. Leave stable readings for at least six minutes and check that a fresh measurement report is present. Repeat a controller-only restart while WBR3 stays online if that is part of the normal bench setup.
4. Enter AP and complete pairing: AP should disappear automatically. Press OFF before dispatch in a simulated test to check cancellation of the queued request; ordinary physical cancellation after AP entry is subject to the limitation above.
5. Check the complete cloud reporting day, including controls/reconnects. Keep existing analogue/menu acceptance issues separate; this revision does not claim to fix them.

The existing HOPE programming-verification fault is unresolved and is not fixed by this code revision. The delivery is compiled, with host and compiled-instruction tests; successful physical programming and operation remain separate checks.
