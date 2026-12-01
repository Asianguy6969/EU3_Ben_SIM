#include "include/eu3.h"
#include "include/adc_filter.h"

void main(void)
{
    u16 last, now, last_adc, last_analog, last_contacts, elapsed;
    u8 count=0, adc_phase=0;
    board_init();
    adc_filter_init();
    app_init();
    rtc_init();
    storage_load();
    motor_init(); tuya_init(); ui_init(); ui_boot();
    last=last_adc=last_analog=last_contacts=board_ticks();
    /* Native countdowns begin at zero: first events at the next tick,
       followed by the normal13/25-tick intervals. Startup seeded both ADCs. */
    last_adc-=12; last_analog-=24;
    for(;;) {
        board_idle();
        motor_service(); tuya_service();
        now=board_ticks();
        /* Preferred3306 owns the digital input latch/debounce. Service
           once per observed4ms tick; missed ticks do not invent samples. */
        if(now!=last_contacts) {
            last_contacts=now;
            app_contacts(board_contacts());
        }
        /* Preferred6CAB: a13-tick event visits AN12, AN13, then idle.
           Coalesce missed flag events; do not fabricate a burst of samples. */
        elapsed=(u16)(now-last_adc);
        if(elapsed>=13) {
            last_adc+=(elapsed/13)*13;
            if(adc_phase==0) adc_filter_sample(12,board_adc(12));
            else if(adc_phase==1) adc_filter_sample(13,board_adc(13));
            adc_phase=(adc_phase+1)%3;
        }
        /* Preferred7411..7418 applies calibrated analogue demand every100ms. */
        elapsed=(u16)(now-last_analog);
        if(elapsed>=25) {
            last_analog+=(elapsed/25)*25;
            app_inputs_raw(0,adc_filter_value(13),adc_filter_value(12));
        }
        if((u16)(now-last)<5) continue;
        last+=5; /* 20ms work loop; timer ISR maintains display scanning. */
        ui_tick20(board_keys()); motor_tick20(); storage_service();
        if(application.pairing_request) { tuya_pair(); application.pairing_request=0; }
        if(application.factory_request) {
            application.factory_request=0; application.settings_dirty=1; tuya_factory_reset();
        }
        if(++count==50) {
            count=0; rtc_second(); app_second(); ui_second(); tuya_second();
        }
    }
}
