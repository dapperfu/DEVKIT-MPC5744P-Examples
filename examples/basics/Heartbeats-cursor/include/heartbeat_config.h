/*
 * heartbeat_config.h - periods, priorities, identifiers and sizes.
 *
 * Implements: HB-CAN-002, HB-CAN-003, HB-CAN-004, HB-CAN-005, HB-RTOS-002
 */
#ifndef HEARTBEAT_CONFIG_H
#define HEARTBEAT_CONFIG_H

#define HEARTBEAT_CAN_U32_ID           0x101U
#define HEARTBEAT_CAN_U16_ID           0x102U
#define HEARTBEAT_CAN_U8_INC_ID        0x104U
#define HEARTBEAT_CAN_U8_DEC_ID        0x105U

#define HEARTBEAT_U32_DLC              4U
#define HEARTBEAT_U16_DLC              2U
#define HEARTBEAT_U8_DLC               1U

#define HEARTBEAT_U32_PERIOD_MS        10U
#define HEARTBEAT_U16_PERIOD_MS        100U
#define HEARTBEAT_U8_INC_PERIOD_MS     1000U
#define HEARTBEAT_U8_DEC_PERIOD_MS     2000U

#define HEARTBEAT_LED_RED_PERIOD_MS    500U
#define HEARTBEAT_LED_GREEN_PERIOD_MS  250U
#define HEARTBEAT_LED_BLUE_PERIOD_MS   125U

#define HEARTBEAT_PRIO_CAN_TX          6U
#define HEARTBEAT_PRIO_U32             5U
#define HEARTBEAT_PRIO_U16             4U
#define HEARTBEAT_PRIO_LED             3U
#define HEARTBEAT_PRIO_U8              2U

/* Words. The port minimum is 256, and the saved context is 40 words.
 * An earlier emulator run to guest tick 4002 left these unused words (high-water):
 * U32 144, U16 147, U8 inc 147, U8 dec 146, red 172, green 173, blue 174,
 * CAN TX 185, idle 181. Used words plus a 64-word margin is still below
 * 256, so the depth stays at the port minimum. */
#define HEARTBEAT_U32_STACK_DEPTH      256U
#define HEARTBEAT_U16_STACK_DEPTH      256U
#define HEARTBEAT_U8_INC_STACK_DEPTH   256U
#define HEARTBEAT_U8_DEC_STACK_DEPTH   256U
#define HEARTBEAT_LED_RED_STACK_DEPTH  256U
#define HEARTBEAT_LED_GREEN_STACK_DEPTH 256U
#define HEARTBEAT_LED_BLUE_STACK_DEPTH 256U
#define HEARTBEAT_CAN_TX_STACK_DEPTH   256U
#define HEARTBEAT_IDLE_STACK_DEPTH     256U

#define HEARTBEAT_TX_QUEUE_LENGTH      8U
#define HEARTBEAT_TX_MAILBOXES         4U
#define HEARTBEAT_TX_TIMEOUT_MS        20U

#define HEARTBEAT_PIT_HZ               40000000UL

#define HEARTBEAT_MSG_U32              0U
#define HEARTBEAT_MSG_U16              1U
#define HEARTBEAT_MSG_U8_INC           2U
#define HEARTBEAT_MSG_U8_DEC           3U
#define HEARTBEAT_MSG_COUNT            4U

#endif /* HEARTBEAT_CONFIG_H */
