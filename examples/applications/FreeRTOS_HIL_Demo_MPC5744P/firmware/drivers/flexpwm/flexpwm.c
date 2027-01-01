/*
 * flexpwm.c - six outputs of FlexPWM_0 submodules 0 to 2, independent A/B
 * or complementary, and the three fault inputs. MPC5744PRM chapter 40.
 * Implements: HIL-SRS-001, HIL-SRS-002, HIL-SRS-005
 */
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "flexpwm.h"

/* FAULT0, FAULT1 and FAULT3, in the order of the submodules they stop */
static const uint8_t fault_bit[PWM_SUBS] = { 0U, 1U, 3U };

#define CTRL1_FULL       0x0400U
#define CTRL2_INDEP      0x2000U
#define OCTRL_POLA       0x0400U
#define OCTRL_POLB       0x0200U

pwm_fault_t pwm_fault;

/* Output mask (A0 B0 A1 B1 A2 B2) to an A nibble and a B nibble */
static uint32_t ab_bits(uint32_t outs)
{
    uint32_t a = (outs & 1U) | ((outs >> 1) & 2U) | ((outs >> 2) & 4U);
    uint32_t b = ((outs >> 1) & 1U) | ((outs >> 2) & 2U) | ((outs >> 3) & 4U);

    return (a << 8) | (b << 4);
}

static uint32_t input_to_fault(uint32_t inputs)
{
    uint32_t i;
    uint32_t r = 0U;

    for (i = 0U; i < PWM_SUBS; i++) {
        if ((inputs & (1UL << i)) != 0U) {
            r |= 1UL << fault_bit[i];
        }
    }
    return r;
}

static uint32_t fault_to_input(uint32_t faults)
{
    uint32_t i;
    uint32_t r = 0U;

    for (i = 0U; i < PWM_SUBS; i++) {
        if ((faults & (1UL << fault_bit[i])) != 0U) {
            r |= 1UL << i;
        }
    }
    return r;
}

void flexpwm_init(void)
{
    uint32_t i;

    /* Fault inputs first: pulled down, so no jumper is no fault */
    pad_output(PAD_FAULT_OUT0, 0U);
    pad_output(PAD_FAULT_OUT1, 0U);
    pad_output(PAD_FAULT_OUT2, 0U);
    pad_input(PAD_FAULT_IN0, 1U);
    pad_route(IMCR_FAULT0, SSS_FAULT0);
    pad_input(PAD_FAULT_IN1, 1U);
    pad_route(IMCR_FAULT1, SSS_FAULT1);
    pad_input(PAD_FAULT_IN2, 1U);
    pad_route(IMCR_FAULT3, SSS_FAULT3);

    FlexPWM_0.OUTEN.R = 0U;
    FlexPWM_0.FFILT.R = 0x8000U;            /* stretch glitches, no filter */
    for (i = 0U; i < PWM_SUBS; i++) {
        uint32_t f = 1UL << fault_bit[i];

        FlexPWM_0.SUB[i].CTRL1.R = CTRL1_FULL;
        FlexPWM_0.SUB[i].CTRL2.R = CTRL2_INDEP;
        FlexPWM_0.SUB[i].OCTRL.R = 0U;      /* off level 0 on a fault */
        FlexPWM_0.SUB[i].INTEN.R = 0U;
        FlexPWM_0.SUB[i].DMAEN.R = 0U;
        FlexPWM_0.SUB[i].TCTRL.R = 0U;
        FlexPWM_0.SUB[i].DTCNT0.R = 0U;
        FlexPWM_0.SUB[i].DTCNT1.R = 0U;
        FlexPWM_0.SUB[i].INIT.R = 0U;
        FlexPWM_0.SUB[i].VAL0.R = 500U;
        FlexPWM_0.SUB[i].VAL1.R = 999U;
        FlexPWM_0.SUB[i].VAL2.R = PWM_NEVER;
        FlexPWM_0.SUB[i].VAL3.R = 0U;
        FlexPWM_0.SUB[i].VAL4.R = PWM_NEVER;
        FlexPWM_0.SUB[i].VAL5.R = 0U;
        FlexPWM_0.SUB[i].DISMAP.R = (uint16_t)(0xF000U | (f << 4) | f);
    }
    flexpwm_mask(0U);
    flexpwm_fault_config(7U, 7U, 0U);
    FlexPWM_0.MCTRL.B.LDOK = 7U;
    FlexPWM_0.MCTRL.B.RUN = 7U;

    pad_periph_out(PAD_PWM_A0, 1U);
    pad_periph_out(PAD_PWM_B0, 1U);
    pad_periph_out(PAD_PWM_A1, 1U);
    pad_periph_out(PAD_PWM_B1, 1U);
    pad_periph_out(PAD_PWM_A2, 1U);
    pad_periph_out(PAD_PWM_B2, 1U);
    irq_enable(667U, 6U);
}

