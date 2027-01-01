/* flexpwm.h - six outputs of FlexPWM_0 submodules 0 to 2 */
#ifndef FLEXPWM_H
#define FLEXPWM_H

#include <stdint.h>
#include "pwm_math.h"

#define PWM_SUBS     3U
#define PWM_OUTS     6U     /* A0 B0 A1 B1 A2 B2: bit n is output n */
#define PWM_ALL      0x3FU

typedef struct {
    float freq_hz;
    float duty_pct[2];      /* A, B */
    float phase_deg[2];
    uint32_t deadtime_ns;   /* complementary mode only */
    uint8_t complementary;  /* B is the complement of A */
    uint8_t invert[2];
} pwm_sub_t;

typedef struct {
    volatile uint32_t count[PWM_SUBS];
    volatile uint32_t stamp[PWM_SUBS];  /* STM count at the handler */
} pwm_fault_t;

extern pwm_fault_t pwm_fault;

void flexpwm_init(void);
/* 0: taken, acts at the next PWM period; 1: the last change has not been
 * loaded yet, try again. What the registers make goes to *hz and duty[]. */
int flexpwm_set(uint32_t sub, const pwm_sub_t *cfg, float *hz, float duty[2]);
void flexpwm_mask(uint32_t lit);        /* other outputs at their off level */
void flexpwm_output(uint32_t enabled);  /* others are high impedance */
void flexpwm_trigger(uint32_t sub, uint32_t on);  /* mid-period to the CTU */
/* Fault inputs: active level, filter (0 off). Input n stops submodule n. */
void flexpwm_fault_config(uint32_t active_high, uint32_t enable, uint8_t filter);
uint32_t flexpwm_fault_pins(void);
uint32_t flexpwm_fault_flags(void);
void flexpwm_fault_clear(void);
void flexpwm_fault_isr(void);           /* vector 667 */

#endif
