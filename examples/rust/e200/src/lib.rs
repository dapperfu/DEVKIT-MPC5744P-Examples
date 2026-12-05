//! Low-level access to NXP e200 Power Architecture cores.
//!
//! This crate plays the role `cortex-m` plays for Arm cores: it gives access
//! to the core's registers and special instructions, independently of the
//! microcontroller the core sits in. It is written against the
//! e200z4251n3 of the MPC5744P (MPC5744P RM ch. 14 and 15, Table 7-2), which
//! executes VLE code only.
//!
//! - [`asm`]: barriers and other single instructions
//! - [`interrupt`]: masking of external input interrupts (MSR\[EE\])
//! - [`register`]: the machine state register and the special purpose
//!   registers
//!
//! With the `critical-section-single-core` feature the crate implements
//! [`critical-section`](https://docs.rs/critical-section) by masking
//! MSR\[EE\], which is sound on the MPC5744P because its second core only
//! runs in lockstep and never executes code of its own.

#![no_std]

pub mod asm;
#[cfg(feature = "critical-section-single-core")]
mod critical_section;
pub mod interrupt;
pub mod register;
