/*
 * bench.h - TickBench: one workload, five ways for FreeRTOS to release it.
 *
 * The workload is four periodic tasks. Two of the rates are not a whole
 * number of 1 ms ticks:
 *
 *   Task     Rate      Period        Priority  Pin
 *   T3000    3000 Hz   333.333 us    6         -
 *   T1024    1024 Hz   976.5625 us   5         green (PC12), toggles
 *   T128      128 Hz   7.8125 ms     4         -
 *   T100      100 Hz   10 ms         3         -
 *
 * Each release stamps the time, sets its pin, and does a fixed amount of
 * work. The variant (BENCH_VARIANT, from the Makefile) chooses how the
 * tasks are released and what the idle task does:
 *
 *   1 tick1k    1 kHz tick, xTaskDelayUntil, idle spins
 *   2 tick10k  10 kHz tick, xTaskDelayUntil, idle spins
 *   3 idle1k    1 kHz tick, xTaskDelayUntil, tickless idle (wait)
 *   4 timer1k   1 kHz tick, deadline timer releases, idle spins
 *   5 tickless  1 kHz tick, deadline timer releases, tickless idle (wait)
 *
 * In variant 5 no task waits on the tick: the kernel has nothing to time,
 * so the idle task stops the tick and sleeps until the deadline timer's
 * next release. That is as close to a tickless kernel as FreeRTOS gets
 * without changing the kernel.
 *
 * The release times are on an exact grid from one epoch: release n of a
 * task at rate r is due at epoch + ceil(n * 40 MHz / r) PIT counts.
 *
 * A board smoke test runs in addition to the workload, in a thread of its
 * own that is not measured (bench_heart.c), at the lowest priority above
 * idle, released 1000 times a second the way the variant releases the
 * workload:
 *
 *   - the red LED beats like a heart at 1 Hz, the pattern of Linux's
 *     heartbeat LED trigger (drivers/leds/trigger/ledtrig-heartbeat.c):
 *     on 0 .. 70 ms and 250 .. 320 ms of each second;
 *   - the blue LED's brightness follows the potentiometer RV1 (ADC_1
 *     channel 6, PE12): duty 0 .. 10 ms of each 10 ms.
 *
 * Both are functions of the thread's release number (ms after the epoch),
 * so a late release cannot shift them.
 */
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

/* ------------------------------------------------------------------------
 * Variant
 * ---------------------------------------------------------------------- */

#ifndef BENCH_VARIANT
#define BENCH_VARIANT 1
#endif

#if BENCH_VARIANT == 1
#define BENCH_TICK_HZ        1000U
#define BENCH_RELEASE_TIMER  0
#define BENCH_IDLE_SLEEP     0
#elif BENCH_VARIANT == 2
#define BENCH_TICK_HZ        10000U
#define BENCH_RELEASE_TIMER  0
#define BENCH_IDLE_SLEEP     0
#elif BENCH_VARIANT == 3
#define BENCH_TICK_HZ        1000U
#define BENCH_RELEASE_TIMER  0
#define BENCH_IDLE_SLEEP     1
#elif BENCH_VARIANT == 4
#define BENCH_TICK_HZ        1000U
#define BENCH_RELEASE_TIMER  1
#define BENCH_IDLE_SLEEP     0
#elif BENCH_VARIANT == 5
#define BENCH_TICK_HZ        1000U
#define BENCH_RELEASE_TIMER  1
#define BENCH_IDLE_SLEEP     1
#else
#error "BENCH_VARIANT must be 1 to 5"
#endif

/* ------------------------------------------------------------------------
 * Clocks and the measurement window
 * ---------------------------------------------------------------------- */

#define BENCH_PIT_HZ            40000000UL   /* PIT_0 module clock: 25 ns */
#define BENCH_TICK_COUNTS       (BENCH_PIT_HZ / BENCH_TICK_HZ)

/* Statistics cover [epoch + START, epoch + START + WINDOW): what happens at
 * start-up is left out, and the window holds a whole number of periods of
 * every task, so each task has exactly rate * WINDOW releases in it. */
#ifndef BENCH_WINDOW_S
#define BENCH_WINDOW_S          10U
#endif
#define BENCH_START_S           1U

/* ------------------------------------------------------------------------
 * Workload
 * ---------------------------------------------------------------------- */

#define BENCH_TASKS             4U

/* The smoke test (bench_heart.c): not one of the BENCH_TASKS, released
 * once per ms, below them all */
#define BENCH_HEART_RATE_HZ     1000U
#define BENCH_HEART_PRIORITY    1U
#define BENCH_HEART_PERIOD_MS   1000U                        /* 1 Hz */
#define BENCH_HEART_PULSE_MS    70U
#define BENCH_HEART_SECOND_MS   (BENCH_HEART_PERIOD_MS / 4U) /* 250 */
#define BENCH_POT_PERIOD_MS     10U      /* blue LED PWM: 100 Hz */
#define BENCH_POT_MAX           4095U    /* 12-bit ADC result */

