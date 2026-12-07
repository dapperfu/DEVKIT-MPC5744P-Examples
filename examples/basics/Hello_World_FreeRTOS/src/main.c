/*
 * main.c - the three colours of the RGB LED blink under FreeRTOS, each in a
 * task of its own
 *
 *   Task   LED              Probe   Blinks at   Changes every
 *   red    red   (PC11)     below   0.5 Hz      1000 ms
 *   green  green (PC12)     PA1     1 Hz        500 ms
 *   blue   blue  (PC13)     PA2     2 Hz        250 ms
 *
 * The red task also toggles these pads, at the same level as PC11:
 *   J6   PB2, PF11
 *   J5   PD5, PA0
 *   J4   PE0
 *   J3   PD12
 *   PA15 (not used for CAN)
 *
 * Each probe pin changes with its LED, so those pads hold the same
 * GPIO level. HIL measures the probe pins.
 *
 * One blink is the LED on and then off, so a LED that blinks at 1 Hz
 * changes twice a second: every 500 ms.
 *
 * How it works:
 *  1. main() sets up the clocks and the LED pins.
 *  2. main() creates the three tasks with xTaskCreate().
 *  3. main() starts FreeRTOS with vTaskStartScheduler().
 *  4. Each task is an endless loop: change the LED, then wait with
 *     vTaskDelay(). While a task waits, FreeRTOS runs the other tasks.
 *
 * Test HW:   DEVKIT-MPC5744P
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

/* The pins of the RGB LED. A LED is on when its pin is 0. */
#define LED_RED_PIN      PC11
#define LED_GREEN_PIN    PC12
#define LED_BLUE_PIN     PC13

/* Broken-out copies of the green and blue LED pads, for the logic analyzer. */
#define PROBE_GREEN_PIN  PA1
#define PROBE_BLUE_PIN   PA2

/* Pads the red task changes together. Each holds the same level as PC11.
 * PA15 is a GPIO here: this example does not use CAN. */
static const uint8_t red_pins[] = {
    LED_RED_PIN, /* red LED, PC11 */
    PB2,         /* J6 */
    PF11,        /* J6 */
    PD5,         /* J5 */
    PA0,         /* J5 */
    PE0,         /* J4 */
    PD12,        /* J3 */
    PA15         /* not used for CAN */
};

#define RED_PIN_COUNT ((unsigned)(sizeof red_pins / sizeof red_pins[0]))

#define LED_ON           0
#define LED_OFF          1

/* The time from one change of each LED to the next, in milliseconds:
 * half of the time of one blink */
#define RED_DELAY_MS     1000U    /* 0.5 Hz */
#define GREEN_DELAY_MS   500U     /* 1 Hz */
#define BLUE_DELAY_MS    250U     /* 2 Hz */

/* The stack of each task, in words of 4 bytes */
#define TASK_STACK_WORDS 512U

/* The three tasks do the same work, so they have the same priority */
#define TASK_PRIORITY    (tskIDLE_PRIORITY + 1U)

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* Red LED: 0.5 Hz, and the header pins that copy it */
static void red_task(void *arg)
{
    unsigned i;

    (void)arg;    /* not used */

    for (;;) {
        for (i = 0; i < RED_PIN_COUNT; i++) {
            SIUL2.GPDO[red_pins[i]].R ^= 1;         /* LED and its copies */
        }
        vTaskDelay(pdMS_TO_TICKS(RED_DELAY_MS));    /* wait */
    }
}

/* Green LED: 1 Hz */
static void green_task(void *arg)
{
    (void)arg;

    for (;;) {
        SIUL2.GPDO[LED_GREEN_PIN].R ^= 1;
        SIUL2.GPDO[PROBE_GREEN_PIN].R ^= 1;         /* same level on PA1 */
        vTaskDelay(pdMS_TO_TICKS(GREEN_DELAY_MS));
    }
}

/* Blue LED: 2 Hz */
static void blue_task(void *arg)
{
    (void)arg;

    for (;;) {
        SIUL2.GPDO[LED_BLUE_PIN].R ^= 1;
        SIUL2.GPDO[PROBE_BLUE_PIN].R ^= 1;          /* same level on PA2 */
        vTaskDelay(pdMS_TO_TICKS(BLUE_DELAY_MS));
    }
}

/* The LED pins: outputs, LEDs off */
static void led_init(void)
{
    unsigned i;

    for (i = 0; i < RED_PIN_COUNT; i++) {
        SIUL2.GPDO[red_pins[i]].R = LED_OFF;
        SIUL2.MSCR[red_pins[i]].B.SSS = 0;  /* GPIO, not CAN or LIN */
        SIUL2.MSCR[red_pins[i]].B.OBE = 1;  /* output buffer enable */
    }

    SIUL2.GPDO[LED_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_BLUE_PIN].R = LED_OFF;

    SIUL2.MSCR[LED_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[LED_BLUE_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_BLUE_PIN].B.OBE = 1;
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
}

/* Something went wrong: red LED on, interrupts off, stop */
static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    SIUL2.GPDO[LED_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_RED_PIN].R = LED_ON;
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

    led_init();

    /* xTaskCreate(function, name, stack, argument, priority, handle).
     * The tasks take no argument and nothing needs their handle: NULL. */
    if (xTaskCreate(red_task, "red", TASK_STACK_WORDS, NULL, TASK_PRIORITY, NULL) != pdPASS) {
        fatal();
    }
    if (xTaskCreate(green_task, "green", TASK_STACK_WORDS, NULL, TASK_PRIORITY, NULL) != pdPASS) {
        fatal();
    }
    if (xTaskCreate(blue_task, "blue", TASK_STACK_WORDS, NULL, TASK_PRIORITY, NULL) != pdPASS) {
        fatal();
    }

    vTaskStartScheduler();  /* runs the tasks; does not return */

    fatal();
    return 0;
}
