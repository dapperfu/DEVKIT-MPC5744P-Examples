/*
 * main.c - LEDs on header J1 blink under FreeRTOS at frequencies and duty
 * cycles that an XCP master calibrates over CAN
 *
 * Each LED has three XCP parameters (J1_04_... to J1_12_...):
 *   _enabled   false: the LED is off
 *   _freq_hz   blinks per second, 0 to 800 Hz (0 holds the LED as it is)
 *   _duty_pct  percent of each period the LED is on, 0 to 100
 * and one measurement, _led, true while it is lit. Their defaults blink
 * as the table says, at 50 %:
 *
 *   LED     Pad    Blinks at   Changes every
 *   J1-12   PA8    2 Hz        250 ms
 *   J1-10   PA7    4 Hz        125 ms
 *   J1-08   PA6    8 Hz        62.5 ms
 *   J1-06   PA5    16 Hz       31.25 ms
 *   J1-04   PA4    32 Hz       15.625 ms
 *
 *   J1-16   PB6    always 0: the common return of the LEDs
 *   J1-14   PE7    no task: PE7 is input only, so its LED stays dark
 *
 * The LEDs are driven from the high side: an LED is on when its pad is 1.
 *
 * A sixth task, released 1000 times a second, is a smoke test of the
 * board that needs nothing connected:
 *  - the on-board red LED beats like a heart at 1 Hz: lit 0-70 ms and
 *    250-320 ms of each second (the pattern of Linux's heartbeat LED
 *    trigger). Steady red, with the J1 LEDs off, is an error.
 *  - the on-board blue LED's brightness follows the potentiometer RV1
 *    (ADC_1 channel 6, PE12): every 10 ms the task reads the ADC and
 *    lights blue for 0-10 ms of the next 10 ms.
 *
 * One blink is the LED on and then off, so an LED that blinks at 2 Hz
 * changes four times a second: every 250 ms.
 *
 * How it works:
 *  1. main() sets up the clocks, the pins and CAN, and starts the XCP
 *     server (commands 0x7E0, responses and DAQ 0x7E1, 500 kbit/s).
 *  2. main() creates the tasks with xTaskCreate() and starts FreeRTOS
 *     with vTaskStartScheduler().
 *  3. blink_task() runs every tick (0.625 ms). For each LED it adds the
 *     frequency to a phase, in mHz, and lights the LED for the last
 *     _duty_pct of each period. At the defaults all five start on the same
 *     tick and keep exact time, so the LEDs count in binary, J1-04 the
 *     lowest bit and J1-12 the highest. A new calibration acts at the next
 *     tick, without a jump in phase.
 *  4. xcp_loop_task() runs every 10 ms: the XCP event "10ms", the DAQ
 *     raster of the _led measurements.
 *  5. heart_task() sets the red LED every millisecond from its count of
 *     milliseconds (heart_lit()), and blue from the potentiometer
 *     (pot_duty()).
 *
 * Test HW:   DEVKIT-MPC5744P Rev E1
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include <stdbool.h>

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board.h"
#include "can.h"
#include "xcp_port.h"

/* 15.625 ms, the shortest time between changes, is 1/64 s */
#if (configTICK_RATE_HZ % 64U) != 0U
#error "configTICK_RATE_HZ must be a multiple of 64 Hz"
#endif

/*
 * Parameters: the XCP master can change them while the program runs (in
 * RAM: they are these values again after a reset). Each is defined with
 * its value and then named to XCP_CAL.
 */
volatile bool  J1_04_enabled = true;
volatile float J1_04_freq_hz = 32.0f;
volatile float J1_04_duty_pct = 50.0f;
volatile bool  J1_06_enabled = true;
volatile float J1_06_freq_hz = 16.0f;
volatile float J1_06_duty_pct = 50.0f;
volatile bool  J1_08_enabled = true;
volatile float J1_08_freq_hz = 8.0f;
volatile float J1_08_duty_pct = 50.0f;
volatile bool  J1_10_enabled = true;
volatile float J1_10_freq_hz = 4.0f;
volatile float J1_10_duty_pct = 50.0f;
volatile bool  J1_12_enabled = true;
volatile float J1_12_freq_hz = 2.0f;
volatile float J1_12_duty_pct = 50.0f;

