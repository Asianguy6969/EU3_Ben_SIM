#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"

/* Public UI entry points with real application/settings state. These tests
   do not model WBR3 credentials, the cloud, or its physical Wi-Fi reset. */
static unsigned checks;
static u16 tick;
static u8 shown[4], leds;
#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
u16 board_ticks(void) { return tick; }
void board_display(const u8 *p,u8 v) { memcpy(shown,p,4); leds=v; }
void ui_pairing_status(u8 state);
static void keys(u8 bits,unsigned count)
{ while(count--) { tick+=5; ui_tick20(bits); } }
static void tap(u8 key) { keys((u8)(1<<key),8); keys(0,8); }
static void display(u8 a,u8 b,u8 c,u8 d)
{ CHECK(shown[0]==a && shown[1]==b && shown[2]==c && shown[3]==d); }
static void fresh(void)
{
    memset(&application,0,sizeof(application)); memset(&telemetry,0,sizeof(telemetry));
    settings_defaults(); app_init(); settings.input=INPUT_OFF;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    telemetry.online=1; telemetry.driver_status=4;
    application.clock_valid=1; application.minute=754;
    tick=0; ui_init(); keys(0,4); tap(KEY_1);
    CHECK(application.motor_requested && settings.selected==1);
}
static void enter_ap(void)
{
    keys((u8)((1<<KEY_DOWN)|(1<<KEY_UP)),260);
    CHECK(application.pairing_request);
    display(0,0x77,0x73,0);
}
static void success(void)
{
    static const u8 pending_states[]={0,1,2,3,5,6};
    Settings before;
    unsigned i;
    fresh(); enter_ap(); before=settings;
    /* A stale connected event cannot cancel a request not dispatched yet. */
    ui_pairing_status(4); keys(0xc0,4); display(0,0x77,0x73,0);
    CHECK(application.pairing_request);
    application.pairing_request=0; /* Main consumes one AP-mode request. */
    for(i=0;i<sizeof(pending_states);++i) {
        ui_pairing_status(pending_states[i]); keys(0xc0,4);
        display(0,0x77,0x73,0);
    }
    ui_pairing_status(4); keys(0xc0,4); display(0,0,0x7d,0x3f);
    CHECK(application.motor_requested && settings.selected==1);
    CHECK(!memcmp(&settings,&before,sizeof(settings)));
    CHECK(!application.pairing_request && !application.factory_request);
    /* Keeping the arrows down after success must not request pairing again. */
    keys(0xc0,300); CHECK(!application.pairing_request);
    keys(0,8); enter_ap(); CHECK(application.pairing_request);
}
static void cancel(void)
{
    fresh(); enter_ap(); keys(0,8);
    tap(KEY_STOP); display(0,0x3f,0x71,0x71);
    CHECK(!application.pairing_request && !application.factory_request);
    CHECK(!application.motor_requested && settings.selected==SELECT_STOP);
    /* A delayed successful status must neither restart the pump nor AP. */
    ui_pairing_status(4); keys(0,4); display(0,0x3f,0x71,0x71);
    CHECK(!application.motor_requested && !application.pairing_request);
}
static void unrelated(void)
{
    unsigned i;
    fresh();
    for(i=0;i<180;++i) ui_second();
    keys(0,4); display(0,0,0,0);
    ui_pairing_status(4); keys(0,4); display(0,0,0,0);
    CHECK(application.motor_requested && settings.selected==1);
    /* Status messages outside pairing do not wake or change the menu. */
    keys((u8)(1<<KEY_SET),152); keys(0,8);
    display(0,0x73,0x50,0x10);
    ui_pairing_status(4); keys(0,4); display(0,0x73,0x50,0x10);
}
int main(int argc,char **argv)
{
    CHECK(argc==2 && sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(!strcmp(argv[1],"success")) success();
    else if(!strcmp(argv[1],"cancel")) cancel();
    else if(!strcmp(argv[1],"unrelated")) unrelated();
    else return 2;
    printf("PASS: AP %s, %u assertions\n",argv[1],checks);
    return 0;
}
