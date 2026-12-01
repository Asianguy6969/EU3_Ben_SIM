#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"
#include "../include/reporting.h"
#include "tuya_schema_vectors.h"

/* Published Tuya wire examples are literal independent vectors. Schema cases
   are generated from the supplied DP workbook extract, not from settings.c.
   Actual tuya.c/application.c/settings.c run; only peripherals and the quota
   allocator are replaced. This does not test wiring or cloud configuration. */
static unsigned assertions, sends, reports, quota_calls, schema_writable, schema_readonly;
static unsigned seen[167], command_frames[256];
static u32 reported[167];
static u8 received[512], sent[80], sent_length, send_ok=1, quota_ok=1;
static u16 received_at, received_length, tick;
static int credit_budget=-1;
static u8 pairing_status;
u32 energy_ws10, energy_pending_wh, energy_flight_wh;
u8 energy_uncertain;
u16 rtc_day;
#define CHECK(x) do { ++assertions; if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1); } } while(0)
u16 board_ticks(void) { return tick; }
void ui_pairing_status(u8 status) { pairing_status=status; }
u8 board_rx(u8 channel,u8 *b)
{
    CHECK(channel==2);
    if(received_at==received_length) return 0;
    *b=received[received_at++];return 1;
}
u8 board_send(u8 channel,const u8 *p,u8 n)
{
    unsigned i,pos,sum=0;
    CHECK(channel==2 && n>=7 && n<=sizeof(sent));
    CHECK(p[0]==0x55 && p[1]==0xaa && p[2]==3);
    CHECK(p[4]==0 && p[5]+7==n);
    for(i=0;i+1<n;++i)sum+=p[i];
    CHECK((sum&255)==p[n-1]);
    memcpy(sent,p,n);sent_length=n;++sends;++command_frames[p[3]];
    if(p[3]==7 || p[3]==0x22) {
        for(pos=6;pos<n-1;pos+=4+p[pos+3]) {
            u8 id=p[pos],type=p[pos+1],length=p[pos+3];u32 v=0;
            ++reports;CHECK(id<167 && p[pos+2]==0 && pos+4+length<=n-1);
            ++seen[id];
            if(type==DP_VALUE || type==DP_ENUM || type==DP_BOOL) {
                CHECK(length==(type==DP_VALUE?4:1));
                for(i=0;i<length;++i)v=(v<<8)|p[pos+4+i];
                reported[id]=v;
            }
        }
        CHECK(pos==n-1);
    }
    return send_ok;
}
u8 quota_take_many(u8 count) {
    quota_calls+=count;
    if(!quota_ok || (credit_budget>=0 && credit_budget<count))return 0;
    if(credit_budget>=0)credit_budget-=count;return 1;
}
u8 quota_take(void) { return quota_take_many(1); }
u8 quota_take_background(void) { return quota_take(); }
u8 energy_save(void) { return 1; }
/* Calendar/I2C behavior is exercised by test_rtc_datetime and integration. */
u8 rtc_set_datetime(const u8 *time) { (void)time; return 0; }

