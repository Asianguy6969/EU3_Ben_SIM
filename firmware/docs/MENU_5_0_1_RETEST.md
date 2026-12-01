# BEN5 5.0.1 menu and persistence board checklist

Historical 5.0.1 checklist, preserved for that candidate. For current SET Cancel/Back and red OFF behavior, use [MENU_5_0_2_RETEST.md](MENU_5_0_2_RETEST.md). The inactive-SET and red-OFF-to-root expectations below do not apply to 5.0.2.

Test candidate, 1 December 2026. Panel `bEn5`, Tuya version `5.0.1`, HT66F2370. Record the tested MTP SHA-256, board/driver version, input wiring and results. This checklist defines board observations still needed; it does not report completed hardware tests. Use the test branch image `prebuilt/EU3_C_BEN5_5.0.1.MTP` and retain the previous working image for comparison.

## Navigation and button roles

1. From normal status, hold SET for three seconds and release at Pri. UP cycles Pri → SCHE → Cloc → StoP → Cont → Pri; DOWN reverses it. Analogue input sources skip SCHE.
2. Open SCHE. Check DOWN: S1 → S2 → S3 → S1 and UP: S1 → S3 → S2 → S1. In particular, DOWN at S3 must show S1, and UP at S3 must show S2.
3. In the root and every editor, try a new short SET press and a new long SET hold. Neither should navigate, save, cancel, select Auto or perform factory reset. Start the separate factory-reset check from normal status: one continuous SET hold enters setup at three seconds and resets at ten seconds.
4. In every editor, OK advances to the next field. The final OK saves that editor and returns directly to its setup root label. This includes SCHE: final OFF-minute OK returns to SCHE, rather than S1/S2/S3.
5. Red OFF inside an editor or the S1/S2/S3 selector returns to the root. Red OFF at the root returns to normal status. In all cases it retains the physical pump-stop action.

## Save and cancel each editor

Run each row in both Power and Speed where applicable. First record the committed values. Change at least two fields where possible and pause between fields. Verify the live control settings retain their committed values until the final OK.

| Editor | Final confirmation | Cancellation check |
|---|---|---|
| Pri | Target OK, duration OK; both become committed together | Red OFF at target or duration retains both old values; shared duration remains consistent between Power and Speed |
| SCHE | Enable, target, ON hour/minute, OFF hour/minute; last OK saves the entire selected schedule | Cancel at each of the six fields; all six fields retain their old values and other schedules are unchanged |
| Cloc | Hour OK, minute OK | Cancel at either field; edited hour/minute must not request a clock write; the real clock may continue advancing normally |
| StoP | CL/OP/NOT OK | Cancel after an arrow; old stop-contact configuration remains effective |
| Cont | `n` = Speed / `P` = Power, OK, input, OK | Cancel at mode or input; both committed mode and input remain unchanged |

After each cancellation, reopen the same editor and confirm its displayed values come from current committed settings. Save one editor, then cancel a different editor: the first editor's confirmed changes must remain. Confirm target ranges remain Power 5–100% and Speed 1000–2850 RPM, and priming duration remains 00–10 minutes.

## Deferred save and power cycling

1. Commit a small, identifiable change in one editor. Immediately enter a different editor and change draft values, leaving it unfinished for more than ten seconds. This deliberately allows an already pending save to run while a draft exists.
2. Cancel the draft, allow the normal save delay, and power-cycle. The first committed change must survive; every cancelled value must retain its previous value. Red OFF may persist a stopped/analogue-disabled state; that must not publish unrelated draft fields.
3. Repeat with an unrelated app or preset action creating pending settings changes before opening the editor. While its save is pending, adjust the draft and leave it open beyond the save delay. Reboot without final OK. The draft must not have leaked into EEPROM.
4. Confirm a complete editor with final OK, wait at least ten seconds, and power-cycle. Its new values must survive. A power cut before the deferred save completes is not proof of a failed confirmation.

## Stop and ongoing control

1. With a running manual preset, edit each menu and press red OFF. Confirm the motor request stops, the unfinished draft is discarded and the root appears. A second red OFF exits setup without restarting.
2. Repeat with Auto and with each analogue source. Analogue OFF must disable input permission; no subsequent cancel/exit may restore permission or restart the pump by itself.
3. Check configured external STOP Open and Closed while setup is open and after final OK. An active external STOP must remain dominant. Retain the held-contact startup tests from [BEN5_RETEST.md](BEN5_RETEST.md).
4. During an unfinished schedule, verify editing does not publish new enable/target/times or switch to a draft interval. After confirmation and leaving setup, check the actual scheduler behavior and physical stop separately.
5. Confirm a local Cont mode change with a running request and with a stopped request. Check retained local-mode behavior, input handoff and external-stop priority. An app mode change remains a separate stop-and-exit path; it must not commit an unfinished local draft.

## AP pairing: 180-second display window

1. From normal status, hold both arrows for approximately five seconds. Start timing when AP appears. With no connected status, AP should remain at 179 seconds and expire at 180 seconds.
2. A valid connected status after the request is dispatched should end AP early. A stale connected status before dispatch must not cancel the new request.
3. Red OFF must cancel AP and an unsent pairing request while stopping the pump. It cannot restore credentials after WBR3 has already executed a Wi-Fi reset.
4. Keeping both arrows held after success/timeout must not repeatedly request pairing. Release and press again to start another request.

Record pass/fail and observed values for every group. Board programming/verification, the reported 4–20 mA fault, Smart Life feedback and daily cloud counts remain separate checks.
