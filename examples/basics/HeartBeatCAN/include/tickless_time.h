/*
 * @file tickless_time.h
 * @brief Absolute STM deadlines for the fully tickless tick.
 *
 * Host tests compile this without the MCU. The counter is 32 bits.
 * Software keeps a high word so a wrap does not look like time going
 * backwards. Spec section 5.3. Verifies: HBC-T011, HBC-T012, HBC-T013.
 */
#ifndef TICKLESS_TIME_H
#define TICKLESS_TIME_H

#include <stdint.h>

#include "heartbeat_config.h"

/** @brief A 64-bit count stored as two 32-bit halves. High half first. */
typedef struct hbc_wide_time_s {
    uint32_t hi;
    uint32_t lo;
} hbc_wide_time_t;

/** @brief What the compare register was programmed to do. */
typedef enum hbc_arm_status_e {
    HBC_ARM_SCHEDULED = 0,
    HBC_ARM_DUE = 1,
    HBC_ARM_INTERMEDIATE = 2
} hbc_arm_status_t;

/**
 * @brief Fold one new 32-bit sample into a wide count.
 * @param time   Running wide count. time->lo is the previous sample.
 * @param now_lo Latest STM_CNT value.
 * @note A gap of two full wraps looks like one wrap. The compare
 *       interrupt is armed at least once per half range so that gap
 *       does not occur in the running system.
 */
void hbc_time_observe(hbc_wide_time_t *time, uint32_t now_lo);

/**
 * @brief Multiply two uint32 values into a wide product.
 * @param a  First factor.
 * @param b  Second factor.
 * @param hi High 32 bits of the product.
 * @param lo Low 32 bits of the product.
 */
void hbc_mul_u32(uint32_t a, uint32_t b, uint32_t *hi, uint32_t *lo);

/**
 * @brief Low 32 bits of (hi:lo) / divisor.
 * @param hi  High half of the dividend.
 * @param lo  Low half of the dividend.
 * @param divisor Non-zero divisor.
 * @return The low 32 bits of the quotient. A zero divisor returns 0.
 */
uint32_t hbc_div64_low(uint32_t hi, uint32_t lo, uint32_t divisor);

/**
 * @brief Kernel tick implied by hardware time since the epoch.
 * @param epoch Count at tick 0.
 * @param now   Current wide count.
 * @param counts_per_tick Hardware counts in one logical tick.
 * @return The tick number, truncated toward zero.
 */
uint32_t hbc_tick_from_time(const hbc_wide_time_t *epoch,
                            const hbc_wide_time_t *now,
                            uint32_t counts_per_tick);

/**
 * @brief Choose the STM compare value for the next kernel wake.
 * @param epoch Count at tick 0.
 * @param now   Current wide count.
 * @param tick_next Next xNextTaskUnblockTime. 0xFFFFFFFF means no wake.
 * @param counts_per_tick Hardware counts in one logical tick.
 * @param cmp_out Compare register value to write.
 * @return HBC_ARM_SCHEDULED, HBC_ARM_DUE, or HBC_ARM_INTERMEDIATE.
 * @note The compare is epoch + tick * counts, not "now plus a period".
 */
hbc_arm_status_t hbc_arm_compare(const hbc_wide_time_t *epoch,
                                 const hbc_wide_time_t *now,
                                 uint32_t tick_next,
                                 uint32_t counts_per_tick,
                                 uint32_t *cmp_out);

/**
 * @brief Report whether a compare was crossed while it was being written.
 * @param before STM_CNT sampled before the compare write.
 * @param cmp    Value written to the compare register.
 * @param after  STM_CNT sampled after the channel was enabled.
 * @return 1 if cmp lies in [before, after], with wrap, otherwise 0.
 *         A compare equal to the earlier sample is already due: leaving
 *         it armed would wait until the counter wraps.
 */
int hbc_compare_was_crossed(uint32_t before, uint32_t cmp, uint32_t after);

#endif /* TICKLESS_TIME_H */
