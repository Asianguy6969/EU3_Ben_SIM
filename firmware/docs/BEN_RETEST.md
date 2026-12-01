# BEN 3.12.0 startup and communication checks

25 November 2026. This build adds the `bEn` startup/reset indication. **It does not fix the app freeze confirmed on r3.11.** Its DP reporting rules are unchanged. These are planned checks, not a record of passed board tests.

## Open or flash this build

Use the complete `deliverables/EU3_C_BEN_3.12.0_2026-11-25` folder or its sibling ZIP. Open [EU3_C.pjtx](../EU3_C.pjtx) in HT-IDE3000 to rebuild, or load [prebuilt/EU3_C_BEN_3.12.0.MTP](../prebuilt/EU3_C_BEN_3.12.0.MTP) directly into HOPE3000 for e-Link. Program and verify the EU3 control board with the established connection settings. No file conversion is needed. The BEN manifest identifies the exact binary and validation reports; r3.11 hashes/counts are historical.

## Ordinary startup: indication only

1. Record a distinctive preset setting and the current mode/source. Wait at least 10 seconds after saving, then power-cycle.
2. Without pressing buttons, expect `rE5.` and all six indicators for 1 second, followed by `bEn` for 1.5 seconds, then normal operation.
3. Check that saved settings remain. The animation must not restore defaults or request Tuya reset/pairing. Normal running/restoration behavior is a separate check, not something this animation changes.
4. Repeat while holding SET or a preset key through the indication. Releasing it must not accidentally select Auto or another action; release all keys before testing a new press. OFF must remain able to stop the controller during the indication.

## Actual factory reset: separate check

Record settings first. Hold SET continuously for 10 seconds. This action restores control defaults and shows the same 1-second `rE5.`/all-indicators stage followed by 1.5 seconds of `bEn`. Held-key release must not start Auto.

Only this actual reset sends the Tuya reset request, so pairing may be required again. RTC, energy records and the MCU report allowance remain preserved. **Wait at least 10 seconds before power cycling.** Completion of the animation is not confirmation that settings have finished saving.

## Optional observations of the existing app freeze

The reported r3.11 behavior is: after about ten mixed controls, app state becomes stale although the motor responds; closing/reopening the panel does not recover it. Power-cycling alone leaves stale state, but the next command temporarily restores updates.

When testing is convenient, use the same board/settings and record exact actions and times. When stale state first appears, stop tapping for **three minutes**. Note whether the app updates by itself; then issue one preset command and record the result. Avoid an intervening reset, re-pair or platform-rule change.

In a separate run, use Power mode and repeat **1 → 2 → 3 → 1 → 2 → 3**, leaving **15 seconds between taps**. Record app selection, physical display and whether the motor responds. Slower taps may still generate several reports per command; this is not a guarantee of staying below a global five-per-minute rule. Different behavior after waiting is evidence about timing, not proof of a particular limiter.

## Information needed from Tuya

- Product PID `rgpbhqstxhof72bg`, tested Device ID and exact WBR3 firmware version.
- Exact **global report-frequency** field and relevant **per-DP** fields: value, time unit, DP ID and blank/unlimited status. Include DP101, 102, 105–107, 113–115, 121, 122, 156 and 157, plus any other constrained DPs. The 3500/day allowance does not answer this question.
- When those rules became active, and whether both Holtek and WBR3 restarted during the recovery observation.
- Sent-command and reported-status logs covering the last working command, first frozen command, quiet interval and next command. Matching Holtek/WBR3 UART capture, if available, distinguishes local sending from module/cloud acceptance.

Tuya documents global and per-DP limits, with either able to restrict reports, and notes that a restart resets its frequency counter. This makes the observed restart pattern consistent with a limiter but does not establish the cause. [Official frequency-limit guidance](https://developer.tuya.com/en/docs/iot/report-limit?id=Ke9cnruoat3ct)

Record `PASS within stated scope`, `FAIL`, or `NOT TESTED`. Successful compilation, a correct startup animation or outgoing UART packets do not establish that the app freeze is fixed or that this firmware is production-ready.
