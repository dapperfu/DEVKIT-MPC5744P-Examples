/*
 * @file diagnostics.c
 * @brief Timing series and the debugger-visible image record.
 *
 * Spec section 8. The 10 us release target is not a measured result.
 * candump timestamps are the bus measurement. These stamps are the
 * scheduler measurement. Verifies: HBC-T005, HBC-T014.
 */
#include "diagnostics.h"
#include "tickless_time.h"

volatile hbc_diag_t hbc_diag;

static diag_series_t diag_release_s[HBC_SLOT_COUNT];
static diag_series_t diag_submit_s[HBC_SLOT_COUNT];
static diag_series_t diag_complete_s[HBC_SLOT_COUNT];
static uint32_t diag_origin;
static uint32_t diag_wait_mark;
static uint8_t diag_in_wait;
static uint32_t diag_sort[HBC_DIAG_SAMPLES];

static void diag_add(uint32_t *hi, uint32_t *lo, uint32_t value)
{
    uint32_t sum;

    sum = *lo + value;
    if (sum < *lo) {
        *hi += 1U;
    }
    *lo = sum;
}

static void diag_add64(uint32_t *hi, uint32_t *lo, uint32_t ahi, uint32_t alo)
{
    uint32_t sum;

    sum = *lo + alo;
    if (sum < *lo) {
        *hi += 1U;
    }
    *lo = sum;
    *hi += ahi;
}

void diag_series_init(diag_series_t *series)
{
    uint32_t i;

    series->intervals = 0U;
    series->min = 0xFFFFFFFFUL;
    series->max = 0U;
    series->sum_lo = 0U;
    series->sum_hi = 0U;
    series->sumsq_lo = 0U;
    series->sumsq_hi = 0U;
    series->last = 0U;
    series->have_last = 0U;
    series->ring_i = 0U;
    series->ring_n = 0U;
    for (i = 0U; i < HBC_DIAG_SAMPLES; i++) {
        series->ring[i] = 0U;
    }
}

void diag_series_note(diag_series_t *series, uint32_t stamp)
{
    uint32_t delta;
    uint32_t sq_hi;
    uint32_t sq_lo;

    if (series->have_last != 0U) {
        delta = stamp - series->last;
        series->intervals += 1U;
        if (delta < series->min) {
            series->min = delta;
        }
        if (delta > series->max) {
            series->max = delta;
        }
        diag_add(&series->sum_hi, &series->sum_lo, delta);
        hbc_mul_u32(delta, delta, &sq_hi, &sq_lo);
        diag_add64(&series->sumsq_hi, &series->sumsq_lo, sq_hi, sq_lo);
        series->ring[series->ring_i] = delta;
        series->ring_i = (uint8_t)((series->ring_i + 1U) % HBC_DIAG_SAMPLES);
        if (series->ring_n < HBC_DIAG_SAMPLES) {
            series->ring_n = (uint8_t)(series->ring_n + 1U);
        }
    }
    series->last = stamp;
    series->have_last = 1U;
}

uint32_t diag_series_mean(const diag_series_t *series)
{
    uint32_t mean;

    mean = 0U;
    if (series->intervals != 0U) {
        mean = hbc_div64_low(series->sum_hi, series->sum_lo, series->intervals);
    }
    return mean;
}

uint32_t diag_series_m2(const diag_series_t *series)
{
    uint32_t n;
    uint32_t mean;
    uint32_t moment;

    n = series->intervals;
    moment = 0xFFFFFFFFUL;
    if ((n != 0U) && (series->sum_hi == 0U) && (series->sumsq_hi == 0U)) {
        mean = series->sum_lo / n;
        moment = series->sumsq_lo - (mean * series->sum_lo);
    }
    return moment;
}

uint32_t diag_series_p99(const diag_series_t *series)
{
    uint32_t n;
    uint32_t i;
    uint32_t j;
    uint32_t key;
    uint32_t rank;
    uint32_t value;

    n = series->ring_n;
    value = 0U;
    if (n != 0U) {
        for (i = 0U; i < n; i++) {
            diag_sort[i] = series->ring[i];
        }
        for (i = 1U; i < n; i++) {
            key = diag_sort[i];
            j = i;
            while ((j > 0U) && (diag_sort[j - 1U] > key)) {
                diag_sort[j] = diag_sort[j - 1U];
                j--;
            }
            diag_sort[j] = key;
        }
        rank = ((n * 99U) + 99U) / 100U;
        if (rank > 0U) {
            rank -= 1U;
        }
        if (rank >= n) {
            rank = n - 1U;
        }
        value = diag_sort[rank];
    }
    return value;
}

static int diag_slot_ok(uint8_t slot)
{
    return (slot < HBC_SLOT_COUNT) ? 1 : 0;
}

