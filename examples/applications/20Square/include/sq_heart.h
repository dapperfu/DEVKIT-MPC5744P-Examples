/*
 * sq_heart.h - the board smoke test on the on-board RGB LED: red beats
 * like a heart at 1 Hz, blue's brightness follows the potentiometer RV1,
 * green off. A board with nothing connected shows that the program runs
 * and that its I/O works.
 *
 * Modes B-E: a FreeRTOS task released every 1 ms tick (1 kHz) sets both
 * LEDs. Mode A runs without the scheduler, so its busy-wait loop polls
 * PIT_0 channel 3, a 1 kHz timer without an interrupt, instead.
 *
 * Implements: SQ-LED-001, SQ-LED-003, SQ-LED-004
 */
#ifndef SQ_HEART_H
#define SQ_HEART_H

#include <stdint.h>

/* The three LED pads as outputs, all dark; ADC_1 converting the
 * potentiometer continuously. After sq_clock_init(). */
void sq_heart_init(void);

/* Set red and blue for ms milliseconds after the start; reads the
 * potentiometer at the start of each SQ_POT_PERIOD_MS */
void sq_heart_set(uint32_t ms);

/* Modes B-E: create the 1 kHz heartbeat task (before the scheduler) */
void sq_heart_task_start(void);

/* Mode A: start the 1 kHz poll timer, then call sq_heart_poll() often */
void sq_heart_poll_start(void);
void sq_heart_poll(void);

#endif /* SQ_HEART_H */
