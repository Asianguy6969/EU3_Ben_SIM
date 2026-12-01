#include "include/eu3.h"
#include "include/reporting.h"

/* EEPROM v1, deliberately separate from the undocumented r3.04 layout.
 * 000-04F / 050-09F: settings records, 66-byte explicit wire payload.
 * 0A0-19B: fourteen 18-byte energy records (wear levelled).
 * 1A0-1FF: eight 12-byte quota reservation records.
 * CRC16-CCITT, generation, and commit byte written last; previous slot is
 * never invalidated. A torn write falls back to the preceding valid record.
 */
static u8 record[80], settings_slot, saving, save_pos;
static u16 settings_generation, save_generation, save_address, save_delay;
static u16 quota_generation, quota_day, quota_reserved;
static u8 quota_slot, quota_left, quota_ok;
static u16 energy_generation;
static u8 energy_slot;
u32 energy_ws10, energy_pending_wh, energy_flight_wh;
u8 energy_uncertain;

u16 crc16_update(u16 crc, u8 b)
{
    u8 i;
    crc ^= (u16)b<<8;
    for(i=0;i<8;++i) crc=crc&0x8000 ? (crc<<1)^0x1021:crc<<1;
    return crc;
}
static void put16(u8 *p, u16 v) { p[0]=(u8)v; p[1]=(u8)(v>>8); }
static u16 get16(const u8 *p) { return (u16)p[0]|((u16)p[1]<<8); }
static void put32(u8 *p, u32 v)
{
    u8 i;
    for(i=0;i<4;++i) { p[i]=(u8)v; v>>=8; }
}
static u32 get32(const u8 *p)
{
    return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);
}
static u8 newer(u16 a, u16 b) { return a!=b && (u16)(a-b)<0x8000; }
static u8 read_record(u16 address, u8 length, u8 magic, u8 *p)
{
    u8 i;
    u16 crc=0xffff;
    for(i=0;i<length;++i) p[i]=board_eeprom_read(address+i);
    if(p[0]!=magic || p[1]!=1 || p[length-1]!=0xa5) return 0;
    for(i=0;i<length-3;++i) crc=crc16_update(crc,p[i]);
    return crc==get16(p+length-3);
}
static void seal(u8 *p, u8 length)
{
    u8 i;
    u16 crc=0xffff;
    for(i=0;i<length-3;++i) crc=crc16_update(crc,p[i]);
    put16(p+length-3,crc); p[length-1]=0xa5;
}
static u8 write_record(u16 address, u8 length, const u8 *p)
{
    u8 i;
    if(!board_eeprom_write(address+length-1,0)) return 0;
    for(i=0;i<length-1;++i) if(!board_eeprom_write(address+i,p[i])) return 0;
    return board_eeprom_write(address+length-1,0xa5);
}
static void pack_settings(u8 *p)
{
    u8 m,i;
    *p++=settings.mode; *p++=settings.input; *p++=settings.stop_contact;
    *p++=settings.analog_enabled; *p++=settings.selected; *p++=settings.dio_latched;
    for(m=0;m<2;++m) {
        for(i=0;i<3;++i) { put16(p,settings.preset[m][i]); p+=2; }
        put16(p,settings.prime_target[m]); p+=2; *p++=settings.prime_minutes[m];
        for(i=0;i<3;++i) {
            put16(p,settings.schedule[m][i].target); p+=2;
            put16(p,settings.schedule[m][i].start); p+=2;
            put16(p,settings.schedule[m][i].end); p+=2;
            *p++=settings.schedule[m][i].enabled;
        }
    }
}
static void unpack_settings(const u8 *p)
{
    u8 m,i;
    settings.mode=*p++; settings.input=*p++; settings.stop_contact=*p++;
    settings.analog_enabled=*p++; settings.selected=*p++; settings.dio_latched=*p++;
    for(m=0;m<2;++m) {
        for(i=0;i<3;++i) { settings.preset[m][i]=get16(p); p+=2; }
        settings.prime_target[m]=get16(p); p+=2; settings.prime_minutes[m]=*p++;
        for(i=0;i<3;++i) {
            settings.schedule[m][i].target=get16(p); p+=2;
            settings.schedule[m][i].start=get16(p); p+=2;
            settings.schedule[m][i].end=get16(p); p+=2;
            settings.schedule[m][i].enabled=*p++;
        }
    }
}

void storage_load(void)
{
    u8 i, found=0;
    u16 generation;
    volatile u16 address;
    saving=save_pos=0; save_delay=0; settings_generation=0;
    /* Keep address arithmetic separate from record-call argument setup.
       The native compiler's multiply helper shares RAM with read_record's
       length argument; nested multiplication previously replaced it with0. */
    address=0;
    for(i=0;i<2;++i) {
        if(read_record(address,80,0xe3,record)) {
            generation=get16(record+2);
            if(!found || newer(generation,settings_generation)) {
                settings_generation=generation; settings_slot=i; found=1;
            }
        }
        address+=80;
    }
    if(found) {
        address=settings_slot ? 80:0;
        read_record(address,80,0xe3,record);
        unpack_settings(record+4);
        if(!settings_valid(&settings)) found=0;
    }
    if(!found) { settings_defaults(); settings_slot=1; }
    else application.settings_dirty=0;
    quota_load(); energy_load();
}

