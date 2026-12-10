/*
 * bench_heart.c - the board smoke test: a thread of its own, in addition
 * to the workload and not measured, released 1000 times a second.
 *
 *   - Red LED (PC11): a heartbeat at 1 Hz, the pattern of Linux's
 *     heartbeat LED trigger (drivers/leds/trigger/ledtrig-heartbeat.c):
 *     lit 0 .. 70 ms and 250 .. 320 ms of each 1000 ms.
 *   - Blue LED (PC13): its brightness follows the potentiometer RV1
 *     (ADC_1 channel 6, PE12). Every 10 ms the thread reads the ADC and
 *     lights blue for 0 .. 10 of the next 10 ms: 0 at one end of the pot,
 *     full at the other.
 *
 * So a board with nothing connected shows that the program runs (red
 * beats) and that its I/O works (turn the pot, blue follows).
 *
 * The thread runs at the lowest priority above idle, so it never delays a
 * measured release. It is released the way the variant releases the
 * workload: xTaskDelayUntil on the tick, or a notification from the
 * deadline timer (slot BENCH_TASKS). Both LEDs follow the release number,
 * which counts milliseconds from the epoch, so a late release cannot
 * shift them.
 *
 * MPC5744PRM Rev. 6: 16.2.11 SIUL2_MSCRn, p. 497 (OBE, APC); 16.2.13
 * SIUL2_GPDOn, p. 501; chapter 39 SAR ADC (calibration, scan mode).
 * SCH-29333 Rev. E1 sheet 9: D7 active low; RV1 on PE12 (ADC1_AN6).
 * ADC set-up as in Buttons_Pot_CAN_MPC5744P.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "bench.h"

#define PAD_PE12        76U          /* port E (4) * 16 + 12 */
#define POT_CHANNEL     6U           /* ADC1_AN6 */

#if (BENCH_TICK_HZ % BENCH_HEART_RATE_HZ) != 0U
#error "the tick must be a whole multiple of 1 kHz"
#endif

static StaticTask_t heart_tcb;
static StackType_t heart_stack[BENCH_STACK_WORDS];
static TaskHandle_t heart_handle;

/* The potentiometer and blue's duty, for a debugger */
volatile uint32_t bench_pot_raw;
volatile uint32_t bench_pot_duty_ms;

uint32_t bench_heart_lit(uint32_t ms)
{
    uint32_t t = ms % BENCH_HEART_PERIOD_MS;

    return ((t < BENCH_HEART_PULSE_MS) ||
            ((t >= BENCH_HEART_SECOND_MS) &&
             (t < BENCH_HEART_SECOND_MS + BENCH_HEART_PULSE_MS))) ? 1U : 0U;
}

/* ms of the 10 ms period that blue is lit, rounded: 0 .. 10 */
uint32_t bench_pot_duty(uint32_t raw)
{
    if (raw > BENCH_POT_MAX) {
        raw = BENCH_POT_MAX;
    }
    return ((raw * BENCH_POT_PERIOD_MS) + (BENCH_POT_MAX / 2U)) / BENCH_POT_MAX;
}

static void adc_init(void)
{
    MC_CGM.AC0_SC.B.SELCTL = 2U;       /* ADC clock source: PLL0_PHI */
    MC_CGM.AC0_DC2.R = 0x80040000UL;   /* ADC_CLK on, divide by 5: 32 MHz */

    SIUL2.MSCR[PAD_PE12].B.APC = 1U;   /* analog pad */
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
    SIUL2.GPDO[pad].R = BENCH_LED_OFF;  /* before OBE: start dark */
    SIUL2.MSCR[pad].B.SSS = 0U;         /* GPIO */
    SIUL2.MSCR[pad].B.OBE = 1U;
}

/* After system160mhz(), with ADC_1's clock on (main.c) */
void bench_heart_init(void)
{
    led_output(BENCH_PAD_RED);
    led_output(BENCH_PAD_BLUE);
    adc_init();
}

/* Both LEDs for millisecond ms */
static void heart_set(uint32_t ms)
{
    uint32_t phase = ms % BENCH_POT_PERIOD_MS;

    if (phase == 0U) {
        bench_pot_raw = ADC_1.CDR[POT_CHANNEL].B.CDATA;
        bench_pot_duty_ms = bench_pot_duty(bench_pot_raw);
    }
    SIUL2.GPDO[BENCH_PAD_RED].R =
        (bench_heart_lit(ms) != 0U) ? BENCH_LED_ON : BENCH_LED_OFF;
    SIUL2.GPDO[BENCH_PAD_BLUE].R =
        (phase < bench_pot_duty_ms) ? BENCH_LED_ON : BENCH_LED_OFF;
}

static void heart_task(void *arg)
{
    (void)arg;
#if BENCH_RELEASE_TIMER
    for (;;) {
        uint32_t n = 0U;

        (void)xTaskNotifyWait(0U, 0U, &n, portMAX_DELAY);
        heart_set(n);
    }
#else
    {
        TickType_t last_wake = 0U;          /* tick 0: the epoch */
        uint32_t n = 0U;

        for (;;) {
            heart_set(n);
            n++;
            (void)xTaskDelayUntil(&last_wake,
                                  BENCH_TICK_HZ / BENCH_HEART_RATE_HZ);
        }
    }
#endif
}

void bench_heart_create(void)
{
    heart_handle = xTaskCreateStatic(heart_task, "Heart", BENCH_STACK_WORDS,
                                     NULL, BENCH_HEART_PRIORITY,
                                     heart_stack, &heart_tcb);
    configASSERT(heart_handle != NULL);
#if BENCH_RELEASE_TIMER
    bench_deadline_add(BENCH_TASKS, heart_handle, BENCH_HEART_RATE_HZ);
#endif
}
