/*
 * sq_gpio.h - ten CPU-driven GPIO square waves and the ISR probe.
 * Implements: SQ-GPIO-001, SQ-GPIO-002
 */
#ifndef SQ_GPIO_H
#define SQ_GPIO_H

#include <stdint.h>

void sq_gpio_init(void);

/* Write the ten pads from a 10-bit counter (bit 0 = GPIO10). */
void sq_gpio_write_counter(uint32_t counter);

/* Write only the bits that changed between previous and counter. */
void sq_gpio_write_changed(uint32_t counter, uint32_t changed);

/* Mode E: masked parallel port writes; returns the number of bus stores. */
uint32_t sq_gpio_write_parallel(uint32_t counter);

void sq_isr_probe_high(void);
void sq_isr_probe_low(void);

#endif /* SQ_GPIO_H */
