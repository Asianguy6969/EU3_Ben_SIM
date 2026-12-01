#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"
#include "../include/reporting.h"

/* Host regression contracts for accepted controls. Real tuya/settings/app C;
 * UART and credit allocator are modeled. No cloud/panel behavior is assumed.
 * Track successful wire delivery separately from attempted/failed sends. */
static unsigned checks, cases, attempts, accepted_reports, quota_attempts, quota_debits;
static unsigned seen[167];
static u32 reported[167];
static u8 known[167], rx[128], uart_ok=1, quota_ok=1;
static u16 tick, rx_pos, rx_length, last_dp_tick;
static u8 had_dp_attempt;
static int budget=-1;
u32 energy_ws10, energy_pending_wh, energy_flight_wh;
u8 energy_uncertain;
u16 rtc_day;

#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)

u16 board_ticks(void) { return tick; }
u8 board_rx(u8 channel,u8 *b)
{
    CHECK(channel==2);
    if(rx_pos==rx_length) return 0;
    *b=rx[rx_pos++]; return 1;
}
u8 board_send(u8 channel,const u8 *p,u8 length)
{
    unsigned sum=0,i,pos;
    u8 id,type,n;
    u32 value;
    CHECK(channel==2 && length>=7 && length<=80);
    CHECK(p[0]==0x55 && p[1]==0xaa && p[2]==3 && !p[4] && p[5]+7==length);
    for(i=0;i+1<length;++i)sum+=p[i];
    CHECK((sum&255)==p[length-1]);
    if(p[3]!=7 && p[3]!=0x22)return uart_ok;
    if(had_dp_attempt)CHECK((u16)(tick-last_dp_tick)>=63);
    had_dp_attempt=1;last_dp_tick=tick;++attempts;
    for(pos=6;pos<length-1;pos+=4+n) {
        CHECK(pos+4<=length-1 && !p[pos+2]);
        id=p[pos];type=p[pos+1];n=p[pos+3];value=0;
        CHECK(id<167 && pos+4+n<=length-1);
        if(type==DP_VALUE || type==DP_ENUM || type==DP_BOOL) {
            CHECK(n==(type==DP_VALUE?4:1));
            for(i=0;i<n;++i)value=(value<<8)|p[pos+4+i];
        } else CHECK(type==DP_STRING);
        if(uart_ok) {
            ++accepted_reports;++seen[id];
            if(type!=DP_STRING) { reported[id]=value;known[id]=1; }
        }
    }
    CHECK(pos==length-1);
    return uart_ok;
}
u8 quota_take_many(u8 count)
{
    quota_attempts+=count;
    if(!quota_ok || (budget>=0 && budget<count))return 0;
    if(budget>=0)budget-=count;
    quota_debits+=count;return 1;
}
u8 quota_take(void) { return quota_take_many(1); }
u8 quota_take_background(void)
{
    if(budget>=0 && budget<=CONTROL_REPORT_RESERVE) { ++quota_attempts;return 0; }
    return quota_take();
}
u8 energy_save(void) { return 1; }
/* This retained harness isolates command replies, not RTC hardware. */
u8 rtc_set_datetime(const u8 *time) { (void)time; return 0; }

static const u8 working_mode[]={0x55,0xaa,0,2,0,0,1};
static const u8 online[]={0x55,0xaa,0,3,0,1,4,7};
static const u8 heartbeat[]={0x55,0xaa,0,0,0,0,0xff};

