/*
 * board.h - DEVKIT-MPC5744P CAN identifiers, message buffers, LED colours
 * and XCP event names of the Fault_Manager_MPC5744P example.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* CAN identifiers (standard, 11 bit), 500 kbit/s on FlexCAN_0.
 * Fault_Manager_MPC5744P.dbc describes the two messages. */
#define CAN_ID_IO         0x150U  /* FAULT_IO: buttons, LEDs, potentiometer */
#define CAN_ID_STATUS     0x151U  /* FAULT_STATUS: state of the fault manager */
#define CAN_ID_XCP_CMD    0x7E0U  /* XCP master to this board */
#define CAN_ID_XCP_RES    0x7E1U  /* XCP responses and DAQ from this board */

/* FlexCAN_0 message buffers. A transmit buffer belongs to one sender. */
#define CAN_MB_IO             0U
#define CAN_MB_STATUS         1U
#define CAN_MB_XCP_RX         4U  /* its interrupt is vector 523 (buffers 4..7) */
#define CAN_MB_XCP_TX         8U  /* first of the XCP transmit buffers */
#define CAN_MB_XCP_TX_COUNT   8U

/* LED colour: one bit per component of the RGB LED */
#define LED_RED           0x01U   /* PC11 */
#define LED_GREEN         0x02U   /* PC12 */
#define LED_BLUE          0x04U   /* PC13 */

/* XCP event channels (DAQ rasters) */
#define XCP_EVENT_1MS     "1ms"
#define XCP_EVENT_10MS    "10ms"

#endif /* BOARD_H_ */
