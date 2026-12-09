/*
 * Host checks for the raised-cosine envelope and the pot map.
 * Verifies: HBC-T007, HBC-T008, HBC-T009.
 */
#include <stdio.h>

#include "led_breathing.h"

static int g_failures;

static void check(int condition, const char *name)
{
    if (condition == 0) {
        printf("fail %s\n", name);
        g_failures++;
    }
}

static void test_frequency(void)
{
    int fault;
    uint32_t frequency;

    fault = 1;
    frequency = led_frequency_q16_from_adc(0U, 0U, 4095U, &fault);
    check((fault == 0) && (frequency == HBC_FREQ_Q16_ONE), "1 Hz at zero");

    frequency = led_frequency_q16_from_adc(4095U, 0U, 4095U, &fault);
    check(frequency == (HBC_FREQ_Q16_ONE * 10U), "10 Hz at full scale");

    frequency = led_frequency_q16_from_adc(100U, 100U, 100U, &fault);
    check((fault == 1) && (frequency == HBC_FREQ_Q16_ONE), "zero span");

    frequency = led_frequency_q16_from_adc(5000U, 0U, 4095U, &fault);
    check((fault == 0) && (frequency == (HBC_FREQ_Q16_ONE * 10U)),
          "saturates high");
}

static void test_filter(void)
{
    uint16_t history[4];
    uint8_t count;
    uint8_t index;
    uint16_t average;

    count = 0U;
    index = 0U;
    average = led_filter_sample(history, &count, &index, 10U);
    check(average == 10U, "first sample");
    average = led_filter_sample(history, &count, &index, 20U);
    check(average == 15U, "two sample average");
    (void)led_filter_sample(history, &count, &index, 30U);
    average = led_filter_sample(history, &count, &index, 40U);
    check(average == 25U, "four sample average");
}

static void test_lut_and_phase(void)
{
    uint32_t phase;
    uint16_t duty;
    uint32_t held;

    duty = led_duty_from_phase(0U);
    check(duty == 0U, "phase 0 is dark");
    duty = led_duty_from_phase(0x80000000UL);
    check(duty == HBC_PWM_PERIOD, "half phase is the peak");
    duty = led_duty_from_phase(0xFF000000UL);
    check(duty == 0U, "end of the table is dark");

    phase = 0U;
    led_phase_advance(&phase, HBC_FREQ_Q16_ONE, HBC_STM_HZ / 2U);
    check(phase == 0x80000000UL, "1 Hz for half a second is half a cycle");
    led_phase_advance(&phase, HBC_FREQ_Q16_ONE, HBC_STM_HZ / 2U);
    check(phase == 0U, "1 Hz for one second is one cycle");

    phase = 0x1000U;
    held = phase;
    led_phase_advance(&phase, HBC_FREQ_Q16_ONE * 10U, HBC_STM_HZ / 10U);
    check(phase == held, "10 Hz for 0.1 second keeps the phase");

    phase = 0U;
    led_phase_advance(&phase, HBC_FREQ_Q16_ONE, HBC_STM_HZ / 2U);
    held = phase;
    led_phase_advance(&phase, HBC_FREQ_Q16_ONE * 10U, 0U);
    check(phase == held, "a frequency change does not clear the phase");
}

int main(void)
{
    test_frequency();
    test_filter();
    test_lut_and_phase();
    if (g_failures == 0) {
        printf("led ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