/* Release slots of the deadline timer: the tasks, then the smoke test */
#define BENCH_RELEASES          (BENCH_TASKS + 1U)
#define BENCH_STACK_WORDS       256U
#define BENCH_IDLE_STACK_WORDS  192U

/* Busy loop iterations of each release, the same in every variant */
#ifndef BENCH_WORK_LOOPS
#define BENCH_WORK_LOOPS        100U
#endif

/* The sleep never lasts longer than this, so the 64-bit time keeps up */
#define BENCH_MAX_SLEEP_TICKS   (BENCH_TICK_HZ)        /* 1 s */

/* RGB LED D7, active low (SCH-29333 Rev. E1 sheet 9) */
#define BENCH_PAD_RED           43U      /* PC11 */
#define BENCH_PAD_GREEN         44U      /* PC12 */
#define BENCH_PAD_BLUE          45U      /* PC13 */
#define BENCH_PAD_NONE          0xFFU
#define BENCH_LED_ON            0U
#define BENCH_LED_OFF           1U

/* PIT_0 channels: 0 is the FreeRTOS tick (port.c), 1 the time stamps,
 * 2 the deadline timer */
#define BENCH_PIT_TS            1U
#define BENCH_PIT_DEADLINE      2U
#define BENCH_DEADLINE_VECTOR   228U
#define BENCH_DEADLINE_PRIORITY 3U       /* above the tick (2) */

/* ------------------------------------------------------------------------
 * Diagnostics: one record in RAM, read with a debugger or QMP. 64-bit
 * fields are big-endian, hi word first. Layout checked in bench_isr.c and
 * decoded by tools/bench_sil.py.
 * ---------------------------------------------------------------------- */

#define BENCH_DIAG_MAGIC        0x54424E43UL     /* "TBNC" */
#define BENCH_DIAG_VERSION      3UL

typedef struct {
    uint32_t releases;      /* in the window */
    uint32_t missed;        /* releases skipped, or later than one period */
    int32_t  lat_min;       /* release time - due time, PIT counts */
    int32_t  lat_max;
    uint32_t period_min;    /* release to release, PIT counts */
    uint32_t period_max;
    int64_t  lat_sum;
    uint64_t lat_sq;        /* sum of lat^2 */
} bench_task_stats_t;       /* 40 bytes */

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t variant;
    uint32_t tick_hz;
    uint32_t window_s;
    uint32_t start_s;
    uint32_t work_loops;
    uint32_t epoch_valid;
    uint64_t epoch;                     /* PIT counts at tick 0 */
    bench_task_stats_t task[BENCH_TASKS];
    /* In the window: */
    uint64_t tick_isrs;                 /* PIT_0 channel 0 */
    uint64_t deadline_isrs;             /* PIT_0 channel 2 */
    uint64_t isr_counts;                /* inside those two handlers */
    uint64_t idle_spin_counts;          /* idle task looping */
    uint64_t idle_sleep_counts;         /* idle task in wait, less ISRs */
    uint64_t sleeps;
    uint64_t idle_hook_calls;
} bench_diag_t;                         /* 256 bytes */

extern volatile bench_diag_t bench_diag;

/* Time: PIT_0 channel 1 extended to 64 bits (bench_time.c) */
void bench_time_init(void);
uint64_t bench_now(void);               /* any context */
uint32_t bench_now32(void);
int bench_in_window(uint64_t t);

/* Epoch: tick 0, from PIT_0 channel 0; set by the first task to run */
void bench_epoch_init(void);
extern volatile uint64_t bench_epoch;

/* Deadline timer, PIT_0 channel 2 (bench_deadline.c) */
void bench_deadline_add(uint32_t index, void *task_handle, uint32_t rate_hz);
void bench_deadline_start(void);

/* Tasks (bench_tasks.c) */
void bench_create_tasks(void);
void bench_pads_init(void);

/* The smoke test: heartbeat and potentiometer (bench_heart.c) */
void bench_heart_init(void);
void bench_heart_create(void);
uint32_t bench_heart_lit(uint32_t ms);
uint32_t bench_pot_duty(uint32_t raw);

/* Idle and tickless idle (bench_idle.c); the wait instruction (bench_wait.S) */
void bench_idle_measure(void);
void bench_wait(void);
extern const uint8_t bench_wait_insn[];

/* Interrupt bookkeeping shared by the handlers (bench_isr.c) */
void bench_isr_enter(uint32_t *t_in);
void bench_isr_leave(uint32_t t_in, volatile uint64_t *count);
extern volatile uint32_t bench_tick_isr_total;

void bench_fatal(void);

#endif /* BENCH_H */
