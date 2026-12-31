/*
 * buttons.h - the two user buttons of the DEVKIT-MPC5744P, SW1 (PF12) and
 * SW2 (PF13), debounced.
 */
#ifndef BUTTONS_H_
#define BUTTONS_H_

#include <stdint.h>

#define BUTTON_SW1    0U
#define BUTTON_SW2    1U
#define BUTTON_COUNT  2U

void buttons_init(void);

/* Read both buttons. Call at a fixed period (10 ms here): a button changes
 * state when two samples in a row agree. */
void buttons_sample(void);

/* 1 while the button is held down (debounced) */
uint8_t button_is_down(uint8_t button);

/* 1 once for each press: the sample in which the button went down */
uint8_t button_was_pressed(uint8_t button);

#endif /* BUTTONS_H_ */
