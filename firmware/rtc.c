#include "include/eu3.h"

u16 rtc_day; /* YY/MM/DD packed into 16 bits, 0 means untrusted date. */
static u8 failures, write_failed;
static u8 bcd(u8 v) { return ((v/10)<<4)|(v%10); }
static u8 decimal(u8 v) { return (v>>4)*10+(v&15); }
static u8 valid_bcd(u8 v, u8 hi) { return (v&15)<10 && (v>>4)<10 && decimal(v)<=hi; }

void rtc_init(void)
{
    u8 b;
    failures=write_failed=0; rtc_day=0;
    application.clock_valid=0;
    if (board_i2c_read(0x1f,&b,1)) {
        /* CR2032: enable battery switchover; battery charging MUST stay off. */
        b=(b & 0xdf)|0x10;
        board_i2c_write(0x1f,&b,1);
    }
    rtc_second();
}

u8 rtc_set_minute(u16 minute)
{
    u8 b[7], control, flags, ok;
    if (minute>1439 || !board_i2c_read(0x1e,&control,1)) return 0;
    if (!board_i2c_read(0x10,b,7)) return 0;
    if (!valid_bcd(b[4],31) || !decimal(b[4]) || !valid_bcd(b[5],12) || !decimal(b[5]) ||
        !valid_bcd(b[6],99)) { b[3]=1; b[4]=1; b[5]=1; b[6]=0; }
    b[0]=0; b[1]=bcd((u8)(minute%60)); b[2]=bcd((u8)(minute/60));
    flags=control|0x40;
    if (!board_i2c_write(0x1e,&flags,1)) return 0;
    ok=board_i2c_write(0x10,b,7);
    control &= 0xbf;
    if (!board_i2c_write(0x1e,&control,1)) return 0;
    if (ok) {
        if (!board_i2c_read(0x1d,&flags,1)) ok=0;
        else { flags &= 0xfd; ok=board_i2c_write(0x1d,&flags,1); }
    }
    if (ok) write_failed=0;
    return ok;
}

u8 rtc_set_datetime(const u8 *time)
{
    static const u8 month_days[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    u8 b[7], control, flags, stopped, days, month, weekday, ok;
    u16 elapsed;
    /* Tuya 0x1C's success byte and frame length are checked by the caller.
       Reject impossible calendars before touching the battery-backed RTC. */
    if (!time || time[0]>99 || !time[1] || time[1]>12 || !time[2] ||
        time[3]>23 || time[4]>59 || time[5]>59 || !time[6] || time[6]>7) return 0;
    days=month_days[time[1]-1];
    if (time[1]==2 && !(time[0]&3)) ++days;
    if (time[2]>days) return 0;
    /* 2000-01-01 was Saturday. The RX8130CE supports 2000..2099. */
    elapsed=(u16)time[0]*365+(time[0]+3)/4+time[2]-1;
    for (month=1;month<time[1];++month) elapsed+=month_days[month-1];
    if (time[1]>2 && !(time[0]&3)) ++elapsed;
    weekday=(u8)((elapsed+6)%7);
    if (time[6]!=(weekday ? weekday:7)) return 0;
    if (!board_i2c_read(0x1e,&control,1)) return 0;
    b[0]=bcd(time[5]); b[1]=bcd(time[4]); b[2]=bcd(time[3]);
    /* Epson WEEK is one-hot Sunday=bit0; Tuya uses Monday=1..Sunday=7. */
    b[3]=(u8)(1<<weekday); b[4]=bcd(time[2]);
    b[5]=bcd(time[1]); b[6]=bcd(time[0]);
    control&=0x3f; /* TEST must remain zero; resume with STOP cleared. */
    stopped=control|0x40;
    ok=board_i2c_write(0x1e,&stopped,1);
    if (ok) ok=board_i2c_write(0x10,b,7);
    /* Even an unsuccessful write may have reached the RTC: always attempt
       to release STOP. Failed transactions never publish a valid new time. */
    if (!board_i2c_write(0x1e,&control,1)) ok=0;
    if (ok) {
        if (!board_i2c_read(0x1d,&flags,1)) ok=0;
        else { flags&=0xfd; ok=board_i2c_write(0x1d,&flags,1); }
    }
    if (!ok) {
        write_failed=1; application.clock_valid=0; rtc_day=0; return 0;
    }
    failures=write_failed=0;
    application.minute=(u16)time[3]*60+time[4];
    application.clock_dirty=0; application.clock_valid=1;
    rtc_day=((u16)time[0]<<9)|((u16)time[1]<<5)|time[2];
    return 1;
}

void rtc_second(void)
{
    u8 b[7], flags;
    if (application.clock_dirty) {
        if (rtc_set_minute(application.minute)) application.clock_dirty=0;
        else { application.clock_valid=0; return; }
    }
    if (write_failed) { application.clock_valid=0; rtc_day=0; return; }
    if (!board_i2c_read(0x1d,&flags,1) || !board_i2c_read(0x10,b,7)) {
        if (++failures>=3) { application.clock_valid=0; rtc_day=0; }
        return;
    }
    failures=0;
    if ((flags&2) || !valid_bcd(b[0],59) || !valid_bcd(b[1],59) || !valid_bcd(b[2],23)) {
        application.clock_valid=0; rtc_day=0; return;
    }
    application.minute=(u16)decimal(b[2])*60+decimal(b[1]);
    application.clock_valid=1;
    if (valid_bcd(b[4],31) && decimal(b[4]) && valid_bcd(b[5],12) && decimal(b[5]) && valid_bcd(b[6],99))
        rtc_day=((u16)decimal(b[6])<<9)|((u16)decimal(b[5])<<5)|decimal(b[4]);
    else rtc_day=0;
}
