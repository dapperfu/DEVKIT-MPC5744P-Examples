/*
 * board_config.h - pins, clocks and CAN identifiers of the HIL demo on the
 * DEVKIT-MPC5744P Rev E/E1. pinmux.csv and harness.csv say the same for
 * people; tests/unit/test_hardware.py checks that they agree.
 *
 * Pin functions: MPC5744PRM Rev. 6 Table 4-7. Headers: SCH-29333 Rev. E1.
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* Clocks after system160mhz() and clocks_init() */
#define HZ_MOTC        160000000UL   /* FlexPWM, eTimer, CTU: PLL0 / 1 */
#define HZ_PBRIDGE      40000000UL   /* PIT, STM */
#define HZ_LIN          80000000UL   /* LINFlexD: HALFSYS_CLK */
#define HZ_SENT         80000000UL   /* SRX protocol clock: PLL0 / 2 */
#define HZ_CAN_OSC      40000000UL   /* FlexCAN: crystal */

/* Six FlexPWM_0 outputs, MSCR SSS 1, on the odd row of J1. All six are
 * behind NTB0104 level translators: never load them with an LED. */
#define PAD_PWM_A0      58U   /* PD10 J1-05 */
#define PAD_PWM_B0      59U   /* PD11 J1-07 */
#define PAD_PWM_A1      80U   /* PF0  J1-09 */
#define PAD_PWM_B1      62U   /* PD14 J1-11 */
#define PAD_PWM_A2      99U   /* PG3  J1-13 */
#define PAD_PWM_B2     100U   /* PG4  J1-15 */

/* Six eTimer_0 capture inputs: pad, IMCR index, IMCR SSS */
#define PAD_ETC0         0U   /* PA0  J5-01 */
#define IMCR_ETC0       59U
#define SSS_ETC0         2U
#define PAD_ETC1         1U   /* PA1  J5-03 */
#define IMCR_ETC1       60U
#define SSS_ETC1         2U
#define PAD_ETC2         2U   /* PA2  J5-05, boot pin ABS0 */
#define IMCR_ETC2       61U
#define SSS_ETC2         2U
#define PAD_ETC3         3U   /* PA3  J1-02, boot pin ABS2 */
#define IMCR_ETC3       62U
#define SSS_ETC3         2U
#define PAD_ETC4         4U   /* PA4  J1-04, boot pin FAB */
#define IMCR_ETC4       63U
#define SSS_ETC4         3U
#define PAD_ETC5        77U   /* PE13 J3-08 */
#define IMCR_ETC5       64U
#define SSS_ETC5         4U

/* Three GPIO loopbacks with external interrupts */
#define PAD_GPIO_OUT0    5U   /* PA5  J1-06 */
#define PAD_GPIO_OUT1    6U   /* PA6  J1-08 */
#define PAD_GPIO_OUT2    7U   /* PA7  J1-10 */
#define PAD_GPIO_IN0    22U   /* PB6  J1-16 */
#define IMCR_GPIO_IN0  191U
#define REQ_GPIO_IN0    18U
#define PAD_GPIO_IN1    78U   /* PE14 J3-10 */
#define IMCR_GPIO_IN1  199U
#define REQ_GPIO_IN1    26U
#define PAD_GPIO_IN2    12U   /* PA12 J6-19 */
#define IMCR_GPIO_IN2  184U
#define REQ_GPIO_IN2    11U

/* Strap that arms the stimuli: input with pull-up, grounded by a jumper.
 * Never an output. */
#define PAD_HIL_ENABLE   8U   /* PA8  J1-12 */
/* Ground sense: input only, needs an external 10 kohm pull-up */
#define PAD_GND_SENSE   71U   /* PE7  J1-14, ADC0_AN6 */
#define ADC0_CH_GND      6U

/* Shared ADC_0/ADC_1 inputs from the RC filters of PWM A0, A1, A2 */
#define PAD_ADC_A       25U   /* PB9  J4-05, AN11 */
#define PAD_ADC_B       26U   /* PB10 J4-07, AN12 */
#define PAD_ADC_C       27U   /* PB11 J4-09, AN13 */
#define ADC_CH_FIRST    11U
#define PAD_POT         76U   /* PE12 RV1, ADC1_AN6 */
#define ADC1_CH_POT      6U