static void fresh(void)
{
    memset(&settings,0,sizeof(settings));memset(&telemetry,0,sizeof(telemetry));
    memset(&application,0,sizeof(application));
    app_init();settings_defaults();settings.input=INPUT_OFF;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    telemetry.online=1;application.clock_valid=1;
    energy_ws10=energy_pending_wh=energy_flight_wh=0;energy_uncertain=0;
    received_at=received_length=tick=0;sends=reports=quota_calls=0;
    memset(seen,0,sizeof(seen));memset(reported,0,sizeof(reported));
    memset(command_frames,0,sizeof(command_frames));pairing_status=255;
    quota_ok=send_ok=1;credit_budget=-1;tuya_init();
}
static void feed(const u8 *p,unsigned n)
{
    CHECK(n<=sizeof(received));memcpy(received,p,n);
    received_at=0;received_length=(u16)n;tuya_service();
    CHECK(received_at==received_length);
}
static void expect(const u8 *p,unsigned n)
{
    unsigned i;
    if(sent_length!=n || memcmp(sent,p,n)) {
        fprintf(stderr,"Expected:");for(i=0;i<n;++i)fprintf(stderr," %02x",p[i]);
        fprintf(stderr,"\nActual:");for(i=0;i<sent_length;++i)fprintf(stderr," %02x",sent[i]);
        fprintf(stderr,"\n");
    }
    CHECK(sent_length==n && !memcmp(sent,p,n));
}
static const u8 heartbeat[]={0x55,0xaa,0,0,0,0,0xff};
static const u8 product_query[]={0x55,0xaa,0,1,0,0,0};
static const u8 mode_query[]={0x55,0xaa,0,2,0,0,1};
static const u8 cloud_status[]={0x55,0xaa,0,3,0,1,4,7};
static const u8 first_response[]={0x55,0xaa,3,0,0,1,0,3};
static const u8 later_response[]={0x55,0xaa,3,0,0,1,1,4};
static const u8 mode_response[]={0x55,0xaa,3,2,0,0,4};
static const u8 status_response[]={0x55,0xaa,3,3,0,0,5};
static const u8 ap_request[]={0x55,0xaa,3,5,0,1,1,9};
static const u8 select3[]={0x55,0xaa,0,6,0,5,121,4,0,1,3,0x8b};
static const u8 speed_mode[]={0x55,0xaa,0,6,0,5,102,4,0,1,1,0x76};
static const u8 speed1_2000[]={0x55,0xaa,0,6,0,8,108,2,0,4,0,0,7,0xd0,0x56};
static void wire_seconds(unsigned seconds)
{
    unsigned j;
    while(seconds--) {
        for(j=0;j<4;++j) { tick+=63;tuya_service(); }
        tuya_second();tuya_service();
    }
}
static void measured_values(unsigned change)
{
    telemetry.current_ca=(u16)(120+change);
    telemetry.voltage_dv=(u16)(2200+change);
    telemetry.power_dw=8000+change;
    telemetry.rpm=(u16)(1800+change);
    telemetry.power_percent=(u16)(60+change);
}

static void initialize_module(void)
{
    feed(heartbeat,sizeof(heartbeat));expect(first_response,sizeof(first_response));
    feed(product_query,sizeof(product_query));
    CHECK(sent[3]==1);
    sent[sent_length-1]=0; /* Inspect payload only after wire checksum was checked. */
    CHECK(strstr((char *)sent+6,"\"p\":\"rgpbhqstxhof72bg\"")!=0);
    CHECK(strstr((char *)sent+6,"\"v\":\"")!=0);
    CHECK(strstr((char *)sent+6,"\"m\":0")!=0);
    feed(mode_query,sizeof(mode_query));expect(mode_response,sizeof(mode_response));
    feed(cloud_status,sizeof(cloud_status));expect(status_response,sizeof(status_response));
}
static void golden_wire_tests(void)
{
    u8 bad[sizeof(select3)], joined[sizeof(speed_mode)+sizeof(select3)];
    unsigned i,before;
    fresh();initialize_module();
    CHECK(sends==4 && !reports && !quota_calls);
    feed(heartbeat,sizeof(heartbeat));expect(later_response,sizeof(later_response));
    tuya_pair();expect(ap_request,sizeof(ap_request));
    feed(select3,sizeof(select3));CHECK(settings.selected==3 && application.target==100);
    feed(speed_mode,sizeof(speed_mode));CHECK(settings.mode==MODE_SPEED && !application.target && settings.selected==0);
    feed(speed1_2000,sizeof(speed1_2000));CHECK(settings.preset[1][0]==2000);
    memcpy(bad,select3,sizeof(bad));bad[sizeof(bad)-1]^=1;
    app_select(1);feed(bad,sizeof(bad));CHECK(settings.selected==1);
    bad[2]=3;bad[sizeof(bad)-1]=(u8)(select3[sizeof(bad)-1]+3);
    feed(bad,sizeof(bad));CHECK(settings.selected==1); /* RX version must be00. */
    memcpy(joined,speed_mode,sizeof(speed_mode));memcpy(joined+sizeof(speed_mode),select3,sizeof(select3));
    feed(joined,sizeof(joined));CHECK(settings.selected==3 && settings.mode==MODE_SPEED);
    fresh();
    for(i=0;i<sizeof(select3);++i) { tick+=5;feed(select3+i,1); }
    CHECK(settings.selected==3 && application.target==100);
    /* An MCU-only restart may precede module reinitialization. Downlink control
       is accepted before cmd2, independent of the uplink readiness flag. */
    fresh();feed(cloud_status,sizeof(cloud_status));
    feed(select3,sizeof(select3));CHECK(settings.selected==3 && application.target==100);
    for(i=0;i<3;++i){tick+=63;tuya_service();}
    CHECK(reports==3); /* selector, controller run and analogue permission */
    fresh();initialize_module();quota_ok=0;before=sends;
    feed(select3,sizeof(select3));CHECK(settings.selected==3 && application.target==100);
    tick+=63;tuya_service();CHECK(!reports && sends==before && quota_calls);
    feed(heartbeat,sizeof(heartbeat));expect(later_response,sizeof(later_response));
    CHECK(!reports); /* Exhausted reporting quota must not disable commands/heartbeat. */
}

