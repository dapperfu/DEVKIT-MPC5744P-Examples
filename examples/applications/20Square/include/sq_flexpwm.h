/*
 * sq_flexpwm.h - ten autonomous FlexPWM square waves.
 * Implements: SQ-PWM-001 .. SQ-PWM-005
 */
#ifndef SQ_FLEXPWM_H
#define SQ_FLEXPWM_H

#include <stdint.h>

/* Configure pads, six submodules, LDOK, then start FlexPWM_0 and
 * FlexPWM_1. After return, software must not touch FlexPWM registers. */
void sq_flexpwm_init(void);

/* Non-zero when both instances have RUN bits set for their submodules. */
uint32_t sq_flexpwm_running(void);

#endif /* SQ_FLEXPWM_H */
