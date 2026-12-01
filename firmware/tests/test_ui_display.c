#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"

static u16 ticks;
static u8 shown[4], shown_leds;
static unsigned assertions;
static const char *group;
#define CHECK(x) do { ++assertions; if(!(x)) { fprintf(stderr,"FAIL [%s] line %d: %s\n",group,__LINE__,#x); exit(1); } } while(0)
u16 board_ticks(void) { return ticks; }
void board_display(const u8 *data,u8 leds) { memcpy(shown,data,4); shown_leds=leds; }
static void frame(u8 a,u8 b,u8 c,u8 d)
{
    CHECK(shown[0]==a && shown[1]==b && shown[2]==c && shown[3]==d);
}
static void key(u8 mask,unsigned duration)
{
    unsigned i;
    for(i=0;i<duration;++i) { ticks+=5; ui_tick20(mask); }
}
static void tap(u8 k) { key((u8)(1<<k),8); key(0,8); }
static void phase(u8 visible) { ticks=visible ? 125:0; ui_tick20(0); }
static void fresh(void)
{
    memset(&settings,0,sizeof(settings));
    memset(&application,0,sizeof(application));
    memset(&telemetry,0,sizeof(telemetry));
    settings_defaults(); settings.input=INPUT_OFF;
    telemetry.online=1; telemetry.power_percent=60; telemetry.rpm=2000;
    application.clock_valid=1; application.minute=12*60+34;
    ticks=0; app_init(); ui_init(); key(0,8);
}
static void setup(void) { key((u8)(1<<KEY_SET),155); key(0,8); }

