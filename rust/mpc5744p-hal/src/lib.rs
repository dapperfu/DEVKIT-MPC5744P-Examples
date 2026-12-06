//! Hardware abstraction layer for the NXP MPC5744P.
//!
//! Drivers for the MPC5744P peripherals on top of the [`mpc5744p`] PAC, in the
//! style of the Rust embedded HALs: each driver takes its PAC peripheral by
//! value, pins are typed ([`gpio`]), and the general purpose ones implement
//! the [`embedded-hal`](embedded_hal) 1.0, [`embedded-io`](embedded_io) and
//! [`embedded-can`](embedded_can) traits.
//!
//! The drivers perform the register sequences of the NXP DEVKIT-MPC5744P C
//! examples (the files their names come from are given in each module), and
//! the configuration types encode the same register values, so a program
//! built from them behaves as the C examples do. Each driver also offers
//! `regs()` for register accesses the driver does not cover.
//!
//! | Module | Peripheral | C example source |
//! | --- | --- | --- |
//! | [`gpio`] | SIUL2 | `gpio.c` |
//! | [`mode`] | MC_ME | `mode_entry.c`, `peri_clock_gating()` |
//! | [`clock`] | MC_CGM, PLLDIG | `mode_entry.c` |
//! | [`intc`] | INTC_0 | `MPC57xx__Interrupt_Init.c` |
//! | [`pit`] | PIT_0 | `pit.c` |
//! | [`serial`] | LINFlexD (UART) | `uart.c` |
//! | [`flash`] | PFLASH, PRAMC, C55FMC | `platform_inits.c` |
//! | [`bits`] | (none) | register field helpers of the drivers |
//! | [`fccu`] | FCCU | `FCCU_MPC5744P` `main.c` |
//! | [`osc`] | IRCOSC, XOSC | `mode_entry.c` (XOSCON) |
//! | [`siul2_lock`] | SIUL2_REGLOCK, SIUL2_LOCKBITS, SIUL2_GLOBALLOCK | `SIUL_RegisterProtection_MPC5744P` `main.c` |
//! | [`xbic`] | XBIC | `XBIC_DMA_MPC5744P` `main.c` |
//! | [`xbar`] | XBAR_0 | `SPI_DMA_MPC5744P`, `XBIC_DMA_MPC5744P` |
//! | [`sgen`] | SGEN_0 | `SGEN_FlexPWM_MPC5744P` `main.c` |
//! | [`flexpwm`] | FlexPWM_0, FlexPWM_1 | `SGEN_FlexPWM_MPC5744P` `main.c` |
//! | [`aips`] | AIPS_0, AIPS_1 | `eDMA_MPC5744P`, `XBIC_DMA_MPC5744P` (AIPS access) |
//! | [`stm`] | STM_0 | no C example |
//! | [`swt`] | SWT_0 | no C example |
//! | [`wkpu`] | WKPU (NMI) | no C example |
//! | [`crc`] | CRC_0 | (none) |
//! | [`cmu`] | CMU_0 to CMU_4 | (none) |
//! | [`pmc`] | PMC | (none) |
//! | [`mc_rgm`] | MC_RGM | (none: header only) |
//! | [`mc_pcu`] | MC_PCU | (none: header only) |
//! | [`pcm`] | PCM | (none: header only) |
//! | [`sscm`] | SSCM | (none: header only) |
//! | [`stcu`] | STCU | (none: header only) |
//! | [`eim`] | EIM | (none: header only) |
//! | [`memu`] | MEMU | `FLASH_ECC_Error_Injection_MPC5744P` `main.c`, `MPC5744P_MEMU_macros.h` |
//! | [`dcl`] | DCL | (none: header only) |

#![no_std]

pub use e200;
pub use mpc5744p as pac;

pub mod adc;
pub mod aips;
pub mod bits;
pub mod can;
pub mod clock;
pub mod cmu;
pub mod crc;
pub mod dcl;
pub mod dma;
pub mod eim;
pub mod etimer;
pub mod fccu;
pub mod flash;
pub mod flexpwm;
pub mod gpio;
pub mod intc;
pub mod mc_pcu;
pub mod mc_rgm;
pub mod memu;
pub mod mode;
pub mod osc;
pub mod pcm;
pub mod pit;
pub mod pmc;
pub mod serial;
pub mod sgen;
pub mod siul2_lock;
pub mod smpu;
pub mod spi;
pub mod sscm;
pub mod stcu;
pub mod stm;
pub mod swt;
pub mod wkpu;
pub mod xbar;
pub mod xbic;

/// The usual imports.
pub mod prelude {
    pub use crate::gpio::Siul2Ext as _;
    pub use embedded_hal::digital::{InputPin as _, OutputPin as _, StatefulOutputPin as _};
    pub use embedded_io::{Read as _, Write as _};
}
