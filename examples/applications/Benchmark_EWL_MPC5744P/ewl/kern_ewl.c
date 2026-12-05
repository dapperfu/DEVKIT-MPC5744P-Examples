/*
 * kern_ewl.c - Benchmark kernels: one function of the EWL math library each.
 *
 * This file is compiled twice (see the Makefile):
 *   -mhard-float -DKERN_IMPL=fp    kern_<op>_fp, linked with lib/e200z4/fp
 *   -msoft-float -DKERN_IMPL=soft  kern_<op>_soft, linked with lib/e200z4
 * and with -fno-builtin, so that every function is a call to the library
 * and not the compiler's own code for it.
 *
 * Each loop reads both operands and writes the result through volatile
 * objects (see bench.h). The operands are in src/bench_data.c: a = 0.618...,
 * b = 2.718...
 *
 * MISRA C:2012 deviation, Dir 4.9 (advisory): see include/ewl_ops.h.
 */
#include <math.h>
#include "bench.h"

#ifndef KERN_IMPL
#error "Define KERN_IMPL as fp or soft"
#endif

#define KERN_NAME_(op, impl)    kern_##op##_##impl
#define KERN_NAME(op, impl)     KERN_NAME_(op, impl)
#define KERN(op)                KERN_NAME(op, KERN_IMPL)

/* A single-precision kernel: result = expr, with the operands a and b */
#define F32_KERNEL(op, expr) \
uint32_t KERN(op)(uint32_t n) \
{ \
    uint32_t i; \
    for (i = 0U; i < n; i++) \
    { \
        const float32_t a = g_f32_a; \
        const float32_t b = g_f32_b; \
        (void)a; \
        (void)b; \
        g_f32_r = (expr); \
    } \
    return bench_f32_bits(g_f32_r); \
}

/* A double-precision kernel */
#define F64_KERNEL(op, expr) \
uint32_t KERN(op)(uint32_t n) \
{ \
    uint32_t i; \
    for (i = 0U; i < n; i++) \
    { \
        const float64_t a = g_f64_a; \
        const float64_t b = g_f64_b; \
        (void)a; \
        (void)b; \
        g_f64_r = (expr); \
    } \
    return bench_f64_bits(g_f64_r); \
}

/* Overhead of a single-precision kernel: two reads and a write */
F32_KERNEL(base_f32, b)
F32_KERNEL(sqrtf,    sqrtf(b))
F32_KERNEL(sinf,     sinf(b))
F32_KERNEL(cosf,     cosf(b))
F32_KERNEL(tanf,     tanf(b))
F32_KERNEL(asinf,    asinf(a))
F32_KERNEL(acosf,    acosf(a))
F32_KERNEL(atanf,    atanf(b))
F32_KERNEL(atan2f,   atan2f(a, b))
F32_KERNEL(expf,     expf(b))
F32_KERNEL(logf,     logf(b))
F32_KERNEL(log10f,   log10f(b))
F32_KERNEL(powf,     powf(b, a))
F32_KERNEL(fmodf,    fmodf(b, a))
F32_KERNEL(hypotf,   hypotf(a, b))
F32_KERNEL(floorf,   floorf(b))

/* Overhead of a double-precision kernel */
F64_KERNEL(base_f64, b)
F64_KERNEL(sqrt,     sqrt(b))
F64_KERNEL(sin,      sin(b))
F64_KERNEL(cos,      cos(b))
F64_KERNEL(atan,     atan(b))
F64_KERNEL(atan2,    atan2(a, b))
F64_KERNEL(exp,      exp(b))
F64_KERNEL(log,      log(b))
F64_KERNEL(pow,      pow(b, a))
F64_KERNEL(fmod,     fmod(b, a))
F64_KERNEL(floor,    floor(b))
