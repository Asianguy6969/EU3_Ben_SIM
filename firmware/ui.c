#include "include/eu3.h"

/* Local setup uses per-editor drafts: only the final OK applies an edit.
 * SET cancels/backtracks without stopping; red OFF stops and leaves setup.
 * Glyphs/clock/key layout retain the previously checked panel behavior. */
enum { STATUS, ROOT, PRIME_TARGET, PRIME_TIME, TIMER_PICK, TIMER_ENABLE,
       TIMER_TARGET, ON_HOUR, ON_MINUTE, OFF_HOUR, OFF_MINUTE,
       CLOCK_HOUR, CLOCK_MINUTE, STOP_KIND, CONTROL_MODE, CONTROL_INPUT };
static u8 screen, root_item, timer_item, stable, candidate, debounce;
static u8 segments[4], pairing, clock_show, value_show, blink, clock_colon, auto_show;
static u16 held[8], pair_held, edit, time_edit, inactivity, pairing_seconds, set_started;
static u8 set_long, set_origin, set_blocked, set_suppressed, reset_done, pair_done, clock_blocked;
static u8 schedule_mode, schedule_id, schedule_editing;
static u8 menu_mode, draft_mode, draft_input, draft_minutes, draft_mask;
static u16 draft_target;
static Schedule draft_schedule;
/* Nonblocking boot/reset acknowledgement: original reset counter0391=250
 * four-ms ticks, then startup version counter01C5=375 ticks. The old
 * firmware rebooted between these; the rewrite keeps UART/control services
 * running. Phase3 consumes keys still held when the acknowledgement ends. */
