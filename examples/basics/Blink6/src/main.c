/*
 * main.c - six LEDs on header J4 blink under FreeRTOS, each in a task of
 * its own
 *
 *   Task    Pad    Blinks at   Changes every
 *   J4-04   PE6    0.5 Hz      1000 ms
 *   J4-06   PG2    1 Hz        500 ms
 *   J4-08   PG3    2 Hz        250 ms
 *   J4-10   PG4    4 Hz        125 ms
 *   J4-12   PG5    8 Hz        62.5 ms
 *   J4-14   PG6    16 Hz       31.25 ms
 *
 *   J4-16   PD11   always 0: the common return of the six LEDs
 *
 * The LEDs are driven from the high side: an LED is on when its pad is 1.
 *
 * One blink is the LED on and then off, so an LED that blinks at 1 Hz
 * changes twice a second: every 500 ms.
 *
 * How it works:
 *  1. main() sets up the clocks and the pins.
 *  2. main() creates the six tasks with xTaskCreate(). All six run
 *     blink_task(), each with its own LED as its argument.
 *  3. main() starts FreeRTOS with vTaskStartScheduler().
 *  4. Each task is an endless loop: wait with xTaskDelayUntil(), then
 *     change its LED. The six tasks start on the same tick and each waits
 *     a whole number of ticks, so they stay in step: together the LEDs
 *     count in binary, J4-14 the lowest bit and J4-04 the highest.
 *
 * Test HW:   DEVKIT-MPC5744P
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

/* 31.25 ms, the shortest time between changes, is 1/32 s */
#if (configTICK_RATE_HZ % 32U) != 0U
#error "configTICK_RATE_HZ must be a multiple of 32 Hz"
#endif

/* One LED on J4 and the task that blinks it */
struct blink {
    const char *name;           /* task name: the J4 pin */
    uint8_t pin;                /* pad, from project.h */
    TickType_t half_period;     /* ticks from one change to the next */
};

/* The six LEDs. A change every 1/n s is configTICK_RATE_HZ / n ticks.
 * Not const: xTaskCreate() takes the task argument as a void *. */
static struct blink leds[] = {
    { "J4-04", PE6, configTICK_RATE_HZ / 1U },     /* 0.5 Hz */
    { "J4-06", PG2, configTICK_RATE_HZ / 2U },     /* 1 Hz */
    { "J4-08", PG3, configTICK_RATE_HZ / 4U },     /* 2 Hz */
    { "J4-10", PG4, configTICK_RATE_HZ / 8U },     /* 4 Hz */
    { "J4-12", PG5, configTICK_RATE_HZ / 16U },    /* 8 Hz */
    { "J4-14", PG6, configTICK_RATE_HZ / 32U }     /* 16 Hz */
};

#define LED_COUNT ((unsigned)(sizeof leds / sizeof leds[0]))

#define LED_OFF          0U

/* The common return of the six LEDs, J4-16: always 0 */
#define LED_RETURN_PIN   PD11

/* The on-board red LED, on when its pad is 0: lit only on an error */
#define ERROR_LED_PIN    PC11
#define ERROR_LED_ON     0U
#define ERROR_LED_OFF    1U

/* The stack of each task, in words of 4 bytes */
#define TASK_STACK_WORDS 512U

/* The six tasks do the same work, so they have the same priority */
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

/* A pad as a GPIO output at full drive strength */
static void gpio_output(uint8_t pin, uint8_t level)
{
    SIUL2.GPDO[pin].R = level;      /* before OBE, so the pad starts at level */
    SIUL2.MSCR[pin].B.SSS = 0;      /* GPIO */
    SIUL2.MSCR[pin].B.SRC = 3;      /* full drive strength */
    SIUL2.MSCR[pin].B.OBE = 1;      /* output buffer enable */
}

/* The six LEDs off, their common return 0, the red LED off */
static void pin_init(void)
{
    unsigned i;

    for (i = 0; i < LED_COUNT; i++) {
        gpio_output(leds[i].pin, LED_OFF);
    }
    gpio_output(LED_RETURN_PIN, 0U);
    gpio_output(ERROR_LED_PIN, ERROR_LED_OFF);
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
}

/* Something went wrong: J4 LEDs off, red LED on, interrupts off, stop */
static void fatal(void)
{
    unsigned i;

    taskDISABLE_INTERRUPTS();
    for (i = 0; i < LED_COUNT; i++) {
        SIUL2.GPDO[leds[i].pin].R = LED_OFF;
    }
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

    /* xTaskCreate(function, name, stack, argument, priority, handle).
     * All six tasks exist before the scheduler starts, so they start on
     * the same tick. Nothing needs their handles: NULL. */
    for (i = 0; i < LED_COUNT; i++) {
        if (xTaskCreate(blink_task, leds[i].name, TASK_STACK_WORDS, &leds[i],
                        TASK_PRIORITY, NULL) != pdPASS) {
            fatal();
        }
    }

    vTaskStartScheduler();  /* runs the tasks; does not return */

    fatal();
    return 0;
}
