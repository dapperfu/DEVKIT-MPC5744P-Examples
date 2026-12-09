/*
 * pit_math.c - PIT LDVAL quantisation (host-testable).
 * Verifies: SQ-PIT-002
 */
#include "sq_pit_math.h"

int sq_pit_quantize_hz(uint32_t clock_hz, uint32_t requested_hz,
                       uint32_t *ldval, uint32_t *actual_hz)
{
    uint32_t counts;

    if (requested_hz == 0U || ldval == 0 || actual_hz == 0 || clock_hz == 0U) {
        return -1;
    }
    counts = clock_hz / requested_hz;
    if (counts == 0U) {
        *ldval = 0U;
        *actual_hz = clock_hz;
        return -1;
    }
    *ldval = counts - 1U;
    *actual_hz = clock_hz / counts;
    return (*actual_hz == requested_hz) ? 0 : 1;
}

uint32_t sq_pit_stage_irq_hz_math(uint32_t stage0_hz, uint32_t stage,
                                  uint32_t stage_max)
{
    if (stage > stage_max) {
        stage = stage_max;
    }
    return stage0_hz << stage;
}
