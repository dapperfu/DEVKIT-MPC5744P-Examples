# DEVKIT-MPC5744P Rev E1: header pins J1 to J6

The pins of headers J1 to J6 on the Rev E1 board. NXP publishes a quick start
guide with these tables only for Rev B, and several pins differ on Rev E1 (see
[Changes from the Rev B quick start guide](#changes-from-the-rev-b-quick-start-guide)).

## Sources

- Header pins: [board schematic SCH-29333 Rev E1](DEVKIT-MPC5744P_RevE1_Schematic_SCH-29333.pdf)
  (PDF SPF-29333 E1, May 23, 2019), sheet 10 "FRDM+ Connectors". Each pin
  was traced from its net label to the connector.
- Which MCU pins reach a header directly: the same schematic, sheet 5 "MCU
  Pins". Its sheet references show where each pin goes: [10] the headers,
  [9] the level translators.
- Pad direction: MPC5744P Reference Manual Rev. 6, Table 4-7 "Pin muxing",
  also in the [MPC5744P Data Sheet](https://www.nxp.com/docs/en/data-sheet/MPC5744P.pdf).
  A GPI pad is input only: its output buffer enable (MSCR OBE) is reserved,
  so it cannot drive an output.
- Rev B pins, for comparison: [MPC5744P-DEV-KIT-REVB-QSG](https://www.nxp.com/docs/en/quick-reference-guide/MPC5744P-DEV-KIT-REVB-QSG.pdf).

## Type column

- **GPIO**: MCU pad wired straight to the header, input or output.
- **GPI**: input only (an ADC input pad). It cannot drive an LED or any output.
- **LT**: through a level translator (NTB0104 or NTB0102, sheet 9), 3.3 V by
  default or 5 V by jumper. Its outputs hold their level through about
  4 kOhm: fine for logic inputs, not for driving LEDs.
- **CB**: shared with an on-board transceiver (FlexRay, or CAN or LIN on the
  PowerSBC). Not a free GPIO.
- **Power**, **GND**, **NC** (not connected).

## J1 (2x8)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| LT | LT_PA11 | J1-01 | J1-02 | PA3 | GPIO (boot pin ABS2, read at reset) |
| LT | LT_PA10 | J1-03 | J1-04 | PA4 | GPIO (boot pin FAB, read at reset) |
| LT | LT_PD10 | J1-05 | J1-06 | PA5 | GPIO |
| LT | LT_PD11 | J1-07 | J1-08 | PA6 | GPIO |
| LT | LT_PF0 | J1-09 | J1-10 | PA7 | GPIO |
| LT | LT_PD14 | J1-11 | J1-12 | PA8 | GPIO |
| LT | LT_PG3 | J1-13 | J1-14 | PE7 | GPI, ADC0_AN6 |
| LT | LT_PG4 | J1-15 | J1-16 | PB6 | GPIO, CLKOUT |

## J2 (2x10)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| LT | LT_PD2 | J2-01 | J2-02 | PC10 | GPIO |
| LT | LT_PG7 | J2-03 | J2-04 | PC14 | GPIO |
| LT | LT_PE15 | J2-05 | J2-06 | PE11 | GPI, ADC1_AN4 |
| LT | LT_PC6 | J2-07 | J2-08 | CB_PD3 | CB, FlexRay B TX |
| LT | LT_PC7 | J2-09 | J2-10 | CB_PD4 | CB, FlexRay B TX enable |
| LT | LT_PC5 | J2-11 | J2-12 | CB_PD1 | CB, FlexRay A RX |
| GND | GND | J2-13 | J2-14 | CB_PC15 | CB, FlexRay A TX enable |
| Power | EXT_AR_PWR (ADC reference in, R81 not fitted) | J2-15 | J2-16 | | NC |
| LT | LT_PG8 | J2-17 | J2-18 | | NC |
| LT | LT_PA13 | J2-19 | J2-20 | | NC |

## J3 (2x8)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| Power | EXT_HV_PWR (12 V) | J3-01 | J3-02 | CB_PD12 | CB, LIN1 RX (PowerSBC) |
| Power | EXT_LV_PWR (3.3 V or 5 V by jumper) | J3-03 | J3-04 | CB_PD9 | CB, LIN1 TX (PowerSBC) |
| LT | LT_MCU-RSTx (MCU reset) | J3-05 | J3-06 | PJ8 | GPIO |
| Power | 3V3_SR2 (3.3 V) | J3-07 | J3-08 | PE13 | GPIO |
| Power | 5V0_SR1 (5 V) | J3-09 | J3-10 | PE14 | GPIO |
| GND | GND | J3-11 | J3-12 | PE10 | GPI, ADC1_AN8 |
| GND | GND | J3-13 | J3-14 | PF14 | GPIO |
| Power | EXT_HV_PWR (12 V) | J3-15 | J3-16 | PF15 | GPIO |

## J4 (2x8)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| GPI, ADC0_AN1 | PB8 | J4-01 | J4-02 | PE0 | GPI, ADC1_AN5 |
| GPI, ADC0/ADC1_AN14 | PB12 | J4-03 | J4-04 | PE6 | GPI, ADC0/ADC2_AN4 |
| GPI, ADC0/ADC1_AN11 | PB9 | J4-05 | J4-06 | PG2 | GPIO |
| GPI, ADC0/ADC1_AN12 | PB10 | J4-07 | J4-08 | PE2 | GPI, ADC0_AN5 |
| GPI, ADC0/ADC1_AN13 | PB11 | J4-09 | J4-10 | PE9 | GPI, ADC1_AN7 |
| GPI, ADC0_AN0 | PB7 | J4-11 | J4-12 | PG5 | GPIO |
| GPI, ADC1_AN0 | PB13 | J4-13 | J4-14 | PG6 | GPIO |
| GPI, ADC1_AN2 | PB15 | J4-15 | J4-16 | PJ9 | GPIO |

## J5 (2x10)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| GPIO | PA0 | J5-01 | J5-02 | PD5 | GPIO |
| GPIO | PA1 | J5-03 | J5-04 | PD6 | GPIO |
| GPIO (boot pin ABS0, read at reset) | PA2 | J5-05 | J5-06 | PD7 | GPIO |
| GPI, ADC1_AN3 | PC0 | J5-07 | J5-08 | PD8 | GPIO |
| GPIO | PF3 | J5-09 | J5-10 | 3V3_SR2 | Power (3.3 V) |
| GPIO (also FlexRay FR_DBG3) | PG11 | J5-11 | J5-12 | GND | GND |
| GPIO | PA15 | J5-13 | J5-14 | PC1 | GPI, ADC0_AN2 |
| GPIO | PA14 | J5-15 | J5-16 | PE4 | GPI, ADC0_AN7 |
| GPI, ADC0_AN8 | PE5 | J5-17 | J5-18 | PC2 | GPI, ADC0_AN3 |
| GPIO (also FlexRay FR_DBG2) | PG10 | J5-19 | J5-20 | PB14 | GPI, ADC1_AN1 (also PowerSBC MUX_OUT) |

## J6 (2x10)

| Type | Port | Pin | Pin | Port | Type |
|---|---|---|---|---|---|
| GPIO | PF4 | J6-01 | J6-02 | PF5 | GPIO |
| GPIO | PF6 | J6-03 | J6-04 | PF7 | GPIO |
| GPIO (pull-up R73 not fitted) | PF8 | J6-05 | J6-06 | | NC |
| GPIO (pull-up R74 not fitted) | PF9 | J6-07 | J6-08 | | NC |
| CB, FlexRay A TX | CB_PD0 | J6-09 | J6-10 | 3V3_SR2 | Power (3.3 V) |
| GPIO (also FlexRay FR_DBG1) | PG9 | J6-11 | J6-12 | GND | GND |
| CB, CAN0 RX (PowerSBC) | CB_PB1 | J6-13 | J6-14 | | NC |
| CB, CAN0 TX (PowerSBC) | CB_PB0 | J6-15 | J6-16 | | NC |
| GPIO | PA9 | J6-17 | J6-18 | PF10 | GPIO |
| GPIO | PA12 | J6-19 | J6-20 | PF11 | GPIO |

## Runs of output pins

No row has seven output-capable pins in a row. The longest run is six:
J1-02 to J1-12 (PA3 to PA8). The next pin in that row, J1-14, is PE7, which
is input only.

## Changes from the Rev B quick start guide

Only J1 to J4 are compared: the Rev B tables of J5 and J6 were not checked.

| Pin | Rev B | Rev E1 |
|---|---|---|
| J1-01 | LT_PD12 | LT_PA11 |
| J1-03 | LT_PD9 | LT_PA10 |
| J1-05 | LT_PA11 | LT_PD10 |
| J1-07 | LT_PA10 | LT_PD11 |
| J1-13 | LT_PA12 | LT_PG3 |
| J1-15 | LT_PA13 | LT_PG4 |
| J2-05 | LT_PC4 | LT_PE15 |
| J2-08 | PD3 | CB_PD3 (shared with FlexRay B) |
| J2-10 | PD4 | CB_PD4 (shared with FlexRay B) |
| J2-12 | PD10 | CB_PD1 |
| J2-14 | PB2 | CB_PC15 |
| J2-16 | PB3 | NC |
| J2-17 | LT_PA9 | LT_PG8 |
| J2-18 | PA14 | NC |
| J2-19 | LT_PA15 | LT_PA13 |
| J2-20 | PA15 | NC |
| J3-02 | PD12 | CB_PD12 (shared with LIN1 on the PowerSBC) |
| J3-04 | PD9 | CB_PD9 (shared with LIN1 on the PowerSBC) |
| J3-12 | PE15 | PE10 (input only) |
| J4-08 | PG3 | PE2 (input only) |
| J4-10 | PG4 | PE9 (input only) |
| J4-15 | PJ9 | PB15 (input only) |
| J4-16 | PD11 | PJ9 |