volatile bool  XCP_CAL(J1_04_enabled);
volatile float XCP_CAL(J1_04_freq_hz);
volatile float XCP_CAL(J1_04_duty_pct);
volatile bool  XCP_CAL(J1_06_enabled);
volatile float XCP_CAL(J1_06_freq_hz);
volatile float XCP_CAL(J1_06_duty_pct);
volatile bool  XCP_CAL(J1_08_enabled);
volatile float XCP_CAL(J1_08_freq_hz);
volatile float XCP_CAL(J1_08_duty_pct);
volatile bool  XCP_CAL(J1_10_enabled);
volatile float XCP_CAL(J1_10_freq_hz);
volatile float XCP_CAL(J1_10_duty_pct);
volatile bool  XCP_CAL(J1_12_enabled);
volatile float XCP_CAL(J1_12_freq_hz);
volatile float XCP_CAL(J1_12_duty_pct);

/* The LEDs, written by blink_task(): true lit */
volatile bool XCP_MEAS(J1_04_led, XCP_EVENT_LOOP);
volatile bool XCP_MEAS(J1_06_led, XCP_EVENT_LOOP);
volatile bool XCP_MEAS(J1_08_led, XCP_EVENT_LOOP);
volatile bool XCP_MEAS(J1_10_led, XCP_EVENT_LOOP);
volatile bool XCP_MEAS(J1_12_led, XCP_EVENT_LOOP);

/* One LED on J1 */
struct blink {
    uint8_t pin;                /* pad, from project.h */
    volatile bool *enabled;
    volatile float *freq_hz;
    volatile float *duty_pct;
    volatile bool *led;         /* its state, for XCP */
    uint32_t phase;             /* in the period: 0 .. PHASE_PERIOD - 1 */
};

static struct blink leds[] = {
    { PA4, &J1_04_enabled, &J1_04_freq_hz, &J1_04_duty_pct, &J1_04_led, 0U },
    { PA5, &J1_06_enabled, &J1_06_freq_hz, &J1_06_duty_pct, &J1_06_led, 0U },
    { PA6, &J1_08_enabled, &J1_08_freq_hz, &J1_08_duty_pct, &J1_08_led, 0U },
    { PA7, &J1_10_enabled, &J1_10_freq_hz, &J1_10_duty_pct, &J1_10_led, 0U },
    { PA8, &J1_12_enabled, &J1_12_freq_hz, &J1_12_duty_pct, &J1_12_led, 0U }
};

/* The phase advances by the frequency in mHz every tick, so one period is
 * configTICK_RATE_HZ * 1000 of it: exact for any whole number of mHz */
#define PHASE_PERIOD     ((uint32_t)configTICK_RATE_HZ * 1000U)
/* Highest frequency: one change per tick */
#define FREQ_MAX_HZ      ((float)configTICK_RATE_HZ / 2.0f)

#define LED_COUNT ((unsigned)(sizeof leds / sizeof leds[0]))

#define LED_OFF          0U

/* The common return of the LEDs, J1-16: always 0 */
#define LED_RETURN_PIN   PB6

/* The on-board red LED, on when its pad is 0: the heartbeat, and steady
 * on an error */
#define ERROR_LED_PIN    PC11
#define ERROR_LED_ON     0U
#define ERROR_LED_OFF    1U

/* The heartbeat (Linux drivers/leds/trigger/ledtrig-heartbeat.c): a 70 ms
 * pulse, a second one a quarter period later, dark for the rest */
#define HEART_RATE_HZ    1000U      /* releases of heart_task, one per ms */
#define HEART_PERIOD_MS  1000U      /* 1 Hz */
#define HEART_PULSE_MS   70U
#define HEART_SECOND_MS  (HEART_PERIOD_MS / 4U)

/* The on-board blue LED, on when its pad is 0: brightness from the
 * potentiometer RV1 on PE12, ADC1_AN6 */
#define BLUE_LED_PIN     PC13
#define POT_PAD          PE12
#define POT_CHANNEL      6U
#define POT_MAX          4095U      /* 12-bit ADC result */
#define POT_PERIOD_MS    10U        /* blue lit 0..10 ms of every 10 ms */

/* Above the blink tasks, so each beat is on time */
#define HEART_PRIORITY   (tskIDLE_PRIORITY + 2U)

/* The stack of each task, in words of 4 bytes */
#define TASK_STACK_WORDS 512U

/* blink_task(), under the heartbeat */
#define BLINK_PRIORITY   (tskIDLE_PRIORITY + 1U)

/* The XCP loop, and the XCP server above everything else */
#define XCP_LOOP_PRIORITY  (tskIDLE_PRIORITY + 1U)
#define XCP_PRIORITY       (tskIDLE_PRIORITY + 3U)

