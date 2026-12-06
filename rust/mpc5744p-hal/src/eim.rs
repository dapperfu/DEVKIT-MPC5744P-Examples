//! Error injection module (EIM, SVD block `EIM`): injects ECC errors into the
//! data that the error correction code (ECC) checks, to test the reaction to
//! an error.
//!
//! `EIMCR.GEIEN` is the global enable of the injection. `EICHEN.EICH0EN`
//! enables injection channel 0. `EICHD_WORD0` holds the check-bit mask
//! (`CHKBIT_MASK`, 8 bits), and `EICHD_WORD1` and `EICHD_WORD2` hold the data
//! masks of bytes 0 to 3 and 4 to 7 (`B0_3DATA_MASK`, `B4_7DATA_MASK`). A bit
//! set in a mask flips that bit of the data the ECC reads.
//!
//! The C examples do not use this block (the ECC example injects its errors
//! in another way), so there is no C reference.
//!
//! # Safety assumptions
//!
//! - Injection makes the ECC report an error and corrupts the value read
//!   back through the injected channel. It is a test facility. The application
//!   enables it only in a test build or in a diagnostic that restores the
//!   channel afterwards ([`Eim::disable`]).
//! - The masks are written while the channel is disabled, so the channel
//!   never sees a half-written mask.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! injection has not been exercised on a board from this crate.

use crate::bits::{set_field, with_bit};
use crate::pac;

/// `EIMCR.GEIEN`: the global enable of the injection.
pub const GEIEN: u32 = 1 << 0;
/// `EICHEN.EICH0EN`: the enable of injection channel 0.
pub const EICH0EN: u32 = 1 << 31;

/// The check-bit mask field of `EICHD_WORD0` (8 bits at 24).
const CHKBIT_SHIFT: u32 = 24;
const CHKBIT_WIDTH: u32 = 8;

// The SVD positions, checked at compile time.
const _: () = assert!(GEIEN == 1 && EICH0EN == 1 << 31);
const _: () = assert!(CHKBIT_SHIFT + CHKBIT_WIDTH == 32);

/// Errors of the error injection driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The check-bit mask does not fit its 8 bits.
    CheckBitsOutOfRange,
}

/// The `EICHD_WORD0` value for a check-bit mask, or `None` if it does not
/// fit 8 bits. The other bits of the word are zero.
pub const fn word0_value(check_bits: u32) -> Option<u32> {
    set_field(0, CHKBIT_SHIFT, CHKBIT_WIDTH, check_bits)
}

/// The error injection driver.
pub struct Eim {
    eim: pac::Eim,
}

impl Eim {
    /// Takes EIM. Its settings are left as they are.
    pub fn new(eim: pac::Eim) -> Self {
        Self { eim }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::eim::RegisterBlock {
        &self.eim
    }

    /// Releases EIM.
    pub fn free(self) -> pac::Eim {
        self.eim
    }

    /// Sets the global enable (`EIMCR.GEIEN`).
    pub fn set_global_enable(&mut self, on: bool) {
        self.eim.eimcr().modify(|r, w| w.set(with_bit(r.bits(), 0, on)));
    }

    /// Writes the injection masks of channel 0 and then enables it: the check
    /// bits (`EICHD_WORD0`), and the data masks of bytes 0 to 3 and 4 to 7
    /// (`EICHD_WORD1`, `EICHD_WORD2`). The channel is disabled while the
    /// masks are written.
    pub fn inject(&mut self, check_bits: u32, data_0_3: u32, data_4_7: u32) -> Result<(), Error> {
        let w0 = word0_value(check_bits).ok_or(Error::CheckBitsOutOfRange)?;
        self.eim.eichen().write(|w| w.set(0));
        self.eim.eichd_word0().write(|w| w.set(w0));
        self.eim.eichd_word1().write(|w| w.set(data_0_3));
        self.eim.eichd_word2().write(|w| w.set(data_4_7));
        self.eim.eichen().write(|w| w.set(EICH0EN));
        Ok(())
    }

    /// Disables injection channel 0 (`EICHEN.EICH0EN`), and clears the masks
    /// so that no data is corrupted once it is disabled.
    pub fn disable(&mut self) {
        self.eim.eichen().write(|w| w.set(0));
        self.eim.eichd_word0().write(|w| w.set(0));
        self.eim.eichd_word1().write(|w| w.set(0));
        self.eim.eichd_word2().write(|w| w.set(0));
    }

    /// Whether injection channel 0 is enabled.
    pub fn is_enabled(&self) -> bool {
        self.eim.eichen().read().bits() & EICH0EN != 0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn check_bits_are_the_top_byte() {
        assert_eq!(word0_value(0xFF), Some(0xFF00_0000));
        assert_eq!(word0_value(0x100), None);
    }

    #[test]
    fn enable_bits() {
        assert_eq!(GEIEN, 1);
        assert_eq!(set_field(0, 31, 1, 1), Some(EICH0EN));
    }
}
