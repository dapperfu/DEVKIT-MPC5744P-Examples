/*
 * board.h - DEVKIT-MPC5744P CAN identifiers, message buffers, LED colours
 * and the XCP event of the ECM1 example.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* CAN identifiers (standard, 11 bit), 500 kbit/s on FlexCAN_0. Each ECM of
 * examples/applications/XCP has its own pair, so both share one bus. */
#define CAN_ID_XCP_CMD    0x7E0U  /* XCP master to this board (CRO) */
#define CAN_ID_XCP_RES    0x7E1U  /* XCP responses and DAQ from this board (DTO) */

/* FlexCAN_0 message buffers */
#define CAN_MB_XCP_RX         4U  /* its interrupt is vector 523 (buffers 4..7) */
#define CAN_MB_XCP_TX         8U  /* first of the XCP transmit buffers */
#define CAN_MB_XCP_TX_COUNT   8U

/* LED colour: one bit per component of the RGB LED */
#define LED_RED           0x01U   /* PC11 */
#define LED_GREEN         0x02U   /* PC12 */
#define LED_BLUE          0x04U   /* PC13 */

/* The signal task: its period, and the name of its event channel (DAQ
 * raster), which says the same */
#define SIGNAL_PERIOD_MS      50U
#define XCP_EVENT_SIGNAL      "50ms"

#endif /* BOARD_H_ */
