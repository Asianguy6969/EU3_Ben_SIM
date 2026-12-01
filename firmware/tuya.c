#include "include/eu3.h"
#include "include/reporting.h"

/* Standard Wi-Fi MCU UART framing. The PID is recovered from r3.04.
 * Native C implementation; no dependency on the Tuya SDK or an interpreter.
 */
static const char product[]="{\"p\":\"rgpbhqstxhof72bg\",\"v\":\"5.0.0\",\"m\":0}";
static const u8 ids[54]={3,4,5,101,102,103,104,105,106,107,108,109,110,111,112,
    113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,
    131,132,133,134,135,136,137,138,139,140,141,156,157,158,159,160,161,162,163,164,165};
static u8 payload[96], header[6], frame[80], parser, payload_used, checksum;
static u16 incoming_length, incoming_left, last_frame_tick;
static u8 ready, network, first_heartbeat=1, cursor, priority=255, catalog_cursor=14;
static u8 network_known, network_probes, network_probe_age, control_measurement_lease;
static u8 dp_retry_delay;
static u8 query_pending, snapshot_active;
static u8 state_reply;
static u16 last_value[54], live_age[5], energy_age, checkpoint_age;
static u8 valid[7], force[7], energy_wait, energy_retry, previous_running;
static u8 fast_credits, energy_stop_pending, live_run_state;
static u16 fast_refill_age;
static u8 time_requested, time_received, time_online_age;
static u8 command_force[7];
static u32 last_power;
static u16 last_rx_tick;
extern u32 energy_flight_wh;

static u8 bit_get(const u8 *p, u8 n) { return (p[n>>3]>>(n&7))&1; }
static void bit_set(u8 *p, u8 n) { p[n>>3]|=(u8)(1<<(n&7)); }
static void bit_clear(u8 *p, u8 n) { p[n>>3]&=(u8)~(1<<(n&7)); }
static u8 live_slot(u8 id)
{
    if(id>=3 && id<=5) return id-3;
    if(id==103) return 3;
    if(id==104) return 4;
    return 255;
}
/* Thresholds are relative to the last successfully handed-off value, never
 * the previous sample. A slow drift therefore eventually qualifies. All
 * operands are bounded DP telemetry values (power at most99999 deciwatts). */
static u8 live_changed(u8 slot, u32 value, u32 old)
{
    u16 floor;
    u8 percent;
    u32 delta=value>old ? value-old:old-value;
    /* Measured run/stop transitions must not leave small residual readings
       hidden behind a tolerance. Ordinary zero-noise is still filtered. */
    if(slot!=1) {
        if(((live_run_state>>slot)&1)!=(telemetry.running ? 1:0)) return 1;
        /* Driver status and measurement tags arrive separately. After the
           status edge, allow its later zero/nonzero sample to settle too.
           The opposite direction remains tolerance-filtered, so ordinary
           near-zero noise cannot alternate reports on every sample. */
        if(telemetry.running ? (old==0 && value!=0):(old!=0 && value==0)) return 1;
    }
    switch(slot) {
    case 0: floor=LIVE_CURRENT_FLOOR; percent=LIVE_CURRENT_PERCENT; break;
    case 1: floor=LIVE_VOLTAGE_FLOOR; percent=LIVE_VOLTAGE_PERCENT; break;
    case 2: floor=LIVE_POWER_FLOOR; percent=LIVE_POWER_PERCENT; break;
    case 3: floor=LIVE_RPM_FLOOR; percent=LIVE_RPM_PERCENT; break;
    default: floor=LIVE_LEVEL_POINTS; percent=0; break;
    }
    return delta>=floor && delta*100UL>=old*percent;
}
static void force_id(u8 id)
{
    u8 i;
    for(i=0;i<54;++i) if(ids[i]==id) {
        bit_set(force,i); bit_set(command_force,i); priority=i; return;
    }
}
static void snapshot(void)
{
    u8 i;
    /* Repeated queries during one outstanding snapshot share that response;
       do not refill already-sent force bits on every service-loop request. */
    if(snapshot_active) return;
    snapshot_active=1;
    for(i=0;i<7;++i) force[i]=255;
    catalog_cursor=0;
}

