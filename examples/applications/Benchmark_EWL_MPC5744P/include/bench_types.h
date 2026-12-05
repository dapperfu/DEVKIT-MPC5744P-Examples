/*
 * bench_types.h - Types shared by the benchmark sources.
 *
 * MISRA C:2012 Dir 4.6: floating-point types carry their size in the name.
 */
#ifndef BENCH_TYPES_H_
#define BENCH_TYPES_H_

#include <stdint.h>
#include <stdbool.h>

typedef float float32_t;
typedef double float64_t;

/*
 * A benchmark kernel runs its operation n times (n >= 1) and returns a
 * checksum of the last result, so that implementations of one operation can
 * be compared.
 */
typedef uint32_t (*bench_kernel_t)(uint32_t n);

#endif /* BENCH_TYPES_H_ */
