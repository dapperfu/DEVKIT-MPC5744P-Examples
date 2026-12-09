/*
 * bench_idle.c - what the idle task measures, and the tickless idle sleep
 * of the variants idle1k and tickless.
 *
 * Idle time, spinning: the idle hook stamps every pass of the idle loop.
 * A gap no longer than twice the shortest pass is idle time; a longer gap
 * had an interrupt or another task in it and is left out.
 *
 * Idle time, sleeping: the time in wait, less the time the handlers that
 * woke the core took.
 *
 * Tickless idle (configUSE_TICKLESS_IDLE 2): the kernel calls
 * bench_suppress_ticks_and_sleep() from the idle task, with the scheduler
 * suspended, when no task is due for two ticks or more. It sets PIT_0
 * channel 0, the tick, to expire once at the tick boundary where the next
 * task is due (or a second ahead), and waits. Whatever woke the core, it
 * then works out how many ticks went by from PIT_0 channel 1, steps the
 * kernel's tick count by those the tick handler did not count, and starts
 * the tick again on its grid. So kernel time stays on the epoch's grid.
 *
 * MPC5744PRM Rev. 6: 44.3.4 PIT_LDVALn, p. 1298 (a new LDVAL is taken at
 * the next reload; enabling TEN starts from LDVAL); 44.3.6 PIT_TCTRLn,
 * p. 1299.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "bench.h"

static uint32_t idle_last;
static uint32_t idle_min_pass = 0xFFFFFFFFUL;

void bench_idle_measure(void)
{
    uint64_t t = bench_now();
    uint32_t lo = (uint32_t)t;
    uint32_t d = lo - idle_last;

    idle_last = lo;
    if ((d != 0U) && (d < idle_min_pass)) {
        idle_min_pass = d;
    }
    if (bench_in_window(t) != 0) {
        bench_diag.idle_hook_calls = bench_diag.idle_hook_calls + 1U;
        if (d <= 2U * idle_min_pass) {
            bench_diag.idle_spin_counts = bench_diag.idle_spin_counts + d;
        }
    }
}

void vApplicationIdleHook(void)
{
    bench_idle_measure();
}

#if BENCH_IDLE_SLEEP

#define PIT_TCTRL_TEN   0x1UL
#define PIT_TCTRL_TIE   0x2UL
#define MIN_COUNTS      40U          /* 1 us */
#define MIN_SLEEP       400U         /* 10 us: not worth stopping the tick */

extern volatile uint32_t bench_isr_total_counts;

/* Start PIT_0 channel 0 so that it expires at `at`, then every tick */
static void tick_restart(uint64_t at)
{
    uint64_t now = bench_now();
    uint64_t delta = (at > now) ? (at - now) : 0U;

    if (delta < MIN_COUNTS) {
        delta = MIN_COUNTS;
    }
    PIT_0.TIMER[0].TCTRL.R = 0UL;
    PIT_0.TIMER[0].TFLG.R = 1UL;
    PIT_0.TIMER[0].LDVAL.R = (uint32_t)delta - 1UL;
    PIT_0.TIMER[0].TCTRL.R = PIT_TCTRL_TIE | PIT_TCTRL_TEN;
    PIT_0.TIMER[0].LDVAL.R = BENCH_TICK_COUNTS - 1UL;   /* from the next reload */
}

void bench_suppress_ticks_and_sleep(uint32_t expected_idle_ticks)
{
    uint32_t sleep_ticks = expected_idle_ticks;
    TickType_t tick0;
    uint64_t base;
    uint64_t wake;
    uint64_t t0;
    uint64_t t1;
    uint32_t ticks_before;
    uint32_t isr_before;
    uint32_t pended;
    uint32_t elapsed_ticks;
    uint32_t step;

    if (bench_diag.epoch_valid == 0U) {
        return;
    }
    if (sleep_ticks > BENCH_MAX_SLEEP_TICKS) {
        sleep_ticks = BENCH_MAX_SLEEP_TICKS;
    }

    portDISABLE_INTERRUPTS();
    if ((eTaskConfirmSleepModeStatus() == eAbortSleep) ||
        ((PIT_0.TIMER[0].TFLG.R & 1UL) != 0UL)) {
        /* A task became ready, or a tick is pending: not now */
        portENABLE_INTERRUPTS();
        return;
    }

    tick0 = xTaskGetTickCount();
    base = bench_epoch + (uint64_t)tick0 * BENCH_TICK_COUNTS;
    wake = base + (uint64_t)sleep_ticks * BENCH_TICK_COUNTS;
    t0 = bench_now();
    if (wake < t0 + MIN_SLEEP) {
        portENABLE_INTERRUPTS();
        return;
    }

    tick_restart(wake);
    ticks_before = bench_tick_isr_total;
    isr_before = bench_isr_total_counts;

    bench_wait();                /* interrupts on, wait, interrupts off */

    t1 = bench_now();
    pended = bench_tick_isr_total - ticks_before;
    if (bench_in_window(t1) != 0) {
        bench_diag.sleeps = bench_diag.sleeps + 1U;
        bench_diag.idle_sleep_counts = bench_diag.idle_sleep_counts +
            ((uint32_t)(t1 - t0) - (bench_isr_total_counts - isr_before));
    }

    /* Ticks since tick0; the handler counted `pended` of them already
     * (held pending in the kernel while the scheduler is suspended). */
    elapsed_ticks = (uint32_t)(t1 - base) / BENCH_TICK_COUNTS;
    step = (elapsed_ticks > pended) ? (elapsed_ticks - pended) : 0U;
    if (step > expected_idle_ticks) {
        step = expected_idle_ticks;     /* vTaskStepTick's limit */
    }
    if (step != 0U) {
        vTaskStepTick(step);
    }
    if (pended == 0U) {
        /* Woken by something else: the tick has not expired. Put it back
         * on its grid, at the next boundary. */
        tick_restart(base + (uint64_t)(elapsed_ticks + 1U) * BENCH_TICK_COUNTS);
    }
    portENABLE_INTERRUPTS();
}

#endif /* BENCH_IDLE_SLEEP */
