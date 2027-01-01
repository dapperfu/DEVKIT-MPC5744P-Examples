/*
 * stimulus.c - arming, waveforms, the six PWM outputs and the GPIO loops.
 * Implements: HIL-SRS-001, HIL-SRS-008, HIL-SRS-010, HIL-SRS-019
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "flexpwm.h"
#include "waveform.h"
#include "calibration.h"
#include "stimulus.h"

#define STEP_HZ       1000.0f
#define ARM_STEPS     20U       /* strap low this long arms */

volatile uint32_t stim_ms;
volatile uint32_t stim_changed;
volatile float stim_turns;
volatile uint8_t stim_tripped;

static stim_t want;
static wave_osc_t osc_sine, osc_square, osc_saw, osc_test;
static wave_osc_t osc_led[PWM_OUTS], osc_gpio[GPIO_LOOPS];
static pwm_sub_t applied[PWM_SUBS];
static uint8_t valid[PWM_SUBS];
static float hw_hz[PWM_SUBS];
static float hw_duty[PWM_OUTS];
static uint32_t gpio_level[GPIO_LOOPS];
static volatile uint32_t gpio_edges[GPIO_LOOPS];

void stimulus_set(const stim_t *s)
{
    taskENTER_CRITICAL();
    if (s == NULL) {
        memset(&want, 0, sizeof want);
    } else {
        want = *s;
    }
    taskEXIT_CRITICAL();
}

void stimulus_gpio(uint32_t loop, uint32_t level)
{
    level = (level != 0U) ? 1U : 0U;
    taskENTER_CRITICAL();
    if (level != gpio_level[loop]) {
        gpio_level[loop] = level;
        gpio_edges[loop]++;
        gpio_loop_write(loop, level);
        if (level != 0U) {
            GPIO_CommandedMask |= 1UL << loop;
        } else {
            GPIO_CommandedMask &= ~(1UL << loop);
        }
    }
    taskEXIT_CRITICAL();
}

uint32_t stimulus_gpio_edges(uint32_t loop)
{
    return gpio_edges[loop];
}

/* The strap has a pull-up: an open or broken jumper disarms */
static void arming(void)
{
    static uint32_t low;
    static uint32_t seen;
    uint32_t now = stm_now();
    uint32_t grounded = (pad_read(PAD_HIL_ENABLE) == 0U) ? 1U : 0U;

    HIL_GroundSense = (pad_read(PAD_GND_SENSE) == 0U) ? 1U : 0U;
    HIL_HarnessPresent = (uint8_t)(grounded & HIL_GroundSense);
    if ((HIL_GroundSenseRequired != 0U) && (HIL_GroundSense == 0U)) {
        grounded = 0U;
    }
    if ((grounded != 0U) && (HIL_Enable != 0U) && (stim_tripped == 0U)) {
        if (low < ARM_STEPS) {
            low++;
        } else {
            HIL_Armed = 1U;
        }
        seen = now;
        return;
    }
    low = 0U;
    if (HIL_Armed != 0U) {
        uint32_t i;

        HIL_Armed = 0U;
        flexpwm_mask(0U);
        for (i = 0U; i < GPIO_LOOPS; i++) {
            stimulus_gpio(i, 0U);
        }
        /* From the last time the strap was seen in place */
        HIL_DisarmLatency_us = (stm_now() - seen) / STM_PER_US;
    }
}

static void waves(void)
{
    float p;
    float y;

    p = wave_advance(&osc_sine, cal_f(Wave_Sine_Frequency_Hz, 0.0f, 100.0f), STEP_HZ);
    y = wave_sin(wave_phase(p, Wave_Sine_Phase_deg));
    Wave_Sine_Value = (Wave_Sine_Enable == 0U) ? 0.0f
        : ((cal_f(Wave_Sine_Amplitude, -1.0e6f, 1.0e6f) * y) + Wave_Sine_Offset);

    p = wave_advance(&osc_square, cal_f(Wave_Square_Frequency_Hz, 0.0f, 100.0f), STEP_HZ);
    y = wave_square(wave_phase(p, Wave_Square_Phase_deg),
                    cal_f(Wave_Square_Duty_pct, 0.0f, 100.0f));
    Wave_Square_Value = (Wave_Square_Enable == 0U) ? 0.0f
        : ((cal_f(Wave_Square_Amplitude, -1.0e6f, 1.0e6f) * y) + Wave_Square_Offset);

    p = wave_advance(&osc_saw, cal_f(Wave_Saw_Frequency_Hz, 0.0f, 100.0f), STEP_HZ);
    y = wave_saw(wave_phase(p, Wave_Saw_Phase_deg), (int)Wave_Saw_Reverse);
    Wave_Saw_Value = (Wave_Saw_Enable == 0U) ? 0.0f
        : ((cal_f(Wave_Saw_Amplitude, -1.0e6f, 1.0e6f) * y) + Wave_Saw_Offset);
    Wave_Time_ms = (uint16_t)stim_ms;
}

