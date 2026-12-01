# EU3 BEN5 control firmware

Native C for HT66F2370 / HT-IDE3000. Panel label **bEn5**, Tuya version **5.0.1**. This is a test candidate for the requested menu changes, published on a test branch for board testing.

## Menu changes in 5.0.1

- In the schedule selector, DOWN cycles S1 → S2 → S3 → S1; UP cycles S1 → S3 → S2 → S1.
- OK opens and advances an editor. Its final OK saves that editor and returns to the setup root. Pri, SCHE, Cloc, StoP and Cont keep unfinished values in a draft until that final confirmation.
- SET has no action once a new press begins inside setup. From normal status, the existing three-second SET hold still enters setup; continuing that same hold to ten seconds still performs factory reset.
- The red OFF button cancels an unfinished editor and returns to the setup root. It still stops the pump. Red OFF at the root exits setup; previously confirmed edits remain saved.
- Cont uses `n` for Speed and `P` for Power. Its mode and input are confirmed together on the final OK. AP pairing has a 180-second local display timeout, with earlier exit on a valid connected status or red OFF.

These menu rules intentionally replace the earlier live-edit/final-SET behavior. See [the 5.0.1 board checklist](docs/MENU_5_0_1_RETEST.md).

This candidate retains the BEN5 **din startup fault** correction: startup waits for stable contacts and usable driver status before accepting a held manual demand. The configured Open/Closed STOP remains dominant.

**The reported 4–20 mA bench fault is not yet fixed.** Separate-channel compiled tests pass, so changing calibration or swapping channels would be a guess. A separate ADC diagnostic project/image is supplied to measure what the board actually receives. It is not the operating firmware.

## Open, compile and flash

1. Extract the complete package into a writable folder.
2. Open `EU3_C.pjtx` in HT-IDE3000 and choose Build > Rebuild All.
3. The output is `EU3_C.MTP`, or use [the prebuilt 5.0.1 test image](prebuilt/EU3_C_BEN5_5.0.1.MTP).
4. Load the MTP directly in HOPE3000 for e-Link, target HT66F2370. Confirm programming and verification before operating the pump. No conversion or Python interpreter is needed for the IDE build or MCU.

Normal boot and factory reset show `rE5.` then `bEn5`. Normal boot retains saved settings. To reset, start holding SET from normal status and continue to ten seconds. After a confirmed settings change, allow at least ten seconds before removing power so the deferred save can complete. Unconfirmed drafts must never be included in that save.

## Reporting stays as in BEN4

The higher measurement tolerances, five-minute recovery refresh, ten-minute energy reporting, startup-only time request and persistent **3,200 DP-attempt budget with 1,000 reserved for controls/state/faults** are unchanged. See [the reporting guide](docs/REPORTING_BEN4.md) for thresholds and Tuya platform settings. These are MCU-side bounds; physical cloud counts still require verification against the 3,500/day allowance.

## Test this change

Start with [5.0.1 menu, cancellation and persistence tests](docs/MENU_5_0_1_RETEST.md). Retain the [BEN5 external-contact tests](docs/BEN5_RETEST.md): use the external preset contact and check both STOP Open and STOP Closed, including an active STOP held through startup. The separate `EU3_ADC_DIAGNOSTIC_2026-11-27` package remains an investigation tool.

Use the package's 5.0.1 reports for the exact source and image hashes and validation scope. Earlier 5.0.0 reports are historical evidence, not new results for this candidate. Software tests do not replace board testing. Full reference equivalence remains unproven; the reported current-input fault, other analogue handoff/preset-display differences, Wi-Fi restoration after an already dispatched AP reset, and the deferred programmer verification problem remain open. RS485, bootloader/OTA and motor-driver firmware replacement are excluded.

Start with [the main reference/block diagram](docs/MAIN_REFERENCE.md), [verification scope](VALIDATION.md) and [comparison plan](docs/TEST_PLAN.md). Earlier deliveries remain preserved.