static uint16_t event_loop;

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* A frequency in Hz as mHz, limited to 0 .. FREQ_MAX_HZ (NaN is 0) */
static uint32_t freq_mhz(float hz)
{
    if (!(hz > 0.0f)) {
        return 0U;
    }
    if (hz > FREQ_MAX_HZ) {
        hz = FREQ_MAX_HZ;
    }
    return (uint32_t)((hz * 1000.0f) + 0.5f);
}

/* The phase from which the LED is lit, for a duty cycle in percent,
 * limited to 0 .. 100 (NaN is 0): lit for the last duty_pct of the period */
static uint32_t lit_from(float duty_pct)
{
    if (!(duty_pct > 0.0f)) {
        return PHASE_PERIOD;                /* never */
    }
    if (duty_pct >= 100.0f) {
        return 0U;                          /* always */
    }
    return PHASE_PERIOD -
           (uint32_t)(((float)PHASE_PERIOD * duty_pct / 100.0f) + 0.5f);
}

/* Every tick: each LED's phase, then its pad from the phase */
static void blink_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();  /* the tick the task started on */
    unsigned i;

    (void)arg;
    for (;;) {
        /* Unlike vTaskDelay(), the time the task itself runs does not add up */
        (void)xTaskDelayUntil(&wake, 1U);
        for (i = 0; i < LED_COUNT; i++) {
            struct blink *b = &leds[i];
            bool on;

            b->phase += freq_mhz(*b->freq_hz);
            if (b->phase >= PHASE_PERIOD) {
                b->phase -= PHASE_PERIOD;
            }
            on = *b->enabled && (b->phase >= lit_from(*b->duty_pct));
            SIUL2.GPDO[b->pin].R = on ? 1U : LED_OFF;
            *b->led = on;
        }
    }
}

/* The XCP loop: the DAQ lists of the "10ms" event */
static void xcp_loop_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();

    (void)arg;
    for (;;) {
        xcp_event(event_loop);
        (void)xTaskDelayUntil(&wake, pdMS_TO_TICKS(XCP_LOOP_PERIOD_MS));
    }
}

/* 1 when the heartbeat is lit ms milliseconds after the start */
static uint32_t heart_lit(uint32_t ms)
{
    uint32_t t = ms % HEART_PERIOD_MS;

    return ((t < HEART_PULSE_MS) ||
            ((t >= HEART_SECOND_MS) && (t < HEART_SECOND_MS + HEART_PULSE_MS)))
           ? 1U : 0U;
}

/* ms of each POT_PERIOD_MS that blue is lit for ADC result raw, rounded */
static uint32_t pot_duty(uint32_t raw)
{
    if (raw > POT_MAX) {
        raw = POT_MAX;
    }
    return ((raw * POT_PERIOD_MS) + (POT_MAX / 2U)) / POT_MAX;
}

/* ADC_1 converts the potentiometer continuously (as in
 * Buttons_Pot_CAN_MPC5744P). ADC_1's clock is on (peri_clock_gating). */
static void pot_init(void)
{
    MC_CGM.AC0_SC.B.SELCTL = 2;        /* ADC clock source: PLL0_PHI */
    MC_CGM.AC0_DC2.R = 0x80040000;     /* ADC_CLK on, divide by 5: 32 MHz */

    SIUL2.MSCR[POT_PAD].B.APC = 1;     /* analog pad */
    ADC_1.NCMR0.B.CH6 = 1;             /* channel 6 in the normal chain */

    /* Calibration */
    ADC_1.MCR.B.PWDN = 1;
    ADC_1.MCR.B.ADCLKSEL = 0;          /* half clock for calibration */
    ADC_1.CALBISTREG.B.TEST_EN = 1;
    ADC_1.MCR.B.PWDN = 0;
    while (ADC_1.CALBISTREG.B.C_T_BUSY) {
    }

    ADC_1.MCR.B.PWDN = 1;
    ADC_1.MCR.B.OWREN = 1;             /* new results overwrite old ones */
    ADC_1.MCR.B.MODE = 1;              /* scan: convert continuously */
    ADC_1.MCR.B.ADCLKSEL = 1;
    ADC_1.MCR.B.PWDN = 0;
    ADC_1.MCR.B.NSTART = 1;            /* start */
}

/* The red LED's heartbeat and blue from the potentiometer, released
 * 1000 times a second. 1 ms is 1.6
 * ticks at 1600 Hz, so release n is at tick ceil(n * 1.6): the waits are 1
 * or 2 ticks and average 1.6 exactly. The LED follows the millisecond
 * count, so the beat keeps exact time. */
