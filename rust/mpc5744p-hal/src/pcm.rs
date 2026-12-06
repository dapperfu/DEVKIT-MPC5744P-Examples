//! Platform configuration module (PCM, SVD block `PCM`): the bus error
//! enables of the internal AHB.
//!
//! `IAHB_BE1`, `IAHB_BE2` and `IAHB_BE3` enable the reporting of bus errors
//! on the internal AHB: the write error (`BWE`), the read error (`BRE`) and,
//! in `IAHB_BE3`, the prefetch error (`PRE`), for each of the two bus
//! sides (`_A` and `_B`) that `IAHB_BE3` names. The SVD gives the bit names
//! and positions; what each error does is set by the reference manual and
//! the FCCU configuration, not by this register.
//!
//! The C examples do not use this block (it is only in the device header),
//! so there is no C reference.
//!
//! # Safety assumptions
//!
//! - An error whose enable is clear is not reported. The application enables
//!   the errors its safety concept relies on, and the driver never clears an
//!   enable that the caller did not name.
//! - Each register is changed with a read-modify-write of the named bits
//!   only, so the enables of the other bus errors keep their values.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! error reporting has not been exercised on a board from this crate.

use crate::bits::with_mask;
use crate::pac;

/// `IAHB_BE1.BWE`: write error enable.
pub const BE1_BWE: u32 = 1 << 16;
/// `IAHB_BE1.BRE`: read error enable.
pub const BE1_BRE: u32 = 1 << 17;
/// Every bit of `IAHB_BE1`.
pub const BE1_BITS: u32 = BE1_BWE | BE1_BRE;

/// `IAHB_BE2.BWE`: write error enable.
pub const BE2_BWE: u32 = 1 << 8;
/// `IAHB_BE2.BRE`: read error enable.
pub const BE2_BRE: u32 = 1 << 9;
/// Every bit of `IAHB_BE2`.
pub const BE2_BITS: u32 = BE2_BWE | BE2_BRE;

/// `IAHB_BE3.BWE_A`: write error enable, side A.
pub const BE3_BWE_A: u32 = 1 << 0;
/// `IAHB_BE3.BRE_A`: read error enable, side A.
pub const BE3_BRE_A: u32 = 1 << 1;
/// `IAHB_BE3.PRE_A`: prefetch error enable, side A.
pub const BE3_PRE_A: u32 = 1 << 2;
/// `IAHB_BE3.BWE_B`: write error enable, side B.
pub const BE3_BWE_B: u32 = 1 << 8;
/// `IAHB_BE3.BRE_B`: read error enable, side B.
pub const BE3_BRE_B: u32 = 1 << 9;
/// `IAHB_BE3.PRE_B`: prefetch error enable, side B.
pub const BE3_PRE_B: u32 = 1 << 10;
/// Every bit of `IAHB_BE3`.
pub const BE3_BITS: u32 = BE3_BWE_A | BE3_BRE_A | BE3_PRE_A | BE3_BWE_B | BE3_BRE_B | BE3_PRE_B;

// The SVD positions, checked at compile time.
const _: () = assert!(BE1_BWE == 0x1_0000 && BE1_BRE == 0x2_0000);
const _: () = assert!(BE2_BWE == 0x100 && BE2_BRE == 0x200);
const _: () = assert!(BE3_PRE_B == 0x400 && BE3_BWE_A == 1);

/// Errors of the platform configuration driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The mask names a bit that the register does not have.
    UnknownBit,
}

/// The platform configuration module driver.
pub struct Pcm {
    pcm: pac::Pcm,
}

impl Pcm {
    /// Takes PCM. Its settings are left as they are.
    pub fn new(pcm: pac::Pcm) -> Self {
        Self { pcm }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::pcm::RegisterBlock {
        &self.pcm
    }

    /// Releases PCM.
    pub fn free(self) -> pac::Pcm {
        self.pcm
    }

    /// Sets (`on` = true) or clears the bus error enables in `mask` of
    /// `IAHB_BE1`.
    pub fn set_iahb_be1(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        if mask & !BE1_BITS != 0 {
            return Err(Error::UnknownBit);
        }
        self.pcm.iahb_be1().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        Ok(())
    }

    /// Sets (`on` = true) or clears the bus error enables in `mask` of
    /// `IAHB_BE2`.
    pub fn set_iahb_be2(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        if mask & !BE2_BITS != 0 {
            return Err(Error::UnknownBit);
        }
        self.pcm.iahb_be2().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        Ok(())
    }

    /// Sets (`on` = true) or clears the bus error enables in `mask` of
    /// `IAHB_BE3`.
    pub fn set_iahb_be3(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        if mask & !BE3_BITS != 0 {
            return Err(Error::UnknownBit);
        }
        self.pcm.iahb_be3().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        Ok(())
    }

    /// The enables of `IAHB_BE1` that are set.
    pub fn iahb_be1(&self) -> u32 {
        self.pcm.iahb_be1().read().bits() & BE1_BITS
    }

    /// The enables of `IAHB_BE2` that are set.
    pub fn iahb_be2(&self) -> u32 {
        self.pcm.iahb_be2().read().bits() & BE2_BITS
    }

    /// The enables of `IAHB_BE3` that are set.
    pub fn iahb_be3(&self) -> u32 {
        self.pcm.iahb_be3().read().bits() & BE3_BITS
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn enable_groups_do_not_overlap_within_a_register() {
        assert_eq!(BE1_BITS.count_ones(), 2);
        assert_eq!(BE2_BITS.count_ones(), 2);
        assert_eq!(BE3_BITS.count_ones(), 6);
        assert_eq!(BE3_BITS, 0x707);
    }
}
