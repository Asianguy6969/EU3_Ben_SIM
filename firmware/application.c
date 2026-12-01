#include "include/eu3.h"

static u8 last_contacts = 0xff;
static u8 contact_count, contact_presets, contact_kind, contact_boot_pending;
static u8 analog_waiting, auto_waiting, menu_hold, held_schedule, held_running;
static u16 analog_demand;
void app_init(void)
{
    last_contacts=0xff;
    contact_count=contact_presets=0; contact_kind=0xff;
    contact_boot_pending=1;
    application.external_stop=0;
    analog_waiting=auto_waiting=menu_hold=held_schedule=held_running=0;
    analog_demand=0;
}

void app_reset_contact_cache(void)
{
    /* Native DP16517E9/17EB invalidates both accepted ports, including
       an unchanged stop-kind request. The debounce counter is preserved. */
    last_contacts=0xff;
}

void app_set_menu_hold(u8 enabled)
{
    /* Preferred0182.1/65E9 holds interval selection while setup is open.
       Targets remain live (1C4D..1CD7) and FB prime continues counting down.
       Releasing the menu does not insert an extra scheduler execution. */
    if(enabled && !menu_hold) {
        held_schedule=application.active_schedule;
        held_running=settings.selected==SELECT_AUTO && application.motor_requested;
    }
    menu_hold=enabled!=0;
}

/* Exact supplied-image calibration: EEPROM90..97, loaded at7273..729D.
   These constants describe the selected board image, not a new calibration
   measurement. The small corrections reproduce its three-byte float
   intermediates; all4096 ADC values were compared with native26F7/2775. */
#define CAL_I_4MA 806
#define CAL_I_16MA 3199
#define CAL_I_20MA 3958
#define CAL_V_10V 4093
static const u16 voltage_up[]={1453,1629,1674,1981,2157,2333,2378,2509,2685,2730,2861,
    2906,3037,3213,3258,3348,3389,3565,3655,3786,3917,3962};
static const u16 current_up[]={1141,1143,1145,1147,1488,2170,2172,2499,2501,2503,2505,
    2507,2509,2511,2513,2515,2836,2838,2840,2842,2844,2846,2848,2850,2852,2854,2856,
    3171,3173,3175,3177,3179,3181,3183,3185,3187,3189,3191,3193,3195,3197,3421,3643};
static const u16 current_down[]={3292,3514,3533,3588,3736,3810,3829};
static const u16 percent_down[]={616,808,1240,1288,1416};
static const u16 rpm_up[]={1287,1511,1575,1607,1703,1735,1831,1927,1959};
static const u16 rpm_down[]={1264,1488};
static u8 contains(u16 value, const u16 *values, u8 count)
{
    u8 i;
    for(i=0;i<count;++i) if(value==values[i]) return 1;
    return 0;
}
static u16 voltage_from_adc(u16 raw)
{
    u16 value;
    if(raw>4095) raw=4095;
    value=(u16)((u32)raw*1000UL/CAL_V_10V);
    return value+contains(raw,voltage_up,22);
}
static u16 current_from_adc(u16 raw)
{
    u16 value;
    if(raw<=CAL_I_4MA) return 400;
    if(raw>=CAL_I_20MA) return 2000;
    if(raw<=CAL_I_16MA)
        value=400+(u16)((u32)(raw-CAL_I_4MA)*1200UL/(CAL_I_16MA-CAL_I_4MA));
    else value=1600+(u16)((u32)(raw-CAL_I_16MA)*400UL/(CAL_I_20MA-CAL_I_16MA));
    return value+contains(raw,current_up,43)-contains(raw,current_down,7);
}
static u16 analog_target(u8 mode)
{
    u16 value, target, start, stop;
    if(settings.input==INPUT_VOLTAGE) {
        value=application.analog_mv/10; start=36; stop=32;
    } else {
        value=application.analog_ua/10; start=455; stop=448;
    }
    /* Native2DFC/2FD2: a distinct restart threshold avoids oscillation.
       Between thresholds an existing run uses minimum demand; a stopped
       owner stays stopped. The signal can never start while inhibited. */
    if(value<=stop) return 0;
    if(value<=start) return application.motor_requested ? (mode?1000:5):0;
    if(settings.input==INPUT_VOLTAGE) {
        if(mode) target=value>=995?2850:(u16)((u32)value*2850UL/1000UL);
        else target=value>=995?100:value/10;
    } else if(mode) {
        if(value<=980) target=1000;
        else if(value>1986) target=2850;
        else {
            target=(u16)((u32)(value-400)*2850UL/1600UL);
            target+=contains(value,rpm_up,9);
            target-=contains(value,rpm_down,2);
        }
    } else {
        if(value<=480) target=5;
        else if(value>1986) target=100;
        else {
            target=(u16)(((u32)(value-400)*100UL+800UL)/1600UL);
            target-=contains(value,percent_down,5);
        }
    }
    if(mode) {
        /* Finish arithmetic before checking bounds. In the native ABI,
           nested divide/multiply helpers can overwrite clamp16 arguments. */
        target=((target+25)/50)*50;
        if(target<1000) return 1000;
        if(target>2850) return 2850;
        return target;
    }
    return clamp16(target,5,100);
}

