//! Single e200 instructions.
//!
//! The mnemonics are VLE (`se_`/`e_` forms) or the Book E X-form
//! instructions that VLE keeps. They are assembled by the e200/VLE LLVM
//! that generates the program's code at link time.

use core::arch::asm;

/// No operation (`se_nop`).
#[inline(always)]
pub fn nop() {
    unsafe { asm!("se_nop", options(nomem, nostack, preserves_flags)) }
}

/// Memory barrier (`mbar 0`): orders all prior loads and stores before any
/// later one, so a store to a peripheral has taken effect before code that
/// depends on it runs (the C examples' `mbar`).
#[inline(always)]
pub fn mbar() {
    unsafe { asm!("mbar 0", options(nostack, preserves_flags)) }
}

/// Memory synchronize (`msync`): waits until all prior memory accesses have
/// completed.
#[inline(always)]
pub fn msync() {
    unsafe { asm!("msync", options(nostack, preserves_flags)) }
}

/// Instruction synchronize (`se_isync`): discards prefetched instructions,
/// as required after changing the MSR or some SPRs.
#[inline(always)]
pub fn isync() {
    unsafe { asm!("se_isync", options(nostack, preserves_flags)) }
}

/// Wait for interrupt (`wait`): stops fetching until an interrupt is taken.
#[inline(always)]
pub fn wait() {
    unsafe { asm!("wait", options(nostack, preserves_flags)) }
}

/// Spins for `count` iterations of an empty counting loop.
///
/// This is the busy-wait of the NXP examples (`for (i = 0; i < count; i++);`).
/// They are built without optimisation, so their counter lives in memory and
/// every iteration loads and stores it; the counter here is volatile for the
/// same reason, which keeps the loop and its rough duration. The duration
/// still depends on the core clock and the flash wait states.
#[inline(never)]
pub fn delay(count: u32) {
    let mut i = 0u32;
    let p = &raw mut i;
    // SAFETY: `p` points at the local `i` for the whole loop.
    unsafe {
        while core::ptr::read_volatile(p) < count {
            core::ptr::write_volatile(p, core::ptr::read_volatile(p) + 1);
        }
    }
}
