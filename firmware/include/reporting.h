#ifndef EU3_REPORTING_H
#define EU3_REPORTING_H
#include "eu3.h"
/* Each individual DP is charged, even when several DPs share a UART frame. */
#define REPORT_LIMIT 3200
#define CONTROL_REPORT_RESERVE 1000
#define LIVE_REPORT_SECONDS 300
#define FAST_REPORT_SECONDS 5
#define FAST_WINDOW_SECONDS 30 /* Finite unknown-network control lease only. */
/* Change-driven reports share an early-report pool; controls never use it. */
#define FAST_REPORT_CREDITS 30
#define FAST_REFILL_SECONDS 180
/* Raw DP units: centiamps, decivolts, deciwatts, RPM and percentagepoints. */
#define LIVE_CURRENT_FLOOR 10
#define LIVE_CURRENT_PERCENT 10
#define LIVE_VOLTAGE_FLOOR 20
#define LIVE_VOLTAGE_PERCENT 2
#define LIVE_POWER_FLOOR 50
#define LIVE_POWER_PERCENT 10
#define LIVE_RPM_FLOOR 50
#define LIVE_RPM_PERCENT 3
#define LIVE_LEVEL_POINTS 5
#define ENERGY_REPORT_SECONDS 600
#define DP_RETRY_SECONDS 60
#define NETWORK_PROBE_SECONDS 5
#define NETWORK_PROBE_ATTEMPTS 2
extern u16 rtc_day;
extern u32 energy_ws10, energy_pending_wh;
extern u8 energy_uncertain;
u8 quota_take(void);
u8 quota_take_many(u8 count);
u8 quota_take_background(void);
void quota_load(void);
void energy_load(void);
u8 energy_save(void);
u16 crc16_update(u16 crc, u8 b);
#endif
