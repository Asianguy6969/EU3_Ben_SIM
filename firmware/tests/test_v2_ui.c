#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"

/* Retained control/display expectations plus the requested transactional
   setup behavior. Complete public key paths link real application/settings/UI
   code; no private UI state or replacement transition model is used.
   Peripheral timing is not emulated. */
static u16 tick;
static u8 shown[4], leds;
static unsigned checks, cases;
#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1); } } while(0)
u16 board_ticks(void) { return tick; }
void board_display(const u8 *p,u8 v) { memcpy(shown,p,4);leds=v; }
static void keys(u8 bits,unsigned n)
{
    unsigned i;
    for(i=0;i<n;++i) { tick+=5;ui_tick20(bits); }
}
static void tap(u8 k) { keys((u8)(1<<k),8);keys(0,8); }
static void display(u8 a,u8 b,u8 c,u8 d)
{
    CHECK(shown[0]==a && shown[1]==b && shown[2]==c && shown[3]==d);
}
static void fresh(u8 mode,u8 input)
{
    unsigned n;
    memset(&settings,0,sizeof(settings));memset(&application,0,sizeof(application));
    memset(&telemetry,0,sizeof(telemetry));settings_defaults();app_init();
    settings.mode=mode;settings.input=input;
    application.clock_valid=1;application.minute=100;
    telemetry.online=1;telemetry.driver_status=4;tick=0;
    /* These are post-startup UI scenarios. Settle the default CL contact
       open/permissive before applying manual commands; actual power-on
       timing and active STOP are exercised by the separate boot tests. */
    for(n=0;n<51;++n) app_contacts(0);
    ui_init();keys(0,4);
}
static void enter_menu(void)
{
    keys(1<<KEY_SET,152);keys(0,8);
    display(0,0x73,0x50,0x10); /* Centered/right Pri from the native literals. */
}
static const u8 root_digits[5][4]={
    {0,0x73,0x50,0x10},{0x6d,0x39,0x76,0x79},{0x39,0x30,0x5c,0x58},
    {0x6d,0x78,0x5c,0x73},{0x39,0x5c,0x54,0x78}
};
static void enter_root(u8 item)
{
    u8 attempts;
    /* These tests isolate field/command behavior. Locate the visible item
       so old-release negative controls do not fail for unrelated ordering.
       menu_arrow_tests separately checks exact physical arrow ordering. */
    enter_menu();
    for(attempts=0;attempts<5 && memcmp(shown,root_digits[item],4);++attempts)tap(KEY_UP);
    CHECK(!memcmp(shown,root_digits[item],4));
}
static void enter_mode(void)
{
    enter_root(4);
    tap(KEY_OK);display(0,settings.mode?0x54:0x73,0,0);
}
static void source_display(u8 source)
{
    if(source==0)display(0,0x5c,0x71,0x71);
    else if(source==1)display(0,0x5e,0x10,0x54);
    else if(source==2)display(0x3f,0x40,0x06,0x3f);
    else display(0x66,0x40,0x5b,0x3f);
}
static void local_mode_tests(void)
{
    u8 mode,preset,changed,confirmation,source,auto_mode,run,m;
    u16 prime,before,expected;
    /* Local mode ownership matrix with the new final-OK commit boundary. */
    for(mode=0;mode<2;++mode)for(preset=1;preset<=3;++preset)
    for(changed=0;changed<2;++changed)for(confirmation=0;confirmation<2;++confirmation)
    for(source=0;source<2;++source)for(auto_mode=0;auto_mode<2;++auto_mode)
    for(run=0;run<2;++run)for(prime=0;prime<=120;prime+=120) {
        fresh(mode,source);
        settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        for(m=0;m<2;++m) {
            settings.schedule[m][preset-1].enabled=run;
            settings.schedule[m][preset-1].target=m?(u16)(1100+400*preset):(u16)(40+10*preset);
        }
        if(auto_mode) { app_select(SELECT_AUTO);app_second(); }
        else if(run)app_select(preset);
        else app_stop(1);
        if(run && prime) { application.prime_seconds=prime;application.target=settings.prime_target[mode]; }
        before=application.target;application.settings_dirty=0;
        enter_mode();CHECK(settings.mode==mode && application.target==before);
        if(changed)tap(KEY_DOWN);
        CHECK(settings.mode==mode && application.target==before);
        CHECK(application.prime_seconds==(run?prime:0));
        if(confirmation) {
            tap(KEY_SET);CHECK(settings.mode==mode);CHECK(!memcmp(shown,root_digits[4],4));
            tap(KEY_OK);if(changed)tap(KEY_DOWN);
        }
        tap(KEY_OK);source_display(source);
        CHECK(settings.mode==mode && application.target==before && !application.settings_dirty);
        tap(KEY_OK);display(0x39,0x5c,0x54,0x78);
        CHECK(settings.mode==(changed?1-mode:mode));
        CHECK(settings.selected==(auto_mode?SELECT_AUTO:run?preset:SELECT_STOP));
        expected=!run?0:!changed?before:auto_mode?
            settings.schedule[1-mode][preset-1].target:settings.preset[1-mode][preset-1];
        CHECK(application.target==expected);
        CHECK(application.prime_seconds==(changed?0:run?prime:0));
        CHECK(application.motor_requested==run);
        CHECK(application.settings_dirty==changed);
        ++cases;
    }
    /* Arrow back to the original mode is an unchanged commit, even though
       the mode editor was visited and both directions were exercised. */
    fresh(MODE_POWER,INPUT_OFF);app_select(2);application.prime_seconds=120;
    before=application.target;application.settings_dirty=0;
    enter_mode();tap(KEY_UP);tap(KEY_DOWN);tap(KEY_OK);tap(KEY_OK);
    CHECK(settings.mode==MODE_POWER && application.target==before);
    CHECK(application.prime_seconds==120);++cases;
}
static void input_transition_tests(void)
{
    static const u8 initial[4]={0,3,1,2},want[4]={3,2,2,3};
    static const u8 direction[4]={KEY_DOWN,KEY_DOWN,KEY_UP,KEY_UP};
    u8 i,mode;
    for(mode=0;mode<2;++mode)for(i=0;i<4;++i) {
        fresh(mode,initial[i]);
        /* Ownership changes only at final OK, never on a draft arrow. */
        settings.selected=SELECT_AUTO;settings.analog_enabled=1;
        application.target=mode?2500:90;application.motor_requested=1;application.prime_seconds=60;
        enter_mode();tap(KEY_OK);source_display(initial[i]);
        tap(direction[i]);source_display(want[i]);
        CHECK(settings.input==initial[i] && application.motor_requested);
        tap(KEY_OK);display(0x39,0x5c,0x54,0x78);
        CHECK(settings.input==want[i] && settings.selected==SELECT_STOP);
        CHECK(settings.analog_enabled && !application.target && !application.prime_seconds);
        CHECK(!application.motor_requested && !application.active_schedule);
        CHECK(settings.input==want[i]);tap(KEY_SET);++cases;
    }
}
static void analogue_stop_tests(void)
{
    u8 source,mode;
    for(source=2;source<4;++source)for(mode=0;mode<2;++mode) {
        fresh(mode,source);settings.analog_enabled=1;
        settings.selected=SELECT_STOP;application.target=mode?2400:80;
        application.motor_requested=1;application.prime_seconds=60;
        enter_mode();tap(KEY_OK);source_display(source);
        tap(KEY_STOP);display(0,0x3f,0x71,0x71); /* Red stops and exits setup. */
        CHECK(!settings.analog_enabled && settings.selected==SELECT_STOP);
        CHECK(!application.target && !application.motor_requested && !application.prime_seconds);
        /* Analogue keypad1 restores permission, not preset ownership. The
           remaining presets and SET/Auto must not inject a different owner. */
        tap(KEY_1);CHECK(settings.analog_enabled && settings.selected==SELECT_STOP);
        CHECK(!application.target && !application.prime_seconds);
        tap(KEY_2);tap(KEY_3);tap(KEY_SET);
        CHECK(settings.analog_enabled && settings.selected==SELECT_STOP && !application.target);
        CHECK(!(leds&0x0f)); /* No signal => no preset or Auto indicator. */
        app_inputs(0,10000,20000);keys(0,4);
        CHECK(application.motor_requested && (leds&7)==1 && !(leds&8));
        tap(KEY_STOP);CHECK(!application.motor_requested && !(leds&7));++cases;
    }
}
static void factory_threshold_tests(void)
{
    u16 start;
    u8 pass;
    for(pass=0;pass<2;++pass) {
        fresh(MODE_POWER,INPUT_OFF);settings.preset[0][0]=77;
        start=pass?65000:100;tick=start;ui_tick20(1<<KEY_SET);
        keys(1<<KEY_SET,4);
        tick=(u16)(start+749);ui_tick20(1<<KEY_SET);CHECK(!application.factory_request);
        tick=(u16)(start+750);ui_tick20(1<<KEY_SET);display(0,0x73,0x50,0x10);
        tick=(u16)(start+2499);ui_tick20(1<<KEY_SET);
        CHECK(!application.factory_request && settings.preset[0][0]==77);
        tick=(u16)(start+2500);ui_tick20(1<<KEY_SET);
        CHECK(application.factory_request && settings.preset[0][0]==60);
        application.factory_request=0;
        tick=(u16)(start+3000);ui_tick20(1<<KEY_SET);CHECK(!application.factory_request);
        keys(0,8);CHECK(settings.selected==SELECT_STOP);++cases;
    }
}
static void shared_prime_and_clock_tests(void)
{
    fresh(MODE_POWER,INPUT_OFF);enter_menu();tap(KEY_OK);tap(KEY_OK);
    /* Both mode views use the one native priming duration. */
    tap(KEY_DOWN);tap(KEY_OK);
    CHECK(settings.prime_minutes[0]==4 && settings.prime_minutes[1]==4);
    tap(KEY_SET);tap(KEY_1);
    application.minute=12*60+34;
    keys(1<<KEY_OK,8);CHECK(shown[1]&0x80);CHECK(!(leds&0x20));
    ui_tick20(0);CHECK(!(shown[1]&0x80));
    ++cases;
}
static void enter_timer(u8 timer)
{
    u8 i;
    enter_menu();tap(KEY_UP);display(0x6d,0x39,0x76,0x79);
    tap(KEY_OK);
    for(i=1;i<timer;++i)tap(KEY_DOWN);
    tap(KEY_OK);
}
static void schedule_menu_tests(void)
{
    u8 mode,timer,field,i;
    u16 base,step;
    Schedule before,other;
    for(mode=0;mode<2;++mode)for(timer=1;timer<=3;++timer) {
        fresh(mode,INPUT_OFF);settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        for(i=0;i<3;++i)settings.schedule[mode][i].enabled=0;
        settings.schedule[mode][timer-1].enabled=1;
        settings.schedule[mode][timer-1].start=60;settings.schedule[mode][timer-1].end=120;
        base=mode?1500:60;step=mode?50:1;
        settings.schedule[mode][timer-1].target=base;
        before=settings.schedule[mode][timer-1];other=settings.schedule[1-mode][timer-1];
        app_select(SELECT_AUTO);app_second();CHECK(application.target==base);
        application.settings_dirty=0;enter_timer(timer);
        for(field=0;field<6;++field) {
            tap(field?KEY_UP:KEY_DOWN);app_second();
            CHECK(!memcmp(&before,&settings.schedule[mode][timer-1],sizeof(before)));
            CHECK(!application.settings_dirty && application.target==base);
            if(field<5)tap(KEY_OK);
        }
        tap(KEY_OK);CHECK(!memcmp(shown,root_digits[1],4));
        CHECK(!settings.schedule[mode][timer-1].enabled);
        CHECK(settings.schedule[mode][timer-1].target==base+step);
        CHECK(settings.schedule[mode][timer-1].start==121 && settings.schedule[mode][timer-1].end==181);
        CHECK(application.settings_dirty);
        CHECK(!memcmp(&other,&settings.schedule[1-mode][timer-1],sizeof(other)));
        tap(KEY_STOP);CHECK(settings.selected==SELECT_STOP && !application.motor_requested);++cases;
    }
    /* Every schedule field can be abandoned; no live setting is rolled back. */
    for(mode=0;mode<2;++mode)for(timer=1;timer<=3;++timer)for(field=0;field<6;++field) {
        fresh(mode,INPUT_OFF);before=settings.schedule[mode][timer-1];
        enter_timer(timer);for(i=0;i<field;++i)tap(KEY_OK);
        tap(KEY_UP);CHECK(!memcmp(&before,&settings.schedule[mode][timer-1],sizeof(before)));
        tap(KEY_SET);CHECK(!memcmp(shown,root_digits[1],4));
        CHECK(!memcmp(&before,&settings.schedule[mode][timer-1],sizeof(before)));
        CHECK(settings.selected==SELECT_STOP && !application.motor_requested);++cases;
    }
    /* Final OK changes only edited fields, preserving an app update received
       while the editor was open, including the other half of a clock field. */
    fresh(MODE_POWER,INPUT_OFF);enter_timer(1);tap(KEY_OK);tap(KEY_UP);
    settings.schedule[0][0].start=123;settings.schedule[0][0].end=456;
    settings.schedule[0][1].target=42;
    for(i=0;i<5;++i)tap(KEY_OK);
    CHECK(settings.schedule[0][0].target==61 && settings.schedule[0][0].start==123);
    CHECK(settings.schedule[0][0].end==456 && settings.schedule[0][1].target==42);++cases;
}

