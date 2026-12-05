/*
 * kern_int.c - Integer benchmark kernels.
 *
 * Each loop reads both operands and writes the result through volatile
 * objects (see bench.h). The operands are read in separate statements, so
 * the order of the volatile accesses is defined (MISRA C:2012 Rule 13.2).
 */
#include "bench.h"

#define SHIFT_MASK  31UL

static uint32_t fold_u64(uint64_t value)
{
    const uint64_t high = value >> 32U;
    const uint64_t low = value & 0xFFFFFFFFULL;

    return (uint32_t)high ^ (uint32_t)low;
}

/* Overhead of a 32-bit kernel: two reads and a write */
uint32_t kern_base_u32(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint32_t a = g_u32_a;
        const uint32_t b = g_u32_b;

        g_u32_r = a;
        (void)b;
    }
    return g_u32_r;
}

/* Overhead of a 64-bit kernel */
uint32_t kern_base_u64(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint64_t a = g_u64_a;
        const uint64_t b = g_u64_b;

        g_u64_r = a;
        (void)b;
    }
    return fold_u64(g_u64_r);
}

uint32_t kern_u32_add(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint32_t a = g_u32_a;
        const uint32_t b = g_u32_b;

        g_u32_r = a + b;
    }
    return g_u32_r;
}

uint32_t kern_u32_mul(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint32_t a = g_u32_a;
        const uint32_t b = g_u32_b;

        g_u32_r = a * b;
    }
    return g_u32_r;
}

uint32_t kern_u32_div(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint32_t a = g_u32_a;
        const uint32_t b = g_u32_b;

        g_u32_r = a / b;
    }
    return g_u32_r;
}

uint32_t kern_s32_div(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const int32_t a = g_s32_a;
        const int32_t b = g_s32_b;

        g_s32_r = a / b;
    }
    return (uint32_t)g_s32_r;
}

/* Shift by a count the compiler does not know */
uint32_t kern_u32_shift(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint32_t a = g_u32_a;
        const uint32_t b = g_u32_b;

        g_u32_r = a << (b & SHIFT_MASK);
    }
    return g_u32_r;
}

uint32_t kern_u64_add(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint64_t a = g_u64_a;
        const uint64_t b = g_u64_b;

        g_u64_r = a + b;
    }
    return fold_u64(g_u64_r);
}

uint32_t kern_u64_mul(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint64_t a = g_u64_a;
        const uint64_t b = g_u64_b;

        g_u64_r = a * b;
    }
    return fold_u64(g_u64_r);
}

/* A library call (__udivdi3) in every build */
uint32_t kern_u64_div(uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        const uint64_t a = g_u64_a;
        const uint64_t b = g_u64_b;

        g_u64_r = a / b;
    }
    return fold_u64(g_u64_r);
}
