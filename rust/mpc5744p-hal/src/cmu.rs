//! Clock monitoring units (CMU_0 to CMU_4, SVD blocks `CMU_0` to `CMU_4`).
//!
//! A CMU measures the frequency of a monitored clock against a reference
//! clock. `CSR` enables it (`CME`), selects the reference and the clock
//! (`RCDIV`, `CKSEL1`) and the safe mode (`SFM`). `HFREFR` and `LFREFR` are
//! the high and low frequency limits in reference clock counts (12 bits
//! each), and `FDR` is the frequency deviation (20 bits). `MDR` holds the last
//! measurement. `ISR` holds the flags: the oscillator loss of reference
//! (`OLRI`), the frequency below the low limit (`FLLI`) and above the high
//! limit (`FHHI`), each cleared by writing 1.
//!
//! The SVD names the fields only: the meaning of each value of `RCDIV` and
//! `CKSEL1` comes from the reference manual, and the driver takes them as
//! they are.
//!
//! # Safety assumptions
//!
//! - A monitor that is not enabled detects nothing. The application enables
//!   each CMU that guards a clock it depends on, and checks `ISR` when it
//!   acts on the clock.
//! - `SFM` (safe mode) is the reaction the reference manual gives to a
//!   detected failure; the driver only sets it and never clears it.
//! - Limits and the deviation are written only while the CMU is disabled,
//!   so the monitor never compares against a half-written window.
//!
//! # Verification status
//!
//! The field positions are checked against the SVD and at compile time. The
//! monitors have not been run on a board from this crate.

use crate::bits::{get_field, set_field, with_bit};
use crate::pac;
use core::ops::Deref;

/// A CMU instance (CMU_0 to CMU_4 share the register layout).
pub trait Instance: Deref<Target = pac::cmu_0::RegisterBlock> {}
impl Instance for pac::Cmu0 {}
impl Instance for pac::Cmu1 {}
impl Instance for pac::Cmu2 {}
impl Instance for pac::Cmu3 {}
impl Instance for pac::Cmu4 {}

/// `ISR.OLRI`: oscillator loss of the reference clock.
pub const OLRI: u32 = 1 << 0;
/// `ISR.FLLI`: the frequency is below the low limit.
pub const FLLI: u32 = 1 << 1;
/// `ISR.FHHI`: the frequency is above the high limit.
pub const FHHI: u32 = 1 << 2;

/// The settings that [`Cmu::configure`] writes to `CSR`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CmuConfig {
    /// The reference clock divider (`RCDIV`, 2 bits).
    pub reference_divider: u8,
    /// The clock select (`CKSEL1`, 2 bits).
    pub clock_select: u8,
    /// The safe mode (`SFM`).
    pub safe_mode: bool,
}

/// `CSR` value of `cfg` with `CME` (bit 0) set to `enable`: `RCDIV` 2:1,
/// `CKSEL1` 9:8, `SFM` 23. `None` if a field does not fit.
pub const fn csr_value(cfg: CmuConfig, enable: bool) -> Option<u32> {
    let w = with_bit(0, 0, enable);
    let w = match set_field(w, 1, 2, cfg.reference_divider as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 8, 2, cfg.clock_select as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 23, cfg.safe_mode))
}

// The SVD positions, checked at compile time: CME@0, RCDIV@1+2, CKSEL1@8+2,
// SFM@23.
const _: () = assert!(
    csr_value(CmuConfig { reference_divider: 3, clock_select: 2, safe_mode: true }, true)
        .unwrap()
        == 0x0080_0207
);
const _: () = assert!(matches!(
    csr_value(CmuConfig { reference_divider: 4, clock_select: 0, safe_mode: false }, false),
    None
));

/// Errors of the CMU driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// The CMU is enabled, so the limits cannot change.
    Enabled,
}

/// The clock monitoring unit driver.
pub struct Cmu<C> {
    cmu: C,
}

impl<C: Instance> Cmu<C> {
    /// Takes a CMU. It is left disabled or enabled as it is.
    pub fn new(cmu: C) -> Self {
        Self { cmu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::cmu_0::RegisterBlock {
        &self.cmu
    }

    /// Releases the CMU.
    pub fn free(self) -> C {
        self.cmu
    }

    /// Whether the monitor is enabled (`CSR.CME`).
    pub fn is_enabled(&self) -> bool {
        self.cmu.csr().read().bits() & 1 != 0
    }

    /// Writes the settings of `cfg` with the enable as given. The enable
    /// bit is written with them, so a monitor already running is restarted
    /// by the write with `enable` set.
    pub fn configure(&mut self, cfg: CmuConfig, enable: bool) -> Result<(), Error> {
        let csr = csr_value(cfg, enable).ok_or(Error::FieldOutOfRange)?;
        self.cmu.csr().write(|w| w.set(csr));
        Ok(())
    }

    /// Sets the high and low frequency limits (`HFREFR`, `LFREFR`), 12 bits
    /// each. Only while the monitor is disabled.
    pub fn set_limits(&mut self, high: u16, low: u16) -> Result<(), Error> {
        if self.is_enabled() {
            return Err(Error::Enabled);
        }
        if high > 0xFFF || low > 0xFFF {
            return Err(Error::FieldOutOfRange);
        }
        self.cmu.hfrefr().write(|w| w.set(high as u32));
        self.cmu.lfrefr().write(|w| w.set(low as u32));
        Ok(())
    }

    /// Sets the frequency deviation (`FDR`, 20 bits). Only while the monitor
    /// is disabled.
    pub fn set_deviation(&mut self, deviation: u32) -> Result<(), Error> {
        if self.is_enabled() {
            return Err(Error::Enabled);
        }
        if deviation > 0xF_FFFF {
            return Err(Error::FieldOutOfRange);
        }
        self.cmu.fdr().write(|w| w.set(deviation));
        Ok(())
    }

    /// The last measurement (`MDR`, 20 bits).
    pub fn measurement(&self) -> u32 {
        get_field(self.cmu.mdr().read().bits(), 0, 20)
    }

    /// The flags that are set (`ISR`: [`OLRI`], [`FLLI`], [`FHHI`]).
    pub fn flags(&self) -> u32 {
        self.cmu.isr().read().bits() & (OLRI | FLLI | FHHI)
    }

    /// Clears the flags that are set in `mask` (write 1 to clear).
    pub fn clear_flags(&mut self, mask: u32) {
        self.cmu.isr().write(|w| w.set(mask & (OLRI | FLLI | FHHI)));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn csr_fields() {
        let cfg = CmuConfig { reference_divider: 1, clock_select: 0, safe_mode: false };
        assert_eq!(csr_value(cfg, false), Some(0x2));
        assert_eq!(csr_value(cfg, true), Some(0x3));
        let cfg = CmuConfig { reference_divider: 0, clock_select: 3, safe_mode: true };
        assert_eq!(csr_value(cfg, true), Some(0x0080_0301));
        let bad = CmuConfig { reference_divider: 0, clock_select: 4, safe_mode: false };
        assert_eq!(csr_value(bad, true), None);
    }

    #[test]
    fn flag_bits() {
        assert_eq!(OLRI | FLLI | FHHI, 0x7);
    }
}
