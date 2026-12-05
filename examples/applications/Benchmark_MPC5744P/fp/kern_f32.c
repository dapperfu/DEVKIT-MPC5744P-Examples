/*
 * kern_f32.c - Single-precision benchmark kernels.
 *
 * This file is compiled twice (see the Makefile):
 *   -mhard-float -DKERN_F32_HARD  kern_..._hard: efsadd, efsmul, ... of the
 *                                 embedded floating-point unit
 *   -msoft-float -DKERN_F32_SOFT  kern_..._soft: __addsf3, __mulsf3, ... of
 *                                 the compiler's library
 * The macros below give the functions of each build their names.
 *
 * Each loop reads both operands and writes the result through volatile
 * objects (see bench.h), in separate statements (MISRA C:2012 Rule 13.2).
 */
#include "bench.h"

#if defined(KERN_F32_HARD)
#define KERN_BASE_F32       kern_base_f32_hard
#define KERN_F32_ADD        kern_f32_add_hard
#define KERN_F32_SUB        kern_f32_sub_hard
#define KERN_F32_MUL        kern_f32_mul_hard
#define KERN_F32_DIV        kern_f32_div_hard
#define KERN_F32_CMP        kern_f32_cmp_hard
#define KERN_F32_FROM_S32   kern_f32_from_s32_hard
#define KERN_F32_TO_S32     kern_f32_to_s32_hard
#elif defined(KERN_F32_SOFT)
#define KERN_BASE_F32       kern_base_f32_soft
#define KERN_F32_ADD        kern_f32_add_soft
#define KERN_F32_SUB        kern_f32_sub_soft
#define KERN_F32_MUL        kern_f32_mul_soft
#define KERN_F32_DIV        kern_f32_div_soft
#define KERN_F32_CMP        kern_f32_cmp_soft
#define KERN_F32_FROM_S32   kern_f32_from_s32_soft
#define KERN_F32_TO_S32     kern_f32_to_s32_soft
#else
#error "Define KERN_F32_HARD or KERN_F32_SOFT"
#endif

/* Overhead of a single-precision kernel: two reads and a write */
uint32_t KERN_BASE_F32(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_f32_r = a;
        (void)b;
    }
    return bench_f32_bits(g_f32_r);
}

uint32_t KERN_F32_ADD(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_f32_r = a + b;
    }
    return bench_f32_bits(g_f32_r);
}

uint32_t KERN_F32_SUB(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_f32_r = a - b;
    }
    return bench_f32_bits(g_f32_r);
}

uint32_t KERN_F32_MUL(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_f32_r = a * b;
    }
    return bench_f32_bits(g_f32_r);
}

uint32_t KERN_F32_DIV(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_f32_r = a / b;
    }
    return bench_f32_bits(g_f32_r);
}

/* Comparison; the result is an integer */
uint32_t KERN_F32_CMP(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_u32_r = (a < b) ? 1UL : 0UL;
    }
    return g_u32_r;
}

/* Conversion from a signed integer */
uint32_t KERN_F32_FROM_S32(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const int32_t a = g_s32_a;
        const int32_t b = g_s32_b;

        g_f32_r = (float32_t)a;
        (void)b;
    }
    return bench_f32_bits(g_f32_r);
}

/* Conversion to a signed integer (truncation); the value is in range */
uint32_t KERN_F32_TO_S32(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const float32_t a = g_f32_a;
        const float32_t b = g_f32_b;

        g_s32_r = (int32_t)a;
        (void)b;
    }
    return (uint32_t)g_s32_r;
}
