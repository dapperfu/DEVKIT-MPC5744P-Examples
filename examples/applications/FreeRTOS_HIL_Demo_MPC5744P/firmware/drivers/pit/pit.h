/* pit.h - time: STM_0 as free-running counter, PIT_0 channels, INTC */
#ifndef PIT_H
#define PIT_H

#include <stdint.h>

#define STM_PER_US   40U             /* STM_0 runs at PBRIDGE, 40 MHz */
#define STM_NS(c)    ((c) * 25U)

/* STM_0 channel 0 is the FreeRTOS tick (freertos/port.c) */
#define PIT_CH_BASE  0U              /* 1 ms: stimulus and measurement */
#define PIT_CH_SENT  1U
#define PIT_CH_TEST  2U

typedef struct {
    volatile uint32_t count;
    volatile uint32_t min;           /* STM counts between interrupts */
    volatile uint32_t max;
} pit_stat_t;

extern pit_stat_t pit_stat;

void time_init(void);
uint32_t stm_now(void);
void irq_enable(uint32_t vector, uint32_t priority);
void pit_start(uint32_t ch, uint32_t counts);
void pit_next(uint32_t ch, uint32_t counts);  /* from the next expiry on */
void pit_stop(uint32_t ch);
void pit_ack(uint32_t ch);
void pit_test_start(uint32_t period_us);      /* 0 stops it */
void pit_test_isr(void);                      /* vector 228 */

#endif
