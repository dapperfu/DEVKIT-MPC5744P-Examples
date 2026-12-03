//! Interrupt controller (INTC_0, MPC5744P RM ch. 21) in software vector mode.
//!
//! Every interrupt source has a priority select register `PSR[n]` (n = the
//! INTC vector, [`Interrupt`]): which core it goes to (`PRC_SELN0`, the
//! single core here) and its priority `PRIN` (0 masks it; 1 to 31). The INTC
//! raises the core's external input when a source's priority is above the
//! current priority `CPR0`.
//!
//! In software vector mode the external input handler of `mpc5744p-rt` reads
//! `IACKR0`, which then holds the address of the source's entry in the INTC
//! vector table, calls that entry and writes `EOIR0`. [`Intc::init`] sets
//! this up as the C examples' `xcptn_xmpl()` does.
//!
//! `SSCIR[0..15]` are software settable interrupt sources.

use crate::pac;
use crate::pac::Interrupt;

/// A `PSR` value routing a source to the core with priority `prio`
/// (`0x8000 | prio`, the C examples' `INTC_0.PSR[n].R = 0x800A` style).
pub const fn psr_core0(prio: u8) -> u16 {
    0x8000 | (prio as u16 & 0x1F)
}

/// The INTC driver.
pub struct Intc {
    intc: pac::Intc0,
}

impl Intc {
    /// Takes INTC_0.
    pub fn new(intc: pac::Intc0) -> Self {
        Self { intc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::intc_0::RegisterBlock {
        &self.intc
    }

    /// Releases INTC_0.
    pub fn free(self) -> pac::Intc0 {
        self.intc
    }

    /// The C examples' `xcptn_xmpl()`, with the vector tables of
    /// `mpc5744p-rt`: IVPR = VTABLE, software vector mode (`BCR = 0`), read
    /// `IACKR0` then set it to the INTC vector table, `CPR0 = 0`, and
    /// external interrupts enabled (`wrteei 1`).
    ///
    /// # Safety
    ///
    /// Enables interrupts: handlers may run from here on, so this must not
    /// be called inside a critical section, and data shared with handlers
    /// must already be protected.
    #[cfg(feature = "rt")]
    pub unsafe fn init(&mut self) {
        // SAFETY: the addresses are the runtime's tables; the caller vouches
        // for enabling interrupts.
        unsafe { self.init_with(mpc5744p_rt::ivpr_value(), mpc5744p_rt::intc_vector_table()) }
    }

    /// [`Intc::init`] with explicit table addresses.
    ///
    /// # Safety
    ///
    /// `ivpr` must be a 4 KiB aligned core interrupt table whose external
    /// input entry handles INTC software vector mode, and `table` a 4 KiB
    /// aligned INTC vector table; interrupts are enabled on return.
    pub unsafe fn init_with(&mut self, ivpr: u32, table: u32) {
        // SetIVPR()
        unsafe { e200::register::spr::set_ivpr(ivpr) };
        // InitINTC(): software vector mode, then the vector table base.
        self.intc.bcr().write(|w| w.set(0));
        let _ = self.intc.iackr0().read().bits();
        self.intc.iackr0().write(|w| w.set(table));
        // enableIrq(): current priority 0, external input enabled.
        self.intc.cpr0().write(|w| w.set(0));
        unsafe { e200::interrupt::enable() };
    }

    /// Writes the priority select register of a source (`PSR[n].R = psr`);
    /// see [`psr_core0`].
    pub fn set_psr(&mut self, irq: Interrupt, psr: u16) {
        self.intc.psr(irq.number() as usize).write(|w| w.set(psr));
    }

    /// Routes a source to the core with priority `prio` (1 to 31; 0
    /// disables it).
    pub fn enable(&mut self, irq: Interrupt, prio: u8) {
        self.set_psr(irq, psr_core0(prio));
    }

    /// Sets the current priority of the core (`CPR0`).
    pub fn set_current_priority(&mut self, prio: u8) {
        self.intc.cpr0().write(|w| w.set(prio as u32 & 0x1F));
    }

    /// Raises software interrupt `n` (`SSCIR[n].B.SET = 1`; source
    /// `Interrupt::INTC_SSCIRn`).
    pub fn set_software_interrupt(&mut self, n: usize) {
        self.intc.sscir(n).modify(|_, w| w.set_().set_bit());
    }

    /// Clears software interrupt `n` (`SSCIR[n].B.CLR = 1`).
    pub fn clear_software_interrupt(&mut self, n: usize) {
        self.intc.sscir(n).modify(|_, w| w.clr().set_bit());
    }
}
