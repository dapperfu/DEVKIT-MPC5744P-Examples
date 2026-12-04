/*
 * bench_run.c - Runs the benchmarks and writes one line per benchmark.
 *
 * Benchmarks of one operation form a group (hardware, software and SPE
 * multiplication of float32_t, for example). For each group:
 *
 *   1. Calibration: each implementation runs for about 10 ms to find its
 *      time per iteration.
 *   2. The iteration count of the group is set so that its fastest
 *      implementation takes BENCH_TARGET_MS (1000 ms).
 *   3. Each implementation runs that many iterations. Its line is written
 *      as soon as it has finished.
 *
 * So the fastest implementation of every operation takes about one second,
 * whatever the clock, the caches, the optimisation level or the instruction
 * encoding of the build, and the slower ones take as much longer as they
 * are slower. Only the kernel is timed: a run is made of chunks of about
 * 10 ms, and the timer is read before and after each chunk.
 */
#include "bench.h"
#include "board.h"
#include "fmt.h"

/* Time the fastest implementation of a group runs for (Makefile: TARGET_MS) */
#ifndef BENCH_TARGET_MS
#define BENCH_TARGET_MS     1000UL
#endif
/* SPE kernels are built in (Makefile: SPE=1) */
#ifndef BENCH_SPE
#define BENCH_SPE           0
#endif
/* The code is VLE (Makefile: VLE=1) */
#ifndef BENCH_VLE
#define BENCH_VLE           1
#endif
/* Optimisation level, for the header (Makefile: OPT) */
#ifndef BENCH_OPT_NAME
#define BENCH_OPT_NAME      "?"
#endif

#define TARGET_TICKS        ((uint64_t)BENCH_TARGET_MS * TIMER_TICKS_PER_MS)
#define CAL_TICKS           (10UL * TIMER_TICKS_PER_MS)  /* length of a chunk */
#define CAL_START           64UL
#define CAL_LIMIT           0x40000000UL
#define ITERATIONS_MAX      0xFFFFFFFFULL

#define WIDTH_OP            14U
#define WIDTH_IMPL          6U
#define WIDTH_ITERATIONS    11U
#define WIDTH_TIME          11U
#define WIDTH_PS            10U

typedef enum
{
    GROUP_BASE_U32,
    GROUP_BASE_U64,
    GROUP_BASE_F32,
    GROUP_BASE_F64,
    GROUP_BASE_SPE,
    GROUP_U32_ADD,
    GROUP_U32_MUL,
    GROUP_U32_DIV,
    GROUP_S32_DIV,
    GROUP_U32_SHIFT,
    GROUP_U64_ADD,
    GROUP_U64_MUL,
    GROUP_U64_DIV,
    GROUP_F32_ADD,
    GROUP_F32_SUB,
    GROUP_F32_MUL,
    GROUP_F32_DIV,
    GROUP_F32_CMP,
    GROUP_F32_FROM_S32,
    GROUP_F32_TO_S32,
    GROUP_F64_ADD,
    GROUP_F64_MUL,
    GROUP_F64_DIV
} bench_group_t;

typedef struct
{
    bench_group_t group;        /* benchmarks of one group are adjacent */
    const char *operation;
    const char *implementation;
    bench_kernel_t kernel;
} bench_case_t;

/*
 * Implementations:
 *   native  integer instructions of the core
 *   hard    embedded floating-point instructions (efs...)
 *   soft    library calls
 *   spe     SPE vector instructions (ev...), two lanes per iteration
 */
