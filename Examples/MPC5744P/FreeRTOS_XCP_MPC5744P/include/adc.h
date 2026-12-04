/*
 * adc.h - ADC_1 channel 6 (PE12), the potentiometer of the DEVKIT-MPC5744P,
 * and the RGB LED that shows its value.
 */
#ifndef ADC_H_
#define ADC_H_

#include <stdint.h>

#define ADC_MAX    0x0FFFU             /* 12 bit result */

void adc_init(void);                   /* calibrate, start continuous conversion */
uint16_t adc_read(void);               /* latest result, 0..ADC_MAX */

void led_init(void);
void led_set(uint8_t color);           /* LED_RED | LED_GREEN | LED_BLUE */
uint8_t led_color_from_adc(uint16_t raw);

#endif /* ADC_H_ */
