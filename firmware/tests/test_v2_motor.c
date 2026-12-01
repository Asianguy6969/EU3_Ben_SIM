#include <stdio.h>
#include <stdlib.h>
#include "../include/eu3.h"
#include "v2_motor_oracle.h"

/* Expected UART words were emitted by the preferred image's independently
   executed native1B6D/1BBB conversion routines. They are not calculated from
   the C conversion or its correction table. No UART hardware is modelled. */
extern u16 motor_target(u8 mode,u16 target);
u8 board_rx(u8 channel,u8 *byte) { (void)channel;(void)byte;return 0; }
u8 board_send(u8 channel,const u8 *data,u8 length)
{ (void)channel;(void)data;(void)length;return 1; }
static unsigned checks;
static void check(u8 mode,u16 input,u16 expected)
{
    u16 actual=motor_target(mode,input);
    ++checks;
    if(actual!=expected) {
        fprintf(stderr,"FAIL mode%u input%u expected%u actual%u\n",mode,input,expected,actual);
        exit(1);
    }
}
int main(void)
{
    unsigned input;
    if(sizeof(u8)!=1 || sizeof(u16)!=2 || sizeof(u32)!=4)return 2;
    for(input=0;input<=100;++input)check(MODE_POWER,(u16)input,expected_power[input]);
    for(input=0;input<=2850;++input)check(MODE_SPEED,(u16)input,expected_speed[input]);
    /* Exercise every representable out-of-range input, including65535,
       independently of the native in-range oracle's numerical coverage. */
    for(input=101;input<=65535U;++input)check(MODE_POWER,(u16)input,expected_power[100]);
    for(input=2851;input<=65535U;++input)check(MODE_SPEED,(u16)input,expected_speed[2850]);
    printf("PASS: preferred-v2 motor target %u assertions, 2952 native oracle points\n",checks);
    return 0;
}
