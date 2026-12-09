/*
 * heartbeat_config.h - every number of the Heartbeat example in one place:
 * CAN identifiers and lengths, periods, priorities, stack sizes, pins and
 * the board revision.
 *
 * The values are the design defaults of docs/requirements.md. Nothing in
 * this file depends on FreeRTOS or on the MCU header, so the host unit tests
 * (tests/) include it too.
 */
#ifndef HEARTBEAT_CONFIG_H
#define HEARTBEAT_CONFIG_H

/* ------------------------------------------------------------------------
 * Board revision. Implements: HB-BRD-001
 *   'E'  Rev. E/E1: FlexCAN_0 goes through J174 (default 1-2 / 3-4) to the
 *        CAN transceiver of the MC33FS6522 SBC (SCH-29333 sheet 11), which
 *        is powered from the 12 V barrel jack only.
 *   'B'  Rev. B: a separate CAN transceiver, powered from the board supply.
 * Select with make BOARD_REV=B, which defines BOARD_REV_B.
 * ---------------------------------------------------------------------- */
#if defined(BOARD_REV_B)
#define BOARD_REV 'B'
#else
#define BOARD_REV 'E'
#endif

/* ------------------------------------------------------------------------
 * CAN messages. Implements: HB-CAN-002 .. HB-CAN-005, HB-CAN-007
 * A faster message has a lower identifier: it wins arbitration.
 * ---------------------------------------------------------------------- */
#define HB_U32_INC_CAN_ID        0x101U   /* Heartbeat_U32_Inc */
#define HB_U16_INC_CAN_ID        0x102U   /* Heartbeat_U16_Inc */
#define HB_U8_INC_CAN_ID         0x104U   /* Heartbeat_U8_Inc */
#define HB_U8_DEC_CAN_ID         0x105U   /* Heartbeat_U8_Dec */

#define HB_U32_INC_DLC           4U
#define HB_U16_INC_DLC           2U
#define HB_U8_INC_DLC            1U
#define HB_U8_DEC_DLC            1U

/* ------------------------------------------------------------------------
 * Periods, in milliseconds. Implements: HB-CAN-002 .. HB-CAN-005,
 * HB-LED-001 .. HB-LED-003
 * A LED period is the time between two toggles: half of its blink period.
 * ---------------------------------------------------------------------- */
#define HB_U32_INC_PERIOD_MS     10U      /* 100 Hz */
#define HB_U16_INC_PERIOD_MS     100U     /* 10 Hz */
#define HB_U8_INC_PERIOD_MS      1000U    /* 1 Hz */
#define HB_U8_DEC_PERIOD_MS      2000U    /* 0.5 Hz */

#define LED_RED_TOGGLE_MS        500U     /* 1 Hz */
#define LED_GREEN_TOGGLE_MS      250U     /* 2 Hz */
#define LED_BLUE_TOGGLE_MS       125U     /* 4 Hz */

/* ------------------------------------------------------------------------
 * Task priorities (configMAX_PRIORITIES is 8). Implements: HB-RTOS-002
 * ---------------------------------------------------------------------- */
#define CAN_TX_PRIORITY          6U
#define HB_U32_INC_PRIORITY      5U
#define HB_U16_INC_PRIORITY      4U
#define LED_PRIORITY             3U
#define HB_U8_INC_PRIORITY       2U
#define HB_U8_DEC_PRIORITY       2U

/* ------------------------------------------------------------------------
 * Stacks, in 32-bit words. Implements: HB-MEM-002
 *
 * A saved context is 40 words (portasm.S); interrupt handlers run on the
 * start-up stack, not on task stacks. At -O0 the deepest call chains are
 * the FreeRTOS queue and delay functions with their critical sections,
 * about 70 words in all. 192 words leaves more than half free for every
 * task; the measured high-water marks are in docs/verification.md and the
 * RAM report (make ram-report).
 * ---------------------------------------------------------------------- */
#define HB_TASK_STACK_WORDS      192U
#define CAN_TX_STACK_WORDS       256U     /* the deepest: queue, semaphore, driver */
#define LED_TASK_STACK_WORDS     160U
#define IDLE_TASK_STACK_WORDS    128U     /* configMINIMAL_STACK_SIZE */

/* ------------------------------------------------------------------------
 * CAN transmission. Implements: HB-TX-002, HB-TX-004
 *
 * The queue holds a little over 2 ticks of the worst burst: at tick 0 of
 * every 2 s all four producers release together (4 frames), plus the
 * 100 Hz frames that wait while the bus is down.
 * ---------------------------------------------------------------------- */
#define CAN_TX_QUEUE_LENGTH      16U
#define CAN_TX_MAILBOX_COUNT     4U       /* FlexCAN_0 MB0..MB3: one interrupt, vector 522 */
#define CAN_TX_MAILBOX_TIMEOUT_MS 20U     /* two U32 periods without a free mailbox: the bus is down */

/* ------------------------------------------------------------------------
 * Pins (SIUL2 MSCR index = port * 16 + pin). SCH-29333 Rev. E1 sheet 9:
 * D7 has its common anode on 3V3_SR2 and each cathode through 270 ohm to
 * the pad, so a colour is lit while its pad is low.
 * Implements: HB-LED-004
 * ---------------------------------------------------------------------- */
#define LED_RED_PAD              43U      /* PC11 */
#define LED_GREEN_PAD            44U      /* PC12 */
#define LED_BLUE_PAD             45U      /* PC13 */
#define LED_LEVEL_ON             0U
#define LED_LEVEL_OFF            1U

#define CAN0_TX_PAD              16U      /* PB0, CAN0_TX: MSCR SSS = 1 */
#define CAN0_RX_PAD              17U      /* PB1, CAN0_RX */
#define CAN0_RX_IMCR             32U      /* IMCR of CAN0_RX: SSS = 2 selects PB1 */

/* ------------------------------------------------------------------------
 * Clocks set up by system160mhz() (Hello_World_FreeRTOS/src/mode_entry.c)
 * ---------------------------------------------------------------------- */
#define PIT_CLOCK_HZ             40000000UL  /* PBRIDGE = 160 MHz / 4 */
#define CAN_CLOCK_HZ             40000000UL  /* XOSC, CAN_CTRL1[CLKSRC] = 0 */
#define CAN_BIT_RATE             500000UL

#endif /* HEARTBEAT_CONFIG_H */
