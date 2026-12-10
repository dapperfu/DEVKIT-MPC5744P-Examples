/*
 * @file diagnostics.h
 * @brief Release, submit, and transmit-complete timing.
 *
 * The series math has no hardware dependencies. The running image keeps
 * one copy per message and per stamp, and a debugger can read
 * hbc_diag. Spec section 8. Verifies: HBC-T005, HBC-T014, HBC-T015.
 */
#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

#include <stdint.h>

#include "heartbeat_config.h"

/** @brief One stream of intervals. The ring holds the newest samples. */
typedef struct diag_series_s {
    uint32_t intervals;
    uint32_t min;
    uint32_t max;
    uint32_t sum_lo;
    uint32_t sum_hi;
    uint32_t sumsq_lo;
    uint32_t sumsq_hi;
    uint32_t last;
    uint8_t have_last;
    uint8_t ring_i;
    uint8_t ring_n;
    uint32_t ring[HBC_DIAG_SAMPLES];
} diag_series_t;

/** @brief Window statistics copied out for the debugger. */
typedef struct diag_window_s {
    uint32_t intervals;
    uint32_t min;
    uint32_t max;
    uint32_t mean;
    uint32_t m2;
    uint32_t p99;
} diag_window_t;

/** @brief Everything the running image records. Read this from a debugger. */
typedef struct hbc_diag_s {
    uint32_t stm_isrs;
    uint32_t wait_lo;
    uint32_t wait_hi;
    uint32_t run_lo;
    uint32_t idle_q16;
    uint32_t bus_off_events;
    uint32_t bus_off_skips;
    uint32_t adc_timeouts;
    uint32_t adc_cal_fail;
    uint32_t adc_span_fault;
    uint32_t overruns[HBC_SLOT_COUNT];
    uint32_t busy[HBC_SLOT_COUNT];
    uint32_t last_esr1;
    uint32_t last_ecr;
    diag_window_t release[HBC_SLOT_COUNT];
    diag_window_t submit[HBC_SLOT_COUNT];
    diag_window_t complete[HBC_SLOT_COUNT];
} hbc_diag_t;

extern volatile hbc_diag_t hbc_diag;

/**
 * @brief Clear one series.
 * @param series Series to clear.
 */
void diag_series_init(diag_series_t *series);

/**
 * @brief Record a timestamp. The interval is the gap since the previous one.
 * @param series Series to update.
 * @param stamp  Timestamp in the same units as the previous stamp.
 * @note The first stamp only starts the series. Min, max, and the second
 *       moment are updated from the later gaps.
 */
void diag_series_note(diag_series_t *series, uint32_t stamp);

/**
 * @brief Mean interval, truncated toward zero.
 * @param series Series.
 * @return The mean, or 0 when no interval has been recorded.
 */
uint32_t diag_series_mean(const diag_series_t *series);

/**
 * @brief Centered second moment, sum of (x - mean)^2, from the running sums.
 * @param series Series.
 * @return The moment when both sums fit in 32 bits, otherwise 0xFFFFFFFF.
 * @note This is Welford's m2 written as sumsq - mean * sum. The interrupt
 *       path only adds to the two sums.
 */
uint32_t diag_series_m2(const diag_series_t *series);

/**
 * @brief 99th percentile of the samples still in the ring.
 * @param series Series.
 * @return The percentile, or 0 when the ring is empty.
 * @note A ring of 128 cannot show a 99.9th percentile. The long-run max
 *       is the separate maximum.
 */
uint32_t diag_series_p99(const diag_series_t *series);

/** @brief Clear the image diagnostics and remember the start time. */
void diag_init(uint32_t now);

/** @brief Count one STM compare interrupt. */
void diag_timebase_isr(void);

/** @brief The idle task is about to wait. */
void diag_wait_enter(uint32_t now);

/** @brief The idle task returned from wait. */
void diag_wait_exit(uint32_t now);

/** @brief Heartbeat task took a release decision. */
void diag_release(uint8_t slot, uint32_t stamp);

/** @brief A mailbox accepted a frame. */
void diag_tx_submit(uint8_t slot, uint32_t stamp);

/** @brief A mailbox finished a transmission. Called from the CAN interrupt. */
void diag_tx_complete(uint8_t slot, uint32_t stamp);

/** @brief The mailbox was still busy, so the frame was not retried. */
void diag_tx_busy(uint8_t slot);

/** @brief The counter moved by more than one period. */
void diag_overrun(uint8_t slot, uint32_t missed);

/** @brief FlexCAN reported bus-off. */
void diag_bus_off_event(void);

/** @brief A submit was refused because the controller was bus-off. */
void diag_bus_off_skip(void);

/** @brief Latch ESR1 and ECR. Called from the CAN interrupt. */
void diag_can_error(uint32_t esr1, uint32_t ecr);

/** @brief The ADC completion interrupt did not arrive in time. */
void diag_adc_timeout(void);

/** @brief ADC calibration did not finish. */
void diag_adc_cal_fail(void);

/** @brief The pot span was zero, so the frequency stayed at 1 Hz. */
void diag_adc_span_fault(void);

/**
 * @brief Copy the latest window into hbc_diag.
 * @param now Current STM count, used for the idle fraction.
 * @note Not reentrant. The pot task is the only caller.
 */
void diag_summarize(uint32_t now);

#endif /* DIAGNOSTICS_H */
