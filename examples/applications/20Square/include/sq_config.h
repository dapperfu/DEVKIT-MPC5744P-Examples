/*
 * sq_config.h - every constant of the 20Square timing benchmark.
 *
 * Host-compilable: no FreeRTOS or MCU header. Implements: SQ-SYS-001
 */
#ifndef SQ_CONFIG_H
#define SQ_CONFIG_H

#include <stdint.h>

/* ------------------------------------------------------------------------
 * Clocks. Implements: SQ-CLK-001, SQ-CLK-002
 * ---------------------------------------------------------------------- */
#define SQ_SYS_CLOCK_HZ          160000000UL
#define SQ_PBRIDGE_CLOCK_HZ      40000000UL   /* system / 4 */
#define SQ_MOTC_CLOCK_HZ         160000000UL  /* PLL0 PHI, AC0_DC0 DIV=0 */
#define SQ_PIT_CLOCK_HZ          SQ_PBRIDGE_CLOCK_HZ
#define SQ_STM_CLOCK_HZ          SQ_PBRIDGE_CLOCK_HZ

/* ------------------------------------------------------------------------
 * FlexPWM pad indices (SIUL2 MSCR / GPDO number = port letter math).
 * Implements: SQ-PWM-001
 * ---------------------------------------------------------------------- */
#define SQ_PWM01_PAD             58U   /* PD10, FlexPWM_0 A0, SSS 1 */
#define SQ_PWM02_PAD             59U   /* PD11, FlexPWM_0 B0, SSS 1 */
#define SQ_PWM03_PAD             80U   /* PF0,  FlexPWM_0 A1, SSS 1 */
#define SQ_PWM04_PAD             62U   /* PD14, FlexPWM_0 B1, SSS 1 */
#define SQ_PWM05_PAD             99U   /* PG3,  FlexPWM_0 A2, SSS 1 */
#define SQ_PWM06_PAD             100U  /* PG4,  FlexPWM_0 B2, SSS 1 */
#define SQ_PWM07_PAD             102U  /* PG6,  FlexPWM_0 A3, SSS 1 */
#define SQ_PWM08_PAD             9U    /* PA9,  FlexPWM_0 B3, SSS 3 */
#define SQ_PWM09_PAD             46U   /* PC14, FlexPWM_1 B0, SSS 4 */
#define SQ_PWM10_PAD             78U   /* PE14, FlexPWM_1 B2, SSS 4 */

#define SQ_PWM01_SSS             1U
#define SQ_PWM02_SSS             1U
#define SQ_PWM03_SSS             1U
#define SQ_PWM04_SSS             1U
#define SQ_PWM05_SSS             1U
#define SQ_PWM06_SSS             1U
#define SQ_PWM07_SSS             1U
#define SQ_PWM08_SSS             3U
#define SQ_PWM09_SSS             4U
#define SQ_PWM10_SSS             4U

/* Period counts at MOTC_CLK with prescaler 1. Implements: SQ-PWM-002 */
#define SQ_PWM_COUNTS_4MHZ       40U
#define SQ_PWM_COUNTS_2MHZ       80U
#define SQ_PWM_COUNTS_1MHZ       160U
#define SQ_PWM_COUNTS_500KHZ     320U
#define SQ_PWM_COUNTS_250KHZ     640U
#define SQ_PWM_COUNTS_125KHZ     1280U

/* ------------------------------------------------------------------------
 * GPIO pads. Bit 0 of the 10-bit counter is GPIO10. Implements: SQ-GPIO-001
 * ---------------------------------------------------------------------- */
#define SQ_GPIO01_PAD            84U   /* PF4, bit 9, 1 Hz */
#define SQ_GPIO02_PAD            85U   /* PF5, bit 8, 2 Hz */
#define SQ_GPIO03_PAD            86U   /* PF6, bit 7, 4 Hz */
#define SQ_GPIO04_PAD            87U   /* PF7, bit 6, 8 Hz */
#define SQ_GPIO05_PAD            0U    /* PA0, bit 5, 16 Hz */
#define SQ_GPIO06_PAD            1U    /* PA1, bit 4, 32 Hz */
#define SQ_GPIO07_PAD            83U   /* PF3, bit 3, 64 Hz */
#define SQ_GPIO08_PAD            22U   /* PB6, bit 2, 128 Hz */
#define SQ_GPIO09_PAD            8U    /* PA8, bit 1, 256 Hz */
#define SQ_GPIO10_PAD            77U   /* PE13, bit 0, 512 Hz */

#define SQ_ISR_PROBE_PAD         88U   /* PF8, J6-05: GPIO-ISR duration */

#define SQ_GPIO_COUNT            10U
#define SQ_GPIO_COUNTER_MASK     0x03FFU

/* ------------------------------------------------------------------------
 * On-board RGB LED D7 (active low): the board smoke test, not one of the
 * twenty waves. Red beats at 1 Hz, blue's brightness follows the
 * potentiometer RV1, green stays dark.
 * Implements: SQ-LED-001, SQ-LED-003, SQ-LED-004
 * ---------------------------------------------------------------------- */
