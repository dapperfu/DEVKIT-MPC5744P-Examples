/* stimulus.h - arming, and everything the board drives onto its harness */
#ifndef STIMULUS_H
#define STIMULUS_H

#include <stdint.h>

/* What a test wants in place of the Blink6 calibrations. All zero is off. */
typedef struct {
    uint8_t active;
    uint8_t lit;            /* PWM outputs that are on */
    uint8_t gpio;           /* the test writes the GPIO loops itself */
    uint8_t fault;          /* faults are expected */
    float freq_hz[3];
    float duty_pct[6];
    float sine_hz;          /* not 0: A0, A1, A2 follow a sine instead */
} stim_t;

extern volatile uint32_t stim_ms;       /* steps since the start */
extern volatile uint32_t stim_changed;  /* stim_ms of the last PWM change */
extern volatile float stim_turns;       /* phase of the sine of stim_t */
extern volatile uint8_t stim_tripped;   /* unexpected PWM fault: latched */

void stimulus_set(const stim_t *s);     /* NULL: back to the calibrations */
void stimulus_gpio(uint32_t loop, uint32_t level);  /* with stim_t.gpio */
uint32_t stimulus_gpio_edges(uint32_t loop);
void stimulus_step(void);               /* every 1 ms */

#endif
