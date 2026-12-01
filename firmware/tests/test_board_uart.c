#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <HT66F2370.h>
#include "../include/eu3.h"

/* Link the ACTUAL board_ht66f2370.c as a separate translation unit.
 * Assertions observe its public receive API and emulated hardware registers;
 * no copy of its ISR, software ring or overflow logic exists in this test.
 */
#define MOCK_DEFINE(name) volatile unsigned char name;
MOCK_SFR_LIST(MOCK_DEFINE)
#undef MOCK_DEFINE
volatile unsigned char mock_ur1f;
static volatile unsigned char mock_ur2f;
static unsigned checks;
static const char *scenario;
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    fprintf(stderr,"FAIL [%s] line %d: %s\n",scenario,__LINE__,#condition); exit(1); \
} } while (0)

typedef struct {
    unsigned char byte[2], error[2], head, count, status_seen;
    volatile unsigned char data_register, receiver_enabled;
    unsigned reads, status_reads, resets;
} Uart;
static Uart uart[2];
static unsigned char inject_late_uart1, injected;
void uart_isr(void);

static void receive_byte(unsigned char channel,unsigned char value,unsigned char error)
{
    Uart *u=&uart[channel-1];
    unsigned char slot;
    CHECK(channel==1 || channel==2);
    CHECK(u->receiver_enabled && u->count<2);
    slot=(u->head+u->count)&1;
    u->byte[slot]=value; u->error[slot]=error; ++u->count;
    if(channel==1) mock_ur1f=1; else mock_ur2f=1;
}

static void uart2_check_event(void)
{
    if(inject_late_uart1 && !injected && uart[0].reads==1) {
        injected=1;
        receive_byte(1,0x43,0);
    }
}

volatile unsigned char *mock_uart2_request(void)
{
    uart2_check_event();
    return &mock_ur2f;
}

unsigned char mock_rx_ready(unsigned char channel)
{
    if(channel==2) uart2_check_event();
    return uart[channel-1].count!=0;
}

unsigned char mock_uart_status(unsigned char channel)
{
    Uart *u=&uart[channel-1];
    ++u->status_reads; u->status_seen=1;
    return (unsigned char)(0x0b | (u->count ? (4|u->error[u->head]):0));
}

volatile unsigned char *mock_uart_data(unsigned char channel)
{
    Uart *u=&uart[channel-1];
    /* The datasheet requires a status read before the data-register read
     * to clear per-character error flags. This checks that access order. */
    CHECK(u->status_seen && u->count);
    u->status_seen=0; u->data_register=u->byte[u->head];
    u->head^=1; --u->count; ++u->reads;
    return &u->data_register;
}

volatile unsigned char *mock_uart_receiver(unsigned char channel)
{
    Uart *u=&uart[channel-1];
    /* A prior lvalue assignment set RXEN=0. Observe it before the next
     * access, flush the hardware FIFO, and record that reset transition. */
    if(!u->receiver_enabled) {
        ++u->resets; u->head=u->count=u->status_seen=0;
    }
    return &u->receiver_enabled;
}

static void prepare(const char *name)
{
    unsigned char b;
    scenario=name;
    inject_late_uart1=injected=0;
    memset(uart,0,sizeof(uart));
    uart[0].receiver_enabled=uart[1].receiver_enabled=1;
    mock_ur1f=mock_ur2f=0; _emi=1;
    /* Empty any existing software queue through its public interface.
     * A prior overflow causes the first call to discard its queued bytes. */
    while(board_rx(1,&b)) { }
    while(board_rx(2,&b)) { }
}

static void expect_byte(unsigned char channel,unsigned char expected)
{
    unsigned char value=0;
    CHECK(board_rx(channel,&value)); CHECK(value==expected);
}

static void expect_empty(unsigned char channel)
{
    unsigned char value=0xcc;
    CHECK(!board_rx(channel,&value)); CHECK(value==0xcc);
}

