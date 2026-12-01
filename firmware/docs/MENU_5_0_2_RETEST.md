# BEN5 5.0.2 SET Cancel/Back board checklist

Test candidate, 1 December 2026. Panel `bEn5`, Tuya version `5.0.2`, HT66F2370. Test branch: `codex/ben5-set-cancel`, based on 5.0.1; no merge into main is implied. Record the MTP SHA-256, board/driver versions, input wiring and observations. Use `prebuilt/EU3_C_BEN5_5.0.2.MTP` and preserve the previous working image. These are required board checks, not completed hardware results.

## Button contract

| Location/action | Expected result |
|---|---|
| SET press/release in an editor or S1/S2/S3 picker | On release, discard the unfinished editor; return to its setup root label; issue no Stop command |
| SET press/release at the setup root | On release, exit to normal status and release the menu hold; normal control resumes |
| Final OK in an editor | Commit that editor; return to its root label |
| Red OFF from any editor, picker or root | Stop the pump, discard the unfinished editor and exit directly to normal status |
| Short SET begun in normal status | Select Auto when permitted; analogue control retains its existing restriction |
| Continuous SET hold begun in normal status | Enter setup at three seconds; continuing the same hold to ten seconds performs factory reset |

Cancel/Back has one action on SET release, based on the screen where the press began. A new SET hold begun inside setup must not become a factory-reset or Auto gesture. A preset, app-mode exit or red OFF must invalidate its pending release. SET cancellation must not restore a stale settings snapshot over an unrelated app change. Previously confirmed editors remain committed.

## Navigation, Save and Cancel

1. Enter setup from normal status with a three-second SET hold, then release. The entry release must leave Pri visible. UP cycles Pri → SCHE → Cloc → StoP → Cont → Pri; DOWN reverses it. Analogue sources skip SCHE.
2. In SCHE, DOWN cycles S1 → S2 → S3 → S1; UP cycles S1 → S3 → S2 → S1. SET from the picker returns to SCHE without issuing Stop.
3. For every field in the table below, change a draft value, press and release SET, and verify the root appears with the committed settings unchanged. Reopen the editor and check it loads current committed values. Repeat in Power and Speed where applicable.
4. Repeat each editor with final OK. Only the final OK publishes the changes, and it returns directly to the root. Confirm one editor, then cancel a later editor; the confirmed changes must remain.

| Editor | Steps and final save | Values that must remain uncommitted before final OK |
|---|---|---|
| Pri | Target OK, duration OK | Target and shared Power/Speed duration |
| SCHE | Enable, target, ON hour/minute, OFF hour/minute; final OFF-minute OK | All changed fields of the selected schedule; other schedules remain unchanged |
| Cloc | Hour OK, minute OK | Edited hour/minute; cancellation must not request an RTC write, while the real clock continues normally |
| StoP | CL/OP/NOT OK | The stop-contact setting |
| Cont | `n` = Speed / `P` = Power, OK, input, OK | Mode and input source |

## Held keys and simultaneous keys

1. In every editor and the schedule picker, hold a newly pressed SET for more than ten seconds. It must stay on that screen while held, then cancel once to the root on release. It must not save, reset or exit a second level.
2. At the root, hold a newly pressed SET for more than ten seconds. It must stay at the root while held, then exit once to normal status on release. The same gesture must not select Auto, reenter setup or factory-reset. A fresh press after release should again have its normal-status meaning.
3. Press SET together with OK or an arrow while editing. Verify that cancellation cannot confirm or adjust a discarded editor, and no repeated gesture appears after release.
4. Press red OFF with SET, OK, a preset or both arrows. Red OFF must still stop and exit, with no later key in the same press reopening an editor, selecting Auto, restarting demand or requesting pairing. Hold SET in an editor, exit with a permitted preset or app-mode change, then release SET: that obsolete release must have no action.
5. Start the separate factory-reset check from normal status: one uninterrupted SET hold enters setup at three seconds and resets at ten seconds. Ordinary menu cancellation must not take that path. After the acknowledgement finishes and all keys are released, an immediate fresh SET press must work; an extra idle pause must not be required to rearm it.

## Control while cancelling and leaving setup

1. With a running manual preset, cancel an unfinished Pri/SCHE/Cloc/StoP/Cont edit using SET. It must not issue Stop or clear the run selection. SET again at the root exits setup without issuing Stop.
2. Repeat in Auto and with both analogue sources. Cancelling to the root retains setup's existing hold; leaving the root releases it. Normal schedule/input processing may then change the target or run request. Verify this resumption separately from an explicit Stop command.
3. With the pump stopped, use SET Cancel/Back. It must not select Auto or enable analogue permission merely because the button is released after exiting. Existing control events and scheduler behavior still apply normally.
4. Repeat all screens using red OFF. It must stop and exit directly to normal status in one press. Analogue OFF disables input permission. Unfinished values must remain discarded.
5. Check external STOP Open and Closed during setup and after save/cancel/exit; it must remain dominant. Retain the [BEN5 held-contact startup checks](BEN5_RETEST.md). An app mode change or a permitted preset exit must discard an unfinished local draft without committing it.

## Deferred save and power cycling

1. Commit one identifiable settings change. Immediately enter another editor and alter a draft. Leave that editor open for more than ten seconds so the unrelated pending EEPROM save can run.
2. Cancel with SET, exit the root with a separate SET press, and power-cycle. The committed change must survive and every cancelled field must retain its prior value. Repeat without final OK and reboot directly from the unfinished editor.
3. Repeat with an app or preset action creating pending settings changes before opening the editor. Verify the save contains those committed changes, never the unfinished draft.
4. Repeat cancellation with red OFF. The stopped/analogue-disabled state may be saved; draft fields must not be saved with it.
5. Confirm a complete editor with final OK, wait at least ten seconds, and power-cycle. Its new values must survive. Cutting power before the deferred save completes is not a failed final-OK test.

## Retained behavior

Check the 180-second AP window: AP remains at 179 seconds and expires at 180 without a connection; valid post-dispatch connected status exits early; red OFF cancels AP and an unsent request while stopping. This cannot restore credentials after WBR3 already executed a Wi-Fi reset. Retain the Power 5–100%, Speed 1000–2850 RPM and priming 00–10 minute ranges, schedule wrap directions and bEn5 boot/reset display.

Record observations for every group. Physical programming/verification, the reported 4–20 mA fault, Smart Life feedback and daily cloud counts remain separate checks.
