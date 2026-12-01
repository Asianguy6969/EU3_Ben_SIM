#ifndef EU3_ADC_FILTER_H
#define EU3_ADC_FILTER_H
#include "eu3.h"
/* AN12=current, AN13=voltage. Init performs the native one-sample seed.
   Call sample at the recovered phase cadence; value is a filtered ADC count. */
void adc_filter_init(void);
void adc_filter_sample(u8 channel, u16 raw);
u16 adc_filter_value(u8 channel);
void adc_filter_calibration_mode(u8 enabled);
#endif
