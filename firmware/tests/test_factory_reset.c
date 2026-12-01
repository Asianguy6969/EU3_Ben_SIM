#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/eu3.h"

static unsigned checks, cases;
static u16 tick;
static u8 shown[4], leds;
#define CHECK(c) do { ++checks; if(!(c)) { fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#c); exit(1); } } while(0)
u16 board_ticks(void) { return tick; }
void board_display(const u8 *s,u8 l) { memcpy(shown,s,4);leds=l; }
static void sample(u16 elapsed,u8 keys) { tick+=elapsed;ui_tick20(keys); }
static void keys(u8 mask,unsigned n) { while(n--)sample(5,mask); }
static void tap(u8 key) { keys((u8)(1<<key),8);keys(0,8); }
static void frame(u8 a,u8 b,u8 c,u8 d,u8 l)
{
    CHECK(shown[0]==a && shown[1]==b && shown[2]==c && shown[3]==d && leds==l);
}
static void fresh(u16 started)
{
    memset(&application,0,sizeof(application));memset(&telemetry,0,sizeof(telemetry));
    settings_defaults();app_init();settings.input=INPUT_OFF;
    telemetry.online=1;telemetry.driver_status=4;
    application.clock_valid=1;application.minute=754;
    tick=started;ui_init();keys(0,4);
}
static u16 trigger(void)
{
    u16 start=tick;
    u8 set=(u8)(1<<KEY_SET);
    sample(0,set);sample(5,set);sample(5,set);sample(5,set);
    tick=(u16)(start+749);ui_tick20(set);CHECK(!application.factory_request);
    tick=(u16)(start+750);ui_tick20(set);CHECK(!application.factory_request);
    tick=(u16)(start+2499);ui_tick20(set);CHECK(!application.factory_request);
    tick=(u16)(start+2500);ui_tick20(set);
    CHECK(application.factory_request && settings.selected==SELECT_STOP);
    CHECK(settings.mode==MODE_POWER && settings.input==INPUT_DIO);
    CHECK(settings.preset[0][0]==60 && settings.preset[0][1]==80 && settings.preset[0][2]==100);
    CHECK(!application.motor_requested && !application.target && !application.prime_seconds);
    CHECK(application.minute==754 && application.clock_valid);
    CHECK(application.settings_dirty);
    frame(0x50,0x79,0xed,0,0x3f);
    return tick;
}
static void sequence(void)
{
    unsigned pass,i;
    u16 at;
    u8 set=(u8)(1<<KEY_SET);
    for(pass=0;pass<2;++pass) {
        fresh(pass?65000:100);settings.preset[0][0]=77;tap(KEY_1);
        CHECK(application.motor_requested);
        application.ui_wake_request=application.pairing_request=1;
        at=trigger();CHECK(!application.pairing_request && !application.ui_wake_request);
        /* Servicing the UI repeatedly at one tick cannot advance its phases. */
        for(i=0;i<300;++i)ui_tick20(set);
        frame(0x50,0x79,0xed,0,0x3f);
        application.factory_request=0; /* Main consumed the request. */
        tick=(u16)(at+249);ui_tick20(set);frame(0x50,0x79,0xed,0,0x3f);
        tick=(u16)(at+250);ui_tick20(set);frame(0x7c,0x79,0x54,0x6d,0);
        tick=(u16)(at+624);ui_tick20(set);frame(0x7c,0x79,0x54,0x6d,0);
        tick=(u16)(at+625);ui_tick20(set);frame(0,0x3f,0x71,0x71,0x10);
        /* Continued SET never retriggers reset or selects Auto. */
        sample(3000,set);CHECK(!application.factory_request && settings.selected==SELECT_STOP);
        keys(0,8);CHECK(!application.factory_request && settings.selected==SELECT_STOP);
        tap(KEY_SET);CHECK(settings.selected==SELECT_AUTO);
        ++cases;
    }
}
static void release_and_reentry(void)
{
    static const u16 releases[5]={0,100,250,600,626};
    unsigned n;
    u16 at;
    for(n=0;n<5;++n) {
        fresh(100);at=trigger();application.factory_request=0;
        tick=(u16)(at+releases[n]);ui_tick20(0);
        tick=(u16)(at+700);ui_tick20(0);keys(0,8);
        frame(0,0x3f,0x71,0x71,0x10);
        CHECK(!application.factory_request && settings.selected==SELECT_STOP);
        /* A new deliberate ten-second hold is allowed after release. */
        trigger();++cases;
    }
}
static void overlays_and_controls(void)
{
    u16 at;
    unsigned i;
    fresh(100);keys(0xc0,260);keys(0,8);CHECK(application.pairing_request);
    at=trigger();application.factory_request=0;
    CHECK(!application.pairing_request);
    tick=(u16)(at+300);ui_tick20(0);
    /* Main keeps scanning the permissive default CL input during the
       acknowledgement. Complete those samples in this UI-only fixture. */
    for(i=0;i<51;++i)app_contacts(0);
    /* No hidden application lock: app state can change while UI acknowledges
       reset. OFF remains effective and the animation does not re-reset it. */
    CHECK(dp_set(121,DP_ENUM,1));CHECK(application.motor_requested);
    sample(5,(u8)(1<<KEY_STOP));CHECK(!application.motor_requested);
    frame(0x7c,0x79,0x54,0x6d,0);
    tick=(u16)(at+700);ui_tick20(0);keys(0,8);
    frame(0,0x3f,0x71,0x71,0x10);
    CHECK(!application.factory_request);++cases;

    /* Reusing the pre-reset DI contact must become a fresh input, rather
       than being lost in stale private contact caches. */
    fresh(100);settings.input=INPUT_DIO;
    for(i=0;i<51;++i)app_contacts(2);
    CHECK(application.motor_requested && settings.selected==1);
    at=trigger();application.factory_request=0;
    tick=(u16)(at+700);ui_tick20(0);keys(0,8);
    for(i=0;i<51;++i)app_contacts(2);
    CHECK(application.motor_requested && settings.selected==1);
    ++cases;
}
int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc==1 || !strcmp(argv[1],"sequence"))sequence();
    if(argc==1 || !strcmp(argv[1],"release"))release_and_reentry();
    if(argc==1 || !strcmp(argv[1],"controls"))overlays_and_controls();
    printf("PASS: factory reset %u sequences, %u assertions\n",cases,checks);
    return 0;
}
