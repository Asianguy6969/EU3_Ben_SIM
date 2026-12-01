#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"
#include "../include/reporting.h"

/* Exercise the production application, settings, Tuya, RTC and persistent
 * journals together. Only physical UART, EEPROM and RTC registers are mocked.
 * These are UART-attempt counts, not a simulation of Tuya's billing or panel. */
static unsigned checks, cases, reports, attempts, i2c_time_writes, eeprom_writes;
static unsigned seen[167], non_dp[256];
static u32 reported[167], last_report_tick[167], clock_request_tick;
static u32 now_ticks, early_reports, early_energy, energy_sum;
static u8 known[167], eeprom[512], rtc_regs[32], rx[128];
static u8 rx_pos, rx_length, ack_pending, auto_ack=1, uart_ok=1;
static u8 measure_intervals, check_energy_interval;
/* Deliberately small downstream-loss model: UART may report success while
 * a receiver retains an older measurement. This is not Tuya cloud emulation. */
static u8 discard_measurements;
static u32 receiver_value[167];
static unsigned receiver_seen[167];
static u16 tick;

#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"FAIL line %d at %lu ticks: %s\n",__LINE__,now_ticks,#x); exit(1); } } while(0)

u16 board_ticks(void) { return tick; }
void ui_pairing_status(u8 status) { CHECK(status<=6); }
u8 board_eeprom_read(u16 address) { CHECK(address<512); return eeprom[address]; }
u8 board_eeprom_write(u16 address,u8 value)
{ CHECK(address<512); eeprom[address]=value; ++eeprom_writes; return 1; }
u8 board_i2c_read(u8 reg,u8 *data,u8 length)
{ CHECK((unsigned)reg+length<=32); memcpy(data,rtc_regs+reg,length); return 1; }
u8 board_i2c_write(u8 reg,const u8 *data,u8 length)
{
    CHECK((unsigned)reg+length<=32); memcpy(rtc_regs+reg,data,length);
    if(reg==0x10 && length==7) ++i2c_time_writes;
    return 1;
}
u8 board_rx(u8 channel,u8 *value)
{
    static const u8 ack[]={0x55,0xaa,0,0x23,0,1,1,0x24};
    CHECK(channel==2);
    if(rx_pos==rx_length && ack_pending && auto_ack) {
        memcpy(rx,ack,sizeof(ack)); rx_pos=0; rx_length=sizeof(ack); ack_pending=0;
    }
    if(rx_pos==rx_length) return 0;
    *value=rx[rx_pos++]; return 1;
}
static u8 live_id(u8 id) { return (id>=3 && id<=5) || id==103 || id==104; }
u8 board_send(u8 channel,const u8 *p,u8 length)
{
    unsigned sum=0,i,pos,n,id,type;
    u32 value,gap;
    CHECK(channel==2 && length>=7 && length<=80);
    CHECK(p[0]==0x55 && p[1]==0xaa && p[2]==3 && !p[4] && p[5]+7==length);
    for(i=0;i+1<length;++i) sum+=p[i];
    CHECK((sum&255)==p[length-1]);
    if(p[3]!=7 && p[3]!=0x22) {
        ++non_dp[p[3]];
        if(p[3]==0x1c) { CHECK(length==7); clock_request_tick=now_ticks; }
        return uart_ok;
    }
    for(pos=6;pos<length-1;pos+=4+n) {
        CHECK(pos+4<=length-1 && !p[pos+2]);
        id=p[pos]; type=p[pos+1]; n=p[pos+3]; value=0;
        CHECK(id<167 && pos+4+n<=length-1);
        ++attempts;
        if(type==DP_VALUE || type==DP_BOOL || type==DP_ENUM) {
            CHECK(n==(type==DP_VALUE?4:1));
            for(i=0;i<n;++i) value=(value<<8)|p[pos+4+i];
        } else CHECK(type==DP_STRING);
        if(!uart_ok) continue;
        if(known[id]) {
            gap=now_ticks-last_report_tick[id];
            if(measure_intervals && live_id((u8)id)) {
                /* Production ages advance in whole seconds; UART slots can
                   move within a second. Permit that subsecond phase only. */
                CHECK(gap>4UL*250);
                if(gap<299UL*250) ++early_reports;
            }
            if(measure_intervals && id==166 && gap<599UL*250) ++early_energy;
            if(check_energy_interval && id==166) CHECK(gap>9UL*250);
        }
        ++reports; ++seen[id]; known[id]=1; reported[id]=value;
        last_report_tick[id]=now_ticks;
        if(live_id((u8)id) && !discard_measurements) {
            receiver_value[id]=value; ++receiver_seen[id];
        }
        if(id==166) { CHECK(p[3]==0x22 && value>0); energy_sum+=value; ack_pending=1; }
    }
    CHECK(pos==length-1);
    return uart_ok;
}
static u8 bcd(unsigned v) { return (u8)((v/10)*16+v%10); }
static unsigned dec(u8 v) { return (v>>4)*10+(v&15); }
static void rtc_tick(void)
{
    unsigned second=dec(rtc_regs[0x10])+1,minute=dec(rtc_regs[0x11]),hour=dec(rtc_regs[0x12]);
    if(second==60) { second=0; if(++minute==60) { minute=0; hour=(hour+1)%24; } }
    rtc_regs[0x10]=bcd(second); rtc_regs[0x11]=bcd(minute); rtc_regs[0x12]=bcd(hour);
    /* Hold the calendar at one valid budget day, including a full 24h test. */
}
static void packet(u8 cmd,const u8 *data,u8 length)
{
    unsigned i,sum=0;
    CHECK((unsigned)length+7<=sizeof(rx) && rx_pos==rx_length);
    rx[0]=0x55; rx[1]=0xaa; rx[2]=0; rx[3]=cmd; rx[4]=0; rx[5]=length;
    for(i=0;i<length;++i) rx[6+i]=data[i];
    for(i=0;i<(unsigned)length+6;++i) sum+=rx[i];
    rx[length+6]=(u8)sum; rx_pos=0; rx_length=length+7;
    tuya_service(); CHECK(rx_pos==rx_length);
}
static void command(u8 id,u8 type,u32 value)
{
    u8 data[8],n=type==DP_VALUE?4:1,i;
    data[0]=id; data[1]=type; data[2]=0; data[3]=n;
    for(i=0;i<n;++i) data[4+i]=(u8)(value>>(8*(n-i-1)));
    packet(6,data,n+4);
}
static void measurements(unsigned long second)
{
    telemetry.current_ca=(u16)(400+second%97);
    telemetry.voltage_dv=(u16)(2200+second%31);
    telemetry.power_dw=36000+second%109;
    telemetry.rpm=(u16)(1800+second%127);
    telemetry.power_percent=(u16)(60+second%17);
}
static void set_measurement(u8 id,u32 value)
{
    switch(id) {
    case 3:telemetry.current_ca=(u16)value;break;
    case 4:telemetry.voltage_dv=(u16)value;break;
    case 5:telemetry.power_dw=value;break;
    case 103:telemetry.rpm=(u16)value;break;
    case 104:telemetry.power_percent=(u16)value;break;
    default:CHECK(0);
    }
}
static void changed_measurements(unsigned n)
{
    telemetry.current_ca=(u16)(500+100*n);
    telemetry.voltage_dv=(u16)(2500+200*n);
    telemetry.power_dw=50000UL+10000UL*n;
    telemetry.rpm=(u16)(2100+300*n);
    telemetry.power_percent=(u16)(80+10*n);
}
static void step(unsigned seconds,u8 noise,u8 analog_activity)
{
    unsigned j,k;
    while(seconds--) {
        if(noise) measurements(now_ticks/250+1);
        if(analog_activity) app_inputs(0,(u16)(4000+(now_ticks/250%50)*100),0);
        for(j=0;j<10;++j) {
            tick=(u16)(tick+25); now_ticks+=25;
            tuya_service();
            for(k=0;k<5;++k) storage_service();
        }
        rtc_tick(); rtc_second(); app_second(); tuya_second(); tuya_service();
    }
}
static void fresh(u8 analog)
{
    memset(eeprom,0xff,sizeof(eeprom)); memset(rtc_regs,0,sizeof(rtc_regs));
    memset(&settings,0,sizeof(settings)); memset(&application,0,sizeof(application));
    memset(&telemetry,0,sizeof(telemetry)); memset(seen,0,sizeof(seen));
    memset(non_dp,0,sizeof(non_dp)); memset(known,0,sizeof(known));
    memset(reported,0,sizeof(reported)); memset(last_report_tick,0,sizeof(last_report_tick));
    memset(receiver_value,0,sizeof(receiver_value)); memset(receiver_seen,0,sizeof(receiver_seen));
    now_ticks=early_reports=early_energy=energy_sum=clock_request_tick=0;
    reports=attempts=i2c_time_writes=eeprom_writes=0;
    rx_pos=rx_length=ack_pending=measure_intervals=check_energy_interval=0;
    discard_measurements=0;
    auto_ack=uart_ok=1; tick=0;
    rtc_regs[0x13]=0x10; rtc_regs[0x14]=0x26; rtc_regs[0x15]=0x11; rtc_regs[0x16]=0x26;
    app_init(); rtc_init(); storage_load();
    settings.input=INPUT_OFF; settings.stop_contact=STOP_DISABLED;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    telemetry.online=telemetry.running=1; measurements(0);
    app_select(1);
    if(analog) { app_set_input(INPUT_VOLTAGE); app_inputs(0,4000,0); }
    tuya_init(); CHECK(application.clock_valid);
}
static void connect(void)
{
    const u8 online=4;
    packet(2,0,0); packet(3,&online,1);
}
static unsigned live_count(void) { return seen[3]+seen[4]+seen[5]+seen[103]+seen[104]; }