static void network_status(u8 status)
{
    ready=1; network_known=1; control_measurement_lease=0;
    if(status<3) snapshot_active=0;
    if(network!=4 && status==4) { time_online_age=0; snapshot(); }
    if(status!=4) time_online_age=0;
    network=status;
    ui_pairing_status(status);
}

static u8 send_frame(u8 cmd, const u8 *data, u8 length)
{
    u8 i, sum=0;
    if(length>73) return 0;
    frame[0]=0x55; frame[1]=0xaa; frame[2]=3; frame[3]=cmd;
    frame[4]=0; frame[5]=length;
    for(i=0;i<length;++i) frame[6+i]=data[i];
    for(i=0;i<length+6;++i) sum+=frame[i];
    frame[length+6]=sum;
    return board_send(2,frame,length+7);
}
static u8 send_number(u8 cmd, u8 id, u32 value)
{
    u8 p[8], type=dp_type(id), length;
    if(type!=DP_BOOL && type!=DP_ENUM && type!=DP_VALUE) return 0;
    p[0]=id; p[1]=type; p[2]=0;
    if(type==DP_VALUE) {
        p[3]=4; p[4]=(u8)(value>>24); p[5]=(u8)(value>>16);
        p[6]=(u8)(value>>8); p[7]=(u8)value; length=8;
    } else { p[3]=1; p[4]=(u8)value; length=5; }
    last_frame_tick=board_ticks();
    if(send_frame(cmd,p,length)) return 1;
    /* A failed UART attempt stays charged, but cannot spend the whole daily
       allowance in a tight retry loop. RX and heartbeat remain serviced. */
    dp_retry_delay=DP_RETRY_SECONDS;
    return 0;
}
static u8 report_number(u8 cmd, u8 id, u32 value, u8 background)
{
    if(background || live_slot(id)<5 || id==123) {
        if(!quota_take_background()) return 0;
    } else if(!quota_take()) return 0;
    return send_number(cmd,id,value);
}
/* Coalesce rapid commands to their latest effective state. Critical mode,
 * selector and run replies are sent individually before optional/legacy
 * fields, so acceptance of one field cannot depend on another DP's schema
 * or reporting rule. Each attempted DP still uses one persisted credit. */