static void heart_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint32_t ms = 0U;
    uint32_t frac = HEART_RATE_HZ - 1U;     /* ceil */
    uint32_t duty = 0U;

    (void)arg;
    for (;;) {
        TickType_t ticks = configTICK_RATE_HZ / HEART_RATE_HZ;

        SIUL2.GPDO[ERROR_LED_PIN].R =
            (heart_lit(ms) != 0U) ? ERROR_LED_ON : ERROR_LED_OFF;
        if ((ms % POT_PERIOD_MS) == 0U) {
            duty = pot_duty(ADC_1.CDR[POT_CHANNEL].B.CDATA);
        }
        SIUL2.GPDO[BLUE_LED_PIN].R =
            ((ms % POT_PERIOD_MS) < duty) ? ERROR_LED_ON : ERROR_LED_OFF;
        ms++;
        frac += configTICK_RATE_HZ % HEART_RATE_HZ;
        if (frac >= HEART_RATE_HZ) {
            frac -= HEART_RATE_HZ;
            ticks++;
        }
        if (ticks != 0U) {
            (void)xTaskDelayUntil(&wake, ticks);
        }
    }
}

/* A pad as a GPIO output at full drive strength */
static void gpio_output(uint8_t pin, uint8_t level)
{
    SIUL2.GPDO[pin].R = level;      /* before OBE, so the pad starts at level */
    SIUL2.MSCR[pin].B.SSS = 0;      /* GPIO */
    SIUL2.MSCR[pin].B.SRC = 3;      /* full drive strength */
    SIUL2.MSCR[pin].B.OBE = 1;      /* output buffer enable */
}

/* The LEDs off, their common return 0, the red and blue LEDs off */
static void pin_init(void)
{
    unsigned i;

    for (i = 0; i < LED_COUNT; i++) {
        gpio_output(leds[i].pin, LED_OFF);
    }
    gpio_output(LED_RETURN_PIN, 0U);
    gpio_output(ERROR_LED_PIN, ERROR_LED_OFF);
    gpio_output(BLUE_LED_PIN, ERROR_LED_OFF);
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0: XCP */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1: the potentiometer */
}

/* Something went wrong: J1 LEDs and blue off, red LED on and no longer
 * beating, interrupts off, stop */
static void fatal(void)
{
    unsigned i;

    taskDISABLE_INTERRUPTS();
    for (i = 0; i < LED_COUNT; i++) {
        SIUL2.GPDO[leds[i].pin].R = LED_OFF;
    }
    SIUL2.GPDO[BLUE_LED_PIN].R = ERROR_LED_OFF;
    SIUL2.GPDO[ERROR_LED_PIN].R = ERROR_LED_ON;
    for (;;) {
    }
}

/* FreeRTOS calls this when its heap is too small (configTOTAL_HEAP_SIZE) */
void vApplicationMallocFailedHook(void)
{
    fatal();
}

/* FreeRTOS calls this when a task used more than its stack */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

__attribute__ ((section(".text")))
int main(void)
{
    /* Exception vectors and INTC in software vector mode. Interrupts stay
     * disabled until the scheduler starts the first task. */
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();    /* takes effect at the mode transition below */
    system160mhz();         /* sysclk = 160 MHz */

    pin_init();
    pot_init();

    if (can_init(CAN_ID_XCP_CMD) != 0) {
        fatal();
    }
    if (xcp_port_start(XCP_PRIORITY) != 0) {
        fatal();
    }
    event_loop = xcp_event_by_name(XCP_EVENT_LOOP);

    /* xTaskCreate(function, name, stack, argument, priority, handle).
     * Nothing needs their handles: NULL. */
    if (xTaskCreate(blink_task, "blink", TASK_STACK_WORDS, NULL,
                    BLINK_PRIORITY, NULL) != pdPASS) {
        fatal();
    }
    if (xTaskCreate(xcp_loop_task, "loop", TASK_STACK_WORDS, NULL,
                    XCP_LOOP_PRIORITY, NULL) != pdPASS) {
        fatal();
    }
    if (xTaskCreate(heart_task, "heart", TASK_STACK_WORDS, NULL,
                    HEART_PRIORITY, NULL) != pdPASS) {
        fatal();
    }

    vTaskStartScheduler();  /* runs the tasks; does not return */

    fatal();
    return 0;
}
