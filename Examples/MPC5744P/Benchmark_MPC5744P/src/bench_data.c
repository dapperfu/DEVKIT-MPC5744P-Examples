/*
 * bench_data.c - Operands and results of the benchmark kernels.
 *
 * The objects are volatile so that every read and write in a kernel is
 * kept by the compiler (see bench.h). The values are ordinary ones: no
 * zero, denormal, infinity or overflow, which software floating point
 * handles on other paths.
 */
#include "bench.h"

volatile uint32_t g_u32_a = 3000000007UL;
volatile uint32_t g_u32_b = 40503UL;
volatile uint32_t g_u32_r = 0UL;

volatile int32_t g_s32_a = -1999999999L;
volatile int32_t g_s32_b = 30011L;
volatile int32_t g_s32_r = 0L;

volatile uint64_t g_u64_a = 0x0123456789ABCDEFULL;
volatile uint64_t g_u64_b = 0x0000001234567ULL;
volatile uint64_t g_u64_r = 0ULL;

volatile float32_t g_f32_a = 3.1415927F;
volatile float32_t g_f32_b = 2.7182817F;
volatile float32_t g_f32_r = 0.0F;

volatile float64_t g_f64_a = 3.141592653589793;
volatile float64_t g_f64_b = 2.718281828459045;
volatile float64_t g_f64_r = 0.0;

/* Fold bytes into 32 bits. Four bytes give the big-endian word itself. */
static uint32_t fold_bytes(const uint8_t *bytes, uint32_t count)
{
    uint32_t sum = 0U;
    uint32_t i;

    for (i = 0U; i < count; i++)
    {
        sum = ((sum << 8U) | (sum >> 24U)) ^ (uint32_t)bytes[i];
    }
    return sum;
}

uint32_t bench_f32_bits(float32_t value)
{
    /* Rule 11.3 allows a pointer to an object as a pointer to unsigned char */
    return fold_bytes((const uint8_t *)&value, (uint32_t)sizeof(value));
}

uint32_t bench_f64_bits(float64_t value)
{
    return fold_bytes((const uint8_t *)&value, (uint32_t)sizeof(value));
}
