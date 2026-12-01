#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/eu3.h"

static unsigned checks,cases;
static u16 tick;
static u8 shown[4],leds;
#define CHECK(c) do { ++checks; if(!(c)) { fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#c); exit(1); } } while(0)
u16 board_ticks(void) { return tick; }
void board_display(const u8 *s,u8 l) { memcpy(shown,s,4);leds=l; }
static void frame(u8 a,u8 b,u8 c,u8 d,u8 l)
{ CHECK(shown[0]==a && shown[1]==b && shown[2]==c && shown[3]==d && leds==l); }
static void sample(u16 elapsed,u8 mask) { tick+=elapsed;ui_tick20(mask); }
static void keys(u8 mask,unsigned count) { while(count--)sample(5,mask); }
static void tap(u8 key) { keys((u8)(1<<key),8);keys(0,8); }
static void fresh(u8 mode,u8 source,u8 running,u16 initial)
{
    memset(&application,0,sizeof(application));memset(&telemetry,0,sizeof(telemetry));
    settings_defaults();app_init();
    settings.mode=mode;settings.input=source;settings.stop_contact=STOP_OPEN;
    settings.preset[0][0]=67;settings.preset[1][0]=1650;
    settings.prime_minutes[0]=settings.prime_minutes[1]=3;
    settings.selected=running?2:0;
    settings.dio_latched=2;settings.analog_enabled=1;
    application.minute=754;application.clock_valid=1;
    application.motor_requested=running;application.target=running?(mode?2400:80):0;
    application.prime_seconds=running?17:0;
    application.analog_mv=4000;application.analog_ua=11000;
    application.dio=4;application.settings_dirty=0;
    telemetry.online=1;telemetry.driver_status=4;
    tick=initial;ui_init();ui_tick20(0);
}
static void retained_state_sequence(void)
{
    Settings saved_s;Application saved_a;
    u8 normal[4],normal_leds,mode,source,running,wrap;
    u16 at;unsigned n;
    for(mode=0;mode<2;++mode)for(source=0;source<4;++source)
    for(running=0;running<2;++running)for(wrap=0;wrap<2;++wrap) {
        fresh(mode,source,running,wrap?65500:100);
        saved_s=settings;saved_a=application;memcpy(normal,shown,4);normal_leds=leds;
        at=tick;ui_boot();frame(0x50,0x79,0xed,0,0x3f);
        CHECK(!memcmp(&settings,&saved_s,sizeof(settings)));
        CHECK(!memcmp(&application,&saved_a,sizeof(application)));
        for(n=0;n<200;++n)ui_tick20(0);
        frame(0x50,0x79,0xed,0,0x3f);
        tick=(u16)(at+249);ui_tick20(0);frame(0x50,0x79,0xed,0,0x3f);
        tick=(u16)(at+250);ui_tick20(0);frame(0x7c,0x79,0x54,0x6d,0);
        tick=(u16)(at+624);ui_tick20(0);frame(0x7c,0x79,0x54,0x6d,0);
        tick=(u16)(at+625);ui_tick20(0);
        CHECK(!memcmp(normal,shown,4) && leds==normal_leds);
        CHECK(!memcmp(&settings,&saved_s,sizeof(settings)));
        CHECK(!memcmp(&application,&saved_a,sizeof(application)));
        CHECK(!application.factory_request && !application.pairing_request);
        ++cases;
    }
}
static void held_keys_and_stop(void)
{
    static const u8 masks[4]={1<<KEY_SET,1<<KEY_1,1<<KEY_UP,0xc0};
    unsigned i;
    u16 at;
    for(i=0;i<4;++i) {
        fresh(MODE_POWER,INPUT_OFF,1,65000);at=tick;ui_boot();
        sample(20,masks[i]);
        tick=(u16)(at+5000);ui_tick20(masks[i]);
        CHECK(!application.factory_request && !application.pairing_request);
        CHECK(settings.selected==2 && settings.preset[0][0]==67);
        CHECK(application.motor_requested && application.target==80);
        keys(0,8);CHECK(settings.selected==2);
        tap(KEY_1);CHECK(settings.selected==1);
        ++cases;
    }
    fresh(MODE_SPEED,INPUT_OFF,1,100);at=tick;ui_boot();
    sample(5,1<<KEY_STOP);CHECK(!application.motor_requested && !application.target);
    CHECK(settings.mode==MODE_SPEED && settings.preset[1][0]==1650);
    CHECK(!application.factory_request && !application.pairing_request);
    frame(0x50,0x79,0xed,0,0x3f);
    tick=(u16)(at+300);ui_tick20(0);frame(0x7c,0x79,0x54,0x6d,0);
    CHECK(dp_set(121,DP_ENUM,1));CHECK(application.motor_requested);
    sample(5,1<<KEY_STOP);CHECK(!application.motor_requested);
    tick=(u16)(at+700);ui_tick20(0);frame(0,0x3f,0x71,0x71,0x10);
    ++cases;
}
int main(void)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    retained_state_sequence();held_keys_and_stop();
    printf("PASS: BEN5 boot %u sequences, %u assertions\n",cases,checks);return 0;
}
