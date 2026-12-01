#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "../include/eu3.h"
#include "../include/reporting.h"

/* Execute the real infinite main loop, stopping only at its idle boundary.
 * Ideal UART shift/data registers hold two TX bytes. Incoming bytes continue
 * arriving during every blocking write; rings have the actual usable sizes.
 * Time is microseconds. CPU instruction execution, ISR latency, analogue
 * electronics and electrical key mapping are outside this test's scope.
 */
#define main firmware_entry
#include "../main.c"
#undef main

typedef struct { unsigned long at; u8 channel, byte; } Event;
typedef struct { u8 bytes[128]; unsigned head, tail, size, overflows, highwater; } Ring;
static Event events[20000];
static unsigned event_count, checks;
static Ring rings[2];
static unsigned long now_us, deadline_us, tx_end[2], uart_bytes[2], motor_frames;
static unsigned long eeprom_writes, eeprom_write_time, i2c_time, loop_entries;
static unsigned long eeprom_fail_until, failed_writes, dp_while_failed, dp_after_recovery;
static unsigned long first_recovered_dp;
static unsigned long key_on, key_off, setup_at, auto_at, settings_at, motor_at, echo_at;
static unsigned long command_complete;
static unsigned long initial_command_complete, initial_run_at, initial_motor_at;
static unsigned long mode_reply_at, selection_reply_at;
static u8 eeprom[512], rtc_mem[64], last_segments[4], last_leds, held_keys;
static u8 wanted_mode, wanted_selection, quota_exhausted, command_case;
static u8 mode_stop_case, initial_mode, stale_running_at_stop;
static u8 mode_reply_order;
static u8 analog_case, analog_source;
static u16 analog_adc;
static u16 voltage_adc, current_adc;
static unsigned adc_calls[2];
static u8 channel_case, channel_phase_mask, channel_wire_mask;
static u8 contact_boot_case, contact_kind, contact_preset, contact_stopped;
static unsigned long contact_run_at, contact_motor_at;
static unsigned long analog_source_complete, analog_stop_complete, analog_enable_complete;
static unsigned long analog_initial_display, analog_stop_display, analog_enable_display;
static u16 wanted_target, wanted_wire_target;
static unsigned long last_wire_target;
static const char *scenario;
static jmp_buf stop;
#define CHECK(condition) do { ++checks; if(!(condition)) { \
    fprintf(stderr,"FAIL [%s] at %lu us, line %d: %s\n",scenario,now_us,__LINE__,#condition); exit(1); \
} } while(0)