static void queue_state_reply(u8 id)
{
    u8 i, legacy;
    u32 value;
    legacy=(id>=105 && id<=107) || (id>=113 && id<=115);
    if(id==102) state_reply|=1|4|8|16|32;
    else if(id==156) state_reply|=2|4|16|32;
    else if(id==121 || id==157 || legacy) state_reply|=4|16|32;
    else return;
    /* Correctly typed but rejected owner values also need their effective
       value returned, even if cached. Preserve that rejection response;
       only unchanged companion fields may be suppressed. */
    if(!legacy) force_id(id);
    /* A preset boolean is another command for the same controller owner.
       Return the effective selector/run and changed preset indicators even
       when the earlier network-status handshake was missed. A false or
       rejected preset command must report actual state, never its request.
       Do not force unchanged companion booleans on every button press. */
    for(i=0;i<54;++i) {
        if(!((ids[i]>=105 && ids[i]<=107) || (ids[i]>=113 && ids[i]<=115))) continue;
        if(!dp_get(ids[i],&value)) continue;
        if(bit_get(valid,i) && last_value[i]==(u16)value) continue;
        bit_set(force,i); bit_set(command_force,i);
    }
}
static u8 state_reply_bit(u8 id)
{
    switch(id) {
    case 102:return 1;case 156:return 2;case 121:return 4;
    case 122:return 8;case 157:return 16;case 101:return 32;default:return 0;
    }
}
static u8 command_reply_pending(void)
{
    u8 i;
    if(state_reply) return 1;
    for(i=0;i<7;++i) if(command_force[i]) return 1;
    return 0;
}
static u8 report_state_reply(void)
{
    static const u8 state_ids[6]={102,156,121,122,157,101};
    static const u8 order[6]={0,2,5,1,4,3};
    u8 i, slot, n, id;
    u32 value;
    for(i=0;i<6;++i) {
        slot=order[i];
        if(!(state_reply&(1<<slot))) continue;
        id=state_ids[slot];
        if(!dp_get(id,&value)) return 0;
        for(n=0;n<54;++n) if(ids[n]==id) break;
        /* Always acknowledge the commanded DP. Coupled fields only need a
           new report when unknown/changed; repeated unchanged run and
           analogue-permission reports otherwise waste cloud limits. A
           snapshot's force bit remains for its explicit query response. */
        if(n<54 && bit_get(valid,n) && last_value[n]==(u16)value &&
           !bit_get(command_force,n)) {
            state_reply&=(u8)~(1<<slot);
            continue;
        }
        if(!report_number(7,id,value,0)) return 0;
        if(n<54) {
            last_value[n]=(u16)value; bit_set(valid,n); bit_clear(force,n);
            bit_clear(command_force,n);
        }
        state_reply&=(u8)~(1<<slot);
        return 1; /* Next field obeys the same minimum252ms frame interval. */
    }
    return 0;
}
static u8 report_fault_change(u8 query_only)
{
    u8 n;
    u32 value;
    for(n=0;n<54;++n) if(ids[n]==158) break;
    if(n==54 || (query_only && !bit_get(force,n)) || !dp_get(158,&value) || value>14) return 0;
    if(bit_get(valid,n) ? value==last_value[n]:value==0) return 0;
    if(!report_number(7,158,value,0)) return 0;
    last_value[n]=(u16)value; bit_set(valid,n); bit_clear(force,n); bit_clear(command_force,n);
    return 1;
}
static const char *error_text(u8 n)
{
    switch(n) {
    case 0:return "{\"E-01\":\"DC-link over-voltage\"}";
    case 1:return "{\"E-02\":\"DC-link under-voltage\"}";
    case 2:return "{\"E-03\":\"DC-link voltage is too low\"}";
    case 3:return "{\"E-04\":\"IPM over-current software protection\"}";
    case 4:return "{\"E-07\":\"AC input over-voltage\"}";
    case 5:return "{\"E-08\":\"AC input under-voltage\"}";
    case 6:return "{\"E-11\":\"Motor over speed\"}";
    case 7:return "{\"E-13\":\"IPM over temperature\"}";
    case 8:return "{\"E-16\":\"Motor out of step\"}";
    case 9:return "{\"E-22\":\"Output phase lack\"}";
    case 10:return "{\"E-51\":\"IPM temperature sensor circuit error\"}";
    case 11:return "{\"E-60\":\"Motor rotor lock\"}";
    case 12:return "{\"E-63\":\"DSP watchdog error\"}";
    default:return "{\"E-66\":\"Communication error with driver\"}";
    }
}
static u8 report_catalog(u8 n)
{
    u8 p[64], len=0;
    const char *s=error_text(n);
    while(s[len] && len<59) { p[4+len]=(u8)s[len]; ++len; }
    p[0]=142+n; p[1]=DP_STRING; p[2]=0; p[3]=len;
    if(!quota_take_background()) return 0;
    last_frame_tick=board_ticks();
    if(send_frame(7,p,len+4)) return 1;
    dp_retry_delay=DP_RETRY_SECONDS;
    return 0;
}

