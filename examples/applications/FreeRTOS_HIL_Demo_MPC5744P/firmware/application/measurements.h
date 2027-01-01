/* measurements.h - everything the board reads back from its harness */
#ifndef MEASUREMENTS_H
#define MEASUREMENTS_H

#include <stdint.h>

#define TRACE_N 100U

extern volatile uint8_t meas_hold_etimer;   /* a test counts edges with it */
/* ADC_0 voltages from the step in which PWM A0 goes above 50 % */
extern float meas_trace[3][TRACE_N];
extern volatile uint32_t meas_trace_n;      /* 0 arms it; TRACE_N: full */

/* Correlation of ADC_0 with the test sine */
typedef struct {
    float i[3];
    float q[3];
    uint32_t n;
} iq_t;

void measurements_init(void);
void measurements_step(void);               /* every 1 ms */
void meas_iq_start(uint32_t samples);
int meas_iq_done(iq_t *out);                /* nonzero when complete */

#endif
