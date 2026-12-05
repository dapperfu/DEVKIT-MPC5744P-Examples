/*
 * adc.h - ADC_1 channel 6 (PE12), the potentiometer of the DEVKIT-MPC5744P.
 */
#ifndef ADC_H_
#define ADC_H_

#include <stdint.h>

#define ADC_BITS  12U                  /* resolution of a result */
#define ADC_MAX   0x0FFFU

void adc_init(void);                   /* calibrate, start continuous conversion */
uint16_t adc_read(void);               /* latest result, 0..ADC_MAX */

#endif /* ADC_H_ */