void diag_init(uint32_t now)
{
    uint8_t slot;

    for (slot = 0U; slot < HBC_SLOT_COUNT; slot++) {
        diag_series_init(&diag_release_s[slot]);
        diag_series_init(&diag_submit_s[slot]);
        diag_series_init(&diag_complete_s[slot]);
        hbc_diag.overruns[slot] = 0U;
        hbc_diag.busy[slot] = 0U;
    }
    hbc_diag.stm_isrs = 0U;
    hbc_diag.wait_lo = 0U;
    hbc_diag.wait_hi = 0U;
    hbc_diag.run_lo = 0U;
    hbc_diag.idle_q16 = 0U;
    hbc_diag.bus_off_events = 0U;
    hbc_diag.bus_off_skips = 0U;
    hbc_diag.adc_timeouts = 0U;
    hbc_diag.adc_cal_fail = 0U;
    hbc_diag.adc_span_fault = 0U;
    hbc_diag.last_esr1 = 0U;
    hbc_diag.last_ecr = 0U;
    diag_origin = now;
    diag_in_wait = 0U;
}

void diag_timebase_isr(void)
{
    hbc_diag.stm_isrs += 1U;
}

void diag_wait_enter(uint32_t now)
{
    diag_wait_mark = now;
    diag_in_wait = 1U;
}

void diag_wait_exit(uint32_t now)
{
    if (diag_in_wait != 0U) {
        diag_add((uint32_t *)&hbc_diag.wait_hi, (uint32_t *)&hbc_diag.wait_lo,
                 now - diag_wait_mark);
        diag_in_wait = 0U;
    }
}

void diag_release(uint8_t slot, uint32_t stamp)
{
    if (diag_slot_ok(slot) != 0) {
        diag_series_note(&diag_release_s[slot], stamp);
    }
}

void diag_tx_submit(uint8_t slot, uint32_t stamp)
{
    if (diag_slot_ok(slot) != 0) {
        diag_series_note(&diag_submit_s[slot], stamp);
    }
}

void diag_tx_complete(uint8_t slot, uint32_t stamp)
{
    if (diag_slot_ok(slot) != 0) {
        diag_series_note(&diag_complete_s[slot], stamp);
    }
}

void diag_tx_busy(uint8_t slot)
{
    if (diag_slot_ok(slot) != 0) {
        hbc_diag.busy[slot] += 1U;
    }
}

void diag_overrun(uint8_t slot, uint32_t missed)
{
    if (diag_slot_ok(slot) != 0) {
        hbc_diag.overruns[slot] += missed;
    }
}

void diag_bus_off_event(void)
{
    hbc_diag.bus_off_events += 1U;
}

void diag_bus_off_skip(void)
{
    hbc_diag.bus_off_skips += 1U;
}

void diag_can_error(uint32_t esr1, uint32_t ecr)
{
    hbc_diag.last_esr1 = esr1;
    hbc_diag.last_ecr = ecr;
}

void diag_adc_timeout(void)
{
    hbc_diag.adc_timeouts += 1U;
}

void diag_adc_cal_fail(void)
{
    hbc_diag.adc_cal_fail = 1U;
}

void diag_adc_span_fault(void)
{
    hbc_diag.adc_span_fault += 1U;
}

static void diag_window_store(diag_window_t *window, const diag_series_t *series)
{
    window->intervals = series->intervals;
    window->min = (series->intervals == 0U) ? 0U : series->min;
    window->max = series->max;
    window->mean = diag_series_mean(series);
    window->m2 = diag_series_m2(series);
    window->p99 = diag_series_p99(series);
}

void diag_summarize(uint32_t now)
{
    uint8_t slot;
    uint32_t elapsed;
    uint32_t idle;

    for (slot = 0U; slot < HBC_SLOT_COUNT; slot++) {
        diag_window_store((diag_window_t *)&hbc_diag.release[slot],
                          &diag_release_s[slot]);
        diag_window_store((diag_window_t *)&hbc_diag.submit[slot],
                          &diag_submit_s[slot]);
        diag_window_store((diag_window_t *)&hbc_diag.complete[slot],
                          &diag_complete_s[slot]);
    }
    elapsed = now - diag_origin;
    hbc_diag.run_lo = elapsed;
    idle = 0U;
    if ((elapsed != 0U) && (hbc_diag.wait_hi == 0U)) {
        idle = (hbc_diag.wait_lo / elapsed) * HBC_FREQ_Q16_ONE;
        idle += ((hbc_diag.wait_lo % elapsed) * HBC_FREQ_Q16_ONE) / elapsed;
    }
    hbc_diag.idle_q16 = idle;
}