static void steady_day(void)
{
    static const u8 ids[]={3,4,5,103,104};
    unsigned i;
    fresh(0); connect(); step(40,0,0); measure_intervals=1;
    step(86400-40,1,0);
    for(i=0;i<5;++i) CHECK(seen[ids[i]]>=280);
    CHECK(early_reports>0 && early_energy==0);
    CHECK(early_reports<=30UL+86400UL/180);
    CHECK(seen[166]>=140 && seen[166]<=144);
    CHECK(seen[123]==1 && non_dp[0x1c]==1);
    CHECK(reports<=2200 && reports==attempts && eeprom_writes>0);
    ++cases;
    printf("steady24h reports=%u measurements=%u energy=%u clock=%u\n",reports,live_count(),seen[166],seen[123]);
}
static void quiet_day(void)
{
    static const u8 ids[]={3,4,5,103,104};
    unsigned i;
    fresh(0); app_stop(1); telemetry.running=0;
    telemetry.current_ca=telemetry.power_dw=telemetry.rpm=telemetry.power_percent=0;
    telemetry.voltage_dv=2300;
    tuya_init(); connect(); step(40,0,0); measure_intervals=1;
    step(86400-40,0,0);
    for(i=0;i<5;++i) { CHECK(seen[ids[i]]>=288); CHECK(seen[ids[i]]<=289); }
    CHECK(early_reports==0 && early_energy==0 && seen[166]==0);
    CHECK(seen[123]==1 && non_dp[0x1c]==1);
    CHECK(seen[101]==1 && seen[102]==1 && seen[158]==1);
    CHECK(reports>=1440 && reports<=1520 && reports==attempts);
    CHECK(reports<=REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    ++cases;
    printf("quiet24h reports=%u measurements=%u maximum_age_refresh=yes control_duplicates=no\n",reports,live_count());
}
static void stable_receiver_recovery(void)
{
    static const u8 ids[]={3,4,5,103,104};
    unsigned before[5], received[5], i, clock_before;
    u32 stale[5], latest[5];
    fresh(0); connect(); step(60,0,0);
    for(i=0;i<5;++i) { stale[i]=receiver_value[ids[i]]; received[i]=receiver_seen[ids[i]]; }
    discard_measurements=1; changed_measurements(0); command(121,DP_ENUM,2); step(9,0,0);
    for(i=0;i<5;++i) {
        CHECK(reported[ids[i]]!=stale[i]);
        CHECK(receiver_value[ids[i]]==stale[i] && receiver_seen[ids[i]]==received[i]);
        before[i]=seen[ids[i]]; latest[i]=reported[ids[i]];
    }
    /* The MCU cached these successful UART sends. No query, command or new
       measurement change follows; the ordinary maximum age must recover. */
    discard_measurements=0; clock_before=seen[123]; measure_intervals=1;
    step(305,0,0);
    for(i=0;i<5;++i) {
        CHECK(seen[ids[i]]==before[i]+1);
        CHECK(receiver_seen[ids[i]]==received[i]+1 && receiver_value[ids[i]]==latest[i]);
    }
    CHECK(seen[123]==clock_before && early_reports==0);
    ++cases;
    printf("stable_receiver_recovery all_five_latest=yes within305s=yes clock_unchanged=yes\n");
}
static void uart_failure_recovery(void)
{
    static const u8 ids[]={3,4,5,103,104};
    unsigned before, failed, i, hb, recovered_reports;
    u32 expected;
    fresh(0); connect(); step(60,0,0);
    uart_ok=0; changed_measurements(0); command(121,DP_ENUM,2);
    before=attempts; hb=non_dp[0];
    for(i=0;i<30;++i) {
        packet(0,0,0); /* Heartbeat/parser service survives a DP backoff. */
        step(60,0,0);
    }
    failed=attempts-before;
    CHECK(failed>0 && failed<=31);
    CHECK(non_dp[0]==hb+30 && settings.selected==2 && application.motor_requested);
    /* Commands remain local and coalesce to the latest effective state. */
    command(121,DP_ENUM,3); CHECK(settings.selected==3);
    changed_measurements(1); uart_ok=1; recovered_reports=reports;
    step(60,0,0);
    CHECK(reports>recovered_reports); /* First retry within the60s backoff. */
    step(5,0,0); /* The remaining individually paced DP frames also drain. */
    CHECK(reported[121]==3 && reported[101]==application.motor_requested);
    for(i=0;i<5;++i) {
        CHECK(dp_get(ids[i],&expected)); CHECK(reported[ids[i]]==expected);
    }
    CHECK(attempts<2200 && reports<attempts);
    ++cases;
    printf("UART_failure1800 attempts=%u first_retry_within60s=yes latest_within65s=yes heartbeats=%u\n",failed,non_dp[0]-hb);
}
static void noisy_activity_day(void)
{
    fresh(1); connect(); step(40,0,0); measure_intervals=check_energy_interval=1;
    step(86400-40,1,1);
    CHECK(early_reports>0 && early_energy==0);
    CHECK(early_reports+early_energy<=30UL+86400UL/180);
    CHECK(reports<=2200 && reports==attempts);
    CHECK(seen[123]==1 && non_dp[0x1c]==1 && !energy_uncertain);
    ++cases;
    printf("noisy24h reports=%u early_measurements=%lu early_energy=%lu\n",reports,early_reports,early_energy);
}
static void short_burst(void)
{
    unsigned before[5],i,n,clock_before,selection_before;
    static const u8 ids[]={3,4,5,103,104};
    fresh(0); connect(); step(60,0,0); measure_intervals=1;
    for(i=0;i<5;++i) before[i]=seen[ids[i]];
    clock_before=seen[123]; selection_before=seen[121];
    changed_measurements(0); command(121,DP_ENUM,2); step(2,0,0);
    CHECK(seen[121]>selection_before && reported[121]==2 && settings.selected==2);
    step(7,0,0);
    for(i=0;i<5;++i) CHECK(seen[ids[i]]>before[i]);
    step(36,0,0); n=live_count();
    /* Repeating an unchanged selection still acknowledges it, but does not
       manufacture measurement changes or another energy upload. */
    selection_before=seen[121]; command(121,DP_ENUM,2); step(90,0,0);
    CHECK(seen[121]>selection_before && live_count()==n && seen[123]==clock_before);
    CHECK(early_reports+early_energy<=30);
    ++cases;
    printf("burst early_measurements=%lu early_energy=%lu repeated_control_ack=yes\n",early_reports,early_energy);
}
static void energy_stop(void)
{
    unsigned before;
    fresh(0); connect(); step(60,0,0);
    CHECK(seen[166]==0);
    measure_intervals=check_energy_interval=1;
    command(121,DP_ENUM,2); step(35,0,0);
    CHECK(seen[166]==0); /* Controls do not create early energy uploads. */
    step(510,0,0); CHECK(seen[166]==1); /* First normal600s upload. */
    check_energy_interval=0;
    before=seen[166]; telemetry.running=0; command(121,DP_ENUM,0); step(5,0,0);
    CHECK(seen[166]==before+1);
    before=seen[166]; step(100,0,0);
    CHECK(seen[166]==before); /* Nonzero stopped power must not cause a send loop. */
    CHECK(!energy_uncertain && energy_pending_wh>0 && energy_sum>0);
    ++cases;
    printf("energy_600s_and_stop reports=%u pending_wh=%lu\n",seen[166],energy_pending_wh);
}
static void quota_limits(void)
{
    unsigned background=0,control=0,before,i;
    fresh(0);
    while(quota_take_background()) ++background;
    CHECK(background==2200);
    while(quota_take()) ++control;
    CHECK(control==1000 && background+control==3200);
    quota_load(); CHECK(!quota_take() && !quota_take_background());
    ++cases;
    fresh(0); connect(); step(40,0,0);
    for(i=0;i<1000;++i) {
        command(121,DP_ENUM,(u32)(i%3+1)); step(3,1,0);
    }
    CHECK(attempts==3200 && reports==3200);
    before=reports; command(121,DP_ENUM,0); step(3,1,0);
    CHECK(settings.selected==0 && !application.motor_requested && reports==before);
    quota_load(); tuya_init(); connect(); step(40,1,0);
    CHECK(reports==before);
    ++cases;
    printf("quota background=%u priority=%u wire_ceiling=%u reboot_refill=no\n",background,control,reports);
}
static void clock_once(void)
{
    const u8 online=4,offline=2;
    u8 time[]={1,26,11,26,13,14,15,4};
    unsigned before;
    fresh(0); packet(0x1c,time,sizeof(time)); CHECK(i2c_time_writes==0);
    connect(); step(4,0,0); CHECK(non_dp[0x1c]==0);
    step(2,0,0); CHECK(non_dp[0x1c]==1 && clock_request_tick>=1250);
    time[2]=2; time[3]=30; packet(0x1c,time,sizeof(time)); CHECK(i2c_time_writes==0);
    time[2]=11; time[3]=26; time[7]=5; packet(0x1c,time,sizeof(time)); CHECK(i2c_time_writes==0);
    time[7]=4; time[0]=0; packet(0x1c,time,sizeof(time)); CHECK(i2c_time_writes==0);
    time[0]=1; packet(0x1c,time,sizeof(time)-1); CHECK(i2c_time_writes==0);
    packet(0x1c,time,sizeof(time));
    CHECK(i2c_time_writes==1 && application.minute==13*60+14 && rtc_regs[0x10]==0x15);
    time[4]=17; packet(0x1c,time,sizeof(time));
    CHECK(i2c_time_writes==1 && application.minute==13*60+14);
    step(40,0,0); CHECK(reported[123]==13*60+14);
    before=seen[123]; step(4000,0,0);
    CHECK(seen[123]==before && non_dp[0x1c]==1);
    command(123,DP_VALUE,740); step(2,0,0);
    CHECK(seen[123]==before+1 && reported[123]==740);
    before=seen[123]; CHECK(dp_set(123,DP_VALUE,741)); step(2,0,0);
    CHECK(seen[123]==before+1 && reported[123]==741 && !clock_report_pending);
    before=seen[123]; CHECK(!dp_set(123,DP_VALUE,1440)); step(2,0,0);
    CHECK(seen[123]==before && !clock_report_pending);
    before=seen[123]; packet(8,0,0); step(35,0,0); CHECK(seen[123]==before+1);
    packet(3,&offline,1); step(7,0,0); packet(3,&online,1); step(40,0,0);
    CHECK(non_dp[0x1c]==1);
    ++cases;
    fresh(0); connect(); step(4,0,0); uart_ok=0; step(3,0,0);
    CHECK(non_dp[0x1c]==1); uart_ok=1; step(650,0,0);
    CHECK(non_dp[0x1c]==1 && i2c_time_writes==0);
    ++cases;
    printf("clock startup_once=yes invalid_rejected=yes duplicate_rejected=yes periodic_dp123=no query_and_set=yes\n");
}
/* Literal engineering thresholds, independent of the implementation constants.
 * Values are raw DP units: centi-A, deci-V, deci-W, RPM and percentage points.
 * Each scenario has a quiet controller: no command opens a reporting window. */
static void tolerance_boundaries(void)
{
    static const struct { u8 id; u32 baseline, below, at; } vectors[]={
        {3,50,9,10},{3,400,39,40},{3,101,10,11},
        {4,500,19,20},{4,2300,45,46},{4,2301,46,47},
        {5,100,49,50},{5,10000,999,1000},{5,10001,1000,1001},{5,90000,8999,9000},
        {103,1000,49,50},{103,2800,83,84},{103,1801,54,55},
        {104,20,4,5},{104,80,4,5}
    };
    unsigned i,down,before,all_before;
    u32 value;
    for(i=0;i<sizeof(vectors)/sizeof(vectors[0]);++i) for(down=0;down<2;++down) {
        fresh(0); set_measurement(vectors[i].id,vectors[i].baseline);
        tuya_init(); connect(); step(60,0,0); measure_intervals=1;
        before=seen[vectors[i].id]; all_before=live_count();
        CHECK(before==1 && reported[vectors[i].id]==vectors[i].baseline);
        value=down ? vectors[i].baseline-vectors[i].below:vectors[i].baseline+vectors[i].below;
        set_measurement(vectors[i].id,value); step(8,0,0);
        CHECK(seen[vectors[i].id]==before && live_count()==all_before);
        value=down ? vectors[i].baseline-vectors[i].at:vectors[i].baseline+vectors[i].at;
        set_measurement(vectors[i].id,value); step(8,0,0);
        CHECK(seen[vectors[i].id]==before+1 && reported[vectors[i].id]==value);
        CHECK(live_count()==all_before+1 && seen[121]==1);
        ++cases;
    }
    printf("tolerance_boundaries vectors=%u both_directions=yes fractional_percent=yes high_power32bit=yes controls_required=no\n",
        (unsigned)(sizeof(vectors)/sizeof(vectors[0])));
}
static void gradual_change(void)
{
    unsigned before,i;
    fresh(0); connect(); step(60,0,0); measure_intervals=1; before=seen[3];
    CHECK(reported[3]==400);
    for(i=1;i<4;++i) { telemetry.current_ca=(u16)(400+i*10); step(8,0,0); CHECK(seen[3]==before); }
    telemetry.current_ca=440; step(8,0,0); CHECK(seen[3]==before+1 && reported[3]==440);
    /* The next percentage is based on440, not400 and not the prior sample. */
    telemetry.current_ca=480; step(8,0,0); CHECK(seen[3]==before+1);
    telemetry.current_ca=484; step(8,0,0); CHECK(seen[3]==before+2 && reported[3]==484);
    ++cases;
    printf("gradual_change reference=last_reported percentage_reference_updates=yes\n");
}
static void zero_noise_and_run_change(void)
{
    static const u8 ids[]={3,5,103,104};
    unsigned before[4],voltage_before,i;
    fresh(0);
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    tuya_init(); connect(); step(60,0,0); measure_intervals=1;
    for(i=0;i<4;++i) { before[i]=seen[ids[i]]; set_measurement(ids[i],0); }
    voltage_before=seen[4]; telemetry.voltage_dv=2199;
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]);
    CHECK(seen[4]==voltage_before); /* Raw zero jitter is not an operating transition. */
    telemetry.running=0; step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+1 && reported[ids[i]]==0);
    CHECK(seen[4]==voltage_before);
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    telemetry.running=1; step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+2 && reported[ids[i]]==1);
    CHECK(seen[4]==voltage_before);
    ++cases;
    printf("zero_noise suppressed=yes confirmed_stop_start_feedback=yes voltage_not_forced=yes\n");
}
static void measurement_coalescing(void)
{
    unsigned before;
    fresh(0); telemetry.rpm=1000; tuya_init(); connect(); step(60,0,0);
    measure_intervals=1; before=seen[103];
    telemetry.rpm=1100; step(2,0,0); CHECK(seen[103]==before+1 && reported[103]==1100);
    telemetry.rpm=1200; step(1,0,0); CHECK(seen[103]==before+1);
    telemetry.rpm=1300; step(1,0,0); CHECK(seen[103]==before+1);
    telemetry.rpm=1400; step(4,0,0); CHECK(seen[103]==before+2 && reported[103]==1400);
    ++cases;
    printf("measurement_gap minimum5s=yes latest_pending_value=yes\n");
}
static void failed_send_reference(void)
{
    unsigned before,attempt_before;
    fresh(0); connect(); step(60,0,0); measure_intervals=1;
    before=seen[3]; attempt_before=attempts;
    telemetry.current_ca=440; uart_ok=0; step(3,0,0);
    CHECK(attempts==attempt_before+1 && seen[3]==before);
    /*440 never left UART successfully:432 remains below the400 reference. */
    telemetry.current_ca=432; uart_ok=1; step(65,0,0);
    CHECK(seen[3]==before && reported[3]==400);
    telemetry.current_ca=450; step(8,0,0);
    CHECK(seen[3]==before+1 && reported[3]==450);
    ++cases;
    printf("failed_measurement cache_not_advanced=yes failure_charged=yes retry_backoff=yes\n");
}
static void staggered_run_samples(void)
{
    static const u8 ids[]={3,5,103,104};
    unsigned before[4],voltage_before,i;
    fresh(0);
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    tuya_init(); connect(); step(60,0,0); measure_intervals=1;
    for(i=0;i<4;++i) before[i]=seen[ids[i]];
    voltage_before=seen[4]; telemetry.voltage_dv=2199;
    /* Motor status and its measurement tags are separate UART replies.
       Status may change before the small current/power/RPM samples arrive. */
    telemetry.running=0; step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+1 && reported[ids[i]]==1);
    for(i=0;i<4;++i) set_measurement(ids[i],0);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+2 && reported[ids[i]]==0);
    /* Stopped zero-to-small noise must not repeatedly trigger reports. */
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+2 && reported[ids[i]]==0);
    for(i=0;i<4;++i) set_measurement(ids[i],0);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+2);
    /* The converse applies at start: status arrives before positive samples. */
    telemetry.running=1; step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+3 && reported[ids[i]]==0);
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+4 && reported[ids[i]]==1);
    /* Running small-to-zero noise is the opposite direction and filtered. */
    for(i=0;i<4;++i) set_measurement(ids[i],0);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+4 && reported[ids[i]]==1);
    for(i=0;i<4;++i) set_measurement(ids[i],1);
    step(10,0,0);
    for(i=0;i<4;++i) CHECK(seen[ids[i]]==before[i]+4);
    CHECK(seen[4]==voltage_before);
    ++cases;
    printf("staggered_status_then_samples stop_zero=yes start_positive=yes opposite_noise_suppressed=yes voltage_not_forced=yes\n");
}
int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    CHECK(argc==2);
    if(!strcmp(argv[1],"steady")) steady_day();
    else if(!strcmp(argv[1],"quiet")) quiet_day();
    else if(!strcmp(argv[1],"recovery")) stable_receiver_recovery();
    else if(!strcmp(argv[1],"uart_recovery")) uart_failure_recovery();
    else if(!strcmp(argv[1],"noise")) noisy_activity_day();
    else if(!strcmp(argv[1],"burst")) short_burst();
    else if(!strcmp(argv[1],"energy")) energy_stop();
    else if(!strcmp(argv[1],"quota")) quota_limits();
    else if(!strcmp(argv[1],"clock")) clock_once();
    else if(!strcmp(argv[1],"tolerances")) tolerance_boundaries();
    else if(!strcmp(argv[1],"drift")) gradual_change();
    else if(!strcmp(argv[1],"zero")) zero_noise_and_run_change();
    else if(!strcmp(argv[1],"coalescing")) measurement_coalescing();
    else if(!strcmp(argv[1],"failed_reference")) failed_send_reference();
    else if(!strcmp(argv[1],"staggered")) staggered_run_samples();
    else CHECK(0);
    printf("PASS %s cases=%u assertions=%u\n",argv[1],cases,checks);
    return 0;
}
