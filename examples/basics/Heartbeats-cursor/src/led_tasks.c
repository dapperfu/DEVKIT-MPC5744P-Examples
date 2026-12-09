/*
 * led_tasks.c - one task per RGB channel.
 *
 * The pads stay off until a later commit toggles them. The periods are
 * already the toggle intervals, anchored at tick 0.
 *
 * Implements: HB-RTOS-002, HB-RTOS-003
 */
#include "FreeRTOS.h"
#include "task.h"

#include "heartbeats.h"

static void led_wait(uint32_t period_ms)
{
    TickType_t last_wake = 0U;

    for (;;) {
        (void)xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
    }
}

void LedRedTask(void *arg)
{
    (void)arg;
    led_wait(HEARTBEAT_LED_RED_PERIOD_MS);
}

void LedGreenTask(void *arg)
{
    (void)arg;
    led_wait(HEARTBEAT_LED_GREEN_PERIOD_MS);
}

void LedBlueTask(void *arg)
{
    (void)arg;
    led_wait(HEARTBEAT_LED_BLUE_PERIOD_MS);
}
