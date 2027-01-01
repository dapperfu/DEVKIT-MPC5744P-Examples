/*
 * hil_manager.c - the self-tests and the task that runs them.
 *
 * A test drives its stimulus through stimulus_set(), waits, and reads the
 * measurements. A failed test does not end the run. Losing the strap or an
 * unexpected PWM fault does: wait_ms() then returns at once, and the result
 * of the test it was in is thrown away.
 * Implements: HIL-SRS-004, -005, -007, -014, -015, -018, -019, -021
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "flexpwm.h"
#include "etimer.h"
#include "adc.h"
#include "ctu.h"
#include "sent.h"
#include "linflexd.h"
#include "packet.h"
#include "waveform.h"
#include "calibration.h"
#include "stimulus.h"
#include "measurements.h"
#include "comms.h"
#include "hil_manager.h"

static volatile uint32_t stop;
static volatile uint32_t pending;
static volatile uint32_t pending_mask;
static uint16_t prbs = 0xACE1U;

static int aborted(void)
{
    return ((stop != 0U) || (HIL_Armed == 0U)) ? 1 : 0;
}

static void wait_ms(uint32_t ms)
{
    while ((ms != 0U) && (aborted() == 0)) {
        uint32_t n = (ms > 10U) ? 10U : ms;

        vTaskDelay(pdMS_TO_TICKS(n));
        ms -= n;
    }
}

static float absf(float v)
{
    return (v < 0.0f) ? -v : v;
}

/* All six outputs on, one duty and one frequency */
static stim_t steady(float hz, float duty)
{
    stim_t s;
    uint32_t i;

    memset(&s, 0, sizeof s);
    s.active = 1U;
    s.lit = PWM_ALL;
    for (i = 0U; i < 3U; i++) {
        s.freq_hz[i] = hz;
    }
    for (i = 0U; i < 6U; i++) {
        s.duty_pct[i] = duty;
    }
    return s;
}

/* The carriers and duty cycles of the calibrations, without blinking */
static stim_t nominal(void)
{
    stim_t s = steady(1000.0f, 50.0f);
    uint32_t i;

    for (i = 0U; i < 3U; i++) {
        s.freq_hz[i] = (float)cal_u(Blink6_Frequency_Hz[i], 100U, 20000U);
    }
    for (i = 0U; i < 6U; i++) {
        s.duty_pct[i] = cal_f(Blink6_Duty_pct[i], 5.0f, 95.0f);
    }
    return s;
}

/* Worst frequency error (%) and duty error (points) of six channels. A
 * channel with no measurement since the change counts as 100. */
static void pwm_errors(uint32_t ms, float *freq, float *duty)
{
    uint32_t before[6];
    uint32_t i;

    wait_ms(10U);
    for (i = 0U; i < 6U; i++) {
        before[i] = etimer_stat[i].captures;
    }
    wait_ms(ms);
    *freq = 0.0f;
    *duty = 0.0f;
    for (i = 0U; i < 6U; i++) {
        float f = 100.0f;
        float d = 100.0f;

        if (((etimer_stat[i].captures - before[i]) >= 2U) &&
            (ETIMER_Valid[i] != 0U)) {
            f = absf(100.0f * PWM_FrequencyError_Hz[i] / PWM_CommandedFrequency_Hz[i]);
            d = absf(PWM_DutyError_pct[i]);
        }
        *freq = (f > *freq) ? f : *freq;
        *duty = (d > *duty) ? d : *duty;
    }
}

/* ---- GPIO ---- */

static int gpio_toggle(uint32_t times)
{
    stim_t s;
    uint32_t n;
    uint32_t i;
    int bad = 0;

    memset(&s, 0, sizeof s);
    s.gpio = 1U;
    stimulus_set(&s);
    wait_ms(5U);
    for (n = 0U; (n < times) && (aborted() == 0); n++) {
        for (i = 0U; i < GPIO_LOOPS; i++) {     /* all patterns of three */
            stimulus_gpio(i, ((n ^ (n >> 1)) >> i) & 1U);
        }
        wait_ms(1U + cal_u(GPIO_Settle_ms, 1U, 100U));
        for (i = 0U; i < GPIO_LOOPS; i++) {
            if (gpio_loop_read(i) != ((GPIO_CommandedMask >> i) & 1U)) {
                bad++;
            }
        }
    }
    return bad;
}

static int test_gpio_state(float *v)
{
    int bad = gpio_toggle(32U);

    *v = (float)bad;
    return (bad == 0) ? 1 : 0;
}

