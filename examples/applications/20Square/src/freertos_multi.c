/*
 * freertos_multi.c - Mode D: ten FreeRTOS tasks, one per GPIO bit.
 * Implements: SQ-MODE-D
 */
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "sq_bench.h"
#include "sq_config.h"
#include "sq_pit.h"
#include "sq_stm.h"

static TaskHandle_t tasks[SQ_GPIO_COUNT];
static StaticTask_t tcbs[SQ_GPIO_COUNT];
static StackType_t stacks[SQ_GPIO_COUNT][SQ_TASK_STACK_WORDS];
static volatile uint32_t next_counter;

static const uint8_t pad_map[SQ_GPIO_COUNT] = {
    SQ_GPIO10_PAD, SQ_GPIO09_PAD, SQ_GPIO08_PAD, SQ_GPIO07_PAD,
    SQ_GPIO06_PAD, SQ_GPIO05_PAD, SQ_GPIO04_PAD, SQ_GPIO03_PAD,
    SQ_GPIO02_PAD, SQ_GPIO01_PAD
};

extern void sq_freertos_set_active(uint32_t v);
extern uint32_t sq_freertos_isr_stamp(void);

void sq_freertos_multi_on_pit(BaseType_t *woken)
{
    uint32_t prev = sq_stats.counter;
    uint32_t counter = (prev + 1U) & SQ_GPIO_COUNTER_MASK;
    uint32_t changed = counter ^ prev;
    uint32_t bit;

    next_counter = counter;
    for (bit = 0U; bit < SQ_GPIO_COUNT; bit++) {
        if ((changed & (1U << bit)) != 0U && tasks[bit] != 0) {
            if (xTaskNotifyFromISR(tasks[bit], 1U, eSetBits, woken) == pdFAIL) {
                sq_stats.missed_notifications =
                    sq_stats.missed_notifications + 1U;
            }
        }
    }
    sq_stats.counter = counter;
}

static void bit_task(void *param)
{
    uint32_t bit = (uint32_t)(uintptr_t)param;

    for (;;) {
        uint32_t note = 0U;
        uint32_t t0;
        uint32_t level;
        uint32_t stamp;

        if (xTaskNotifyWait(0U, 0xFFFFFFFFUL, &note, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        t0 = sq_stm_now();
        stamp = sq_freertos_isr_stamp();
        {
            uint32_t latency = t0 - stamp;
            if (latency < sq_stats.latency_min) {
                sq_stats.latency_min = latency;
            }
            if (latency > sq_stats.latency_max) {
                sq_stats.latency_max = latency;
            }
        }
        level = (next_counter >> bit) & 1U;
        SIUL2.GPDO[pad_map[bit]].R = level;
        sq_stats.gpio_writes = sq_stats.gpio_writes + 1U;
    }
}

void sq_mode_d_start(void)
{
    uint32_t bit;
    uint32_t irq_hz = sq_pit_stage_irq_hz(sq_control.stage);
    uint32_t ldval = 0U;
    uint32_t actual = 0U;
    UBaseType_t prio;

    sq_freertos_set_active(1U);

    for (bit = 0U; bit < SQ_GPIO_COUNT; bit++) {
        if (sq_control.prio_scheme == SQ_PRIO_DISTINCT) {
            prio = (UBaseType_t)(3U + bit);
            if (prio >= (UBaseType_t)configMAX_PRIORITIES) {
                prio = (UBaseType_t)(configMAX_PRIORITIES - 1U);
            }
        } else {
            prio = SQ_GPIO_TASK_PRIORITY;
        }
        tasks[bit] = xTaskCreateStatic(bit_task, "gpioD", SQ_TASK_STACK_WORDS,
                                       (void *)(uintptr_t)bit, prio,
                                       stacks[bit], &tcbs[bit]);
    }

    (void)sq_pit_quantize(irq_hz, &ldval, &actual);
    sq_stats.requested_irq_hz = irq_hz;
    sq_stats.actual_irq_hz = actual;
    sq_stats.pit_ldval = ldval;
    sq_pit_gpio_start(ldval, 8U);
}