static void app_mode_menu_exit_tests(void)
{
    u8 mode;
    for(mode=0;mode<2;++mode) {
        fresh(mode,INPUT_OFF);app_select(1);enter_mode();tap(KEY_DOWN);
        CHECK(dp_set(102,DP_ENUM,mode));keys(0,4);
        CHECK(!application.ui_exit_request);
        display(0,(1-mode)?0x54:0x73,0,0); /* Same-mode request retains draft. */
        tap(KEY_OK);source_display(INPUT_OFF);
        CHECK(dp_set(102,DP_ENUM,1-mode));CHECK(application.ui_exit_request);
        keys(0,4);display(0,0x3f,0x71,0x71);
        CHECK(!application.ui_exit_request && settings.mode==1-mode);
        CHECK(settings.selected==SELECT_STOP && !application.motor_requested);
        tap(KEY_SET);CHECK(settings.mode==1-mode && settings.selected==SELECT_AUTO);
        ++cases;
    }
}
static void preset_exit_auto_tests(void)
{
    u8 mode,source,state,preset,i;
    /* User-reported1.1.0 regression: physical1 must select manual1 from
       Auto, like2/3. This explicit requirement replaces the earlier
       assumption that physical1 resumes Auto; it is not a native proof. */
    for(mode=0;mode<2;++mode)for(source=0;source<2;++source)
    for(state=0;state<3;++state)for(preset=1;preset<=3;++preset) {
        fresh(mode,source);settings.stop_contact=STOP_DISABLED;
        settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        for(i=0;i<3;++i) settings.schedule[mode][i].enabled=0;
        settings.schedule[mode][1].enabled=state!=2;
        settings.schedule[mode][1].start=0;settings.schedule[mode][1].end=1439;
        settings.schedule[mode][1].target=mode?1250:35;
        app_contacts(0);tap(KEY_SET);app_second();
        CHECK(settings.selected==SELECT_AUTO);
        if(state==1) app_stop(0); /* Retained/legacy pausedAuto state. */
        CHECK(application.motor_requested==(state==0));
        CHECK(application.paused==(state==1));
        tap(preset);
        CHECK(settings.selected==preset && !application.paused);
        CHECK(application.motor_requested && application.target==settings.preset[mode][preset-1]);
        CHECK(!application.active_schedule && !(leds&8));
        CHECK((leds&7)==(1<<(preset-1)));
        app_second();ui_second();keys(0,4);
        CHECK(settings.selected==preset && application.target==settings.preset[mode][preset-1]);
        CHECK(!application.active_schedule && !(leds&8));
        ++cases;
    }
}
static void idle_seconds(unsigned seconds)
{
    while(seconds--) { tick+=250;ui_second();ui_tick20(0); }
}
static void app_wake_tests(void)
{
    u8 mode,source,run,before_display[4];
    Settings saved_settings;
    Application saved_application;
    /* Wake is an independent UI request. The Tuya tests establish which
       accepted commands raise it; no command or motor behavior is invented
       here. A wake alone must preserve every other application field. */
    for(mode=0;mode<2;++mode)for(source=0;source<4;++source)for(run=0;run<2;++run) {
        fresh(mode,source);settings.stop_contact=STOP_DISABLED;
        settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        if(source<INPUT_VOLTAGE) { if(run)tap(KEY_2); }
        else {
            settings.analog_enabled=run;
            app_inputs_raw(0,2000,2000);keys(0,4);
        }
        CHECK(application.motor_requested==run);
        memcpy(before_display,shown,4);
        CHECK(shown[0] || shown[1] || shown[2] || shown[3]);
        idle_seconds(179);CHECK(!memcmp(before_display,shown,4));
        idle_seconds(1);display(0,0,0,0);
        keys(0,4);display(0,0,0,0); /* No request means no wake. */
        saved_settings=settings;saved_application=application;
        application.ui_wake_request=1;ui_tick20(0);
        CHECK(!application.ui_wake_request);
        CHECK(!memcmp(&saved_settings,&settings,sizeof(settings)));
        CHECK(!memcmp(&saved_application,&application,sizeof(application)));
        CHECK(!memcmp(before_display,shown,4));
        idle_seconds(179);CHECK(!memcmp(before_display,shown,4));
        idle_seconds(1);display(0,0,0,0); /* Request consumed only once. */
        ++cases;
    }
    for(mode=0;mode<2;++mode) {
        fresh(mode,INPUT_OFF);settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        tap(KEY_1);enter_mode();tap(KEY_DOWN);idle_seconds(180);
        memcpy(before_display,shown,4);
        saved_settings=settings;saved_application=application;
        application.ui_wake_request=1;ui_tick20(0);
        CHECK(!memcmp(before_display,shown,4)); /* Retain the unfinished mode draft. */
        CHECK(!memcmp(&saved_settings,&settings,sizeof(settings)));
        CHECK(!memcmp(&saved_application,&application,sizeof(application)));
        idle_seconds(180);
        CHECK(dp_set(102,DP_ENUM,1-mode));CHECK(application.ui_exit_request);
        application.ui_wake_request=1;ui_tick20(0);
        CHECK(!application.ui_wake_request && !application.ui_exit_request);
        CHECK(settings.mode==1-mode && settings.selected==SELECT_STOP);
        CHECK(!application.motor_requested && !application.target);
        display(0,0x3f,0x71,0x71); /* Exit+Old inactivity must not leave it blank. */
        ++cases;
    }
    fresh(MODE_POWER,INPUT_OFF);application.ui_wake_request=1;ui_init();
    CHECK(!application.ui_wake_request);++cases;
}
static void analogue_status_tests(void)
{
    static const u8 signal_digits[2][2][4]={
        {{0,0,0x66,0x7f},{0,0,0x4f,0x07}}, /* 48%,37% at raw2000. */
        {{0x06,0x66,0x3f,0x3f},{0x06,0x3f,0x6d,0x3f}} /* 1400/1050RPM. */
    };
    u8 mode,source,raw,command,i;
    for(mode=0;mode<2;++mode)for(source=INPUT_VOLTAGE;source<=INPUT_CURRENT;++source)
    for(raw=0;raw<2;++raw)for(command=0;command<2;++command) {
        fresh(mode,INPUT_OFF);settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        CHECK(dp_set(156,DP_ENUM,source));keys(0,4);
        display(0,0,0,0x3f); /* Native full-frame entry2CE7: enabled idle is0. */
        app_inputs_raw(0,raw?2000:0,raw?2000:0);keys(0,4);
        if(raw) for(i=0;i<4;++i) CHECK(shown[i]==signal_digits[mode][source-2][i]);
        else display(0,0,0,0x3f);
        if(command) { CHECK(dp_set(121,DP_ENUM,SELECT_STOP));keys(0,4); }
        else tap(KEY_STOP);
        CHECK(!settings.analog_enabled && !application.target && !application.motor_requested);
        display(0,0x3f,0x71,0x71);
        app_inputs_raw(0,raw?2000:0,raw?2000:0);keys(0,4);
        display(0,0x3f,0x71,0x71); /* Signal alone cannot undo explicitStop. */
        if(command) { CHECK(dp_set(157,DP_BOOL,1));keys(0,4); }
        else tap(KEY_1);
        CHECK(settings.analog_enabled && !application.target);
        display(0,0,0,0x3f);
        app_inputs_raw(0,raw?2000:0,raw?2000:0);keys(0,4);
        if(raw) for(i=0;i<4;++i) CHECK(shown[i]==signal_digits[mode][source-2][i]);
        else display(0,0,0,0x3f);
        CHECK(application.motor_requested==raw);
        ++cases;
    }
    for(source=INPUT_VOLTAGE;source<=INPUT_CURRENT;++source) {
        fresh(MODE_POWER,source);keys(0,4);display(0,0,0,0x3f);
        telemetry.fault=255;keys(0,4);display(0x79,0x50,0x50,0);
        keys(1<<KEY_OK,8);display(0x3f,0x86,0x66,0x3f); /* Held clock still has priority. */
        keys(0,1);display(0x79,0x50,0x50,0);
        telemetry.fault=4;keys(0,4);display(0x79,0x40,0x3f,0x66);
        telemetry.fault=0;keys(0,4);display(0,0,0,0x3f);
        ++cases;
    }
}
static void menu_arrow_tests(void)
{
    u8 mode,source,direction,i,item,button,expected;
    for(mode=0;mode<2;++mode)for(source=0;source<2;++source)for(direction=0;direction<2;++direction) {
        fresh(mode,source);enter_menu();item=0;button=direction?KEY_UP:KEY_DOWN;
        for(i=0;i<5;++i) {
            tap(button);item=(u8)((item+(direction?1:4))%5);
            CHECK(!memcmp(shown,root_digits[item],4));
        }
        tap(KEY_UP);tap(KEY_OK); /* S1. */
        item=1;
        for(i=0;i<3;++i) {
            tap(button);item=(u8)((item-1+(direction?2:1))%3+1);
            display(0x6d,0,item==1?0x06:item==2?0x5b:0x4f,0);
        }
        ++cases;
    }
    for(mode=0;mode<2;++mode)for(source=0;source<4;++source)for(direction=0;direction<2;++direction) {
        fresh(mode,source);enter_mode();tap(KEY_OK);
        button=direction?KEY_UP:KEY_DOWN;expected=(u8)((source+(direction?1:3))%4);
        tap(button);CHECK(settings.input==source);source_display(expected);
        tap(KEY_OK);CHECK(settings.input==expected);++cases;
    }
}
static void analogue_menu_order_tests(void)
{
    u8 mode,source,direction,i,item;
    for(mode=0;mode<2;++mode)for(source=2;source<4;++source)for(direction=0;direction<2;++direction) {
        fresh(mode,source);enter_menu();item=0;
        for(i=0;i<4;++i) {
            tap(direction?KEY_UP:KEY_DOWN);
            item=(u8)((item+(direction?1:4))%5);
            if(item==1)item=direction?2:0;
            CHECK(!memcmp(shown,root_digits[item],4));
            CHECK(memcmp(shown,root_digits[1],4));
        }
        ++cases;
    }
}
static void prime_live_tests(void)
{
    u8 mode,field,direction,confirm,button;
    u16 base,expected;
    for(mode=0;mode<2;++mode)for(field=0;field<2;++field)
    for(direction=0;direction<2;++direction)for(confirm=0;confirm<2;++confirm) {
        fresh(mode,INPUT_OFF);settings.prime_target[mode]=mode?1500:60;
        settings.prime_minutes[0]=settings.prime_minutes[1]=5;
        application.settings_dirty=0;enter_menu();tap(KEY_OK);if(field)tap(KEY_OK);
        base=field?5:mode?1500:60;
        expected=(u16)(base+(direction?1:-1)*(mode && !field?50:1));
        button=direction?KEY_UP:KEY_DOWN;tap(button);
        CHECK(settings.prime_target[mode]==(mode?1500:60));
        CHECK(settings.prime_minutes[0]==5 && settings.prime_minutes[1]==5 && !application.settings_dirty);
        if(confirm) { if(!field)tap(KEY_OK);tap(KEY_OK); }
        else tap(KEY_SET);
        if(field)CHECK(settings.prime_minutes[0]==(confirm?expected:base) && settings.prime_minutes[1]==(confirm?expected:base));
        else CHECK(settings.prime_target[mode]==(confirm?expected:base));
        CHECK(!memcmp(shown,root_digits[0],4));++cases;
    }
}

