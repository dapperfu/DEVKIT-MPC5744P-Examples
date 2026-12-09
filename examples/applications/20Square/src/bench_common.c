/*
 * bench_common.c - control block, stats, and shared GPIO counter step.
 * Implements: SQ-CTL-001, SQ-MODE-001
 */
#include "sq_bench.h"
#include "sq_gpio.h"
#include "sq_stm.h"

volatile sq_control_t sq_control;
volatile sq_stats_t sq_stats;

static uint32_t prev_counter;

void sq_control_init_defaults(void)
{
    sq_control.magic = SQ_CTL_MAGIC;
    sq_control.version = SQ_CTL_VERSION;
    sq_control.mode = SQ_MODE_A_BAREMETAL;
    sq_control.stage = 0U;
    sq_control.bench = SQ_BENCH_IDLE;
    sq_control.prio_scheme = SQ_PRIO_EQUAL;
    sq_control.settle_s = SQ_SETTLE_S;
    sq_control.run_s = SQ_RUN_S;
    sq_control.start = 1U;  /* run immediately with defaults */

    prev_counter = 0U;
    sq_stats.counter = 0U;
    sq_stats.latency_min = 0xFFFFFFFFUL;
    sq_stats.exec_min = 0xFFFFFFFFUL;
}

void sq_gpio_step_changed(void)
{
    uint32_t counter;
    uint32_t changed;

    counter = (sq_stats.counter + 1U) & SQ_GPIO_COUNTER_MASK;
    changed = counter ^ prev_counter;
    sq_gpio_write_changed(counter, changed);
    prev_counter = counter;
    sq_stats.counter = counter;
    sq_stats.gpio_writes = sq_stats.gpio_writes + 1U;
}

void sq_gpio_step_parallel(void)
{
    uint32_t counter;
    uint32_t stores;

    counter = (sq_stats.counter + 1U) & SQ_GPIO_COUNTER_MASK;
    stores = sq_gpio_write_parallel(counter);
    prev_counter = counter;
    sq_stats.counter = counter;
    sq_stats.gpio_writes = sq_stats.gpio_writes + stores;
}
