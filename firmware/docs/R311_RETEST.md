# Focused r3.11 retest

25 November 2026. Image: `prebuilt/EU3_C_r3.11.MTP`. Panel version: **r3.11**; Tuya version: **3.11.0**. This is a test release. The app freeze's cause is still unconfirmed; passing local packet tests is not proof of cloud acceptance.

## Factory-reset indication

1. Record settings first. With the established test setup, hold SET continuously for 10 seconds. Setup appears at 3 seconds; continue holding.
2. At reset, expect **all six indicator LEDs** and **`rE5.`** for about 1 second, followed by **`r3.11`** for about 1.5 seconds. The dot belongs after 5 in the reset text and after 3 in the version text.
3. Keep SET held through the sequence, then release it. It must not select Auto or repeat the reset from that same hold. The normal display should return without a stuck reset overlay.
4. Leave power on for **at least 10 seconds after reset** before power cycling and checking saved defaults. The animation does not mean the EEPROM save has completed.

Factory reset restores control settings. It preserves the MCU report allowance, energy records and RTC; it does not grant a new daily message budget. The Tuya reset request can require pairing again. Confirm the app reconnects before the following test.

## Repeat the app problem consistently

Use Power mode, zero-minute priming and source OFF, or digital input with the configured external Stop cleared. Record the pre-test settings so they can be restored. Fully power-cycle after programming, reconnect Smart Life, and allow initial status synchronization to finish.

In Smart Life press the preset buttons in this exact 20-command order, pausing about 2 seconds between taps:

`1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2`

For every tap record the app's selected preset/value and the physical display. Record the first command number at which they disagree, whether the motor still reacts, and the time. If the app freezes, stop tapping, wait 90 seconds and observe whether it updates; then try one more preset. Recovery after waiting is useful evidence, not proof of a specific limiter.

Then test Stop, preset 1, Auto, preset 2 and Stop. While running in Power, change to Speed in the app: the controller must stop and the app must show Speed and Stop. After the physical display sleeps, send a control and check it wakes. Record each result separately.

The firmware fix also covers legacy preset commands when the MCU missed the earlier WBR3 status handshake: effective selector/run and changed preset indicators now report, rather than only echoing the clicked boolean. Ordinary app testing cannot confirm that internal condition by itself; local/native tests cover it. Do not disconnect live wiring to manufacture it.

## Information for Tuya Support

For PID **`rgpbhqstxhof72bg`**, obtain the tested Device ID, WBR3 firmware version, timestamped sent/reported DP records and actual **global plus per-DP report-frequency rules**. Include DP121, DP101, DP102 and the preset booleans actually sent by the panel (105–107 or 113–115).

Tuya documents that either a global limit or a DP-specific limit can restrict reports. A configured 5/minute rule is a possible cause of repeated-control feedback stopping, but this product's active rules have not been inspected. Ask Support to verify the applied configuration and explain whether a report was suppressed; do not remove limits blindly. [Official Tuya frequency-limit guidance](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct)

The MCU still caps reporting at 3400 attempts per controller RTC day, with 200 reserved credits for commands/state/faults. This release reduces redundant unchanged companion reports; it does not bypass cloud limits or remove account risk control. The broader [test plan](TEST_PLAN.md) and known issues in the [main guide](MAIN_REFERENCE.md) remain applicable.
