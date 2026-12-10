/*
 * @file stm.h
 * @brief STM_0 free-running counter and channel-0 compare.
 *
 * MPC5744PRM Rev. 6, Chapter 42, p. 1273. The counter clock on this chip
 * is PBRIDGEx_CLK (7.9.1, p. 225), 40 MHz after system160mhz().
 */
#ifndef STM_H
#define STM_H

#include <stdint.h>

/**
 * @brief Start STM_0 free-running at the bridge clock, frozen in debug.
 * @note Does not enable a compare channel.
 */
void stm_start(void);

/**
 * @brief Read STM_CNT.
 * @return The current 32-bit count.
 */
uint32_t stm_now(void);

/**
 * @brief Arm channel 0 for one compare and enable its interrupt.
 * @param compare Absolute STM_CNT value that should raise the interrupt.
 * @note If the count has already passed compare, the caller must notice
 *       with a second read. A compare left in the past waits a full wrap
 *       (Chapter 42).
 */
void stm_arm_compare(uint32_t compare);

/** @brief Disable channel 0. The counter keeps running. */
void stm_disarm_compare(void);

/** @brief Clear the channel 0 interrupt flag (write 1 to CIF). */
void stm_clear_flag(void);

#endif /* STM_H */
