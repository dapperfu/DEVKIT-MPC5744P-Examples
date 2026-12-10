/*
 * @file board_config.h
 * @brief DEVKIT-MPC5744P Rev E pads and peripheral indexes.
 *
 * Spec section 3. The RGB LED is active low (SCH-29333 Rev. E1 sheet 9).
 * PC12 is eTimer_0 channel 5, not a FlexPWM pad (MPC5744PRMAD Rev. 2
 * Table 2-5, printed p. 45).
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include "heartbeat_config.h"

#define BOARD_PAD_RED              43U     /* PC11, GPIO, active low */
#define BOARD_PAD_GREEN            44U     /* PC12, eTimer_0 ETC5 */
#define BOARD_PAD_BLUE             45U     /* PC13, GPIO, active low */
#define BOARD_PAD_POT              76U     /* PE12, ADC1_AN6 */
#define BOARD_PAD_CAN_TX           16U     /* PB0 */
#define BOARD_PAD_CAN_RX           17U     /* PB1 */
#define BOARD_CAN_RX_IMCR          32U

#define BOARD_LED_ON               0U
#define BOARD_LED_OFF              1U

#define BOARD_GREEN_SSS_ETIMER     1U      /* MSCR[44] SSS = ETC5 */
#define BOARD_CAN_TX_SSS           1U
#define BOARD_CAN_RX_SSS           2U      /* IMCR[32] selects PB1 */

#define BOARD_ETIMER_CHANNEL       5U
#define BOARD_ADC_CHANNEL          6U

#define BOARD_STM_VECTOR           36
#define BOARD_ADC_EOC_VECTOR       500
#define BOARD_CAN_ERR_VECTOR       520
#define BOARD_CAN_BOFF_VECTOR      521
#define BOARD_CAN_MB_VECTOR        522

/* INTC: higher number is higher priority. Yield is 1. STM is above CAN
 * so a mailbox interrupt cannot stretch a deadline by more than the
 * CAN handler. Handlers do not nest. */
#define BOARD_IRQ_YIELD            1U
#define BOARD_IRQ_CAN              4U
#define BOARD_IRQ_ADC              5U
#define BOARD_IRQ_STM              8U

#define BOARD_PCTL_ADC_1           126     /* MC_ME_PCTL126 is ADC_1 */
#define BOARD_PCTL_CAN_0           79
#define BOARD_PCTL_ETIMER_0        247

#endif /* BOARD_CONFIG_H */