static u8 drive_available(void)
{
    return telemetry.online && telemetry.driver_status!=5 &&
        !(telemetry.driver_status>=10 && telemetry.driver_status<=13) &&
        (!telemetry.fault || telemetry.fault==2);
}

/* Preferred-v2 words7780..77AE: remove the previous owner without
   changing the analogue inhibit permission. Only a new input service may
   calculate demand after this transition, never a stale manual target. */
static void clear_analog_owner(void)
{
    settings.selected=SELECT_STOP;
    application.paused=0;
    application.active_schedule=0;
    application.target=0;
    application.motor_requested=0;
    application.prime_seconds=0;
    analog_demand=0;
    held_schedule=held_running=0;
    analog_waiting=1;
}

void app_set_input(u8 input)
{
    if(input>INPUT_CURRENT || input==settings.input) return;
    settings.input=input;
    application.settings_dirty=1;
    /* A runtime source change is not a power-on contact restore. */
    contact_boot_pending=0;
    /* Native16E8/16EA invalidate the digital input edge caches. */
    if(input==INPUT_DIO) app_reset_contact_cache();
    if(input>=INPUT_VOLTAGE) clear_analog_owner();
}

void app_set_analog_enabled(u8 enabled)
{
    u8 changed;
    if(enabled>1 || settings.input<INPUT_VOLTAGE) return;
    changed=settings.analog_enabled!=enabled || settings.selected!=SELECT_STOP;
    /* Native77AF: repeated On preserves an existing analogue owner and
       legitimate priming. Off always clears demand, even inside menus. */
    if(!enabled || !settings.analog_enabled || settings.selected!=SELECT_STOP)
        clear_analog_owner();
    settings.analog_enabled=enabled;
    if(changed) application.settings_dirty=1;
}

void app_set_local_mode(u8 mode)
{
    u8 running, timer, held;
    if(mode>MODE_SPEED || mode==settings.mode) return;
    running=application.motor_requested;
    timer=application.active_schedule;
    settings.mode=mode;
    application.prime_seconds=0;
    application.settings_dirty=1;
    /* Preferred7A00/78A2: local final SET commits the draft, ends prime,
       and retains the active manual/schedule owner. App DP102 is separate. */
    if(!running) { application.target=0; return; }
    if(!drive_available()) { app_evaluate(); return; }
    if(settings.input<INPUT_VOLTAGE && settings.selected==SELECT_AUTO && timer>=1 && timer<=3) {
        application.target=settings.schedule[mode][timer-1].target;
        return;
    }
    /* Native7ACE restores the main display before analogue conversion.
       This helper is the final local SET commit, even if the UI clears
       its menu-hold flag immediately after returning. */
    held=menu_hold;
    if(settings.input>=INPUT_VOLTAGE) menu_hold=0;
    app_evaluate();
    menu_hold=held;
}

