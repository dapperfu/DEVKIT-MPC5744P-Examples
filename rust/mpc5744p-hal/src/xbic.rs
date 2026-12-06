//! Crossbar integrity checker (XBIC, SVD block `XBIC`).
//!
//! The XBIC checks the transfers of the crossbar (XBAR, see [`crate::xbar`])
//! between the masters and the slaves, for the masters and slaves it is
//! told to check. A failed check sets the error status: the syndrome, the
//! logical master and the physical slave of the transfer, and the address in
//! [`Xbic::error_address`]. The error injection register `EIR` makes the XBIC
//! report an error for a chosen master, slave and syndrome, which is how the
//! C example `XBIC_DMA_MPC5744P` tests the checker.
//!
//! The C example uses:
//!
//! - `MCR`: slave port 2 (`SE2`, the SRAM) and logical master 2 (`ME2`, the
//!   DMA) are checked;
//! - `EIR = 0x220F` (syndrome 0x0F, master 2, slave 2) and then `EIR.EIE = 1`;
//! - `ESR` for the syndrome, master and slave, and `EAR` for the address.
//!
//! The bit positions of `MCR` are LSB-0 in the SVD: logical master `n` is
//! `ME[n]` at bit `23 - n`, slave port `n` is `SE[n]` at bit `31 - n`.
//!
//! # Safety assumptions
//!
//! - The XBIC checks only the masters and slaves enabled in `MCR`. An
//!   unchecked transfer is not reported, so the application must enable the
//!   masters and slaves it relies on.
//! - Error injection (`EIR.EIE`) makes the crossbar report an error on
//!   purpose. Enable it only in a test, never while the application relies on
//!   the transfers it would corrupt, and disable it (`set_error_injection`
//!   with `injection = false`) afterwards.
//! - The XBIC error status is not cleared by this driver, because the
//!   reference manual's clear sequence is not part of the SVD; the
//!   application reads `ESR` and `EAR` after each error.
//!
//! # Verification status
//!
//! The field positions are checked against the SVD. The C example's `EIR`
//! value is checked at compile time. The XBIC has not been run on a board
//! from this crate.

use crate::bits::{get_field, set_field, with_bit};
use crate::pac;

/// Highest logical master number (`ME0`..`ME7`).
pub const MAX_MASTER: u8 = 7;
/// Highest slave port number (`SE0`..`SE7`).
pub const MAX_SLAVE: u8 = 7;

/// `MCR` bit of logical master `master` (`ME[master]`, bit `23 - master`).
pub const fn master_enable_bit(master: u8) -> Option<u32> {
    if master > MAX_MASTER {
        None
    } else {
        Some(1 << (23 - master as u32))
    }
}

/// `MCR` bit of slave port `slave` (`SE[slave]`, bit `31 - slave`).
pub const fn slave_enable_bit(slave: u8) -> Option<u32> {
    if slave > MAX_SLAVE {
        None
    } else {
        Some(1 << (31 - slave as u32))
    }
}

/// The `EIR` value for error injection on `syndrome`, `master` and `slave`
/// with `EIE` (bit 31) set when `injection` is true.
pub const fn eir_value(syndrome: u8, master: u8, slave: u8, injection: bool) -> Option<u32> {
    // SYN@0+8, MST@8+4, SLV@12+3, EIE@31+1
    let w = match set_field(0, 0, 8, syndrome as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 8, 4, master as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 12, 3, slave as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 31, injection))
}

/// The error status read from `ESR` and `EAR`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ErrorStatus {
    /// The error syndrome (`ESR[SYN]`).
    pub syndrome: u8,
    /// The logical master of the transfer (`ESR[MST]`).
    pub master: u8,
    /// The physical slave port of the transfer (`ESR[SLV]`).
    pub slave: u8,
    /// The status is valid (`ESR[VLD]`).
    pub valid: bool,
}

impl ErrorStatus {
    /// Decodes an `ESR` value.
    pub const fn from_esr(esr: u32) -> Self {
        Self {
            syndrome: get_field(esr, 0, 8) as u8,
            master: get_field(esr, 8, 4) as u8,
            slave: get_field(esr, 12, 3) as u8,
            valid: esr & (1 << 31) != 0,
        }
    }
}

/// Errors of the XBIC driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The master number is not below 8.
    MasterOutOfRange,
    /// The slave port number is not below 8.
    SlaveOutOfRange,
    /// The syndrome, master or slave does not fit its field.
    FieldOutOfRange,
}