static void process(void)
{
    u8 cmd=header[3], p[64], i, pos, id, type, length, j;
    u32 value;
    switch(cmd) {
    case 0:
        if(incoming_length) return;
        p[0]=first_heartbeat ? 0:1;
        if(send_frame(0,p,1)) first_heartbeat=0;
        break;
    case 1:
        if(incoming_length) return;
        for(i=0;product[i] && i<64;++i) p[i]=(u8)product[i];
        send_frame(1,p,i); break;
    case 2:
        if(incoming_length) return;
        send_frame(2,p,0); ready=1; break; /* MCU controls pairing key/indicator. */
    case 3:
        if(incoming_length!=1 || payload[0]>6) return;
        /* The module also sends this after an MCU-only restart; a repeated
           working-mode query is not required to restore status reporting. */
        network_status(payload[0]); send_frame(3,p,0); break;
    case 0x2b:
        /* Standard response to Request network status. Unlike cmd03 this
           response is not acknowledged; do not create a request/reply loop. */
        if(incoming_length==1 && payload[0]<=6) network_status(payload[0]);
        break;
    case 6:
        /* Validate all tuple boundaries before applying any member. */
        pos=0;
        while(pos<incoming_length) {
            if(incoming_length-pos<4 || payload[pos+2]) return;
            length=payload[pos+3];
            if(length>incoming_length-pos-4) return;
            pos+=4+length;
        }
        pos=0;
        while(pos<incoming_length) {
            id=payload[pos]; type=payload[pos+1]; length=payload[pos+3]; value=0;
            if((type==DP_VALUE && length==4) || ((type==DP_BOOL || type==DP_ENUM) && length==1)) {
                for(j=0;j<length;++j) value=(value<<8)|payload[pos+4+j];
                if(dp_set(id,type,value)) {
                    force_id(id); application.ui_wake_request=1;
                    /* A valid control proves the module is exchanging DPs.
                       It does not prove cloud connectivity: allow only a
                       short, budgeted measurement response while unknown. */
                    ready=1;
                    if(!network_known) control_measurement_lease=FAST_WINDOW_SECONDS;
                }
                /* Rejected values also receive the effective owner state;
                   this is required when analogue excludes presets/Auto. */
                if(type==dp_type(id)) queue_state_reply(id);
            }
            pos+=4+length;
        }
        break;
    case 8:
        if(!incoming_length) {
            ready=1; query_pending=1; snapshot();
        }
        break;
    case 0x1c:
        /* One local-time acquisition per MCU boot. Unsolicited, failed or
           malformed responses cannot overwrite the battery-backed clock. */
        if(time_requested && !time_received && incoming_length==8 && payload[0]==1) {
            if(rtc_set_datetime(payload+1)) {
                time_received=1; force_id(123);
            }
        }
        break;
    case 0x23:
        if(incoming_length==1 && energy_wait && energy_uncertain) {
            energy_wait=0;
            if(payload[0]==1) {
                energy_flight_wh=0; energy_uncertain=0;
                if(!energy_save()) energy_uncertain=1;
                else checkpoint_age=0;
            } else if(payload[0]==0) {
                energy_pending_wh+=energy_flight_wh;
                energy_flight_wh=0; energy_uncertain=0; energy_retry=60;
                if(!energy_save()) energy_uncertain=1;
                else checkpoint_age=0;
            }
        }
        break;
    default: break;
    }
}

/* Entry point also used by the host C protocol tests. The bounded parser
 * discards oversized frames in full and never applies a bad-checksum DP.
 */
void tuya_byte(u8 b)
{
    last_rx_tick=board_ticks();
    if(parser==0) { if(b==0x55) { header[0]=b; checksum=b; parser=1; } return; }
    if(parser==1) {
        if(b==0xaa) { header[1]=b; checksum+=b; parser=2; }
        else if(b!=0x55) parser=0;
        return;
    }
    if(parser<6) {
        header[parser++]=b; checksum+=b;
        if(parser==6) {
            incoming_length=((u16)header[4]<<8)|header[5];
            incoming_left=incoming_length; payload_used=0;
        }
        return;
    }
    if(incoming_left) {
        checksum+=b;
        if(payload_used<96) payload[payload_used++]=b;
        --incoming_left; return;
    }
    if(b==checksum && incoming_length<=96 && header[2]==0) process();
    parser=0;
    /* b is a checksum, not the first byte of a subsequent frame. */
}

