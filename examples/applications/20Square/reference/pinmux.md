# 20Square Rev E pin mux

Validated against [DEVKIT-MPC5744P_RevE1_Headers.md](../../../reference/DEVKIT-MPC5744P_RevE1_Headers.md)
(SCH-29333 Rev E1) and the MPC5744P Data Sheet Rev 6.1 Table 8 pin muxing.

Pad control word for FlexPWM outputs follows the SGEN example pattern:
`MSCR = 0x02800000 | SSS` (OBE=1, SRC=3, SSS as below). GPIO outputs use
`SSS=0`, `OBE=1`.

## FlexPWM outputs (ten autonomous square waves)

| Signal | FlexPWM | Port | MSCR | SSS | Header | Path |
| --- | --- | --- | ---: | ---: | --- | --- |
| PWM01 | 0_A0 | PD10 | 58 | 1 | J1-05 | level translator |
| PWM02 | 0_B0 | PD11 | 59 | 1 | J1-07 | level translator |
| PWM03 | 0_A1 | PF0 | 80 | 1 | J1-09 | level translator |
| PWM04 | 0_B1 | PD14 | 62 | 1 | J1-11 | level translator |
| PWM05 | 0_A2 | PG3 | 99 | 1 | J1-13 | level translator |
| PWM06 | 0_B2 | PG4 | 100 | 1 | J1-15 | level translator |
| PWM07 | 0_A3 | PG6 | 102 | 1 | J4-14 | direct |
| PWM08 | 0_B3 | PA9 | 9 | 3 | J6-17 | direct |
| PWM09 | 1_B0 | PC14 | 46 | 4 | J2-04 | direct |
| PWM10 | 1_B2 | PE14 | 78 | 4 | J3-10 | direct |

PWM01–PWM06 pass through NTB0104 translators (about 4 kΩ). Connector-level
jitter for those six is reported separately from the four direct pads.

## GPIO outputs (ten CPU-driven square waves)

| Signal | Port | MSCR | Header | Stage-0 frequency |
| --- | --- | ---: | --- | --- |
| GPIO01 | PF4 | 84 | J6-01 | 1 Hz |
| GPIO02 | PF5 | 85 | J6-02 | 2 Hz |
| GPIO03 | PF6 | 86 | J6-03 | 4 Hz |
| GPIO04 | PF7 | 87 | J6-04 | 8 Hz |
| GPIO05 | PA0 | 0 | J5-01 | 16 Hz |
| GPIO06 | PA1 | 1 | J5-03 | 32 Hz |
| GPIO07 | PF3 | 83 | J5-09 | 64 Hz |
| GPIO08 | PB6 | 22 | J1-16 | 128 Hz |
| GPIO09 | PA8 | 8 | J1-12 | 256 Hz |
| GPIO10 | PE13 | 77 | J3-08 | 512 Hz |

All ten GPIO headers are direct MCU pads. PB6 stays GPIO (not CLKOUT).

## Diagnostic probe (not one of the twenty waves)

| Signal | Port | MSCR | Header | Use |
| --- | --- | ---: | --- | --- |
| ISR_PROBE | PF8 | 88 | J6-05 | high for GPIO-ISR duration |

## Smoke-test LED and potentiometer (not one of the twenty waves)

| Signal | Port | MSCR | Use |
| --- | --- | ---: | --- |
| LED_RED | PC11 | 43 | D7 red, active low: heartbeat at 1 Hz |
| LED_GREEN | PC12 | 44 | D7 green, active low: dark |
| LED_BLUE | PC13 | 45 | D7 blue, active low: brightness from the potentiometer |
| POT | PE12 | 76 | RV1 wiper, analog (APC): ADC1_AN6 |

PIT_0 channel 3 is the mode A heartbeat timer (1 kHz, polled, no
interrupt). ADC_1 converts channel 6 continuously; its clock is PLL0 / 5
(`AC0_DC2`, 32 MHz).

## Clocks

| Clock | Source | Rate | Use |
| --- | --- | --- | --- |
| System | `system160mhz()` PLL | 160 MHz | CPU |
| PBRIDGE | system / 4 | 40 MHz | PIT, STM (IPS) |
| MOTC_CLK | PLL0 PHI, `AC0_DC0` DIV=0 | 160 MHz | FlexPWM (6.25 ns) |

Peripheral gates: `MC_ME.PCTL255` FlexPWM_0, `MC_ME.PCTL144` FlexPWM_1,
`MC_ME.PCTL30` PIT_0.
