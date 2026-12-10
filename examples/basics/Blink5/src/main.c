/*
 * main.c - LEDs on header J1 blink under FreeRTOS, each in a task of its
 * own
 *
 *   Task    Pad    Blinks at   Changes every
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
 *  1. main() sets up the clocks and the pins.
 *  2. main() creates the five tasks with xTaskCreate(). All five run
 *     blink_task(), each with its own LED as its argument.
 *  3. main() starts FreeRTOS with vTaskStartScheduler().
 *  4. Each task is an endless loop: wait with xTaskDelayUntil(), then
 *     change its LED. The five tasks start on the same tick and each waits
 *     a whole number of ticks, so they stay in step: together the LEDs
 *     count in binary, J1-04 the lowest bit and J1-12 the highest.
 *  5. heart_task() sets the red LED every millisecond from its count of
 *     milliseconds (heart_lit()), and blue from the potentiometer
 *     (pot_duty()).
 *
 * Test HW:   DEVKIT-MPC5744P Rev E1
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

/* 15.625 ms, the shortest time between changes, is 1/64 s */
#if (configTICK_RATE_HZ % 64U) != 0U
#error "configTICK_RATE_HZ must be a multiple of 64 Hz"
#endif

/* One LED on J1 and the task that blinks it */
struct blink {
    const char *name;           /* task name: the J1 pin */
    uint8_t pin;                /* pad, from project.h */
    TickType_t half_period;     /* ticks from one change to the next */
};

/* The five LEDs. A change every 1/n s is configTICK_RATE_HZ / n ticks.
 * Not const: xTaskCreate() takes the task argument as a void *. */
static struct blink leds[] = {
    { "J1-12", PA8, configTICK_RATE_HZ / 4U },     /* 2 Hz */
    { "J1-10", PA7, configTICK_RATE_HZ / 8U },     /* 4 Hz */
    { "J1-08", PA6, configTICK_RATE_HZ / 16U },    /* 8 Hz */
    { "J1-06", PA5, configTICK_RATE_HZ / 32U },    /* 16 Hz */
    { "J1-04", PA4, configTICK_RATE_HZ / 64U }     /* 32 Hz */
};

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

/* The five tasks do the same work, so they have the same priority */
#define TASK_PRIORITY    (tskIDLE_PRIORITY + 1U)

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* One LED: change it every half_period ticks */
static void blink_task(void *arg)
{
    const struct blink *led = arg;
    TickType_t wake = xTaskGetTickCount();  /* the tick the task started on */

    for (;;) {
        /* Wait until half_period ticks after the last wake-up. Unlike
         * vTaskDelay(), the time the task itself runs does not add up. */
        (void)xTaskDelayUntil(&wake, led->half_period);
        SIUL2.GPDO[led->pin].R ^= 1;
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
    unsigned i;

    /* Exception vectors and INTC in software vector mode. Interrupts stay
     * disabled until the scheduler starts the first task. */
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();    /* takes effect at the mode transition below */
    system160mhz();         /* sysclk = 160 MHz */

    pin_init();
    pot_init();

    /* xTaskCreate(function, name, stack, argument, priority, handle).
     * All five tasks exist before the scheduler starts, so they start on
     * the same tick. Nothing needs their handles: NULL. */
    for (i = 0; i < LED_COUNT; i++) {
        if (xTaskCreate(blink_task, leds[i].name, TASK_STACK_WORDS, &leds[i],
                        TASK_PRIORITY, NULL) != pdPASS) {
            fatal();
        }
    }
    if (xTaskCreate(heart_task, "heart", TASK_STACK_WORDS, NULL,
                    HEART_PRIORITY, NULL) != pdPASS) {
        fatal();
    }

    vTaskStartScheduler();  /* runs the tasks; does not return */

    fatal();
    return 0;
}
