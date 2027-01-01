/*
 * measurements.c - eTimer, ADC and GPIO read back and compared with what the
 * stimulus commands, every 1 ms; raises the XCP DAQ events.
 * Implements: HIL-SRS-003, HIL-SRS-006, HIL-SRS-011, HIL-SRS-016
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "gpio.h"
#include "pit.h"
#include "etimer.h"
#include "adc.h"
#include "models.h"
#include "waveform.h"
#include "calibration.h"
#include "stimulus.h"
#include "measurements.h"
#include "xcp_port.h"

#define AVG_N 32U

volatile uint8_t meas_hold_etimer;
float meas_trace[3][TRACE_N];
volatile uint32_t meas_trace_n = TRACE_N;

static uint8_t range[ETIMER_CHS];
static uint32_t last_ok[ETIMER_CHS];
static float expected[3];
static iq_t iq;
static volatile uint32_t iq_want;
static float last_turns;

void measurements_init(void)
{
    memset(range, 0xFF, sizeof range);
}

void meas_iq_start(uint32_t samples)
{
    taskENTER_CRITICAL();
    memset(&iq, 0, sizeof iq);
    iq_want = samples;
    taskEXIT_CRITICAL();
}

int meas_iq_done(iq_t *out)
{
    if ((iq_want == 0U) || (iq.n < iq_want)) {
        return 0;
    }
    *out = iq;
    return 1;
}

static void etimer_part(void)
{
    static uint16_t filter;
    uint16_t f = (uint16_t)(((uint32_t)ETIMER_FilterCount << 8) | ETIMER_FilterPeriod);
    uint32_t ch;

    if (meas_hold_etimer != 0U) {
        memset(range, 0xFF, sizeof range);      /* set up again afterwards */
        return;
    }
    if (f != filter) {
        filter = f;
        etimer_filter(ETIMER_FilterPeriod, ETIMER_FilterCount);
    }
    for (ch = 0U; ch < ETIMER_CHS; ch++) {
        float hz = PWM_CommandedFrequency_Hz[ch];
        float duty = PWM_CommandedDuty_pct[ch];
        uint8_t p = capture_range(160000000UL, hz);
        uint32_t limit = cal_u(ETIMER_Timeout_ms, 5U, 10000U);
        capture_t c;

        if (p != range[ch]) {
            range[ch] = p;
            etimer_range(ch, p);
            last_ok[ch] = stim_ms;
        } else if (etimer_read(ch, &c) != 0) {
            last_ok[ch] = stim_ms;
            ETIMER_MeasuredFrequency_Hz[ch] = c.freq_hz;
            ETIMER_MeasuredDuty_pct[ch] = c.duty_pct;
            ETIMER_HighTime_ns[ch] = c.high_ns;
            ETIMER_LowTime_ns[ch] = c.low_ns;
            ETIMER_Latency_ns[ch] = etimer_stat[ch].latency_ns;
            ETIMER_EdgeCount[ch] += 4U;
            ETIMER_Valid[ch] = 1U;
            PWM_FrequencyError_Hz[ch] = c.freq_hz - hz;
            PWM_DutyError_pct[ch] = c.duty_pct - duty;
        } else if ((stim_ms - last_ok[ch]) >= limit) {
            last_ok[ch] = stim_ms;
            ETIMER_Valid[ch] = 0U;
            ETIMER_MeasuredFrequency_Hz[ch] = 0.0f;
            ETIMER_MeasuredDuty_pct[ch] = (etimer_pin(ch) != 0U) ? 100.0f : 0.0f;
            if ((duty > 0.0f) && (duty < 100.0f) &&
                ((stim_ms - stim_changed) >= limit)) {
                ETIMER_MissingCount[ch]++;
            }
        } else {
            /* still waiting */
        }
        ETIMER_OverrunCount[ch] = etimer_stat[ch].overruns;
    }
}

static float volts(uint32_t adc, uint32_t raw)
{
    return (((float)raw / ADC_FULL) * ADC_Vref_V[adc] * ADC_Gain[adc]) + ADC_Offset_V[adc];
}

