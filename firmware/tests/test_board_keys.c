#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <HT66F2370.h>
#include "../include/eu3.h"

/* Compile the actual board source with a test-only matrix input model.
 * The settling hook supplies active-low PD0..3 for the selected row while
 * preserving PD5/6. This checks the complete board_keys -> UI path, without
 * copying board_keys or changing the hardware-facing production code.
 * Switch ghosting, contact bounce and electrical timing are not modelled.
 */
#define MOCK_DEFINE(name) volatile unsigned char name;
MOCK_SFR_LIST(MOCK_DEFINE)
#undef MOCK_DEFINE
volatile unsigned char mock_ur1f;
static volatile unsigned char unused_uart[4];
unsigned char mock_rx_ready(unsigned char channel) { (void)channel; return 0; }
unsigned char mock_uart_status(unsigned char channel) { (void)channel; return 0; }
volatile unsigned char *mock_uart_data(unsigned char channel) { return &unused_uart[channel]; }
volatile unsigned char *mock_uart_receiver(unsigned char channel) { return &unused_uart[channel]; }
volatile unsigned char *mock_uart2_request(void) { return &unused_uart[3]; }

static unsigned checks, row_a_reads, row_b_reads;
static u8 pressed_a, pressed_b;
static const char *scenario="initial";
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    fprintf(stderr,"FAIL [%s] line %d: %s\n",scenario,__LINE__,#condition); exit(1); \
} } while (0)
static void matrix_settle(void)
{
    u8 drive=_pd&0xf0;
    CHECK(drive==0x40 || drive==0x20);
    if(drive==0x40) { _pd=drive|((~pressed_a)&15); ++row_a_reads; }
    else { _pd=drive|((~pressed_b)&15); ++row_b_reads; }
}
#undef _nop
#define _nop() matrix_settle()
#ifndef EU3_TEST_BOARD_SOURCE
#define EU3_TEST_BOARD_SOURCE "../board_ht66f2370.c"
#endif
#include EU3_TEST_BOARD_SOURCE

/* Physical order is top1/2/3, middleDOWN/OK/UP, bottomSET/OFF.
 * Row/column fixtures follow the user's observed wrong functions and the
 * original ROM's independently decoded electrical table. */
static const u8 physical_row[8]={0,1,1,0,0,0,1,1};
static const u8 physical_column[8]={8,1,2,1,2,4,4,8};
static const u8 logical_key[8]={KEY_1,KEY_2,KEY_3,KEY_DOWN,KEY_OK,KEY_UP,KEY_SET,KEY_STOP};
static const char *physical_name[8]={"top1","top2","top3","middleDOWN","middleOK","middleUP","bottomSET","bottomOFF"};

