# BEN5: external digital contact startup and current-input investigation

Firmware: panel bEn5 / Tuya 5.0.0, 27 November 2026. This is a bench candidate.

## 1. Reproduce the reported din sequence

Use `Cont = din`. The green control in this test is the **external preset-1 input**, held active before power returns, not a button on the EU3 panel or in Smart Life.

1. Set STOP to `OP` (Open). Save settings and wait at least ten seconds.
2. With the STOP input permissive (closed for OP), operate and stop the pump using the external controller as before.
3. Remove pump power. Set/hold external preset 1 active. Restore power while it remains active.
4. After the motor-driver communication becomes ready and the input is stable, the pump should take preset 1 without requiring a release/repress. Priming may apply if configured.
5. Repeat with external STOP active at startup (open for OP). The pump must stay stopped despite preset 1. Make STOP permissive with preset 1 still held: the normal debounced request should then be accepted.
6. Repeat with STOP `CL` (Closed): closed means STOP active; open means permissive.
7. After a successful start, press the panel OFF button while the external preset remains held. It should remain stopped until a new qualifying external contact change or permitted user command; repeated scans must not continuously override OFF.

Also check presets 2/3 and normal power cycling with no external preset selected. `NOT` has its existing maintained-contact semantics; it is covered in software regression but is not a substitute for CL/OP.

## 2. 4–20 mA remains an investigation

The working reference and rewrite both use AN12 for the current path and AN13 for voltage. Current conversion/filter/target tests with independently supplied ADC counts pass in the existing BEN4 compiled image. This does **not** establish the electrical values on your board or explain your zero reading.

Use the separate `EU3_ADC_DIAGNOSTIC_2026-11-27` project/image and its README. Record both displayed raw channels at 0 mA, 4 mA, 12 mA and 20 mA with the original wiring. Raw counts are 0–4095, not milliamps or RPM. Please return a table with columns `Applied current | I12 raw | U13 raw`.

The diagnostic requests STOP and has no Tuya report or settings-write path. It is not an operating firmware. Restore BEN5 or the known working reference after collecting readings. Do not interpret this diagnostic as a successful 4–20 mA fix.

## 3. Reporting

No reporting rules were changed in BEN5. Retest app control feedback and daily Tuya counts using the existing BEN4 settings. A software quota test is not a measured cloud-billing result.