static void network_resync_tests(void)
{
    static const u8 sleeping[]={0x55,0xaa,0,3,0,1,5,8};
    static const u8 pairing[]={0x55,0xaa,0,3,0,1,6,9};
    static const u8 invalid[]={0x55,0xaa,0,3,0,1,7,10};
    unsigned i;
    /* Officialcmd03 resends current network status after MCU restart. A
       repeatedcmd02 is not a prerequisite for the following DP snapshot. */
    fresh();feed(heartbeat,sizeof(heartbeat));feed(cloud_status,sizeof(cloud_status));
    tick=62;tuya_service();CHECK(!reports);
    tick=63;tuya_service();CHECK(reports==1);
    for(i=0;i<80;++i){tick+=63;tuya_service();}
    CHECK(seen[101] && seen[102] && seen[121] && seen[156] && seen[157] && seen[165]);
    CHECK(reported[101]==0 && reported[102]==MODE_POWER && reported[121]==SELECT_STOP);
    CHECK(reported[156]==INPUT_OFF && reported[157]==0 && reported[165]==STOP_CLOSED);
    fresh();feed(mode_query,sizeof(mode_query));feed(sleeping,sizeof(sleeping));
    tick+=63;tuya_service();CHECK(!reports);
    feed(pairing,sizeof(pairing));tick+=63;tuya_service();CHECK(!reports);
    feed(invalid,sizeof(invalid));tick+=63;tuya_service();CHECK(!reports);
}
static void query_resync_tests(void)
{
    static const u8 query[]={0x55,0xaa,0,8,0,0,7};
    unsigned i,completed;
    /* Officialcmd08 requires a reply even if this MCU missed earlier network
       events. Unknown clock is deliberately omitted, with a finite drain. */
    fresh();application.clock_valid=0;feed(query,sizeof(query));
    tick=62;tuya_service();CHECK(!reports);
    tick=63;tuya_service();CHECK(reports==1);
    tuya_service();CHECK(reports==1); /* Same 250ms pacing applies to queries. */
    for(i=0;i<100;++i){tick+=63;tuya_service();}
    CHECK(reports==67 && !seen[123]);
    CHECK(seen[102]==1 && seen[121]==1 && seen[156]==1 && seen[165]==1);
    completed=reports;
    application.clock_valid=1;
    for(i=0;i<300;++i) {
        telemetry.rpm=(u16)i;telemetry.power_dw=i;application.minute=(u16)i;
        tick+=63;tuya_second();tuya_service();
    }
    CHECK(reports==completed); /* No live offline stream from stale force bits. */
    feed(query,sizeof(query));
    for(i=0;i<100;++i){tick+=63;tuya_service();}
    CHECK(reports==completed+68 && seen[123]==1);
    fresh();quota_ok=0;feed(query,sizeof(query));
    for(i=0;i<100;++i){tick+=63;tuya_service();}
    CHECK(!reports && quota_calls); /* Query never bypasses the daily budget. */
}
static void heartbeat_retry_tests(void)
{
    fresh();send_ok=0;feed(heartbeat,sizeof(heartbeat));expect(first_response,sizeof(first_response));
    send_ok=1;feed(heartbeat,sizeof(heartbeat));expect(first_response,sizeof(first_response));
    feed(heartbeat,sizeof(heartbeat));expect(later_response,sizeof(later_response));
    CHECK(!quota_calls && !reports);
}

