/*
 * sq_heart.h - the on-board RGB LED beats like a heart: red at 1 Hz, blue
 * at 2 Hz, green off.
 *
 * Modes B-E: a FreeRTOS task released every 1 ms tick (1 kHz) sets both
 * LEDs. Mode A runs without the scheduler, so its busy-wait loop polls
 * PIT_0 channel 3, a 1 kHz timer without an interrupt, instead.
 *
 * Implements: SQ-LED-001, SQ-LED-002, SQ-LED-003
 */
#ifndef SQ_HEART_H
#define SQ_HEART_H

#include <stdint.h>

/* The three LED pads as outputs, all dark */
void sq_heart_init(void);

/* Set red and blue for ms milliseconds after the start */
void sq_heart_set(uint32_t ms);

/* Modes B-E: create the 1 kHz heartbeat task (before the scheduler) */
void sq_heart_task_start(void);

/* Mode A: start the 1 kHz poll timer, then call sq_heart_poll() often */
void sq_heart_poll_start(void);
void sq_heart_poll(void);

#endif /* SQ_HEART_H */