static int test_gpio_edges(float *v)
{
    uint32_t out[GPIO_LOOPS];
    uint32_t in[GPIO_LOOPS];
    uint32_t i;
    int32_t worst = 0;
    int moved = 1;

    (void)gpio_toggle(1U);
    for (i = 0U; i < GPIO_LOOPS; i++) {
        out[i] = stimulus_gpio_edges(i);
        in[i] = gpio_edge[i].edges;
    }
    (void)gpio_toggle(100U);
    for (i = 0U; i < GPIO_LOOPS; i++) {
        uint32_t n = stimulus_gpio_edges(i) - out[i];
        int32_t d = (int32_t)((gpio_edge[i].edges - in[i]) - n);

        d = (d < 0) ? -d : d;
        worst = (d > worst) ? d : worst;
        moved = (n == 0U) ? 0 : moved;
    }
    *v = (float)worst;
    return ((worst == 0) && (moved != 0)) ? 1 : 0;
}

static int test_gpio_blink(float *v)
{
    uint32_t n0[GPIO_LOOPS];
    uint32_t t0[GPIO_LOOPS];
    uint32_t i;
    float worst = 0.0f;

    stimulus_set(NULL);
    wait_ms(700U);                  /* at least one edge of each first */
    for (i = 0U; i < GPIO_LOOPS; i++) {
        taskENTER_CRITICAL();
        n0[i] = gpio_edge[i].edges;
        t0[i] = gpio_edge[i].stamp;
        taskEXIT_CRITICAL();
    }
    wait_ms(2000U);
    for (i = 0U; i < GPIO_LOOPS; i++) {
        uint32_t n;
        uint32_t t;
        float e = 100.0f;

        taskENTER_CRITICAL();
        n = (gpio_edge[i].edges - n0[i]) & ~1UL;
        t = gpio_edge[i].stamp - t0[i];
        if (((gpio_edge[i].edges - n0[i]) & 1U) != 0U) {
            t -= gpio_edge[i].interval;     /* whole periods only */
        }
        taskEXIT_CRITICAL();
        if (n >= 2U) {
            float ms = (float)(t / (n / 2U)) / (1000.0f * (float)STM_PER_US);
            float want = (float)cal_u(LED_Blink5_Period_ms[i], 20U, 60000U);

            e = absf(100.0f * (ms - want) / want);
        }
        worst = (e > worst) ? e : worst;
    }
    *v = worst;
    return (worst <= 1.0f) ? 1 : 0;
}

/* ---- PWM and eTimer ---- */

static int test_pwm_freq(float *v)
{
    stim_t s = nominal();
    float duty;

    stimulus_set(&s);
    pwm_errors(40U, v, &duty);
    return (*v <= HIL_FreqTolerance_pct) ? 1 : 0;
}

static int test_pwm_duty(float *v)
{
    stim_t s = nominal();
    float freq;

    stimulus_set(&s);
    pwm_errors(40U, &freq, v);
    return (*v <= HIL_DutyTolerance_pct) ? 1 : 0;
}

static int test_pwm_freq_sweep(float *v)
{
    static const float hz[] = { 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f,
                                5000.0f, 10000.0f, 20000.0f };
    uint32_t i;
    int ok = 1;

    *v = 0.0f;
    for (i = 0U; (i < (sizeof hz / sizeof hz[0])) && (aborted() == 0); i++) {
        stim_t s = steady(hz[i], 50.0f);
        float f;
        float d;

        stimulus_set(&s);
        pwm_errors((i < 2U) ? 140U : 30U, &f, &d);
        *v = (f > *v) ? f : *v;
        ok = ((f <= HIL_FreqTolerance_pct) && (d <= HIL_DutyTolerance_pct)) ? ok : 0;
    }
    return ok;
}

static int test_pwm_duty_sweep(float *v)
{
    uint32_t pct;
    int ok = 1;

    *v = 0.0f;
    for (pct = 5U; (pct <= 95U) && (aborted() == 0); pct += 5U) {
        stim_t s = steady(2000.0f, (float)pct);
        float f;
        float d;

        s.duty_pct[1] = s.duty_pct[3] = s.duty_pct[5] = 100.0f - (float)pct;
        stimulus_set(&s);
        pwm_errors(20U, &f, &d);
        *v = (d > *v) ? d : *v;
        ok = ((f <= HIL_FreqTolerance_pct) && (d <= HIL_DutyTolerance_pct)) ? ok : 0;
    }
    return ok;
}

static uint32_t pins_low(uint32_t sub)
{
    return ((etimer_pin(2U * sub) | etimer_pin((2U * sub) + 1U)) == 0U) ? 1U : 0U;
}