static void dp_wire(u8 id,u8 type,u32 value)
{
    u8 b[15]={0x55,0xaa,0,6,0,0,0,0,0,0,0,0,0,0,0};
    unsigned i,n=type==DP_VALUE?4:1,sum=0;
    b[5]=(u8)(n+4);b[6]=id;b[7]=type;b[9]=(u8)n;
    for(i=0;i<n;++i)b[10+i]=(u8)(value>>(8*(n-i-1)));
    for(i=0;i<n+10;++i)sum+=b[i];b[n+10]=(u8)sum;
    feed(b,n+11);
}
static void preferred_state_reply_tests(void)
{
    /* Critical states use separate standard frames; optional fields follow. */
    static const u8 stop_reply[]={0x55,0xaa,3,7,0,5,121,4,0,1,0,0x8c};
    static const u8 changed_mode_reply[]={0x55,0xaa,3,7,0,5,102,4,0,1,1,0x7a};
    static const u8 reset_reply[]={0x55,0xaa,3,4,0,0,6};
    unsigned before,i;
    fresh();initialize_module();app_select(SELECT_AUTO);
    dp_wire(156,DP_ENUM,INPUT_VOLTAGE);tick+=63;tuya_service();expect(stop_reply,sizeof(stop_reply));
    for(i=0;i<3;++i){tick+=63;tuya_service();CHECK(sent[5]==5);}
    CHECK(reports==4 && quota_calls==4 && seen[156]==1 && seen[121]==1 && seen[157]==1);
    CHECK(settings.selected==SELECT_STOP && settings.analog_enabled);
    fresh();initialize_module();app_select(3);
    dp_wire(102,DP_ENUM,MODE_SPEED);tick+=63;tuya_service();expect(changed_mode_reply,sizeof(changed_mode_reply));
    tick+=63;tuya_service();expect(stop_reply,sizeof(stop_reply));
    for(i=0;i<3;++i){tick+=63;tuya_service();CHECK(sent[5]==5);}
    CHECK(reports==5 && quota_calls==5 && !application.target && !application.prime_seconds);
    before=quota_calls;tuya_factory_reset();expect(reset_reply,sizeof(reset_reply));
    CHECK(quota_calls==before); /* Factory reset is not a DP report. */
    fresh();initialize_module();
    /* Remaining credits still deliver the critical Stop/run fields first. */
    app_select(1); /* Both fields must change from the reported running owner. */
    credit_budget=-1;for(before=0;before<80;++before){tick+=63;tuya_service();}
    credit_budget=2;before=sends;dp_wire(156,DP_ENUM,INPUT_VOLTAGE);
    expect(stop_reply,sizeof(stop_reply));CHECK(credit_budget==1);
    tick+=63;tuya_service();CHECK(sent[6]==101 && credit_budget==0);
    tick+=63;tuya_service();CHECK(sends==before+2);
}
static void command_before_network_status_tests(void)
{
    static const u8 live_ids[5]={3,4,5,103,104};
    unsigned i, completed, before[5];
    /* A WBR3 can remain online while the MCU restarts. A valid downlink
       must receive its finite state reply even if cmd03/08 was missed. */
    fresh();app_select(1);telemetry.running=1;
    feed(speed_mode,sizeof(speed_mode));
    CHECK(settings.mode==MODE_SPEED && settings.selected==SELECT_STOP && !application.target);
    tick+=63;tuya_service();
    CHECK(seen[102]==1 && reported[102]==MODE_SPEED);
    for(i=0;i<4;++i){tick+=63;tuya_service();}
    CHECK(seen[121]==1 && reported[121]==SELECT_STOP);
    CHECK(seen[101]==1 && reported[101]==0);
    /* Missing network status must not leave measurements permanently stale.
       A real control opens a finite lease; it does not assert cloud access. */
    for(i=0;i<8;++i){tick+=63;tuya_service();}
    for(i=0;i<5;++i)before[i]=seen[live_ids[i]];
    measured_values(1);wire_seconds(10);
    for(i=0;i<5;++i)CHECK(seen[live_ids[i]]>before[i]);
    CHECK(reported[3]==121 && reported[4]==2201 && reported[5]==8001);
    CHECK(reported[103]==1801 && reported[104]==61);
    wire_seconds(25); /* The 30-second lease has expired. */
    completed=reports;
    measured_values(2);wire_seconds(600);
    CHECK(reports==completed); /* No endless stream while status is unknown. */
}

