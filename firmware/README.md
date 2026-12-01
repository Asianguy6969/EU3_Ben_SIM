# EU3 BEN5 control firmware

Native C for HT66F2370 / HT-IDE3000. Panel label **bEn5**, Tuya version **5.0.0**.

This release fixes a reproduced **din startup fault**: a preset contact held before power-on could be consumed while the motor driver was still unavailable, then ignored after it became ready. Startup now waits for stable contacts and usable driver status before accepting a manual demand. The configured Open/Closed STOP remains dominant. Normal post-startup contact/override behavior is retained.

**The reported 4–20 mA bench fault is not yet fixed.** Separate-channel compiled tests pass, so changing calibration or swapping channels would be a guess. A separate ADC diagnostic project/image is supplied to measure what the board actually receives. It is not the operating firmware.

## Open, compile and flash

1. Extract the complete package into a writable folder.
2. Open `EU3_C.pjtx` in HT-IDE3000 and choose Build > Rebuild All.
3. The output is `EU3_C.MTP`, or use [the prebuilt BEN5 image](prebuilt/EU3_C_BEN5_5.0.0.MTP).
4. Load the MTP directly in HOPE3000 for e-Link, target HT66F2370. Confirm programming and verification before operating the pump. No conversion or Python interpreter is needed for the IDE build or MCU.

Normal boot and factory reset show `rE5.` then `bEn5`. Normal boot retains saved settings; SET held for ten seconds performs the existing factory reset. After changing settings, allow at least ten seconds before removing power so the deferred save can complete.

## Reporting stays as in BEN4

The higher measurement tolerances, five-minute recovery refresh, ten-minute energy reporting, startup-only time request and persistent **3,200 DP-attempt budget with 1,000 reserved for controls/state/faults** are unchanged. See [the reporting guide](docs/REPORTING_BEN4.md) for thresholds and Tuya platform settings. These are MCU-side bounds; physical cloud counts still require verification against the 3,500/day allowance.

## Test this change

Follow [BEN5 test instructions](docs/BEN5_RETEST.md). Use the external preset contact, not the panel key or app. Check both STOP Open and STOP Closed, including an active STOP held through startup. The diagnostic image and its instructions are in a separate package named `EU3_ADC_DIAGNOSTIC_2026-11-27`.

The source and prebuilt image include release-specific verification reports. Software tests do not replace board testing. Full reference equivalence remains unproven; the reported current-input fault, known analogue handoff/menu differences, Wi-Fi restoration after an already dispatched AP reset, and the deferred programmer verification problem remain open. RS485, bootloader/OTA and motor-driver firmware replacement are excluded.

Start with [the main reference/block diagram](docs/MAIN_REFERENCE.md), [verification scope](VALIDATION.md) and [comparison plan](docs/TEST_PLAN.md). Earlier deliveries remain preserved.
