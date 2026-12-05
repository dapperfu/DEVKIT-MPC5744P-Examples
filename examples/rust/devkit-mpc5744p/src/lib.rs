//! Board support for the NXP DEVKIT-MPC5744P.
//!
//! The board: an MPC5744P (e200z4251n3, VLE) with a 40 MHz crystal, an
//! OpenSDA debugger whose USB virtual COM port is wired to LINFlexD_1
//! (PD9 TX, PD12 RX), an RGB LED on PC11 (red), PC12 (green) and PC13 (blue),
//! all active low, user switches SW1 (PF12) and SW2 (PF13), a potentiometer on
//! ADC_1 channel 6 (PE12), and CAN and LIN transceivers.
//!
//! The crate re-exports the HAL, PAC and runtime and adds what the board's
//! examples share: the clock setups of their `mode_entry.c` files
//! ([`clocks`]), the number formatting of their `main.c` files ([`ascii`])
//! and the XCP server of the applications ([`xcp`]). The examples are in
//! `examples/`, one per ported C example of `examples/`, with the same
//! behaviour.

#![no_std]

pub use mpc5744p_hal as hal;
pub use mpc5744p_hal::pac;
pub use mpc5744p_rt as rt;
pub use mpc5744p_rt::{entry, exception};

pub mod ascii;
pub mod clocks;
pub mod smpu;
pub mod spi;
/// The XCP server of the applications: the `xcp-server` crate of the
/// xcp-tooling repository.
pub use xcp_server as xcp;

use hal::gpio::{Output, PC11, PC12, PC13};

/// Crystal oscillator frequency (XOSC).
pub const XOSC_HZ: u32 = 40_000_000;
/// Internal RC oscillator frequency (IRCOSC).
pub const IRC_HZ: u32 = 16_000_000;

/// Red LED of the RGB LED (PC11, active low: `set_low()` turns it on).
pub type LedRed = PC11<Output>;
/// Green LED of the RGB LED (PC12, active low).
pub type LedGreen = PC12<Output>;
/// Blue LED of the RGB LED (PC13, active low).
pub type LedBlue = PC13<Output>;

/// Stops in an endless loop, as an unhandled fault does in the C examples.
#[cfg(feature = "panic-halt")]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    loop {
        core::hint::spin_loop();
    }
}
