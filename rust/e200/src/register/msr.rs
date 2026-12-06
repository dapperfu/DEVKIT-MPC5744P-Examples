//! Machine State Register (MPC5744P RM 15.3; e200z4 RM 2.2.1).

use core::arch::asm;

/// A value of the MSR.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Msr(pub u32);

impl Msr {
    /// SPE/embedded floating-point APU available.
    pub const SPV: u32 = 1 << 25;
    /// Wait state enable.
    pub const WE: u32 = 1 << 18;
    /// Critical interrupt enable.
    pub const CE: u32 = 1 << 17;
    /// External input interrupt enable.
    pub const EE: u32 = 1 << 15;
    /// Problem (user) state.
    pub const PR: u32 = 1 << 14;
    /// Machine check enable.
    pub const ME: u32 = 1 << 12;
    /// Debug interrupt enable.
    pub const DE: u32 = 1 << 9;
    /// Instruction address space.
    pub const IS: u32 = 1 << 5;
    /// Data address space.
    pub const DS: u32 = 1 << 4;
    /// Recoverable interrupt.
    pub const RI: u32 = 1 << 1;

    /// The raw value.
    #[inline(always)]
    pub const fn bits(self) -> u32 {
        self.0
    }

    /// External input interrupts enabled.
    #[inline(always)]
    pub const fn ee(self) -> bool {
        self.0 & Self::EE != 0
    }

    /// Machine check interrupts enabled.
    #[inline(always)]
    pub const fn me(self) -> bool {
        self.0 & Self::ME != 0
    }

    /// Critical interrupts enabled.
    #[inline(always)]
    pub const fn ce(self) -> bool {
        self.0 & Self::CE != 0
    }
}

/// Reads the MSR (`mfmsr`).
#[inline(always)]
pub fn read() -> Msr {
    let r: u32;
    unsafe { asm!("mfmsr {0}", out(reg) r, options(nomem, nostack, preserves_flags)) };
    Msr(r)
}

/// Writes the MSR (`mtmsr`).
///
/// # Safety
///
/// Changes interrupt enables, the address spaces and the privilege level.
#[inline(always)]
pub unsafe fn write(msr: Msr) {
    unsafe { asm!("mtmsr {0}", in(reg) msr.0, options(nostack, preserves_flags)) }
}

/// Sets the given MSR bits, leaving the others (read-modify-write).
///
/// # Safety
///
/// See [`write`].
#[inline(always)]
pub unsafe fn set(bits: u32) {
    unsafe { write(Msr(read().0 | bits)) }
}

/// Clears the given MSR bits, leaving the others (read-modify-write).
///
/// # Safety
///
/// See [`write`].
#[inline(always)]
pub unsafe fn clear(bits: u32) {
    unsafe { write(Msr(read().0 & !bits)) }
}