static void queue_event(unsigned long at,u8 channel,u8 byte)
{
    unsigned i=event_count++, parent;
    Event e;
    CHECK(event_count<=sizeof(events)/sizeof(events[0]));
    e.at=at; e.channel=channel; e.byte=byte;
    while(i) {
        parent=(i-1)/2;
        if(events[parent].at<=at) break;
        events[i]=events[parent]; i=parent;
    }
    events[i]=e;
}
static Event pop_event(void)
{
    Event first=events[0], last=events[--event_count];
    unsigned i=0, child;
    while(2*i+1<event_count) {
        child=2*i+1;
        if(child+1<event_count && events[child+1].at<events[child].at) ++child;
        if(last.at<=events[child].at) break;
        events[i]=events[child]; i=child;
    }
    if(event_count) events[i]=last;
    return first;
}
static void advance(unsigned long duration)
{
    unsigned long end=now_us+duration;
    while(event_count && events[0].at<=end) {
        Event e=pop_event();
        Ring *r=&rings[e.channel-1];
        unsigned next=(r->head+1)%r->size, count;
        if(next==r->tail) ++r->overflows;
        else { r->bytes[r->head]=e.byte; r->head=next; }
        count=(r->head+r->size-r->tail)%r->size;
        if(count>r->highwater) r->highwater=count;
    }
    now_us=end;
}
static void wire_bytes(u8 channel,unsigned long start,const u8 *p,unsigned length)
{
    unsigned i;
    unsigned long char_us=channel==1 ? 4160UL:1040UL;
    for(i=0;i<length;++i) queue_event(start+(i+1)*char_us,channel,p[i]);
}
static unsigned long module_frame(unsigned long start,u8 command,const u8 *payload,u8 length)
{
    u8 bytes[110], sum=0;
    unsigned i;
    CHECK(length<=96);
    bytes[0]=0x55; bytes[1]=0xaa; bytes[2]=0; bytes[3]=command;
    bytes[4]=0; bytes[5]=length;
    for(i=0;i<length;++i) bytes[6+i]=payload[i];
    for(i=0;i<length+6;++i) sum+=bytes[i];
    bytes[length+6]=sum; wire_bytes(2,start,bytes,length+7);
    return start+(length+7)*1040UL;
}
static u8 tuple(u8 *p,u8 id,u8 type,u32 value)
{
    p[0]=id; p[1]=type; p[2]=0;
    if(type==DP_VALUE) {
        p[3]=4; p[4]=(u8)(value>>24); p[5]=(u8)(value>>16);
        p[6]=(u8)(value>>8); p[7]=(u8)value; return 8;
    }
    p[3]=1; p[4]=(u8)value; return 5;
}
static void connect_module(void)
{
    u8 state=4;
    module_frame(200000,0,0,0);
    module_frame(450000,1,0,0);
    module_frame(700000,2,0,0);
    module_frame(950000,3,&state,1);
}
static u8 channel_phase(void)
{
    if(now_us>=2500000 && now_us<3000000) return 1;
    if(now_us>=13000000 && now_us<16000000) return 2;
    if(now_us>=23000000 && now_us<25000000) return 3;
    if(now_us>=25800000 && now_us<27000000) return 4;
    if(now_us>=28000000) return 5;
    return 0;
}
static u8 channel_target_ok(u16 target,u8 phase)
{
    if(phase==1 || phase==4) return target==0;
    if(phase==2) return wanted_mode ? (target==1400 || target==1450):(target>=49 && target<=51);
    return target==(wanted_mode?2850:100);
}
static void observe(void)
{
    u8 phase;
    if(settings.selected==SELECT_AUTO && !auto_at) auto_at=now_us;
    if(mode_stop_case && now_us>=initial_command_complete && now_us<command_complete &&
       settings.mode==initial_mode && settings.selected==2 && application.motor_requested &&
       application.target==settings.preset[initial_mode][1] && !initial_run_at) initial_run_at=now_us;
    if(command_case && now_us>=command_complete && settings.mode==wanted_mode &&
       settings.selected==wanted_selection && application.target==wanted_target && !settings_at) {
        if(mode_stop_case) {
            if(!application.motor_requested && !application.prime_seconds) {
                settings_at=now_us;stale_running_at_stop=telemetry.running;
            }
        } else if(wanted_selection>=1 && wanted_selection<=3 &&
                  settings.preset[wanted_mode][wanted_selection-1]==wanted_target) settings_at=now_us;
    }
    if(channel_case && (phase=channel_phase())!=0) {
        CHECK(settings.mode==wanted_mode && settings.input==analog_source);
        CHECK(channel_target_ok(application.target,phase));
        CHECK(application.motor_requested==(phase!=1 && phase!=4));
        CHECK(settings.analog_enabled==(phase!=4));
        CHECK(!application.prime_seconds);
        if(phase==2) {
            if(analog_source==INPUT_CURRENT)
                CHECK(application.analog_ua>=11900 && application.analog_ua<=12100);
            else CHECK(application.analog_mv>=4900 && application.analog_mv<=5100);
        }
        channel_phase_mask|=(u8)(1<<(phase-1));
    }
    if(contact_boot_case && telemetry.online && now_us>=1000000) {
        if(contact_stopped && now_us<3000000) {
            CHECK(!application.motor_requested && !application.target);
        } else if(application.motor_requested && settings.selected==contact_preset &&
                  application.target==settings.preset[wanted_mode][contact_preset-1] &&
                  !contact_run_at) contact_run_at=now_us;
    }
}

