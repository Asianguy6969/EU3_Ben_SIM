#include "include/eu3.h"

/* r3.04: frame builder 1B42, checksum 1B1A, request table 1D0B-1DBF,
 * response decoder 2000-22CB. UART1 connects to the existing main board.
 * App 3 register meanings and command 07 are specific to this product.
 */
/* r3.04 initial state 11 (70B0) continuously uses command 03/07 and the
 * multiplexed response tags. Its separate register/PFC service states
 * are not part of the supplied menu. Do not mix unscaled diagnostic
 * register values into the normal telemetry stream. */
static const u8 fault_codes[14] = {1,2,3,4,7,8,11,13,16,22,51,60,63,66};
static u8 receive[8], used, pending, command, timeout, gap, offline_ticks;
static u8 link_fault;

u16 motor_checksum(const u8 *p)
{
    u16 total=0;
    u8 i;
    for (i=0;i<6;i+=2) total += (u16)p[i] | ((u16)p[i+1]<<8);
    return (u16)(0-total);
}

void motor_frame(u8 *p, u8 cmd, u16 w0, u16 w1)
{
    u16 sum;
    p[0]=1; p[1]=cmd; p[2]=(u8)w0; p[3]=(u8)(w0>>8);
    p[4]=(u8)w1; p[5]=(u8)(w1>>8);
    sum=motor_checksum(p); p[6]=(u8)sum; p[7]=(u8)(sum>>8);
}

/* Native1B6D/1BBB uses three-byte floating point. These input corrections
   preserve its integer UART result without linking a second float runtime.
   Exhaustive oracle: analysis/preferred-v2/motor_numeric_oracle.json,
   selected MTP SHA2560ef5aa4b...20c8; all224 differences are exactly +1. */
static const u16 power_round_up[]={53,54,59,65,71,77,78};
static const u16 speed_round_up[]={
    304,398,445,492,539,561,586,608,630,633,727,774,796,821,843,865,
    868,887,890,915,937,962,984,1009,1031,1053,1056,1078,1100,1103,
    1122,1125,1147,1150,1169,1172,1191,1194,1197,1216,1219,1238,
    1241,1244,1260,1263,1266,1385,1432,1454,1479,1501,1523,1526,
    1548,1570,1573,1592,1595,1617,1620,1639,1642,1661,1664,1667,
    1686,1689,1708,1711,1714,1730,1733,1736,1752,1755,1758,1761,
    1774,1777,1780,1783,1805,1808,1830,1852,1855,1874,1877,1899,
    1902,1921,1924,1943,1946,1949,1968,1971,1990,1993,1996,2015,
    2018,2037,2040,2043,2059,2062,2065,2084,2087,2090,2106,2109,
    2112,2128,2131,2134,2137,2153,2156,2159,2175,2178,2181,2184,
    2197,2200,2203,2206,2222,2225,2228,2231,2244,2247,2250,2253,
    2266,2269,2272,2275,2278,2291,2294,2297,2300,2313,2316,2319,
    2322,2325,2335,2338,2341,2344,2347,2360,2363,2366,2369,2372,
    2382,2385,2388,2391,2394,2404,2407,2410,2413,2416,2419,2429,
    2432,2435,2438,2441,2451,2454,2457,2460,2463,2466,2473,2476,
    2479,2482,2485,2488,2498,2501,2504,2507,2510,2513,2520,2523,
    2526,2529,2532,2535,2542,2545,2548,2551,2554,2557,2560,2654,
    2701,2748,2770,2795,2817,2839,2842
};
static u8 target_round_up(u16 target, const u16 *table, u8 count)
{
    u8 low=0, high=count, mid;
    while(low<high) {
        mid=low+(high-low)/2;
        if(table[mid]<target) low=mid+1;
        else high=mid;
    }
    return low<count && table[low]==target;
}
u16 motor_target(u8 mode, u16 target)
{
    if (mode==MODE_SPEED) {
        target=clamp16(target,0,2850);
        return (u16)((u32)target*16383UL/3500UL)+target_round_up(target,speed_round_up,217);
    }
    target=clamp16(target,0,100);
    return (u16)((u32)target*16383UL/100UL)+target_round_up(target,power_round_up,7);
}

