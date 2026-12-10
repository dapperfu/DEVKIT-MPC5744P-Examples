/*
 * @file tickless_time.c
 * @brief Absolute compare arithmetic for STM_0.
 *
 * The logical tick T is due at epoch + T * counts_per_tick. Scheduling
 * the next wake from "now + period" is intentionally not done: that
 * accumulates drift. Spec section 5.3 and section 6.2.
 * Verifies: HBC-T011, HBC-T012, HBC-T013.
 */
#include "tickless_time.h"

/** @brief Compare two wide counts. Negative if left < right. */
static int hbc_wide_cmp(const hbc_wide_time_t *left,
                        const hbc_wide_time_t *right)
{
    int result;

    if (left->hi < right->hi) {
        result = -1;
    } else if (left->hi > right->hi) {
        result = 1;
    } else if (left->lo < right->lo) {
        result = -1;
    } else if (left->lo > right->lo) {
        result = 1;
    } else {
        result = 0;
    }
    return result;
}

/** @brief right = left - right_src, assuming left >= right_src. */
static void hbc_wide_sub(hbc_wide_time_t *delta,
                         const hbc_wide_time_t *left,
                         const hbc_wide_time_t *right)
{
    delta->lo = left->lo - right->lo;
    delta->hi = left->hi - right->hi;
    if (left->lo < right->lo) {
        delta->hi -= 1U;
    }
}

void hbc_time_observe(hbc_wide_time_t *time, uint32_t now_lo)
{
    if (now_lo < time->lo) {
        time->hi += 1U;
    }
    time->lo = now_lo;
}

void hbc_mul_u32(uint32_t a, uint32_t b, uint32_t *hi, uint32_t *lo)
{
    uint32_t a0;
    uint32_t a1;
    uint32_t b0;
    uint32_t b1;
    uint32_t p0;
    uint32_t p1;
    uint32_t p2;
    uint32_t p3;
    uint32_t mid;
    uint32_t mid_hi;

    a0 = a & 0xFFFFU;
    a1 = a >> 16;
    b0 = b & 0xFFFFU;
    b1 = b >> 16;
    p0 = a0 * b0;
    p1 = a0 * b1;
    p2 = a1 * b0;
    p3 = a1 * b1;
    mid = (p0 >> 16) + (p1 & 0xFFFFU) + (p2 & 0xFFFFU);
    mid_hi = (p1 >> 16) + (p2 >> 16) + (mid >> 16);
    *lo = (p0 & 0xFFFFU) | ((mid & 0xFFFFU) << 16);
    *hi = p3 + mid_hi;
}

uint32_t hbc_div64_low(uint32_t hi, uint32_t lo, uint32_t divisor)
{
    uint32_t quot_lo;
    uint32_t rem;
    uint32_t i;
    uint32_t bit;
    uint32_t result;

    result = 0U;
    /*
     * The remainder stays below the divisor after each subtraction.
     * Divisors at or above 2^31 would need a wider remainder. The tick
     * and the PWM period are far below that.
     */
    if ((divisor != 0U) && (divisor <= 0x7FFFFFFFU)) {
        rem = 0U;
        quot_lo = 0U;
        for (i = 0U; i < 64U; i++) {
            bit = (hi >> 31) & 1U;
            hi = (hi << 1) | (lo >> 31);
            lo <<= 1;
            rem = (rem << 1) | bit;
            if (rem >= divisor) {
                rem -= divisor;
                if (i >= 32U) {
                    quot_lo |= (1UL << (63U - i));
                }
            }
        }
        result = quot_lo;
    }
    return result;
}

uint32_t hbc_tick_from_time(const hbc_wide_time_t *epoch,
                            const hbc_wide_time_t *now,
                            uint32_t counts_per_tick)
{
    hbc_wide_time_t delta;
    uint32_t tick;

    tick = 0U;
    if (hbc_wide_cmp(now, epoch) > 0) {
        hbc_wide_sub(&delta, now, epoch);
        tick = hbc_div64_low(delta.hi, delta.lo, counts_per_tick);
    }
    return tick;
}

hbc_arm_status_t hbc_arm_compare(const hbc_wide_time_t *epoch,
                                 const hbc_wide_time_t *now,
                                 uint32_t tick_next,
                                 uint32_t counts_per_tick,
                                 uint32_t *cmp_out)
{
    hbc_wide_time_t target;
    hbc_wide_time_t delta;
    uint32_t prod_hi;
    uint32_t prod_lo;
    hbc_arm_status_t status;

    status = HBC_ARM_DUE;
    *cmp_out = now->lo;

    if (counts_per_tick == 0U) {
        status = HBC_ARM_DUE;
    } else if (tick_next == 0xFFFFFFFFUL) {
        *cmp_out = now->lo + HBC_COMPARE_MAX_AHEAD;
        status = HBC_ARM_INTERMEDIATE;
    } else {
        hbc_mul_u32(tick_next, counts_per_tick, &prod_hi, &prod_lo);
        target.lo = epoch->lo + prod_lo;
        target.hi = epoch->hi + prod_hi;
        if (target.lo < epoch->lo) {
            target.hi += 1U;
        }
        if (hbc_wide_cmp(&target, now) <= 0) {
            status = HBC_ARM_DUE;
            *cmp_out = now->lo;
        } else {
            hbc_wide_sub(&delta, &target, now);
            if ((delta.hi != 0U) || (delta.lo > HBC_COMPARE_MAX_AHEAD)) {
                *cmp_out = now->lo + HBC_COMPARE_MAX_AHEAD;
                status = HBC_ARM_INTERMEDIATE;
            } else {
                *cmp_out = target.lo;
                status = HBC_ARM_SCHEDULED;
            }
        }
    }
    return status;
}

int hbc_compare_was_crossed(uint32_t before, uint32_t cmp, uint32_t after)
{
    uint32_t span;
    uint32_t at;
    int crossed;

    span = after - before;
    at = cmp - before;
    if (span == 0U) {
        crossed = (after == cmp) ? 1 : 0;
    } else if (at == 0U) {
        /* Compare equal to the sample taken before the write is already due. */
        crossed = 1;
    } else if (at <= span) {
        crossed = 1;
    } else {
        crossed = 0;
    }
    return crossed;
}