static const bench_case_t bench_cases[] =
{
    { GROUP_BASE_U32,     "base_u32",     "native", &kern_base_u32 },
    { GROUP_BASE_U64,     "base_u64",     "native", &kern_base_u64 },
    { GROUP_BASE_F32,     "base_f32",     "hard",   &kern_base_f32_hard },
    { GROUP_BASE_F32,     "base_f32",     "soft",   &kern_base_f32_soft },
    { GROUP_BASE_F64,     "base_f64",     "soft",   &kern_base_f64 },
#if BENCH_SPE != 0
    { GROUP_BASE_SPE,     "base_spe",     "spe",    &kern_base_spe },
#endif
    { GROUP_U32_ADD,      "u32_add",      "native", &kern_u32_add },
#if BENCH_SPE != 0
    { GROUP_U32_ADD,      "u32_add",      "spe",    &kern_u32_add_spe },
#endif
    { GROUP_U32_MUL,      "u32_mul",      "native", &kern_u32_mul },
    { GROUP_U32_DIV,      "u32_div",      "native", &kern_u32_div },
    { GROUP_S32_DIV,      "s32_div",      "native", &kern_s32_div },
    { GROUP_U32_SHIFT,    "u32_shift",    "native", &kern_u32_shift },
    { GROUP_U64_ADD,      "u64_add",      "native", &kern_u64_add },
    { GROUP_U64_MUL,      "u64_mul",      "native", &kern_u64_mul },
    { GROUP_U64_DIV,      "u64_div",      "soft",   &kern_u64_div },
    { GROUP_F32_ADD,      "f32_add",      "hard",   &kern_f32_add_hard },
    { GROUP_F32_ADD,      "f32_add",      "soft",   &kern_f32_add_soft },
#if BENCH_SPE != 0
    { GROUP_F32_ADD,      "f32_add",      "spe",    &kern_f32_add_spe },
#endif
    { GROUP_F32_SUB,      "f32_sub",      "hard",   &kern_f32_sub_hard },
    { GROUP_F32_SUB,      "f32_sub",      "soft",   &kern_f32_sub_soft },
#if BENCH_SPE != 0
    { GROUP_F32_SUB,      "f32_sub",      "spe",    &kern_f32_sub_spe },
#endif
    { GROUP_F32_MUL,      "f32_mul",      "hard",   &kern_f32_mul_hard },
    { GROUP_F32_MUL,      "f32_mul",      "soft",   &kern_f32_mul_soft },
#if BENCH_SPE != 0
    { GROUP_F32_MUL,      "f32_mul",      "spe",    &kern_f32_mul_spe },
#endif
    { GROUP_F32_DIV,      "f32_div",      "hard",   &kern_f32_div_hard },
    { GROUP_F32_DIV,      "f32_div",      "soft",   &kern_f32_div_soft },
#if BENCH_SPE != 0
    { GROUP_F32_DIV,      "f32_div",      "spe",    &kern_f32_div_spe },
#endif
    { GROUP_F32_CMP,      "f32_cmp",      "hard",   &kern_f32_cmp_hard },
    { GROUP_F32_CMP,      "f32_cmp",      "soft",   &kern_f32_cmp_soft },
    { GROUP_F32_FROM_S32, "f32_from_s32", "hard",   &kern_f32_from_s32_hard },
    { GROUP_F32_FROM_S32, "f32_from_s32", "soft",   &kern_f32_from_s32_soft },
    { GROUP_F32_TO_S32,   "f32_to_s32",   "hard",   &kern_f32_to_s32_hard },
    { GROUP_F32_TO_S32,   "f32_to_s32",   "soft",   &kern_f32_to_s32_soft },
    { GROUP_F64_ADD,      "f64_add",      "soft",   &kern_f64_add },
    { GROUP_F64_MUL,      "f64_mul",      "soft",   &kern_f64_mul },
    { GROUP_F64_DIV,      "f64_div",      "soft",   &kern_f64_div }
};

#define BENCH_CASE_COUNT  ((uint32_t)(sizeof(bench_cases) / sizeof(bench_cases[0])))

/* Iterations of a chunk of about 10 ms, per benchmark, from calibration */
static uint32_t chunk_size[sizeof(bench_cases) / sizeof(bench_cases[0])];

/* Run n iterations; give the ticks they took and the kernel's checksum */
static uint32_t timed_chunk(bench_kernel_t kernel, uint32_t n, uint32_t *checksum)
{
    const uint32_t start = timer_now();
    const uint32_t sum = kernel(n);
    const uint32_t stop = timer_now();

    *checksum = sum;
    return stop - start;    /* modulo 2^32, as the timer */
}

/*
 * Double the iteration count until a chunk takes CAL_TICKS. Returns the
 * count and gives the ticks that chunk took (at least 1).
 */
