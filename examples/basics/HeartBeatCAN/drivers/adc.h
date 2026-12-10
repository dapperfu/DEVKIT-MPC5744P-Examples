/*
 * @file adc.h
 * @brief One-shot ADC_1 channel 6 on the potentiometer.
 *
 * Spec section 7.2. Verifies: HBC-T007, HBC-T016.
 */
#ifndef ADC_H
#define ADC_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

/**
 * @brief Calibrate ADC_1 and leave it powered up in one-shot mode.
 * @note A calibration that does not finish is recorded and the converter
 *       is still started. The pot span then uses the full 12-bit range.
 */
void adc_init(void);

/**
 * @brief Remember which task waits for the conversion.
 * @param task Pot task handle. The completion interrupt notifies it.
 */
void adc_bind_task(TaskHandle_t task);

/**
 * @brief Start one conversion of channel 6.
 * @note The previous end-of-chain flag is cleared first.
 */
void adc_start(void);

/**
 * @brief Last sample stored by the completion interrupt.
 * @return The 12-bit count.
 * @note The interrupt is the only writer. The pot task reads it after
 *       the notification, so the sample is stable.
 */
uint16_t adc_last_sample(void);

/** @brief ADC_1 end-of-conversion interrupt. */
void adc_eoc_isr(void);

#endif /* ADC_H */
