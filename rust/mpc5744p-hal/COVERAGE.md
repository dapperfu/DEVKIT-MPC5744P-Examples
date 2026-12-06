# MPC5744P HAL: peripheral coverage and verification evidence

This file is the coverage matrix of the Rust HAL (`mpc5744p-hal`) against the
68 peripheral blocks of `rust/mpc5744p/MPC5744P.svd`, and the evidence the
repository can show for them. It does not claim ISO 26262 compliance; the
section at the end says what the repository cannot show.

## How the matrix was made

- The block list is the SVD's `<peripheral>` list, 68 entries. Some entries
  are register groups of one block (`SIUL2_REGLOCK`, `SIUL2_LOCKBITS`,
  `SIUL2_GLOBALLOCK`); each has a row.
- The "C examples" column is the set of example folders whose `.c` or `.h`
  files name the block, excluding the device header and the interrupt vector
  tables. A clock setting in another example's `main.c` counts as a use.
- "Wrapped" means the module encodes the block's register values in `const fn`
  encoders or typed accessors; "partial" means some registers are left to
  `regs()`; "not wrapped" means no driver, with the reason in the note.
- "Host tests" is whether the module has `#[cfg(test)]` tests that run with
  `make test` in `rust/`. Those tests check encoders, range checks and masks
  on the host. They do not run the hardware.

## Matrix