static void stop_live_tests(void)
{
    u8 mode,initial,direction,confirm,expected;
    for(mode=0;mode<2;++mode)for(initial=0;initial<3;++initial)
    for(direction=0;direction<2;++direction)for(confirm=0;confirm<2;++confirm) {
        fresh(mode,INPUT_OFF);settings.stop_contact=initial;application.settings_dirty=0;
        enter_root(3);tap(KEY_OK);expected=(u8)((initial+(direction?1:2))%3);
        tap(direction?KEY_UP:KEY_DOWN);
        CHECK(settings.stop_contact==initial && !application.settings_dirty);
        tap(confirm?KEY_OK:KEY_SET);
        CHECK(settings.stop_contact==(confirm?expected:initial));
        CHECK(!memcmp(shown,root_digits[3],4));++cases;
    }
}

static void preset_priming_arrow_tests(void)
{
    u8 mode,preset,direction,remaining;
    u16 before,target;
    for(mode=0;mode<2;++mode)for(preset=1;preset<=3;++preset)
    for(direction=0;direction<2;++direction)for(remaining=0;remaining<2;++remaining) {
        fresh(mode,INPUT_OFF);settings.preset[mode][preset-1]=mode?1500:60;
        tap(preset);application.prime_seconds=remaining?120:1;
        before=settings.preset[mode][preset-1];target=application.target;
        application.settings_dirty=0;tap(direction?KEY_UP:KEY_DOWN);
        CHECK(settings.preset[mode][preset-1]==before && !application.settings_dirty);
        CHECK(application.target==target && application.prime_seconds==(remaining?120:1));
        application.prime_seconds=0;app_evaluate();
        tap(direction?KEY_UP:KEY_DOWN);
        CHECK(settings.preset[mode][preset-1]==(u16)(before+(direction?1:-1)*(mode?50:1)));
        ++cases;
    }
}
static void transaction_key_tests(void)
{
    static const u8 fields[5]={2,7,2,1,2};
    u8 item,field,i,owner,exit_kind,origin,order,bits;
    u16 target,prime;
    Settings before;
    /* All editor phases: SET discards on release, then a new root SET exits.
       Neither step may issue Stop or change an existing control owner. */
    for(owner=0;owner<4;++owner)for(item=0;item<5;++item)for(field=0;field<fields[item];++field) {
        if(owner>=2 && item==1)continue; /* SCHE is hidden for analogue. */
        fresh(MODE_POWER,owner>=2?owner:INPUT_OFF);
        settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        if(owner==0)app_select(2);
        else if(owner==1) {
            settings.schedule[0][0].enabled=1;settings.schedule[0][0].end=200;
            settings.schedule[0][0].target=55;app_select(SELECT_AUTO);app_second();
        } else app_inputs(0,10000,20000);
        CHECK(application.motor_requested);target=application.target;prime=application.prime_seconds;
        application.settings_dirty=0;before=settings;enter_root(item);tap(KEY_OK);
        for(i=0;i<field;++i)tap(KEY_OK);
        tap(KEY_UP);CHECK(!memcmp(&settings,&before,sizeof(settings)));
        CHECK(!application.settings_dirty && !application.clock_dirty);
        keys(1<<KEY_SET,600); /* Holding in setup does not navigate or reset. */
        CHECK(!application.factory_request && !application.settings_dirty);
        CHECK(application.target==target && application.prime_seconds==prime);
        keys(0,8);CHECK(!memcmp(shown,root_digits[item],4));
        CHECK(!memcmp(&settings,&before,sizeof(settings)) && application.minute==100);
        CHECK(application.motor_requested && application.target==target);
        CHECK(!application.clock_dirty && !application.settings_dirty);
        keys(1<<KEY_SET,600);CHECK(!application.factory_request);
        CHECK(!memcmp(shown,root_digits[item],4));keys(0,8);
        CHECK(!memcmp(&settings,&before,sizeof(settings)) && application.motor_requested);
        CHECK(application.target==target && !application.settings_dirty);
        keys(1<<KEY_OK,8);CHECK(shown[1]&0x80);keys(0,8); /* Now STATUS. */
        ++cases;
    }
    /* Normal conditions resume on root exit: Auto can expire, and analogue
       can follow a new signal, without turning either permission off. */
    fresh(MODE_POWER,INPUT_OFF);settings.prime_minutes[0]=0;
    settings.schedule[0][0].enabled=1;settings.schedule[0][0].end=200;
    app_select(SELECT_AUTO);app_second();enter_menu();tap(KEY_OK);tap(KEY_DOWN);
    application.minute=300;app_second();CHECK(application.motor_requested);
    tap(KEY_SET);app_second();CHECK(application.motor_requested);
    tap(KEY_SET);app_second();CHECK(!application.motor_requested && settings.selected==SELECT_AUTO);++cases;
    fresh(MODE_POWER,INPUT_VOLTAGE);settings.prime_minutes[0]=0;
    app_inputs(0,10000,20000);enter_menu();tap(KEY_OK);tap(KEY_DOWN);
    app_inputs(0,0,0);CHECK(application.motor_requested);tap(KEY_SET);tap(KEY_SET);app_inputs(0,0,0);
    CHECK(!application.motor_requested && settings.analog_enabled);++cases;
    /* Multiple unfinished fields are discarded together, preserving the last
       confirmed editor rather than reverting a global settings snapshot. */
    fresh(MODE_POWER,INPUT_OFF);enter_menu();tap(KEY_OK);tap(KEY_DOWN);tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);
    CHECK(settings.prime_target[0]==99 && settings.prime_minutes[0]==6);
    tap(KEY_OK);tap(KEY_DOWN);tap(KEY_OK);tap(KEY_UP);tap(KEY_SET);
    CHECK(settings.prime_target[0]==99 && settings.prime_minutes[0]==6);
    tap(KEY_UP);tap(KEY_OK);tap(KEY_OK);before=settings;
    for(i=0;i<6;++i) {tap(KEY_UP);if(i<5)tap(KEY_OK);}tap(KEY_SET);
    CHECK(!memcmp(&settings,&before,sizeof(settings)));CHECK(!memcmp(shown,root_digits[1],4));++cases;
    /* SET+OK cannot save. Test simultaneous release and either release order. */
    for(order=0;order<3;++order) {
        fresh(MODE_POWER,INPUT_OFF);app_select(2);enter_menu();tap(KEY_OK);tap(KEY_DOWN);tap(KEY_OK);
        keys((1<<KEY_SET)|(1<<KEY_OK),8);
        if(order==1)keys(1<<KEY_OK,8);if(order==2)keys(1<<KEY_SET,8);keys(0,8);
        CHECK(settings.prime_target[0]==100 && settings.selected==2);
        CHECK(!memcmp(shown,root_digits[0],4));++cases;
    }
    /* Suppressed arrows cannot leak into a new screen through autorepeat,
       even when held for longer than the AP-pairing threshold after SET. */
    for(origin=0;origin<2;++origin)for(item=0;item<3;++item)for(order=0;order<2;++order) {
        fresh(MODE_POWER,INPUT_OFF);settings.prime_minutes[0]=0;app_select(1);
        enter_menu();if(origin) {tap(KEY_OK);tap(KEY_DOWN);}
        before=settings;application.settings_dirty=0;
        bits=item==0?(1<<KEY_UP):item==1?(1<<KEY_DOWN):(1<<KEY_UP)|(1<<KEY_DOWN);
        keys((u8)(bits|(1<<KEY_SET)),8);
        if(order) {keys(1<<KEY_SET,300);keys(0,8);}
        else {keys(bits,300);keys(0,8);}
        CHECK(!memcmp(&settings,&before,sizeof(settings)) && !application.settings_dirty);
        CHECK(!application.pairing_request && settings.selected==1 && application.motor_requested);
        if(origin) {
            CHECK(!memcmp(shown,root_digits[0],4));tap(KEY_UP);
            CHECK(!memcmp(shown,root_digits[1],4));
        } else {tap(KEY_DOWN);CHECK(settings.preset[0][0]==59);}
        ++cases;
    }
    /* Forced exits invalidate a held SET, including a press not yet debounced. */
    for(origin=0;origin<3;++origin)for(exit_kind=0;exit_kind<3;++exit_kind) {
        fresh(MODE_POWER,INPUT_OFF);app_select(1);
        if(origin)enter_menu();if(origin==2) {tap(KEY_OK);tap(KEY_DOWN);}
        keys(1<<KEY_SET,8);
        if(exit_kind==0) {keys((1<<KEY_SET)|(1<<KEY_2),8);keys(1<<KEY_SET,8);}
        else if(exit_kind==1) {CHECK(dp_set(102,DP_ENUM,MODE_SPEED));keys(1<<KEY_SET,8);}
        else {keys((1<<KEY_SET)|(1<<KEY_STOP),8);keys(1<<KEY_SET,8);}
        keys(1<<KEY_SET,600);keys(0,8);
        CHECK(!application.factory_request && settings.prime_target[0]==100);
        CHECK(settings.selected==(exit_kind==0?2:SELECT_STOP));
        CHECK(application.motor_requested==(exit_kind==0));++cases;
    }
    fresh(MODE_POWER,INPUT_OFF);keys(1<<KEY_SET,1);CHECK(dp_set(102,DP_ENUM,MODE_SPEED));
    keys(1<<KEY_SET,600);keys(0,8);CHECK(settings.selected==SELECT_STOP && !application.factory_request);++cases;
    /* Red has priority over SET, OK and both arrows, and exits any editor. */
    for(item=0;item<5;++item) {
        fresh(MODE_POWER,INPUT_OFF);app_select(1);enter_root(item);tap(KEY_OK);tap(KEY_UP);
        keys((1<<KEY_STOP)|(1<<KEY_SET)|(1<<KEY_OK)|(1<<KEY_UP)|(1<<KEY_DOWN),8);keys(0,8);
        CHECK(!application.motor_requested && settings.selected==SELECT_STOP);
        display(0,0x3f,0x71,0x71);CHECK(settings.prime_target[0]==100);++cases;
    }
    /* Debounced release: the first three released samples do not navigate. */
    fresh(MODE_POWER,INPUT_OFF);enter_root(3);tap(KEY_OK);tap(KEY_UP);
    keys(1<<KEY_SET,8);keys(0,3);display(0,0,0x5c,0x73);
    keys(0,1);CHECK(!memcmp(shown,root_digits[3],4));++cases;
    fresh(MODE_POWER,INPUT_OFF);app_select(1);
    keys((1<<KEY_UP)|(1<<KEY_DOWN),255);keys(0,8);CHECK(application.pairing_request);
    keys((1<<KEY_STOP)|(1<<KEY_UP)|(1<<KEY_DOWN),8);keys(0,8);
    CHECK(!application.motor_requested && !application.pairing_request);display(0,0x3f,0x71,0x71);++cases;
    /* Commit both Cont choices only on its final OK. */
    fresh(MODE_POWER,INPUT_OFF);application.settings_dirty=0;enter_mode();tap(KEY_UP);tap(KEY_OK);tap(KEY_UP);
    CHECK(settings.mode==MODE_POWER && settings.input==INPUT_OFF && !application.settings_dirty);
    tap(KEY_OK);CHECK(settings.mode==MODE_SPEED && settings.input==INPUT_DIO && application.settings_dirty);
    CHECK(!memcmp(shown,root_digits[4],4));++cases;
    fresh(MODE_POWER,INPUT_OFF);keys((1<<KEY_UP)|(1<<KEY_DOWN),255);keys(0,8);
    for(i=0;i<179;++i)ui_second();keys(0,4);display(0,0x77,0x73,0);
    ui_second();application.ui_wake_request=1;keys(0,4);display(0,0x3f,0x71,0x71);++cases;
    /* The all-released reset/boot handshake must rearm the very next press;
       there need not be a second idle sample before a new SET gesture. */
    for(i=0;i<2;++i) {
        fresh(MODE_POWER,INPUT_OFF);
        if(i) {keys(1<<KEY_SET,505);CHECK(application.factory_request);}
        else ui_boot();
        tick+=625;ui_tick20(0);
        keys(1<<KEY_SET,8);keys(0,8);
        CHECK(settings.selected==SELECT_AUTO);++cases;
    }
}