void tuya_init(void)
{
    u8 i;
    parser=ready=network=query_pending=snapshot_active=state_reply=0; first_heartbeat=1;
    network_known=network_probes=network_probe_age=control_measurement_lease=dp_retry_delay=0;
    cursor=0; priority=255; catalog_cursor=14;
    for(i=0;i<7;++i) { valid[i]=0; force[i]=0; command_force[i]=0; }
    energy_wait=energy_retry=previous_running=0;
    energy_age=checkpoint_age=0;
    fast_refill_age=energy_stop_pending=live_run_state=0;
    fast_credits=FAST_REPORT_CREDITS;
    time_requested=time_received=time_online_age=0; clock_report_pending=0;
    last_frame_tick=board_ticks();
    for(i=0;i<5;++i) live_age[i]=LIVE_REPORT_SECONDS;
    /* Loaded unacknowledged energy remains quarantined: do not double bill
       by blindly retransmitting a SUM increment after an ambiguous reset. */
}
void tuya_pair(void)
{
    u8 mode=1; /* AP pairing. */
    if(ready) send_frame(5,&mode,1);
}
void tuya_factory_reset(void)
{
    /* Preferred v2 347B->7C00->33B0: command04, empty payload. */
    send_frame(4,0,0);
}

void tuya_service(void)
{
    u8 b, i, n, slot, forced, valid_value, query_only, command_only, early, fallback;
    u32 value, old;
    while(board_rx(2,&b)) tuya_byte(b);
    if(clock_report_pending) { force_id(123); clock_report_pending=0; }
    if(parser && (u16)(board_ticks()-last_rx_tick)>125) parser=0;
    query_only=network!=3 && network!=4;
    fallback=(u8)(!network_known && control_measurement_lease);
    command_only=!ready || (query_only && !query_pending && !fallback);
    /* A valid downlink may arrive after an MCU restart without the earlier
       module status. Reply to that command without enabling a background
       telemetry stream or requiring a new pairing/handshake. */
    if((u16)(board_ticks()-last_frame_tick)<63) return;
    /* Recover a missed initial status without a perpetual synchronization
       timer. Unsupported module firmware sees at most two probes per boot. */
    if(ready && !network_known && network_probes<NETWORK_PROBE_ATTEMPTS &&
       network_probe_age>=NETWORK_PROBE_SECONDS && !command_reply_pending()) {
        ++network_probes; network_probe_age=0; last_frame_tick=board_ticks();
        send_frame(0x2b,0,0); return;
    }
    if(ready && network==4 && !time_requested && time_online_age>=5 &&
       !command_reply_pending()) {
        /* Time acquisition is not a DP retry. Keep its single startup
           attempt available while failed DP transmissions are backed off. */
        time_requested=1; last_frame_tick=board_ticks();
        send_frame(0x1c,0,0); return;
    }
    if(dp_retry_delay || (command_only && !command_reply_pending())) return;
    /* A real fault transition precedes queued controls and snapshots. A
       failed quota reservation must not block unrelated reports; a UART
       attempt still obeys the same250ms frame pacing, even on failure. */
    if((!command_only && report_fault_change(query_only)) ||
       (u16)(board_ticks()-last_frame_tick)<63) return;
    if(state_reply) {
        if(report_state_reply() || (u16)(board_ticks()-last_frame_tick)<63) return;
    }
    for(i=0;i<54;++i) {
        n=priority<54 ? priority:cursor;
        priority=255; cursor=(n+1)%54;
        if(command_only && !bit_get(command_force,n)) continue;
        if(state_reply&state_reply_bit(ids[n])) continue; /* Preserve reply priority. */
        if(!dp_get(ids[n],&value)) continue;
        if(ids[n]==158 && value>14) continue;
        old=ids[n]==5 ? last_power:last_value[n];
        forced=bit_get(force,n); valid_value=bit_get(valid,n);
        slot=live_slot(ids[n]);
        /* Answer an explicit module query even before network status arrives,
           but only its finite snapshot, never continuous offline telemetry. */
        if(query_only && !forced && !(fallback && slot<5)) continue;
        early=0;
        if(!forced && valid_value) {
            if(slot<5) {
                /* A meaningful change is eligible at any time, without a
                   preceding control. Timing/pool limits only pace traffic.
                   Retain a300s recovery refresh: UART success is not proof
                   of downstream cloud delivery. */
                if(live_age[slot]<LIVE_REPORT_SECONDS) {
                    if(live_age[slot]<FAST_REPORT_SECONDS || !fast_credits ||
                       !live_changed(slot,value,old)) continue;
                    early=1;
                }
            } else if(value==old) continue;
        }
        /* Clock DP is an initial value / explicit command or query response,
           never an unsolicited periodic clock upload. Local RTC still runs. */
        if(!forced && valid_value && ids[n]==123) continue;
        /* A repeated full-status query is background work, not a command.
           Actual fault changes and explicit command replies keep priority. */
        if(early) --fast_credits; /* Failed attempts also spend burst credit. */
        if(report_number(7,ids[n],value,(u8)(forced && !bit_get(command_force,n) &&
            !(ids[n]==158 && (valid_value ? value!=old:value!=0))))) {
            last_value[n]=(u16)value; if(ids[n]==5) last_power=value;
            bit_set(valid,n); bit_clear(force,n);
            bit_clear(command_force,n);
            if(slot<5) {
                live_age[slot]=0;
                if(telemetry.running) live_run_state|=(u8)(1<<slot);
                else live_run_state&=(u8)~(1<<slot);
            }
        }
        return;
    }
    if(command_only) return;
    if(catalog_cursor<14) {
        if(report_catalog(catalog_cursor)) ++catalog_cursor;
        return;
    }
    /* A missing clock value must not keep the query fallback open forever.
       Its force bit can be answered on a later query/online update. */
    query_pending=0; snapshot_active=0;
    if(!energy_pending_wh) energy_stop_pending=0;
    if(network==4 && !energy_uncertain && !energy_retry && energy_pending_wh &&
        (energy_age>=ENERGY_REPORT_SECONDS || energy_stop_pending)) {
        /* Reserve quota first: an exhausted budget must not cause repeated
           EEPROM writes. A UART error after this point is ambiguous. */
        if(!quota_take_background()) return;
        energy_stop_pending=0;
        energy_flight_wh=energy_pending_wh; energy_pending_wh=0; energy_uncertain=1;
        /* Durable pending record precedes the actual UART transmission. */
        if(!energy_save()) return;
        checkpoint_age=0;
        if(send_number(0x22,166,energy_flight_wh)) { energy_wait=10; energy_age=0; }
    }
}

