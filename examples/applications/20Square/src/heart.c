/*
 * heart.c - the RGB LED D7 beats like a heart: red at 1 Hz, blue at 2 Hz.
 *
 * The level of each LED is a function of the millisecond count alone
 * (sq_heart_lit), so a late release cannot shift the beat.
 *
 * Implements: SQ-LED-001, SQ-LED-002, SQ-LED-003, SQ-PIT-003
 * MPC5744PRM Rev. 6: 16.2.11 SIUL2_MSCRn; 16.2.13 SIUL2_GPDOn; chapter 44
 * (PIT). SCH-29333 Rev. E1 sheet 9: D7, active low.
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
}

void sq_heart_set(uint32_t ms)
{
    SIUL2.GPDO[SQ_LED_RED_PAD].R =
        (sq_heart_lit(ms, SQ_HEART_RED_PERIOD_MS) != 0U) ? SQ_LED_ON : SQ_LED_OFF;
    SIUL2.GPDO[SQ_LED_BLUE_PAD].R =
        (sq_heart_lit(ms, SQ_HEART_BLUE_PERIOD_MS) != 0U) ? SQ_LED_ON : SQ_LED_OFF;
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
