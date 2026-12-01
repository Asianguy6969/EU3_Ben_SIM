#include <HT66F2370.h>
#include "include/eu3.h"

/* D2608 rev01, 64-pin HT66F2370; register setup cross-checked with r3.04
 * word addresses 732B-73AE. HIRC=16MHz. STM0=4000/(16MHz/16)=4ms.
 * UART1=2403.85 baud, UART2=9615.38 baud; 8N1, BRGH=0.
 */
static volatile u16 ticks;
static volatile u8 digit, display[5];
static volatile u8 rx1[32], rx2[128];
static volatile u8 head1, tail1, head2, tail2;
static volatile u8 overflow1, overflow2;

DEFINE_ISR(timer_isr, 0x14)
{
    if (_stm0af) {
        _stm0af = 0;
        ++ticks;
        _pe |= 0x1c; _pf |= 3; /* Blank all common cathodes before changing segments. */
        _pc = display[digit];
        switch (digit) {
        case 0: _pe2 = 0; break;
        case 1: _pe3 = 0; break;
        case 2: _pe4 = 0; break;
        case 3: _pf0 = 0; break;
        default: _pf1 = 0; break;
        }
        if (++digit == 5) digit = 0;
    }
}

DEFINE_ISR(uart_isr, 0x3c)
{
    u8 b, n, sr;
    /* Clear each pending request BEFORE consuming its FIFO (as r3.04 does
       at00F0 and013E). Clearing at exit can erase a new notification that
       arrived while the other UART was being serviced. */
    if (_ur1f) {
        _ur1f = 0;
        while (_rxif1) {
            sr = _u1sr; b = _txr_rxr1;
            n = (head1+1)&31;
            if ((sr & 0xf0) || n == tail1) overflow1 = 1;
            else { rx1[head1] = b; head1 = n; }
            if (sr & 0x10) { _rxen1 = 0; _rxen1 = 1; }
        }
    }
    if (_ur2f) {
        _ur2f = 0;
        while (_rxif2) {
            sr = _u2sr; b = _txr_rxr2;
            n = (head2+1)&127;
            if ((sr & 0xf0) || n == tail2) overflow2 = 1;
            else { rx2[head2] = b; head2 = n; }
            if (sr & 0x10) { _rxen2 = 0; _rxen2 = 1; }
        }
    }
}

void board_init(void)
{
    _emi = 0;
    _hircc = 0x09;
    while (!_hircf) { }
    _scc = 0x01;
    _wdtc = 0x56;
    _lvdc = 0x13; _lvrc = 0x33; _rstc = 0xaa;
    _pawu = 0x60;
    _pa = 0; _papu = 0x7a; _pac = 0x7a;
    _pb = 0; _pbpu = 0; _pbc = 3;
    _pc = 0; _pcpu = 0; _pcc = 0;
    _pd = 0x60; _pdpu = 0x0f; _pdc = 0x0f;
    _pe = 0x1c; _pepu = 0; _pec = 0;
    _pf = 0x0f; _pfpu = 0x4c; _pfc = 0x4c;
    _pg = 3; _pgpu = 0x80; _pgc = 0x80;
    _ph = 0; _phpu = 0; _phc = 0x0c;
    _phs0 = 0xf0; _sadc2 = 0; _sadc1 = 2; _sadc0 = 0x30;
    _pfs1 = (_pfs1 & 0x0f) | 0x60;
    _pds0 &= 0xc3; _pfpu6 = 1; _rx1ps = 1;
    _pbs0 &= 0xc3; _pgs0 = (_pgs0 & 0xf0) | 0x0f; _rx2ps = 1;
    _u1cr1 = 0x80; _u1cr2 = 0xc4; _brg1 = 0x67;
    _u2cr1 = 0x80; _u2cr2 = 0xc4; _brg2 = 0x19;
    _ur1f = 0; _ur2f = 0; _ur1e = 1; _ur2e = 1; _mf5e = 1;
    _stm0ah = 0x0f; _stm0al = 0xa0;
    _stm0c1 = 0xc1; _stm0c0 = 0x28;
    _stm0af = 0; _stm0ae = 1; _mf0e = 1;
    _emi = 1;
}

u16 board_ticks(void)
{
    u16 result;
    u8 saved = _emi;
    _emi = 0; result = ticks; _emi = saved;
    return result;
}

void board_idle(void) { _clrwdt(); }

u8 board_rx(u8 ch, u8 *b)
{
    if (ch == 1) {
        if (overflow1) { _emi=0; tail1=head1; overflow1=0; _emi=1; return 0; }
        if (tail1 == head1) return 0;
        *b=rx1[tail1]; tail1=(tail1+1)&31; return 1;
    }
    if (ch == 2) {
        if (overflow2) { _emi=0; tail2=head2; overflow2=0; _emi=1; return 0; }
        if (tail2 == head2) return 0;
        *b=rx2[tail2]; tail2=(tail2+1)&127; return 1;
    }
    return 0;
}

u8 board_send(u8 ch, const u8 *data, u8 length)
{
    u8 i;
    u16 start;
    if (ch != 1 && ch != 2) return 0;
    for (i=0; i<length; ++i) {
        start=board_ticks();
        if (ch == 1) {
            while (!_txif1) { if ((u16)(board_ticks()-start)>25) return 0; _clrwdt(); }
            _txr_rxr1=data[i];
        } else {
            while (!_txif2) { if ((u16)(board_ticks()-start)>25) return 0; _clrwdt(); }
            _txr_rxr2=data[i];
        }
    }
    return 1;
}

static void settle(void)
{
    volatile u8 n;
    for (n=0; n<20; ++n) _nop();
}

