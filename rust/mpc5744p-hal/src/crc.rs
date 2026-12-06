//! Hardware CRC unit (CRC_0, SVD block `CRC_0`).
//!
//! The CRC unit computes a cyclic redundancy check of the 32-bit words
//! written to `INP`, with the polynomial and the bit and byte swapping of
//! `CFG`. The running result is in `OUTP`, which also takes the seed that the
//! computation starts from. `CSTAT` holds the status of the unit.
//!
//! The SVD names the fields but does not give the value of `CFG.POLYG` for
//! each polynomial, nor the meaning of `CSTAT`, so the polynomial value is
//! taken as the reference manual defines it, and the driver does not map it
//! to a polynomial name. The C examples do not use the CRC unit.
//!
//! # Safety assumptions
//!
//! - The CRC is an integrity check for the data it covers. A check value
//!   computed from data that was corrupted before it reached `INP` does not
//!   catch that corruption; the caller must compute it over the data as it
//!   is stored.
//! - Changing `CFG` in the middle of a computation changes the result, so
//!   [`Crc::configure`] is called between computations, after [`Crc::seed`].
//!
//! # Verification status
//!
//! The field positions are checked against the SVD and at compile time. The
//! CRC values are not checked against a reference here, because the
//! polynomial encodings are not in the SVD.

use crate::bits::{get_field, set_field, with_bit};
use crate::pac;

/// The settings of the CRC unit that [`Crc::configure`] writes to `CFG`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CrcConfig {
    /// Invert the input (`CFG.INV`).
    pub invert: bool,
    /// Swap the halves of the input word (`CFG.SWAP`).
    pub swap: bool,
    /// The polynomial (`CFG.POLYG`, 2 bits), as the reference manual defines
    /// the values.
    pub polynomial: u8,
    /// Swap the bits of each byte of the input (`CFG.SWAP_BITWISE`).
    pub swap_bitwise: bool,
    /// Swap the bytes of the input (`CFG.SWAP_BYTEWISE`).
    pub swap_bytewise: bool,
}

/// `CFG` value of `cfg`: `INV` 0, `SWAP` 1, `POLYG` 3:2, `SWAP_BITWISE` 4,
/// `SWAP_BYTEWISE` 5. `None` if `polynomial` does not fit its 2 bits.
pub const fn cfg_value(cfg: CrcConfig) -> Option<u32> {
    let w = with_bit(0, 0, cfg.invert);
    let w = with_bit(w, 1, cfg.swap);
    let w = match set_field(w, 2, 2, cfg.polynomial as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_bit(w, 4, cfg.swap_bitwise);
    Some(with_bit(w, 5, cfg.swap_bytewise))
}

/// The polynomial field of a `CFG` value.
pub const fn polynomial_of(cfg: u32) -> u8 {
    get_field(cfg, 2, 2) as u8
}

// The SVD positions, checked at compile time: INV@0, SWAP@1, POLYG@2+2,
// SWAP_BITWISE@4, SWAP_BYTEWISE@5.
const _: () = assert!(matches!(
    cfg_value(CrcConfig { invert: true, swap: false, polynomial: 0, swap_bitwise: false, swap_bytewise: false }),
    Some(1)
));
const _: () = assert!(matches!(
    cfg_value(CrcConfig { invert: false, swap: false, polynomial: 3, swap_bitwise: false, swap_bytewise: false }),
    Some(0xC)
));
const _: () = assert!(matches!(
    cfg_value(CrcConfig { invert: false, swap: false, polynomial: 4, swap_bitwise: false, swap_bytewise: false }),
    None
));

/// Errors of the CRC driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The polynomial does not fit its 2 bits.
    PolynomialOutOfRange,
}

/// The CRC unit driver.
pub struct Crc {
    crc: pac::Crc0,
}

impl Crc {
    /// Takes CRC_0. Its registers are left as they are.
    pub fn new(crc: pac::Crc0) -> Self {
        Self { crc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::crc_0::RegisterBlock {
        &self.crc
    }

    /// Releases CRC_0.
    pub fn free(self) -> pac::Crc0 {
        self.crc
    }

    /// Writes `CFG` (between computations, after [`Crc::seed`]).
    pub fn configure(&mut self, cfg: CrcConfig) -> Result<(), Error> {
        let value = cfg_value(cfg).ok_or(Error::PolynomialOutOfRange)?;
        self.crc.channel(0).cfg().write(|w| w.set(value));
        Ok(())
    }

    /// Starts a computation from `seed` (written to `OUTP`).
    pub fn seed(&mut self, seed: u32) {
        self.crc.channel(0).outp().write(|w| w.set(seed));
    }

    /// Feeds one 32-bit word (`INP`).
    pub fn feed(&mut self, word: u32) {
        self.crc.channel(0).inp().write(|w| w.set(word));
    }

    /// The result so far (`OUTP`).
    pub fn result(&self) -> u32 {
        self.crc.channel(0).outp().read().bits()
    }

    /// The status register (`CSTAT`).
    pub fn status(&self) -> u32 {
        self.crc.channel(0).cstat().read().bits()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cfg(polynomial: u8) -> CrcConfig {
        CrcConfig { invert: false, swap: false, polynomial, swap_bitwise: false, swap_bytewise: false }
    }

    #[test]
    fn polynomial_field() {
        assert_eq!(cfg_value(cfg(2)), Some(0x8));
        assert_eq!(polynomial_of(0x8), 2);
        assert_eq!(polynomial_of(0xFFFF_FFF3), 0);
    }

    #[test]
    fn swap_and_invert_bits() {
        let mut c = cfg(0);
        c.swap = true;
        c.swap_bytewise = true;
        assert_eq!(cfg_value(c), Some(0x22));
        c.swap_bitwise = true;
        assert_eq!(cfg_value(c), Some(0x32));
    }
}
