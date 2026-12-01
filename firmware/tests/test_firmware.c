#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"
#include "../include/reporting.h"

extern u16 motor_checksum(const u8 *p);
extern void motor_frame(u8 *p,u8 cmd,u16 a,u16 b);
extern u16 motor_target(u8 mode,u16 target);
extern void tuya_byte(u8 b);
extern u32 energy_flight_wh;
static u8 eeprom[512], rtc_mem[64], out_frame[80], shown[4], shown_leds;
static u8 motor_input[40], motor_input_pos=8, motor_input_length=8, uart_fail, uart_fail_energy;
static u16 fake_tick;
static u32 reports, counts[167], commands[256];
static u16 eeprom_writes[512];
static int write_allow=-1, rtc_ok=1, assertions;
#define CHECK(x) do { ++assertions; if(!(x)) { printf("FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
u16 board_ticks(void) { return fake_tick; }
u8 board_rx(u8 c,u8 *b) {
    if(c!=1 || motor_input_pos>=motor_input_length) return 0;
    *b=motor_input[motor_input_pos++]; return 1;
}
u8 board_send(u8 channel,const u8 *p,u8 n)
{
    u8 i,sum=0;
    CHECK(n<=80);
    memcpy(out_frame,p,n);
    if(channel==2) {
        for(i=0;i<n-1;++i) sum+=p[i];
        CHECK(sum==p[n-1]); ++commands[p[3]];
        if(p[3]==7 || p[3]==0x22) {
            for(i=6;i<n-1;i+=(u8)(4+p[i+3])) {
                CHECK(i+4<=n-1 && !p[i+2] && i+4+p[i+3]<=n-1);
                CHECK(p[i]<167); ++reports; ++counts[p[i]];
            }
            CHECK(i==n-1);
        }
    }
    return !(uart_fail || (channel==2 && p[3]==0x22 && uart_fail_energy));
}
void board_display(const u8 *p,u8 leds) { memcpy(shown,p,4); shown_leds=leds; }
u8 board_eeprom_read(u16 a) { CHECK(a<512); return eeprom[a]; }
u8 board_eeprom_write(u16 a,u8 b)
{
    CHECK(a<512);
    if(!write_allow) return 0;
    if(write_allow>0) --write_allow;
    if(eeprom[a]!=b) ++eeprom_writes[a];
    eeprom[a]=b; return 1;
}
u8 board_i2c_read(u8 reg,u8 *p,u8 n) { if(!rtc_ok) return 0; memcpy(p,rtc_mem+reg,n); return 1; }
u8 board_i2c_write(u8 reg,const u8 *p,u8 n) { if(!rtc_ok) return 0; memcpy(rtc_mem+reg,p,n); return 1; }