| SVD block | Module | C examples that use it | Driver | Host tests in module | Note |
| --- | --- | --- | --- | --- | --- |
| ADC_0 | `adc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| ADC_1 | `adc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| ADC_2 | `adc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| ADC_3 | `adc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| AIPS_0 | `aips` | SPI_DMA_MPC5744P, XBIC_DMA_MPC5744P, eDMA_MPC5744P | wrapped | yes |  |
| AIPS_1 | `aips` | SPI_DMA_MPC5744P, XBIC_DMA_MPC5744P, eDMA_MPC5744P | wrapped | yes |  |
| C55FMC | `flash` | FLASH_ECC_Error_Injection_MPC5744P | wrapped | no |  |
| CAN_0 | `can` | Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, FlexCAN_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| CAN_1 | `can` | Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, FlexCAN_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| CAN_2 | `can` | Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P, FlexCAN_MPC5744P, LED_Blink_XCP_MPC5744P | wrapped | no |  |
| CMU_0 | `cmu` | - | wrapped | yes |  |
| CMU_1 | `cmu` | - | wrapped | yes |  |
| CMU_2 | `cmu` | - | wrapped | yes |  |
| CMU_3 | `cmu` | - | wrapped | yes |  |
| CMU_4 | `cmu` | - | wrapped | yes |  |
| CRC_0 | `crc` | - | wrapped | yes |  |
| CTU_0 | — | - | not wrapped | — | Cross triggering unit: no C example; trigger routing is a use-case design (ADC triggers, timers) that the repo does not contain. |
| CTU_1 | — | - | not wrapped | — | Cross triggering unit: as CTU_0. |
| DCL | `dcl` | - | partial | no | Raw: IPS0 bits are not named in the SVD; the value is the caller's. |
| DMA_0 | `dma` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, FCCU_MPC5744P, Fault_Manager_MPC5744P | wrapped | no |  |
| DMAMUX_0 | `dma` | SPI_DMA_MPC5744P, XBIC_DMA_MPC5744P, eTimer_Freq_Measurement_MPC5744P | wrapped | no |  |
| DMAMUX_1 | `dma` | SPI_DMA_MPC5744P, XBIC_DMA_MPC5744P, eTimer_Freq_Measurement_MPC5744P | wrapped | no |  |
| EIM | `eim` | - | wrapped | yes |  |
| ENET_0 | — | eTimer_MPC5744P | not wrapped | — | Ethernet MAC: 96 registers, DMA buffer descriptors and an MII management interface; needs a network stack and buffer ownership design. Only its clock is enabled (eTimer example, MC_CGM AC10/AC11). |
| ETIMER_0 | `etimer` | eTimer_Freq_Measurement_MPC5744P, eTimer_MPC5744P | wrapped | no |  |
| ETIMER_1 | `etimer` | eTimer_Freq_Measurement_MPC5744P, eTimer_MPC5744P | wrapped | no |  |
| ETIMER_2 | `etimer` | eTimer_Freq_Measurement_MPC5744P, eTimer_MPC5744P | wrapped | no |  |
| FCCU | `fccu` | FCCU_MPC5744P, FLASH_ECC_Error_Injection_MPC5744P | wrapped | yes |  |
| FR_0 | — | - | not wrapped | — | FlexRay: 112 registers; the protocol configuration is the application's cluster design and is not in the repo. No C example. |
| FlexPWM_0 | `flexpwm` | SGEN_FlexPWM_MPC5744P | wrapped | yes |  |
| FlexPWM_1 | `flexpwm` | SGEN_FlexPWM_MPC5744P | wrapped | yes |  |
| INTC_0 | `intc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, FCCU_MPC5744P, FLASH_ECC_Error_Injection_MPC5744P | wrapped | no |  |
| IRCOSC | `osc` | Hello_World | wrapped | yes |  |
| LFAST_0 | — | eTimer_MPC5744P | not wrapped | — | LFAST: 24 registers; no C example. Only its clock is enabled (eTimer example, MC_CGM AC5); the link protocol is application-defined. |
| LINFlexD_0 | `serial` | Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, FLASH_ECC_Error_Injection_MPC5744P, Fault_Manager_MPC5744P | wrapped | no |  |
| LINFlexD_1 | `serial` | Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, FLASH_ECC_Error_Injection_MPC5744P, Fault_Manager_MPC5744P | wrapped | no |  |
| MC_CGM | `clock` | ADC_MPC5744P, Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, Buttons_Pot_CAN_MPC5744P | wrapped | no |  |
| MC_ME | `mode` | ADC_MPC5744P, Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, Buttons_Pot_CAN_MPC5744P | wrapped | no |  |
| MC_PCU | `mc_pcu` | - | wrapped | yes |  |
| MC_RGM | `mc_rgm` | - | wrapped | yes |  |
| MEMU | `memu` | FLASH_ECC_Error_Injection_MPC5744P | partial | yes | Partial: correctable records, DEBUG and CTRL.SWR are not wrapped. |
| PCM | `pcm` | - | wrapped | yes |  |
| PFLASH | `flash` | Hello_World, Hello_World_PLL, SPI_DMA_MPC5744P | wrapped | no |  |
| PIT_0 | `pit` | Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, Buttons_Pot_CAN_MPC5744P, Fault_Manager_MPC5744P | wrapped | no |  |
| PLLDIG | `clock` | ADC_MPC5744P, Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, Buttons_Pot_CAN_MPC5744P | wrapped | no |  |
| PMC | `pmc` | - | wrapped | yes |  |
| PRAMC | `flash` | Hello_World, Hello_World_PLL | wrapped | no |  |
| SGEN_0 | `sgen` | SGEN_FlexPWM_MPC5744P, eTimer_MPC5744P | wrapped | yes |  |
| SIPI_0 | — | - | not wrapped | — | SIPI: 33 registers; no C example and no use case in the repo. |
| SIUL2 | `gpio` | ADC_MPC5744P, Benchmark_EWL_MPC5744P, Benchmark_MPC5744P, Buttons_Pot_CAN_MPC5744P | partial | no | Pad and GPIO driver; the lock registers are in siul2_lock. |
| SMPU_0 | `smpu` | Hello_World, Hello_World_PLL, SPI_DMA_MPC5744P, SPI_MPC5744P | wrapped | no |  |
| SPI_0 | `spi` | SPI_DMA_MPC5744P, SPI_MPC5744P | wrapped | no |  |
| SPI_1 | `spi` | SPI_DMA_MPC5744P, SPI_MPC5744P | wrapped | no |  |
| SPI_2 | `spi` | SPI_DMA_MPC5744P, SPI_MPC5744P | wrapped | no |  |
| SPI_3 | `spi` | SPI_DMA_MPC5744P, SPI_MPC5744P | wrapped | no |  |
| SRX_0 | — | - | not wrapped | — | SRX: 25 registers; no C example and no use case in the repo. |
| SRX_1 | — | - | not wrapped | — | SRX: as SRX_0. |
| SSCM | `sscm` | - | wrapped | yes |  |
| STCU | `stcu` | FCCU_MPC5744P | partial | yes | Partial: CTRL, PCS, MB_CTRL, MISR and the software copies are not encoded. |
| STM_0 | `stm` | - | wrapped | yes |  |
| SWT_0 | `swt` | - | wrapped | yes |  |
| WKPU | `wkpu` | LP_STOP_MPC5744P | wrapped | yes |  |
| XBAR_0 | `xbar` | SPI_DMA_MPC5744P, XBIC_DMA_MPC5744P | partial | yes | Priority per slave port; the SPI_DMA example writes PRS the same way. |
| XBIC | `xbic` | XBIC_DMA_MPC5744P | wrapped | yes |  |
| XOSC | `osc` | ADC_MPC5744P, Buttons_Pot_CAN_MPC5744P, FCCU_MPC5744P, FLASH_ECC_Error_Injection_MPC5744P | wrapped | yes |  |
| SIUL2_REGLOCK | `siul2_lock` | SIUL_RegisterProtection_MPC5744P | wrapped | yes |  |
| SIUL2_LOCKBITS | `siul2_lock` | SIUL_RegisterProtection_MPC5744P | wrapped | yes |  |
| SIUL2_GLOBALLOCK | `siul2_lock` | SIUL_RegisterProtection_MPC5744P | wrapped | yes |  |

## Blocks without a driver

Eight blocks have no driver. Each is reachable through `regs()` of the PAC
(`mpc5744p::Peripherals`), and none has a C example that needs more than its
clock. Writing a driver for them needs a use case that the repository does
not contain, so the driver would be written against an assumed application.
This is a scope decision, and the user can ask for any of them to be added.

## Verification the repository shows

- **SVD bit positions**: every encoder that names a field has compile-time
  `assert!` checks of its positions and values (`const _: () = assert!(...)`),
  so a wrong position fails the build, not a board run.
- **C example values**: where an example writes a register value (FCCU, SIUL2
  protection, XBIC error injection, SGEN, FlexPWM, AIPS, XBAR priority), the
  driver's encoder is asserted equal to the example's value.
- **Host unit tests**: `make test` in `rust/` runs the `#[cfg(test)]` tests of
  the HAL in a copy outside the build tree (the e200 build-std configuration
  cannot run host tests). All tests pass at the commit that adds this file.