u8 schedule_contains(u16 now, u16 start, u16 end)
{
    if (now > 1439 || start > 1439 || end > 1439) return 0;
    if (start == end) return 1; /* Explicitly enabled, full-day schedule. */
    if (start < end) return now >= start && now < end;
    return now >= start || now < end;
}

void app_select(u8 selection)
{
    if (selection > SELECT_AUTO) return;
    /* Preferred7817: analogue has no manual preset/Auto selector. */
    if(settings.input>=INPUT_VOLTAGE) {
        if(selection<=1) app_set_analog_enabled(selection);
        return;
    }
    /* Native0D76/0DC0/0E0A: DI preset commands cannot replace the stop
       latch. Auto and explicit Stop use their own command paths. */
    if(selection>=1 && selection<=3 && settings.input==INPUT_DIO && application.external_stop) return;
    settings.selected = selection;
    application.paused = 0;
    application.settings_dirty = 1;
    if(selection==SELECT_AUTO) {
        /* Native11CC calls Stop before setting Auto. Selection begins on
           the next periodic scheduler service, not in the command handler. */
        application.target=application.prime_seconds=0;
        application.motor_requested=application.active_schedule=0;
        held_schedule=held_running=0; auto_waiting=1;
        return;
    }
    auto_waiting=0;
    app_evaluate();
}

void app_stop(u8 exit_auto)
{
    if(settings.input>=INPUT_VOLTAGE) { app_set_analog_enabled(0); return; }
    if (settings.selected == SELECT_AUTO && !exit_auto) application.paused = 1;
    else settings.selected = SELECT_STOP;
    application.prime_seconds = 0;
    application.settings_dirty = 1;
    app_evaluate();
}

void app_resume(void)
{
    if(settings.input>=INPUT_VOLTAGE) { app_set_analog_enabled(1); return; }
    if (settings.selected == SELECT_AUTO) application.paused = 0;
    else app_select(1);
    application.settings_dirty = 1;
    app_evaluate();
}

void app_contacts(u8 contacts)
{
    u8 p=0, preset_mask, startup;
    contacts&=15;
    /* Preferred3306: Off clears the stop latch even in setup. F2.0..2
       remain the cached digital preset, independent of manual selection. */
    if(settings.input==INPUT_OFF) {
        application.external_stop=0; contact_boot_pending=0; return;
    }
    if(menu_hold) return;
    if(contact_kind!=settings.stop_contact) {
        contact_kind=settings.stop_contact; last_contacts=0xff;
    }
    /* Native3336..334D counts samples that differ from the accepted ports.
       It accepts on the51st call, and resets only when a sample equals the
       accepted ports. NOT bypasses this counter (3318..3325). */
    if(settings.stop_contact!=STOP_DISABLED) {
        if(contacts==last_contacts) {
            contact_count=0;
            if(!contact_boot_pending) return;
        } else {
            if(contact_count<50) { ++contact_count; return; }
            last_contacts=contacts;
        }
    }
    application.dio=contacts;
    if(settings.input!=INPUT_DIO || settings.selected==SELECT_AUTO) {
        contact_boot_pending=0; return;
    }
    startup=contact_boot_pending;
    /* At power-on the 51st sample can arrive before the driver's first
       usable reply. Do not consume a held preset then. Revisit that one
       accepted startup sample when ready, while still latching STOP now.
       Once startup finishes, retain the native edge/override behavior. */
    if(!startup && !drive_available()) return;
    if((settings.stop_contact==STOP_CLOSED && (contacts&1)) ||
       (settings.stop_contact==STOP_OPEN && !(contacts&1))) {
        if(!application.external_stop) {
            app_stop(1); contact_presets=0; application.external_stop=1;
        }
        if(drive_available()) contact_boot_pending=0;
        return;
    }
    if(!drive_available()) return;
    contact_boot_pending=0;
    application.external_stop=0;
    if(contacts&2) p=1;
    if(contacts&4) p=2;
    if(contacts&8) p=3;
    if(p) {
        preset_mask=(u8)(1<<(p-1));
        if(!(contact_presets&preset_mask)) {
            settings.dio_latched=p;
            app_select(p); contact_presets=preset_mask;
        }
    } else {
        if(settings.stop_contact==STOP_DISABLED && contact_presets) {
            app_stop(1); application.external_stop=1;
        }
        contact_presets=0;
    }
    if(startup) app_evaluate();
}

