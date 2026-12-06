//! Masking of external input interrupts.
//!
//! External input (IVOR4, offset 0x40 from IVPR) is the interrupt the INTC
//! raises; MSR\[EE\] masks it. Critical input, machine check and debug
//! interrupts have their own enable bits ([`crate::register::msr`]).

use core::arch::asm;

use crate::register::msr;

/// Enables external input interrupts (`wrteei 1`).
///
/// # Safety
///
/// Interrupt handlers may run from the next instruction on; data they share
/// with the caller must be protected (for example by a critical section).
#[inline(always)]
pub unsafe fn enable() {
    unsafe { asm!("wrteei 1", options(nostack, preserves_flags)) }
}

/// Disables external input interrupts (`wrteei 0`).
#[inline(always)]
pub fn disable() {
    unsafe { asm!("wrteei 0", options(nostack, preserves_flags)) }
}

/// Whether external input interrupts are enabled (MSR\[EE\]).
#[inline(always)]
pub fn is_enabled() -> bool {
    msr::read().ee()
}

/// Runs `f` with external input interrupts masked, then restores MSR\[EE\]
/// to what it was.
#[inline]
pub fn free<F, R>(f: F) -> R
where
    F: FnOnce() -> R,
{
    let was_enabled = is_enabled();
    disable();
    let r = f();
    if was_enabled {
        unsafe { enable() }
    }
    r
}
