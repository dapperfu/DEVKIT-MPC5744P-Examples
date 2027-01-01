/* sent.h - three synthesized SENT outputs and the SRX receivers */
#ifndef SENT_H
#define SENT_H

#include <stdint.h>
#include "sent_frame.h"

#define SENT_CHS 3U

typedef struct {
    volatile uint32_t sent;         /* frames */
    volatile uint32_t valid;
    volatile uint32_t crc_errors;
    volatile uint32_t other_errors; /* calibration, nibble, edges, overflow */
    volatile uint32_t data;         /* last valid, 24 bit */
} sent_stat_t;

extern sent_stat_t sent_stat[SENT_CHS];

/* tick_us 20 .. 90 */
void sent_start(uint32_t tick_us, const uint32_t data[SENT_CHS], int bad_crc);
void sent_stop(void);
void sent_poll(void);               /* at least once per frame */
void sent_pit_isr(void);            /* vector 227 */

#endif
