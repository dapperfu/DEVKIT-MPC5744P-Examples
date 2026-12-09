/*
 * timing.c - time stamps from PIT_0 channel 1 and the per-release timing
 * statistics of the periodic tasks.
 *
 * Implements: HB-TIM-001, HB-TIM-002, HB-RTOS-005
 *
 * MPC5744PRM Rev. 6:
 *   44.3.1 PIT Module Control Register (PIT_MCR), p. 1295
 *   44.3.4 Timer Load Value Register (PIT_LDVALn), p. 1298
 *   44.3.5 Current Timer Value Register (PIT_CVALn), p. 1298
 *   44.3.6 Timer Control Register (PIT_TCTRLn), p. 1299
 */
#include "MPC5744P.h"

#include "heartbeats.h"
#include "timing.h"

#define PIT_TS_CHANNEL  1U          /* channel 0 is the FreeRTOS tick */
#define PIT_TCTRL_TEN   0x1UL       /* timer enable, no TIE */

void timing_init(void)
{
    /* PIT_MCR[MDIS] = 0 (module on), [FRZ] = 1 (stops in debug mode). The
     * port writes the same value again when the scheduler starts. */
    PIT_0.MCR.R = 0x00000001UL;
    PIT_0.TIMER[PIT_TS_CHANNEL].TCTRL.R = 0UL;
    PIT_0.TIMER[PIT_TS_CHANNEL].LDVAL.R = 0xFFFFFFFFUL;
    PIT_0.TIMER[PIT_TS_CHANNEL].TCTRL.R = PIT_TCTRL_TEN;
}

uint32_t timing_now(void)
{
    /* PIT_CVAL counts down; its complement counts up */
    return ~PIT_0.TIMER[PIT_TS_CHANNEL].CVAL.R;
}

/* ------------------------------------------------------------------------
 * Release statistics. Each task updates only its own record, so no lock is
 * needed; readers (debugger, QMP, tests) may see a record half updated.
 * ---------------------------------------------------------------------- */

/* First release of each task: the origin of its phase error */
static uint32_t first_release[HB_TASK_COUNT];
static uint32_t prev_release[HB_TASK_COUNT];

void hb_task_release(hb_task_t task, uint32_t now, uint32_t nominal,
                     int delayed)
{
    volatile hb_task_timing_t *t = &heartbeat_diag.task[task];
    uint32_t n = t->releases;

    if (n == 0U) {
        first_release[task] = now;
        t->period_min = 0xFFFFFFFFUL;
        t->period_max = 0U;
        t->phase_min = 0;
        t->phase_max = 0;
    } else {
        uint32_t period = now - prev_release[task];
        int32_t dev = (int32_t)(period - nominal);
        uint32_t dev_abs = (dev < 0) ? (uint32_t)(-dev) : (uint32_t)dev;
        uint32_t sq_hi;
        uint32_t sq_lo;
        uint32_t lo;
        /* Phase error: where this release is against the ideal grid of the
         * first release. Wraps correctly for 107 s; the subtraction of
         * n * nominal is done modulo 2^32 as well. */
        int32_t phase = (int32_t)(now - first_release[task] - n * nominal);

        if (!delayed) {
            t->missed = t->missed + 1U;
        }
        if (period < t->period_min) {
            t->period_min = period;
        }
        if (period > t->period_max) {
            t->period_max = period;
        }
        t->dev_sum = t->dev_sum + dev;

        /* dev^2 as 64 bits in two words. A deviation beyond 65535 counts
         * (1.6 ms) saturates the square: such a release is already a
         * missed deadline. */
        if (dev_abs > 0xFFFFU) {
            dev_abs = 0xFFFFU;
        }
        sq_lo = dev_abs * dev_abs;
        sq_hi = t->dev_sq_hi;
        lo = t->dev_sq_lo + sq_lo;
        if (lo < sq_lo) {
            sq_hi++;
        }
        t->dev_sq_lo = lo;
        t->dev_sq_hi = sq_hi;

        t->phase_last = phase;
        if (phase < t->phase_min) {
            t->phase_min = phase;
        }
        if (phase > t->phase_max) {
            t->phase_max = phase;
        }
    }
    prev_release[task] = now;
    t->releases = n + 1U;
}