void tuya_second(void)
{
    u8 i;
    if(dp_retry_delay) --dp_retry_delay;
    if(control_measurement_lease) --control_measurement_lease;
    if(ready && !network_known && network_probes<NETWORK_PROBE_ATTEMPTS &&
       network_probe_age<NETWORK_PROBE_SECONDS) ++network_probe_age;
    for(i=0;i<5;++i) if(live_age[i]<LIVE_REPORT_SECONDS) ++live_age[i];
    if(++fast_refill_age>=FAST_REFILL_SECONDS) {
        fast_refill_age=0;
        if(fast_credits<FAST_REPORT_CREDITS) ++fast_credits;
    }
    if(network==4) { if(time_online_age<5) ++time_online_age; }
    else time_online_age=0;
    if(energy_age<ENERGY_REPORT_SECONDS) ++energy_age;
    if(energy_retry) --energy_retry;
    if(energy_wait) --energy_wait; /* Timeout keeps energy_uncertain set. */
    if(telemetry.online && telemetry.power_dw<=99999UL) {
        energy_ws10+=telemetry.power_dw;
        energy_pending_wh+=energy_ws10/36000UL;
        energy_ws10%=36000UL;
    }
    /* Normal 600s reporting already persists both the pending increment
       and its acknowledgement. Checkpoint at 630s only when that path has
       not saved recently (offline, quota exhausted, or ambiguous ACK). */
    if(previous_running && !telemetry.running) energy_stop_pending=1;
    if(++checkpoint_age>=630 || (previous_running && !telemetry.running)) {
        energy_save(); checkpoint_age=0;
    }
    previous_running=telemetry.running;
}
