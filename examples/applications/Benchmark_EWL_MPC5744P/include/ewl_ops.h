/*
 * ewl_ops.h - The benchmarked operations, as a list.
 *
 * EWL_OPS(X) expands X(op) for every operation. bench.h makes the kernel
 * declarations from it and src/bench_run.c the table of benchmarks, so an
 * operation is added here and in ewl/kern_ewl.c only.
 *
 * Every operation but the two base_ ones is the EWL math function of that
 * name (<math.h>).
 *
 * MISRA C:2012 deviation, Dir 4.9 (advisory): function-like macros, here and
 * where the list is used. One list keeps the declarations, the kernels and
 * the table of the 27 operations and their two implementations in step.
 */
#ifndef EWL_OPS_H_
#define EWL_OPS_H_

#define EWL_OPS(X) \
    X(base_f32) \
    X(sqrtf)    \
    X(sinf)     \
    X(cosf)     \
    X(tanf)     \
    X(asinf)    \
    X(acosf)    \
    X(atanf)    \
    X(atan2f)   \
    X(expf)     \
    X(logf)     \
    X(log10f)   \
    X(powf)     \
    X(fmodf)    \
    X(hypotf)   \
    X(floorf)   \
    X(base_f64) \
    X(sqrt)     \
    X(sin)      \
    X(cos)      \
    X(atan)     \
    X(atan2)    \
    X(exp)      \
    X(log)      \
    X(pow)      \
    X(fmod)     \
    X(floor)

#endif /* EWL_OPS_H_ */
