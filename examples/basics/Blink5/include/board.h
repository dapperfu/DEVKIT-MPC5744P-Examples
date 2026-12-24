/*
 * board.h - DEVKIT-MPC5744P CAN identifiers, message buffers and the XCP
 * event of the Blink5 example.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* CAN identifiers (standard, 11 bit), 500 kbit/s on FlexCAN_0 */
#define CAN_ID_XCP_CMD    0x7E0U  /* XCP master to this board */
#define CAN_ID_XCP_RES    0x7E1U  /* XCP responses and DAQ from this board */

/* FlexCAN_0 message buffers */
#define CAN_MB_XCP_RX         4U  /* its interrupt is vector 523 (buffers 4..7) */
#define CAN_MB_XCP_TX         8U  /* first of the XCP transmit buffers */
#define CAN_MB_XCP_TX_COUNT   8U

/* The XCP loop: its nominal period, and the name of its event channel
 * (DAQ raster), which says the same */
#define XCP_LOOP_PERIOD_MS    10U
#define XCP_EVENT_LOOP        "10ms"

#endif /* BOARD_H_ */