static void measurement_recovery_tests(void)
{
    /* Published Tuya0x2B examples; independent literal frames. */
    static const u8 request[]={0x55,0xaa,3,0x2b,0,0,0x2d};
    static const u8 cloud_reply[]={0x55,0xaa,0,0x2b,0,1,4,0x2f};
    static const u8 bad_status[]={0x55,0xaa,0,0x2b,0,1,7,0x32};
    static const u8 bad_length[]={0x55,0xaa,0,0x2b,0,0,0x2a};
    static const u8 offline[]={0x55,0xaa,0,3,0,1,2,5};
    static const u8 pairing[]={0x55,0xaa,0,0x2b,0,1,1,0x2c};
    static const u8 live_ids[5]={3,4,5,103,104};
    u8 bad_checksum[sizeof(cloud_reply)];
    unsigned i,before[5],queries,completed;
    fresh();feed(mode_query,sizeof(mode_query));
    wire_seconds(4);CHECK(!command_frames[0x2b] && !reports);
    wire_seconds(1);CHECK(command_frames[0x2b]==1);expect(request,sizeof(request));
    wire_seconds(5);CHECK(command_frames[0x2b]==2);
    wire_seconds(120);CHECK(command_frames[0x2b]==2 && !reports);
    feed(bad_status,sizeof(bad_status));feed(bad_length,sizeof(bad_length));
    memcpy(bad_checksum,cloud_reply,sizeof(cloud_reply));bad_checksum[sizeof(bad_checksum)-1]^=1;
    feed(bad_checksum,sizeof(bad_checksum));wire_seconds(10);CHECK(!reports);
    measured_values(0);queries=command_frames[0x2b];feed(cloud_reply,sizeof(cloud_reply));
    wire_seconds(25);CHECK(command_frames[0x2b]==queries); /* No2B reply ACK. */
    for(i=0;i<5;++i){CHECK(seen[live_ids[i]]);before[i]=seen[live_ids[i]];}
    wire_seconds(305);
    for(i=0;i<5;++i)CHECK(seen[live_ids[i]]>before[i]); /* Unchanged values heal stale cloud cache. */
    CHECK(reported[3]==120 && reported[4]==2200 && reported[5]==8000);
    CHECK(reported[103]==1800 && reported[104]==60);
    CHECK(command_frames[0x2b]==queries);

    fresh();feed(mode_query,sizeof(mode_query));feed(offline,sizeof(offline));
    feed(select3,sizeof(select3));wire_seconds(40);
    for(i=0;i<5;++i)CHECK(!seen[live_ids[i]]);
    CHECK(!command_frames[0x2b]);
    completed=reports;measured_values(2);wire_seconds(600);CHECK(reports==completed);
    fresh();feed(mode_query,sizeof(mode_query));feed(pairing,sizeof(pairing));
    feed(select3,sizeof(select3));wire_seconds(40);
    for(i=0;i<5;++i)CHECK(!seen[live_ids[i]]);
    CHECK(!command_frames[0x2b]);
}

