/*
 * cpu_load.c - measured synthetic workloads BENCH-001 .. BENCH-015.
 * Implements: SQ-BENCH-001
 *
 * Utilisation is measured with STM, not inferred from the request.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "sq_bench.h"
#include "sq_pit.h"
#include "sq_stm.h"

static TaskHandle_t load_task;
static StaticTask_t load_tcb;
static StackType_t load_stack[SQ_TASK_STACK_WORDS];
static volatile uint32_t load_run;
static uint32_t sram_buf[256];

static uint32_t target_pct(uint32_t bench)
{
    switch (bench) {
    case SQ_BENCH_CPU_10:  return 10U;
    case SQ_BENCH_CPU_25:  return 25U;
    case SQ_BENCH_CPU_50:  return 50U;
    case SQ_BENCH_CPU_75:  return 75U;
    case SQ_BENCH_CPU_90:  return 90U;
    case SQ_BENCH_CPU_100: return 100U;
    default:               return 0U;
    }
}

static void busy_spin(uint32_t iters)
{
    volatile uint32_t i;
    for (i = 0U; i < iters; i++) {
    }
}

static void flash_touch(void)
{
    volatile const uint32_t *p = (const uint32_t *)0x00FC0000UL;
    volatile uint32_t sum = 0U;
    uint32_t i;
    for (i = 0U; i < 64U; i++) {
        sum = sum + p[i];
    }
    (void)sum;
}

static void sram_touch(void)
{
    uint32_t i;
    for (i = 0U; i < 256U; i++) {
        sram_buf[i] = sram_buf[i] + i;
    }
}

static void float_touch(void)
{
    volatile float a = 1.0f;
    volatile float b = 1.0001f;
    uint32_t i;
    for (i = 0U; i < 64U; i++) {
        a = a * b + 0.5f;
    }
    (void)a;
}

static void load_task_fn(void *param)
{
    uint32_t window = SQ_STM_CLOCK_HZ / 100U; /* 10 ms window */
    uint32_t iters = 1000U;
    (void)param;

    while (load_run != 0U) {
        uint32_t t0 = sq_stm_now();
        uint32_t busy = 0U;
        uint32_t bench = sq_control.bench;
        uint32_t pct = target_pct(bench);
        uint32_t budget;

        sq_stats.requested_cpu_pct = pct;
        budget = (window / 100U) * pct;

        if (bench == SQ_BENCH_IDLE) {
            vTaskDelay(1);
            sq_stats.measured_cpu_pct = 0U;
            continue;
        }

        if (bench == SQ_BENCH_IRQ_HI) {
            sq_pit_contention_start(SQ_PIT_CLOCK_HZ / 5000U, 12U);
        } else if (bench == SQ_BENCH_IRQ_LO) {
            sq_pit_contention_start(SQ_PIT_CLOCK_HZ / 5000U, 4U);
        }

        while ((sq_stm_now() - t0) < window) {
            uint32_t slice = sq_stm_now();
            switch (bench) {
            case SQ_BENCH_FLASH:
                flash_touch();
                break;
            case SQ_BENCH_SRAM:
                sram_touch();
                break;
            case SQ_BENCH_FLOAT:
                float_touch();
                break;
            case SQ_BENCH_CAN:
                /* Loopback traffic would need FlexCAN init; burn time as
                 * a stand-in until CAN is armed in a later stage. */
                busy_spin(iters);
                break;
            case SQ_BENCH_DMA:
                sram_touch();
                break;
            case SQ_BENCH_COMBO:
                flash_touch();
                sram_touch();
                float_touch();
                busy_spin(iters);
                break;
            default:
                busy_spin(iters);
                break;
            }
            busy = busy + (sq_stm_now() - slice);
            if (pct < 100U && busy >= budget) {
                while ((sq_stm_now() - t0) < window) {
                    /* idle until the window ends */
                }
                break;
            }
        }

        {
            uint32_t elapsed = sq_stm_now() - t0;
            if (elapsed == 0U) {
                elapsed = 1U;
            }
            sq_stats.measured_cpu_pct = (busy * 100U) / elapsed;
            /* Trim spin length toward the requested band. */
            if (pct > 0U && pct < 100U) {
                if (sq_stats.measured_cpu_pct + 2U < pct && iters < 100000U) {
                    iters = iters + (iters / 8U) + 1U;
                } else if (sq_stats.measured_cpu_pct > pct + 2U && iters > 8U) {
                    iters = iters - (iters / 8U);
                }
            }
        }

        if (bench == SQ_BENCH_IRQ_HI || bench == SQ_BENCH_IRQ_LO) {
            /* leave contention running for the test window */
        }
    }
    sq_pit_contention_stop();
    for (;;) {
        vTaskSuspend(0);
    }
}

void sq_load_start(void)
{
    load_run = 1U;
    if (sq_control.bench == SQ_BENCH_IDLE) {
        sq_stats.requested_cpu_pct = 0U;
        sq_stats.measured_cpu_pct = 0U;
        return;
    }
    load_task = xTaskCreateStatic(load_task_fn, "load", SQ_TASK_STACK_WORDS,
                                  0, SQ_LOAD_TASK_PRIORITY, load_stack,
                                  &load_tcb);
    (void)load_task;
}

void sq_load_stop(void)
{
    load_run = 0U;
    sq_pit_contention_stop();
}