static void fresh(u8 mode)
{
    memset(&settings,0,sizeof(settings));memset(&application,0,sizeof(application));
    memset(&telemetry,0,sizeof(telemetry));
    app_init();settings_defaults();settings.mode=mode;settings.input=INPUT_OFF;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    telemetry.online=1;application.clock_valid=1;application.minute=100;
    settings.schedule[mode][0].enabled=1;settings.schedule[mode][0].start=60;
    settings.schedule[mode][0].end=120;
    energy_ws10=energy_pending_wh=energy_flight_wh=0;energy_uncertain=0;
    tick=rx_pos=rx_length=last_dp_tick=0;had_dp_attempt=0;
    attempts=accepted_reports=quota_attempts=quota_debits=0;
    memset(seen,0,sizeof(seen));memset(reported,0,sizeof(reported));memset(known,0,sizeof(known));
    uart_ok=quota_ok=1;budget=-1;tuya_init();
}
static void feed(const u8 *packet,unsigned length)
{
    CHECK(length<=sizeof(rx));memcpy(rx,packet,length);rx_pos=0;rx_length=(u16)length;
    tuya_service();CHECK(rx_pos==rx_length);
}
static void command(u8 id,u8 type,u32 value)
{
    u8 packet[15]={0x55,0xaa,0,6,0,0,0,0,0,0,0,0,0,0,0};
    unsigned i,n=type==DP_VALUE?4:1,sum=0;
    packet[5]=(u8)(n+4);packet[6]=id;packet[7]=type;packet[9]=(u8)n;
    for(i=0;i<n;++i)packet[10+i]=(u8)(value>>(8*(n-i-1)));
    for(i=0;i<n+10;++i)sum+=packet[i];packet[n+10]=(u8)sum;
    feed(packet,n+11);
}
static void advance(u16 ticks)
{
    tick=(u16)(tick+ticks);tuya_service();
}
static void drain(unsigned opportunities)
{
    while(opportunities--)advance(63);
}
static void connect(void)
{
    feed(working_mode,sizeof(working_mode));feed(online,sizeof(online));drain(100);
}
static void effective(u8 selection,u8 running)
{
    u8 preset;
    CHECK(settings.selected==selection && application.motor_requested==running);
    CHECK(known[121] && reported[121]==selection);
    CHECK(known[101] && reported[101]==running);
    for(preset=1;preset<=3;++preset) {
        CHECK(known[104+preset] && reported[104+preset]==(u32)(selection==preset));
        CHECK(known[112+preset] && reported[112+preset]==(u32)(selection==preset));
    }
}

static void fallback_tests(void)
{
    u8 mode,ready,preset,id;unsigned i,finished,before;
    for(mode=0;mode<2;++mode)for(ready=0;ready<2;++ready) {
        fresh(mode);if(ready)feed(working_mode,sizeof(working_mode));
        for(i=0;i<9;++i) {
            preset=(u8)(i%3+1);id=(u8)((mode?104:112)+preset);before=seen[id];
            command(id,DP_BOOL,1);CHECK(application.ui_wake_request);
            application.ui_wake_request=0;drain(60);
            CHECK(seen[id]>before);effective(preset,1);
            ++cases;
        }
        /* Legacy false is a no-op, but its reply must describe retained state. */
        command(id,DP_BOOL,0);drain(60);effective(3,1);CHECK(reported[id]==1);++cases;
        finished=accepted_reports;
        for(i=0;i<120;++i) {
            telemetry.rpm=(u16)(1000+i);telemetry.voltage_dv=(u16)(2200+i);
            tuya_second();advance(63);
        }
        CHECK(accepted_reports==finished); /* Finite response, no offline stream. */
        CHECK(!known[3] && !known[4] && !known[5] && !known[103] && !known[104]);
        ++cases;
    }
}

static void redundancy_tests(void)
{
    u8 mode;unsigned before121,before101,before157,before102,before156;
    for(mode=0;mode<2;++mode) {
        fresh(mode);connect();command(121,DP_ENUM,1);drain(60);effective(1,1);
        before121=seen[121];before101=seen[101];before157=seen[157];
        before102=seen[102];before156=seen[156];
        command(121,DP_ENUM,2);drain(60);effective(2,1);
        CHECK(seen[121]==before121+1); /* Command acknowledgement remains. */
        CHECK(seen[101]==before101 && seen[157]==before157);
        CHECK(seen[102]==before102 && seen[156]==before156);
        before121=seen[121];before101=seen[101];before157=seen[157];
        command(121,DP_ENUM,2);drain(60);effective(2,1);
        CHECK(seen[121]==before121+1);
        CHECK(seen[101]==before101 && seen[157]==before157);
        ++cases;
    }
}

static void connected_tests(void)
{
    static const u8 choices[]={0,1,2,3,4,1,3,0,2,4,0};
    u8 mode,selection;unsigned i;
    for(mode=0;mode<2;++mode) {
        fresh(mode);connect();effective(0,0);
        for(i=0;i<sizeof(choices);++i) {
            selection=choices[i];command(121,DP_ENUM,selection);
            if(selection==SELECT_AUTO)app_second();
            drain(60);effective(selection,selection!=0);++cases;
        }
        /* Mode change must stop even when old motor telemetry remains nonzero. */
        command(121,DP_ENUM,3);drain(60);telemetry.running=1;telemetry.rpm=2300;
        command(102,DP_ENUM,!mode);drain(60);effective(0,0);
        CHECK(known[102] && reported[102]==(u32)!mode && telemetry.rpm==2300);++cases;
    }
}

