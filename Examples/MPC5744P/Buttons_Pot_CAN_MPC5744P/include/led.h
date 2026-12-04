/*
 * led.h - the RGB LED of the DEVKIT-MPC5744P: red (PC11) and blue (PC13)
 * on or off, green (PC12) dimmed by a software PWM, and the 10 ms tick that
 * the PWM timer gives the main loop.
 */
#ifndef LED_H_
#define LED_H_

#include <stdint.h>

#define LED_DUTY_MAX  255U             /* 8 bit duty cycle */

/* LEDs off, PIT_0 channel 0 and its interrupt (vector 226) started.
 * Interrupts must be enabled (xcptn_xmpl) for the PWM to run. */
void led_init(void);

void led_toggle_red(void);
void led_toggle_blue(void);
uint8_t led_red_is_on(void);
uint8_t led_blue_is_on(void);

/* Brightness of the green LED: 0 off .. LED_DUTY_MAX fully on. Takes effect
 * at the start of the next PWM period. */
void led_set_green_duty(uint8_t duty);

/* Number of PWM periods (10 ms each) since led_init, wraps around */
uint32_t led_ticks(void);

#endif /* LED_H_ */