static void set_fault(u16 code)
{
    u8 i;
    if (!code) { telemetry.fault=0; return; }
    telemetry.fault=255;
    for (i=0;i<14;++i) if (fault_codes[i]==code) { telemetry.fault=i+1; break; }
}

static void response(void)
{
    u16 w0=(u16)receive[2]|((u16)receive[3]<<8);
    u16 w1=(u16)receive[4]|((u16)receive[5]<<8);
    u8 tag;
    /* r3.04 1F5B-1F86 / 2000-201F accepts a fixed eight-byte frame by its
       NONZERO additive checksum, then refreshes link activity. The normal
       telemetry decoder is selected by local state11, not reply address or
       command bytes. In particular, do not invent an 87h reply requirement
       for this product's custom07h power request. See motor_service below. */
    pending=0; offline_ticks=0; telemetry.online=1;
    if(link_fault) { telemetry.fault=0; link_fault=0; }
    if (command==3 || command==7) {
        telemetry.driver_status=w0&255;
        tag=(u8)(w0>>8);
        switch (tag) {
        case 1:
            telemetry.power_dw=(u32)w1*46403UL/65536UL;
            telemetry.power_percent=clamp16((u16)(telemetry.power_dw/100),0,100);
            set_fault(0); break;
        case 2: telemetry.voltage_dv=(u16)(w1+(u32)w1*40573UL/65536UL); break;
        case 3: telemetry.current_ca=(u16)((u32)w1*37129UL/262144UL); break;
        case 4: break; /* Temperature, retained by driver; no temperature DP. */
        case 5: set_fault(w1); break;
        default:
            telemetry.rpm=(w1&0x8000) ? 0 : (u16)((u32)w1*3500UL/16383UL);
            break;
        }
        telemetry.running = telemetry.rpm>0 && telemetry.driver_status!=5 &&
            !(telemetry.driver_status>=10 && telemetry.driver_status<=13);
    }
    app_evaluate();
}

void motor_init(void)
{
    used=pending=timeout=gap=offline_ticks=0;
    telemetry.online=0; telemetry.running=0;
    link_fault=0;
    command=settings.mode==MODE_SPEED ? 3:7;
}

void motor_tick20(void)
{
    if (gap) --gap;
    if (offline_ticks<255) ++offline_ticks;
    if (offline_ticks>=100) {
        telemetry.online=0; telemetry.running=0; telemetry.rpm=0;
        telemetry.power_dw=0; telemetry.fault=14; /* E66, link unavailable. */
        link_fault=1;
        app_evaluate();
    }
    if (pending && ++timeout>=15) { pending=0; used=0; }
}

void motor_service(void)
{
    u8 b, p[8];
    u16 target, checksum;
    while (board_rx(1,&b)) {
        receive[used++]=b;
        if (used==8) {
            checksum=motor_checksum(receive);
            /* The nonzero rule is part of r3.04's validation, not merely an
               optimisation: an all-zero stream must never look like a driver. */
            if (checksum && checksum==((u16)receive[6]|((u16)receive[7]<<8))) response();
            /* r3.04 resets its count at1F83 before checking the whole frame.
               Do not scan overlapping checksum windows: a rotated portion
               of a rejected packet could otherwise appear to be valid. */
            used=0;
        }
    }
    if (pending || gap) return;
    /* Discard an incomplete old response before the next request, matching
       the original poll boundary at1F8F-1FAB. Timeout also resets partials. */
    used=0;
    target=motor_target(settings.mode,application.target);
    /* r3.04 1D55-1D8D selects 03/07 and converts the current target in
       the normal polling path. It does not insert a zero-target exchange
       solely because Speed/Power changed. Real stops/faults still set0. */
    command=settings.mode==MODE_SPEED ? 3 : 7;
    motor_frame(p,command,0,target);
    if (board_send(1,p,8)) { pending=1; timeout=0; gap=5; }
}
