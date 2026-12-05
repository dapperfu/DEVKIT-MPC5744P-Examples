/*
 * io.c - the potentiometer (ADC_1 channel 6, PE12), the two user buttons
 * (SW1 PF12, SW2 PF13) and the RGB LED (PC11, PC12, PC13) of the
 * DEVKIT-MPC5744P.
 *
 * ADC set-up as in the ADC_MPC5744P example: continuous scan of one channel.
 */
#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "io.h"

#define BUTTON_COUNT  2U

static const uint8_t button_pin[BUTTON_COUNT] = { PF12, PF13 };

static uint8_t debounced;                  /* IO_SW1 | IO_SW2 */
static uint8_t differ_ms[BUTTON_COUNT];    /* samples that differ from debounced */

static void adc_init(void)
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

void io_init(void)
{
    uint8_t i;

    SIUL2.GPDO[PC11].R = 1;            /* off: the LEDs are active low */
    SIUL2.GPDO[PC12].R = 1;
    SIUL2.GPDO[PC13].R = 1;
    SIUL2.MSCR[PC11].B.OBE = 1;
    SIUL2.MSCR[PC12].B.OBE = 1;
    SIUL2.MSCR[PC13].B.OBE = 1;

    for (i = 0; i < BUTTON_COUNT; i++) {
        SIUL2.MSCR[button_pin[i]].B.SSS = 0;   /* GPIO */
        SIUL2.MSCR[button_pin[i]].B.OBE = 0;
        SIUL2.MSCR[button_pin[i]].B.IBE = 1;   /* input */
    }

    adc_init();
}

uint16_t io_pot(void)
{
    return (uint16_t)(ADC_1.CDR[6].B.CDATA & ADC_MAX);
}

uint8_t io_buttons_raw(void)
{
    uint8_t bits = 0;
    uint8_t i;

    for (i = 0; i < BUTTON_COUNT; i++) {
        if (SIUL2.GPDI[button_pin[i]].R & 1U) {    /* a pressed button reads 1 */
            bits |= (uint8_t)(1U << i);
        }
    }
    return bits;
}

uint8_t io_debounce(uint8_t raw)
{
    uint8_t i;
    uint8_t mask;

    for (i = 0; i < BUTTON_COUNT; i++) {
        mask = (uint8_t)(1U << i);
        if (((raw ^ debounced) & mask) == 0U) {
            differ_ms[i] = 0;
        } else if (++differ_ms[i] >= IO_DEBOUNCE_MS) {
            debounced ^= mask;
            differ_ms[i] = 0;
        }
    }
    return debounced;
}

void io_leds(uint8_t color)
{
    SIUL2.GPDO[PC11].R = (color & LED_RED) ? 0 : 1;
    SIUL2.GPDO[PC12].R = (color & LED_GREEN) ? 0 : 1;
    SIUL2.GPDO[PC13].R = (color & LED_BLUE) ? 0 : 1;
}
