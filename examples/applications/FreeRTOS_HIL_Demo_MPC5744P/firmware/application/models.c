/* models.c - control workloads at three rates.
 * Implements: HIL-SRS-020 */
#include "models.h"
#include "waveform.h"

float lpf_step(float *y, float u, float dt_s, float fc_hz)
{
    float w = 6.2831853f * fc_hz * dt_s;

    *y += (u - *y) * (w / (1.0f + w));
    return *y;
}

float butter_step(butter_t *b, float u)
{
    /* scipy.signal.butter(4, 5, fs=100, output='sos') */
    static const float g[2] = { 0.0190368f, 0.0218839f };
    static const float a1[2] = { -1.4796742f, -1.7009643f };
    static const float a2[2] = { 0.5558215f, 0.7884997f };
    uint32_t i;

    for (i = 0U; i < 2U; i++) {
        float y = (g[i] * u) + b->s[i][0];

        b->s[i][0] = (2.0f * g[i] * u) - (a1[i] * y) + b->s[i][1];
        b->s[i][1] = (g[i] * u) - (a2[i] * y);
        u = y;
    }
    return u;
}

float pid_step(pid_state_t *s, float e, float kp, float ki, float kd, float dt_s)
{
    float d = (e - s->e) / dt_s;

    s->i += e * dt_s * ki;
    if (s->i > 10.0f) {             /* anti-windup */
        s->i = 10.0f;
    } else if (s->i < -10.0f) {
        s->i = -10.0f;
    }
    s->e = e;
    return (kp * e) + s->i + (kd * d);
}

float observer_step(observer_t *o, float u, float y, float tau_s, float dt_s)
{
    float a = dt_s / (tau_s + dt_s);
    float pred = o->v + (a * ((u + o->d) - o->v));
    float err = y - pred;

    o->v = pred + (0.5f * err);
    o->d += 0.1f * err;
    return o->v;
}

float rms_step(rms_t *r, float u)
{
    float x;
    float mean;
    uint32_t i;
    uint32_t k = r->n % RMS_N;

    r->x2[k] = u * u;
    r->n++;
    r->sum = 0.0f;
    for (i = 0U; i < RMS_N; i++) {
        r->sum += r->x2[i];
    }
    mean = r->sum / (float)RMS_N;
    if (!(mean > 0.0f)) {
        return 0.0f;
    }
    x = (mean > 1.0f) ? mean : 1.0f;
    for (i = 0U; i < 12U; i++) {    /* Newton's square root */
        x = 0.5f * (x + (mean / x));
    }
    return x;
}

void dft_put(dft_t *d, float u)
{
    d->x[d->n % DFT_N] = u;
    d->n++;
}

uint32_t dft_peak(dft_t *d, float *amplitude)
{
    float best = -1.0f;
    float x;
    uint32_t at = 0U;
    uint32_t i;
    uint32_t j = 0U;
    uint32_t half;

    for (i = 0U; i < DFT_N; i++) {  /* oldest first, bit reversed */
        uint32_t m = DFT_N >> 1;

        d->re[j] = d->x[(d->n + i) % DFT_N];
        d->im[j] = 0.0f;
        while ((m != 0U) && ((j & m) != 0U)) {
            j ^= m;
            m >>= 1;
        }
        j |= m;
    }
    for (half = 1U; half < DFT_N; half *= 2U) {
        uint32_t k;

        for (k = 0U; k < half; k++) {
            float t = (float)k / (float)(2U * half);
            float wi = -wave_sin(t);
            float wr = wave_sin(wave_phase(t, 90.0f));

            for (i = k; i < DFT_N; i += 2U * half) {
                float re = (d->re[i + half] * wr) - (d->im[i + half] * wi);
                float im = (d->re[i + half] * wi) + (d->im[i + half] * wr);

                d->re[i + half] = d->re[i] - re;
                d->im[i + half] = d->im[i] - im;
                d->re[i] += re;
                d->im[i] += im;
            }
        }
    }
    for (i = 1U; i < (DFT_N / 2U); i++) {
        float p = (d->re[i] * d->re[i]) + (d->im[i] * d->im[i]);

        if (p > best) {
            best = p;
            at = i;
        }
    }
    x = (best > 1.0f) ? best : 1.0f;
    for (i = 0U; i < 16U; i++) {
        x = 0.5f * (x + (best / x));
    }
    *amplitude = x / (float)(DFT_N / 2U);
    return at;
}

float matrix_step(uint32_t times)
{
    static float a[MAT_N][MAT_N];
    static float b[MAT_N][MAT_N];
    static float c[MAT_N][MAT_N];
    float trace = 0.0f;
    uint32_t i;
    uint32_t j;
    uint32_t k;

    for (i = 0U; i < MAT_N; i++) {
        for (j = 0U; j < MAT_N; j++) {
            a[i][j] = (float)(i + j);
            b[i][j] = (i == j) ? 2.0f : 0.0f;
        }
    }
    while (times != 0U) {
        times--;
        trace = 0.0f;
        for (i = 0U; i < MAT_N; i++) {
            for (j = 0U; j < MAT_N; j++) {
                float s = 0.0f;

                for (k = 0U; k < MAT_N; k++) {
                    s += a[i][k] * b[k][j];
                }
                c[i][j] = s;
            }
            trace += c[i][i];
        }
    }
    return trace;
}
