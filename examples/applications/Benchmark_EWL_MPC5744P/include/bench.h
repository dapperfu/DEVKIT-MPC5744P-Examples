/*
 * bench.h - The benchmark runner, the operands and the kernels.
 *
 * Every kernel has the same loop: read two operands from volatile objects,
 * call one function of the EWL math library, write the result to a volatile
 * object. The volatile accesses are what keeps the compiler from computing
 * the result at compile time, moving the call out of the loop or removing
 * the loop: each read and each write must happen, n times. The "base" kernels
 * have the two reads and the write without a call; their time is the overhead
 * to subtract.
 */
#ifndef BENCH_H_
#define BENCH_H_

#include "bench_types.h"
#include "ewl_ops.h"

/* Run every benchmark once, writing one line per benchmark */
void bench_run_all(uint32_t run_number);

/* Operands and results (src/bench_data.c) */
extern volatile float32_t g_f32_a;
extern volatile float32_t g_f32_b;
extern volatile float32_t g_f32_r;
extern volatile float64_t g_f64_a;
extern volatile float64_t g_f64_b;
extern volatile float64_t g_f64_r;

/* The bytes of a floating-point value, for a checksum (src/bench_data.c) */
uint32_t bench_f32_bits(float32_t value);
uint32_t bench_f64_bits(float64_t value);

/*
 * The kernels (ewl/kern_ewl.c), compiled twice and each linked with its own
 * EWL library (see the Makefile):
 *   kern_<op>_fp    -mhard-float, lib/e200z4/fp: the embedded floating-point
 *                   instructions (efsadd, efsmul ...) for float32_t
 *   kern_<op>_soft  -msoft-float, lib/e200z4: calls to the compiler's library
 *                   (__addsf3, __mulsf3 ...)
 * Both pass float32_t in the general-purpose registers, so they link into
 * one program.
 */
#define EWL_KERNEL_DECL(op) \
    uint32_t kern_##op##_fp(uint32_t n); \
    uint32_t kern_##op##_soft(uint32_t n);
EWL_OPS(EWL_KERNEL_DECL)

#endif /* BENCH_H_ */
