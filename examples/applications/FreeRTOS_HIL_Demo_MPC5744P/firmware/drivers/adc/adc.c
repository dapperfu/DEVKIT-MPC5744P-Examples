/* adc.c - ADC_0 and ADC_1: one-shot chains with an end-of-chain interrupt.
 * Implements: HIL-SRS-006 */
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "adc.h"

#define CHAIN_LOOPS  (7UL << ADC_CH_FIRST)
#define ISR_ECH      1U

adc_result_t adc_result[2];
static volatile uint32_t started[2];

static void init_one(volatile struct ADC_tag *adc, uint32_t aux, uint8_t clocks)
{
    /* Calibration at half clock, as in Buttons_Pot_CAN_MPC5744P */
    adc->MCR.B.PWDN = 1U;
    adc->MCR.B.ADCLKSEL = 0U;
    adc->CALBISTREG.B.TEST_EN = 1U;
    adc->MCR.B.PWDN = 0U;
    while (adc->CALBISTREG.B.C_T_BUSY) {
    }
    adc->MCR.B.PWDN = 1U;
    adc->MCR.B.ADCLKSEL = 1U;
    adc->MCR.B.OWREN = 1U;
    adc->MCR.B.MODE = 0U;               /* one shot */
    adc->CTR0.R = clocks;               /* INPSAMP: the RC source is slow */
    adc->NCMR0.R = CHAIN_LOOPS | (1UL << aux);
    adc->ISR.R = 0x1FU;
    adc->IMR.R = ISR_ECH;
    adc->MCR.B.PWDN = 0U;
}

void adc_init(uint8_t sample_clocks)
{
    pad_analog(PAD_ADC_A);
    pad_analog(PAD_ADC_B);
    pad_analog(PAD_ADC_C);
    pad_analog(PAD_POT);
    init_one(&ADC_0, ADC0_CH_GND, sample_clocks);
    init_one(&ADC_1, ADC1_CH_POT, sample_clocks);
    irq_enable(496U, 3U);
    irq_enable(500U, 3U);
}

/* ADC_1 follows when ADC_0 is done: two converters that sample a shared
 * channel at the same time have no guaranteed accuracy (MPC5744P data sheet
 * Rev. 6.1, note under Table 27). */
static void start(volatile struct ADC_tag *adc, uint32_t n)
{
    started[n] = stm_now();
    adc->MCR.B.NSTART = 1U;
}

void adc_start(void)
{
    if (ADC_0.MCR.B.CTUEN == 0U) {
        start(&ADC_0, 0U);
    } else {
        start(&ADC_1, 1U);
    }
}

void adc_ctu_mode(uint32_t on)
{
    ADC_0.MCR.B.CTUEN = (on != 0U) ? 1U : 0U;
}

static void finish(volatile struct ADC_tag *adc, uint32_t n, uint32_t aux)
{
    adc_result_t *r = &adc_result[n];
    uint32_t i;

    adc->ISR.R = 0x1FU;
    for (i = 0U; i < ADC_LOOPS; i++) {
        r->raw[i] = (uint16_t)(adc->CDR[ADC_CH_FIRST + i].R & 0xFFFU);
    }
    r->aux = (uint16_t)(adc->CDR[aux].R & 0xFFFU);
    r->time = stm_now() - started[n];
    r->chains++;
}

void adc0_isr(void)
{
    finish(&ADC_0, 0U, ADC0_CH_GND);
    start(&ADC_1, 1U);
}

void adc1_isr(void)
{
    finish(&ADC_1, 1U, ADC1_CH_POT);
}