/// The XBIC driver.
pub struct Xbic {
    xbic: pac::Xbic,
}

impl Xbic {
    /// Takes the XBIC. Its checks are as the reset value leaves them
    /// (none enabled).
    pub fn new(xbic: pac::Xbic) -> Self {
        Self { xbic }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::xbic::RegisterBlock {
        &self.xbic
    }

    /// Releases the XBIC.
    pub fn free(self) -> pac::Xbic {
        self.xbic
    }

    /// Enables or disables the check of logical master `master` (`MCR.ME`).
    pub fn check_master(&mut self, master: u8, on: bool) -> Result<(), Error> {
        let bit = master_enable_bit(master).ok_or(Error::MasterOutOfRange)?;
        self.xbic.mcr().modify(|r, w| w.set(with_bit(r.bits(), bit.trailing_zeros(), on)));
        Ok(())
    }

    /// Enables or disables the check of slave port `slave` (`MCR.SE`).
    pub fn check_slave(&mut self, slave: u8, on: bool) -> Result<(), Error> {
        let bit = slave_enable_bit(slave).ok_or(Error::SlaveOutOfRange)?;
        self.xbic.mcr().modify(|r, w| w.set(with_bit(r.bits(), bit.trailing_zeros(), on)));
        Ok(())
    }

    /// Writes the error injection register: the error for `syndrome`,
    /// `master` and `slave`, then `EIR.EIE = injection` as the C example
    /// does in two writes. See the module's safety notes.
    pub fn set_error_injection(
        &mut self,
        syndrome: u8,
        master: u8,
        slave: u8,
        injection: bool,
    ) -> Result<(), Error> {
        if master > MAX_MASTER {
            return Err(Error::MasterOutOfRange);
        }
        if slave > MAX_SLAVE {
            return Err(Error::SlaveOutOfRange);
        }
        let eir = eir_value(syndrome, master, slave, false).ok_or(Error::FieldOutOfRange)?;
        self.xbic.eir().write(|w| w.set(eir));
        if injection {
            self.xbic.eir().modify(|r, w| w.set(with_bit(r.bits(), 31, true)));
        }
        Ok(())
    }

    /// The error status (`ESR`).
    pub fn error_status(&self) -> ErrorStatus {
        ErrorStatus::from_esr(self.xbic.esr().read().bits())
    }

    /// The address of the transfer that failed (`EAR`).
    pub fn error_address(&self) -> u32 {
        self.xbic.ear().read().bits()
    }
}

// The C example's injection value, checked at compile time: SYN 0x0F,
// MST 2 (bits 11:8), SLV 2 (bits 14:12).
const _: () = assert!(matches!(eir_value(0x0F, 2, 2, false), Some(0x0000_220F)));
const _: () = assert!(matches!(eir_value(0x0F, 2, 2, true), Some(0x8000_220F)));
// Logical master 2 is ME2 at bit 21; slave port 2 is SE2 at bit 29.
const _: () = assert!(matches!(master_enable_bit(2), Some(0x0020_0000)));
const _: () = assert!(matches!(slave_enable_bit(2), Some(0x2000_0000)));

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mcr_bits_follow_the_svd_positions() {
        assert_eq!(master_enable_bit(7), Some(1 << 16), "ME7 is bit 16");
        assert_eq!(master_enable_bit(0), Some(1 << 23), "ME0 is bit 23");
        assert_eq!(slave_enable_bit(7), Some(1 << 24), "SE7 is bit 24");
        assert_eq!(slave_enable_bit(0), Some(1 << 31), "SE0 is bit 31");
        assert_eq!(master_enable_bit(8), None);
        assert_eq!(slave_enable_bit(8), None);
    }

    #[test]
    fn eir_fields() {
        assert_eq!(eir_value(0x0F, 2, 2, false), Some(0x220F));
        assert_eq!(eir_value(0, 16, 0, false), None, "master is 4 bits");
        assert_eq!(eir_value(0, 0, 8, false), None, "slave is 3 bits");
    }

    #[test]
    fn esr_decodes_the_fields_of_the_c_example() {
        // SYN 0x0F, MST 2, SLV 2, DPME2 (bit 20) and VLD (bit 31).
        let st = ErrorStatus::from_esr(0x8000_220F | 1 << 20);
        assert_eq!(st.syndrome, 0x0F);
        assert_eq!(st.master, 2);
        assert_eq!(st.slave, 2);
        assert!(st.valid);
        assert!(!ErrorStatus::from_esr(0x0000_220F).valid);
    }
}
