#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/eu3.h"
#include "../include/reporting.h"

/* Real storage.c, modeled EEPROM byte writes including interrupted commits. */
Settings settings;
Application application;
u16 rtc_day;
static u8 memory[512];
static int write_allow=-1;
static unsigned checks, cases, writes;
#define CHECK(x) do { ++checks; if(!(x)) { printf("FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
void settings_defaults(void) { memset(&settings,0,sizeof(settings)); }
u8 settings_valid(const Settings *s) { (void)s;return 1; }
u8 board_eeprom_read(u16 a) { CHECK(a<512);return memory[a]; }
u8 board_eeprom_write(u16 a,u8 value)
{
    CHECK(a<512);
    if(write_allow==0) return 0;
    if(write_allow>0) --write_allow;
    memory[a]=value;++writes;return 1;
}
static void fresh(u16 day)
{
    memset(memory,255,sizeof(memory));
    rtc_day=day;write_allow=-1;writes=0;quota_load();
}
static unsigned drain(u8 background)
{
    unsigned total=0;
    while(background ? quota_take_background():quota_take()) {
        ++total;CHECK(total<=REPORT_LIMIT);
    }
    return total;
}
static void consume(unsigned amount)
{
    unsigned i;
    for(i=0;i<amount;++i) CHECK(quota_take());
}
static void learn_date(void)
{
    unsigned before;
    fresh(0);consume(123);rtc_day=100;
    CHECK(drain(0)==REPORT_LIMIT-123);
    CHECK(!quota_take());
    /* The durable binding also works after every old prepaid credit was spent. */
    before=writes;quota_load();CHECK(!quota_take());CHECK(writes==before);
    rtc_day=101;CHECK(drain(0)==REPORT_LIMIT);++cases;
}
static void exhausted_date(void)
{
    unsigned before;
    fresh(0);CHECK(drain(0)==REPORT_LIMIT);
    rtc_day=100;before=writes;CHECK(!quota_take());CHECK(writes==before+13);
    before=writes;CHECK(!quota_take());CHECK(writes==before);
    quota_load();CHECK(!quota_take());
    rtc_day=101;CHECK(drain(0)==REPORT_LIMIT);++cases;

    fresh(0);CHECK(drain(0)==REPORT_LIMIT);
    rtc_day=100;before=writes;CHECK(!quota_take_background());CHECK(writes==before+13);
    quota_load();CHECK(!quota_take_background());CHECK(!quota_take());
    rtc_day=101;
    CHECK(drain(1)==REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    CHECK(drain(0)==CONTROL_REPORT_RESERVE);++cases;
}
static void background_date(void)
{
    fresh(0);CHECK(drain(1)==REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    rtc_day=100;CHECK(!quota_take_background());
    CHECK(drain(0)==CONTROL_REPORT_RESERVE);CHECK(!quota_take());++cases;
    fresh(100);consume(71);rtc_day=0;CHECK(drain(0)==REPORT_LIMIT-71);
    rtc_day=100;CHECK(!quota_take());rtc_day=99;CHECK(!quota_take());
    rtc_day=101;CHECK(drain(0)==REPORT_LIMIT);++cases;
}
static void failed_binding(void)
{
    unsigned cut, before, remaining;
    for(cut=0;cut<=13;++cut) {
        fresh(0);consume(5);rtc_day=100;write_allow=(int)cut;
        before=writes;
        CHECK(quota_take()==(cut==13));
        CHECK(writes==before+cut);
        /* Reboot loses unused prepaid credits; a torn date bind never refills. */
        write_allow=-1;quota_load();remaining=drain(0);
        CHECK(remaining==REPORT_LIMIT-32);
        CHECK(!quota_take());rtc_day=101;CHECK(quota_take());++cases;
    }
    /* With no spendable credit, a failed date bind remains retryable. */
    for(cut=0;cut<13;++cut) {
        fresh(0);CHECK(drain(0)==REPORT_LIMIT);rtc_day=100;write_allow=(int)cut;
        CHECK(!quota_take_background());write_allow=-1;
        CHECK(!quota_take_background());quota_load();CHECK(!quota_take());
        rtc_day=101;CHECK(drain(0)==REPORT_LIMIT);++cases;
    }
    /* Failed date metadata does not consume existing RAM credit. */
    fresh(0);CHECK(quota_take_many(30));rtc_day=100;write_allow=0;
    CHECK(!quota_take());rtc_day=0;CHECK(quota_take_many(2));CHECK(!quota_take());++cases;
}
static void failed_rollover(void)
{
    unsigned cut, before;
    for(cut=0;cut<13;++cut) {
        fresh(100);CHECK(quota_take_many(30));rtc_day=101;write_allow=(int)cut;
        before=writes;CHECK(!quota_take_many(4));CHECK(writes==before+cut);
        rtc_day=100;CHECK(quota_take_many(2));CHECK(!quota_take());
        write_allow=-1;quota_load();rtc_day=101;
        CHECK(drain(0)==REPORT_LIMIT);++cases;
    }
    fresh(100);CHECK(drain(0)==REPORT_LIMIT);rtc_day=101;write_allow=0;
    CHECK(!quota_take_background());rtc_day=100;CHECK(!quota_take());
    write_allow=-1;rtc_day=101;CHECK(drain(1)==REPORT_LIMIT-CONTROL_REPORT_RESERVE);
    CHECK(drain(0)==CONTROL_REPORT_RESERVE);++cases;
}
static void reboot_bound(void)
{
    unsigned total, previous;
    fresh(100);consume(1000);total=1000;quota_load();total+=drain(0);
    CHECK(total<=REPORT_LIMIT && total>=REPORT_LIMIT-31);
    previous=writes;quota_load();CHECK(!quota_take());CHECK(writes==previous);++cases;
    /* Fresh erased storage must not reuse the previous test's static ledger. */
    fresh(0);CHECK(drain(0)==REPORT_LIMIT);++cases;
    fresh(0);rtc_day=100;previous=writes;
    CHECK(!quota_take_many(0));CHECK(!quota_take_many(33));CHECK(writes==previous);++cases;
}
int main(int argc,char **argv)
{
    if(argc==1) {
        learn_date();exhausted_date();background_date();failed_binding();failed_rollover();reboot_bound();
    } else if(!strcmp(argv[1],"learn")) learn_date();
    else if(!strcmp(argv[1],"exhausted")) exhausted_date();
    else if(!strcmp(argv[1],"background")) background_date();
    else if(!strcmp(argv[1],"binding_failures")) failed_binding();
    else if(!strcmp(argv[1],"rollover_failures")) failed_rollover();
    else if(!strcmp(argv[1],"reboot")) reboot_bound();
    else return 2;
    printf("PASS %u cases, %u checks; cap=%u reserve=%u\n",cases,checks,REPORT_LIMIT,CONTROL_REPORT_RESERVE);
    return 0;
}
