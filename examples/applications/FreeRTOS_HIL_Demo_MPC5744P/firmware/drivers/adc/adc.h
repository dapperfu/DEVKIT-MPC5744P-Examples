/* adc.h - ADC_0 and ADC_1: one-shot chains with an end-of-chain interrupt */
#ifndef ADC_H
#define ADC_H

#include <stdint.h>

#define ADC_LOOPS 3U
#define ADC_FULL  4096.0f

typedef struct {
    volatile uint16_t raw[ADC_LOOPS];   /* AN11, AN12, AN13 */
    volatile uint16_t aux;              /* ADC_0: PE7; ADC_1: RV1 */
    volatile uint32_t chains;
    volatile uint32_t time;             /* STM counts, start to handler */
} adc_result_t;

extern adc_result_t adc_result[2];

void adc_init(uint8_t sample_clocks);
void adc_start(void);                   /* one chain on each ADC */
void adc_ctu_mode(uint32_t on);         /* ADC_0 takes CTU_0 commands */
void adc0_isr(void);                    /* vector 496 */
void adc1_isr(void);                    /* vector 500 */

#endif
