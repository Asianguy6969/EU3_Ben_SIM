#include "include/eu3.h"

Settings settings;
Telemetry telemetry;
Application application;
u8 clock_report_pending; /* Explicit local/app clock edit, not a minute tick. */

u16 clamp16(u16 v, u16 lo, u16 hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void settings_defaults(void)
{
    u8 m, i;
    settings.mode = MODE_POWER;
    settings.input = INPUT_DIO;
    settings.stop_contact = STOP_CLOSED;
    /* ROM operating flags are zero: inhibit bit5 clear. Effective DP157
       still reports false unless an analogue input is selected. */
    settings.analog_enabled = 1;
    settings.selected = SELECT_STOP;
    settings.dio_latched = 0;
    settings.preset[0][0] = 60;
    settings.preset[0][1] = 80;
    settings.preset[0][2] = 100;
    settings.preset[1][0] = 2000;
    settings.preset[1][1] = 2400;
    settings.preset[1][2] = 2850;
    settings.prime_target[0] = 100;
    settings.prime_target[1] = 2850;
    for (m = 0; m < 2; ++m) {
        settings.prime_minutes[m] = 5;
        for (i = 0; i < 3; ++i) {
            settings.schedule[m][i].enabled = 0;
            settings.schedule[m][i].target = settings.preset[m][i];
            settings.schedule[m][i].start = 0;
            settings.schedule[m][i].end = 0;
        }
    }
    application.settings_dirty = 1;
}

u8 settings_valid(const Settings *s)
{
    u8 m, i;
    u16 lo, hi;
    if (s->mode > 1 || s->input > 3 || s->stop_contact > 2 ||
        s->analog_enabled > 1 || s->selected > 4 || s->dio_latched > 3 ||
        s->prime_minutes[0] != s->prime_minutes[1])
        return 0;
    for (m = 0; m < 2; ++m) {
        lo = m ? 1000 : 5; hi = m ? 2850 : 100;
        if (s->prime_minutes[m] > 10 || s->prime_target[m] < lo ||
            s->prime_target[m] > hi) return 0;
        for (i = 0; i < 3; ++i) {
            if (s->preset[m][i] < lo || s->preset[m][i] > hi ||
                s->schedule[m][i].target < lo || s->schedule[m][i].target > hi ||
                s->schedule[m][i].enabled > 1 || s->schedule[m][i].start > 1439 ||
                s->schedule[m][i].end > 1439) return 0;
        }
    }
    return 1;
}

u8 dp_type(u8 id)
{
    if ((id >= 3 && id <= 5) || id == 103 || id == 104 ||
        (id >= 108 && id <= 110) || id == 112 ||
        (id >= 116 && id <= 118) || id == 120 ||
        (id >= 123 && id <= 141) || id == 166) return DP_VALUE;
    if (id == 101 || (id >= 105 && id <= 107) ||
        (id >= 113 && id <= 115) || id == 157 ||
        (id >= 159 && id <= 164)) return DP_BOOL;
    if (id == 102 || id == 111 || id == 119 || id == 121 ||
        id == 122 || id == 156 || id == 158 || id == 165) return DP_ENUM;
    if (id >= 142 && id <= 155) return DP_STRING;
    return 0;
}

u8 dp_get(u8 id, u32 *v)
{
    u8 i;
    switch (id) {
    case 3: *v = telemetry.current_ca; return 1;
    case 4: *v = telemetry.voltage_dv; return 1;
    case 5: *v = telemetry.power_dw; return 1;
    /* Preferred0991..0996 reports controller run flag0282.0. Measured
       RPM can still contain an earlier sample after a stop command. */
    case 101: *v = application.motor_requested; return 1;
    case 102: *v = settings.mode; return 1;
    case 103: *v = telemetry.rpm; return 1;
    case 104: *v = telemetry.power_percent; return 1;
    case 111: *v = settings.prime_minutes[1]; return 1;
    case 112: *v = settings.prime_target[1]; return 1;
    case 119: *v = settings.prime_minutes[0]; return 1;
    case 120: *v = settings.prime_target[0]; return 1;
    case 121: case 122: *v = settings.selected; return 1;
    case 123: *v = application.minute; return application.clock_valid;
    case 156: *v = settings.input; return 1;
    case 157: *v = settings.input>=INPUT_VOLTAGE && settings.analog_enabled; return 1;
    case 158: *v = telemetry.fault; return 1;
    case 165: *v = settings.stop_contact; return 1;
    default: break;
    }
    if (id >= 105 && id <= 107) { *v = settings.selected == id - 104; return 1; }
    if (id >= 113 && id <= 115) { *v = settings.selected == id - 112; return 1; }
    if (id >= 108 && id <= 110) { *v = settings.preset[1][id-108]; return 1; }
    if (id >= 116 && id <= 118) { *v = settings.preset[0][id-116]; return 1; }
    if (id >= 124 && id <= 126) { *v = settings.schedule[1][id-124].target; return 1; }
    if (id >= 133 && id <= 135) { *v = settings.schedule[0][id-133].target; return 1; }
    if (id >= 127 && id <= 132) {
        i = (id-127)/2;
        *v = ((id-127)&1) ? settings.schedule[1][i].end : settings.schedule[1][i].start;
        return 1;
    }
    if (id >= 136 && id <= 141) {
        i = (id-136)/2;
        *v = ((id-136)&1) ? settings.schedule[0][i].end : settings.schedule[0][i].start;
        return 1;
    }
    if (id >= 159 && id <= 161) { *v = settings.schedule[1][id-159].enabled; return 1; }
    if (id >= 162 && id <= 164) { *v = settings.schedule[0][id-162].enabled; return 1; }
    return 0;
}

u8 dp_set(u8 id, u8 type, u32 v)
{
    u8 i, changed = 0;
    u16 *dst = 0, lo = 0, hi = 0;
    u32 old;
    if (type != dp_type(id) || type == DP_STRING || !dp_get(id, &old)) {
        /* Time may be set while the battery-backed clock is invalid. */
        if (!(id == 123 && type == DP_VALUE)) return 0;
    }
    if (type == DP_BOOL && v > 1) return 0;
    switch (id) {
    case 102:
        if (v > 1) return 0;
        if(settings.mode==(u8)v) return 1;
        settings.mode = (u8)v;
        application.settings_dirty=1;
        /* Preferred7ED0: changed APP mode stops. The local menu commits
           through app_set_local_mode and deliberately has different rules. */
        app_stop(1); application.paused=0;
        app_set_menu_hold(0); application.ui_exit_request=1;
        return 1;
    case 111: case 119:
        if (v > 10) return 0;
        /* Both native handlers10AA/1184 write shared RAM0284. */
        settings.prime_minutes[0] = settings.prime_minutes[1] = (u8)v;
        changed = 1; break;
    case 112: case 120:
        dst = &settings.prime_target[id == 112];
        lo = id == 112 ? 1000 : 5; hi = id == 112 ? 2850 : 100; break;
    case 121:
        if (v > 4) return 0;
        app_select((u8)v); return 1;
    case 122: return 0; /* Present in legacy replies, absent from native write dispatch. */
    case 123:
        if (v > 1439) return 0;
        application.minute = (u16)v; application.clock_dirty = 1;
        clock_report_pending = 1;
        application.clock_valid = 1; return 1;
    case 156:
        if (v > 3) return 0;
        app_set_input((u8)v); return 1;
    case 157: app_set_analog_enabled((u8)v); return 1;
    case 165:
        if (v > 2) return 0;
        settings.stop_contact = (u8)v; app_reset_contact_cache(); changed = 1; break;
    default:
        if ((id >= 105 && id <= 107) || (id >= 113 && id <= 115)) {
            i = id < 110 ? id-104 : id-112;
            /* Preferred0FFC..1043/10D6..111D: these are positive preset
               commands, not independent run switches. False is a no-op;
                 Auto or F2.3 excludes true requests, and the preset helpers
                 accept only Off/DI sources (0D76/0DC0/0E0A). */
              if(v && settings.selected!=SELECT_AUTO && !application.external_stop && settings.input<=INPUT_DIO) app_select(i);
            return 1;
        }
        if (id >= 108 && id <= 110) { dst = &settings.preset[1][id-108]; lo=1000; hi=2850; }
        else if (id >= 116 && id <= 118) { dst = &settings.preset[0][id-116]; lo=5; hi=100; }
        else if (id >= 124 && id <= 126) { dst = &settings.schedule[1][id-124].target; lo=1000; hi=2850; }
        else if (id >= 133 && id <= 135) { dst = &settings.schedule[0][id-133].target; lo=5; hi=100; }
        else if (id >= 127 && id <= 132) {
            i = (id-127)/2;
            dst = ((id-127)&1) ? &settings.schedule[1][i].end : &settings.schedule[1][i].start;
            hi = 1439;
        } else if (id >= 136 && id <= 141) {
            i = (id-136)/2;
            dst = ((id-136)&1) ? &settings.schedule[0][i].end : &settings.schedule[0][i].start;
            hi = 1439;
        } else if (id >= 159 && id <= 161) { settings.schedule[1][id-159].enabled = (u8)v; changed=1; }
        else if (id >= 162 && id <= 164) { settings.schedule[0][id-162].enabled = (u8)v; changed=1; }
        else return 0; /* Monitoring and fault DPs are read-only. */
        break;
    }
    if (dst) {
        if (v < lo || v > hi) return 0;
        changed = *dst != (u16)v;
        *dst = (u16)v;
    }
    if (changed) application.settings_dirty = 1;
    app_evaluate();
    return 1;
}