static u8 reset_phase;
static u16 reset_started;
static const u8 digits[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
static const u8 fault_numbers[14]={1,2,3,4,7,8,11,13,16,22,51,60,63,66};

static u8 glyph(char c)
{
    if (c>='0' && c<='9') return digits[c-'0'];
    switch(c) {
    case 'A': return 0x77; case 'b': return 0x7c; case 'C': return 0x39;
    case 'c': return 0x58; case 'd': return 0x5e; case 'E': return 0x79;
    case 'F': return 0x71; case 'H': return 0x76; case 'I': return 0x06;
    case 'i': return 0x10; case 'L': return 0x38; case 'l': return 0x30; case 'n': return 0x54;
    case 'o': return 0x5c; case 'O': return 0x3f; case 'P': return 0x73;
    case 'r': return 0x50; case 'S': return 0x6d; case 't': return 0x78;
    case 'U': return 0x3e; case 'u': return 0x1c;
    case '-': return 0x40; default: return 0;
    }
}
static void text4(const char *s)
{
    u8 i;
    for(i=0;i<4;++i) { if (*s) segments[i]=glyph(*s++); else segments[i]=0; }
}
static void number(u16 n)
{
    s8 i;
    for(i=3;i>=0;--i) { segments[i]=digits[n%10]; n/=10; }
    for(i=0;i<3;++i) { if(segments[i]!=digits[0]) break; segments[i]=0; }
}
static void clock_number(u16 minutes)
{
    u8 h=(u8)(minutes/60), m=(u8)(minutes%60);
    clock_colon=1; /* r3.04 24AE: separator is F7.bit7 (second digit DP). */
    segments[0]=digits[h/10]; segments[1]=digits[h%10];
    segments[2]=digits[m/10]; segments[3]=digits[m%10];
}
static void begin(u8 next, u16 value) { screen=next; edit=value; }
static void factory_begin(u16 now)
{
    app_stop(1);
    settings_defaults();
    app_init(); /* Clear private input/menu caches; preserve RTC/energy/quota. */
    application.paused=application.active_schedule=0;
    application.target=application.prime_seconds=0;
    application.motor_requested=0;
    application.pairing_request=0;
    application.ui_exit_request=application.ui_wake_request=0;
    screen=STATUS; root_item=timer_item=0;
    schedule_editing=draft_mask=set_origin=0; set_blocked=1; menu_mode=settings.mode;
    pairing=clock_show=value_show=auto_show=0;
    pair_held=pairing_seconds=inactivity=0;
    clock_blocked=1; set_long=reset_done=1;
    reset_started=now; reset_phase=1;
    application.factory_request=1; /* Consumed once by main; no ledger refill. */
}
static void draft_changed(void)
{
    /* Never expose a draft to control, Tuya or the EEPROM snapshot. */
    switch(screen) {
    case PRIME_TARGET: draft_target=edit; draft_mask|=1; break;
    case PRIME_TIME: draft_minutes=(u8)edit; draft_mask|=2; break;
    case TIMER_ENABLE: draft_schedule.enabled=(u8)edit; draft_mask|=1; break;
    case TIMER_TARGET: draft_schedule.target=edit; draft_mask|=2; break;
    case ON_HOUR: draft_schedule.start=edit*60+draft_schedule.start%60; draft_mask|=4; break;
    case ON_MINUTE: draft_schedule.start=(draft_schedule.start/60)*60+edit; draft_mask|=8; break;
    case OFF_HOUR: draft_schedule.end=edit*60+draft_schedule.end%60; draft_mask|=16; break;
    case OFF_MINUTE: draft_schedule.end=(draft_schedule.end/60)*60+edit; draft_mask|=32; break;
    case CONTROL_MODE: menu_mode=(u8)edit; draft_mask|=1; break;
    case CONTROL_INPUT: draft_input=(u8)edit; draft_mask|=2; break;
    case STOP_KIND: draft_mask|=1; break;
    }
}
static void editor_root(void)
{
    screen=ROOT; schedule_editing=draft_mask=0;
}
static void abort_set(void)
{
    set_origin=0; set_long=set_blocked=1;
}
static void setup_exit(void)
{
    screen=STATUS; schedule_editing=draft_mask=0;
    auto_show=value_show=clock_show=0; clock_blocked=1;
    app_set_menu_hold(0);
}
static void commit_editor(void)
{
    Schedule *s;
    /* Merge only edited fields: unrelated app changes must survive OK.
       A cancelled editor never copies old settings back over live state. */
    switch(screen) {
    case PRIME_TIME:
        if(draft_mask&1) settings.prime_target[draft_mode]=draft_target;
        if(draft_mask&2) settings.prime_minutes[0]=settings.prime_minutes[1]=draft_minutes;
        break;
    case OFF_MINUTE:
        s=&settings.schedule[schedule_mode][schedule_id];
        if(draft_mask&1) s->enabled=draft_schedule.enabled;
        if(draft_mask&2) s->target=draft_schedule.target;
        if(draft_mask&4) s->start=(draft_schedule.start/60)*60+s->start%60;
        if(draft_mask&8) s->start=(s->start/60)*60+draft_schedule.start%60;
        if(draft_mask&16) s->end=(draft_schedule.end/60)*60+s->end%60;
        if(draft_mask&32) s->end=(s->end/60)*60+draft_schedule.end%60;
        break;
    case STOP_KIND: if(draft_mask) settings.stop_contact=(u8)edit; break;
    case CONTROL_INPUT:
        if(draft_mask&2) app_set_input(draft_input);
        if(draft_mask&1) app_set_local_mode(menu_mode);
        break;
    }
    if(draft_mask) { application.settings_dirty=1; app_evaluate(); }
    editor_root();
}
static void adjust(int delta)
{
    u16 lo=0, hi=0, step=1, previous=edit;
    u8 mode=screen==TIMER_TARGET && schedule_editing ? schedule_mode:draft_mode;
    switch(screen) {
    case ROOT:
        /* Native physical UP(6)->3B20, DOWN(4)->3A04. Analogue control
           omits SCHE while navigating the root (3A57/3B72). */
        root_item=(root_item+5+delta)%5;
        if(settings.input>=INPUT_VOLTAGE && root_item==1) root_item+=delta;
        return;
    case TIMER_PICK: timer_item=(timer_item+3-delta)%3; return;
    case PRIME_TARGET: case TIMER_TARGET:
        lo=mode ? 1000:5; hi=mode ? 2850:100; step=mode ? 50:1; break;
    case PRIME_TIME: hi=10; break;
    case TIMER_ENABLE:
        edit=delta>0; if(edit!=previous) draft_changed(); return; /* UP=On, DOWN=Off. */
    case CONTROL_MODE: hi=1; break;
    case ON_HOUR: case OFF_HOUR: case CLOCK_HOUR: hi=23; break;
    case ON_MINUTE: case OFF_MINUTE: case CLOCK_MINUTE: hi=59; break;
    case STOP_KIND: hi=2; break;
    case CONTROL_INPUT: hi=3; break;
    case STATUS:
        /* Native3AF5/3C10 ignores preset arrows throughout priming. */
        if(!application.prime_seconds && settings.selected>=1 && settings.selected<=3) {
            lo=settings.mode ? 1000:5; hi=settings.mode ? 2850:100; step=settings.mode ? 50:1;
            edit=settings.preset[settings.mode][settings.selected-1];
            if(delta>0) edit=clamp16(edit+step,lo,hi);
            else edit=edit<lo+step ? lo:edit-step;
            settings.preset[settings.mode][settings.selected-1]=edit;
            application.settings_dirty=1; value_show=3; app_evaluate();
        }
        return;
    default: return;
    }
    /* r3.04 355C-3594 and3AD4-3AE6/3BED-3C01: numeric targets and
       priming duration stop at their limits. Clock/menu choices wrap. */
    if(screen==PRIME_TARGET || screen==TIMER_TARGET || screen==PRIME_TIME) {
        if(delta>0) edit=clamp16(edit+step,lo,hi);
        else edit=edit<lo+step ? lo:edit-step;
        if(edit!=previous) draft_changed();
        return;
    }
    if(delta>0) edit=edit>=hi ? lo:clamp16(edit+step,lo,hi);
    else edit=edit<=lo ? hi:(edit<lo+step ? lo:edit-step);
    if(edit!=previous) draft_changed();
}
static void ok(void)
{
    switch(screen) {
    case STATUS: break; /* Clock follows the held OK key, not a timed overlay. */
    case ROOT:
        draft_mask=0; draft_mode=settings.mode;
        switch(root_item) {
        case 0:
            draft_target=settings.prime_target[draft_mode];
            draft_minutes=settings.prime_minutes[draft_mode];
            begin(PRIME_TARGET,draft_target); break;
        case 1: screen=TIMER_PICK; timer_item=0; schedule_editing=0; return;
        case 2: time_edit=application.minute; begin(CLOCK_HOUR,time_edit/60); break;
        case 3: begin(STOP_KIND,settings.stop_contact); break;
        case 4:
            menu_mode=settings.mode; draft_input=settings.input;
            begin(CONTROL_MODE,menu_mode); return;
        }
        break;
    case PRIME_TARGET:
        begin(PRIME_TIME,draft_minutes); return;
    case PRIME_TIME: commit_editor(); return;
    case TIMER_PICK:
        schedule_mode=settings.mode; schedule_id=timer_item;
        schedule_editing=1; draft_mask=0;
        draft_schedule.enabled=settings.schedule[schedule_mode][schedule_id].enabled;
        draft_schedule.target=settings.schedule[schedule_mode][schedule_id].target;
        draft_schedule.start=settings.schedule[schedule_mode][schedule_id].start;
        draft_schedule.end=settings.schedule[schedule_mode][schedule_id].end;
        begin(TIMER_ENABLE,draft_schedule.enabled); return;
    case TIMER_ENABLE:
        begin(TIMER_TARGET,draft_schedule.target); return;
    case TIMER_TARGET:
        time_edit=draft_schedule.start;
        begin(ON_HOUR,time_edit/60); return;
    case ON_HOUR:
        time_edit=draft_schedule.start;
        begin(ON_MINUTE,time_edit%60); return;
    case ON_MINUTE:
        time_edit=draft_schedule.end;
        begin(OFF_HOUR,time_edit/60); return;
    case OFF_HOUR:
        time_edit=draft_schedule.end;
        begin(OFF_MINUTE,time_edit%60); return;
    case OFF_MINUTE: commit_editor(); return;
    case CLOCK_HOUR: time_edit=edit*60+time_edit%60; begin(CLOCK_MINUTE,time_edit%60); break;
    case CLOCK_MINUTE:
        dp_set(123,DP_VALUE,(time_edit/60)*60+edit); editor_root(); return;
    case STOP_KIND: commit_editor(); return;
    case CONTROL_MODE:
        begin(CONTROL_INPUT,draft_input); return;
    case CONTROL_INPUT: commit_editor(); return;
    }
}
static void pressed(u8 k)
{
    inactivity=0;
    if(k==KEY_STOP) {
        pairing=0; auto_show=value_show=clock_show=0; clock_blocked=1;
        pairing_seconds=0; application.pairing_request=0;
        application.paused=0; app_stop(1);
        abort_set(); setup_exit(); return;
    }
    if(k==KEY_SET) return; /* Resolve short/long press without selecting Auto first. */
    if(k==KEY_OK) { ok(); return; }
    if(k==KEY_UP) { adjust(1); return; }
    if(k==KEY_DOWN) { adjust(-1); return; }
    if(k>=KEY_1 && k<=KEY_3) {
        if(settings.input>=INPUT_VOLTAGE && k!=KEY_1) return;
        abort_set(); setup_exit();
        /* A physical preset always leaves Auto. In analogue mode the
           application maps preset1 to permission/resume, as before. */
        app_select(k);
    }
}
static void paint(void)
{
    u8 leds=0, p, fault;
    clock_colon=0;
    if(reset_phase==1) {
        /* Preferred2CC1..2CC9: r E 5-with-dot, blank. All six indicators
           are illuminated per the user's r3.11 requirement (native was17h). */
        segments[0]=0x50; segments[1]=0x79; segments[2]=0xed; segments[3]=0;
        board_display(segments,0x3f); return;
    }
    if(reset_phase==2) {
        /* BEN5 release label on seven segments: b, E, n, 5. */
        segments[0]=0x7c; segments[1]=0x79; segments[2]=0x54; segments[3]=0x6d;
        board_display(segments,0); return;
    }
    if(settings.selected==SELECT_AUTO) leds|=0x08; /* Former ERROR LED. */
    p=settings.selected==SELECT_AUTO ? application.active_schedule:settings.selected;
    if(settings.input>=INPUT_VOLTAGE && settings.selected!=SELECT_AUTO)
        p=application.motor_requested && settings.analog_enabled ? 1:0;
    if(p>=1 && p<=3 && !application.paused) leds|=(1<<(p-1));
    if(!application.paused || blink) leds|=0x10; /* POWER LED, r3.04 1FDA-1FE6. */
    if(pairing) text4(" AP ");
    else switch(screen) {
    case ROOT:
        switch(root_item) {
        /* Exact four-digit patterns recovered at r3.04 2C05-2C29. */
        case 0: text4(" Pri"); break; case 1: text4("SCHE"); break;
        case 2: text4("Cloc"); break; case 3: text4("StoP"); break;
        default: text4("Cont"); break;
        } break;
    case TIMER_PICK: text4("S   "); segments[2]=digits[timer_item+1]; break;
    /* r3.04 265E-266D, 29AB-29EE, 2A6C-2A8E: case and alignment matter. */
    case TIMER_ENABLE: text4(edit ? "  on":" oFF"); break;
    case STOP_KIND: text4(edit==0 ? "  cL":edit==1 ? "  oP":" not"); break;
    case CONTROL_MODE: text4(edit==MODE_SPEED ? " n  ":" P  "); break;
    case CONTROL_INPUT:
        text4(edit==0 ? " oFF":edit==1 ? " din":edit==2 ? "0-10":"4-20"); break;
    case PRIME_TIME:
        /* r3.04 2C48-2C93: exactly two centered digits, including zero. */
        segments[0]=segments[3]=0;
        segments[1]=digits[edit/10]; segments[2]=digits[edit%10];
        if(!blink) text4("    ");
        break;
    case ON_HOUR: case OFF_HOUR: case CLOCK_HOUR:
        clock_number(edit*60+time_edit%60);
        if(!blink) segments[0]=segments[1]=0; break;
    case ON_MINUTE: case OFF_MINUTE: case CLOCK_MINUTE:
        clock_number((time_edit/60)*60+edit);
        if(!blink) segments[2]=segments[3]=0; break;
    case STATUS:
        if(clock_show) {
            if(application.clock_valid) clock_number(application.minute); else text4("----");
        } else if(auto_show) text4("Auto"); /* r3.04 2CD1-2CD8: lower-case u. */
        else if(telemetry.fault) {
            fault=telemetry.fault<=14 ? fault_numbers[telemetry.fault-1]:0;
            if(fault) { text4("E-00"); segments[2]=digits[fault/10]; segments[3]=digits[fault%10]; }
            else text4("Err ");
        } else if(value_show) number(edit);
        else if(settings.input>=INPUT_VOLTAGE) {
            /* Preferred298C..29A4 shows0 while analogue is enabled but
               idle;2A59..2A63 showsOFF only when permission is disabled. */
            if(settings.analog_enabled) number(application.target);
            else text4(" OFF");
        }
        else if(!application.motor_requested) text4(" OFF"); /* r3.04 6E84-6E8A. */
        else if(settings.selected>=1 && settings.selected<=3 && settings.input<INPUT_VOLTAGE)
            number(settings.preset[settings.mode][settings.selected-1]);
        else number(application.target); /* r3.04 29FD-2A4A renders commanded target. */
        break;
    default:
        number(edit);
        if(!blink) text4("    "); /* Numeric setting is being edited. */
        break;
    }
    if(inactivity>=180 && screen==STATUS && !pairing && !telemetry.fault) text4("    ");
    else if(clock_colon) segments[1]|=0x80; /* Keep separator during hour blink. */
    board_display(segments,leds);
}

void ui_boot(void)
{
    /* Called after UI initialization and stored settings are loaded. Unlike
       factory_begin, this is display-only: no defaults, Stop, pairing, RTC
       write, or report-ledger/energy change occurs on ordinary power-on. */
    reset_started=board_ticks(); reset_phase=1;
    paint();
}

void ui_pairing_status(u8 state)
{
    /* A successful module connection ends the local AP overlay. Ignore a
       stale connected notification before main dispatches our AP request.
       This only updates the display; it must not change motor ownership,
       saved settings, or send another Wi-Fi reset on completion. */
    if(pairing && !application.pairing_request && state==4) {
        pairing=0; pairing_seconds=0; inactivity=0;
    }
}

void ui_init(void)
{
    u8 i;
    screen=STATUS; root_item=timer_item=stable=candidate=debounce=0;
    pairing=clock_show=value_show=set_long=set_origin=set_blocked=set_suppressed=reset_done=pair_done=0;
    auto_show=clock_colon=clock_blocked=0;
    schedule_mode=schedule_id=schedule_editing=0;
    menu_mode=settings.mode; draft_mask=0;
    reset_phase=0; reset_started=0;
    app_set_menu_hold(0);
    application.ui_wake_request=0;
    pair_held=inactivity=pairing_seconds=set_started=0;
    for(i=0;i<8;++i) held[i]=0;
}

void ui_tick20(u8 keys)
{
    u8 k, mask, old;
    u16 now=board_ticks();
    if(reset_phase) {
        /* Use elapsed hardware time, not number of main-loop calls. No
           busy wait, reboot or delay can interrupt motor/UART processing. */
        if(reset_phase<3 && (u16)(now-reset_started)>=625) reset_phase=3;
        else if(reset_phase==1 && (u16)(now-reset_started)>=250) reset_phase=2;
        if(keys&(1<<KEY_STOP)) app_stop(1);
        if(reset_phase==3 && !keys) {
            reset_phase=0; stable=candidate=debounce=0;
            set_origin=set_blocked=set_long=set_suppressed=0;
            for(k=0;k<8;++k) held[k]=0;
        }
        paint(); return;
    }
    if(application.ui_wake_request) {
        application.ui_wake_request=0;
        inactivity=0;
    }
    if(application.ui_exit_request) {
        /* Native changed APP-mode path7F04 closes EB and saved menu EB.
           An unchanged DP102 deliberately leaves the local draft alone. */
        application.ui_exit_request=0;
        abort_set(); setup_exit();
    }
    /* Record each raw rising edge. A release/bounce restarts the continuous
       hold; a stable press is still required before either action can fire. */
    if((keys&(1<<KEY_SET)) && !(candidate&(1<<KEY_SET))) {
        set_started=now;
    }
    if(candidate!=keys) { candidate=keys; debounce=0; }
    else if(debounce<3) ++debounce;
    old=stable;
    if(debounce==3) stable=candidate;
    /* Latch one gesture on the debounced press, before preset/STOP dispatch
       can invalidate it. Setup back acts only on the debounced release.
       Origin1 is normal (short Auto /3s setup /10s factory);2 is root;
       3 is an editor/picker. Holding a setup press cannot repeat or reset. */
    if((stable&(1<<KEY_SET)) && !(old&(1<<KEY_SET)) && !set_blocked) {
        set_origin=screen==STATUS ? 1:screen==ROOT ? 2:3;
        set_long=reset_done=0;
    }
    for(k=0;k<8;++k) {
        mask=(u8)(1<<k);
        /* Red remains the stop/cancel action even with another key held. */
        if(k!=KEY_STOP && (keys&(1<<KEY_STOP))) { held[k]=0; continue; }
        /* SET owns a chord through its release sample; a simultaneous OK
           must not commit the editor being cancelled. */
        if(k==KEY_OK || k==KEY_UP || k==KEY_DOWN) {
            if((keys|old|stable)&(1<<KEY_SET)) {
                if((keys|stable)&mask) set_suppressed|=mask;
                held[k]=0; continue;
            }
            /* A chord key left held after SET must be released before it
               can edit, repeat, show the clock or start an AP chord. */
            if(set_suppressed&mask) { held[k]=0; continue; }
        }
        if(stable&mask) {
            if(!(old&mask)) {
                held[k]=0;
                if(k==KEY_STOP || !(stable&(1<<KEY_DOWN)) || !(stable&(1<<KEY_UP))) pressed(k);
            }
            if(held[k]<1000) ++held[k];
            if(k==KEY_SET && set_origin==1 && (keys&mask) && !set_long && (u16)(now-set_started)>=750) {
                screen=ROOT; root_item=0; set_long=1; inactivity=0; schedule_editing=0;
                menu_mode=settings.mode; draft_mask=0;
                app_set_menu_hold(1);
            }
            if(k==KEY_SET && set_origin==1 && (keys&mask) && (u16)(now-set_started)>=2500 && !reset_done) {
                factory_begin(now); paint(); return;
            }
            if(k==KEY_STOP && held[k]==150) app_stop(1);
            if((k==KEY_UP || k==KEY_DOWN) && held[k]>25 && held[k]%5==0 &&
                !(stable==(u8)((1<<KEY_DOWN)|(1<<KEY_UP)))) adjust(k==KEY_UP ? 1:-1);
        } else if(old&mask) {
            if(k==KEY_SET) {
                if(set_origin==1 && !set_long && screen==STATUS && held[k] && settings.input<INPUT_VOLTAGE) {
                    app_select(SELECT_AUTO); value_show=0; auto_show=1;
                } else if(set_origin==2 && screen==ROOT) {
                    setup_exit();
                } else if(set_origin==3 && screen!=STATUS && screen!=ROOT) {
                    editor_root();
                }
                set_origin=0;
            }
            held[k]=0;
        }
    }
    set_suppressed&=keys|stable;
    if(!((keys|stable)&(1<<KEY_SET))) set_blocked=0;
    /* Require a debounced press, but remove the clock on the first released
       sample so release does not leave a 5-second overlay or debounce tail. */
    if(!(keys&(1<<KEY_OK))) clock_blocked=0;
    clock_show=!clock_blocked && !(set_suppressed&(1<<KEY_OK)) && !((keys|stable)&(1<<KEY_SET)) &&
        screen==STATUS && (stable&keys&(1<<KEY_OK));
    if(clock_show) inactivity=0;
    if((stable&0xc0)==0xc0 && !(set_suppressed&0xc0) &&
        !(keys&((1<<KEY_STOP)|(1<<KEY_SET))) && screen==STATUS) {
        if(pair_held<250) ++pair_held;
        if(pair_held==250 && !pair_done) {
            pairing=1; pairing_seconds=180; pair_done=1; application.pairing_request=1;
        }
    } else { pair_held=0; pair_done=0; }
    blink=(now/125)&1;
    paint();
}

void ui_second(void)
{
    if(inactivity<180) ++inactivity;
    if(pairing && pairing_seconds && !--pairing_seconds) pairing=0;
    if(auto_show) --auto_show;
    if(value_show) --value_show;
}