static void fresh(void)
{
    memset(&settings,0,sizeof(settings)); memset(&telemetry,0,sizeof(telemetry));
    memset(&application,0,sizeof(application)); memset(eeprom,255,sizeof(eeprom));
    memset(eeprom_writes,0,sizeof(eeprom_writes));
    memset(rtc_mem,0,sizeof(rtc_mem)); memset(counts,0,sizeof(counts)); memset(commands,0,sizeof(commands));
    reports=0; write_allow=-1; rtc_ok=1; fake_tick=0; uart_fail=uart_fail_energy=0; motor_input_pos=8;
    motor_input_length=8;
    rtc_mem[0x13]=1; rtc_mem[0x14]=0x21; rtc_mem[0x15]=0x11; rtc_mem[0x16]=0x26;
    app_init(); storage_load(); telemetry.online=1; settings.input=INPUT_OFF;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    application.clock_valid=1; application.minute=0; rtc_day=0x3575;
    energy_ws10=energy_pending_wh=energy_flight_wh=0; energy_uncertain=0;
    tuya_init(); ui_init();
}
static void receive(u8 cmd,const u8 *p,u16 n,u8 corrupt)
{
    u16 i;
    u8 h[6],sum=0;
    h[0]=0x55;h[1]=0xaa;h[2]=0;h[3]=cmd;h[4]=(u8)(n>>8);h[5]=(u8)n;
    for(i=0;i<6;++i) { sum+=h[i]; tuya_byte(h[i]); }
    for(i=0;i<n;++i) { sum+=p[i]; tuya_byte(p[i]); }
    tuya_byte(sum^corrupt);
}
static void connected(void)
{
    u8 n=4;
    receive(0,0,0,0);receive(1,0,0,0);receive(2,0,0,0);receive(3,&n,1,0);
}
static void drain(unsigned n)
{
    unsigned i;
    for(i=0;i<n;++i) { fake_tick+=63; tuya_service(); }
}
static void key(u8 bits,unsigned duration)
{
    unsigned i;
    for(i=0;i<duration;++i) { fake_tick+=5;ui_tick20(bits); }
}
static void tap(u8 k) { key(1<<k,8);key(0,8); }
static void settings_tests(void)
{
    u32 v;
    fresh(); CHECK(settings_valid(&settings));
    CHECK(dp_set(102,DP_ENUM,1)); CHECK(settings.mode==MODE_SPEED);
    CHECK(!dp_set(102,DP_ENUM,2)); CHECK(!dp_set(102,DP_VALUE,0));
    CHECK(dp_set(108,DP_VALUE,2850)); CHECK(!dp_set(108,DP_VALUE,2851));
    CHECK(!dp_set(108,DP_VALUE,0xffff0800UL)); CHECK(settings.preset[1][0]==2850);
    CHECK(dp_set(121,DP_ENUM,2)); CHECK(application.target==2400);
    CHECK(!dp_set(122,DP_ENUM,3)); CHECK(settings.selected==2); /* No v2 write handler. */
    CHECK(!dp_set(101,DP_BOOL,1)); CHECK(!dp_set(103,DP_VALUE,3000));
    CHECK(dp_set(127,DP_VALUE,1439)); CHECK(!dp_set(127,DP_VALUE,1440));
    CHECK(dp_set(159,DP_BOOL,1)); CHECK(!dp_set(159,DP_BOOL,2));
    CHECK(dp_get(127,&v) && v==1439);
    CHECK(dp_set(123,DP_VALUE,123)); CHECK(application.clock_dirty);
}
static void schedule_tests(void)
{
    fresh(); settings.mode=MODE_SPEED;
    settings.schedule[1][0].enabled=1;
    settings.schedule[1][0].start=1380;settings.schedule[1][0].end=60;
    settings.schedule[1][0].target=1500;
    application.minute=1439;app_select(SELECT_AUTO);CHECK(application.target==1500);
    application.minute=0;app_evaluate();CHECK(application.target==1500);
    application.minute=60;app_evaluate();CHECK(application.target==0);
    settings.schedule[1][2].enabled=1;
    settings.schedule[1][2].start=0;settings.schedule[1][2].end=0;
    settings.schedule[1][2].target=2500;
    application.minute=1439;app_evaluate();CHECK(application.target==2500);
    CHECK(application.active_schedule==3);
    app_stop(0);CHECK(settings.selected==SELECT_AUTO && application.target==0);
    application.minute=20;app_evaluate();CHECK(application.target==0);
    app_inputs(8,0,0);CHECK(application.target==0); /* DIO cannot resume Auto. */
    app_resume();CHECK(application.target==2500);
    application.clock_valid=0;app_evaluate();CHECK(application.target==0);
    CHECK(!schedule_contains(1440,0,0));
}
static void input_tests(void)
{
    unsigned i;
    fresh(); settings.mode=MODE_SPEED;settings.prime_minutes[1]=1;
    app_select(1);CHECK(application.target==2850 && application.prime_seconds==60);
    for(i=0;i<60;++i) app_second();
    CHECK(application.target==2000 && application.prime_seconds==0);
    app_select(2);CHECK(application.target==2400 && !application.prime_seconds);
    app_stop(1);CHECK(application.target==0);app_resume();CHECK(application.prime_seconds==60);
    settings.prime_minutes[1]=0;app_stop(1); settings.input=INPUT_VOLTAGE;
    settings.analog_enabled=1;app_inputs(0,0,0);CHECK(application.target==0);
    app_inputs(0,10000,0);CHECK(application.target==2850);
    app_inputs(0,1000,0);CHECK(application.target==600);
    settings.input=INPUT_CURRENT;app_inputs(0,0,20000);CHECK(application.target==2850);
    CHECK(dp_set(121,DP_ENUM,0));CHECK(application.target==0 && !settings.analog_enabled);
    app_select(1);CHECK(settings.analog_enabled && !application.target);
    app_inputs(0,0,20000);CHECK(application.target==2850); /* next analogue service */
    app_inputs(0,0,3000);CHECK(application.target==0);
    app_inputs(0,0,21000);CHECK(application.target==0);
    settings.input=INPUT_DIO;settings.stop_contact=STOP_CLOSED;
    app_inputs(2,0,0);CHECK(settings.selected==1 && application.target==2000);
    app_inputs(3,0,0);CHECK(application.target==0);
    app_inputs(2,0,0);CHECK(application.target==2000);
    CHECK(dp_set(165,DP_ENUM,STOP_OPEN));CHECK(application.target==0);
    app_inputs(3,0,0);CHECK(application.target==2000);
    app_inputs(15,0,0);CHECK(application.target==2850);
    app_inputs(7,0,0);CHECK(application.target==2400); /* Falling edge re-evaluates held inputs. */
    app_inputs(1,0,0);CHECK(application.target==2400); /* OP retains last impulse. */
    app_stop(1);app_init();app_inputs(1,0,0);CHECK(application.target==0); /* Explicit Stop survives reboot. */
    telemetry.online=0;app_evaluate();CHECK(application.target==0);
}
static void motor_tests(void)
{
    unsigned i;
    fresh();motor_init();app_select(1);motor_service();
    CHECK(out_frame[1]==7 && out_frame[4]==0 && out_frame[5]==0);
    motor_frame(motor_input,0x87,0x0204,1400);motor_input_pos=0;motor_service();
    CHECK(telemetry.online && telemetry.voltage_dv==2266 && application.target==60);
    for(i=0;i<5;++i) motor_tick20();
    motor_service();CHECK(out_frame[1]==7);
    motor_frame(motor_input,0x87,0x0504,4);motor_input_pos=0;motor_service();
    CHECK(telemetry.fault==4 && application.target==0);
    for(i=0;i<101;++i) motor_tick20();
    CHECK(!telemetry.online && telemetry.fault==14 && !application.target);
}
static void motor_feed(const u8 *bytes,u8 length)
{
    CHECK(length<=sizeof(motor_input));
    memcpy(motor_input,bytes,length); motor_input_pos=0; motor_input_length=length;
    motor_service(); CHECK(motor_input_pos==motor_input_length);
}
static void motor_legacy_frame(u8 *frame,u8 node,u8 reply,u16 w0,u16 w1)
{
    u16 checksum;
    motor_frame(frame,reply,w0,w1); frame[0]=node;
    checksum=motor_checksum(frame); frame[6]=(u8)checksum; frame[7]=(u8)(checksum>>8);
}
static void motor_receive_compatibility_tests(void)
{
    /* Recovered r3.04 validates a NONZERO checksum at2000..201A before
       decoding normal-state11's w0/w1 at2068 onward. It does not constrain
       byte0/byte1 or require a pending request. These are synthetic regression
       vectors for that observed contract, not captures from the user's board. */
    static const u8 nodes[3]={1,1,0x42};
    static const u8 replies[3]={0x83,0x07,0x55};
    u8 frame[8], joined[16], bad[8], zero[8]={0};
    unsigned i;
    for(i=0;i<3;++i) {
        fresh(); motor_init(); app_select(1); motor_service();
        CHECK(out_frame[1]==7 && !application.target && !telemetry.online);
        motor_legacy_frame(frame,nodes[i],replies[i],0x0204,1400);
        CHECK(motor_checksum(frame)!=0); motor_feed(frame,8);
        CHECK(telemetry.online && telemetry.voltage_dv==2266 && application.target==60);
        CHECK(telemetry.driver_status==4);
    }
    /* An early unsolicited frame must be decoded before the first TX request. */
    fresh(); motor_init(); app_select(1);
    motor_legacy_frame(frame,1,0x83,0x0204,1400); motor_feed(frame,8);
    CHECK(telemetry.online && telemetry.voltage_dv==2266 && application.target==60);
    /* A complete frame split over successive loop iterations remains usable. */
    fresh(); motor_init(); app_select(1); motor_service();
    motor_feed(frame,3); CHECK(!telemetry.online && !application.target);
    motor_tick20(); motor_tick20();
    motor_feed(frame+3,2); CHECK(!telemetry.online && !application.target);
    motor_feed(frame+5,3); CHECK(telemetry.online && telemetry.voltage_dv==2266);
    /* r3.04 discards a failed eight-byte group, then clears the collector
       before the next poll. Noise must not create a sliding checksum match. */
    fresh(); motor_init(); app_select(1); motor_service(); motor_feed(frame,4);
    joined[0]=0xa6; joined[1]=0xc9; joined[2]=0x27; memcpy(joined+3,frame,8);
    motor_feed(joined,11); CHECK(!telemetry.online && !application.target);
    for(i=0;i<15;++i) motor_tick20();
    motor_service(); /* A fresh request clears the abandoned partial reply. */
    motor_feed(frame,8); CHECK(telemetry.online && telemetry.voltage_dv==2266);
    /* Silence, malformed checksums and zero-checksum frames cannot turn a
       stopped/offline controller into an online motor. */
    fresh(); motor_init(); app_select(1); motor_service();
    memcpy(bad,frame,8); bad[6]^=0x40; motor_feed(bad,8);
    CHECK(!telemetry.online && !application.target);
    fresh(); motor_init(); app_select(1); motor_service();
    motor_feed(zero,8); CHECK(!telemetry.online && !application.target);
    fresh(); motor_init(); app_select(1); motor_service();
    motor_legacy_frame(bad,1,0x83,0x7cff,0);
    CHECK(!motor_checksum(bad) && !bad[6] && !bad[7]); motor_feed(bad,8);
    CHECK(!telemetry.online && !application.target);
    /* Aligned invalid frames below contain a checksum-valid shifted window:
       00 00 00 00 01 83 FF 7C. A sliding parser would falsely mark it online. */
    fresh(); motor_init(); app_select(1); motor_service();
    memcpy(joined,zero,8); memcpy(joined+8,bad,8); motor_feed(joined,16);
    CHECK(!telemetry.online && !application.target);
    for(i=0;i<101;++i) motor_tick20();
    CHECK(!telemetry.online && telemetry.fault==14 && !application.target);
    motor_feed(zero,8); CHECK(!telemetry.online && telemetry.fault==14 && !application.target);
    /* A valid driver-originated E66 survives link recovery and subsequent
       non-fault telemetry. Link liveness alone must not clear a driver fault. */
    motor_legacy_frame(frame,1,0x83,0x0504,66); motor_feed(frame,8);
    CHECK(telemetry.online && telemetry.fault==14 && !application.target);
    motor_legacy_frame(frame,1,0x83,0x0204,1400); motor_feed(frame,8);
    CHECK(telemetry.online && telemetry.fault==14 && !application.target);
    /* Link-only E66 can recover on an independently valid telemetry frame. */
    fresh(); motor_init(); app_select(1); motor_service();
    for(i=0;i<101;++i) motor_tick20();
    CHECK(telemetry.fault==14 && !application.target);
    motor_feed(frame,8); CHECK(telemetry.online && !telemetry.fault && application.target==60);
}
static void motor_fault_status_tests(void)
{
    /* r3.04 treats status10..13 as faults independently of the multiplexed
       detailed fault tag. Exercise voltage, power and RPM telemetry while
       that tag has not arrived, then verify normal status can run again. */
    static const u8 tags[3]={2,1,0};
    u8 frame[8], status, tag;
    unsigned i;
    for(status=10;status<=13;++status) for(tag=0;tag<3;++tag) {
        fresh(); motor_init(); app_select(1); motor_service();
        motor_legacy_frame(frame,1,0x83,0x0004,10000); motor_feed(frame,8);
        CHECK(telemetry.running && telemetry.rpm>0 && application.target==60);
        motor_legacy_frame(frame,1,0x83,((u16)tags[tag]<<8)|status,1400);
        motor_feed(frame,8);
        CHECK(telemetry.online && telemetry.driver_status==status && !telemetry.fault);
        CHECK(!telemetry.running && !application.target && !application.motor_requested);
        app_select(1); CHECK(!application.target); /* A fresh start cannot bypass it. */
        for(i=0;i<5;++i) motor_tick20();
        motor_service(); CHECK(!out_frame[4] && !out_frame[5]);
        motor_legacy_frame(frame,1,0x83,((u16)tags[tag]<<8)|4,1400);
        motor_feed(frame,8);
        CHECK(telemetry.running && application.target==60 && application.motor_requested);
        for(i=0;i<5;++i) motor_tick20();
        motor_service(); CHECK(out_frame[4] || out_frame[5]);
    }
}
static void motor_mode_reply_tests(void)
{
    u8 frame[8], mode, preset; unsigned i;
    u16 expected;
    for(mode=0;mode<2;++mode) for(preset=1;preset<=3;++preset) {
        fresh(); settings.mode=mode; motor_init(); app_select(preset); motor_service();
        motor_legacy_frame(frame,1,0x83,0x0204,1400); motor_feed(frame,8);
        CHECK(application.motor_requested && !application.prime_seconds);
        settings.prime_minutes[0]=settings.prime_minutes[1]=5;
        /* Preferred v2 final SET commits after the input submenu. */
        key(1<<KEY_SET,155);key(0,8);
        for(i=0;i<4;++i) tap(KEY_UP);
        tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);
        CHECK(settings.mode==mode);
        tap(KEY_OK); tap(KEY_SET);
        CHECK(settings.mode==(u8)!mode && settings.selected==preset);
        CHECK(application.motor_requested && !application.prime_seconds);
        expected=settings.preset[!mode][preset-1]; CHECK(application.target==expected);
        for(i=0;i<5;++i) motor_tick20(); motor_service();
        CHECK(out_frame[1]==(mode ? 7:3));
        CHECK(((u16)out_frame[4]|((u16)out_frame[5]<<8))==motor_target(!mode,expected));
        CHECK(out_frame[4] || out_frame[5]);
        /* A late reply cannot restore the old mode or insert a stop. */
        for(i=0;i<15;++i) motor_tick20(); motor_feed(frame,8);
        CHECK(out_frame[1]==(mode ? 7:3) && (out_frame[4] || out_frame[5]));
        /* Preferred local mode change ends old priming without a stop. */
        application.prime_seconds=37; app_set_local_mode(mode);
        CHECK(!application.prime_seconds && application.motor_requested);
        CHECK(application.target==settings.preset[mode][preset-1]);
        /* App mode changes have the distinct observed stop semantics. */
        CHECK(dp_set(102,DP_ENUM,!mode));
        CHECK(!application.target && settings.selected==SELECT_STOP);
        /* Faults and an actual OFF still command zero. */
        telemetry.driver_status=10; CHECK(dp_set(102,DP_ENUM,!mode));
        CHECK(!application.target && !application.motor_requested);
        for(i=0;i<15;++i) motor_tick20(); motor_service();
        CHECK(!out_frame[4] && !out_frame[5]);
        telemetry.driver_status=4; app_stop(1); CHECK(dp_set(102,DP_ENUM,mode));
        CHECK(!application.target && settings.selected==SELECT_STOP);
    }
}
static void protocol_tests(void)
{
    u8 p[100]={121,DP_ENUM,0,1,3}, m[8];
    fresh(); connected();
    receive(6,p,5,1);CHECK(settings.selected==0);
    receive(6,p,5,0);CHECK(settings.selected==3);
    p[4]=2;p[5]=102;p[6]=DP_ENUM;p[7]=0;p[8]=2;p[9]=1;
    receive(6,p,10,0);CHECK(settings.selected==3); /* malformed second tuple: apply none */
    memset(p,0,sizeof(p));p[0]=121;p[1]=DP_ENUM;p[3]=1;p[4]=1;
    receive(6,p,97,0);CHECK(settings.selected==3);
    receive(6,p,5,0);CHECK(settings.selected==1);
    motor_frame(m,2,0x1122,0x3344);
    CHECK(m[6]==0x99 && m[7]==0xb9); /* Infineon published checksum example. */
    CHECK(motor_checksum(m)==0xb999);
    CHECK(motor_target(MODE_SPEED,2850)==13340);
    CHECK(motor_target(MODE_POWER,100)==16383);
    CHECK(motor_target(MODE_SPEED,0)==0);
}
static void rtc_tests(void)
{
    fresh();rtc_mem[0x1f]=0x20;rtc_init();
    CHECK((rtc_mem[0x1f]&0x30)==0x10); /* CR2032 charging disabled. */
    CHECK(rtc_set_minute(1439));CHECK(rtc_mem[0x11]==0x59 && rtc_mem[0x12]==0x23);
    CHECK(!(rtc_mem[0x1e]&0x40));rtc_second();CHECK(application.minute==1439);
    rtc_mem[0x1d]=2;rtc_second();CHECK(!application.clock_valid);
    CHECK(dp_set(123,DP_VALUE,60));rtc_second();CHECK(application.clock_valid && application.minute==60);
    rtc_ok=0;rtc_second();rtc_second();rtc_second();CHECK(!application.clock_valid);
}
static void storage_tests(void)
{
    u8 backup[512];
    unsigned i,cut;
    fresh(); settings.preset[0][0]=65;application.settings_dirty=1;
    for(i=0;i<400;++i) storage_service();
    storage_load();CHECK(settings.preset[0][0]==65);
    memcpy(backup,eeprom,512);
    for(cut=0;cut<98;++cut) {
        memcpy(eeprom,backup,512);write_allow=-1;storage_load();
        settings.preset[0][0]=75;application.settings_dirty=1;write_allow=cut;
        for(i=0;i<400;++i) storage_service();
        write_allow=-1;storage_load();
        CHECK(settings.preset[0][0]==65 || settings.preset[0][0]==75);
        CHECK(settings_valid(&settings));
    }
}
static void menu_storage_tests(void)
{
    unsigned i;
    u8 editor;
    u16 old_target;
    /* A save already pending for an unrelated edit must not capture drafts.
       Exercise real EEPROM journalling, then reload it after cancel. */
    for(editor=0;editor<4;++editor) {
        fresh();settings.prime_target[0]=60;settings.prime_minutes[0]=settings.prime_minutes[1]=5;
        settings.preset[0][0]=67;application.settings_dirty=1;
        telemetry.driver_status=4;app_select(1);
        old_target=settings.schedule[0][0].target;
        key(1<<KEY_SET,155);key(0,8);
        if(editor==1)tap(KEY_UP); /* SCHE */
        if(editor==2) {tap(KEY_UP);tap(KEY_UP);tap(KEY_UP);} /* STOP */
        if(editor==3)tap(KEY_DOWN); /* Cont */
        tap(KEY_OK);
        if(editor==1) {tap(KEY_OK);tap(KEY_OK);} /* Timer target */
        tap(KEY_UP);
        for(i=0;i<400;++i) {fake_tick+=5;storage_service();}
        CHECK(!application.settings_dirty);
        CHECK(settings.prime_target[0]==60 && settings.stop_contact==STOP_CLOSED && settings.mode==MODE_POWER);
        CHECK(settings.schedule[0][0].target==old_target);
        tap(KEY_SET); /* Cancelling itself must not dirty or stop live settings. */
        CHECK(!application.settings_dirty && settings.selected==1 && application.motor_requested);
        for(i=0;i<400;++i) {fake_tick+=5;storage_service();}
        storage_load();ui_init();
        CHECK(settings.preset[0][0]==67 && settings.prime_target[0]==60);
        CHECK(settings.schedule[0][0].target==old_target);
        CHECK(settings.stop_contact==STOP_CLOSED && settings.mode==MODE_POWER);
        CHECK(settings.selected==1);
    }
    /* Complete Pri with final OK; the committed target/duration do persist. */
    fresh();settings.prime_target[0]=60;settings.prime_minutes[0]=settings.prime_minutes[1]=5;
    application.settings_dirty=0;key(1<<KEY_SET,155);key(0,8);
    tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);tap(KEY_UP);
    CHECK(!application.settings_dirty && settings.prime_target[0]==60);
    tap(KEY_OK);CHECK(application.settings_dirty);
    tap(KEY_UP);tap(KEY_UP);tap(KEY_UP);tap(KEY_OK);tap(KEY_UP);tap(KEY_SET);
    CHECK(settings.prime_target[0]==61 && settings.stop_contact==STOP_CLOSED);
    for(i=0;i<400;++i)storage_service();storage_load();
    CHECK(settings.prime_target[0]==61 && settings.prime_minutes[0]==6 && settings.prime_minutes[1]==6);
    CHECK(settings.stop_contact==STOP_CLOSED);
}
static void quota_tests(void)
{
    unsigned i,total=0;
    fresh();quota_load();
    for(i=0;i<1000;++i) { CHECK(quota_take());++total; }
    quota_load(); /* Simulated power cycle consumes unspent reservation, never replenishes. */
    while(quota_take()) ++total;
    CHECK(total<=REPORT_LIMIT && total>=REPORT_LIMIT-32);CHECK(!quota_take());
    ++rtc_day;CHECK(quota_take());
    --rtc_day;quota_load(); /* Clock moving backwards must not grant another allowance. */
    total=1;while(quota_take()) ++total;CHECK(total<=REPORT_LIMIT);
}
static void grouped_quota_tests(void)
{
    unsigned remaining,i,cut,total;
    u8 backup[512], mode[5]={102,DP_ENUM,0,1,MODE_SPEED};
    u32 before;
    /* Real durable quota ledger, not the wire suite's mock allocator. */
    for(remaining=1;remaining<=4;++remaining) {
        /* Start from a reported running preset so mode, selection and run
           really change. Unchanged companion fields no longer consume
           credits merely to fill this test's remaining allowance. */
        fresh();app_select(1);connected();drain(90);
        for(i=(unsigned)reports;i<REPORT_LIMIT-remaining;++i)CHECK(quota_take());
        before=reports;receive(6,mode,5,0);
        telemetry.fault=4;app_evaluate();drain(1);
        CHECK(reports==before+1 && out_frame[6]==158 && out_frame[10]==4);
        drain(6);CHECK(reports==before+remaining);
        total=0;while(quota_take())++total;
        CHECK(total==0);
    }
    /* A failed UART reply remains pending. The60s DP retry delay prevents
       quota exhaustion; when it expires, a fault still precedes that reply.
       Complete the independent startup-time request before this fixture. */
    fresh();connected();drain(90);
    for(i=0;i<5;++i) { fake_tick+=250;tuya_second();tuya_service(); }
    CHECK(commands[0x1c]==1);
    receive(6,mode,5,0);
    uart_fail=1;drain(1);CHECK(out_frame[6]==102);
    telemetry.fault=4;uart_fail=0;before=reports;
    for(i=0;i<59;++i) {
        fake_tick+=250;tuya_second();tuya_service();
        CHECK(reports==before); /* No DP retry may leak through the delay. */
    }
    fake_tick+=250;tuya_second();tuya_service();
    CHECK(reports==before+1 && out_frame[3]==7 && out_frame[6]==158 && out_frame[10]==4);
    drain(1);CHECK(out_frame[6]==102 && out_frame[5]==5);
    /* Every EEPROM write cut while topping up a partially used reservation.
       Rejection preserves the two prepaid credits; reboot never creates any. */
    fresh();quota_load();CHECK(quota_take_many(30));memcpy(backup,eeprom,512);
    for(cut=0;cut<=13;++cut) {
        fresh();memcpy(eeprom,backup,512);quota_load();
        /* Reload discards previous prepaid credits, so establish a new
           32-credit block, use30, then force the following top-up to fail. */
        CHECK(quota_take_many(30));write_allow=(int)cut;
        if(cut<13) {
            CHECK(!quota_take_many(4));CHECK(quota_take_many(2));CHECK(!quota_take());
        } else CHECK(quota_take_many(4));
        write_allow=-1;quota_load();total=0;while(quota_take())++total;
        CHECK(total==REPORT_LIMIT-(cut<13?64:96));
    }
    fresh();quota_load();write_allow=0;
    CHECK(!quota_take_many(4) && !quota_take());
    write_allow=-1;CHECK(quota_take_many(4));
    total=4;while(quota_take())++total;CHECK(total==REPORT_LIMIT);
    /* A failed new-day reservation must not prematurely mutate the old
       day/credit state. Successful rollover grants exactly one new limit. */
    fresh();quota_load();CHECK(quota_take_many(30));
    ++rtc_day;write_allow=0;CHECK(!quota_take_many(4));
    --rtc_day;CHECK(quota_take_many(2));CHECK(!quota_take());
    ++rtc_day;write_allow=-1;CHECK(quota_take_many(4));
    total=4;while(quota_take())++total;CHECK(total==REPORT_LIMIT);
}
static void energy_journal_tests(void)
{
    u8 backup[512];
    unsigned i,cut;
    fresh();
    for(i=0;i<35;++i) { energy_pending_wh=i;CHECK(energy_save()); }
    memcpy(backup,eeprom,512);energy_load();CHECK(energy_pending_wh==34);
    for(cut=0;cut<21;++cut) {
        memcpy(eeprom,backup,512);write_allow=-1;energy_load();
        energy_pending_wh=99;write_allow=cut;energy_save();
        write_allow=-1;energy_load();
        CHECK(energy_pending_wh==34 || energy_pending_wh==99);
    }
}
static void ui_tests(void)
{
    fresh();tap(KEY_SET);CHECK(settings.selected==SELECT_AUTO); /* Diagram: quick press within 1s. */
    app_select(1);key(1<<KEY_SET,155);key(0,8);CHECK(settings.selected==1);
    CHECK(shown[0]==0 && shown[1]==0x73 && shown[2]==0x50 && shown[3]==0x10); /* r3.04 Pri */
    tap(KEY_OK);tap(KEY_DOWN);tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);
    CHECK(settings.prime_target[0]==99 && settings.prime_minutes[0]==1);
    tap(KEY_UP);CHECK(shown[0]==0x6d && shown[1]==0x39); /* SCHE */
    tap(KEY_UP);CHECK(shown[0]==0x39 && shown[1]==0x30); /* r3.04 Cloc */
    tap(KEY_OK);CHECK(shown[1]&0x80); /* Clock separator is digit 2 bit 7. */
    tap(KEY_SET);tap(KEY_UP);tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);
    CHECK(settings.stop_contact==STOP_OPEN);
    tap(KEY_UP);tap(KEY_OK);tap(KEY_OK);tap(KEY_UP);tap(KEY_OK);
    CHECK(settings.input==INPUT_DIO); /* OFF -> din in the diagram. */
    tap(KEY_SET); /* exit root */
    key((1<<KEY_DOWN)|(1<<KEY_UP),255);key(0,8);CHECK(application.pairing_request);
    tap(KEY_STOP);app_select(SELECT_AUTO);tap(KEY_STOP);
    CHECK(!application.paused && settings.selected==SELECT_STOP);
    tap(KEY_1);CHECK(!application.paused && settings.selected==1);
    key(1<<KEY_STOP,155);key(0,8);CHECK(settings.selected==0);
    settings.preset[0][0]=88;key(1<<KEY_SET,755);key(0,8);
    CHECK(settings.preset[0][0]==60 && application.factory_request);
    fresh();tap(KEY_SET);ui_second();key(1<<KEY_OK,8);
    CHECK((shown_leds&0x38)==0x18); /* Auto + power; LED6 is not the colon. */
    CHECK(shown[1]&0x80);
    key(0,1);CHECK(!(shown[1]&0x80)); /* Release restores status on next 20ms scan. */
}
static void energy_tests(void)
{
    unsigned i;
    u8 ack=1;
    fresh();connected();telemetry.running=1;drain(80);
    telemetry.power_dw=9000;
    for(i=0;i<600;++i) tuya_second();
    CHECK(energy_pending_wh==150 && energy_ws10==0);
    drain(80);CHECK(energy_flight_wh==150 && energy_uncertain);
    CHECK(counts[166]==1);receive(0x23,&ack,1,0);
    CHECK(!energy_uncertain && energy_flight_wh==0);
    for(i=0;i<600;++i) tuya_second();
    drain(80);CHECK(counts[166]==2); /* Equal successive energy increments must both be sent. */
    for(i=0;i<11;++i) tuya_second();
    drain(80);CHECK(energy_uncertain && counts[166]==2); /* Ambiguous ACK is not blindly retried. */
    energy_load();CHECK(energy_uncertain && energy_flight_wh==150);
    fresh();connected();telemetry.running=1;drain(80);
    energy_pending_wh=150;for(i=0;i<600;++i)tuya_second();
    /* Let due measurement refreshes succeed; fail the energy frame itself
       to exercise ambiguous SUM transmission rather than an earlier DP. */
    uart_fail_energy=1;drain(80);uart_fail_energy=0;
    CHECK(energy_uncertain && energy_flight_wh==150); /* Partial UART send is also ambiguous. */
}
static void reporting_day_test(void)
{
    unsigned long sec;
    unsigned i, worst_energy_wear=0;
    u8 ack=1;
    fresh(); connected(); telemetry.running=1;
    for(sec=0;sec<86400UL;++sec) {
        telemetry.current_ca=100+(sec%7);telemetry.voltage_dv=2300+(sec%11);
        telemetry.power_dw=9000+(sec%13);telemetry.rpm=2000+(sec%31);
        telemetry.power_percent=70+(sec%5);application.minute=(u16)(sec/60);
        tuya_second();
        for(i=0;i<4;++i) {
            fake_tick+=63;tuya_service();
            if(out_frame[3]==0x22 && energy_uncertain) receive(0x23,&ack,1,0);
        }
    }
    CHECK(reports<=REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    CHECK(counts[3]<=289 && counts[4]<=289 && counts[5]<=289);
    CHECK(counts[103]<=289 && counts[104]<=289 && counts[123]==1);
    CHECK(counts[166]>=140 && counts[166]<=145);
    for(i=0;i<14;++i) if(eeprom_writes[160+i*18+17]>worst_energy_wear)
        worst_energy_wear=eeprom_writes[160+i*18+17];
    CHECK(worst_energy_wear<=42);
    printf("24h noisy-telemetry simulation: %lu DP reports; energy intervals %lu\n",reports,counts[166]);
    printf("Most-written energy commit cell: %u writes/day\n",worst_energy_wear);
}
static void reporting_quiet_test(void)
{
    unsigned long sec,initial; unsigned i;
    fresh();connected();telemetry.current_ca=100;telemetry.voltage_dv=2300;
    telemetry.power_dw=telemetry.rpm=telemetry.power_percent=0;
    drain(90);initial=reports;
    for(sec=0;sec<86400UL;++sec) {
        application.minute=(u16)(sec/60);tuya_second();
        for(i=0;i<4;++i){fake_tick+=63;tuya_service();}
    }
    CHECK(counts[3]>=288 && counts[3]<=289 && counts[4]>=288 && counts[4]<=289);
    CHECK(counts[5]>=288 && counts[5]<=289 && counts[103]>=288 && counts[103]<=289);
    CHECK(counts[104]>=288 && counts[104]<=289);
    CHECK(counts[101]==1 && counts[102]==1 && counts[158]==1);
    CHECK(reports>=initial+5UL*287 && reports<=initial+5UL*288);
    CHECK(reports<=REPORT_LIMIT-CONTROL_REPORT_RESERVE && counts[123]==1 && !counts[166]);
    printf("24h unchanged stopped device: %lu DP reports, bounded measurement refresh; no duplicate status/error/clock reports\n",reports);
}
static void reporting_storm_test(void)
{
    unsigned i; unsigned long initial,after,background;
    u8 n=4, q[5]={121,DP_ENUM,0,1,2};
    fresh();connected();
    /* Duplicate requests while a snapshot is being sent must not restart it. */
    for(i=0;i<70;++i) { receive(8,0,0,0);fake_tick+=63;tuya_service(); }
    CHECK(reports<=70);
    /* A pathological source of repeated full snapshots is capped as
       background traffic, preserving credits for actual controls/faults. */
    for(i=0;i<6000;++i) {
        receive(8,0,0,0);fake_tick+=63;tuya_service();
        if(i%100==0) { n=3;receive(3,&n,1,0);n=4;receive(3,&n,1,0); }
    }
    initial=reports;background=reports;CHECK(initial<=REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    receive(6,q,5,0);drain(80);
    CHECK(settings.selected==2 && application.target==80);
    CHECK(reports>initial && counts[121]>1);
    after=counts[158];telemetry.fault=4;app_evaluate();drain(80);
    CHECK(!application.target && counts[158]>after);
    while(quota_take()) { }
    initial=reports;receive(0,0,0,0);CHECK(out_frame[3]==0);
    q[4]=0;receive(6,q,5,0);CHECK(settings.selected==0 && !application.target);
    drain(80);CHECK(reports==initial && reports<=REPORT_LIMIT);
    printf("Resync/reconnect flood: %lu background DPs; command, fault and heartbeat checks pass\n",background);
    fresh();quota_load();i=0;while(quota_take_background())++i;
    CHECK(i==REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    i=0;while(quota_take())++i;CHECK(i==CONTROL_REPORT_RESERVE);
    ++rtc_day;CHECK(quota_take_background());
}
int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc>1 && !strcmp(argv[1],"day")) reporting_day_test();
    else if(argc>1 && !strcmp(argv[1],"quiet")) reporting_quiet_test();
    else if(argc>1 && !strcmp(argv[1],"storm")) reporting_storm_test();
    else if(argc>1 && !strcmp(argv[1],"mode")) motor_mode_reply_tests();
    else if(argc>1 && !strcmp(argv[1],"menu_storage")) menu_storage_tests();
    /* Preferred-v2 control and menu behavior has dedicated test_v2_control
       and test_v2_ui harnesses. The default here runs shared core checks. */
    else if(argc==1 || !strcmp(argv[1],"core")) {
        settings_tests();protocol_tests();motor_tests();motor_receive_compatibility_tests();
        motor_fault_status_tests();rtc_tests();storage_tests();menu_storage_tests();quota_tests();grouped_quota_tests();energy_journal_tests();energy_tests();
    } else {
        fprintf(stderr,"Unknown suite; use core, mode, day, quiet or storm.\n"); return 2;
    }
    printf("PASS: %d assertions\n",assertions);return 0;
}