static int test_pwm_fault(float *v)
{
    static const uint8_t pad[PWM_SUBS] =
        { PAD_FAULT_OUT0, PAD_FAULT_OUT1, PAD_FAULT_OUT2 };
    stim_t s = steady(10000.0f, 95.0f);
    uint32_t active = 0U;
    uint32_t limit = cal_u(FAULT_ResponseLimit_us, 1U, 900U);
    uint32_t i;
    int ok = 1;

    for (i = 0U; i < PWM_SUBS; i++) {
        active |= (FAULT_ActiveHigh[i] != 0U) ? (1UL << i) : 0U;
    }
    s.fault = 1U;
    stimulus_set(&s);
    for (i = 0U; i < PWM_SUBS; i++) {
        pad_write(pad[i], (active & (1UL << i)) ^ (1UL << i));
    }
    wait_ms(5U);
    flexpwm_fault_config(active, 7U, FAULT_Filter);
    wait_ms(10U);
    *v = 0.0f;
    for (i = 0U; (i < PWM_SUBS) && (aborted() == 0); i++) {
        uint32_t level = (active >> i) & 1U;
        uint32_t n = pwm_fault.count[i];
        uint32_t other = (i + 1U) % PWM_SUBS;
        uint32_t cap;
        uint32_t t0;
        uint32_t dt;
        uint32_t k;
        float us;

        ok = ((flexpwm_fault_pins() | flexpwm_fault_flags()) == 0U) ? ok : 0;
        /* Nothing in between, or its run time counts as response time. Less
         * than 1 ms, so that the 1 ms tasks miss no period. */
        taskENTER_CRITICAL();
        t0 = stm_now();
        pad_write(pad[i], level);
        do {
            k = pins_low(i);
            dt = stm_now() - t0;
            if (k != 0U) {          /* a low pulse is 5 us: still low after 8? */
                uint32_t t1 = stm_now();

                taskEXIT_CRITICAL();
                while (((stm_now() - t1) < (8U * STM_PER_US)) && (k != 0U)) {
                    k = pins_low(i);
                }
                taskENTER_CRITICAL();
            }
        } while ((k == 0U) && (dt < (limit * STM_PER_US)));
        taskEXIT_CRITICAL();
        us = (float)dt / (float)STM_PER_US;
        *v = (us > *v) ? us : *v;
        ok = ((k != 0U) && (us <= (float)limit)) ? ok : 0;
        wait_ms(5U);
        ok = (pwm_fault.count[i] == (n + 1U)) ? ok : 0;    /* one interrupt */
        PWM_FaultLatency_ns[i] = STM_NS(pwm_fault.stamp[i] - t0);

        pad_write(pad[i], level ^ 1U);      /* latched: the pin is not enough */
        wait_ms(5U);
        ok = (pins_low(i) != 0U) ? ok : 0;
        cap = etimer_stat[2U * other].captures;
        wait_ms(10U);
        ok = (pins_low(i) != 0U) ? ok : 0;
        ok = (etimer_stat[2U * other].captures != cap) ? ok : 0;

        flexpwm_fault_clear();
        wait_ms(5U);
        cap = etimer_stat[2U * i].captures;
        wait_ms(10U);
        ok = (etimer_stat[2U * i].captures != cap) ? ok : 0;
    }
    for (i = 0U; i < PWM_SUBS; i++) {
        pad_write(pad[i], 0U);
    }
    vTaskDelay(2);
    flexpwm_fault_config(7U, 7U, 0U);
    return ok;
}

static int test_etm_capture(float *v)
{
    stim_t s = steady(20000.0f, 50.0f);
    uint32_t n0[6];
    uint32_t o0[6];
    uint32_t i;
    uint32_t bad = 0U;
    int ok = 1;

    stimulus_set(&s);
    wait_ms(20U);
    for (i = 0U; i < 6U; i++) {
        n0[i] = etimer_stat[i].captures;
        o0[i] = etimer_stat[i].overruns;
    }
    wait_ms(200U);
    for (i = 0U; i < 6U; i++) {
        bad += etimer_stat[i].overruns - o0[i];
        ok = ((etimer_stat[i].captures - n0[i]) >= 50U) ? ok : 0;
    }
    *v = (float)bad;
    return ((bad == 0U) && (ok != 0)) ? 1 : 0;
}

