/*
 * adc.c - ADC_1 channel 6 (PE12), the potentiometer of the DEVKIT-MPC5744P.
 *
 * ADC set-up as in the ADC_MPC5744P example: continuous scan of one channel.
 */
#include "MPC5744P.h"
#include "project.h"
#include "adc.h"

void adc_init(void)
{
    MC_CGM.AC0_SC.B.SELCTL = 2;        /* ADC clock source: PLL0_PHI */
    MC_CGM.AC0_DC2.R = 0x80040000;     /* enable ADC_CLK, divide by 5 */

    SIUL2.MSCR[PE12].B.APC = 1;        /* PE12: analog pad, ADC1_AN6 */
    ADC_1.NCMR0.B.CH6 = 1;             /* channel 6 in the normal chain */

    /* Calibration, steps from the reference manual */
    ADC_1.MCR.B.PWDN = 1;
    ADC_1.MCR.B.ADCLKSEL = 0;          /* half clock for calibration */
    ADC_1.CALBISTREG.B.TEST_EN = 1;
    ADC_1.MCR.B.PWDN = 0;
    while (ADC_1.CALBISTREG.B.C_T_BUSY) {}

    ADC_1.MCR.B.PWDN = 1;
    ADC_1.MCR.B.OWREN = 1;             /* new results overwrite old ones */
    ADC_1.MCR.B.MODE = 1;              /* scan mode: convert continuously */
    ADC_1.MCR.B.ADCLKSEL = 1;
    ADC_1.MCR.B.PWDN = 0;
    ADC_1.MCR.B.NSTART = 1;            /* start */
}

uint16_t adc_read(void)
{
    return (uint16_t)(ADC_1.CDR[6].B.CDATA & ADC_MAX);
}