static void analog_inputs(u16 mv, u16 ua)
{
    application.analog_mv=mv;
    application.analog_ua=ua;
    /* Native7886 recovers retained analogue+Auto/manual combinations
       before conversion gates. This call supplies the new ADC sample. */
    if(settings.input>=INPUT_VOLTAGE && settings.selected!=SELECT_STOP) {
        clear_analog_owner(); application.settings_dirty=1;
    }
    analog_waiting=0;
    auto_waiting=0;
    app_evaluate();
}

void app_inputs(u8 contacts, u16 mv, u16 ua)
{
    app_contacts(contacts);
    analog_inputs(mv,ua);
}

void app_inputs_raw(u8 contacts, u16 voltage_adc, u16 current_adc)
{
    /* Centivolts/centimilliamps are exact integer results of the native
       calibration. Multiplying by10 only exposes SI units to diagnostics;
       analog_target divides by10 with no loss at any12-bit ADC input. */
    (void)contacts; /* Contacts have their own4ms service, not ADC cadence. */
    analog_inputs(voltage_from_adc(voltage_adc)*10,current_from_adc(current_adc)*10);
}

void app_evaluate(void)
{
    u8 i, request = 0, m = settings.mode;
    u16 target = 0;
    application.active_schedule = 0;
    if(settings.input>=INPUT_VOLTAGE && settings.selected!=SELECT_STOP) {
        clear_analog_owner(); application.settings_dirty=1;
    }
    if (settings.selected == SELECT_AUTO && settings.input<INPUT_VOLTAGE) {
        if(menu_hold) {
            application.active_schedule=held_schedule;
            if(held_running && !application.paused && held_schedule>=1 && held_schedule<=3)
                target=settings.schedule[m][held_schedule-1].target;
        } else if (!auto_waiting && application.clock_valid && !application.paused) {
            for (i = 0; i < 3; ++i) {
                if (settings.schedule[m][i].enabled && schedule_contains(application.minute,
                    settings.schedule[m][i].start, settings.schedule[m][i].end)) {
                    target = settings.schedule[m][i].target;
                    application.active_schedule = i+1; /* Timer 3 has highest priority. */
                }
            }
        }
    } else if (settings.input >= INPUT_VOLTAGE) {
        if (settings.analog_enabled && !analog_waiting) {
            /* Preferred3056..3059: setup screens defer conversion. The
               normal demand stays held while prime continues separately. */
            if(!menu_hold) analog_demand=analog_target(m);
            target=analog_demand;
        } else analog_demand=0;
    } else if (settings.selected >= 1 && settings.selected <= 3) {
        target = settings.preset[m][settings.selected-1];
    }
    /* Do not restore a retained manual run until startup has classified
       the actual STOP input. This also covers a very early driver reply. */
    if(settings.input==INPUT_DIO && settings.selected!=SELECT_AUTO &&
       (application.external_stop || contact_boot_pending)) target=0;
    /* The driver owns its protections. Do not auto-clear its latched faults. */
    /* r3.04 21B3-21DC treats driver states10..13 as faults even before
       the multiplexed detailed fault tag arrives. Keep the target at zero. */
    if (!drive_available()) target = 0;
    request = target != 0;
    if (request && !application.motor_requested)
        application.prime_seconds = (u16)settings.prime_minutes[m] * 60;
    if (!request) application.prime_seconds = 0;
    application.motor_requested = request;
    application.target = request && application.prime_seconds ? settings.prime_target[m] : target;
}

void app_second(void)
{
    auto_waiting=0;
    if (application.prime_seconds) --application.prime_seconds;
    app_evaluate();
}
