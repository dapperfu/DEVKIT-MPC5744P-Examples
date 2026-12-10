/*
 * bench_tasks.c - the workload: four periodic tasks, each stamping its
 * release, setting its pin and doing a fixed amount of work. The smoke
 * test on the red and blue LEDs is not part of it (bench_heart.c).
 *
 * Tick variants: release n happens at tick ceil(n * tick_hz / rate), from
 * xTaskDelayUntil with increments of a whole and a remainder part, so the
 * average rate is exact and each release is as early as the tick allows.
 * A rate above the tick rate makes some increments 0: those releases run
 * straight after the previous one, in the same tick.
 *
 * Timer variants: the task blocks on its notification; the value is the
 * release number (bench_deadline.c).
 *
 * Both measure the release against the same exact grid,
 * epoch + ceil(n * 40 MHz / rate).
 *
 * MPC5744PRM Rev. 6: 16.2.11 SIUL2_MSCRn, p. 497; 16.2.13 SIUL2_GPDOn,
 * p. 501. SCH-29333 Rev. E1 sheet 9: D7, active low.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "bench.h"

typedef struct {
    const char *name;
    uint32_t rate;
    UBaseType_t priority;
    uint8_t pad;         /* toggled at every release, or BENCH_PAD_NONE */
} task_spec_t;

/* Rate monotonic: the higher the rate, the higher the priority. Red and
 * blue belong to the smoke test (bench_heart.c). */
static const task_spec_t spec[BENCH_TASKS] = {
    { "T3000", 3000U, 6U, BENCH_PAD_NONE },
    { "T1024", 1024U, 5U, BENCH_PAD_GREEN },
    { "T128",  128U,  4U, BENCH_PAD_NONE },
    { "T100",  100U,  3U, BENCH_PAD_NONE },
};

static StaticTask_t tcb[BENCH_TASKS];
static StackType_t stack[BENCH_TASKS][BENCH_STACK_WORDS];
static TaskHandle_t handle[BENCH_TASKS];

/* The exact grid of due times, as in bench_deadline.c */
typedef struct {
    uint32_t rate;
    uint32_t p_int;
    uint32_t p_rem;
    uint32_t frac;
    uint32_t n;
    uint64_t due;
    uint64_t prev;
    uint32_t have_prev;
} grid_t;

static void grid_init(grid_t *g, uint32_t rate)
{
    g->rate = rate;
    g->p_int = BENCH_PIT_HZ / rate;
    g->p_rem = BENCH_PIT_HZ % rate;
    g->frac = rate - 1U;
    g->n = 0U;
    g->due = bench_epoch;
    g->have_prev = 0U;
}

static void grid_to(grid_t *g, uint32_t n)
{
    while (g->n < n) {
        g->n++;
        g->due += g->p_int;
        g->frac += g->p_rem;
        if (g->frac >= g->rate) {
            g->frac -= g->rate;
            g->due++;
        }
    }
}

/* Account release n of task i, which happened at t */
static void release(uint32_t i, grid_t *g, uint32_t n, uint64_t t, uint32_t skipped)
{
    volatile bench_task_stats_t *s = &bench_diag.task[i];

    grid_to(g, n);
    if (bench_in_window(g->due) != 0) {
        int32_t lat = (int32_t)(int64_t)(t - g->due);

        if (s->releases == 0U) {
            s->lat_min = lat;
            s->lat_max = lat;
            s->period_min = 0xFFFFFFFFUL;
            s->period_max = 0U;
        }
        if (lat < s->lat_min) {
            s->lat_min = lat;
        }
        if (lat > s->lat_max) {
            s->lat_max = lat;
        }
        s->lat_sum = s->lat_sum + lat;
        s->lat_sq = s->lat_sq + (uint64_t)((int64_t)lat * lat);
        if (g->have_prev != 0U) {
            uint32_t period = (uint32_t)(t - g->prev);

            if (period < s->period_min) {
                s->period_min = period;
            }
            if (period > s->period_max) {
                s->period_max = period;
            }
        }
        if ((lat > (int32_t)g->p_int) || (skipped != 0U)) {
            s->missed = s->missed + ((skipped != 0U) ? skipped : 1U);
        }
        s->releases = s->releases + 1U;
    }
    g->prev = t;
    g->have_prev = 1U;
}

/* Toggle the task's pin, if it has one */
static void set_pin(const task_spec_t *sp)
{
    if (sp->pad != BENCH_PAD_NONE) {
        SIUL2.GPDO[sp->pad].R = (uint8_t)(SIUL2.GPDO[sp->pad].R ^ 1U);
    }
}

static void work(void)
{
    volatile uint32_t sink = 0U;
    uint32_t k;

    for (k = 0U; k < BENCH_WORK_LOOPS; k++) {
        sink = sink + k;
    }
}

static void bench_task(void *arg)
{
    uint32_t i = (uint32_t)arg;
    const task_spec_t *sp = &spec[i];
    grid_t g;

    bench_epoch_init();          /* the first task to run sets it */
    grid_init(&g, sp->rate);

#if BENCH_RELEASE_TIMER
    {
        uint32_t last = 0U;
        uint32_t have_last = 0U;

        for (;;) {
            uint32_t n = 0U;
            uint64_t t;
            uint32_t skipped = 0U;

            (void)xTaskNotifyWait(0U, 0U, &n, portMAX_DELAY);
            t = bench_now();
            set_pin(sp);
            if ((have_last != 0U) && (n > last + 1U)) {
                skipped = n - last - 1U;
            }
            last = n;
            have_last = 1U;
            release(i, &g, n, t, skipped);
            work();
        }
    }
#else
    {
        TickType_t last_wake = 0U;              /* tick 0: the epoch */
        uint32_t k_int = BENCH_TICK_HZ / sp->rate;
        uint32_t k_rem = BENCH_TICK_HZ % sp->rate;
        uint32_t k_frac = sp->rate - 1U;        /* ceil */
        uint32_t n = 0U;

        for (;;) {
            uint64_t t = bench_now();
            TickType_t inc = k_int;

            set_pin(sp);
            release(i, &g, n, t, 0U);
            work();
            n++;
            k_frac += k_rem;
            if (k_frac >= sp->rate) {
                k_frac -= sp->rate;
                inc++;
            }
            if (inc != 0U) {
                (void)xTaskDelayUntil(&last_wake, inc);
            }
        }
    }
#endif
}

void bench_pads_init(void)
{
    SIUL2.GPDO[BENCH_PAD_GREEN].R = BENCH_LED_OFF;
    SIUL2.MSCR[BENCH_PAD_GREEN].B.SSS = 0U;     /* GPIO */
    SIUL2.MSCR[BENCH_PAD_GREEN].B.OBE = 1U;     /* output buffer on */
}

void bench_create_tasks(void)
{
    uint32_t i;

    for (i = 0U; i < BENCH_TASKS; i++) {
        handle[i] = xTaskCreateStatic(bench_task, spec[i].name,
                                      BENCH_STACK_WORDS, (void *)i,
                                      spec[i].priority, stack[i], &tcb[i]);
        configASSERT(handle[i] != NULL);
#if BENCH_RELEASE_TIMER
        bench_deadline_add(i, handle[i], spec[i].rate);
#endif
    }
}