void storage_service(void)
{
    u8 i;
    if(saving) {
        if(save_pos==0) {
            if(!board_eeprom_write(save_address+79,0)) goto failed;
        } else if(save_pos<=79) {
            if(!board_eeprom_write(save_address+save_pos-1,record[save_pos-1])) goto failed;
        } else {
            if(!board_eeprom_write(save_address+79,0xa5)) goto failed;
            settings_slot^=1; settings_generation=save_generation; saving=0; return;
        }
        ++save_pos; return;
    }
    if(!application.settings_dirty) { save_delay=0; return; }
    if(++save_delay<250) return; /* Called at 20ms: coalesce edits for five seconds. */
    save_delay=0;
    for(i=0;i<80;++i) record[i]=0;
    record[0]=0xe3; record[1]=1;
    save_generation=settings_generation+1; put16(record+2,save_generation);
    pack_settings(record+4); seal(record,80);
    save_address=(u16)(settings_slot^1)*80; saving=1; save_pos=0;
    application.settings_dirty=0; return;
failed:
    saving=0; application.settings_dirty=1; save_delay=0;
}

void quota_load(void)
{
    u8 i, p[12];
    u16 generation;
    volatile u16 address;
    quota_ok=0; quota_left=0;
    address=416;
    for(i=0;i<8;++i) {
        if(read_record(address,12,0xd3,p)) {
            generation=get16(p+2);
            if(!quota_ok || newer(generation,quota_generation)) {
                quota_generation=generation; quota_day=get16(p+4);
                quota_reserved=get16(p+6); quota_slot=i; quota_ok=1;
            }
        }
        address+=12;
    }
    /* New EEPROM starts with an empty reservation. Reboot discards unused
       prepaid credits so power cycling cannot refill the daily allowance. */
    if(!quota_ok) { quota_day=rtc_day; quota_reserved=0; quota_generation=0; quota_slot=7; }
}

static u8 quota_commit(u16 day, u16 reserved)
{
    u8 p[12], i, next=(quota_slot+1)&7;
    volatile u16 address;
    for(i=0;i<12;++i) p[i]=0;
    p[0]=0xd3; p[1]=1; put16(p+2,quota_generation+1); put16(p+4,day);
    put16(p+6,reserved); seal(p,12);
    address=416+(next<<3)+(next<<2);
    if(!write_record(address,12,p)) return 0;
    quota_slot=next; ++quota_generation; quota_day=day;
    quota_reserved=reserved; quota_ok=1;
    return 1;
}

static u8 quota_bind_day(void)
{
    /* Learning the first valid date is not a new reporting day. Persist the
       date without refunding any reserved or spent credit, including an
       exhausted day-zero ledger. Failure must not authorize a new report.
       A later genuine date advance can then renew the normal allowance. */
    if(!rtc_day || quota_day) return 1;
    return quota_commit(rtc_day,quota_reserved);
}

u8 quota_take_background(void)
{
    u16 remaining;
    /* Telemetry, catalogue and energy cannot consume the final control/fault
       allowance. The common ledger still caps every DP including queries. */
    if(!quota_bind_day()) return 0;
    if(rtc_day && rtc_day>quota_day) return quota_take();
    remaining=(quota_reserved>=REPORT_LIMIT ? 0:REPORT_LIMIT-quota_reserved)+quota_left;
    if(remaining<=CONTROL_REPORT_RESERVE) return 0;
    return quota_take();
}

u8 quota_take_many(u8 count)
{
    u8 reserve, left;
    u16 day, used, remaining;
    if(!count || count>32) return 0;
    if(!quota_bind_day()) return 0;
    day=quota_day; used=quota_reserved; left=quota_left;
    if(rtc_day && rtc_day>quota_day) { day=rtc_day; used=0; left=0; }
    remaining=(used>=REPORT_LIMIT ? 0:REPORT_LIMIT-used)+left;
    /* A coupled reply is all-or-none: retain the last1..3 credits for
       another report when a four-DP response cannot fit. */
    if(count>remaining) return 0;
    if(left>=count) { quota_left=left-count; return 1; }
    reserve=(REPORT_LIMIT-used)>=32 ? 32:(u8)(REPORT_LIMIT-used);
    if(!quota_commit(day,used+reserve)) return 0;
    /* Commit both the durable top-up and RAM debit only after the complete
       reservation succeeds. Failed EEPROM writes preserve old prepaid
       credits; a reboot still discards all unspent prepaid credits. */
    quota_left=left+reserve-count;
    return 1;
}
u8 quota_take(void) { return quota_take_many(1); }

void energy_load(void)
{
    u8 i, found=0, p[18];
    u16 generation;
    volatile u16 address;
    energy_ws10=energy_pending_wh=energy_flight_wh=0;
    energy_uncertain=0; energy_generation=0; energy_slot=0;
    address=160;
    for(i=0;i<14;++i) {
        if(read_record(address,18,0xa3,p)) {
            generation=get16(p+2);
            if(!found || newer(generation,energy_generation)) {
                energy_generation=generation; energy_slot=i; found=1;
                energy_ws10=get16(p+4); energy_pending_wh=get32(p+6); energy_uncertain=p[14];
                energy_flight_wh=get32(p+10);
            }
        }
        address+=18;
    }
}
u8 energy_save(void)
{
    u8 i, p[18], next=(energy_slot+1)%14;
    volatile u16 address;
    for(i=0;i<18;++i) p[i]=0;
    p[0]=0xa3; p[1]=1; put16(p+2,energy_generation+1);
    put16(p+4,(u16)energy_ws10); put32(p+6,energy_pending_wh); p[14]=energy_uncertain;
    put32(p+10,energy_flight_wh);
    seal(p,18);
    address=160+((u16)next<<4)+((u16)next<<1);
    if(!write_record(address,18,p)) return 0;
    ++energy_generation; energy_slot=next; return 1;
}
