/* etimer.h - eTimer_0 channels 0 to 5: capture and edge counting */
#ifndef ETIMER_H
#define ETIMER_H

#include <stdint.h>
#include "capture_math.h"

#define ETIMER_CHS 6U

typedef struct {
    volatile uint32_t captures;     /* complete measurements */
    volatile uint32_t overruns;     /* edges that do not fit together */
    volatile uint32_t latency_ns;   /* last edge to its handler */
} etimer_stat_t;

extern etimer_stat_t etimer_stat[ETIMER_CHS];

void etimer_init(void);
void etimer_filter(uint8_t period, uint8_t count);
/* Capture mode with this prescaler; a new one discards what is running */
void etimer_range(uint32_t ch, uint8_t prsc);
/* 1 with a new measurement in *out (the next one is then armed), else 0 */
int etimer_read(uint32_t ch, capture_t *out);
/* Hardware edge counting on all channels, in place of capture */
void etimer_count_start(void);
void etimer_count_stop(uint16_t edges[ETIMER_CHS]);
/* Pull-downs of channels 0, 2 and 4, whose signals also feed the RC filters.
 * Their 10 to 80 uA through the 4 kOhm of the level translator take 0.04 to
 * 0.32 V off a high level: off while voltages are judged. Otherwise on, so
 * that an input without its wire does not float. */
void etimer_pulls(uint32_t on);
uint32_t etimer_pin(uint32_t ch);
void etimer_isr0(void);             /* vectors 611 .. 616 */
void etimer_isr1(void);
void etimer_isr2(void);
void etimer_isr3(void);
void etimer_isr4(void);
void etimer_isr5(void);

#endif
