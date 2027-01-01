/*
 * models.h - control workloads at three rates, hand-written C in the form of
 * Simulink step functions (see the README: no MATLAB was at hand)
 */
#ifndef MODELS_H
#define MODELS_H

#include <stdint.h>

#define RMS_N   64U
#define DFT_N   128U
#define MAT_N   8U

float lpf_step(float *y, float u, float dt_s, float fc_hz);

/* Fourth-order Butterworth low-pass, 5 Hz at 100 Hz: two biquads */
typedef struct { float s[2][2]; } butter_t;
float butter_step(butter_t *b, float u);

typedef struct { float i; float e; } pid_state_t;
float pid_step(pid_state_t *s, float e, float kp, float ki, float kd, float dt_s);

/* Observer of an RC filter: voltage and input offset from duty and ADC */
typedef struct { float v; float d; } observer_t;
float observer_step(observer_t *o, float u, float y, float tau_s, float dt_s);

typedef struct { float x2[RMS_N]; float sum; uint32_t n; } rms_t;
float rms_step(rms_t *r, float u);

/* Largest of bins 1 to 63 of the last 128 samples, and its amplitude */
typedef struct { float x[DFT_N]; uint32_t n; float re[DFT_N]; float im[DFT_N]; } dft_t;
void dft_put(dft_t *d, float u);
uint32_t dft_peak(dft_t *d, float *amplitude);

/* times products of 8 x 8 matrices; the trace of the last */
float matrix_step(uint32_t times);

#endif