static void late_notification(void)
{
    prepare("late UART1 notification while UART2 is serviced");
    receive_byte(1,0x41,0); receive_byte(2,0x42,0);
    inject_late_uart1=1;
    uart_isr();
    CHECK(injected && uart[0].reads==1 && uart[0].count==1);
    /* This fails against the old ISR: its final clear erases the NEW flag. */
    CHECK(mock_ur1f==1);
    CHECK(mock_ur2f==0);
    expect_byte(1,0x41); expect_byte(2,0x42); expect_empty(1);
    /* Invoke the next service explicitly; aggregate MF5F scheduling is not
     * modeled here, so this test makes no timing/re-entry guarantee. */
    uart_isr();
    expect_byte(1,0x43); expect_empty(1);
    CHECK(!uart[0].count && !mock_ur1f);
}

static void drain_hardware_fifo(void)
{
    prepare("drain both two-byte hardware FIFOs");
    receive_byte(1,0x11,0); receive_byte(1,0x12,0);
    receive_byte(2,0x21,0); receive_byte(2,0x22,0);
    uart_isr();
    CHECK(uart[0].reads==2 && uart[1].reads==2);
    CHECK(!uart[0].count && !uart[1].count);
    CHECK(!mock_ur1f && !mock_ur2f);
    expect_byte(1,0x11); expect_byte(1,0x12); expect_empty(1);
    expect_byte(2,0x21); expect_byte(2,0x22); expect_empty(2);
}

static void receive_errors(void)
{
    static const unsigned char errors[]={0x80,0x40,0x20};
    unsigned char channel,index;
    for(channel=1;channel<=2;++channel) for(index=0;index<3;++index) {
        prepare("parity/noise/framing discard and subsequent recovery");
        receive_byte(channel,0x31,0);
        receive_byte(channel,0x32,errors[index]);
        uart_isr();
        CHECK(uart[channel-1].reads==2 && !uart[channel-1].count);
        CHECK(!uart[channel-1].resets);
        /* Error policy discards the incomplete software stream, including
         * the earlier good byte; it must not leak a corrupt partial frame. */
        expect_empty(channel); expect_empty(channel);
        receive_byte(channel,0x33,0); uart_isr();
        expect_byte(channel,0x33); expect_empty(channel);
    }
    for(channel=1;channel<=2;++channel) {
        prepare("overrun resets and re-enables receiver");
        receive_byte(channel,0x71,0x10); receive_byte(channel,0x72,0);
        uart_isr();
        CHECK(uart[channel-1].resets==1);
        CHECK(uart[channel-1].receiver_enabled==1);
        CHECK(!uart[channel-1].count);
        expect_empty(channel);
        receive_byte(channel,0x73,0); uart_isr();
        expect_byte(channel,0x73); expect_empty(channel);
    }
}

static void ring_capacity_and_overflow(void)
{
    unsigned char channel;
    unsigned i,capacity;
    for(channel=1;channel<=2;++channel) {
        prepare("software ring capacity and full-buffer recovery");
        capacity=channel==1 ? 31:127;
        for(i=0;i<capacity;++i) { receive_byte(channel,(unsigned char)i,0); uart_isr(); }
        for(i=0;i<capacity;++i) expect_byte(channel,(unsigned char)i);
        expect_empty(channel);
        /* With no consumer, one extra byte must mark the stream invalid. */
        for(i=0;i<=capacity;++i) { receive_byte(channel,(unsigned char)i,0); uart_isr(); }
        expect_empty(channel); expect_empty(channel);
        CHECK(!uart[channel-1].resets && !uart[channel-1].count);
        receive_byte(channel,0x9b,0); uart_isr();
        expect_byte(channel,0x9b); expect_empty(channel);
    }
}

int main(int argc,char **argv)
{
    const char *which=argc>1 ? argv[1]:"all";
    if(!strcmp(which,"all") || !strcmp(which,"race")) late_notification();
    if(!strcmp(which,"all") || !strcmp(which,"drain")) drain_hardware_fifo();
    if(!strcmp(which,"all") || !strcmp(which,"errors")) receive_errors();
    if(!strcmp(which,"all") || !strcmp(which,"overflow")) ring_capacity_and_overflow();
    if(!checks) { fprintf(stderr,"Unknown test selection: %s\n",which); return 2; }
    printf("PASS: actual board UART ISR (%s), %u assertions\n",which,checks);
    return 0;
}