/* Gate the outputs, not the counters: both edges of every pulse count */
static int test_etm_count(float *v)
{
    stim_t s = nominal();
    uint16_t n[6];
    uint32_t t0;
    uint32_t t1;
    uint32_t i;
    int ok = 1;

    stimulus_set(&s);
    wait_ms(20U);
    meas_hold_etimer = 1U;
    wait_ms(3U);
    taskENTER_CRITICAL();
    etimer_count_start();
    t0 = stm_now();
    taskEXIT_CRITICAL();
    wait_ms(1000U);
    taskENTER_CRITICAL();
    etimer_count_stop(n);
    t1 = stm_now();
    taskEXIT_CRITICAL();
    meas_hold_etimer = 0U;
    *v = 0.0f;
    for (i = 0U; i < 6U; i++) {
        float want = 2.0f * PWM_CommandedFrequency_Hz[i] * (float)(t1 - t0) /
                     (1.0e6f * (float)STM_PER_US);
        float d = absf((float)n[i] - want);

        ETIMER_EdgeCount[i] += n[i];
        *v = (d > *v) ? d : *v;
    }
    ok = (*v <= 2.0f) ? 1 : 0;      /* where the gate cuts a period */
    return ok;
}

static int test_etm_missing(float *v)
{
    stim_t s = nominal();
    uint32_t limit = cal_u(ETIMER_Timeout_ms, 5U, 10000U);
    uint32_t t = 0U;
    uint32_t i;
    uint32_t left;

    stimulus_set(&s);
    wait_ms(50U);
    for (i = 0U; i < 6U; i++) {
        if (ETIMER_Valid[i] == 0U) {
            return 0;
        }
    }
    s.lit = 0U;
    stimulus_set(&s);
    do {
        wait_ms(1U);
        t++;
        left = 0U;
        for (i = 0U; i < 6U; i++) {
            left += ETIMER_Valid[i];
        }
    } while ((left != 0U) && (t < (limit + 20U)) && (aborted() == 0));
    *v = (float)t;
    return ((left == 0U) && (t >= (limit - 4U)) && (t <= (limit + 5U))) ? 1 : 0;
}

/* ---- ADC and CTU ---- */

static float carrier(void)
{
    return cal_f(ADC_TestCarrier_Hz, 2000.0f, 20000.0f);
}

static uint32_t settle(void)
{
    return cal_u(HIL_SettleTime_ms, 10U, 5000U) + 32U;  /* and the average */
}

static int test_adc_rails(float *v)
{
    static const float duty[2] = { 0.0f, 100.0f };
    uint32_t k;
    uint32_t i;

    *v = 0.0f;
    for (k = 0U; k < 2U; k++) {
        stim_t s = steady(carrier(), duty[k]);

        stimulus_set(&s);
        wait_ms(settle());
        for (i = 0U; i < 3U; i++) {
            float e = absf(ADC_Average_V[i] - (duty[k] * 0.01f * ADC_Vio_V));

            *v = (e > *v) ? e : *v;
        }
    }
    return (*v <= HIL_AdcTolerance_V) ? 1 : 0;
}

static int adc_sweep(float *worst, float *apart)
{
    uint32_t pct;
    uint32_t i;
    uint32_t k;

    *worst = 0.0f;
    *apart = 0.0f;
    for (pct = 5U; (pct <= 95U) && (aborted() == 0); pct += 5U) {
        stim_t s = steady(carrier(), (float)pct);
        float sum[3] = { 0.0f, 0.0f, 0.0f };

        stimulus_set(&s);
        wait_ms(settle());
        for (k = 0U; k < 16U; k++) {
            wait_ms(1U);
            for (i = 0U; i < 3U; i++) {
                sum[i] += ADC0_Voltage_V[i] - ADC1_Voltage_V[i];
            }
        }
        for (i = 0U; i < 3U; i++) {
            float e = absf(ADC_Average_V[i] -
                           (PWM_CommandedDuty_pct[2U * i] * 0.01f * ADC_Vio_V));
            float a = absf(sum[i] / 16.0f);

            *worst = (e > *worst) ? e : *worst;
            *apart = (a > *apart) ? a : *apart;
        }
    }
    return 0;
}

static int test_adc_static(float *v)
{
    float apart;

    (void)adc_sweep(v, &apart);
    return (*v <= HIL_AdcTolerance_V) ? 1 : 0;
}

static int test_adc_match(float *v)
{
    float worst;

    (void)adc_sweep(&worst, v);
    return (*v <= HIL_AdcMatchTolerance_V) ? 1 : 0;
}

