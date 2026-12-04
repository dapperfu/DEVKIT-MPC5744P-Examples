/*
 * kern_spe.S - SPE benchmark kernels (SPE=1 builds only).
 *
 * uint32_t kern_..._spe(uint32_t n), n >= 1. Each iteration loads two
 * 64-bit vectors of two 32-bit lanes, applies one SPE instruction and stores
 * the result: the vector counterpart of the C kernels, which read two
 * operands and write one result. The checksum is lane 0 of the result, whose
 * operands are those of the C kernels, so it equals theirs.
 *
 * The MPC5744P has no SPE: these kernels need an e200 core with SPE (for
 * example the e200z446n3 or e200z760n3 models of the QEMU e200 fork).
 * SPE2 adds integer vector instructions but no single-precision ones, so
 * the floating-point kernels are the same for an SPE and an SPE2 core.
 */
#include "asm_macros.h"

/* name: function; insn: SPE instruction rD,rA,rB; a, b: operand vectors */
.macro  SPE_KERNEL name, insn, a, b
        .globl  \name
        .type   \name, @function
\name:
        mtctr   %r3
        LOAD_ADDR(%r4, \a)
        LOAD_ADDR(%r5, \b)
        LOAD_ADDR(%r6, spe_r)
1:
        evldd   %r7, 0(%r4)
        evldd   %r8, 0(%r5)
        \insn   %r9, %r7, %r8
        evstdd  %r9, 0(%r6)
        LOOP(1b)
        LOAD_WORD(%r3, 0, %r6)
        RETURN
        .size   \name, . - \name
.endm

        .text

/* Overhead of an SPE kernel: two loads and a store */
        .globl  kern_base_spe
        .type   kern_base_spe, @function
kern_base_spe:
        mtctr   %r3
        LOAD_ADDR(%r4, spe_f32_a)
        LOAD_ADDR(%r5, spe_f32_b)
        LOAD_ADDR(%r6, spe_r)
1:
        evldd   %r7, 0(%r4)
        evldd   %r8, 0(%r5)
        evstdd  %r7, 0(%r6)
        LOOP(1b)
        LOAD_WORD(%r3, 0, %r6)
        RETURN
        .size   kern_base_spe, . - kern_base_spe

SPE_KERNEL kern_u32_add_spe, evaddw,  spe_u32_a, spe_u32_b
SPE_KERNEL kern_f32_add_spe, evfsadd, spe_f32_a, spe_f32_b
SPE_KERNEL kern_f32_sub_spe, evfssub, spe_f32_a, spe_f32_b
SPE_KERNEL kern_f32_mul_spe, evfsmul, spe_f32_a, spe_f32_b
SPE_KERNEL kern_f32_div_spe, evfsdiv, spe_f32_a, spe_f32_b

/* Operands: lane 0 as in src/bench_data.c. evldd needs 8-byte alignment. */
        .data
        .balign 8
spe_u32_a:
        .long   3000000007, 1000000
spe_u32_b:
        .long   40503, 999
spe_f32_a:
        .float  3.1415927, 1.5
spe_f32_b:
        .float  2.7182817, 0.25
spe_r:
        .long   0, 0
