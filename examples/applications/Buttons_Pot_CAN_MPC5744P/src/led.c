/*
 * led.c - the RGB LED of the DEVKIT-MPC5744P: red (PC11) and blue (PC13)
 * on or off, green (PC12) dimmed by a software PWM.
 *
 * PIT_0 channel 0 interrupts PWM_STEPS (64) times per PWM period of
 * 10 ms. The 8 bit duty cycle is rounded to those steps, so duty 0 is off
 * and duty 255 is on all the time. The period also is the 10 ms tick
 * of the main loop.
 */
#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "led.h"

/* The PIT counts the 40 MHz PBRIDGE clock (system160mhz). 6250 counts per
 * step: 6400 steps per second, 64 steps in 10 ms (100 Hz PWM). */
#define PIT_CLOCK_HZ     40000000U
#define PWM_STEPS        64U
#define PWM_STEP_HZ      (100U * PWM_STEPS)
#define PWM_STEP_COUNTS  ((PIT_CLOCK_HZ + (PWM_STEP_HZ / 2U)) / PWM_STEP_HZ)

#define PIT0_VECTOR      226
#define PIT0_PRIORITY    10U

#define LED_ON           0U            /* the LEDs are active low */
#define LED_OFF          1U

static volatile uint8_t  duty_next;    /* set by led_set_green_duty */
static volatile uint32_t ticks;        /* PWM periods so far */

void led_init(void)
{
    SIUL2.GPDO[PIN_LED_RED].R = LED_OFF;
    SIUL2.GPDO[PIN_LED_GREEN].R = LED_OFF;
    SIUL2.GPDO[PIN_LED_BLUE].R = LED_OFF;
    SIUL2.MSCR[PIN_LED_RED].B.OBE = 1;
    SIUL2.MSCR[PIN_LED_GREEN].B.OBE = 1;
    SIUL2.MSCR[PIN_LED_BLUE].B.OBE = 1;

    PIT_0.MCR.B.MDIS = 0;              /* enable the PIT before its registers */
    PIT_0.MCR.B.FRZ = 1;               /* timers stop while the debugger halts */
    PIT_0.TIMER[0].LDVAL.R = PWM_STEP_COUNTS - 1U;
    PIT_0.TIMER[0].TCTRL.B.TIE = 1;    /* interrupt on timeout */
    INTC_0.PSR[PIT0_VECTOR].R = (uint16_t)(0x8000U | PIT0_PRIORITY);
    PIT_0.TIMER[0].TCTRL.B.TEN = 1;    /* start */
}

void led_toggle_red(void)
{
    SIUL2.GPDO[PIN_LED_RED].R ^= 1U;
}

void led_toggle_blue(void)
{
    SIUL2.GPDO[PIN_LED_BLUE].R ^= 1U;
}

uint8_t led_red_is_on(void)
{
    return (uint8_t)(SIUL2.GPDO[PIN_LED_RED].R == LED_ON);
}

uint8_t led_blue_is_on(void)
{
    return (uint8_t)(SIUL2.GPDO[PIN_LED_BLUE].R == LED_ON);
}

void led_set_green_duty(uint8_t duty)
{
    duty_next = duty;
}

uint32_t led_ticks(void)
{
    return ticks;                      /* one aligned 32 bit read */
}

/* INTC vector 226: PIT_0 channel 0, one PWM step */
void PIT0_isr(void)
{
    static uint8_t step;               /* 0 .. PWM_STEPS - 1 */
    static uint8_t duty;               /* steps that are on in this period */

    if (step == 0U) {
        /* a new value never cuts a period */
        duty = (uint8_t)(((duty_next * PWM_STEPS) + (LED_DUTY_MAX / 2U)) / LED_DUTY_MAX);
        ticks++;
    }
    SIUL2.GPDO[PIN_LED_GREEN].R = (step < duty) ? LED_ON : LED_OFF;

    step++;
    if (step >= PWM_STEPS) {
        step = 0;
    }

    PIT_0.TIMER[0].TFLG.R = 1;         /* clear the interrupt flag (w1c) */
}