/* Time constant from the slope of a step between two settled levels */
static int test_adc_step(float *v)
{
    stim_t s = steady(carrier(), 10.0f);
    float want = cal_f(ADC_Tau_ms, 1.0f, 30.0f);
    float from[3];
    uint32_t i;
    uint32_t n;
    int ok = 1;

    stimulus_set(&s);
    wait_ms(settle() + 40U);
    for (i = 0U; i < 3U; i++) {
        from[i] = ADC_Average_V[i];
        s.duty_pct[2U * i] = 90.0f;
    }
    meas_trace_n = 0U;
    stimulus_set(&s);
    wait_ms(TRACE_N + settle() + 40U);
    ok = (meas_trace_n == TRACE_N) ? 1 : 0;
    *v = want;
    for (i = 0U; i < 3U; i++) {
        float to = ADC_Average_V[i];
        float a = from[i] + (0.2f * (to - from[i]));
        float b = from[i] + (0.8f * (to - from[i]));
        float ta = -1.0f;
        float tb = -1.0f;

        for (n = 1U; n < TRACE_N; n++) {
            float y0 = meas_trace[i][n - 1U];
            float y1 = meas_trace[i][n];

            if ((ta < 0.0f) && (y1 >= a) && (y1 > y0)) {
                ta = (float)n - ((y1 - a) / (y1 - y0));
            }
            if ((tb < 0.0f) && (y1 >= b) && (y1 > y0)) {
                tb = (float)n - ((y1 - b) / (y1 - y0));
            }
        }
        if ((ta < 0.0f) || (tb <= ta) || (to < (from[i] + 1.0f))) {
            ok = 0;
        } else {
            float tau = (tb - ta) / 1.3862944f;     /* ln(0.8 / 0.2) */

            *v = (absf(tau - want) > absf(*v - want)) ? tau : *v;
            ok = (absf(tau - want) <= (0.2f * want)) ? ok : 0;
        }
    }
    ADC_TauMeasured_ms = *v;
    return ok;
}

/* Amplitude and lag of a 5 Hz sine behind the RC filters */
static int test_adc_sine(float *v)
{
    stim_t s = steady(carrier(), 50.0f);
    float wt = 6.2831853f * 5.0f * (cal_f(ADC_Tau_ms, 1.0f, 30.0f) + 0.5f) * 0.001f;
    float gain2 = 1.0f / (1.0f + (wt * wt));
    iq_t r;
    uint32_t i;
    int ok = 1;

    s.sine_hz = 5.0f;
    stimulus_set(&s);
    wait_ms(400U);
    meas_iq_start(1000U);
    wait_ms(1010U);
    if (meas_iq_done(&r) == 0) {
        return 0;
    }
    *v = 0.0f;
    for (i = 0U; i < 3U; i++) {
        float a = r.i[i] / 500.0f;                  /* in phase */
        float b = -r.q[i] / 500.0f;                 /* lagging */
        float full = 0.4f * ADC_Vio_V;
        float g = ((a * a) + (b * b)) / (full * full * gain2);
        float t = (a > 0.0f) ? (b / a) : 10.0f;     /* tan of the lag */

        *v = (t > *v) ? t : *v;
        ok = ((g > 0.9f) && (g < 1.1f) && (absf(t - wt) < 0.09f)) ? ok : 0;
    }
    return ok;                                      /* 0.09: 5 degrees */
}

static int test_adc_time(float *v)
{
    uint32_t n0 = adc_result[0].chains;
    uint32_t n1 = adc_result[1].chains;
    uint32_t t0 = stim_ms;
    uint32_t ms;
    uint32_t a;
    uint32_t b;

    wait_ms(200U);
    taskENTER_CRITICAL();
    ms = stim_ms - t0;
    a = adc_result[0].chains - n0;
    b = adc_result[1].chains - n1;
    taskEXIT_CRITICAL();
    *v = (float)ADC_ConversionTime_ns[0] * 0.001f;  /* us for four channels */
    return ((a + 1U >= ms) && (a <= ms + 1U) && (b + 1U >= ms) && (b <= ms + 1U) &&
            (*v > 1.0f) && (*v < 200.0f)) ? 1 : 0;
}

static int test_ctu(float *v)
{
    stim_t s = nominal();
    uint32_t delay = cal_u(CTU_Delay_ns, 100U, 100000U) * 4U / 25U;
    float want;
    uint32_t t0;
    uint32_t dt;

    s.freq_hz[2] = 1000.0f;
    stimulus_set(&s);
    wait_ms(20U);
    adc_ctu_mode(1U);
    wait_ms(3U);                    /* the last software chain ends */
    ctu_start((uint16_t)delay);
    flexpwm_trigger(2U, 1U);
    t0 = stm_now();
    wait_ms(250U);
    flexpwm_trigger(2U, 0U);
    dt = stm_now() - t0;
    vTaskDelay(3);
    ctu_stop();
    adc_ctu_mode(0U);
    CTU_TriggerCount = ctu_stat.triggers;
    CTU_ResultCount = ctu_stat.results;
    CTU_ErrorCount = ctu_stat.errors + ctu_stat.wrong;
    want = (float)dt / (1000.0f * (float)STM_PER_US);
    *v = (float)((int32_t)(CTU_TriggerCount - CTU_ResultCount));
    return ((CTU_TriggerCount == CTU_ResultCount) && (CTU_ErrorCount == 0U) &&
            (absf((float)CTU_TriggerCount - want) <= 2.0f)) ? 1 : 0;
}

