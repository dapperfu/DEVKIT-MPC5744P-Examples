/*
 * bench_isr.c - the diagnostics record, and the bookkeeping every handler
 * does: count it and time it, in the window.
 *
 * The time is from the handler's entry to its exit. The port's entry and
 * exit code (portasm.S: context save, IACKR, EOIR, any task switch) is
 * not in it, so it is a lower bound on what an interrupt costs.
 */
#include <stddef.h>

#include "FreeRTOS.h"
#include "task.h"

#include "bench.h"

volatile bench_diag_t bench_diag = {
    BENCH_DIAG_MAGIC, BENCH_DIAG_VERSION, BENCH_VARIANT, BENCH_TICK_HZ,
    BENCH_WINDOW_S, BENCH_START_S, BENCH_WORK_LOOPS
};

/* The layout tools/bench_sil.py decodes */
_Static_assert(sizeof(bench_task_stats_t) == 40U, "bench_task_stats_t");
_Static_assert(offsetof(bench_diag_t, epoch) == 32U, "bench_diag_t.epoch");
_Static_assert(offsetof(bench_diag_t, task) == 40U, "bench_diag_t.task");
_Static_assert(offsetof(bench_diag_t, tick_isrs) == 200U, "bench_diag_t.tick_isrs");
_Static_assert(sizeof(bench_diag_t) == 256U, "bench_diag_t");

/* Every tick handled, in or out of the window (bench_idle.c) */
volatile uint32_t bench_tick_isr_total;
/* Every count spent in the handlers, in or out of the window */
volatile uint32_t bench_isr_total_counts;

#if BENCH_IDLE_SLEEP
/* portasm.S saved the interrupted context on the task's stack and stored
 * the stack pointer in pxCurrentTCB->pxTopOfStack; word 2 is SRR0, where
 * the task resumes. An interrupt taken between the "wrteei 1" and the
 * "wait" of bench_wait would otherwise make the idle task wait for the
 * next interrupt after this one: step over the wait instead. */
extern void * volatile pxCurrentTCB;

static void skip_wait(void)
{
    uint32_t *frame = *(uint32_t * const *)pxCurrentTCB;

    if (frame[2] == (uint32_t)bench_wait_insn) {
        frame[2] += 4U;     /* wait is a 32-bit instruction */
    }
}
#endif

void bench_isr_enter(uint32_t *t_in)
{
    *t_in = bench_now32();
#if BENCH_IDLE_SLEEP
    skip_wait();
#endif
}

void bench_isr_leave(uint32_t t_in, volatile uint64_t *count)
{
    uint64_t t = bench_now();
    uint32_t spent = (uint32_t)t - t_in;

    bench_isr_total_counts += spent;
    if (bench_in_window(t) != 0) {
        *count = *count + 1U;
        bench_diag.isr_counts = bench_diag.isr_counts + spent;
    }
}

/* Vector 226, PIT_0 channel 0: the FreeRTOS tick */
void bench_tick_isr(void)
{
    uint32_t t_in;

    bench_isr_enter(&t_in);
    bench_tick_isr_total++;
    vPortTickISR();
    bench_isr_leave(t_in, &bench_diag.tick_isrs);
}
