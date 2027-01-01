/* gpio.h - SIUL2 pads, the three GPIO loopbacks and their interrupts */
#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>

#define GPIO_LOOPS 3U

/* Written by the interrupt; 32 bit, so a task reads each one whole */
typedef struct {
    volatile uint32_t edges;
    volatile uint32_t stamp;        /* STM count of the last edge */
    volatile uint32_t interval;     /* STM counts between the last two */
    volatile uint32_t latency;      /* STM counts from output to handler */
} gpio_edge_t;

extern gpio_edge_t gpio_edge[GPIO_LOOPS];

void pad_output(uint32_t pad, uint32_t level);
void pad_periph_out(uint32_t pad, uint32_t sss);
/* pull: 0 none, 1 down, 2 up */
void pad_input(uint32_t pad, uint32_t pull);
void pad_route(uint32_t imcr, uint32_t sss);
void pad_analog(uint32_t pad);
void pad_analog_input(uint32_t pad);    /* for the ADC and pad_read() */
void pad_write(uint32_t pad, uint32_t level);
uint32_t pad_read(uint32_t pad);

void gpio_init(void);
void gpio_loop_write(uint32_t loop, uint32_t level);
uint32_t gpio_loop_read(uint32_t loop);
void gpio_isr(void);                /* vectors 244, 245, 246 */

#endif
