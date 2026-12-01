#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/eu3.h"

Application application;
extern u16 rtc_day;
static u8 rtc_mem[64];
static unsigned checks, calls, fail_call, reads, writes;
static u8 partial_write;
#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while(0)

u8 board_i2c_read(u8 reg,u8 *p,u8 length)
{
    ++calls; ++reads;
    CHECK((unsigned)reg+length<=64);
    if(calls==fail_call) return 0;
    memcpy(p,rtc_mem+reg,length); return 1;
}
u8 board_i2c_write(u8 reg,const u8 *p,u8 length)
{
    ++calls; ++writes;
    CHECK((unsigned)reg+length<=64);
    if(calls==fail_call) {
        if(partial_write && length>1) memcpy(rtc_mem+reg,p,length/2);
        return 0;
    }
    memcpy(rtc_mem+reg,p,length); return 1;
}
static void fresh(void)
{
    memset(&application,0,sizeof(application)); memset(rtc_mem,0,sizeof(rtc_mem));
    rtc_mem[0x10]=0x10; rtc_mem[0x11]=0x20; rtc_mem[0x12]=0x09;
    rtc_mem[0x13]=0x08; rtc_mem[0x14]=0x25; rtc_mem[0x15]=0x11; rtc_mem[0x16]=0x26;
    rtc_mem[0x1f]=0x20; calls=reads=writes=fail_call=0; partial_write=0;
    rtc_init();
    CHECK(application.clock_valid && application.minute==560);
    CHECK(rtc_day==((26<<9)|(11<<5)|25));
    CHECK((rtc_mem[0x1f]&0x30)==0x10); /* CR2032 charging stays disabled. */
    calls=reads=writes=0;
}
static void valid_cases(void)
{
    static const u8 cases[][7]={
        {0,1,1,0,0,0,6}, {0,2,29,23,59,59,2}, {4,2,29,12,34,56,7},
        {24,2,29,10,11,12,4}, {26,11,23,1,2,3,1}, {26,11,24,1,2,3,2},
        {26,11,25,1,2,3,3}, {26,11,26,1,2,3,4}, {26,11,27,1,2,3,5},
        {26,11,28,1,2,3,6}, {26,11,29,1,2,3,7}, {99,12,31,23,59,59,4}
    };
    static const u8 expected_week[]={64,4,1,16,2,4,8,16,32,64,1,16};
    unsigned i;
    for(i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        fresh(); rtc_mem[0x1d]=0xb7; rtc_mem[0x1e]=0xa9;
        application.clock_dirty=1;
        CHECK(rtc_set_datetime(cases[i]));
        CHECK(calls==6 && reads==2 && writes==4);
        CHECK(rtc_mem[0x13]==expected_week[i]);
        CHECK(rtc_mem[0x1e]==0x29 && rtc_mem[0x1d]==0xb5);
        CHECK(rtc_mem[0x1f]==0x10);
        CHECK(application.minute==(u16)cases[i][3]*60+cases[i][4]);
        CHECK(application.clock_valid && !application.clock_dirty);
        CHECK(rtc_day==((u16)cases[i][0]<<9 | (u16)cases[i][1]<<5 | cases[i][2]));
        rtc_second(); CHECK(application.clock_valid);
        CHECK(application.minute==(u16)cases[i][3]*60+cases[i][4]);
    }
    fresh(); CHECK(rtc_set_datetime(cases[1]));
    CHECK(rtc_mem[0x10]==0x59 && rtc_mem[0x11]==0x59 && rtc_mem[0x12]==0x23);
    CHECK(rtc_mem[0x14]==0x29 && rtc_mem[0x15]==0x02 && rtc_mem[0x16]==0x00);
}
static void invalid_cases(void)
{
    static const u8 bad[][7]={
        {100,1,1,0,0,0,1}, {26,0,1,0,0,0,1}, {26,13,1,0,0,0,1},
        {26,11,0,0,0,0,1}, {26,11,31,0,0,0,1}, {26,2,29,0,0,0,1},
        {0,2,30,0,0,0,1}, {26,1,32,0,0,0,1}, {26,11,25,24,0,0,3},
        {26,11,25,0,60,0,3}, {26,11,25,0,0,60,3}, {26,11,25,0,0,0,0},
        {26,11,25,0,0,0,8}, {26,11,25,0,0,0,2}
    };
    u8 before[64]; unsigned i;
    fresh(); memcpy(before,rtc_mem,sizeof(before));
    CHECK(!rtc_set_datetime(0));
    for(i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        CHECK(!rtc_set_datetime(bad[i])); CHECK(calls==0);
        CHECK(!memcmp(before,rtc_mem,sizeof(before)));
        CHECK(application.clock_valid && application.minute==560);
    }
}
static void failure_cases(void)
{
    static const u8 time[]={24,2,29,23,59,58,4};
    unsigned point, before;
    for(point=1;point<=6;++point) {
        fresh(); rtc_mem[0x1d]=2; fail_call=point; partial_write=1;
        CHECK(!rtc_set_datetime(time));
        if(point==1) {
            CHECK(writes==0 && application.clock_valid && application.minute==560);
        } else {
            CHECK(!application.clock_valid && !rtc_day);
            if(point!=4) CHECK(!(rtc_mem[0x1e]&0x40));
            before=calls; rtc_second();
            CHECK(calls==before && !application.clock_valid && !rtc_day);
        }
        fail_call=0; CHECK(rtc_set_datetime(time));
        CHECK(application.clock_valid && application.minute==1439);
        CHECK(!(rtc_mem[0x1e]&0x40) && !(rtc_mem[0x1d]&2));
    }
    /* A failed flag read must not claim a manual clock write succeeded. */
    fresh(); fail_call=6; CHECK(!rtc_set_minute(70));
    fail_call=0; CHECK(rtc_set_minute(70)); rtc_second();
    CHECK(application.clock_valid && application.minute==70);
    /* Local manual correction can recover after a partial startup write. */
    fresh(); fail_call=3; partial_write=1; CHECK(!rtc_set_datetime(time));
    fail_call=0; application.minute=300; application.clock_dirty=1;
    rtc_second(); CHECK(application.clock_valid && !application.clock_dirty && application.minute==300);
}
int main(void)
{
    valid_cases(); invalid_cases(); failure_cases();
    printf("RTC date/time checks: %u passed\n",checks); return 0;
}
