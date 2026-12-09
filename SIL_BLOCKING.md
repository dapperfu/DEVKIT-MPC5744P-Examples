# SIL blocking peripherals

What the e200 QEMU fork's `devkit-mpc5744p` machine does not implement, and which example images it keeps from being tested in software in the loop. Each example's `SIL.md` links here for its blockers.

Survey of 2026-12-09: every C image under [`examples/`](examples) and every Rust image of [`examples/rust/`](examples/rust/README.md), 56 flash files, run for 3 s of virtual time by [`tests/sil_survey.py`](tests/sil_survey.py) on powerpc-vle-qemu 11.1.92 (git 29fba112da), with button and potentiometer stimulus and FlexCAN_0 on `vcan0`. A module counts as not implemented when the machine maps it as an unimplemented-device slot (`hw/ppc/mpc5744p_soc.c`, logged by `-d unimp`), or when its model logs that a feature the image uses is not modelled.

## Results

| Result | C images | Rust images |
| --- | --- | --- |
| PASS | Hello_World_PLL_Interrupt, Hello_World_FreeRTOS, Blink5, Heartbeat, Heartbeats-cursor, TickBench, RGB_LED_Blink, ADC_MPC5744P, FlexCAN_MPC5744P, LINFlexD_UART_MPC5744P, Benchmark_MPC5744P, Benchmark_EWL_MPC5744P, Buttons_Pot_CAN_MPC5744P, FreeRTOS_XCP_MPC5744P, LED_Blink_XCP_MPC5744P, Turn_Signal_MPC5744P, Fault_Manager_MPC5744P | hello_world_pll_interrupt, rgb_led_blink, adc, flexcan, linflexd_uart, buttons_pot_can |
| PARTIAL | Hello_World (B2), Hello_World_PLL (B1, B2), 20Square (B3, B10) | hello_world (B2), hello_world_pll (B1, B2) |
| FAIL (model gap) | SIUL_RegisterProtection_MPC5744P (B15) | siul_register_protection (B15) |
| BLOCKED | SGEN_FlexPWM (B1, B9, B10), TSENS (B1, B11), eTimer (B1, B4), eTimer_Freq_Measurement (B1, B4, B2), LINFlexD_LIN_Master (B16), LINFlexD_LIN_Slave (B16), SPI (B13, B14), SPI_DMA (B5, B13, B14), eDMA (B5), LP_STOP (B1, B12), FCCU (B6, B1), FLASH_ECC_Error_Injection (B1, B7, B6), XBIC_DMA (B1, B8, B5) | sgen_flexpwm, tsens, etimer, etimer_freq_measurement, linflexd_lin_master, linflexd_lin_slave, spi, spi_dma, edma, lp_stop, fccu, flash_ecc_error_injection, xbic_dma (as their C versions) |

## Blocking peripherals