void board_init(void) { }
u16 board_ticks(void) { return (u16)(now_us/4000UL); }
void board_idle(void)
{
    observe();
    if(now_us>=deadline_us) longjmp(stop,1);
    ++loop_entries; advance(100);
}
u8 board_keys(void)
{
    advance(100); /* Matrix settling and bounded sampling. */
    return now_us>=key_on && now_us<key_off ? held_keys:0;
}
u8 board_contacts(void)
{
    u8 stopped,closed;
    advance(10);
    if(!contact_boot_case) return 0;
    stopped=contact_stopped && now_us<3000000;
    closed=(contact_kind==STOP_OPEN) ? !stopped:stopped;
    return (u8)(closed|(1<<contact_preset));
}
u16 board_adc(u8 channel)
{
    u16 selected;
    CHECK(channel==12 || channel==13);
    ++adc_calls[channel-12]; advance(100);
    if(channel_case && channel==(analog_source==INPUT_CURRENT?12:13)) {
        if(now_us<3000000) selected=0;
        else if(now_us<16000000) selected=analog_source==INPUT_CURRENT?2401:2046;
        else selected=analog_source==INPUT_CURRENT?3958:4093;
        return selected;
    }
    return channel==12?current_adc:voltage_adc;
}
u8 board_rx(u8 channel,u8 *byte)
{
    Ring *r=&rings[channel-1];
    if(r->overflows) { r->tail=r->head; return 0; }
    if(r->tail==r->head) return 0;
    *byte=r->bytes[r->tail]; r->tail=(r->tail+1)%r->size; return 1;
}
u8 board_send(u8 channel,const u8 *p,u8 length)
{
    unsigned i;
    unsigned long char_us=channel==1 ? 4160UL:1040UL;
    unsigned long start=now_us>tx_end[channel-1] ? now_us:tx_end[channel-1];
    unsigned long finish=start+length*char_us;
    CHECK(channel==1 || channel==2); CHECK(length>=7 && length<=80);
    tx_end[channel-1]=finish; uart_bytes[channel-1]+=length;
    if(channel==1) {
        u8 reply[8]; u16 sum=0, raw=(u16)p[4]|((u16)p[5]<<8), check;
        CHECK(length==8);
        for(i=0;i<8;i+=2) sum+=(u16)p[i]|((u16)p[i+1]<<8);
        CHECK(!sum);
        ++motor_frames; last_wire_target=raw;
        if(channel_case && channel_phase()) {
            u8 phase=channel_phase();
            u16 target=application.target;
            CHECK(p[1]==(wanted_mode?3:7));
            CHECK(channel_target_ok(target,phase));
            CHECK(raw==(u16)((u32)target*16383UL/(wanted_mode?3500UL:100UL)));
            channel_wire_mask|=(u8)(1<<(phase-1));
        }
        if(contact_boot_case && now_us>=1000000) {
            if(contact_stopped && now_us<3000000) CHECK(raw==0);
            else if(p[1]==(wanted_mode?3:7) && raw==wanted_wire_target && !contact_motor_at)
                contact_motor_at=finish;
        }
        if(mode_stop_case && now_us>=initial_command_complete && now_us<command_complete &&
           p[1]==(initial_mode ? 3:7) && raw && !initial_motor_at) initial_motor_at=finish;
        if(command_case && now_us>=command_complete && p[1]==(wanted_mode ? 3:7) &&
           raw==wanted_wire_target && !motor_at) motor_at=finish;
        reply[0]=1; reply[1]=0x83; reply[2]=4;
        reply[3]=(motor_frames&1) ? 2:0;
        if(reply[3]==2) raw=1400;
        reply[4]=(u8)raw; reply[5]=(u8)(raw>>8);
        check=(u16)(0-((u16)reply[0]|((u16)reply[1]<<8))-
                      ((u16)reply[2]|((u16)reply[3]<<8))-raw);
        reply[6]=(u8)check; reply[7]=(u8)(check>>8);
        /* A separately powered driver can finish boot after the control
           board's contact debounce. Keep the held inputs stable across that
           readiness transition rather than fabricating a contact edge. */
        if(!contact_boot_case || finish>=750000)
            wire_bytes(1,finish+2000,reply,8);
    } else {
        u8 sum=0;
        CHECK(p[0]==0x55 && p[1]==0xaa && p[2]==3);
        CHECK((unsigned)p[5]+7==length);
        for(i=0;i<length-1;++i) sum+=p[i]; CHECK(sum==p[length-1]);
        if(p[3]==7 || p[3]==0x22) {
            if(now_us<eeprom_fail_until) ++dp_while_failed;
            else { ++dp_after_recovery; if(!first_recovered_dp) first_recovered_dp=finish; }
        }
        if(command_case && now_us>=command_complete && p[3]==7) {
            for(i=6;i+4<length;i+=4+p[i+3]) {
                CHECK(!p[i+2] && i+4+p[i+3]<length);
                if(mode_stop_case && !echo_at && (p[i]==102 || p[i]==121 || p[i]==101)) {
                    /* Compatibility path: independently valid single-DP
                       frames, in mode -> stopped selector -> runfalse order. */
                    CHECK(length==12 && p[5]==5 && p[i+3]==1);
                    if(mode_reply_order==0) {
                        CHECK(p[i]==102 && p[i+1]==DP_ENUM && p[i+4]==wanted_mode);
                        mode_reply_at=finish;
                    } else if(mode_reply_order==1) {
                        CHECK(p[i]==121 && p[i+1]==DP_ENUM && p[i+4]==SELECT_STOP);
                        selection_reply_at=finish;
                    } else {
                        CHECK(mode_reply_order==2 && p[i]==101 && p[i+1]==DP_BOOL && !p[i+4]);
                        echo_at=finish;
                    }
                    ++mode_reply_order;
                }
                if(p[i]==121 && p[i+1]==DP_ENUM && p[i+3]==1 &&
                   p[i+4]==wanted_selection && !mode_stop_case && !echo_at) echo_at=finish;
            }
        }
    }
    /* Both shift register and data register can retain an unsent byte.
       Subsequent sends share tx_end and cannot overrun that wire occupancy. */
    if(finish>now_us+2*char_us) advance(finish-now_us-2*char_us);
    return 1;
}
void board_display(const u8 *p,u8 leds)
{
    static const u8 digits[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    u8 expected[4],same=1,i;
    u16 value=application.target;
    memcpy(last_segments,p,4); last_leds=leds;
    if(p[0]==0 && p[1]==0x73 && p[2]==0x50 && p[3]==0x10 && !setup_at) setup_at=now_us; /* Pri */
    observe();
    if(analog_case && settings.mode==wanted_mode && settings.input==analog_source) {
        for(i=4;i>0;--i) { expected[i-1]=digits[value%10];value/=10; }
        for(i=0;i<3 && expected[i]==digits[0];++i) expected[i]=0;
        for(i=0;i<4;++i) if(p[i]!=expected[i]) same=0;
        if(settings.analog_enabled && application.motor_requested==(analog_adc!=0) && same) {
            if(now_us>=analog_source_complete && now_us<analog_stop_complete && !analog_initial_display)
                analog_initial_display=now_us;
            if(now_us>=analog_enable_complete && !analog_enable_display) analog_enable_display=now_us;
        }
        if(now_us>=analog_stop_complete && now_us<analog_enable_complete &&
           !settings.analog_enabled && !application.motor_requested && !application.target &&
           p[0]==0 && p[1]==0x3f && p[2]==0x71 && p[3]==0x71 && !analog_stop_display)
            analog_stop_display=now_us;
    }
}
u8 board_eeprom_read(u16 address)
{
    CHECK(address<512); advance(10); return eeprom[address];
}
u8 board_eeprom_write(u16 address,u8 value)
{
    CHECK(address<512);
    if(now_us<eeprom_fail_until) { ++failed_writes; advance(5000); return 0; }
    if(eeprom[address]!=value) {
        ++eeprom_writes; eeprom_write_time+=5000; advance(5000); eeprom[address]=value;
    }
    return 1;
}
u8 board_i2c_read(u8 reg,u8 *p,u8 length)
{
    unsigned long delay=(length+3)*900UL+200;
    CHECK(reg+length<=64); i2c_time+=delay; advance(delay); memcpy(p,rtc_mem+reg,length); return 1;
}
u8 board_i2c_write(u8 reg,const u8 *p,u8 length)
{
    unsigned long delay=(length+2)*900UL+200;
    CHECK(reg+length<=64); i2c_time+=delay; advance(delay); memcpy(rtc_mem+reg,p,length); return 1;
}

static void reset_simulation(void)
{
    memset(eeprom,255,sizeof(eeprom)); memset(rtc_mem,0,sizeof(rtc_mem));
    rtc_mem[0x13]=1; rtc_mem[0x14]=0x23; rtc_mem[0x15]=0x11; rtc_mem[0x16]=0x26;
    rings[0].size=32; rings[1].size=128;
    key_on=key_off=0xffffffffUL;
}
static void exhaust_quota(void)
{
    unsigned took=0;
    rtc_init(); app_init(); storage_load();
    while(quota_take()) { CHECK(++took<=REPORT_LIMIT); }
    CHECK(took==REPORT_LIMIT);
    now_us=eeprom_writes=eeprom_write_time=i2c_time=0;
    quota_exhausted=1;
}
static void schedule_command(u8 mode,u8 selection)
{
    static const u16 power[3]={43,67,91}, speed[3]={1250,2050,2750};
    u8 p[50], length=0;
    wanted_mode=mode; wanted_selection=selection;
    wanted_target=mode ? speed[selection-1]:power[selection-1];
    wanted_wire_target=(u16)((u32)wanted_target*16383UL/(mode ? 3500UL:100UL));
    length+=tuple(p+length,156,DP_ENUM,INPUT_OFF);
    length+=tuple(p+length,102,DP_ENUM,mode);
    length+=tuple(p+length,mode ? 111:119,DP_ENUM,0);
    length+=tuple(p+length,(mode ? 108:116)+selection-1,DP_VALUE,wanted_target);
    length+=tuple(p+length,121,DP_ENUM,selection);
    command_complete=module_frame(2000000,6,p,length);
    command_case=1;
}
static void schedule_mode_stop(u8 mode)
{
    u8 p[24],length=0;
    mode_stop_case=1;initial_mode=1-mode;
    wanted_mode=mode;wanted_selection=SELECT_STOP;
    wanted_target=wanted_wire_target=0;
    /* Establish a real manual run with an earlier app command. The later
       mode command contains only DP102, not a compensating Stop command. */
    length+=tuple(p+length,156,DP_ENUM,INPUT_OFF);
    length+=tuple(p+length,102,DP_ENUM,initial_mode);
    length+=tuple(p+length,initial_mode ? 111:119,DP_ENUM,0);
    length+=tuple(p+length,121,DP_ENUM,2);
    initial_command_complete=module_frame(1500000,6,p,length);
    length=tuple(p,102,DP_ENUM,mode);
    CHECK(length==5);
    command_complete=module_frame(3000000,6,p,length);
    command_case=1;
}
static void schedule_analog_display(u8 mode,u8 source,u16 raw)
{
    u8 p[24],length=0;
    analog_case=1;wanted_mode=mode;analog_source=source;analog_adc=raw;
    /* Deliberately excite only the selected input. The inactive channel
       is independent, so swapped main-loop/filter routing cannot pass. */
    voltage_adc=source==INPUT_VOLTAGE?raw:0;
    current_adc=source==INPUT_CURRENT?raw:0;
    length+=tuple(p+length,102,DP_ENUM,mode);
    length+=tuple(p+length,mode ? 111:119,DP_ENUM,0);
    length+=tuple(p+length,156,DP_ENUM,source);
    /* Ordinary display latency is checked after the requested boot overlay.
       Separate command cases still exercise motor/UART activity at2seconds. */
    analog_source_complete=module_frame(3000000,6,p,length);
    length=tuple(p,121,DP_ENUM,SELECT_STOP);
    analog_stop_complete=module_frame(5000000,6,p,length);
    length=tuple(p,157,DP_BOOL,1);
    analog_enable_complete=module_frame(7000000,6,p,length);
}
static void seed_input_settings(u8 mode,u8 source,u8 stop_kind)
{
    unsigned i;
    /* Prepare a valid persisted setup with the production storage format.
       This setup is outside the timed boot; no persistence timing claim. */
    rtc_init();app_init();storage_load();
    settings.mode=mode;settings.input=source;settings.stop_contact=stop_kind;
    settings.selected=SELECT_STOP;settings.analog_enabled=1;
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    application.settings_dirty=1;
    for(i=0;i<340;++i) storage_service();
    CHECK(!application.settings_dirty);
    now_us=eeprom_writes=eeprom_write_time=i2c_time=0;
}
static void schedule_channel_steps(u8 mode,u8 source,u16 inactive)
{
    u8 p[8],length;
    channel_case=1;wanted_mode=mode;analog_source=source;
    voltage_adc=source==INPUT_VOLTAGE?0:inactive;
    current_adc=source==INPUT_CURRENT?0:inactive;
    seed_input_settings(mode,source,STOP_DISABLED);
    length=tuple(p,121,DP_ENUM,SELECT_STOP);module_frame(25000000,6,p,length);
    length=tuple(p,157,DP_BOOL,1);module_frame(27000000,6,p,length);
}
static void schedule_contact_boot(u8 kind,u8 mode,u8 preset,u8 initially_stopped)
{
    contact_boot_case=1;contact_kind=kind;contact_preset=preset;contact_stopped=initially_stopped;
    wanted_mode=mode;
    seed_input_settings(mode,INPUT_DIO,kind);
    wanted_wire_target=(u16)((u32)settings.preset[mode][preset-1]*16383UL/(mode?3500UL:100UL));
}
int main(int argc,char **argv)
{
    unsigned long t, duration;
    CHECK(argc>=2); scenario=argv[1]; reset_simulation();
    CHECK(sizeof(u8)==1 && sizeof(u16)==2 && sizeof(u32)==4);
    if(!strcmp(scenario,"quota")) exhaust_quota();
    if(!strcmp(scenario,"eeprom_recovery")) eeprom_fail_until=3500000;
    if(!strcmp(scenario,"set_load")) {
        held_keys=1<<KEY_SET; key_on=4800000; key_off=9000000; deadline_us=10000000;
        /* Repeated legitimate product-info queries stress simultaneous wire
           traffic while the initial snapshot and settings write are active. */
        for(t=3000000;t<9000000;t+=100000) module_frame(t,1,0,0);
    } else if(!strcmp(scenario,"set_short")) {
        held_keys=1<<KEY_SET; key_on=3000000; key_off=3500000; deadline_us=6000000;
        for(t=2700000;t<4500000;t+=100000) module_frame(t,1,0,0);
    } else if(!strcmp(scenario,"set_boot_held")) {
        /* Boot consumes a key held through the branding and its release;
           that same press must not enter setup or select Auto. */
        held_keys=1<<KEY_SET; key_on=500000; key_off=4000000; deadline_us=6000000;
        for(t=1200000;t<4500000;t+=100000) module_frame(t,1,0,0);
    } else if(!strcmp(scenario,"analog_channels")) {
        CHECK(argc==5);CHECK(atoi(argv[2])>=0 && atoi(argv[2])<=1);
        CHECK(atoi(argv[3])==2 || atoi(argv[3])==3);
        CHECK(atoi(argv[4])==0 || atoi(argv[4])==4095);
        schedule_channel_steps((u8)atoi(argv[2]),(u8)atoi(argv[3]),(u16)atoi(argv[4]));
        deadline_us=30000000;
    } else if(!strcmp(scenario,"contact_boot")) {
        CHECK(argc==6);CHECK(atoi(argv[2])>=0 && atoi(argv[2])<=1);
        CHECK(atoi(argv[3])>=0 && atoi(argv[3])<=1);
        CHECK(atoi(argv[4])>=1 && atoi(argv[4])<=3);
        CHECK(atoi(argv[5])>=0 && atoi(argv[5])<=1);
        schedule_contact_boot((u8)atoi(argv[2]),(u8)atoi(argv[3]),(u8)atoi(argv[4]),(u8)atoi(argv[5]));
        deadline_us=6000000;
    } else if(!strcmp(scenario,"analog_display")) {
        CHECK(argc==5);CHECK(atoi(argv[2])>=0 && atoi(argv[2])<=1);
        CHECK(atoi(argv[3])==2 || atoi(argv[3])==3);
        CHECK(atoi(argv[4])==0 || atoi(argv[4])==2000);
        schedule_analog_display((u8)atoi(argv[2]),(u8)atoi(argv[3]),(u16)atoi(argv[4]));
        deadline_us=9000000;
    } else if(!strcmp(scenario,"mode_stop") || !strcmp(scenario,"mode_stop_no_handshake")) {
        CHECK(argc==3);CHECK(atoi(argv[2])>=0 && atoi(argv[2])<=1);
        schedule_mode_stop((u8)atoi(argv[2]));deadline_us=6000000;
    } else {
        CHECK(argc==4); CHECK(atoi(argv[2])<=1 && atoi(argv[3])>=1 && atoi(argv[3])<=3);
        schedule_command((u8)atoi(argv[2]),(u8)atoi(argv[3])); deadline_us=6000000;
        if(eeprom_fail_until) deadline_us=20000000;
    }
    /* Add startup UART traffic only after any out-of-time EEPROM seeding. */
    if(strcmp(scenario,"mode_stop_no_handshake")) connect_module();
    if(!setjmp(stop)) firmware_entry();
    CHECK(!rings[0].overflows && !rings[1].overflows);
    CHECK(telemetry.online && telemetry.fault!=14);
    if(channel_case) {
        CHECK(channel_phase_mask==31 && channel_wire_mask==31);
        CHECK(adc_calls[0]>100 && adc_calls[1]>100);
        CHECK(settings.analog_enabled && settings.selected==SELECT_STOP);
        CHECK(application.target==(wanted_mode?2850:100));
    } else if(contact_boot_case) {
        CHECK(contact_run_at && contact_motor_at);
        CHECK(contact_run_at<=(contact_stopped?4000000UL:1500000UL));
        CHECK(contact_motor_at<=(contact_stopped?4300000UL:1800000UL));
        CHECK(settings.selected==contact_preset && application.motor_requested);
        CHECK(!application.external_stop && !application.prime_seconds);
        CHECK(last_wire_target==wanted_wire_target);
    } else if(analog_case) {
        CHECK(analog_initial_display && analog_stop_display && analog_enable_display);
        CHECK(analog_initial_display-analog_source_complete<=400000);
        CHECK(analog_stop_display-analog_stop_complete<=400000);
        CHECK(analog_enable_display-analog_enable_complete<=400000);
        CHECK(settings.analog_enabled && settings.selected==SELECT_STOP);
        CHECK(application.motor_requested==(analog_adc!=0) && !application.prime_seconds);
    } else if(command_case) {
        CHECK(settings_at && motor_at);
        CHECK(settings_at-command_complete<=500000);
        CHECK(motor_at-command_complete<=800000);
        CHECK(settings.mode==wanted_mode && settings.selected==wanted_selection && application.target==wanted_target);
        CHECK(last_wire_target==wanted_wire_target);
        if(mode_stop_case) {
            CHECK(initial_run_at && initial_motor_at);
            CHECK(initial_run_at<command_complete && initial_motor_at<command_complete);
            CHECK(stale_running_at_stop);
            CHECK(!application.motor_requested && !application.prime_seconds);
            CHECK(mode_reply_order==3 && mode_reply_at<selection_reply_at && selection_reply_at<echo_at);
            CHECK(echo_at-command_complete<=1200000);
        }
        if(eeprom_fail_until) {
            CHECK(failed_writes && !dp_while_failed && dp_after_recovery);
            CHECK(first_recovered_dp>=eeprom_fail_until && first_recovered_dp-eeprom_fail_until<=200000);
            /* A resumed snapshot contains54 numeric DPs, individually spaced
               at least252ms. Its selected-value report must eventually arrive. */
            CHECK(echo_at>=eeprom_fail_until && echo_at-eeprom_fail_until<=14000000);
        } else if(!quota_exhausted) {
            CHECK(echo_at && echo_at-command_complete<=(mode_stop_case ? 1200000:800000));
        }
        else CHECK(!quota_take());
    } else if(!strcmp(scenario,"set_boot_held")) {
        CHECK(!setup_at && !application.factory_request && !auto_at);
        CHECK(settings.selected!=SELECT_AUTO);
    } else if(!strcmp(scenario,"set_load")) {
        CHECK(setup_at>=key_on);
        duration=setup_at-key_on; CHECK(duration>=3000000 && duration<=3250000);
        CHECK(!application.factory_request && !auto_at);
        CHECK(eeprom_writes>20 && uart_bytes[1]>1000);
    } else {
        CHECK(!setup_at && !application.factory_request);
        CHECK(auto_at>=key_off && auto_at-key_off<=250000);
        CHECK(settings.selected==SELECT_AUTO);
    }
    printf("{\"scenario\":\"%s\",\"checks\":%u,\"elapsed_us\":%lu,\"setup_after_press_us\":%lu,"
           "\"settings_latency_us\":%lu,\"motor_latency_us\":%lu,\"echo_latency_us\":%lu,"
           "\"rx_highwater\":[%u,%u],\"rx_overflows\":[%u,%u],\"uart_tx_bytes\":[%lu,%lu],"
           "\"eeprom_writes\":%lu,\"eeprom_failed_writes\":%lu,\"dp_while_eeprom_failed\":%lu,"
           "\"dp_after_eeprom_recovery\":%lu,\"first_recovered_dp_latency_us\":%lu,"
           "\"mode_stop_case\":%u,\"initial_run_at_us\":%lu,\"initial_motor_at_us\":%lu,"
           "\"stale_running_at_stop\":%u,\"ordered_status_reply_count\":%u,"
           "\"mode_reply_latency_us\":%lu,\"selector_reply_latency_us\":%lu,"
           "\"analog_case\":%u,\"analog_source\":%u,\"analog_adc\":%u,"
           "\"analog_initial_display_latency_us\":%lu,\"analog_stop_display_latency_us\":%lu,"
           "\"analog_enable_display_latency_us\":%lu,"
           "\"channel_case\":%u,\"channel_state_phases\":%u,\"channel_wire_phases\":%u,"
           "\"adc_calls\":[%u,%u],\"contact_boot_case\":%u,\"contact_run_at_us\":%lu,"
           "\"contact_motor_at_us\":%lu,\"eeprom_blocking_us\":%lu,\"i2c_blocking_us\":%lu}\n",
           scenario,checks,now_us,setup_at ? setup_at-key_on:0,
           settings_at ? settings_at-command_complete:0,motor_at ? motor_at-command_complete:0,
           echo_at ? echo_at-command_complete:0,rings[0].highwater,rings[1].highwater,
           rings[0].overflows,rings[1].overflows,uart_bytes[0],uart_bytes[1],
           eeprom_writes,failed_writes,dp_while_failed,dp_after_recovery,
           eeprom_fail_until && first_recovered_dp ? first_recovered_dp-eeprom_fail_until:0,
           mode_stop_case,initial_run_at,initial_motor_at,stale_running_at_stop,
           mode_reply_order,mode_reply_at ? mode_reply_at-command_complete:0,
           selection_reply_at ? selection_reply_at-command_complete:0,analog_case,analog_source,analog_adc,
           analog_initial_display ? analog_initial_display-analog_source_complete:0,
           analog_stop_display ? analog_stop_display-analog_stop_complete:0,
           analog_enable_display ? analog_enable_display-analog_enable_complete:0,
           channel_case,channel_phase_mask,channel_wire_mask,adc_calls[0],adc_calls[1],
           contact_boot_case,contact_run_at,contact_motor_at,eeprom_write_time,i2c_time);
    return 0;
}