- **Bounded waits**: polling loops in the drivers have a limit and return an
  error (`Error::Timeout`), so a stuck status bit cannot hang the program.
- **Safe API**: `unsafe` appears only where the PAC requires it (the bit-field
  `bits()` accessors) and where a driver writes a register that the safe PAC
  API does not expose (`siul2_lock::write_mirror`, `fccu::simulate_fault`).
  Each has a `SAFETY` comment.

## What the repository cannot show (ISO 26262)

ISO 26262 is a process standard. A repository can hold part of the evidence;
the rest comes from people, tools and records outside it.

1. **No target run.** None of the drivers has been run on an MPC5744P board
   from this crate. The host tests check the arithmetic of the encoders, not
   the hardware behaviour. Each module's doc comment has a "Verification
   status" section that says so.
2. **Reference manual values.** The SVD names fields but gives few enumerated
   values. Where a value comes from the reference manual rather than the SVD or
   a C example (for example the `CMU` RCDIV and CKSEL1 values, the `SWT` service
   mode and keys, the `STCU` key, the `MC_RGM` event meanings, the `CRC`
   polynomial encodings), the module documents it as the reference manual's.
   Those values have not been checked against a reference manual revision in
   this repository.
3. **Tool qualification.** The code is built with the e200 (PowerPC VLE)
   toolchain in `/opt/e200-toolchain`. Under ISO 26262-8, a tool that can
   introduce an error needs a qualification or confidence argument. None is in
   the repository.
4. **Process evidence.** There are no safety requirements, no traceability from
   safety goals to the drivers, no review records, no independence of review,
   no fault-injection results and no structural coverage measurement (MC/DC or
   statement coverage) of the HAL. The `.sdoc` requirement rules in the repo
   are not yet used, so the commit messages carry no requirement IDs.
5. **Assessor review.** No assessor has reviewed the code or the process.
6. **Application safety mechanisms.** The watchdog service, the FCCU reaction
   and the self-test sequence are the application's to design. The drivers
   provide the mechanisms; they do not prove that the application uses them
   correctly.
7. **Coverage of the untested drivers.** Several older drivers (`adc`, `can`,
   `clock`, `dma`, `etimer`, `flash`, `gpio`, `intc`, `mode`, `pit`, `serial`,
   `smpu`, `spi`) have no host tests in their modules. The "Host tests" column
   shows which ones.