static void physical_input(u8 mask)
{
    u8 i;
    pressed_a=pressed_b=0;
    for(i=0;i<8;++i) if(mask&(1<<i)) {
        if(physical_row[i]) pressed_b|=physical_column[i];
        else pressed_a|=physical_column[i];
    }
}
static u8 scan(u8 physical)
{
    u8 result;
    physical_input(physical); row_a_reads=row_b_reads=0;
    result=board_keys();
    CHECK(row_a_reads==20 && row_b_reads==20);
    CHECK(_pd==0x60); /* Both row outputs released after every scan. */
    return result;
}
static void single_key(unsigned index)
{
    CHECK(index<8); scenario=physical_name[index];
    CHECK(scan((u8)(1<<index))==(u8)(1<<logical_key[index]));
    CHECK(scan(0)==0);
}
static void matrix_tests(void)
{
    unsigned mask, i;
    u8 expected;
    for(i=0;i<8;++i) single_key(i);
    scenario="both physical arrows";
    CHECK(scan((1<<3)|(1<<5))==((1<<KEY_DOWN)|(1<<KEY_UP)));
    scenario="all 256 physical combinations and release";
    for(mask=0;mask<256;++mask) {
        expected=0;
        for(i=0;i<8;++i) if(mask&(1<<i)) expected|=(1<<logical_key[i]);
        CHECK(scan((u8)mask)==expected);
        CHECK(scan(0)==0);
    }
}
static void panel_hold(u8 physical,unsigned duration)
{
    unsigned i;
    for(i=0;i<duration;++i) { ticks+=5; ui_tick20(scan(physical)); }
}
static void panel_tap(u8 index) { panel_hold((u8)(1<<index),8); panel_hold(0,8); }
static void panel_fresh(void)
{
    memset(&settings,0,sizeof(settings)); memset(&application,0,sizeof(application));
    memset(&telemetry,0,sizeof(telemetry)); settings_defaults(); app_init();
    settings.input=INPUT_OFF; settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    telemetry.online=1; telemetry.driver_status=4;
    application.clock_valid=1; application.minute=754;
    ticks=0; ui_init(); panel_hold(0,8);
}
static void panel_tests(void)
{
    scenario="actual matrix to UI: eight physical buttons";
    panel_fresh();
    panel_tap(0); CHECK(settings.selected==1 && application.target==60);
    panel_tap(1); CHECK(settings.selected==2 && application.target==80);
    panel_tap(2); CHECK(settings.selected==3 && application.target==100);
    panel_tap(3); CHECK(settings.selected==3 && settings.preset[0][2]==99 && application.target==99);
    panel_tap(5); CHECK(settings.preset[0][2]==100 && application.target==100);
    panel_hold(1<<4,8); CHECK(display[1]&0x80); /* Actual OK holds clock separator. */
    CHECK(!(display[4]&0x20)); /* Clock does not drive the separate LED6. */
    panel_hold(0,1); CHECK(!(display[1]&0x80)); /* Immediate release. */
    panel_hold(0,8);
    panel_tap(7); CHECK(settings.selected==SELECT_STOP && application.target==0);
    panel_tap(6); CHECK(settings.selected==SELECT_AUTO);

    scenario="actual matrix to UI: SET menu and OK commit";
    panel_fresh(); panel_hold(1<<6,155); panel_hold(0,8);
    CHECK(display[0]==0 && display[1]==0x73 && display[2]==0x50 && display[3]==0x10); /* Pri */
    panel_tap(4); panel_tap(3); panel_tap(4);
    CHECK(settings.prime_target[0]==100); /* Target remains a draft at duration. */
    panel_tap(4); /* Final duration OK commits the complete Pri editor. */
    CHECK(settings.prime_target[0]==99);
    CHECK(display[0]==0 && display[1]==0x73 && display[2]==0x50 && display[3]==0x10);
    panel_tap(4);panel_tap(3);panel_tap(6); /* SET cancels the new unfinished Pri edit. */
    CHECK(settings.prime_target[0]==99);
    CHECK(display[0]==0 && display[1]==0x73 && display[2]==0x50 && display[3]==0x10);

    scenario="actual matrix to UI: root order and requested timer wrap";
    panel_fresh(); panel_hold(1<<6,155); panel_hold(0,8);
    panel_tap(5); /* Physical UP: Pri -> SCHE (native key ID6). */
    CHECK(display[0]==0x6d && display[1]==0x39 && display[2]==0x76 && display[3]==0x79);
    panel_tap(4); /* S1: physical DOWN advances, UP reverses. */
    panel_tap(3);CHECK(display[0]==0x6d && display[2]==0x5b);
    panel_tap(3);CHECK(display[0]==0x6d && display[2]==0x4f);
    panel_tap(3);CHECK(display[0]==0x6d && display[2]==0x06); /* DOWN S3 -> S1. */
    panel_tap(5);CHECK(display[0]==0x6d && display[2]==0x4f);
    panel_tap(5);CHECK(display[0]==0x6d && display[2]==0x5b); /* UP S3 -> S2. */
    panel_tap(6); /* SET returns from the timer picker to SCHE root. */
    CHECK(display[0]==0x6d && display[1]==0x39 && display[2]==0x76 && display[3]==0x79);
    panel_tap(3); /* SCHE -> Pri. */
    CHECK(display[0]==0 && display[1]==0x73 && display[2]==0x50 && display[3]==0x10);

    scenario="actual matrix to UI: SET back preserves running, red exits stopped";
    panel_fresh();panel_tap(0);application.settings_dirty=0;
    panel_hold(1<<6,155);panel_hold(0,8);panel_tap(4);panel_tap(3);
    panel_tap(6); /* Editor SET cancels to Pri without issuing Stop. */
    CHECK(settings.prime_target[0]==100 && settings.selected==1 && application.target==60);
    CHECK(!application.settings_dirty);
    CHECK(display[0]==0 && display[1]==0x73 && display[2]==0x50 && display[3]==0x10);
    panel_tap(6);CHECK(settings.selected==1 && application.target==60); /* Root SET exits. */
    panel_hold(1<<6,155);panel_hold(0,8);panel_tap(4);panel_tap(3);panel_tap(7);
    CHECK(settings.prime_target[0]==100 && settings.selected==SELECT_STOP && !application.motor_requested);
    CHECK(display[0]==0 && display[1]==0x3f && display[2]==0x71 && display[3]==0x71);

    scenario="actual matrix to UI: both arrows request pairing";
    panel_fresh(); panel_tap(0);
    panel_hold((1<<3)|(1<<5),255); panel_hold(0,8);
    CHECK(application.pairing_request);
    CHECK(settings.selected==1 && settings.preset[0][0]==60);
}
int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc>1) single_key((unsigned)atoi(argv[1]));
    else { matrix_tests(); panel_tests(); }
    printf("PASS: %u checks (actual board key scan and physical-panel UI)\n",checks);
    return 0;
}
