#ifndef EU3_H
#define EU3_H
/* Native C firmware, HT66F2370. No Python interpreter is used on the MCU. */
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned long u32;
typedef signed long s32;

#define MODE_POWER 0
#define MODE_SPEED 1
#define INPUT_OFF 0
#define INPUT_DIO 1
#define INPUT_VOLTAGE 2
#define INPUT_CURRENT 3
#define SELECT_STOP 0
#define SELECT_AUTO 4
#define STOP_CLOSED 0
#define STOP_OPEN 1
#define STOP_DISABLED 2
#define DP_BOOL 1
#define DP_VALUE 2
#define DP_STRING 3
#define DP_ENUM 4
#define KEY_STOP 0
#define KEY_1 1
#define KEY_2 2
#define KEY_3 3
#define KEY_SET 4
#define KEY_OK 5
#define KEY_DOWN 6
#define KEY_UP 7

typedef struct {
    u16 target, start, end;
    u8 enabled;
} Schedule;
typedef struct {
    u16 preset[2][3]; /* indexed by Tuya mode: power=0, speed=1 */
    u16 prime_target[2];
    u8 prime_minutes[2];
    Schedule schedule[2][3];
    u8 mode, input, stop_contact, analog_enabled;
    u8 selected, dio_latched;
} Settings;
typedef struct {
    u16 rpm, current_ca, voltage_dv, power_percent;
    u32 power_dw;
    u16 driver_status, raw_fault;
    u8 fault, online, running;
} Telemetry;
typedef struct {
    u16 minute, analog_mv, analog_ua, target, prime_seconds;
    u8 clock_valid, dio, paused, active_schedule, external_stop;
    u8 settings_dirty, clock_dirty, pairing_request, factory_request;
    u8 ui_exit_request; /* Preferred APP-mode change closes local setup. */
    u8 ui_wake_request; /* Accepted app control wakes the existing screen. */
    u8 motor_requested;
} Application;
extern Settings settings;
extern Telemetry telemetry;
extern Application application;
extern u8 clock_report_pending; /* One-shot report event for an explicit clock edit. */

u16 clamp16(u16 value, u16 lo, u16 hi);
void settings_defaults(void);
u8 settings_valid(const Settings *s);
u8 dp_type(u8 id);
u8 dp_get(u8 id, u32 *value);
u8 dp_set(u8 id, u8 type, u32 value);
void app_select(u8 selection);
void app_set_input(u8 input);
void app_set_local_mode(u8 mode);
void app_set_analog_enabled(u8 enabled);
void app_set_menu_hold(u8 enabled);
void app_init(void);
void app_stop(u8 exit_auto);
void app_resume(void);
void app_inputs(u8 contacts, u16 millivolts, u16 microamps);
void app_contacts(u8 contacts); /* Raw closed-contact bits, one call per4ms. */
void app_reset_contact_cache(void);
void app_inputs_raw(u8 contacts, u16 voltage_adc, u16 current_adc);
void app_evaluate(void);
void app_second(void);
u8 schedule_contains(u16 now, u16 start, u16 end);

/* Platform and protocol services are implemented in the other .c files. */
void board_init(void);
u16 board_ticks(void); /* one tick = 4 ms, modulo 65536 */
void board_idle(void);
u8 board_rx(u8 channel, u8 *byte);
u8 board_send(u8 channel, const u8 *data, u8 length);
u8 board_keys(void);
u8 board_contacts(void);
u16 board_adc(u8 channel);
void board_display(const u8 *segments, u8 leds);
u8 board_eeprom_read(u16 address);
u8 board_eeprom_write(u16 address, u8 value);
u8 board_i2c_read(u8 reg, u8 *data, u8 length);
u8 board_i2c_write(u8 reg, const u8 *data, u8 length);
void storage_load(void);
void storage_service(void);
void rtc_init(void);
void rtc_second(void);
u8 rtc_set_minute(u16 minute);
/* Binary YY, month, day, hour, minute, second, weekday (Mon=1..Sun=7). */
u8 rtc_set_datetime(const u8 *time);
void motor_init(void);
void motor_service(void);
void motor_tick20(void);
void tuya_init(void);
void tuya_service(void);
void tuya_second(void);
void tuya_pair(void);
void tuya_factory_reset(void);
void ui_init(void);
void ui_boot(void); /* Display-only startup banner; does not reset settings. */
void ui_tick20(u8 keys);
void ui_second(void);
void ui_pairing_status(u8 network_state); /* Validated Tuya network status. */

#endif