#define SQ_LED_RED_PAD           43U   /* PC11 */
#define SQ_LED_GREEN_PAD         44U   /* PC12 */
#define SQ_LED_BLUE_PAD          45U   /* PC13 */
#define SQ_LED_ON                0U
#define SQ_LED_OFF               1U

#define SQ_HEART_PULSE_MS        70U   /* each of the two pulses of a beat */
#define SQ_HEART_RED_PERIOD_MS   1000U /* 1 Hz */
#define SQ_HEART_RATE_HZ         1000U /* the task or poll behind it */

/* Potentiometer RV1: ADC_1 channel 6 on PE12 (SCH-29333 Rev. E1 sheet 9) */
#define SQ_POT_PAD               76U   /* PE12: port E (4) * 16 + 12 */
#define SQ_POT_ADC_CHANNEL       6U    /* ADC1_AN6 */
#define SQ_POT_MAX               4095U /* 12-bit result */
#define SQ_POT_PERIOD_MS         10U   /* blue PWM: 100 Hz, 0..10 ms lit */

/* ------------------------------------------------------------------------
 * GPIO execution modes. Implements: SQ-MODE-001
 * ---------------------------------------------------------------------- */
#define SQ_MODE_A_BAREMETAL      0U
#define SQ_MODE_B_PIT            1U
#define SQ_MODE_C_FREERTOS_ONE   2U
#define SQ_MODE_D_FREERTOS_TEN   3U
#define SQ_MODE_E_PARALLEL       4U

#define SQ_PRIO_EQUAL            0U
#define SQ_PRIO_DISTINCT         1U

/* ------------------------------------------------------------------------
 * PIT / FreeRTOS. Implements: SQ-PIT-001, SQ-RTOS-001
 * ---------------------------------------------------------------------- */
#define SQ_PIT_GPIO_CHANNEL      1U    /* channel 0 is the FreeRTOS tick */
#define SQ_PIT_CONTENTION_CH     2U
#define SQ_PIT_HEART_CHANNEL     3U    /* mode A: polled 1 kHz, no interrupt */
#define SQ_STAGE0_IRQ_HZ         1024U
#define SQ_STAGE_MAX             11U

#define SQ_TASK_STACK_WORDS      192U
#define SQ_IDLE_STACK_WORDS      128U
#define SQ_GPIO_TASK_PRIORITY    4U
#define SQ_LOAD_TASK_PRIORITY    2U
/* Above the load tasks, so the beat keeps going under BENCH-007 (100 %),
 * and not above the GPIO tasks it would otherwise delay */
#define SQ_HEART_TASK_PRIORITY   3U

/* ------------------------------------------------------------------------
 * Benchmark window. Implements: SQ-BENCH-001
 * ---------------------------------------------------------------------- */
#define SQ_SETTLE_S              5U
#define SQ_RUN_S                 60U
#define SQ_REPEATS               3U

#define SQ_BENCH_IDLE            1U
#define SQ_BENCH_CPU_10          2U
#define SQ_BENCH_CPU_25          3U
#define SQ_BENCH_CPU_50          4U
#define SQ_BENCH_CPU_75          5U
#define SQ_BENCH_CPU_90          6U
#define SQ_BENCH_CPU_100         7U
#define SQ_BENCH_IRQ_HI          8U
#define SQ_BENCH_IRQ_LO          9U
#define SQ_BENCH_FLASH           10U
#define SQ_BENCH_SRAM            11U
#define SQ_BENCH_FLOAT           12U
#define SQ_BENCH_CAN             13U
#define SQ_BENCH_DMA             14U
#define SQ_BENCH_COMBO           15U

/* ------------------------------------------------------------------------
 * Runtime control block in SRAM. Power-on defaults: mode A, stage 0, idle.
 * Implements: SQ-CTL-001
 * ---------------------------------------------------------------------- */
#define SQ_CTL_MAGIC             0x32535120UL  /* ' SQ2' little-endian tag */
#define SQ_CTL_VERSION           1U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t mode;           /* SQ_MODE_* */
    uint32_t stage;          /* 0 .. SQ_STAGE_MAX */
    uint32_t bench;          /* SQ_BENCH_* */
    uint32_t prio_scheme;    /* SQ_PRIO_EQUAL or SQ_PRIO_DISTINCT */
    uint32_t settle_s;
    uint32_t run_s;
    uint32_t start;          /* 0 idle, 1 run when armed */
} sq_control_t;

typedef struct {
    uint32_t irq_count;
    uint32_t gpio_writes;
    uint32_t deadline_misses;
    uint32_t missed_notifications;
    uint32_t counter;
    uint32_t requested_irq_hz;
    uint32_t actual_irq_hz;
    uint32_t pit_ldval;
    uint32_t measured_cpu_pct;
    uint32_t requested_cpu_pct;
    uint32_t latency_min;
    uint32_t latency_max;
    uint32_t exec_min;
    uint32_t exec_max;
    uint32_t flexpwm0_run;
    uint32_t flexpwm1_run;
    uint32_t motc_hz;
    uint32_t pll0dv;
    uint32_t ac0_dc0;
} sq_stats_t;

#endif /* SQ_CONFIG_H */