int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc>1) {
        if(!strcmp(argv[1],"mode"))local_mode_tests();
        else if(!strcmp(argv[1],"input"))input_transition_tests();
        else if(!strcmp(argv[1],"stop"))analogue_stop_tests();
        else if(!strcmp(argv[1],"reset"))factory_threshold_tests();
        else if(!strcmp(argv[1],"shared"))shared_prime_and_clock_tests();
        else if(!strcmp(argv[1],"schedule"))schedule_menu_tests();
        else if(!strcmp(argv[1],"app_mode_exit"))app_mode_menu_exit_tests();
        else if(!strcmp(argv[1],"preset_exit_auto"))preset_exit_auto_tests();
        else if(!strcmp(argv[1],"app_wake"))app_wake_tests();
        else if(!strcmp(argv[1],"analog_status"))analogue_status_tests();
        else if(!strcmp(argv[1],"menu_arrows"))menu_arrow_tests();
        else if(!strcmp(argv[1],"analog_menu_order"))analogue_menu_order_tests();
        else if(!strcmp(argv[1],"transactions"))transaction_key_tests();
        else if(!strcmp(argv[1],"prime_live"))prime_live_tests();
        else if(!strcmp(argv[1],"stop_live"))stop_live_tests();
        else if(!strcmp(argv[1],"priming_arrows"))preset_priming_arrow_tests();
        else CHECK(0);
    } else {
        local_mode_tests();input_transition_tests();analogue_stop_tests();
        factory_threshold_tests();shared_prime_and_clock_tests();
        schedule_menu_tests();
        app_mode_menu_exit_tests();
        preset_exit_auto_tests();
        app_wake_tests();
        analogue_status_tests();
        menu_arrow_tests();analogue_menu_order_tests();prime_live_tests();
        stop_live_tests();preset_priming_arrow_tests();transaction_key_tests();
    }
    printf("PASS: BEN5 transactional UI %u key-path cases, %u assertions\n",cases,checks);
    return 0;
}
