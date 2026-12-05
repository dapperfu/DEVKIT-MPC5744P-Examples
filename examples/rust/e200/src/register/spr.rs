//! Special purpose registers (MPC5744P RM Table 7-2).
//!
//! `mfspr`/`mtspr` encode the SPR number in the instruction, so it is a const
//! generic: `spr::read::<{ spr::PIR }>()`. Each register used by the
//! runtime, the HAL or the examples also has a named function.

use core::arch::asm;

/// Integer exception register.
pub const XER: u16 = 1;
/// Link register.
pub const LR: u16 = 8;
/// Count register.
pub const CTR: u16 = 9;
/// Save/restore register 0 (base class interrupts).
pub const SRR0: u16 = 26;
/// Save/restore register 1 (base class interrupts).
pub const SRR1: u16 = 27;
/// Critical save/restore register 0.
pub const CSRR0: u16 = 58;
/// Critical save/restore register 1.
pub const CSRR1: u16 = 59;
/// Data exception address register.
pub const DEAR: u16 = 61;
/// Exception syndrome register.
pub const ESR: u16 = 62;
/// Interrupt vector prefix register: bits 0:23 of every interrupt vector.
pub const IVPR: u16 = 63;
/// User SPR general 0.
pub const USPRG0: u16 = 256;
/// SPR general 0.
pub const SPRG0: u16 = 272;
/// SPR general 1.
pub const SPRG1: u16 = 273;
/// SPR general 2.
pub const SPRG2: u16 = 274;
/// SPR general 3.
pub const SPRG3: u16 = 275;
/// Processor ID register.
pub const PIR: u16 = 286;
/// Processor version register.
pub const PVR: u16 = 287;
/// SPE/embedded floating-point status and control register.
pub const SPEFSCR: u16 = 512;
/// L1 cache configuration register 0.
pub const L1CFG0: u16 = 515;
/// L1 cache configuration register 1.
pub const L1CFG1: u16 = 516;
/// Machine check save/restore register 0: where a machine check returns to.
pub const MCSRR0: u16 = 570;
/// Machine check save/restore register 1.
pub const MCSRR1: u16 = 571;
/// Machine check syndrome register (write 1 to clear).
pub const MCSR: u16 = 572;
/// Machine check address register.
pub const MCAR: u16 = 573;
/// Debug save/restore register 0.
pub const DSRR0: u16 = 574;
/// Debug save/restore register 1.
pub const DSRR1: u16 = 575;
/// Hardware implementation dependent register 0.
pub const HID0: u16 = 1008;
/// Hardware implementation dependent register 1.
pub const HID1: u16 = 1009;
/// L1 cache control and status register 0 (data cache).
pub const L1CSR0: u16 = 1010;
/// L1 cache control and status register 1 (instruction cache).
pub const L1CSR1: u16 = 1011;
/// Branch unit control and status register.
pub const BUCSR: u16 = 1013;
/// System version register.
pub const SVR: u16 = 1023;

/// Reads SPR number `N` (`mfspr`).
#[inline(always)]
pub fn read<const N: u16>() -> u32 {
    let r: u32;
    unsafe { asm!("mfspr {0}, {spr}", out(reg) r, spr = const N, options(nomem, nostack, preserves_flags)) };
    r
}

/// Writes SPR number `N` (`mtspr`).
///
/// # Safety
///
/// SPRs control interrupt vectors, caches, the branch unit and exception
/// state; a wrong value can make the core fetch from the wrong place.
#[inline(always)]
pub unsafe fn write<const N: u16>(value: u32) {
    unsafe { asm!("mtspr {spr}, {0}", in(reg) value, spr = const N, options(nostack, preserves_flags)) }
}

/// The processor ID (PIR).
#[inline(always)]
pub fn pir() -> u32 {
    read::<PIR>()
}

/// Sets the interrupt vector prefix (IVPR). On the e200z4251n3 every core
/// interrupt vectors to `IVPR[0:23]` plus a fixed offset (0x00 critical input
/// to 0xB0 EFP round), so the table must be 4 KiB aligned.
///
/// # Safety
///
/// `ivpr` must point at a valid core exception table.
#[inline(always)]
pub unsafe fn set_ivpr(ivpr: u32) {
    unsafe { write::<IVPR>(ivpr) }
}

/// The address a machine check returns to (MCSRR0).
#[inline(always)]
pub fn mcsrr0() -> u32 {
    read::<MCSRR0>()
}

/// Sets the address a machine check returns to (MCSRR0).
///
/// # Safety
///
/// Execution continues at `addr` when the machine check handler returns.
#[inline(always)]
pub unsafe fn set_mcsrr0(addr: u32) {
    unsafe { write::<MCSRR0>(addr) }
}

/// The machine check syndrome (MCSR).
#[inline(always)]
pub fn mcsr() -> u32 {
    read::<MCSR>()
}

/// Clears the machine check syndrome bits set in `mask` (MCSR is write 1 to
/// clear).
///
/// # Safety
///
/// With MSR\[ME\] set, a syndrome left set raises the machine check again;
/// clearing one that is still being handled loses it.
#[inline(always)]
pub unsafe fn clear_mcsr(mask: u32) {
    unsafe { write::<MCSR>(mask) }
}