| ID | Peripheral | Not implemented | Images it blocks |
| --- | --- | --- | --- |
| [B1](#b1) | MC_ME (with PLLDIG, XOSC) | mode entry status, PLL and oscillator status | 10 blocked at start-up; others run only because their loops wait for 0 |
| [B2](#b2) | MC_CGM output clock | CLKOUT0 on a pad | Hello_World, Hello_World_PLL, eTimer_Freq_Measurement |
| [B3](#b3) | STM_0 | the whole module | 20Square |
| [B4](#b4) | eTimer_0-2 | the whole module | eTimer, eTimer_Freq_Measurement |
| [B5](#b5) | DMA_0, DMAMUX_0/1 | the whole modules | eDMA, SPI_DMA, XBIC_DMA |
| [B6](#b6) | FCCU | the whole module | FCCU, FLASH_ECC_Error_Injection |
| [B7](#b7) | MEMU, C55FMC, EIM | flash programming, flash ECC errors, error reporting | FLASH_ECC_Error_Injection |
| [B8](#b8) | XBIC_0/1 | the whole module | XBIC_DMA |
| [B9](#b9) | SGEN_0 | the whole module | SGEN_FlexPWM |
| [B10](#b10) | FlexPWM_0/1 pin outputs | PWM signals on the pads | SGEN_FlexPWM, 20Square |
| [B11](#b11) | ADC_0, TSENS, test flash | ADC_0 (and ADC_2, ADC_3), the sensors, the calibration words | TSENS |
| [B12](#b12) | MC_ME STOP0, WKPU | low-power mode and wake-up | LP_STOP |
| [B13](#b13) | DSPI slave mode | DSPI as a slave | SPI, SPI_DMA |
| [B14](#b14) | Board wiring | wires between header pins | SPI, SPI_DMA |
| [B15](#b15) | SIUL2 register protection | REG_PROT mirror, lock bits, global lock | SIUL_RegisterProtection |
| [B16](#b16) | LINFlexD LIN mode entry | configuration written in the write that leaves Sleep | LINFlexD_LIN_Master, LINFlexD_LIN_Slave |

<a id="b1"></a>

### B1: MC_ME mode entry and clock status

- **Module:** MC_ME at 0xFFFB8000, and the status of PLLDIG and XOSC that `MC_ME_GS` reports. An unimplemented-device slot: every register reads 0.
- **What is missing:** `MC_ME_GS[S_CURRENT_MODE]`, `S_MTRANS`, `S_PLL0`, `S_XOSC`; the mode transitions themselves; PLLDIG lock. QEMU's plan has them in milestone Q6 (not started).
- **Effect:** an image that waits for `S_MTRANS` to clear runs on, since 0 is what it waits for. An image that waits for `S_CURRENT_MODE == RUN0` (4), `RUN3` (7) or for `S_PLL0` to set spins for ever, reading the slot 10 to 20 million times a second of virtual time.
- **Blocked at start-up:** SGEN_FlexPWM, TSENS, eTimer, eTimer_Freq_Measurement, LP_STOP, FLASH_ECC_Error_Injection, XBIC_DMA, and their Rust versions (`SysClk_Init`, `Sys_Init` or `main` at the end of the run).
- **Runs on but untested:** every other image. Its clock tree is not checked: the PIT model counts at a fixed 40 MHz, whatever PLL0 is set to.

<a id="b2"></a>

### B2: CLKOUT0 on a pad

- **Module:** MC_CGM. Its registers are stored (`mpc5744p-cgm: register … is stored but not modelled`), but no output clock reaches a pad.
- **What is missing:** CLKOUT0 (CGM_AC6) on PB6 as a signal the harness can see. The pad switches to its peripheral function and never changes.
- **Blocks:** the clock output of Hello_World (IRCOSC / 10, 1.6 MHz) and Hello_World_PLL (PLL0 / 10, 16 MHz), and the test signal that eTimer_Freq_Measurement offers on PB6. A 16 MHz edge stream would also need the harness to report it compactly (the `pwm_edge` event the bridge lists as not done).

<a id="b3"></a>

### B3: STM_0 system timer

- **Module:** STM_0 at 0xFC068000, an unimplemented-device slot (plan Q7, "STM … not started").
- **Blocks:** 20Square, whose ten GPIO square waves are timed by the STM counter. The counter reads 0 and the outputs change only once.

<a id="b4"></a>

### B4: eTimer_0-2

- **Module:** ETIMER_0 at 0xFBC20000, ETIMER_1 at 0xFFC24000, ETIMER_2 at 0xFBC28000, unimplemented-device slots (plan Q9).
- **Blocks:** eTimer (1 s compare interrupt that toggles the red LED) and eTimer_Freq_Measurement (input capture on PA1, cascaded counters). Both stop first at B1. The input signal for the capture could come from the harness as a `WAVE` once eTimer exists.

<a id="b5"></a>

### B5: eDMA (DMA_0) and DMAMUX_0/1

- **Module:** DMA_0 at 0xFC0A0000, DMAMUX_0 at 0xFFF6C000, DMAMUX_1 at 0xFBF6C000, unimplemented-device slots (plan Q8, "DMA not started").
- **Blocks:** eDMA (the copy of "Hello World" never happens; the image polls DMA_0 about 12 million times a second), SPI_DMA (the receive buffer stays zero) and XBIC_DMA (the transfer its error injection watches).

<a id="b6"></a>

### B6: FCCU

- **Module:** FCCU at 0xFBF58000, an unimplemented-device slot (plan Q10).
- **Blocks:** FCCU, whose `FCCU_Init` waits for `FCCU_CTRL[OPS]` to report the end of an operation; FLASH_ECC_Error_Injection, whose ECC error reaches the core through the FCCU alarm interrupt.

<a id="b7"></a>

### B7: MEMU, C55FMC flash over-programming and flash ECC

- **Module:** MEMU at 0xFFF50000, C55FMC at 0xFFFE0000, EIM at 0xFC07C000, unimplemented-device slots (plan Q10). The flash array is ROM in the model: it cannot be programmed, and reads never give an ECC error.
- **Blocks:** FLASH_ECC_Error_Injection: over-programming a word to make a single-bit or multi-bit ECC error, the IVOR1 or FCCU path it takes, and the MEMU report.

<a id="b8"></a>

### B8: XBIC_0/1 crossbar integrity checker

- **Module:** XBIC_0 at 0xFC018000, XBIC_1 at 0xFC034000, unimplemented-device slots (plan Q6).
- **Blocks:** XBIC_DMA: the injected error on the DMA to SRAM path and its report.

<a id="b9"></a>

### B9: SGEN_0 sine wave generator

- **Module:** SGEN_0 at 0xFBC40000, an unimplemented-device slot (plan Q9). Its clock, MC_CGM auxiliary clock 0 source 2, is logged as not modelled either.
- **Blocks:** SGEN_FlexPWM: the 2.44 kHz sine on PD7, and the harness would need an analog output event to see it.

<a id="b10"></a>

### B10: FlexPWM outputs on the pads

- **Module:** FlexPWM_0/1. The registers are modelled, but the harness interface refuses `PWM_CONFIG` as unsupported: "no timer or PWM output is modelled at the pins yet (FlexPWM, eTimer, eMIOS)".
- **Blocks:** 20Square (ten square waves from 125 kHz to 4 MHz) and SGEN_FlexPWM (the PWM pair synchronised to the sine).

<a id="b11"></a>

### B11: ADC_0, TSENS and the test flash calibration

- **Module:** ADC_0 at 0xFBE00000 (and ADC_2, ADC_3), unimplemented-device slots; only ADC_1 is modelled. The temperature sensors TSENS0/1 and the band gap are not inputs of any modelled ADC, and the test flash (UTEST) that holds the TSENS calibration words is not modelled.
- **Blocks:** TSENS, after B1.

<a id="b12"></a>

### B12: STOP0 low-power mode and WKPU

- **Module:** the STOP0 mode of MC_ME (B1) and WKPU at 0xFFF98000, an unimplemented-device slot (plan Q7).
- **Blocks:** LP_STOP: entering STOP0 and waking from it on the PIT interrupt. The image stops first at B1, waiting for RUN3.

<a id="b13"></a>

### B13: DSPI slave mode

- **Module:** DSPI_0-3 are modelled as masters. The model logs `DSPI2: slave mode is not modelled`.
- **Blocks:** SPI and SPI_DMA, where DSPI_2 is the slave of DSPI_1. SPI waits in `read_data_DSPI_2`.

<a id="b14"></a>

### B14: Wires between header pins

- **What is missing:** a way to connect two board nets, as the jumper wires on the board do. The harness interface drives and samples nets from outside (`DRIVE`, `WAVE`, `SAMPLE`); the machine's `jumpers=` property moves only the board's own jumpers.
- **Blocks:** SPI and SPI_DMA, which need DSPI_1's SOUT, SCK and PCS wired to DSPI_2's SIN, SCK and SS. A harness that follows one net and drives the other each quantum would add a quantum of delay per edge, which an SPI clock cannot take.

<a id="b15"></a>

### B15: SIUL2 register protection

- **Module:** the REG_PROT block of SIUL2: the register mirror at 0xFFFC2000, the soft-lock bits `SIUL2_LOCKBITS_SSLBn` and `SIUL2_GLOBALLOCK_GCR[HLB]`. The SIUL2 model logs these as reserved offsets.
- **Effect:** writes to the mirror do not lock, and locked registers take every new value. The image runs to the end, but the protection it demonstrates does not happen: `LockedRegisterUnchanged` and `RegisterLockMaintained` stay 0, and the hard-locked write does not raise IVOR1.
- **Blocks:** SIUL_RegisterProtection, C and Rust.

<a id="b16"></a>

### B16: LINFlexD LIN mode entry from Sleep

- **Module:** LINFlexD_0. Modelled, master and slave frames included, but stricter than the chip about entering Initialization mode.
- **What happens:** the NXP examples set `LINCR1[INIT]` with a bit write that leaves `SLEEP` at its reset value 1, then write the whole configuration (`0x00000311`: `SLEEP` = 0, `INIT` = 1, master mode, break length) in one word. The model refuses the configuration bits of that write as written outside Initialization mode (`linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`), the module never becomes a LIN master, and no header is sent.
- **Blocks:** LINFlexD_LIN_Master and LINFlexD_LIN_Slave, C and Rust, also when two machines share LINFlexD_0 over a socket. The master waits for `LINSR[DTF]` in `transmitLINframe_0`, the slave in `receiveLINframe_0`.
- **To check on the board:** whether the chip applies the configuration bits of a write that leaves Sleep and enters Initialization at once. The examples work on the board, which says it does.

## Other findings

- **LINFlexD_1 is on the LIN transceiver.** The examples print on LINFlexD_1 (PD9/PD12) and call it the OpenSDA USB port. The model follows the Rev. E1 schematic, where the OpenSDA port is LINFlexD_0 (PB2/PB3) and LINFlexD_1 goes through J175 to the SBC's LIN transceiver, which echoes every byte. The text is captured on QEMU's `serial1`, and the echo answers the examples' "press any key" prompts. Whether the examples' text reaches the USB port on a Rev. E1 board is to be checked on the board.
- **Modules touched but harmless:** PFLASH and PRAMC (wait states), SMPU_0, XBAR_0 and PBRIDGE_0/1 (bus and protection setup) are unimplemented-device slots; their writes are ignored and nothing waits on them.
- **ADC_CLK:** QEMU logs that MC_CGM auxiliary clock 0 source 2 (MOTC_CLK, SGEN_CLK, ADC_CLK) is not modelled and that the clocks stop. ADC_1 converts anyway, and every image that reads the potentiometer passes.
- **Times are virtual.** With `-icount shift=4` every instruction takes 16 ns. Benchmark and TickBench numbers measured in SIL are the model's, not the board's.
