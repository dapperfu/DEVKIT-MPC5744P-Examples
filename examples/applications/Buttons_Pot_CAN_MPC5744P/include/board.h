/*
 * board.h - DEVKIT-MPC5744P pins and the CAN messages of the
 * Buttons_Pot_CAN_MPC5744P example.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* User buttons: the pin reads 1 while the button is pressed */
#define PIN_SW1           PF12
#define PIN_SW2           PF13

/* RGB LED, active low */
#define PIN_LED_RED       PC11
#define PIN_LED_GREEN     PC12
#define PIN_LED_BLUE      PC13

/*
 * CAN message DEVKIT_IO (Buttons_Pot_CAN_MPC5744P.dbc): standard identifier,
 * 500 kbit/s on FlexCAN_0, sent every 10 ms.
 *
 *   byte 0  bit 0: SW1 pressed      bit 1: SW2 pressed
 *           bit 2: blue LED on      bit 3: red LED on
 *   byte 1  potentiometer, ADC raw value 0..4095, most significant byte
 *   byte 2  potentiometer, least significant byte
 *   byte 3  green LED duty cycle, 0 (off) .. 255 (fully on)
 */
#define CAN_ID_DEVKIT_IO  0x120U
#define CAN_DLC_DEVKIT_IO 4U

/* XCP on CAN */
#define CAN_ID_XCP_CMD    0x7E0U  /* XCP master to this board */
#define CAN_ID_XCP_RES    0x7E1U  /* XCP responses and DAQ from this board */

/* FlexCAN_0 message buffers. A transmit buffer belongs to one sender. */
#define CAN_MB_DEVKIT_IO  0U
#define CAN_MB_XCP_TX     1U
#define CAN_MB_XCP_RX     4U

#define IO_BIT_SW1        0x01U
#define IO_BIT_SW2        0x02U
#define IO_BIT_LED_BLUE   0x04U
#define IO_BIT_LED_RED    0x08U

#endif /* BOARD_H_ */