static void labels(void)
{
    /* r3.04 2C05..2C29, arguments to display writer2634. */
    fresh(); setup(); frame(0,0x73,0x50,0x10);
    tap(KEY_UP); frame(0x6d,0x39,0x76,0x79);
    tap(KEY_UP); frame(0x39,0x30,0x5c,0x58);
    tap(KEY_UP); frame(0x6d,0x78,0x5c,0x73);
    tap(KEY_UP); frame(0x39,0x5c,0x54,0x78);
    tap(KEY_UP); frame(0,0x73,0x50,0x10);
    tap(KEY_DOWN); frame(0x39,0x5c,0x54,0x78);
}
static void timer_labels(void)
{
    /* r3.04 2BA2..2BAF: S, space, timer digit, space. */
    fresh(); setup(); tap(KEY_UP); tap(KEY_OK);
    frame(0x6d,0,0x06,0);
    tap(KEY_DOWN); frame(0x6d,0,0x5b,0);
    tap(KEY_DOWN); frame(0x6d,0,0x4f,0);
    tap(KEY_DOWN); frame(0x6d,0,0x06,0);
    tap(KEY_UP); frame(0x6d,0,0x4f,0);
    tap(KEY_UP); frame(0x6d,0,0x5b,0);
}
static void submenu_labels(void)
{
    fresh(); setup(); tap(KEY_UP); tap(KEY_OK); tap(KEY_OK);
    frame(0,0x5c,0x71,0x71); /* Disabled timer: " oFF". */
    tap(KEY_UP); frame(0,0,0x5c,0x54); /* Enabled: "  on". */
    fresh(); setup(); tap(KEY_UP); tap(KEY_UP); tap(KEY_UP); tap(KEY_OK);
    frame(0,0,0x58,0x38); /* Stop: "  cL". */
    tap(KEY_UP); frame(0,0,0x5c,0x73);
    tap(KEY_UP); frame(0,0x54,0x5c,0x78);
    tap(KEY_OK); tap(KEY_UP); tap(KEY_OK);
    frame(0,0x73,0,0);
    tap(KEY_UP); frame(0,0x54,0,0);
    tap(KEY_OK); frame(0,0x5c,0x71,0x71);
    tap(KEY_UP); frame(0,0x5e,0x10,0x54);
    tap(KEY_UP); frame(0x3f,0x40,0x06,0x3f);
    tap(KEY_UP); frame(0x66,0x40,0x5b,0x3f);
    fresh(); frame(0,0x3f,0x71,0x71);
    tap(KEY_SET); frame(0x77,0x1c,0x78,0x5c);
}
static void numeric_blink(void)
{
    u8 mode;
    for(mode=0;mode<2;++mode) {
        fresh(); settings.mode=mode; setup(); tap(KEY_OK);
        phase(0); frame(0,0,0,0);
        phase(1);
        if(mode) frame(0x5b,0x7f,0x6d,0x3f); else frame(0,0x06,0x3f,0x3f);
        tap(KEY_DOWN); CHECK(settings.prime_target[mode]==(mode ? 2850:100));
        tap(KEY_OK); CHECK(settings.prime_target[mode]==(mode ? 2850:100));
        phase(0); frame(0,0,0,0); /* Priming duration is also editable. */
        phase(1); frame(0,0x3f,0x6d,0);
        tap(KEY_UP); tap(KEY_OK); CHECK(settings.prime_minutes[mode]==6);
        CHECK(settings.prime_target[mode]==(mode ? 2800:99));
        tap(KEY_UP); tap(KEY_OK); tap(KEY_OK); tap(KEY_OK); /* Timer target. */
        phase(0); frame(0,0,0,0);
        phase(1);
        if(mode) frame(0x5b,0x3f,0x3f,0x3f); else frame(0,0,0x7d,0x3f);
        tap(KEY_UP); CHECK(settings.schedule[mode][0].target==(mode ? 2000:60));
        tap(KEY_OK); CHECK(settings.schedule[mode][0].target==(mode ? 2000:60));
        tap(KEY_OK); tap(KEY_OK); tap(KEY_OK); tap(KEY_OK);
        CHECK(settings.schedule[mode][0].target==(mode ? 2050:61));
    }
    /* The normal target display is not an edit field and must not blink away. */
    fresh(); app_select(1); phase(0); frame(0,0,0x7d,0x3f);
    phase(1); frame(0,0,0x7d,0x3f);
}
static void clock_separator(void)
{
    fresh(); key((u8)(1<<KEY_OK),8);
    /* Original24AE sets F7.bit7. FA.bit5 is a different panel indicator. */
    frame(0x06,0x5b|0x80,0x4f,0x66); CHECK(!(shown_leds&0x20));
    CHECK(!(shown[0]&0x80) && !(shown[2]&0x80) && !(shown[3]&0x80));
}
static void numeric_limits(void)
{
    u8 mode, maximum, direction;
    u16 target;
    for(mode=0;mode<2;++mode) for(maximum=0;maximum<2;++maximum) {
        target=mode ? (maximum ? 2850:1000):(maximum ? 100:5);
        direction=maximum ? KEY_UP:KEY_DOWN;
        fresh(); settings.mode=mode; settings.prime_target[mode]=target;
        settings.prime_minutes[mode]=maximum ? 10:0;
        setup(); tap(KEY_OK); tap(direction); tap(KEY_OK);
        CHECK(settings.prime_target[mode]==target);
        tap(direction); tap(KEY_OK);
        CHECK(settings.prime_minutes[mode]==(maximum ? 10:0));
        fresh(); settings.mode=mode; settings.schedule[mode][0].target=target;
        setup(); tap(KEY_UP); tap(KEY_OK); tap(KEY_OK); tap(KEY_OK);
        tap(direction); tap(KEY_OK); CHECK(settings.schedule[mode][0].target==target);
    }
    /* Clock fields and enumerated choices still wrap as before. */
    fresh(); application.minute=23*60+59;
    setup(); tap(KEY_UP); tap(KEY_UP); tap(KEY_OK);
    tap(KEY_UP); tap(KEY_OK); tap(KEY_UP); tap(KEY_OK);
    CHECK(application.minute==0);
    fresh(); application.minute=0;
    setup(); tap(KEY_UP); tap(KEY_UP); tap(KEY_OK);
    tap(KEY_DOWN); tap(KEY_OK); tap(KEY_DOWN); tap(KEY_OK);
    CHECK(application.minute==23*60+59);
    fresh(); settings.mode=MODE_SPEED; settings.input=INPUT_CURRENT;
    settings.stop_contact=STOP_DISABLED; setup();
    tap(KEY_UP); tap(KEY_UP); tap(KEY_OK); /* Analogue root skips SCHE. */
    tap(KEY_UP); tap(KEY_OK); CHECK(settings.stop_contact==STOP_CLOSED);
    tap(KEY_UP); tap(KEY_OK); tap(KEY_UP); tap(KEY_OK);
    CHECK(settings.mode==MODE_SPEED); /* Mode remains a draft until final OK. */
    tap(KEY_UP); tap(KEY_OK); CHECK(settings.input==INPUT_OFF);
    CHECK(settings.mode==MODE_POWER); /* Final input OK applies both choices. */
}
static void clock_release(void)
{
    fresh(); app_select(1); key((u8)(1<<KEY_OK),8);
    key(0,1); /* One released sample: do not wait for debounce or five seconds. */
    frame(0,0,0x7d,0x3f); CHECK(!(shown[1]&0x80));
    key(0,8); ui_second(); ui_tick20(0); frame(0,0,0x7d,0x3f);
    fresh(); key((u8)(1<<KEY_OK),8); key(0,1);
    frame(0,0x3f,0x71,0x71); CHECK(!(shown[1]&0x80));
}
static void held_clock(void)
{
    unsigned i;
    fresh(); tap(KEY_SET); /* Clock takes precedence over the brief Auto label. */
    key((u8)(1<<KEY_OK),8); frame(0x06,0x5b|0x80,0x4f,0x66);
    for(i=0;i<185;++i) { ui_second(); key((u8)(1<<KEY_OK),50); }
    frame(0x06,0x5b|0x80,0x4f,0x66);
    application.minute=12*60+35; ui_tick20((u8)(1<<KEY_OK));
    frame(0x06,0x5b|0x80,0x4f,0x6d);
    key(0,1); CHECK(!(shown[1]&0x80));
    fresh(); application.clock_valid=0; key((u8)(1<<KEY_OK),8);
    frame(0x40,0x40,0x40,0x40); CHECK(!(shown[1]&0x80));
    key(0,1); frame(0,0x3f,0x71,0x71);
}
static void clock_edit(void)
{
    fresh(); setup(); tap(KEY_UP); tap(KEY_UP); tap(KEY_OK);
    phase(0); frame(0,0x80,0x4f,0x66); CHECK(!(shown_leds&0x20));
    phase(1); frame(0x06,0x5b|0x80,0x4f,0x66);
    tap(KEY_UP); CHECK(application.minute==12*60+34);
    tap(KEY_OK); phase(0); frame(0x06,0x4f|0x80,0,0);
    phase(1); frame(0x06,0x4f|0x80,0x4f,0x66);
    tap(KEY_UP); tap(KEY_OK); CHECK(application.minute==13*60+35);
    CHECK(application.clock_dirty); frame(0x39,0x30,0x5c,0x58);
    /* Schedule times retain their separator while only the edited pair blinks. */
    tap(KEY_DOWN); tap(KEY_OK); tap(KEY_OK); tap(KEY_OK); tap(KEY_OK);
    phase(0); frame(0,0x80,0x3f,0x3f);
    tap(KEY_OK); phase(0); frame(0x3f,0x3f|0x80,0,0);
    tap(KEY_OK); phase(0); frame(0,0x80,0x3f,0x3f);
    tap(KEY_OK); phase(0); frame(0x3f,0x3f|0x80,0,0);
}
static void preset_targets(void)
{
    static const u8 expected[2][3][4]={
        {{0,0,0x7d,0x3f},{0,0,0x7f,0x3f},{0,0x06,0x3f,0x3f}},
        {{0x5b,0x3f,0x3f,0x3f},{0x5b,0x66,0x3f,0x3f},{0x5b,0x7f,0x6d,0x3f}}
    };
    u8 mode,p,i;
    for(mode=0;mode<2;++mode) for(p=0;p<3;++p) {
        fresh(); settings.mode=mode; telemetry.rpm=telemetry.power_percent=1;
        tap((u8)(KEY_1+p)); CHECK(settings.selected==p+1);
        CHECK(application.prime_seconds!=0);
        for(i=0;i<4;++i) CHECK(shown[i]==expected[mode][p][i]);
        telemetry.rpm=2345; telemetry.power_percent=12;
        ui_second(); ui_tick20(0);
        for(i=0;i<4;++i) CHECK(shown[i]==expected[mode][p][i]);
        application.prime_seconds=0; app_evaluate(); ui_tick20(0);
        for(i=0;i<4;++i) CHECK(shown[i]==expected[mode][p][i]);
    }
    /* User-confirmed Auto exit: all physical presets immediately clear
       the Auto label/LED and show their configured value, including1. */
    for(mode=0;mode<2;++mode) for(p=0;p<3;++p) {
        fresh();settings.mode=mode;
        settings.prime_minutes[0]=settings.prime_minutes[1]=0;
        settings.schedule[mode][0].enabled=1;
        settings.schedule[mode][0].target=mode?1250:35;
        tap(KEY_SET);app_second();CHECK(settings.selected==SELECT_AUTO);
        tap((u8)(KEY_1+p));
        CHECK(settings.selected==p+1 && application.motor_requested && !application.paused);
        CHECK(!(shown_leds&8) && (shown_leds&7)==(1<<p));
        for(i=0;i<4;++i) CHECK(shown[i]==expected[mode][p][i]);
    }
    /* Changing presets clears the previous arrow edit and Auto overlay. */
    fresh(); settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    tap(KEY_1); tap(KEY_UP); tap(KEY_2); frame(0,0,0x7f,0x3f);
    tap(KEY_SET); tap(KEY_2); frame(0,0,0x7f,0x3f);
    telemetry.fault=4; ui_tick20(0); frame(0x79,0x40,0x3f,0x66);
    /* Auto uses the requested output, including priming, then schedule target. */
    fresh(); settings.schedule[0][0].enabled=1; settings.schedule[0][0].target=75;
    tap(KEY_SET); app_inputs_raw(0,0,0); ui_second(); ui_tick20(0); frame(0,0x06,0x3f,0x3f);
    application.prime_seconds=0; app_evaluate(); ui_tick20(0); frame(0,0,0x07,0x6d);
    telemetry.power_percent=1; ui_tick20(0); frame(0,0,0x07,0x6d);
    /* Analog normal display also follows the commanded value. */
    fresh(); settings.input=INPUT_VOLTAGE; settings.analog_enabled=1;
    settings.prime_minutes[0]=0; app_inputs(0,8000,0); ui_tick20(0);
    frame(0,0,0x7f,0x3f);
    telemetry.power_percent=2; ui_tick20(0); frame(0,0,0x7f,0x3f);
}
static void off_exits_auto(void)
{
    u8 scenario;
    unsigned i;
    for(scenario=0;scenario<4;++scenario) {
        fresh(); settings.schedule[0][0].enabled=1;
        if(scenario==3) {
            settings.prime_minutes[0]=settings.prime_minutes[1]=0;
            tap(KEY_1); tap(KEY_UP);
        }
        tap(KEY_SET); CHECK(settings.selected==SELECT_AUTO);
        if(scenario==1) { ui_second(); key(0,8); }
        if(scenario==2) key((u8)(1<<KEY_OK),8);
        if(scenario==2) key((u8)((1<<KEY_STOP)|(1<<KEY_OK)),8);
        else key((u8)(1<<KEY_STOP),8);
        CHECK(settings.selected==SELECT_STOP && !application.paused);
        CHECK(!application.target && !application.motor_requested && !application.active_schedule);
        CHECK(!(shown_leds&0x08)); frame(0,0x3f,0x71,0x71);
        key(0,8);
        for(i=0;i<5;++i) { ui_second(); app_second(); ui_tick20(0); }
        CHECK(settings.selected==SELECT_STOP); CHECK(!(shown_leds&0x08));
        frame(0,0x3f,0x71,0x71);
        tap(KEY_1); CHECK(settings.selected==1 && !application.paused);
        frame(0,0,0x7d,scenario==3 ? 0x06:0x3f);
    }
    /* A stale paused Auto state is cleared by the same short OFF action. */
    fresh(); app_select(SELECT_AUTO); application.paused=1;
    tap(KEY_STOP); CHECK(settings.selected==SELECT_STOP && !application.paused);
    CHECK(!(shown_leds&0x08)); frame(0,0x3f,0x71,0x71);
}
static void centered_prime_time(void)
{
    static const u8 values[3]={0,5,10};
    static const u8 expected[3][2]={{0x3f,0x3f},{0x3f,0x6d},{0x06,0x3f}};
    u8 i,mode;
    for(mode=0;mode<2;++mode) for(i=0;i<3;++i) {
        fresh(); settings.mode=mode; settings.prime_minutes[mode]=values[i];
        setup(); tap(KEY_OK); tap(KEY_OK);
        phase(1); frame(0,expected[i][0],expected[i][1],0);
        phase(0); frame(0,0,0,0);
        phase(1); frame(0,expected[i][0],expected[i][1],0);
        CHECK(!(shown_leds&0x20)); tap(KEY_OK);
        CHECK(settings.prime_minutes[mode]==values[i]);
    }
}
static void sample(u16 elapsed,u8 keys) { ticks+=elapsed; ui_tick20(keys); }
static void set_elapsed(void)
{
    u16 started;
    unsigned i;
    u8 set=(u8)(1<<KEY_SET);
    fresh(); started=ticks; sample(0,set);
    sample(25,set); sample(100,set); sample(25,set); /* Debounced after150ticks. */
    sample(599,set); frame(0,0x3f,0x71,0x71); CHECK((u16)(ticks-started)==749);
    sample(1,set); frame(0,0x73,0x50,0x10); CHECK(settings.selected==SELECT_STOP);
    /* Factory reset uses the same hardware clock even with very few calls. */
    settings.preset[0][0]=88; sample(1749,set); CHECK(!application.factory_request);
    sample(1,set); CHECK(application.factory_request && settings.preset[0][0]==60);
    fresh(); sample(0,set);
    for(i=0;i<200;++i) sample(0,set); /* Many scheduler calls cannot make3seconds. */
    frame(0,0x3f,0x71,0x71); CHECK(!application.factory_request);
    /* Unsigned elapsed time remains correct when the16-bit4ms timer wraps. */
    fresh(); ticks=65500; sample(0,set); sample(5,set); sample(5,set); sample(5,set);
    sample(734,set); frame(0,0x3f,0x71,0x71);
    sample(1,set); frame(0,0x73,0x50,0x10);
    /* A brief raw release restarts the required continuous hold. */
    fresh(); sample(0,set); sample(5,set); sample(5,set); sample(5,set); sample(734,set);
    sample(0,0); sample(1,set); sample(749,set); frame(0,0x3f,0x71,0x71);
    sample(1,set); frame(0,0x73,0x50,0x10);
    /* Release just before the threshold must not open setup during debounce. */
    fresh(); sample(0,set); sample(5,set); sample(5,set); sample(5,set); sample(734,set);
    sample(1,0); sample(5,0); sample(5,0); sample(5,0);
    CHECK(settings.selected==SELECT_AUTO); frame(0x77,0x1c,0x78,0x5c);
}
static void same_schedule(const Schedule *a,const Schedule *b)
{
    CHECK(a->enabled==b->enabled && a->target==b->target && a->start==b->start && a->end==b->end);
}
static void schedule_editor(u8 index)
{
    u8 i;
    setup(); tap(KEY_UP); tap(KEY_OK);
    for(i=0;i<index;++i) tap(KEY_UP);
    tap(KEY_OK); /* Begin the private record at ON/OFF. */
}
static void live_schedule(const Schedule *before,u8 mode,u8 index,u16 target)
{
    same_schedule(&settings.schedule[mode][index],before);
    app_evaluate(); /* Auto's normal independent service still reads the old record. */
    CHECK(application.target==target && application.motor_requested==(target!=0));
    CHECK(!application.settings_dirty);
}
static void schedule_transaction(void)
{
    Schedule before[2][3];
    u8 mode,index,enabled,m,i;
    u16 target,next;
    for(mode=0;mode<2;++mode) for(index=0;index<3;++index) for(enabled=0;enabled<2;++enabled) {
        fresh(); settings.mode=mode; settings.prime_minutes[mode]=0;
        settings.schedule[mode][index].enabled=enabled;
        target=settings.schedule[mode][index].target;
        next=target+(mode ? 50:1);
        if(next>(mode ? 2850:100)) next=target;
        app_select(SELECT_AUTO); memcpy(before,settings.schedule,sizeof(before));
        schedule_editor(index); application.settings_dirty=0;
        tap(KEY_UP); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_OK); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_UP); tap(KEY_OK); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_UP); tap(KEY_OK); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_UP); tap(KEY_OK); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_UP); tap(KEY_OK); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        tap(KEY_UP); live_schedule(&before[mode][index],mode,index,enabled ? target:0);
        /* Only the final OFF-minute OK publishes the complete record. */
        tap(KEY_OK);
        CHECK(settings.schedule[mode][index].enabled==!enabled);
        CHECK(settings.schedule[mode][index].target==next);
        CHECK(settings.schedule[mode][index].start==61 && settings.schedule[mode][index].end==61);
        CHECK(application.settings_dirty);
        CHECK(application.target==(enabled ? 0:next));
        CHECK(application.motor_requested==!enabled);
        for(m=0;m<2;++m) for(i=0;i<3;++i) if(m!=mode || i!=index)
            same_schedule(&settings.schedule[m][i],&before[m][i]);
        frame(0x6d,0,index==0 ? 0x06:index==1 ? 0x5b:0x4f,0);
    }
}
static void schedule_cancel(void)
{
    static const u8 cancel_keys[5]={KEY_SET,KEY_STOP,KEY_1,KEY_2,KEY_3};
    Schedule before[2][3];
    u8 mode,index,stage,cancel,k,m,i;
    for(mode=0;mode<2;++mode) for(index=0;index<3;++index)
    for(stage=0;stage<6;++stage) for(cancel=0;cancel<6;++cancel) {
        fresh(); settings.mode=mode; settings.prime_minutes[mode]=0;
        settings.schedule[mode][index].enabled=1;
        app_select(SELECT_AUTO); memcpy(before,settings.schedule,sizeof(before));
        schedule_editor(index); application.settings_dirty=0;
        for(k=0;k<stage;++k) { tap(KEY_UP); tap(KEY_OK); }
        tap(KEY_UP); /* Leave the current field unconfirmed. */
        if(cancel==5) setup(); else tap(cancel_keys[cancel]);
        for(m=0;m<2;++m) for(i=0;i<3;++i)
            same_schedule(&settings.schedule[m][i],&before[m][i]);
        if(cancel==0 || cancel==5) CHECK(!application.settings_dirty);
        /* Re-entering starts from the committed values, never the old draft. */
        schedule_editor(index);
        for(k=0;k<6;++k) tap(KEY_OK);
        for(m=0;m<2;++m) for(i=0;i<3;++i)
            same_schedule(&settings.schedule[m][i],&before[m][i]);
    }
}
static void schedule_mode_capture(void)
{
    u8 mode,index,step,k;
    u16 original,target,other_target;
    for(mode=0;mode<2;++mode) for(index=0;index<3;++index) {
        fresh(); settings.mode=mode; original=mode ? 2000:50;
        settings.schedule[mode][index].target=original;
        schedule_editor(index); tap(KEY_OK); /* Target screen, mode captured. */
        CHECK(dp_set(102,DP_ENUM,!mode));
        other_target=mode ? 75:2200;
        CHECK(dp_set((u8)((mode ? 133:124)+index),DP_VALUE,other_target));
        application.settings_dirty=0;
        step=mode ? 50:1; target=original+step;
        tap(KEY_UP); tap(KEY_OK);
        CHECK(settings.schedule[mode][index].target==original);
        CHECK(settings.schedule[!mode][index].target==other_target);
        CHECK(!application.settings_dirty);
        for(k=0;k<4;++k) tap(KEY_OK);
        CHECK(settings.mode==!mode && settings.schedule[mode][index].target==target);
        CHECK(settings.schedule[!mode][index].target==other_target);
        CHECK(application.settings_dirty);
    }
}
int main(int argc,char **argv)
{
    static const char *names[]={"labels","timer_labels","submenu_labels","numeric_blink","numeric_limits","clock_separator",
        "clock_release","held_clock","clock_edit","preset_targets","off_exits_auto",
        "centered_prime_time","set_elapsed"};
    void (*tests[])(void)={labels,timer_labels,submenu_labels,numeric_blink,numeric_limits,clock_separator,
        clock_release,held_clock,clock_edit,preset_targets,off_exits_auto,
        centered_prime_time,set_elapsed};
    unsigned i,ran=0;
    for(i=0;i<sizeof(tests)/sizeof(tests[0]);++i) if(argc==1 || !strcmp(argv[1],names[i])) {
        group=names[i]; tests[i](); ++ran;
    }
    if(!ran) return 2;
    printf("PASS: %u UI display groups, %u assertions\n",ran,assertions); return 0;
}
