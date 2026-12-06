//! Hardware abstraction layer for the NXP MPC5744P.
//!
//! Drivers for the MPC5744P peripherals on top of the [`mpc5744p`] PAC, in the
//! style of the Rust embedded HALs: each driver takes its PAC peripheral by
//! value, pins are typed ([`gpio`]), and the general purpose ones implement
//! the [`embedded-hal`](embedded_hal) 1.0, [`embedded-io`](embedded_io) and
//! [`embedded-can`](embedded_can) traits.
//!
//! Where an NXP DEVKIT-MPC5744P C example uses a block, the driver performs
//! the same register sequence, and the configuration types encode the same
//! register values; the table names the example. A block without an example
//! is encoded from the SVD and the reference manual, and its doc comment says
//! which values are checked and which are not verified on a board. Each
//! driver also offers `regs()` for register accesses the driver does not
//! cover.
//!
//! The blocks with a partial driver are CTU_0, CTU_1, ENET_0, FR_0, LFAST_0,
//! SIPI_0, SRX_0, SRX_1 and DCL: their control and status registers are
//! wrapped, and the data-path registers are reached through `regs()`. The
//! rows in `COVERAGE.md` say which registers each driver covers.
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
//! | [`bits`] | no C example | register field helpers of the drivers |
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
//! | [`wkpu`] | WKPU (NMI) | `LP_STOP_MPC5744P` `main.c` |
//! | [`crc`] | CRC_0 | no C example |
//! | [`cmu`] | CMU_0 to CMU_4 | no C example |
//! | [`pmc`] | PMC | no C example |
//! | [`mc_rgm`] | MC_RGM | no C example (header only) |
//! | [`mc_pcu`] | MC_PCU | no C example (header only) |
//! | [`pcm`] | PCM | no C example (header only) |
//! | [`sscm`] | SSCM | no C example (header only) |
//! | [`stcu`] | STCU | no C example (header only) |
//! | [`eim`] | EIM | no C example (header only) |
//! | [`memu`] | MEMU | `FLASH_ECC_Error_Injection_MPC5744P` `main.c`, `MPC5744P_MEMU_macros.h` |
//! | [`dcl`] | DCL | no C example (header only) |
//! | [`ctu`] | CTU_0, CTU_1 | no C example |
//! | [`enet`] | ENET_0 | no C example (clock only in eTimer example) |
//! | [`fr`] | FR_0 | no C example |
//! | [`lfast`] | LFAST_0 | no C example (clock only in eTimer example) |
//! | [`sipi`] | SIPI_0 | no C example |
//! | [`srx`] | SRX_0, SRX_1 | no C example |
//! | [`siul2_ports`] | SIUL2 parallel pads and input filters | no C example |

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
pub mod ctu;
pub mod dcl;
pub mod dma;
pub mod eim;
pub mod enet;
pub mod etimer;
pub mod fccu;
pub mod flash;
pub mod flexpwm;
pub mod fr;
pub mod gpio;
pub mod intc;
pub mod lfast;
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
pub mod sipi;
pub mod siul2_lock;
pub mod siul2_ports;
pub mod smpu;
pub mod spi;
pub mod srx;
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
