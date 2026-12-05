/*
 * kern_f64.c - Double-precision benchmark kernels.
 *
 * The e200z4 has single-precision floating-point instructions only, so the
 * compiler calls the library (__adddf3, __muldf3, __divdf3) in every build.
 */
#include "bench.h"

/* Overhead of a double-precision kernel: two reads and a write */
uint32_t kern_base_f64(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float64_t a = g_f64_a;
        const float64_t b = g_f64_b;

        g_f64_r = a;
        (void)b;
    }
    return bench_f64_bits(g_f64_r);
}

uint32_t kern_f64_add(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float64_t a = g_f64_a;
        const float64_t b = g_f64_b;

        g_f64_r = a + b;
    }
    return bench_f64_bits(g_f64_r);
}

uint32_t kern_f64_mul(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float64_t a = g_f64_a;
        const float64_t b = g_f64_b;

        g_f64_r = a * b;
    }
    return bench_f64_bits(g_f64_r);
}

uint32_t kern_f64_div(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float64_t a = g_f64_a;
        const float64_t b = g_f64_b;

        g_f64_r = a / b;
    }
    return bench_f64_bits(g_f64_r);
}
