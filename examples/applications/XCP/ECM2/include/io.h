/*
 * io.h - the potentiometer, the two user buttons and the RGB LED of the
 * DEVKIT-MPC5744P.
 */
#ifndef IO_H_
#define IO_H_

#include <stdint.h>

#define ADC_MAX          0x0FFFU   /* 12 bit result */
#define IO_DEBOUNCE_SAMPLES  3U   /* a button changes after this many equal samples */

/* Button bits, as returned by io_buttons_raw() and io_debounce() */
#define IO_SW1           0x01U     /* PF12 */
#define IO_SW2           0x02U     /* PF13 */

/* Pins, ADC calibration and start of the continuous conversion */
void io_init(void);

/* Latest result of the potentiometer (ADC1_AN6, PE12), 0..ADC_MAX */
uint16_t io_pot(void);

/* The button pins as they are now: IO_SW1 | IO_SW2, 1 = pressed */
uint8_t io_buttons_raw(void);

/* Debounce button bits. Call at a fixed rate with the raw bits; returns
 * the debounced bits. A button changes state when IO_DEBOUNCE_SAMPLES samples
 * in a row differ from its state. */
uint8_t io_debounce(uint8_t raw);

/* Switch the RGB LED: LED_RED | LED_GREEN | LED_BLUE (board.h) */
void io_leds(uint8_t color);

#endif /* IO_H_ */
