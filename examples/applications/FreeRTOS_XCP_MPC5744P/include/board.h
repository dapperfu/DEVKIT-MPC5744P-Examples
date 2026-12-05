/*
 * board.h - DEVKIT-MPC5744P pins, CAN identifiers and helpers shared by the
 * FreeRTOS_XCP_MPC5744P example.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* CAN identifiers (standard, 11 bit), 500 kbit/s on FlexCAN_0 */
#define CAN_ID_COUNTER    0x100U  /* DLC 1: counter */
#define CAN_ID_ADC        0x101U  /* DLC 3: LED colour, ADC raw value (MSB first) */
#define CAN_ID_XCP_CMD    0x7E0U  /* XCP master to this board */
#define CAN_ID_XCP_RES    0x7E1U  /* XCP responses and DAQ from this board */

/* FlexCAN_0 message buffers. A transmit buffer belongs to one sender. */
#define CAN_MB_COUNTER    0U
#define CAN_MB_ADC        1U
#define CAN_MB_XCP_TX     2U
#define CAN_MB_XCP_RX     4U      /* its interrupt is vector 523 (buffers 4..7) */

/* LED colour: one bit per component of the RGB LED */
#define LED_RED           0x01U   /* PC11 */
#define LED_GREEN         0x02U   /* PC12 */
#define LED_BLUE          0x04U   /* PC13 */

#endif /* BOARD_H_ */