static uint32_t calibrate(bench_kernel_t kernel, uint32_t *ticks)
{
    uint32_t n = CAL_START;
    uint32_t elapsed = 0U;
    uint32_t checksum = 0U;
    bool done = false;

    do
    {
        elapsed = timed_chunk(kernel, n, &checksum);
        if ((elapsed >= CAL_TICKS) || (n >= CAL_LIMIT))
        {
            done = true;
        }
        else
        {
            n *= 2U;
        }
    } while (!done);

    *ticks = (elapsed == 0U) ? 1U : elapsed;
    return n;
}

/* Run one benchmark for the given iterations and write its line */
static void measure(uint32_t index, uint32_t iterations)
{
    const bench_case_t *const bench = &bench_cases[index];
    uint64_t ticks = 0U;
    uint32_t left = iterations;
    uint32_t checksum = 0U;

    while (left > 0U)
    {
        const uint32_t n = (left < chunk_size[index]) ? left : chunk_size[index];
        const uint32_t elapsed = timed_chunk(bench->kernel, n, &checksum);

        ticks += (uint64_t)elapsed;
        left -= n;
    }

    fmt_str_pad(bench->operation, WIDTH_OP);
    fmt_str_pad(bench->implementation, WIDTH_IMPL);
    fmt_dec((uint64_t)iterations, WIDTH_ITERATIONS);
    fmt_dec(ticks / TIMER_TICKS_PER_US, WIDTH_TIME);
    fmt_dec((ticks * TIMER_PS_PER_TICK) / (uint64_t)iterations, WIDTH_PS);
    fmt_str("  ");
    fmt_hex32(checksum);
    fmt_newline();
}

/* Run the benchmarks first .. end - 1, which are one group */
static void run_group(uint32_t first, uint32_t end)
{
    uint32_t best_n = 1U;
    uint32_t best_ticks = 1U;
    uint64_t iterations;
    uint32_t i;

    for (i = first; i < end; i++)
    {
        uint32_t ticks = 1U;
        const uint32_t n = calibrate(bench_cases[i].kernel, &ticks);

        chunk_size[i] = n;
        /* faster when ticks / n < best_ticks / best_n */
        if ((i == first) ||
            (((uint64_t)ticks * (uint64_t)best_n) < ((uint64_t)best_ticks * (uint64_t)n)))
        {
            best_n = n;
            best_ticks = ticks;
        }
    }

    iterations = (TARGET_TICKS * (uint64_t)best_n) / (uint64_t)best_ticks;
    if (iterations > ITERATIONS_MAX)
    {
        iterations = ITERATIONS_MAX;
    }
    if (iterations == 0U)
    {
        iterations = 1U;
    }

    for (i = first; i < end; i++)
    {
        measure(i, (uint32_t)iterations);
    }
}

void bench_run_all(uint32_t run_number)
{
    uint32_t first = 0U;

    fmt_newline();
    fmt_str("Benchmark_MPC5744P run ");
    fmt_dec((uint64_t)run_number, 0U);
    fmt_str(": encoding=");
#if BENCH_VLE != 0
    fmt_str("VLE");
#else
    fmt_str("BookE");
#endif
    fmt_str(" spe=");
#if BENCH_SPE != 0
    fmt_str("on");
#else
    fmt_str("off");
#endif
    fmt_str(" opt=");
    fmt_str(BENCH_OPT_NAME);
    fmt_str(" target_ms=");
    fmt_dec((uint64_t)BENCH_TARGET_MS, 0U);
    fmt_newline();

    fmt_str_pad("operation", WIDTH_OP);
    fmt_str_pad("impl", WIDTH_IMPL);
    fmt_str(" iterations    time_us  ps_per_op  checksum");
    fmt_newline();

    while (first < BENCH_CASE_COUNT)
    {
        uint32_t end = first + 1U;

        while ((end < BENCH_CASE_COUNT) &&
               (bench_cases[end].group == bench_cases[first].group))
        {
            end++;
        }
        run_group(first, end);
        first = end;
    }

    fmt_str("Benchmark_MPC5744P run ");
    fmt_dec((uint64_t)run_number, 0U);
    fmt_str(" complete");
    fmt_newline();
}