u8 board_keys(void)
{
    u8 a, b, result=0;
    /* Physical panel mapping, confirmed by the user's eight-button test.
       r3.04 scanner3F6B-3FB3/table bytes07C0-07ED corroborate it:
       row40 bits0..3 => original IDs4/5/6/1 (DOWN/OK/UP/1);
       row20 bits0..3 => original IDs2/3/7/8 (2/3/SET/OFF).
       Keep electrical positions separate from the UI's KEY_* bit numbers. */
    _pd = 0x40; settle(); a=(u8)~_pd & 15;
    _pd = 0x20; settle(); b=(u8)~_pd & 15;
    _pd = 0x60;
    if (a&1) result |= 1<<KEY_DOWN;
    if (a&2) result |= 1<<KEY_OK;
    if (a&4) result |= 1<<KEY_UP;
    if (a&8) result |= 1<<KEY_1;
    if (b&1) result |= 1<<KEY_2;
    if (b&2) result |= 1<<KEY_3;
    if (b&4) result |= 1<<KEY_SET;
    if (b&8) result |= 1<<KEY_STOP;
    return result;
}

u8 board_contacts(void)
{
    u8 result=0;
    if (!_pg7) result|=1;
    if (!_pa1) result|=2;
    if (!_pa3) result|=4;
    if (!_pa4) result|=8;
    return result;
}

u16 board_adc(u8 ch)
{
    u16 start;
    _sadc0 = 0x30 | (ch & 15); /* Right-aligned 12-bit result, ADC enabled. */
    settle(); _start=0; _start=1; _start=0;
    start=board_ticks();
    while (_adbz) { if ((u16)(board_ticks()-start)>2) return 0; }
    return ((u16)_sadoh<<8) | _sadol;
}

void board_display(const u8 *s, u8 leds)
{
    u8 i;
    for (i=0; i<4; ++i) display[i]=s[i];
    display[4]=leds;
}

u8 board_eeprom_read(u16 address)
{
    u8 saved=_emi, b;
    _eeal=(u8)address; _eeah=(u8)(address>>8);
    _emi=0; _rden=1; _rd=1; _emi=saved;
    while (_rd) { }
    b=_eed; _eec=0; return b;
}

static void eeprom_start_write(void)
{
    u8 saved_l=_mp1l, saved_h=_mp1h;
    /* Caller holds EMI=0. EEC is at0140h; WREN then WR must each use one
       instruction cycle. C bit assignments emit LSET and cannot meet that
       timing (Holtek AN0535EN section True EEPROM Operation Considerations,
       compilerV3 FAQ5.5). The two SETs do not modify ACC or the pointers;
       C-visible pointer setup/restore and memory barriers preserve state. */
    _mp1l=0x40; _mp1h=1;
#ifdef EU3_TEST_MOCK_HT66F2370_H
    /* Host peripheral facade only; native instruction timing is audited
       separately from the final MTP. */
    _wren=1; _wr=1;
#else
    asm volatile("set [02h].3\nset [02h].2" ::: "memory");
#endif
    _mp1l=saved_l; _mp1h=saved_h;
}

u8 board_eeprom_write(u16 address, u8 value)
{
    u16 start;
    u8 saved;
    if (address>=512) return 0;
    if (board_eeprom_read(address)==value) return 1;
    _eeal=(u8)address; _eeah=(u8)(address>>8); _eed=value;
    saved=_emi; _emi=0; eeprom_start_write(); _emi=saved;
    start=board_ticks();
    while (_wr) { _clrwdt(); if ((u16)(board_ticks()-start)>10) return 0; }
    _eec=0;
    return board_eeprom_read(address)==value;
}

/* RX8130CE software I2C, open drain. SCL/SDA are released by setting
 * direction=input, never driven high. External 10k pull-ups are fitted. */
static void sda(u8 high) { _pf2=0; _pfc2=high; settle(); }
static u8 scl(u8 high)
{
    u16 limit=1000;
    _pf3=0; _pfc3=high;
    if (high) while (!_pf3 && --limit) { }
    settle(); return limit != 0;
}
static void i2c_stop(void) { sda(0); scl(1); sda(1); }
static u8 i2c_start(void)
{
    sda(1); if (!scl(1)) return 0;
    if (!_pf2) return 0;
    sda(0); scl(0); return 1;
}
static u8 i2c_put(u8 b)
{
    u8 i, ok;
    for (i=0;i<8;++i) { sda((b&128)!=0); if (!scl(1)) return 0; scl(0); b<<=1; }
    sda(1); if (!scl(1)) return 0; ok=!_pf2; scl(0); return ok;
}
static u8 i2c_get(u8 *b, u8 ack)
{
    u8 i;
    *b=0; sda(1);
    for (i=0;i<8;++i) { if (!scl(1)) return 0; *b=(*b<<1)|_pf2; scl(0); }
    sda(!ack); if (!scl(1)) return 0; scl(0); sda(1); return 1;
}
u8 board_i2c_read(u8 reg, u8 *data, u8 length)
{
    u8 i, ok=0;
    if (!i2c_start() || !i2c_put(0x64) || !i2c_put(reg)) goto done;
    if (!i2c_start() || !i2c_put(0x65)) goto done;
    for (i=0;i<length;++i) if (!i2c_get(&data[i],i+1<length)) goto done;
    ok=1;
done: i2c_stop(); return ok;
}
u8 board_i2c_write(u8 reg, const u8 *data, u8 length)
{
    u8 i, ok=0;
    if (!i2c_start() || !i2c_put(0x64) || !i2c_put(reg)) goto done;
    for (i=0;i<length;++i) if (!i2c_put(data[i])) goto done;
    ok=1;
done: i2c_stop(); return ok;
}
