/* Stream fixture used by the native-instruction differential runner. */
#include <stdio.h>
#include "../adc_filter.c"
static u16 seed_current,seed_voltage;
u16 board_adc(u8 channel) { return channel==12?seed_current:seed_voltage; }
int main(void)
{
    unsigned operation,a,b;
    while(scanf("%u %u %u",&operation,&a,&b)==3) {
        if(operation==0) printf("%u\n",blend((u16)a,(u16)b));
        else if(operation==1) { seed_current=(u16)a;seed_voltage=(u16)b;adc_filter_init(); }
        else if(operation==2) adc_filter_sample((u8)a,(u16)b);
        else if(operation==3) adc_filter_calibration_mode((u8)a);
        else return 2;
        if(operation) printf("%u %u\n",adc_filter_value(12),adc_filter_value(13));
    }
    return 0;
}
