/*
 * bench_time.c - the 64-bit time base and the epoch of the release grid.
 *
 * PIT_0 channel 1 runs free from 0xFFFFFFFF at 40 MHz; its complement
 * counts up and wraps every 107 s. bench_now() extends it to 64 bits and
 * must run at least once per wrap: the idle hook and every release call
 * it, and no sleep lasts longer than one second.
 *
 * MPC5744PRM Rev. 6: 44.3.1 PIT_MCR, p. 1295; 44.3.4 PIT_LDVALn and
 * 44.3.5 PIT_CVALn, p. 1298; 44.3.6 PIT_TCTRLn, p. 1299; 44.3.7 PIT_TFLGn.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "bench.h"

#define PIT_TCTRL_TEN   0x1UL

volatile uint64_t bench_epoch;

static uint32_t last_lo;
static uint32_t hi;
static uint64_t win_start;
static uint64_t win_end;

void bench_time_init(void)
{
    PIT_0.MCR.R = 0x00000001UL;     /* module on, timers stop in debug mode */
    PIT_0.TIMER[BENCH_PIT_TS].TCTRL.R = 0UL;
    PIT_0.TIMER[BENCH_PIT_TS].LDVAL.R = 0xFFFFFFFFUL;
    PIT_0.TIMER[BENCH_PIT_TS].TCTRL.R = PIT_TCTRL_TEN;
}

uint32_t bench_now32(void)
{
    return ~PIT_0.TIMER[BENCH_PIT_TS].CVAL.R;
}

uint64_t bench_now(void)
{
    UBaseType_t mask = portSET_INTERRUPT_MASK_FROM_ISR();
    uint32_t lo = ~PIT_0.TIMER[BENCH_PIT_TS].CVAL.R;
    uint64_t t;

    if (lo < last_lo) {
        hi++;
    }
    last_lo = lo;
    t = ((uint64_t)hi << 32) | lo;
    portCLEAR_INTERRUPT_MASK_FROM_ISR(mask);
    return t;
}

int bench_in_window(uint64_t t)
{
    return (bench_diag.epoch_valid != 0U) && (t >= win_start) && (t < win_end);
}

/* Tick 0 of the kernel, in PIT counts. The port started PIT_0 channel 0
 * with LDVAL = BENCH_TICK_COUNTS - 1; it counts down and reloads at every
 * tick. The last reload was (LDVAL - CVAL) counts ago, and it was tick
 * xTickCount, or the next one when its interrupt is still pending. */
void bench_epoch_init(void)
{
    taskENTER_CRITICAL();
    if (bench_diag.epoch_valid == 0U) {
        TickType_t ticks = xTaskGetTickCount();
        uint32_t cval = PIT_0.TIMER[0].CVAL.R;
        uint32_t pending = PIT_0.TIMER[0].TFLG.R & 1UL;
        uint64_t now = bench_now();
        uint64_t reload = now - (uint64_t)((BENCH_TICK_COUNTS - 1UL) - cval);

        if (pending != 0UL) {
            ticks++;
        }
        bench_epoch = reload - (uint64_t)ticks * BENCH_TICK_COUNTS;
        win_start = bench_epoch + (uint64_t)BENCH_START_S * BENCH_PIT_HZ;
        win_end = win_start + (uint64_t)BENCH_WINDOW_S * BENCH_PIT_HZ;
        bench_diag.epoch = bench_epoch;
        bench_diag.epoch_valid = 1U;
#if BENCH_RELEASE_TIMER
        bench_deadline_start();
#endif
    }
    taskEXIT_CRITICAL();
}
