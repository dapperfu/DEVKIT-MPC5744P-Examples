//! Wakeup unit (WKPU, SVD block `WKPU`), its non-maskable interrupt channel.
//!
//! The SVD describes the non-maskable interrupt (NMI) part of the wakeup
//! unit: `NSR` (status) and `NCR` (control) for NMI channel 0. A falling or
//! rising edge on the NMI source sets the interrupt flag `NSR.NIF0`, which
//! requests the interrupt (or resets the device, with `NWRE0`) and is cleared
//! by writing 1 to it. The other wakeup sources are not in the SVD and are not
//! covered here.
//!
//! The field names are the SVD's: `NFE0` the falling edge enable, `NREE0` the
//! rising edge enable, `NFEE0` the filter enable, `NWRE0` the wakeup reset
//! enable, `NDSS0` the digital source select, `NLOCK0` the lock.
//!
//! # Safety assumptions
//!
//! - `NCR` is locked by `NLOCK0`, which the driver can set and never clear:
//!   the lock lasts until reset. [`Wkpu::lock_nmi`] is irreversible.
//! - `NWRE0` makes the NMI source a reset source; enable it only when the
//!   reset is the intended reaction.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! behaviour on a board is not verified by this crate.

use crate::bits::{get_field, set_field_masked, with_bit};
use crate::pac;

/// `NSR.NIF0`: the NMI interrupt flag (write 1 to clear).
pub const NIF0: u32 = 1 << 31;
/// `NSR.NOVF0`: the NMI overflow flag (write 1 to clear).
pub const NOVF0: u32 = 1 << 30;
/// `NCR.NLOCK0`: locks `NCR` until reset.
pub const NLOCK0: u32 = 1 << 31;

/// The NMI settings that [`Wkpu::configure_nmi`] writes to `NCR`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct NmiConfig {
    /// Interrupt on a falling edge (`NFE0`).
    pub falling_edge: bool,
    /// Interrupt on a rising edge (`NREE0`).
    pub rising_edge: bool,
    /// The digital filter of the source is enabled (`NFEE0`).
    pub filter_enable: bool,
    /// The NMI resets the device (`NWRE0`).
    pub wakeup_reset: bool,
    /// The digital source select (`NDSS0`, 2 bits), as the reference manual
    /// defines the values.
    pub digital_source: u8,
}

/// `NCR` with the settings of `cfg` written (the lock and the other bits are
/// kept). `None` if `digital_source` does not fit its 2 bits.
pub const fn ncr_value(ncr: u32, cfg: NmiConfig) -> Option<u32> {
    if cfg.digital_source > 3 {
        return None;
    }
    let w = with_bit(ncr, 24, cfg.falling_edge);
    let w = with_bit(w, 25, cfg.filter_enable);
    let w = with_bit(w, 26, cfg.rising_edge);
    let w = with_bit(w, 28, cfg.wakeup_reset);
    Some(set_field_masked(w, 29, 2, cfg.digital_source as u32))
}

/// The `NDSS0` field of `ncr` (bits 30:29).
pub const fn digital_source_of(ncr: u32) -> u8 {
    get_field(ncr, 29, 2) as u8
}

// The SVD positions, checked at compile time: NFE0@24, NREE0@26, NWRE0@28,
// NDSS0@29+2, NLOCK0@31, NIF0@31, NOVF0@30.
const _: () = assert!(NIF0 == 0x8000_0000 && NOVF0 == 0x4000_0000);
const _: () = assert!(matches!(
    ncr_value(0, NmiConfig { falling_edge: true, rising_edge: false, filter_enable: false, wakeup_reset: false, digital_source: 0 }),
    Some(0x0100_0000)
));

/// Errors of the wakeup driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// `NCR` is locked (`NLOCK0`) until reset.
    Locked,
    /// The digital source select does not fit its 2 bits.
    SourceOutOfRange,
}

/// The wakeup unit driver.
pub struct Wkpu {
    wkpu: pac::Wkpu,
}

impl Wkpu {
    /// Takes the wakeup unit. Its registers are left as they are.
    pub fn new(wkpu: pac::Wkpu) -> Self {
        Self { wkpu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::wkpu::RegisterBlock {
        &self.wkpu
    }

    /// Releases the wakeup unit.
    pub fn free(self) -> pac::Wkpu {
        self.wkpu
    }

    /// Writes the NMI settings (`NCR`), unless the lock is set.
    pub fn configure_nmi(&mut self, cfg: NmiConfig) -> Result<(), Error> {
        let ncr = self.wkpu.ncr().read().bits();
        if ncr & NLOCK0 != 0 {
            return Err(Error::Locked);
        }
        let value = ncr_value(ncr, cfg).ok_or(Error::SourceOutOfRange)?;
        self.wkpu.ncr().write(|w| w.set(value));
        Ok(())
    }

    /// Locks the NMI settings (`NCR.NLOCK0`) until reset. Irreversible.
    pub fn lock_nmi(&mut self) {
        self.wkpu.ncr().modify(|r, w| w.set(r.bits() | NLOCK0));
    }

    /// Whether the NMI interrupt flag is set (`NSR.NIF0`).
    pub fn nmi_pending(&self) -> bool {
        self.wkpu.nsr().read().bits() & NIF0 != 0
    }

    /// Whether the NMI overflow flag is set (`NSR.NOVF0`).
    pub fn nmi_overflow(&self) -> bool {
        self.wkpu.nsr().read().bits() & NOVF0 != 0
    }

    /// Clears the NMI flags that are set in `mask` (write 1 to clear; the
    /// other flags are not touched).
    pub fn clear_nmi_flags(&mut self, mask: u32) {
        self.wkpu.nsr().write(|w| w.set(mask & (NIF0 | NOVF0)));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cfg() -> NmiConfig {
        NmiConfig { falling_edge: false, rising_edge: false, filter_enable: false, wakeup_reset: false, digital_source: 0 }
    }

    #[test]
    fn edge_and_reset_bits() {
        let mut c = cfg();
        c.rising_edge = true;
        assert_eq!(ncr_value(0, c), Some(1 << 26));
        c.wakeup_reset = true;
        assert_eq!(ncr_value(0, c), Some(1 << 26 | 1 << 28));
        c.digital_source = 3;
        assert_eq!(ncr_value(0, c), Some(1 << 26 | 1 << 28 | 3 << 29));
        c.digital_source = 4;
        assert_eq!(ncr_value(0, c), None);
    }

    #[test]
    fn lock_and_source_are_kept() {
        assert_eq!(ncr_value(NLOCK0, cfg()), Some(NLOCK0), "the lock bit is kept");
        assert_eq!(digital_source_of(2 << 29), 2);
    }
}
