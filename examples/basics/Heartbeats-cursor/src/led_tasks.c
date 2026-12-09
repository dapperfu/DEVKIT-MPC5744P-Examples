/*
 * led_tasks.c - independent 50 percent square waves on the RGB LED.
 *
 * PC11, PC12 and PC13 are active low (SCH-29333 sheet 9). PA0, PA1 and PA2
 * copy those levels. Each task waits with xTaskDelayUntil from tick 0.
 *
 * Implements: HB-LED-001, HB-LED-002, HB-LED-003, HB-LED-005, HB-LED-006,
 * HB-LED-007, HB-RTOS-003, HB-RTOS-004
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "heartbeats.h"

static void toggle_led(uint16_t led_pin, uint16_t probe_pin, uint32_t period_ms)
{
    TickType_t last_wake = 0U;

    for (;;) {
        (void)xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
        SIUL2.GPDO[led_pin].R ^= 1U;
        SIUL2.GPDO[probe_pin].R ^= 1U;
    }
}

void LedRedTask(void *arg)
{
    (void)arg;
    toggle_led(PC11, PA0, HEARTBEAT_LED_RED_PERIOD_MS);
}

void LedGreenTask(void *arg)
{
    (void)arg;
    toggle_led(PC12, PA1, HEARTBEAT_LED_GREEN_PERIOD_MS);
}

void LedBlueTask(void *arg)
{
    (void)arg;
    toggle_led(PC13, PA2, HEARTBEAT_LED_BLUE_PERIOD_MS);
}
