/*
 * @file adc.c
 * @brief ADC_1 channel 6, one conversion per request.
 *
 * Reference: MPC5744PRM
 * Revision: 6, 06/2016
 * Section: 44 Analog-to-Digital Converter, p. 1291; 44.3.1 MCR p. 1294;
 *          44.3.3 ISR p. 1298; 44.3.6 IMR p. 1300; 16.2.11 MSCR p. 497
 * Requirement: spec section 7.2, HBC-T016
 * Rationale: One-shot mode with a completion interrupt lets the pot task
 *            block. A continuous scan would be a periodic interrupt.
 * Verification: HBC-T007, HBC-T016
 *
 * Board: SCH-29333 Rev. E1 sheet 9. PE12 is the potentiometer. The
 * silkscreen "ADC_PB4" is not the channel used here.
 */
#include "MPC5744P.h"

#include "adc.h"
#include "board_config.h"
#include "diagnostics.h"

#define ADC_PSR_CPU0      0x8000U
#define ADC_SPIN_LIMIT    1000000UL

static TaskHandle_t adc_task;
static volatile uint16_t adc_sample;

void adc_init(void)
{
    uint32_t spins;

    SIUL2.MSCR[BOARD_PAD_POT].B.APC = 1U;

    /*
     * Reference: MPC5744PRM Rev. 6, calibration sequence in 44.5.
     * The spin is bounded. A failure is recorded and conversion continues.
     */
    ADC_1.MCR.B.PWDN = 1U;
    ADC_1.MCR.B.ADCLKSEL = 0U;
    ADC_1.CALBISTREG.B.TEST_EN = 1U;
    ADC_1.MCR.B.PWDN = 0U;
    spins = 0U;
    while ((ADC_1.CALBISTREG.B.C_T_BUSY != 0U) && (spins < ADC_SPIN_LIMIT)) {
        spins++;
    }
    if ((ADC_1.MSR.B.CALIBRTD == 0U) || (spins >= ADC_SPIN_LIMIT)) {
        diag_adc_cal_fail();
    }

    ADC_1.MCR.B.PWDN = 1U;
    ADC_1.MCR.B.OWREN = 1U;
    ADC_1.MCR.B.MODE = 0U;
    ADC_1.MCR.B.ADCLKSEL = 1U;
    ADC_1.MCR.B.PWDN = 0U;
    ADC_1.NCMR0.B.CH6 = 1U;
    ADC_1.ISR.R = 1UL;
    ADC_1.IMR.B.MSKECH = 1U;

    INTC_0.PSR[BOARD_ADC_EOC_VECTOR].R =
        (uint16_t)(ADC_PSR_CPU0 | BOARD_IRQ_ADC);
}

void adc_bind_task(TaskHandle_t task)
{
    adc_task = task;
}

void adc_start(void)
{
    ADC_1.ISR.R = 1UL;
    ADC_1.MCR.B.NSTART = 1U;
}

uint16_t adc_last_sample(void)
{
    return adc_sample;
}

void adc_eoc_isr(void)
{
    BaseType_t woken;

    woken = pdFALSE;
    adc_sample = (uint16_t)ADC_1.CDR[BOARD_ADC_CHANNEL].B.CDATA;
    ADC_1.ISR.R = 1UL;
    if (adc_task != NULL) {
        vTaskNotifyGiveFromISR(adc_task, &woken);
    }
    portYIELD_FROM_ISR(woken);
}
