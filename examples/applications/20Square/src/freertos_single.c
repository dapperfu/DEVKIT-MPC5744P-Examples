/*
 * freertos_single.c - Mode C: one FreeRTOS task notified by the PIT ISR.
 * Implements: SQ-MODE-C
 */
#include "FreeRTOS.h"
#include "task.h"

#include "sq_bench.h"
#include "sq_gpio.h"
#include "sq_pit.h"
#include "sq_stm.h"

static TaskHandle_t gpio_task;
static StaticTask_t gpio_tcb;
static StackType_t gpio_stack[SQ_TASK_STACK_WORDS];
static volatile uint32_t isr_stamp;
static volatile uint32_t active;

void sq_freertos_set_active(uint32_t v)
{
    active = v;
}

uint32_t sq_freertos_mode_active(void)
{
    return active;
}

void sq_freertos_on_pit(void)
{
    BaseType_t woken = pdFALSE;

    isr_stamp = sq_stm_now();
    if (sq_control.mode == SQ_MODE_D_FREERTOS_TEN) {
        extern void sq_freertos_multi_on_pit(BaseType_t *woken);
        sq_freertos_multi_on_pit(&woken);
    } else if (gpio_task != 0) {
        if (xTaskNotifyFromISR(gpio_task, 1U, eSetBits, &woken) == pdFAIL) {
            sq_stats.missed_notifications =
                sq_stats.missed_notifications + 1U;
        }
    }
    portYIELD_FROM_ISR(woken);
}

uint32_t sq_freertos_isr_stamp(void)
{
    return isr_stamp;
}

static void gpio_task_fn(void *param)
{
    (void)param;
    for (;;) {
        uint32_t t_release;
        uint32_t t_done;
        uint32_t latency;
        uint32_t note = 0U;

        if (xTaskNotifyWait(0U, 0xFFFFFFFFUL, &note, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        t_release = sq_stm_now();
        latency = t_release - isr_stamp;
        if (latency < sq_stats.latency_min) {
            sq_stats.latency_min = latency;
        }
        if (latency > sq_stats.latency_max) {
            sq_stats.latency_max = latency;
        }
        sq_gpio_step_changed();
        t_done = sq_stm_now();
        {
            uint32_t dt = t_done - t_release;
            if (dt < sq_stats.exec_min) {
                sq_stats.exec_min = dt;
            }
            if (dt > sq_stats.exec_max) {
                sq_stats.exec_max = dt;
            }
        }
    }
}

void sq_mode_c_start(void)
{
    uint32_t irq_hz = sq_pit_stage_irq_hz(sq_control.stage);
    uint32_t ldval = 0U;
    uint32_t actual = 0U;

    sq_freertos_set_active(1U);
    gpio_task = xTaskCreateStatic(gpio_task_fn, "gpioC", SQ_TASK_STACK_WORDS,
                                  0, SQ_GPIO_TASK_PRIORITY, gpio_stack,
                                  &gpio_tcb);
    (void)sq_pit_quantize(irq_hz, &ldval, &actual);
    sq_stats.requested_irq_hz = irq_hz;
    sq_stats.actual_irq_hz = actual;
    sq_stats.pit_ldval = ldval;
    sq_pit_gpio_start(ldval, 8U);
}
