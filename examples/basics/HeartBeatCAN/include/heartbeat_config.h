/*
 * @file heartbeat_config.h
 * @brief Host-safe constants for the HeartBeatCAN demonstration.
 *
 * Nothing in this header depends on FreeRTOS or on the MCU, so the host
 * tests include it. Clock figures are the ones checked against the
 * reference manual in board_config.h.
 *
 * Spec sections 2 and 6. Test IDs: HBC-T001 through HBC-T006.
 */
#ifndef HEARTBEAT_CONFIG_H
#define HEARTBEAT_CONFIG_H

#define HBC_ID_U8_INC              0x100U
#define HBC_ID_U8_DEC              0x101U
#define HBC_ID_U16_INC             0x102U
#define HBC_ID_U16_DEC             0x103U

#define HBC_DLC_U8                 1U
#define HBC_DLC_U16                2U
#define HBC_SLOT_COUNT             4U

#define HBC_U8_INIT                0U
#define HBC_U8_DEC_INIT            255U
#define HBC_U16_INIT               0U
#define HBC_U16_DEC_INIT           65535U

/* Periods in milliseconds. The kernel tick is 1 ms, so these are also ticks. */
#define HBC_PERIOD_U8_INC_MS       1000U
#define HBC_PERIOD_U8_DEC_MS       500U
#define HBC_PERIOD_U16_INC_MS      100U
#define HBC_PERIOD_U16_DEC_MS      50U

/*
 * STM_0 counts at PBRIDGEx_CLK. system160mhz() sets that bridge to
 * 160 MHz / 4. MPC5744PRM Rev. 6, 7.9.1, p. 225.
 */
#define HBC_STM_HZ                 40000000UL
#define HBC_TICK_HZ                1000UL
#define HBC_COUNTS_PER_TICK        (HBC_STM_HZ / HBC_TICK_HZ)

#if ((HBC_STM_HZ / HBC_TICK_HZ) * HBC_TICK_HZ) != HBC_STM_HZ
#error "STM clock is not an integer number of ticks"
#endif

/* A compare more than this many counts ahead is split. 2^31 - 1. */
#define HBC_COMPARE_MAX_AHEAD      0x7FFFFFFFUL

#define HBC_LED_UPDATE_MS          2U
#define HBC_POT_PERIOD_MS          20U
#define HBC_ADC_TIMEOUT_MS         2U
#define HBC_FREQ_MIN_HZ            1U
#define HBC_FREQ_MAX_HZ            10U
#define HBC_FREQ_Q16_ONE           65536UL

#define HBC_MOTC_HZ                160000000UL
#define HBC_PWM_HZ                 20000UL
#define HBC_PWM_PERIOD             (HBC_MOTC_HZ / HBC_PWM_HZ)

#if ((HBC_MOTC_HZ / HBC_PWM_HZ) * HBC_PWM_HZ) != HBC_MOTC_HZ
#error "MOTC clock is not an integer number of PWM periods"
#endif

#define HBC_ADC_MIN_DEFAULT        0U
#define HBC_ADC_MAX_DEFAULT        4095U
#define HBC_ADC_FULL_SCALE         4095U

#define HBC_PRIO_HEARTBEAT         4U
#define HBC_PRIO_LED               2U
#define HBC_PRIO_POT               1U

#define HBC_STACK_HEARTBEAT        256U
#define HBC_STACK_LED              192U
#define HBC_STACK_POT              192U
/*
 * The port saves a 40-word context. The idle loop also calls the
 * tickless wait path, so 128 words is not enough. 256 matches the
 * stack the other examples give the idle task.
 */
#define HBC_STACK_IDLE             256U

#define HBC_DIAG_SAMPLES           128U

#define HBC_CAN_BIT_RATE           500000UL
#define HBC_CAN_CLOCK_HZ           40000000UL

#if (HBC_CAN_CLOCK_HZ / 5UL / 16UL) != HBC_CAN_BIT_RATE
#error "CAN bit timing does not match HBC_CAN_BIT_RATE"
#endif

#endif /* HEARTBEAT_CONFIG_H */
