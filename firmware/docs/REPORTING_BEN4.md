# BEN4 (Tuya 4.0.0): change-driven reporting

26 November 2026. Native C for HT66F2370. Startup and factory reset display rE5. then bEn4. This is a bench candidate; physical/cloud acceptance and full reference equivalence remain open.

## Measurement thresholds

Compare the current value with the last successfully transmitted value, not the previous sample. A gradual drift eventually qualifies. A report qualifies at or above both the absolute floor and the relative threshold; percentage comparisons use the magnitude of the last transmitted reading without rounding the threshold down.

| DP | Measurement | Minimum absolute change | Relative change |
|---|---|---|---|
| 3 | Current | 0.10 A | 10% |
| 4 | Voltage | 2 V | 2% |
| 5 | Input power | 5 W | 10% |
| 103 | Actual RPM | 50 RPM | 3% |
| 104 | Actual power level | 5 percentage points | Fixed absolute difference |

For the first four rows, use whichever threshold is larger. At 230 V, the voltage threshold is 4.6 V. At 1,000 W, the power threshold is 100 W. These are initial engineering choices, not thresholds validated against measured pump noise. They affect cloud reporting only, not local measurement, motor control or fault detection.

A qualifying change can report without a preceding button press. Unchanged and below-threshold values are normally suppressed. A confirmed measured running/stopped transition makes current, watts, RPM and power-level feedback eligible even below tolerance; a later zero reading while stopped or a later nonzero reading while running also qualifies, covering separately arriving status/measurement frames. Opposite-direction near-zero noise stays filtered. The voltage threshold is independent of motor running state.

## Timing and budget protection

- Early measurement reports have a minimum nominal five-second gap per DP. Pending changes coalesce to the latest reading.
- Early reports share 30 credits, refilling one every 180 seconds. Controls do not refill or consume this pool. If it is empty, measurements wait for refill or their normal recovery refresh; thresholds alone cannot guarantee the daily allowance.
- Each measurement retains a nominal 300-second recovery refresh, including unchanged values. This can recover from downstream loss because successful UART sending is not cloud acknowledgment.
- Actual command/state/fault feedback retains priority and bypasses measurement tolerances and the early pool. Repeated unchanged companion state is suppressed; the commanded field is acknowledged.
- Every attempted DP, including query replies and failed sends, consumes the persistent daily allowance. The cap remains 3,200 per controller RTC day, with the last 1,000 credits protected from background reporting. Restart, factory reset and learning the first valid date do not refund spending. At total exhaustion further cloud feedback is deferred, while local control continues.
- The cap is an MCU attempt count, not proof of Tuya billing. Validate the actual cloud total below 3,500 over a complete reporting day, including controls and reconnects. Repeated full reflashes erase the included EEPROM payload and are not a valid daily-budget test.

Energy DP166 is an incremental Wh report. All consumption continues accumulating locally. Normal uploads occur every 600 seconds when whole Wh are pending, with one eligible stop flush and existing acknowledgment/uncertainty handling. The old ten-second energy bursts are removed. Sub-Wh amounts are retained; ambiguous increments are not blindly replayed.

Clock behavior is unchanged: one local-time request per boot after five cloud-connected seconds, no periodic DP123 upload. Initial/query/explicit clock edits remain supported. Pairing, missing-status recovery and failed-send backoff from 3.14 are retained.

## Tuya platform settings

These ceilings permit the firmware policy; they do not schedule reports or replace the persistent MCU budget. Change the cloud settings manually, not the DP schema/types.

| Existing DP IDs in supplied configuration | Recommended ceiling |
|---|---|
| 101, 102, 108-112, 116-121, 124-141, 156-165 | 60 times/minute for interactive control/state/settings feedback |
| 3, 4, 5, 103, 104 | 15 times/minute; change the unit from times/hour |
| 166 energy | Keep 5 times/minute; firmware normally sends only every 10 minutes or once on stopping |
| 123 clock | Keep 6 times/hour for startup/occasional clock edits; repeated clock editing may reach this ceiling |
| Global safeguard | Optional 3,400 times/day; reaching it also suppresses control feedback |

If existing legacy DPs 105-107,113-115,122 have separate rules, use 60/minute for their state feedback too. Static error-description strings142-155 can remain 5/minute; actual fault status is DP 158.

Do not apply the earlier proposed 360/day-per-measurement or 180/day-energy limits to this build: it has a shared persistent budget, not those per-DP daily allocations. Such limits can make a field stale for the remainder of a day. The old 20/hour measurement ceiling can suppress qualifying changes despite available firmware credits. A 15/minute ceiling supports the five-second gap with some room for startup/query traffic; heavy queries can still encounter limits.

Tuya documents applying changed rules on re-pairing or automatic 24-hour refresh. Global and individual limits both apply; some query reports are exempt from platform frequency limits and counters can reset on restart. Consequently a global limit alone is not a verified cap on all billed traffic. WBR3 firmware support and loaded rules still need confirmation.

Sources: [Tuya report-frequency rules](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct), [device message statistics](https://developer.tuya.com/en/docs/iot/message-reporting-total?id=Kbuemg6s7vkej).

## Build and first checks

Open EU3_C.pjtx in HT-IDE3000 and choose Build > Rebuild All. Load prebuilt/EU3_C_BEN4_4.0.0.MTP directly in HOPE3000 for e-Link for this exact build; no conversion is required. No board is flashed by the development tools.

1. Power on: rE5. with all six LEDs for one second, then bEn4 for 1.5 seconds. Saved settings remain; ordinary boot does not factory reset.
2. Confirm repeated Stop/1/2/3/Auto and Power/Speed controls acknowledge promptly after the cloud rules have applied. Tolerances must not delay their state feedback.
3. Hold a steady operating point. Small changes should no longer create continuous reports. Then make a significant change; eligible readings should update after the five-second gap if early credits remain.
4. Check low-demand start/stop updates and five-minute stable-reading recovery. Energy should accumulate with normal ten-minute uploads and a bounded stop flush.
5. Record one uninterrupted complete Tuya reporting day with realistic controls, faults and reconnects. Confirm actual billing total is below 3,500 and the app remains useful.

The release verification manifest identifies current host/native results. Prior builds and historical reports are preserved. Known analogue/menu parity issues, physical Smart Life acceptance, restoration of old Wi-Fi after canceling an already dispatched AP reset, and the separate HOPE verification issue are not claimed fixed here. No bootloader/OTA is added.