static void adc_part(void)
{
    static float ring[3][AVG_N];
    static float sum[3], sum2[3], lo[3], hi[3];
    static uint32_t n;
    static uint32_t k;
    float tau = cal_f(ADC_Tau_ms, 0.1f, 1000.0f);
    uint32_t tracing = meas_trace_n;
    uint32_t i;

    for (i = 0U; i < 3U; i++) {
        float v0 = volts(0U, adc_result[0].raw[i]);
        float v1 = volts(1U, adc_result[1].raw[i]);
        float a = 0.0f;
        uint32_t j;

        ADC0_Raw[i] = adc_result[0].raw[i];
        ADC1_Raw[i] = adc_result[1].raw[i];
        ADC0_Voltage_V[i] = v0;
        ADC1_Voltage_V[i] = v1;
        /* These samples are from the last step: so is the expectation */
        ADC_ExpectedVoltage_V[i] = expected[i];
        ADC_VoltageError_V[i] = v0 - expected[i];
        expected[i] += (((PWM_CommandedDuty_pct[2U * i] * 0.01f) * ADC_Vio_V) -
                        expected[i]) / (tau + 1.0f);

        ring[i][k] = v0;
        for (j = 0U; j < AVG_N; j++) {
            a += ring[i][j];
        }
        ADC_Average_V[i] = a / (float)AVG_N;

        if (n == 0U) {
            sum[i] = 0.0f;
            sum2[i] = 0.0f;
            lo[i] = v0;
            hi[i] = v0;
        }
        /* about the middle of the range: keeps the squares accurate */
        sum[i] += v0 - 1.65f;
        sum2[i] += (v0 - 1.65f) * (v0 - 1.65f);
        lo[i] = (v0 < lo[i]) ? v0 : lo[i];
        hi[i] = (v0 > hi[i]) ? v0 : hi[i];
        if (n == 999U) {
            float m = sum[i] / 1000.0f;
            float var = (sum2[i] / 1000.0f) - (m * m);
            float r = 1.0f;

            if (!(var > 0.0f)) {
                r = 0.0f;
            } else {
                for (j = 0U; j < 16U; j++) {
                    r = 0.5f * (r + (var / r));
                }
            }
            ADC_StdDev_V[i] = r;
            ADC_Min_V[i] = lo[i];
            ADC_Max_V[i] = hi[i];
        }
        if (tracing < TRACE_N) {
            meas_trace[i][tracing] = v0;
        }
        if (iq.n < iq_want) {
            float t = last_turns;

            iq.i[i] += v0 * wave_sin(t);
            iq.q[i] += v0 * wave_sin(wave_phase(t, 90.0f));
        }
    }
    if (iq.n < iq_want) {
        iq.n++;
    }
    last_turns = stim_turns;
    if ((tracing < TRACE_N) && ((tracing != 0U) || (PWM_CommandedDuty_pct[0] > 50.0f))) {
        meas_trace_n = tracing + 1U;
    }
    k = (k + 1U) % AVG_N;
    n = (n + 1U) % 1000U;

    ADC_Potentiometer_V = volts(1U, adc_result[1].aux);
    HIL_GroundVoltage_V = volts(0U, adc_result[0].aux);
    ADC_ConversionTime_ns[0] = STM_NS(adc_result[0].time);
    ADC_ConversionTime_ns[1] = STM_NS(adc_result[1].time);
    adc_start();
}

static void gpio_part(void)
{
    static uint32_t same_since[GPIO_LOOPS];
    static uint32_t cmd_seen[GPIO_LOOPS];
    static uint32_t irq_seen[GPIO_LOOPS];
    static uint32_t base[GPIO_LOOPS];
    uint32_t mask = 0U;
    uint32_t i;

    for (i = 0U; i < GPIO_LOOPS; i++) {
        uint32_t cmd = stimulus_gpio_edges(i);
        uint32_t irq = gpio_edge[i].edges;
        uint32_t level = gpio_loop_read(i);

        mask |= level << i;
        GPIO_InterruptCount[i] += irq - irq_seen[i];
        irq_seen[i] = irq;
        GPIO_InterruptLatency_ns[i] = STM_NS(gpio_edge[i].latency);
        GPIO_EdgeTime_us[i] = gpio_edge[i].stamp / STM_PER_US;
        if (cmd != cmd_seen[i]) {
            cmd_seen[i] = cmd;
            same_since[i] = stim_ms;
        } else if ((stim_ms - same_since[i]) == cal_u(GPIO_Settle_ms, 1U, 1000U)) {
            int32_t d = (int32_t)(cmd - irq - base[i]);

            if (level != ((GPIO_CommandedMask >> i) & 1U)) {
                GPIO_Mismatches++;
            }
            if (d > 0) {
                GPIO_MissedEdges += (uint32_t)d;
            } else {
                GPIO_ExtraEdges += (uint32_t)-d;
            }
            base[i] = cmd - irq;
        } else {
            /* settling, or settled and checked */
        }
    }
    GPIO_MeasuredMask = mask;
}

void measurements_step(void)
{
    static float lpf;
    uint32_t e;

    etimer_part();
    adc_part();
    gpio_part();
    if (RTOS_FastEnable != 0U) {
        MODEL_Lpf_V = lpf_step(&lpf, ADC_Potentiometer_V, 0.001f,
                               cal_f(RTOS_LpfCutoff_Hz, 0.01f, 400.0f));
    }
    for (e = 0U; e < XCP_EVENTS; e++) {
        if ((stim_ms % xcp_event_ms[e]) == 0U) {
            xcp_event((uint16_t)e);
        }
    }
}