static float source(uint32_t ch)
{
    switch (Blink6_WaveformSource[ch]) {
    case 1U:
        return wave_to_duty(Wave_Sine_Value);
    case 2U:
        return wave_to_duty(Wave_Square_Value);
    case 3U:
        return wave_to_duty(Wave_Saw_Value);
    default:
        return cal_f(Blink6_Duty_pct[ch], 0.0f, 100.0f);
    }
}

static void pwm(const stim_t *s)
{
    pwm_sub_t cfg[PWM_SUBS];
    uint32_t lit = 0U;
    uint32_t ch;
    uint32_t sub;
    uint32_t mode = ((Blink6_Enable != 0U) && (Blink6_Mode <= 3U)) ? Blink6_Mode : 0U;

    memset(cfg, 0, sizeof cfg);
    stim_turns = wave_advance(&osc_test, s->sine_hz, STEP_HZ);
    for (ch = 0U; ch < PWM_OUTS; ch++) {
        pwm_sub_t *c = &cfg[ch / 2U];
        float p = wave_advance(&osc_led[ch],
                               cal_f(Blink6_BlinkFrequency_Hz[ch], 0.0f, 100.0f), STEP_HZ);

        if (s->active != 0U) {
            c->freq_hz = s->freq_hz[ch / 2U];
            c->duty_pct[ch % 2U] = ((s->sine_hz > 0.0f) && ((ch % 2U) == 0U))
                                 ? wave_to_duty(wave_sin(stim_turns)) : s->duty_pct[ch];
            lit |= s->lit & (1UL << ch);
        } else {
            c->freq_hz = (float)cal_u(Blink6_Frequency_Hz[ch / 2U], 50U, 50000U);
            c->duty_pct[ch % 2U] = (mode == 3U) ? source(ch)
                                 : cal_f(Blink6_Duty_pct[ch], 0.0f, 100.0f);
            c->phase_deg[ch % 2U] = cal_f(Blink6_Phase_deg[ch], 0.0f, 359.9f);
            c->invert[ch % 2U] = (Blink6_Polarity[ch] != 0U) ? 1U : 0U;
            c->deadtime_ns = cal_u(Blink6_Deadtime_ns[ch / 2U], 0U, 12000U);
            c->complementary = (c->deadtime_ns != 0U) ? 1U : 0U;
            if ((Blink6_ChannelEnable[ch] != 0U) && (mode != 0U) &&
                ((mode != 2U) || (p < 0.5f))) {
                lit |= 1UL << ch;
            }
        }
    }
    if (HIL_Armed == 0U) {
        lit = 0U;
    }
    flexpwm_mask(lit);

    for (sub = 0U; sub < PWM_SUBS; sub++) {
        if ((valid[sub] == 0U) || (memcmp(&cfg[sub], &applied[sub], sizeof cfg[sub]) != 0)) {
            if (flexpwm_set(sub, &cfg[sub], &hw_hz[sub], &hw_duty[2U * sub]) == 0) {
                applied[sub] = cfg[sub];
                valid[sub] = 1U;
                stim_changed = stim_ms;
            }
        }
        for (ch = 2U * sub; ch < ((2U * sub) + 2U); ch++) {
            float d = ((lit & (1UL << ch)) != 0U) ? hw_duty[ch] : 0.0f;

            d = (applied[sub].invert[ch % 2U] != 0U) ? (100.0f - d) : d;
            if (((d > 0.0f) ? 1 : 0) != ((PWM_CommandedDuty_pct[ch] > 0.0f) ? 1 : 0)) {
                stim_changed = stim_ms;
            }
            PWM_CommandedFrequency_Hz[ch] = hw_hz[sub];
            PWM_CommandedDuty_pct[ch] = d;
        }
    }
}

void stimulus_step(void)
{
    stim_t s;
    uint32_t i;

    stim_ms++;
    taskENTER_CRITICAL();
    s = want;
    taskEXIT_CRITICAL();

    if ((s.fault == 0U) && (flexpwm_fault_flags() != 0U)) {
        stim_tripped = 1U;      /* the hardware has stopped the outputs */
    }
    arming();
    waves();
    pwm(&s);
    for (i = 0U; i < GPIO_LOOPS; i++) {
        uint32_t ms = cal_u(LED_Blink5_Period_ms[i], 20U, 60000U);
        float p = wave_advance(&osc_gpio[i], STEP_HZ / (float)ms, STEP_HZ);

        if ((HIL_Armed != 0U) && (s.gpio == 0U)) {
            stimulus_gpio(i, ((LED_Blink5_Enable != 0U) && (p < 0.5f))
                             ? ((GPIO_Polarity[i] != 0U) ? 0U : 1U)
                             : ((GPIO_Polarity[i] != 0U) ? 1U : 0U));
        }
    }
}
