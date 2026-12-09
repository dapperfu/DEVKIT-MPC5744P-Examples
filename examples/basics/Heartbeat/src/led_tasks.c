/*
 * led_tasks.c - the three colours of the RGB LED D7, each a 50 % square
 * wave from a task of its own: red 1 Hz, green 2 Hz, blue 4 Hz.
 *
 * Implements: HB-LED-001 .. HB-LED-006, HB-RTOS-002, HB-RTOS-003,
 *             HB-MEM-002
 *
 * The tasks share nothing with the CAN path, so a CAN fault cannot stop
 * them (HB-LED-005). Each toggles only its own pad's GPDO register, so no
 * two tasks write the same register.
 *
 * MPC5744PRM Rev. 6: 16.2.11 SIUL2_MSCRn, p. 497; 16.2.13 SIUL2_GPDOn,
 * p. 501. SCH-29333 Rev. E1 sheet 9: D7, active low.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "heartbeats.h"
#include "timing.h"

#define LED_EPOCH_TICK  ((TickType_t)0U)   /* the same grid as the heartbeats */

static StaticTask_t led_red_tcb;
static StackType_t led_red_stack[LED_TASK_STACK_WORDS];
static TaskHandle_t led_red_handle;

static StaticTask_t led_green_tcb;
static StackType_t led_green_stack[LED_TASK_STACK_WORDS];
static TaskHandle_t led_green_handle;

static StaticTask_t led_blue_tcb;
static StackType_t led_blue_stack[LED_TASK_STACK_WORDS];
static TaskHandle_t led_blue_handle;

/* The LED pads: GPIO outputs, high (off) before the output buffer is
 * enabled, so no colour flashes at start-up. Implements: HB-LED-004 */
void led_init(void)
{
    static const uint8_t pads[3] = { LED_RED_PAD, LED_GREEN_PAD, LED_BLUE_PAD };
    uint32_t i;

    for (i = 0U; i < 3U; i++) {
        SIUL2.GPDO[pads[i]].R = LED_LEVEL_OFF;
        SIUL2.MSCR[pads[i]].B.SSS = 0U;     /* GPIO */
        SIUL2.MSCR[pads[i]].B.OBE = 1U;     /* output buffer on */
    }
}

/* One colour: toggle its pad, then wait for the next half period */
static void led_loop(hb_task_t task, uint8_t pad, uint32_t toggle_ms)
{
    TickType_t last_wake = LED_EPOCH_TICK;
    BaseType_t delayed = pdTRUE;

    for (;;) {
        hb_task_release(task, timing_now(), toggle_ms * TIMING_COUNTS_PER_MS,
                        (delayed != pdFALSE) ? 1 : 0);
        SIUL2.GPDO[pad].R = (uint8_t)(SIUL2.GPDO[pad].R ^ 1U);
        delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(toggle_ms));
    }
}

static void LedRedTask(void *arg)
{
    (void)arg;
    led_loop(HB_TASK_LED_RED, LED_RED_PAD, LED_RED_TOGGLE_MS);
}

static void LedGreenTask(void *arg)
{
    (void)arg;
    led_loop(HB_TASK_LED_GREEN, LED_GREEN_PAD, LED_GREEN_TOGGLE_MS);
}

static void LedBlueTask(void *arg)
{
    (void)arg;
    led_loop(HB_TASK_LED_BLUE, LED_BLUE_PAD, LED_BLUE_TOGGLE_MS);
}

void led_create_tasks(void)
{
    led_blue_handle = xTaskCreateStatic(LedBlueTask, "LedBlue",
                                        LED_TASK_STACK_WORDS, NULL,
                                        LED_PRIORITY, led_blue_stack,
                                        &led_blue_tcb);
    configASSERT(led_blue_handle != NULL);
    hb_stack_watch((uint32_t)HB_TASK_LED_BLUE, led_blue_handle);

    led_green_handle = xTaskCreateStatic(LedGreenTask, "LedGreen",
                                         LED_TASK_STACK_WORDS, NULL,
                                         LED_PRIORITY, led_green_stack,
                                         &led_green_tcb);
    configASSERT(led_green_handle != NULL);
    hb_stack_watch((uint32_t)HB_TASK_LED_GREEN, led_green_handle);

    led_red_handle = xTaskCreateStatic(LedRedTask, "LedRed",
                                       LED_TASK_STACK_WORDS, NULL,
                                       LED_PRIORITY, led_red_stack,
                                       &led_red_tcb);
    configASSERT(led_red_handle != NULL);
    hb_stack_watch((uint32_t)HB_TASK_LED_RED, led_red_handle);
}