static void rapid_tests(void)
{
    u8 mode,legacy;unsigned i,before;
    for(mode=0;mode<2;++mode)for(legacy=0;legacy<2;++legacy) {
        fresh(mode);connect();tick=65500; /* Cross16-bit timer wrap during burst. */
        for(i=0;i<30;++i) {
            u8 preset=(u8)(i%3+1);
            if(legacy)command((u8)((mode?104:112)+preset),DP_BOOL,1);
            else command(121,DP_ENUM,preset);
            advance(7); /* 28ms per command, much faster than report pacing. */
        }
        drain(100);effective(3,1);
        before=accepted_reports;drain(100);CHECK(accepted_reports==before);
        ++cases;
    }
}

static void retry_tests(void)
{
    u8 mode,legacy;unsigned accepted,before,debited;
    for(mode=0;mode<2;++mode)for(legacy=0;legacy<2;++legacy) {
        fresh(mode);connect();command(121,DP_ENUM,1);drain(60);
        accepted=accepted_reports;before=attempts;debited=quota_debits;
        uart_ok=0;
        if(legacy)command((u8)((mode?104:112)+2),DP_BOOL,1);
        else command(121,DP_ENUM,2);
        drain(3);CHECK(attempts>before && accepted_reports==accepted);
        CHECK(quota_debits>debited); /* Failed sends retain their charge. */
        before=attempts;uart_ok=1;tuya_service();CHECK(attempts==before);
        advance(62);CHECK(attempts==before);advance(1);CHECK(attempts==before+1);
        drain(80);effective(2,1);++cases;
    }
}

static void quota_tests(void)
{
    u8 legacy;unsigned before,debited;
    for(legacy=0;legacy<2;++legacy) {
        fresh(MODE_POWER);connect();command(121,DP_ENUM,1);drain(60);
        before=accepted_reports;quota_ok=0;
        if(legacy)command(115,DP_BOOL,1);else command(121,DP_ENUM,3);
        drain(20);CHECK(settings.selected==3 && application.motor_requested);
        CHECK(accepted_reports==before);
        feed(heartbeat,sizeof(heartbeat));CHECK(accepted_reports==before);
        quota_ok=1;drain(80);effective(3,1);++cases;
        budget=2;debited=quota_debits;
        command(121,DP_ENUM,0);drain(80);
        CHECK(settings.selected==0 && !application.motor_requested);
        CHECK(quota_debits==debited+2 && budget==0);
        before=accepted_reports;command(121,DP_ENUM,2);drain(20);
        CHECK(settings.selected==2 && application.motor_requested && accepted_reports==before);
        budget=100;drain(80);effective(2,1);++cases;
    }
}

static void rejected_owner_tests(void)
{
    static const u8 ids[]={102,121,156,157};
    static const u8 types[]={DP_ENUM,DP_ENUM,DP_ENUM,DP_BOOL};
    static const u8 invalid[]={2,5,4,2};
    u8 mode,i;unsigned before;u32 expected;
    Settings saved_settings;Application saved_application;
    for(mode=0;mode<2;++mode)for(i=0;i<4;++i) {
        fresh(mode);connect();
        if(ids[i]==157) { command(156,DP_ENUM,INPUT_VOLTAGE);drain(60); }
        CHECK(dp_get(ids[i],&expected));
        CHECK(known[ids[i]] && reported[ids[i]]==expected);
        application.ui_wake_request=0;
        saved_settings=settings;saved_application=application;before=seen[ids[i]];
        command(ids[i],types[i],invalid[i]);drain(60);
        CHECK(!memcmp(&saved_settings,&settings,sizeof(settings)));
        CHECK(!memcmp(&saved_application,&application,sizeof(application)));
        CHECK(seen[ids[i]]==before+1 && reported[ids[i]]==expected);
        ++cases;
    }
}

int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc==1) { fallback_tests();redundancy_tests();connected_tests();rapid_tests();retry_tests();quota_tests();rejected_owner_tests(); }
    else if(!strcmp(argv[1],"fallback"))fallback_tests();
    else if(!strcmp(argv[1],"redundancy"))redundancy_tests();
    else if(!strcmp(argv[1],"connected"))connected_tests();
    else if(!strcmp(argv[1],"rapid"))rapid_tests();
    else if(!strcmp(argv[1],"retry"))retry_tests();
    else if(!strcmp(argv[1],"quota"))quota_tests();
    else if(!strcmp(argv[1],"rejected_owner"))rejected_owner_tests();
    else CHECK(0);
    printf("PASS: r3.11 Tuya %u cases, %u assertions\n",cases,checks);return 0;
}