/* FlexPWM_0 fault loopbacks. FAULT3 is on PD8: its other pin, PC5, is the
 * SPI clock of the PowerSBC on this board. */
#define PAD_FAULT_OUT0  87U   /* PF7  J6-04 */
#define PAD_FAULT_OUT1  91U   /* PF11 J6-20 */
#define PAD_FAULT_OUT2  90U   /* PF10 J6-18 */
#define PAD_FAULT_IN0    9U   /* PA9  J6-17, FAULT0 */
#define IMCR_FAULT0     83U
#define SSS_FAULT0       1U
#define PAD_FAULT_IN1   54U   /* PD6  J5-04, FAULT1 */
#define IMCR_FAULT1     84U
#define SSS_FAULT1       2U
#define PAD_FAULT_IN2   56U   /* PD8  J5-08, FAULT3 */
#define IMCR_FAULT3     86U
#define SSS_FAULT3       2U

/* Synthesized SENT */
#define PAD_SENT_OUT0   84U   /* PF4  J6-01 */
#define PAD_SENT_OUT1   85U   /* PF5  J6-02 */
#define PAD_SENT_OUT2   86U   /* PF6  J6-03 */
#define PAD_SENT_IN0    53U   /* PD5  J5-02, SENT0 RX0 */
#define IMCR_SENT_IN0  205U
#define SSS_SENT_IN0     1U
#define PAD_SENT_IN1   106U   /* PG10 J5-19, SENT0 RX1 */
#define IMCR_SENT_IN1  206U
#define SSS_SENT_IN1     4U
#define PAD_SENT_IN2    55U   /* PD7  J5-06, SENT1 RX0 */
#define IMCR_SENT_IN2  213U
#define SSS_SENT_IN2     1U

/* CAN */
#define PAD_CAN0_TX     16U   /* PB0, FS6500 transceiver, P111 */
#define PAD_CAN0_RX     17U   /* PB1 */
#define IMCR_CAN0_RX    32U
#define SSS_CAN0_RX      2U
#define PAD_CAN1_TX     14U   /* PA14 J5-15 */
#define PAD_CAN1_RX     15U   /* PA15 J5-13 */
#define IMCR_CAN1_RX    33U
#define SSS_CAN1_RX      1U

/* UART */
#define PAD_LIN0_TX     18U   /* PB2, OpenSDA */
#define PAD_LIN0_RX     19U   /* PB3 */
#define IMCR_LIN0_RX   165U
#define SSS_LIN0_RX      1U
#define PAD_LIN1_TX     94U   /* PF14 J3-14 */
#define PAD_LIN1_RX     95U   /* PF15 J3-16 */
#define IMCR_LIN1_RX   166U
#define SSS_LIN1_RX      3U

/* On-board LED D7 (active low) and switches (active high) */
#define PAD_LED_RED     43U   /* PC11 */
#define PAD_LED_GREEN   44U   /* PC12 */
#define PAD_LED_BLUE    45U   /* PC13 */
#define PAD_SW1         92U   /* PF12: start the tests */
#define PAD_SW2         93U   /* PF13: stop and clear the results */

/* CAN identifiers, 11 bit. DLC 8, the heartbeat 1. */
#define ID_WAVE_SINE    0x03AU
#define ID_WAVE_SQUARE  0x03BU
#define ID_WAVE_SAW     0x03CU
#define ID_HEARTBEAT    0x100U
#define ID_STATUS       0x101U
#define ID_GPIO         0x110U
#define ID_PWM0         0x120U   /* 0x120..0x125: one per PWM output */
#define ID_ADC0         0x130U
#define ID_ADC1         0x131U
#define ID_POT          0x132U
#define ID_UART         0x140U
#define ID_RTOS         0x150U
#define ID_ERRORS       0x160U
#define ID_TEST_REQ     0x200U
#define ID_TEST_RES     0x201U
#define ID_GATE_REQ     0x210U
#define ID_GATE_RES     0x211U
#define ID_HIL_CMD      0x300U
#define ID_HIL_ACK      0x301U
#define ID_XCP_CRO      0x7E0U
#define ID_XCP_DTO      0x7E1U

#endif