static void failed_uart_backoff_tests(void)
{
    unsigned i,before,credits,heartbeat_before;
    fresh();initialize_module();
    for(i=0;i<80;++i){tick+=63;tuya_service();}
    send_ok=0;feed(select3,sizeof(select3));tick+=63;tuya_service();
    before=reports;credits=quota_calls;CHECK(before>0);
    heartbeat_before=command_frames[0];feed(heartbeat,sizeof(heartbeat));
    CHECK(command_frames[0]==heartbeat_before+1);
    feed(speed_mode,sizeof(speed_mode));CHECK(settings.mode==MODE_SPEED && !application.target);
    wire_seconds(59);CHECK(reports==before && quota_calls==credits);
    send_ok=1;wire_seconds(5);CHECK(reports>before);
    wire_seconds(10);CHECK(reported[102]==MODE_SPEED && reported[121]==SELECT_STOP);
}
static void standalone_mode_status_tests(void)
{
    u8 mode, preset;u32 value;unsigned i,before;
    for(mode=0;mode<2;++mode) for(preset=1;preset<=3;++preset) {
        fresh();initialize_module();settings.mode=mode;app_select(preset);
        telemetry.running=1;telemetry.rpm=2345;
        CHECK(dp_get(101,&value) && value==1);
        /* Initial snapshot is still outstanding; command reply takes
           precedence over its remaining telemetry and catalogue. */
        dp_wire(102,DP_ENUM,!mode);
        CHECK(settings.mode==!mode && !application.motor_requested && !application.target);
        CHECK(dp_get(101,&value) && value==0);
        CHECK(telemetry.running==1 && telemetry.rpm==2345); /* Measured values retained. */
        tick+=63;tuya_service();
        CHECK(reports==1 && sent[5]==5 && sent[6]==102 && reported[102]==!mode);
        tick+=63;tuya_service();CHECK(reports==2 && sent[5]==5 && sent[6]==121 && reported[121]==0);
        tick+=63;tuya_service();CHECK(reports==3 && sent[5]==5 && sent[6]==101);
        CHECK(seen[101]==1 && reported[101]==0);
        for(i=0;i<90;++i){tick+=63;tuya_service();}
        CHECK(reported[101]==0 && reported[102]==!mode && reported[121]==0);
        CHECK(reported[105]==0 && reported[106]==0 && reported[107]==0);
        CHECK(reported[113]==0 && reported[114]==0 && reported[115]==0);
    }
    fresh();initialize_module();app_select(1);telemetry.running=1;telemetry.rpm=2200;
    dp_wire(102,DP_ENUM,MODE_SPEED);send_ok=0;tick+=63;tuya_service();
    before=reports;send_ok=1;tuya_service();CHECK(reports==before);
    wire_seconds(59);CHECK(reports==before);
    wire_seconds(5);CHECK(reports>before);
    CHECK(reported[102]==MODE_SPEED && reported[101]==0 && reported[121]==0);
}
static void command_wake_tests(void)
{
    static const u8 query[]={0x55,0xaa,0,8,0,0,7};
    u8 invalid[sizeof(speed_mode)];
    fresh();CHECK(!application.ui_wake_request);
    feed(heartbeat,sizeof(heartbeat));feed(cloud_status,sizeof(cloud_status));feed(query,sizeof(query));
    CHECK(!application.ui_wake_request);
    feed(select3,sizeof(select3));CHECK(application.ui_wake_request);
    application.ui_wake_request=0;feed(speed_mode,sizeof(speed_mode));CHECK(application.ui_wake_request);
    application.ui_wake_request=0;
    memcpy(invalid,speed_mode,sizeof(invalid));invalid[sizeof(invalid)-1]^=1;
    feed(invalid,sizeof(invalid));CHECK(!application.ui_wake_request);
    dp_wire(102,DP_ENUM,2);CHECK(!application.ui_wake_request);
    dp_wire(102,DP_ENUM,MODE_SPEED);CHECK(application.ui_wake_request); /* Valid repeated control is activity. */
}
static u32 field(u8 id)
{
    unsigned i;
    if(id==102)return settings.mode;
    if(id>=105 && id<=107)return settings.selected==id-104;
    if(id>=108 && id<=110)return settings.preset[1][id-108];
    if(id==111)return settings.prime_minutes[1];
    if(id==112)return settings.prime_target[1];
    if(id>=113 && id<=115)return settings.selected==id-112;
    if(id>=116 && id<=118)return settings.preset[0][id-116];
    if(id==119)return settings.prime_minutes[0];
    if(id==120)return settings.prime_target[0];
    if(id==121 || id==122)return settings.selected;
    if(id==123)return application.minute;
    if(id>=124 && id<=126)return settings.schedule[1][id-124].target;
    if(id>=127 && id<=132){i=(id-127)/2;return (id&1)?settings.schedule[1][i].start:settings.schedule[1][i].end;}
    if(id>=133 && id<=135)return settings.schedule[0][id-133].target;
    if(id>=136 && id<=141){i=(id-136)/2;return (id&1)?settings.schedule[0][i].end:settings.schedule[0][i].start;}
    if(id==156)return settings.input;
    if(id==157)return settings.analog_enabled;
    if(id>=159 && id<=161)return settings.schedule[1][id-159].enabled;
    if(id>=162 && id<=164)return settings.schedule[0][id-162].enabled;
    if(id==165)return settings.stop_contact;
    CHECK(0);return 0;
}
static void reject(u8 id,u8 type,u32 value)
{
    Settings saved=settings;
    Telemetry measured=telemetry;
    Application app=application;
    dp_wire(id,type,value);
    CHECK(!memcmp(&settings,&saved,sizeof(saved)));
    CHECK(!memcmp(&telemetry,&measured,sizeof(measured)));
    CHECK(!memcmp(&application,&app,sizeof(app)));
}
static void schema_tests(void)
{
    unsigned i;
    u32 v,readback;
    for(i=0;i<SCHEMA_COUNT;++i) {
        const struct Schema *s=&schema[i];
        fresh();CHECK(dp_type(s->id)==s->type);
        if(s->writable && s->id!=122) { /* Workbook DP122 has no preferred-image write handler. */
            ++schema_writable;
            if(s->id==157) settings.input=INPUT_VOLTAGE;
            if(s->type==DP_ENUM || s->type==DP_BOOL) {
                for(v=s->minimum;v<=s->maximum;++v) {
                    dp_wire(s->id,s->type,v);CHECK(field(s->id)==v);
                    CHECK(dp_get(s->id,&readback) && readback==v);
                }
            } else {
                dp_wire(s->id,s->type,s->minimum);CHECK(field(s->id)==s->minimum);
                dp_wire(s->id,s->type,s->maximum);CHECK(field(s->id)==s->maximum);
                CHECK(dp_get(s->id,&readback) && readback==s->maximum);
                reject(s->id,s->type,0xffff0000UL+s->minimum); /* No truncation. */
            }
            reject(s->id,s->type,s->maximum+1);
            if(s->minimum)reject(s->id,s->type,s->minimum-1);
            reject(s->id,s->type==DP_BOOL?DP_ENUM:DP_BOOL,1);
        } else {
            ++schema_readonly;reject(s->id,s->type,1);
        }
    }
}
int main(int argc,char **argv)
{
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(argc>1) {
        if(!strcmp(argv[1],"network"))network_resync_tests();
        else if(!strcmp(argv[1],"query"))query_resync_tests();
        else if(!strcmp(argv[1],"heartbeat"))heartbeat_retry_tests();
        else if(!strcmp(argv[1],"early_command"))command_before_network_status_tests();
        else if(!strcmp(argv[1],"mode_status"))standalone_mode_status_tests();
        else if(!strcmp(argv[1],"wake"))command_wake_tests();
        else if(!strcmp(argv[1],"isolated_reply"))preferred_state_reply_tests();
        else if(!strcmp(argv[1],"recovery")){measurement_recovery_tests();command_before_network_status_tests();failed_uart_backoff_tests();}
        else CHECK(0);
    } else {
        golden_wire_tests();schema_tests();preferred_state_reply_tests();network_resync_tests();
        query_resync_tests();heartbeat_retry_tests();
        command_before_network_status_tests();
        standalone_mode_status_tests();command_wake_tests();measurement_recovery_tests();failed_uart_backoff_tests();
    }
    printf("PASS: %u assertions; %u writable DPs (all enum indices, min/max, wrong type and out-of-range), %u read-only DPs\n",assertions,schema_writable,schema_readonly);
    return 0;
}
