//! Startup code, interrupt vectors and linker scripts for the NXP MPC5744P.
//!
//! This crate plays the role `cortex-m-rt` plays for Arm microcontrollers. It
//! provides what runs before `main` and what the core jumps to on an
//! interrupt, with the behaviour of the C examples' board support files:
//!
//! - `startup.S`: disables the SWT_0 watchdog, enables the branch target
//!   buffer, zeroes the core registers, initialises the SRAM and local data
//!   memory ECC, copies `.data`, clears `.bss`, sets up the stack in the
//!   local data memory and calls the [`entry`] function
//! - the boot header at 0x00FA0000 (boot ID 0x5A, VLE) and the reset vector
//! - `VTABLE`, the core interrupt table that IVPR points at, with the INTC
//!   external input handler (software vector mode, nesting enabled) at 0x40
//! - `link.x` (flash) or, with the `ram` feature, `link-ram.x` (SRAM)
//!
//! The INTC vector table itself, with one entry per [`mpc5744p::Interrupt`]
//! (`__INTERRUPTS`), comes from the PAC's `rt` feature.
//!
//! # Use
//!
//! The program links with `-Tlink.x` (set in `.cargo/config.toml`) and
//! marks its entry point and handlers:
//!
//! ```ignore
//! use mpc5744p::interrupt; // the #[interrupt] attribute and the source names
//! use mpc5744p_rt::{entry, exception};
//!
//! #[entry]
//! fn main() -> ! {
//!     loop {}
//! }
//!
//! #[interrupt]
//! fn PIT_0_CH0() {
//!     static mut COUNT: u32 = 0; // a `&mut u32` owned by this handler
//!     *COUNT += 1;
//! }
//!
//! #[exception]
//! fn MachineCheck() {}
//! ```
//!
//! Nothing is enabled before `main`: like the C examples, a program sets
//! IVPR and the INTC up itself (`mpc5744p_hal::intc`).
//!
//! [`mpc5744p::Interrupt`]: https://docs.rs/mpc5744p

#![no_std]

/// Marks the function the startup code calls after initialising memory.
///
/// The function must have the signature `fn() -> !`. It is exported as
/// `main`, the symbol `startup.S` branches to.
pub use mpc5744p_rt_macros::entry;

/// Marks the handler of a core interrupt.
///
/// The function name selects the interrupt: `CriticalInput` (0x00),
/// `MachineCheck` (0x10), `DataStorage` (0x20), `InstructionStorage`
/// (0x30), `Alignment` (0x50), `Program` (0x60), `PerformanceMonitor`
/// (0x70), `Debug` (0x90), `EfpData` (0xA0) or `EfpRound` (0xB0). The
/// signature is `fn()`. The vector calls it through a trampoline that saves
/// the volatile registers and returns with `se_rfi`, `se_rfci` or
/// `se_rfmci`; interrupts without a handler loop at their vector forever.
pub use mpc5744p_rt_macros::exception;

/// Marks the handler of an INTC interrupt source.
///
/// Use it through the device crate (`use mpc5744p::interrupt;`), which
/// checks the name against `mpc5744p::Interrupt`. The signature is `fn()`;
/// `static mut` items at the start of the body become `&mut` references
/// owned by the handler.
pub use mpc5744p_rt_macros::interrupt;

/// What INTC vectors without a handler run: an endless loop, as the C
/// examples' `dummy`. A program can replace it by defining `DefaultHandler`.
#[doc(hidden)]
#[unsafe(no_mangle)]
pub unsafe extern "C" fn DefaultHandler_() -> ! {
    loop {
        core::hint::spin_loop();
    }
}

unsafe extern "C" {
    static __INTC_VECTOR_TABLE: u32;
    static __IVPR_VALUE: u32;
}

/// The address of the core interrupt table (`VTABLE`), the value IVPR must
/// hold for the vectors of this runtime to be used.
#[inline]
pub fn ivpr_value() -> u32 {
    (&raw const __IVPR_VALUE) as u32
}

/// The address of the INTC software vector table, the value `INTC_IACKR0`
/// must hold in software vector mode.
#[inline]
pub fn intc_vector_table() -> u32 {
    (&raw const __INTC_VECTOR_TABLE) as u32
}
