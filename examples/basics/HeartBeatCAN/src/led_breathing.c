/*
 * @file led_breathing.c
 * @brief LED task at 2 ms and pot task at 20 ms.
 *
 * The phase advances by the STM time that actually elapsed, so a late
 * wake does not stretch the breath. The frequency word is written by
 * the pot task and read by the LED task. Spec section 7.
 * Verifies: HBC-T007, HBC-T008, HBC-T009, HBC-T016.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "adc.h"
#include "diagnostics.h"
#include "etimer_pwm.h"
#include "led_breathing.h"
#include "stm.h"

static void led_task(void *argument)
{
    TickType_t wake;
    uint32_t phase;
    uint32_t previous;
    uint32_t now;
    uint32_t frequency;

    (void)argument;
    phase = 0U;
    previous = stm_now();
    wake = xTaskGetTickCount();

    for (;;) {
        (void)xTaskDelayUntil(&wake, HBC_LED_UPDATE_MS);
        now = stm_now();
        frequency = led_frequency_q16;
        led_phase_advance(&phase, frequency, now - previous);
        previous = now;
        etimer_pwm_set_duty(led_duty_from_phase(phase));
    }
}

static void pot_task(void *argument)
{
    TickType_t wake;
    TickType_t last_summary;
    uint16_t history[4];
    uint8_t count;
    uint8_t index;
    uint8_t i;
    uint16_t filtered;
    uint32_t frequency;
    uint32_t taken;
    int fault;

    (void)argument;
    count = 0U;
    index = 0U;
    for (i = 0U; i < 4U; i++) {
        history[i] = 0U;
    }
    wake = xTaskGetTickCount();
    last_summary = wake;

    for (;;) {
        (void)xTaskDelayUntil(&wake, HBC_POT_PERIOD_MS);
        adc_start();
        taken = ulTaskNotifyTake(pdTRUE, HBC_ADC_TIMEOUT_MS);
        if (taken == 0U) {
            diag_adc_timeout();
        } else {
            filtered = led_filter_sample(history, &count, &index,
                                         adc_last_sample());
            frequency = led_frequency_q16_from_adc(filtered,
                                                   (uint16_t)HBC_ADC_MIN_DEFAULT,
                                                   (uint16_t)HBC_ADC_MAX_DEFAULT,
                                                   &fault);
            if (fault != 0) {
                diag_adc_span_fault();
            }
            led_frequency_q16 = frequency;
        }
        if ((int32_t)(xTaskGetTickCount() - last_summary) >=
            (int32_t)HBC_PERIOD_U8_INC_MS) {
            diag_summarize(stm_now());
            last_summary = xTaskGetTickCount();
        }
    }
}

void led_create_tasks(void)
{
    static StackType_t led_stack[HBC_STACK_LED];
    static StaticTask_t led_tcb;
    static StackType_t pot_stack[HBC_STACK_POT];
    static StaticTask_t pot_tcb;
    TaskHandle_t pot;

    (void)xTaskCreateStatic(led_task, "led", HBC_STACK_LED, NULL,
                            HBC_PRIO_LED, led_stack, &led_tcb);
    pot = xTaskCreateStatic(pot_task, "pot", HBC_STACK_POT, NULL,
                            HBC_PRIO_POT, pot_stack, &pot_tcb);
    /* Bound before the scheduler starts. Conversions begin in the task. */
    adc_bind_task(pot);
}