/* ---- UART ---- */

/* One packet over the jumper of port 1. 0 right, 1 bad, 2 nothing came. */
static int uart_loop(pattern_t pattern, uint32_t len, uint32_t timeout_ms)
{
    uint8_t payload[PKT_PAYLOAD];
    uint8_t frame[PKT_MAX];
    packet_rx_t rx;
    uint32_t t0;
    uint32_t n;
    int ret = 2;

    pattern_fill(payload, len, pattern, &prbs);
    n = packet_build(frame, PKT_LOOP, payload, len);
    packet_reset(&rx);
    uart_flush(1U);
    t0 = stm_now();
    (void)uart_write(1U, frame, n);
    while ((ret == 2) && ((stm_now() - t0) < (timeout_ms * 1000U * STM_PER_US))) {
        int c = uart_getc(1U);

        if (c < 0) {
            vTaskDelay(1);
            continue;
        }
        switch (packet_feed(&rx, (uint8_t)c)) {
        case 1:
            ret = ((rx.buf[2] == PKT_LOOP) && (rx.buf[3] == len) &&
                   (memcmp(&rx.buf[4], payload, len) == 0)) ? 0 : 1;
            break;
        case -1:
            UART_CRCErrorCount[1]++;
            ret = 1;
            break;
        default:
            break;
        }
    }
    if (ret == 2) {
        UART_TimeoutCount++;
    } else {
        UART_PacketCount[1]++;
        UART_LoopbackLatency_us[1] = (stm_now() - t0) / STM_PER_US;
    }
    return ret;
}

static int test_uart_patterns(float *v)
{
    uint32_t rx0 = uart_stat[1].rx_irqs;
    uint32_t tx0 = uart_stat[1].tx_irqs;
    uint32_t bad = 0U;
    uint32_t i;

    (void)uart_config(1U, 115200U, 0U, 1U);
    for (i = 0U; (i < 50U) && (aborted() == 0); i++) {
        bad += (uart_loop((pattern_t)(i % (uint32_t)PATTERNS), 1U + ((i * 7U) % PKT_PAYLOAD),
                          cal_u(UART_Timeout_ms, 10U, 1000U)) != 0) ? 1U : 0U;
    }
    *v = (float)bad;
    return ((bad == 0U) && (uart_stat[1].rx_irqs != rx0) &&
            (uart_stat[1].tx_irqs != tx0)) ? 1 : 0;
}

static int test_uart_baud(float *v)
{
    static const uint32_t baud[] = { 9600U, 19200U, 38400U, 57600U, 115200U, 230400U };
    uint32_t bad = 0U;
    uint32_t i;
    uint32_t k;

    for (i = 0U; (i < (sizeof baud / sizeof baud[0])) && (aborted() == 0); i++) {
        for (k = 0U; k < 3U; k++) {             /* none, even, odd parity */
            (void)uart_config(1U, baud[i], k, 1U + (k & 1U));
            bad += (uart_loop(PAT_PRBS, 24U, 100U) != 0) ? 1U : 0U;
        }
    }
    *v = (float)bad;
    return (bad == 0U) ? 1 : 0;
}

static int test_uart_limits(float *v)
{
    uint8_t b[UART_RING];
    uint32_t lost = uart_stat[1].overflow;
    uint32_t t0;
    uint32_t n = 0U;
    int ok;

    (void)uart_config(1U, 115200U, 0U, 1U);
    memset(b, 0x55, sizeof b);
    (void)uart_write(1U, b, UART_RING);         /* fills the receive ring */
    wait_ms(40U);
    (void)uart_write(1U, b, 44U);               /* and nobody reads it */
    wait_ms(20U);
    lost = uart_stat[1].overflow - lost;
    while (uart_getc(1U) >= 0) {
        n++;
    }
    ok = ((lost == 44U) && (n == UART_RING)) ? 1 : 0;
    t0 = stm_now();                             /* receive timeout */
    while ((uart_getc(1U) < 0) && ((stm_now() - t0) < (20U * 1000U * STM_PER_US))) {
        vTaskDelay(1);
    }
    t0 = (stm_now() - t0) / STM_PER_US;
    *v = (float)lost;
    return ((ok != 0) && (t0 >= 20000U) && (t0 < 22000U)) ? 1 : 0;
}

/* ---- SENT ---- */

