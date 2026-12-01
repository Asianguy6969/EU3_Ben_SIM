#include "include/adc_filter.h"

typedef struct { u16 value; u8 count, calibration_count; } AdcFilter;
static AdcFilter current_filter, voltage_filter;
static u8 calibration;

/* Preferred6BD6..6C78 blends .8*new+.2*old using mixed32/24-bit floats.
   These positive-only integer mantissa operations reproduce that library's
   exact rounding, without depending on the C compiler's float configuration.
   The multiply/add normalization is the emitted0275/02B7/039F behavior;
   the two low-byte clears reproduce the intermediate24-bit conversions. */
static u32 encode_count(u16 value)
{
    u32 mantissa=value;
    u8 exponent=150;
    if(!value) return 0;
    while(mantissa<0x800000UL) { mantissa<<=1; --exponent; }
    return ((u32)exponent<<23)|(mantissa&0x7fffffUL);
}

static u32 multiply_positive(u32 left, u32 right)
{
    u32 a,b,middle,mantissa;
    u16 exponent;
    if(!left || !right) return 0;
    exponent=(u16)(left>>23)+(u16)(right>>23)-134;
    a=(left&0x7fffffUL)|0x800000UL;
    b=(right&0x7fffffUL)|0x800000UL;
    /* Exact upper32bits of the24x24-bit product; no64-bit type needed. */
    middle=(a>>16)*(b&65535UL)+(a&65535UL)*(b>>16)+
        (((a&65535UL)*(b&65535UL))>>16);
    mantissa=(((a>>16)*(b>>16)+(middle>>16))<<16)|(middle&65535UL);
    while(mantissa>=0x2000000UL) { mantissa>>=1; ++exponent; }
    if(mantissa>=0x1000000UL) { mantissa=(mantissa+1)>>1; ++exponent; }
    while(mantissa<0x800000UL) { mantissa<<=1; --exponent; }
    return ((u32)exponent<<23)|(mantissa&0x7fffffUL);
}

static u32 add_positive(u32 left, u32 right)
{
    u32 a,b,mantissa;
    u8 ea,eb,shift;
    if(!left) return right;
    if(!right) return left;
    ea=(u8)(left>>23); eb=(u8)(right>>23);
    a=(left&0x7fffffUL)|0x800000UL;
    b=(right&0x7fffffUL)|0x800000UL;
    if(ea<eb) { shift=eb-ea; a=shift>=32?0:a>>shift; ea=eb; }
    else if(eb<ea) { shift=ea-eb; b=shift>=32?0:b>>shift; }
    mantissa=a+b;
    if(mantissa>=0x1000000UL) { mantissa=(mantissa+1)>>1; ++ea; }
    return ((u32)ea<<23)|(mantissa&0x7fffffUL);
}

static u16 blend(u16 sample, u16 previous)
{
    u32 a,b,result;
    u8 exponent;
    a=multiply_positive(encode_count(sample),0x3f4ccccdUL)&0xffffff00UL;
    b=multiply_positive(encode_count(previous),0x3e4cccccUL);
    result=add_positive(a,b)&0xffffff00UL;
    exponent=(u8)(result>>23);
    if(exponent<127) return 0;
    return (u16)(((result&0x7fffffUL)|0x800000UL)>>(150-exponent));
}

void adc_filter_init(void)
{
    current_filter.count=voltage_filter.count=0;
    current_filter.calibration_count=voltage_filter.calibration_count=0;
    calibration=0;
    /* Preferred7054..708C: one conversion per channel, retained value0. */
    current_filter.value=blend(board_adc(12)&4095,0);
    voltage_filter.value=blend(board_adc(13)&4095,0);
}

void adc_filter_calibration_mode(u8 enabled) { calibration=enabled!=0; }

void adc_filter_sample(u8 channel,u16 raw)
{
    AdcFilter *filter;
    u16 floor;
    if(channel==12) { filter=&current_filter; floor=805; }
    else if(channel==13) { filter=&voltage_filter; floor=39; }
    else return;
    raw&=4095;
    if(calibration) {
        if(++filter->calibration_count>2) {
            filter->value=blend(raw,filter->value);
            filter->calibration_count=0;
        }
        return;
    }
    /* Native6CE5/6D67 share the event counter across low-signal and
       changed-value cases. Do not reset it merely when crossing the floor. */
    if(raw<=floor) {
        if(++filter->count>5) filter->value=0;
        return;
    }
    if((raw>=filter->value && raw-filter->value<=1) ||
       (raw<filter->value && filter->value-raw<=1)) {
        filter->count=0;
        return;
    }
    if(++filter->count>10) {
        filter->count=0;
        filter->value=blend(raw,filter->value);
    }
}

u16 adc_filter_value(u8 channel)
{
    if(channel==12) return current_filter.value;
    if(channel==13) return voltage_filter.value;
    return 0;
}
