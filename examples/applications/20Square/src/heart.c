/*
 * heart.c - the board smoke test on the RGB LED D7: red beats like a
 * heart at 1 Hz; blue's brightness follows the potentiometer RV1 (ADC_1
 * channel 6, PE12), lit sq_pot_duty() ms of every 10 ms.
 *
 * Both LEDs are a function of the millisecond count (sq_heart_lit,
 * sq_pot_lit), so a late release cannot shift them.
 *
 * Implements: SQ-LED-001, SQ-LED-003, SQ-LED-004, SQ-PIT-003
 * MPC5744PRM Rev. 6: 16.2.11 SIUL2_MSCRn (OBE, APC); 16.2.13 SIUL2_GPDOn;
 * chapter 39 (SAR ADC: calibration, scan mode); chapter 44 (PIT).
 * SCH-29333 Rev. E1 sheet 9: D7, active low; RV1 on PE12. ADC set-up as
 * in Buttons_Pot_CAN_MPC5744P.
 */
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "sq_config.h"
#include "sq_heart.h"
#include "sq_heart_math.h"

static StaticTask_t heart_tcb;
static StackType_t heart_stack[SQ_TASK_STACK_WORDS];
static uint32_t poll_ms;

/* The potentiometer and blue's duty, for a debugger */
volatile uint32_t sq_pot_raw;
volatile uint32_t sq_pot_duty_ms;

/* ADC_1 converts channel 6 continuously; ADC_1's clock is on (clock.c) */
static void pot_adc_init(void)
{
    MC_CGM.AC0_DC2.R = 0x80040000UL;   /* ADC_CLK on: PLL0 / 5 (AC0_SC, clock.c) */

    SIUL2.MSCR[SQ_POT_PAD].B.APC = 1U; /* analog pad */
    ADC_1.NCMR0.B.CH6 = 1U;            /* channel 6 in the normal chain */

    /* Calibration */
    ADC_1.MCR.B.PWDN = 1U;
    ADC_1.MCR.B.ADCLKSEL = 0U;         /* half clock for calibration */
    ADC_1.CALBISTREG.B.TEST_EN = 1U;
    ADC_1.MCR.B.PWDN = 0U;
    while (ADC_1.CALBISTREG.B.C_T_BUSY != 0U) {
    }

    ADC_1.MCR.B.PWDN = 1U;
    ADC_1.MCR.B.OWREN = 1U;            /* new results overwrite old ones */
    ADC_1.MCR.B.MODE = 1U;             /* scan: convert continuously */
    ADC_1.MCR.B.ADCLKSEL = 1U;
    ADC_1.MCR.B.PWDN = 0U;
    ADC_1.MCR.B.NSTART = 1U;
}

static void led_output(uint8_t pad)
{
    SIUL2.GPDO[pad].R = SQ_LED_OFF;    /* before OBE: start dark */
    SIUL2.MSCR[pad].B.SSS = 0U;        /* GPIO */
    SIUL2.MSCR[pad].B.OBE = 1U;
}

void sq_heart_init(void)
{
    led_output(SQ_LED_RED_PAD);
    led_output(SQ_LED_GREEN_PAD);
    led_output(SQ_LED_BLUE_PAD);
    pot_adc_init();
}

void sq_heart_set(uint32_t ms)
{
    SIUL2.GPDO[SQ_LED_RED_PAD].R =
        (sq_heart_lit(ms, SQ_HEART_RED_PERIOD_MS) != 0U) ? SQ_LED_ON : SQ_LED_OFF;
    if ((ms % SQ_POT_PERIOD_MS) == 0U) {
        sq_pot_raw = ADC_1.CDR[SQ_POT_ADC_CHANNEL].B.CDATA;
        sq_pot_duty_ms = sq_pot_duty(sq_pot_raw);
    }
    SIUL2.GPDO[SQ_LED_BLUE_PAD].R =
        (sq_pot_lit(ms, sq_pot_duty_ms) != 0U) ? SQ_LED_ON : SQ_LED_OFF;
}

/* Released on every tick: 1 kHz with the 1000 Hz tick */
static void heart_task(void *param)
{
    TickType_t wake = xTaskGetTickCount();
    uint32_t ms = 0U;

    (void)param;
    for (;;) {
        sq_heart_set(ms);
        ms++;
        (void)xTaskDelayUntil(&wake, SQ_HEART_TICKS);
    }
}

void sq_heart_task_start(void)
{
    (void)xTaskCreateStatic(heart_task, "heart", SQ_TASK_STACK_WORDS, 0,
                            SQ_HEART_TASK_PRIORITY, heart_stack, &heart_tcb);
}

void sq_heart_poll_start(void)
{
    PIT_0.MCR.R = 0x00000001UL;        /* MDIS=0, FRZ=1 */
    PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].TCTRL.R = 0U;
    PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].LDVAL.R =
        (SQ_PIT_CLOCK_HZ / SQ_HEART_RATE_HZ) - 1U;
    PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].TFLG.R = 1U;
    PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].TCTRL.R = 0x1UL;  /* TEN, no TIE */
    poll_ms = 0U;
    sq_heart_set(poll_ms);
}

void sq_heart_poll(void)
{
    if (PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].TFLG.R != 0U) {
        PIT_0.TIMER[SQ_PIT_HEART_CHANNEL].TFLG.R = 1U;
        poll_ms++;
        sq_heart_set(poll_ms);
    }
}