static uint32_t sent_run(int bad_crc)
{
    uint32_t data[SENT_CHS];
    uint32_t i;

    for (i = 0U; i < SENT_CHS; i++) {
        data[i] = SENT_Data[i] & 0x00FFFFFFUL;
    }
    sent_start(cal_u(SENT_Tick_us, 20U, 90U), data, bad_crc);
    for (i = 0U; (i < 150U) && (aborted() == 0); i++) {
        wait_ms(3U);
        sent_poll();
    }
    sent_stop();
    for (i = 0U; i < SENT_CHS; i++) {
        SENT_ValidFrameCount[i] += sent_stat[i].valid;
        SENT_CRCErrorCount[i] += sent_stat[i].crc_errors;
        SENT_LastData[i] = sent_stat[i].data;
    }
    return 0U;
}

static int test_sent_frames(float *v)
{
    uint32_t i;
    int ok = 1;

    (void)sent_run(0);
    *v = 1.0e6f;
    for (i = 0U; i < SENT_CHS; i++) {
        float n = (float)sent_stat[i].valid;

        *v = (n < *v) ? n : *v;
        /* the first frame trains the receiver, the last may be cut */
        ok = ((sent_stat[i].sent > 5U) &&
              ((sent_stat[i].valid + 3U) >= sent_stat[i].sent) &&
              (sent_stat[i].crc_errors == 0U) &&
              (sent_stat[i].data == (SENT_Data[i] & 0x00FFFFFFUL))) ? ok : 0;
    }
    return ok;
}

static int test_sent_bad_crc(float *v)
{
    uint32_t i;
    int ok = 1;

    (void)sent_run(1);
    *v = 1.0e6f;
    for (i = 0U; i < SENT_CHS; i++) {
        float n = (float)sent_stat[i].crc_errors;

        *v = (n < *v) ? n : *v;
        ok = ((sent_stat[i].sent > 5U) &&
              ((sent_stat[i].crc_errors + 3U) >= sent_stat[i].sent) &&
              (sent_stat[i].valid == 0U)) ? ok : 0;
    }
    return ok;
}

/* ---- timers and FreeRTOS ---- */

static int test_pit(float *v)
{
    uint32_t us = cal_u(PIT_TestPeriod_us, 100U, 10000U);
    uint32_t t0;
    float want;
    float n;

    pit_test_start(us);
    t0 = stm_now();
    wait_ms(300U);
    want = (float)(stm_now() - t0) / (float)(us * STM_PER_US);
    n = (float)pit_stat.count;
    PIT_MinPeriod_ns = STM_NS(pit_stat.min);
    PIT_MaxPeriod_ns = STM_NS(pit_stat.max);
    pit_test_start(0U);
    *v = (float)(PIT_MaxPeriod_ns - PIT_MinPeriod_ns) * 0.0005f;
    return ((absf(n - want) <= 1.5f) && (*v <= 50.0f)) ? 1 : 0;
}

static uint32_t overruns_at_start;

static int test_rtos_deadlines(float *v)
{
    wait_ms(1000U);
    *v = (float)(RTOS_OverrunCount - overruns_at_start);
    return (*v == 0.0f) ? 1 : 0;
}

static int test_rtos_stacks(float *v)
{
    uint32_t i;

    wait_ms(1000U);                 /* StatisticsTask has run again */
    *v = 100.0f;
    for (i = 0U; i < 12U; i++) {
        float f = (float)RTOS_StackFree_pct[i];

        *v = (f < *v) ? f : *v;
    }
    return (*v >= 20.0f) ? 1 : 0;
}

/* ---- the run ---- */

static int (*const tests[T_COUNT])(float *) = {
    test_gpio_state, test_gpio_edges, test_gpio_blink,
    test_pwm_freq, test_pwm_duty, test_pwm_freq_sweep, test_pwm_duty_sweep,
    test_pwm_fault, test_etm_capture, test_etm_count, test_etm_missing,
    test_adc_rails, test_adc_static, test_adc_match, test_adc_step,
    test_adc_sine, test_adc_time, test_ctu,
    test_uart_patterns, test_uart_baud, test_uart_limits,
    test_sent_frames, test_sent_bad_crc, test_pit,
    test_rtos_deadlines, test_rtos_stacks,
};

static void clear_results(void)
{
    uint32_t i;

    for (i = 0U; i < 32U; i++) {
        HIL_TestResult[i] = (uint8_t)RES_NOT_RUN;
        HIL_TestValue[i] = 0.0f;
    }
    HIL_TestPassedCount = 0U;
    HIL_TestFailedCount = 0U;
    HIL_TestStatusMask = 0U;
    HIL_TestDoneMask = 0U;
}