int flexpwm_set(uint32_t sub, const pwm_sub_t *cfg, float *hz, float duty[2])
{
    volatile FlexPWM_SUB_tag *s = &FlexPWM_0.SUB[sub];
    pwm_base_t b = pwm_base(HZ_MOTC, cfg->freq_hz);
    pwm_edge_t ea = pwm_edge(b.period, cfg->duty_pct[0], cfg->phase_deg[0]);
    pwm_edge_t eb = pwm_edge(b.period, cfg->duty_pct[1], cfg->phase_deg[1]);
    uint32_t dead = cfg->deadtime_ns;

    if ((FlexPWM_0.MCTRL.B.LDOK & (1U << sub)) != 0U) {
        return 1;       /* the VALx may not change while LDOK is set */
    }
    if (dead > 12000U) {
        dead = 12000U;  /* DTCNT has 11 bits: 2047 counts of 6.25 ns */
    }
    dead = (dead * 4U) / 25U;
    s->DTCNT0.R = (uint16_t)dead;
    s->DTCNT1.R = (uint16_t)dead;
    s->CTRL2.R = (cfg->complementary != 0U) ? 0U : CTRL2_INDEP;
    s->OCTRL.R = (uint16_t)(((cfg->invert[0] != 0U) ? OCTRL_POLA : 0U) |
                            ((cfg->invert[1] != 0U) ? OCTRL_POLB : 0U));
    s->CTRL1.R = (uint16_t)(CTRL1_FULL | ((uint32_t)b.prsc << 4));
    s->INIT.R = 0U;
    s->VAL0.R = (uint16_t)(b.period / 2U);
    s->VAL1.R = (uint16_t)(b.period - 1U);
    s->VAL2.R = ea.on;
    s->VAL3.R = ea.off;
    s->VAL4.R = eb.on;
    s->VAL5.R = eb.off;
    FlexPWM_0.MCTRL.B.LDOK = (uint16_t)(1U << sub);

    *hz = pwm_base_hz(HZ_MOTC, b);
    duty[0] = pwm_edge_duty(b.period, ea);
    duty[1] = (cfg->complementary != 0U) ? (100.0f - duty[0])
                                         : pwm_edge_duty(b.period, eb);
    return 0;
}

void flexpwm_mask(uint32_t lit)
{
    /* UPDATE_MASK: at once, without waiting for a FORCE_OUT */
    FlexPWM_0.MASK.R = (uint16_t)(0xF000U | ab_bits(~lit & PWM_ALL));
}

void flexpwm_output(uint32_t enabled)
{
    FlexPWM_0.OUTEN.R = (uint16_t)ab_bits(enabled & PWM_ALL);
}

void flexpwm_trigger(uint32_t sub, uint32_t on)
{
    FlexPWM_0.SUB[sub].TCTRL.R = (on != 0U) ? 1U : 0U;  /* VAL0: OUT_TRIG0 */
}

void flexpwm_fault_config(uint32_t active_high, uint32_t enable, uint8_t filter)
{
    uint32_t level = input_to_fault(active_high);
    uint32_t on = input_to_fault(enable);
    uint32_t i;

    FlexPWM_0.FCTRL.R = 0U;
    FlexPWM_0.FFILT.R = (uint16_t)(0x8000U | filter);
    for (i = 0U; i < PWM_SUBS; i++) {
        uint32_t f = on & (1UL << fault_bit[i]);

        FlexPWM_0.SUB[i].DISMAP.R = (uint16_t)(0xF000U | (f << 4) | f);
    }
    /* Unused FAULT2 is active high too; nothing maps it. FSAFE: an output
     * comes back only with both the pin and the flag clear. */
    FlexPWM_0.FCTRL.R = (uint16_t)(((level | 4U) << 12) | (0xFU << 4));
    flexpwm_fault_clear();
    FlexPWM_0.FCTRL.R |= (uint16_t)on;      /* FIE */
}

uint32_t flexpwm_fault_pins(void)
{
    return fault_to_input(((uint32_t)FlexPWM_0.FSTS.R >> 8) & 0xFU);
}

uint32_t flexpwm_fault_flags(void)
{
    return fault_to_input((uint32_t)FlexPWM_0.FSTS.R & 0xFU);
}

void flexpwm_fault_clear(void)
{
    FlexPWM_0.FSTS.R = 0x00FFU;             /* FFULL set, flags w1c */
    FlexPWM_0.FCTRL.R |= (uint16_t)input_to_fault(7U);  /* FIE again */
}

void flexpwm_fault_isr(void)
{
    uint32_t now = stm_now();
    uint32_t in = fault_to_input((uint32_t)FlexPWM_0.FSTS.R &
                                 (uint32_t)FlexPWM_0.FCTRL.R & 0xFU);
    uint32_t i;

    /* The flag stays set, and keeps the outputs off, until
     * flexpwm_fault_clear(): only its interrupt is turned off here */
    FlexPWM_0.FCTRL.R &= (uint16_t)~input_to_fault(in);
    for (i = 0U; i < PWM_SUBS; i++) {
        if ((in & (1UL << i)) != 0U) {
            pwm_fault.stamp[i] = now;
            pwm_fault.count[i]++;
        }
    }
}
