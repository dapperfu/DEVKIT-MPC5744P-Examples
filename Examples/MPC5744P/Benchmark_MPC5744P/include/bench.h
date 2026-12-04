/*
 * bench.h - The benchmark runner, the operands and the kernels.
 *
 * Every kernel has the same loop: read two operands from volatile objects,
 * apply one operation, write the result to a volatile object. The volatile
 * accesses are what keeps the compiler from folding the operation into a
 * constant, hoisting it out of the loop or removing the loop: each read and
 * each write must happen, n times. The "base" kernels have the two reads and
 * the write without an operation; their time is the overhead to subtract.
 */
#ifndef BENCH_H_
#define BENCH_H_

#include "bench_types.h"

/* Run every benchmark once, writing one line per benchmark */
void bench_run_all(uint32_t run_number);

/* Operands and results (src/bench_data.c) */
extern volatile uint32_t g_u32_a;
extern volatile uint32_t g_u32_b;
extern volatile uint32_t g_u32_r;
extern volatile int32_t g_s32_a;
extern volatile int32_t g_s32_b;
extern volatile int32_t g_s32_r;
extern volatile uint64_t g_u64_a;
extern volatile uint64_t g_u64_b;
extern volatile uint64_t g_u64_r;
extern volatile float32_t g_f32_a;
extern volatile float32_t g_f32_b;
extern volatile float32_t g_f32_r;
extern volatile float64_t g_f64_a;
extern volatile float64_t g_f64_b;
extern volatile float64_t g_f64_r;

/* The bytes of a floating-point value, for a checksum (src/bench_data.c) */
uint32_t bench_f32_bits(float32_t value);
uint32_t bench_f64_bits(float64_t value);

/* Integer kernels (src/kern_int.c) */
uint32_t kern_base_u32(uint32_t n);
uint32_t kern_base_u64(uint32_t n);
uint32_t kern_u32_add(uint32_t n);
uint32_t kern_u32_mul(uint32_t n);
uint32_t kern_u32_div(uint32_t n);
uint32_t kern_s32_div(uint32_t n);
uint32_t kern_u32_shift(uint32_t n);
uint32_t kern_u64_add(uint32_t n);
uint32_t kern_u64_mul(uint32_t n);
uint32_t kern_u64_div(uint32_t n);

/* Double-precision kernels (src/kern_f64.c); the core has no instructions
 * for them, so they are library calls in every build */
uint32_t kern_base_f64(uint32_t n);
uint32_t kern_f64_add(uint32_t n);
uint32_t kern_f64_mul(uint32_t n);
uint32_t kern_f64_div(uint32_t n);

/*
 * Single-precision kernels (fp/kern_f32.c), compiled twice:
 *   _hard  -mhard-float: the embedded floating-point instructions (efs...)
 *   _soft  -msoft-float: calls to the library (__mulsf3 ...)
 * Both pass float32_t in the general-purpose registers, so they link together.
 */
uint32_t kern_base_f32_hard(uint32_t n);
uint32_t kern_f32_add_hard(uint32_t n);
uint32_t kern_f32_sub_hard(uint32_t n);
uint32_t kern_f32_mul_hard(uint32_t n);
uint32_t kern_f32_div_hard(uint32_t n);
uint32_t kern_f32_cmp_hard(uint32_t n);
uint32_t kern_f32_from_s32_hard(uint32_t n);
uint32_t kern_f32_to_s32_hard(uint32_t n);

uint32_t kern_base_f32_soft(uint32_t n);
uint32_t kern_f32_add_soft(uint32_t n);
uint32_t kern_f32_sub_soft(uint32_t n);
uint32_t kern_f32_mul_soft(uint32_t n);
uint32_t kern_f32_div_soft(uint32_t n);
uint32_t kern_f32_cmp_soft(uint32_t n);
uint32_t kern_f32_from_s32_soft(uint32_t n);
uint32_t kern_f32_to_s32_soft(uint32_t n);

/*
 * SPE kernels (asm/kern_spe.S, only in a build with SPE=1): one vector
 * instruction on two 32-bit lanes per iteration. Lane 0 has the operands of
 * the scalar kernels and gives the checksum.
 */
uint32_t kern_base_spe(uint32_t n);
uint32_t kern_u32_add_spe(uint32_t n);
uint32_t kern_f32_add_spe(uint32_t n);
uint32_t kern_f32_sub_spe(uint32_t n);
uint32_t kern_f32_mul_spe(uint32_t n);
uint32_t kern_f32_div_spe(uint32_t n);

#endif /* BENCH_H_ */
