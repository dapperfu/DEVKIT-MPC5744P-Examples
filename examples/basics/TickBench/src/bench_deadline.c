/*
 * bench_deadline.c - releases from a deadline timer instead of the tick
 * (variants timer1k and tickless).
 *
 * One PIT channel serves every task: it is set to expire at the earliest
 * due release of any task, as a one-shot. Its handler notifies each task
 * that is due, with the release number as the notification value, and
 * sets the channel again for the next one. The slots are the tasks and
 * the smoke test (bench_heart.c). A release is due at
 * epoch + ceil(n * 40 MHz / rate) PIT counts, kept as a whole part and a
 * remainder, so the grid never drifts and needs no division at run time.
 *
 * MPC5744PRM Rev. 6: 44.3.4 PIT_LDVALn, p. 1298 (a channel enabled with
 * TEN counts down from LDVAL); 44.3.6 PIT_TCTRLn, p. 1299; 44.3.7
 * PIT_TFLGn (write 1 to clear); 7.4.6.2 INTC vectors, p. 193 (228:
 * PIT_0 channel 2).
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "bench.h"

#define PIT_TCTRL_TEN   0x1UL
#define PIT_TCTRL_TIE   0x2UL
#define PSR_CPU0        0x8000U
#define MIN_COUNTS      40U          /* 1 us: never set a deadline in the past */

typedef struct {
    TaskHandle_t task;
    uint32_t rate;
    uint32_t p_int;      /* 40 MHz / rate: whole counts per period */
    uint32_t p_rem;      /* and the remainder, in 1/rate counts */
    uint32_t frac;
    uint32_t n;          /* release number of due */
    uint64_t due;
} deadline_t;

static deadline_t dl[BENCH_RELEASES];

void bench_deadline_add(uint32_t index, void *task_handle, uint32_t rate_hz)
{
    configASSERT(index < BENCH_RELEASES);
    dl[index].task = (TaskHandle_t)task_handle;
    dl[index].rate = rate_hz;
    dl[index].p_int = BENCH_PIT_HZ / rate_hz;
    dl[index].p_rem = BENCH_PIT_HZ % rate_hz;
}

static void advance(deadline_t *d)
{
    d->n++;
    d->due += d->p_int;
    d->frac += d->p_rem;
    if (d->frac >= d->rate) {
        d->frac -= d->rate;
        d->due++;
    }
}

/* Set channel 2 to expire at the earliest due release */
static void arm(void)
{
    uint64_t next = UINT64_MAX;
    uint64_t now;
    uint64_t delta;
    uint32_t i;

    for (i = 0U; i < BENCH_RELEASES; i++) {
        if ((dl[i].task != NULL) && (dl[i].due < next)) {
            next = dl[i].due;
        }
    }
    now = bench_now();
    delta = (next > now) ? (next - now) : 0U;
    if (delta < MIN_COUNTS) {
        delta = MIN_COUNTS;
    }
    if (delta > 0xFFFFFFFFULL) {
        delta = 0xFFFFFFFFULL;
    }
    PIT_0.TIMER[BENCH_PIT_DEADLINE].TCTRL.R = 0UL;
    PIT_0.TIMER[BENCH_PIT_DEADLINE].TFLG.R = 1UL;
    PIT_0.TIMER[BENCH_PIT_DEADLINE].LDVAL.R = (uint32_t)delta - 1UL;
    PIT_0.TIMER[BENCH_PIT_DEADLINE].TCTRL.R = PIT_TCTRL_TIE | PIT_TCTRL_TEN;
}

/* From bench_epoch_init(), in a critical section: the grid starts at the
 * epoch; releases already past are not made (they are before the window). */
void bench_deadline_start(void)
{
    uint64_t now = bench_now() + MIN_COUNTS;
    uint32_t i;

    for (i = 0U; i < BENCH_RELEASES; i++) {
        deadline_t *d = &dl[i];

        if (d->task == NULL) {
            continue;
        }
        d->n = 0U;
        d->due = bench_epoch;
        d->frac = d->rate - 1U;      /* ceil: (n * clock + rate - 1) / rate */
        while (d->due <= now) {
            advance(d);
        }
    }
    INTC_0.PSR[BENCH_DEADLINE_VECTOR].R = (uint16_t)(PSR_CPU0 | BENCH_DEADLINE_PRIORITY);
    arm();
}

/* Vector 228, PIT_0 channel 2 */
void bench_deadline_isr(void)
{
    BaseType_t woken = pdFALSE;
    uint32_t t_in;
    uint64_t now;
    uint32_t i;

    bench_isr_enter(&t_in);
    PIT_0.TIMER[BENCH_PIT_DEADLINE].TCTRL.R = 0UL;
    PIT_0.TIMER[BENCH_PIT_DEADLINE].TFLG.R = 1UL;

    now = bench_now();
    for (i = 0U; i < BENCH_RELEASES; i++) {
        deadline_t *d = &dl[i];
        uint32_t n;

        if ((d->task == NULL) || (d->due > now)) {
            continue;
        }
        /* Due: notify the latest due release. Releases more than one
         * behind are overwritten, and the task counts them as missed. */
        do {
            n = d->n;
            advance(d);
        } while (d->due <= now);
        (void)xTaskNotifyFromISR(d->task, n, eSetValueWithOverwrite, &woken);
    }
    arm();
    bench_isr_leave(t_in, &bench_diag.deadline_isrs);
    portYIELD_FROM_ISR(woken);
}