static void run(uint32_t select)
{
    uint32_t i;

    clear_results();
    stop = 0U;
    overruns_at_start = RTOS_OverrunCount;
    HIL_RunCount++;
    HIL_State = (uint8_t)ST_RUNNING;
    for (i = 0U; (i < (uint32_t)T_COUNT) && (aborted() == 0); i++) {
        float v = 0.0f;
        int ok;

        if ((select & (1UL << i)) == 0U) {
            HIL_TestResult[i] = (uint8_t)RES_SKIPPED;
            continue;
        }
        HIL_CurrentTest = (uint8_t)i;
        etimer_pulls(((i >= (uint32_t)T_ADC_RAILS) && (i <= (uint32_t)T_ADC_TIME)) ? 0U : 1U);
        ok = tests[i](&v);
        stimulus_set(NULL);
        if (aborted() != 0) {
            break;
        }
        HIL_TestValue[i] = v;
        HIL_TestResult[i] = (uint8_t)((ok != 0) ? RES_PASS : RES_FAIL);
        HIL_TestDoneMask |= 1UL << i;
        if (ok != 0) {
            HIL_TestPassedCount++;
        } else {
            HIL_TestFailedCount++;
            HIL_TestStatusMask |= 1UL << i;
        }
    }
    HIL_CurrentTest = 0xFFU;
    etimer_pulls(1U);
    meas_hold_etimer = 0U;
    (void)comms_uart_apply(1U);
    HIL_State = (uint8_t)((i < (uint32_t)T_COUNT) ? ST_DISARMED
                : ((HIL_TestFailedCount != 0U) ? ST_FAILED : ST_PASSED));
}

hil_ack_t hil_request(uint32_t cmd, uint32_t mask)
{
    hil_ack_t ack = ACK_OK;

    if ((cmd == (uint32_t)CMD_NONE) || (cmd > (uint32_t)CMD_COMM)) {
        ack = ACK_UNKNOWN;
    } else if (cmd == (uint32_t)CMD_STOP) {
        stop = 1U;
    } else if (HIL_State == (uint8_t)ST_RUNNING) {
        ack = ACK_BUSY;
    } else if ((cmd == (uint32_t)CMD_START) && (HIL_Armed == 0U)) {
        ack = ACK_NOT_ARMED;
    } else {
        pending_mask = mask;
        pending = cmd;
    }
    return ack;
}

static void do_clear(void)
{
    clear_results();
    flexpwm_fault_clear();
    stim_tripped = 0U;
    HIL_State = (uint8_t)((HIL_Armed != 0U) ? ST_ARMED : ST_DISARMED);
}

void hil_manager_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint32_t since = 0U;
    uint32_t was_armed = 0U;
    uint32_t sw = 0U;

    (void)arg;
    clear_results();
    HIL_CurrentTest = 0xFFU;
    for (;;) {
        uint32_t cmd;
        uint32_t now_sw = pad_read(PAD_SW1) | (pad_read(PAD_SW2) << 1);

        if (HIL_Command != 0U) {
            (void)hil_request(HIL_Command, 0U);
            HIL_Command = 0U;
        }
        if (((now_sw & ~sw) & 1U) != 0U) {
            (void)hil_request((uint32_t)CMD_START, 0U);
        }
        if (((now_sw & ~sw) & 2U) != 0U) {
            (void)hil_request((uint32_t)CMD_CLEAR, 0U);
        }
        sw = now_sw;
        if (HIL_Armed == 0U) {
            if (HIL_State != (uint8_t)ST_DISARMED) {
                HIL_State = (uint8_t)ST_DISARMED;
            }
            was_armed = 0U;
        } else if (was_armed == 0U) {
            was_armed = 1U;
            HIL_State = (uint8_t)ST_ARMED;
            if (HIL_AutoStart != 0U) {
                (void)hil_request((uint32_t)CMD_START, 0U);
            }
        } else {
            /* stays armed */
        }
        cmd = pending;
        pending = (uint32_t)CMD_NONE;
        if (cmd == (uint32_t)CMD_START) {
            run((pending_mask != 0U) ? pending_mask : HIL_TestSelect);
            wake = xTaskGetTickCount();
        } else if (cmd == (uint32_t)CMD_CLEAR) {
            do_clear();
        } else if (cmd == (uint32_t)CMD_COMM) {
            comms_apply();
        } else if ((UART_LoopEnable != 0U) && (HIL_Armed != 0U) &&
                   ((stim_ms - since) >= cal_u(UART_Period_ms, 20U, 60000U))) {
            since = stim_ms;
            (void)uart_loop((pattern_t)(UART_Pattern % (uint32_t)PATTERNS),
                            cal_u(UART_PacketSize, 1U, PKT_PAYLOAD),
                            cal_u(UART_Timeout_ms, 10U, 1000U));
            wake = xTaskGetTickCount();
        } else {
            /* nothing to do */
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10U));
    }
}
