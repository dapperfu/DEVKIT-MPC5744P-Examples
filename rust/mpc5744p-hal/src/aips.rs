//! Peripheral bridges' access control (AIPS_0 and AIPS_1, SVD blocks
//! `AIPS_0` and `AIPS_1`; `AIPS_1` is derived from `AIPS_0`).
//!
//! The AIPS (the peripheral bridge) decides which bus masters may access
//! which peripherals:
//!
//! - `MPRA` gives the privilege and the trusted read and write rights of the
//!   masters 0, 2, 3, 4 and 5 (the C examples' logical master numbers). The
//!   eDMA example sets the DMA's (master 2) rights with `MPRA |= 0x00700000`,
//!   so that the DMA can access the peripheral bridge while the core runs
//!   unprivileged.
//! - `PACR[n]` protects the peripherals of the bridge: each peripheral has a
//!   nibble with trusted-only (TP), write-protect (WP) and supervisor-only
//!   (SP) bits. Eight peripherals share a register, the first at bits 31:28.
//! - `OPACR[n]` does the same for the off-platform peripherals, 32 registers
//!   of eight peripherals.
//!
//! The C example `XBIC_DMA_MPC5744P` clears every `PACR` and `OPACR`, which
//! gives every master access to every peripheral of the bridge.
//!
//! # Safety assumptions
//!
//! - Protecting a peripheral stops the masters that are not allowed to
//!   access it; the application must not protect a peripheral it needs
//!   from a master that uses it.
//! - Changing `MPRA` or the protection of a peripheral takes effect for the
//!   next access; the driver does not check the masters that are active.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! access rules on a board are not verified by this crate.

use crate::bits::{get_field, with_bit};
use crate::pac;
use core::ops::Deref;

/// The number of `PACR` registers (eight peripherals each).
pub const PACR_COUNT: usize = 8;
/// The number of `OPACR` registers (eight peripherals each).
pub const OPACR_COUNT: usize = 32;

/// An AIPS instance (AIPS_0 or AIPS_1, which share the register layout).
pub trait Instance: Deref<Target = pac::aips_0::RegisterBlock> {}
impl Instance for pac::Aips0 {}
impl Instance for pac::Aips1 {}

/// The access rights of one peripheral (a `PACR` or `OPACR` nibble).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Access {
    /// Only trusted masters may access the peripheral (`TP`).
    pub trusted_only: bool,
    /// The peripheral is write-protected (`WP`).
    pub write_protected: bool,
    /// Only supervisor-mode accesses are allowed (`SP`).
    pub supervisor_only: bool,
}

impl Access {
    /// Unprotected: every master, every mode, read and write (the reset
    /// value and the value the C examples write).
    pub const OPEN: Self = Self {
        trusted_only: false,
        write_protected: false,
        supervisor_only: false,
    };

    /// The nibble of this access in a register slot (`TP` bit 0, `WP` bit 1,
    /// `SP` bit 2).
    pub const fn nibble(self) -> u32 {
        (self.trusted_only as u32) | (self.write_protected as u32) << 1 | (self.supervisor_only as u32) << 2
    }

    /// The access of a nibble.
    pub const fn from_nibble(nibble: u32) -> Self {
        Self {
            trusted_only: nibble & 1 != 0,
            write_protected: nibble & 2 != 0,
            supervisor_only: nibble & 4 != 0,
        }
    }
}

/// The rights of one master in `MPRA`.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MasterRights {
    /// The master is privileged (`MPL`).
    pub privileged: bool,
    /// The master may write as trusted (`MTW`).
    pub trusted_write: bool,
    /// The master may read as trusted (`MTR`).
    pub trusted_read: bool,
}

/// The shift of the `MPL` bit of `master` in `MPRA`, or `None` for a master
/// without rights in `MPRA` (`MTW` is `MPL + 1`, `MTR` is `MPL + 2`).
pub const fn mpra_shift(master: u8) -> Option<u32> {
    match master {
        5 => Some(8),
        4 => Some(12),
        3 => Some(16),
        2 => Some(20),
        0 => Some(28),
        _ => None,
    }
}

/// `MPRA` with the rights of `master` set (the other bits kept).
pub const fn mpra_with(mpra: u32, master: u8, rights: MasterRights) -> Option<u32> {
    match mpra_shift(master) {
        Some(shift) => {
            let w = with_bit(mpra, shift, rights.privileged);
            let w = with_bit(w, shift + 1, rights.trusted_write);
            Some(with_bit(w, shift + 2, rights.trusted_read))
        }
        None => None,
    }
}

/// The shift of the nibble of peripheral `slot` (0 to 7) in a `PACR` or
/// `OPACR` register: slot 0 is at bits 31:28, slot 7 at bits 3:0.
pub const fn slot_shift(slot: u8) -> Option<u32> {
    if slot > 7 { None } else { Some(4 * (7 - slot as u32)) }
}

/// `reg` with the access of peripheral `slot` (0 to 7 within the register)
/// set to `access`, the other nibbles kept.
pub const fn slot_with(reg: u32, slot: u8, access: Access) -> Option<u32> {
    match slot_shift(slot) {
        Some(shift) => Some((reg & !(0xF << shift)) | (access.nibble() << shift)),
        None => None,
    }
}

// The C example's value and the SVD positions, checked at compile time:
// eDMA's MPRA 0x00700000 is master 2 (bits 22:20), slot 0 is at bits 31:28.
const _: () = assert!(matches!(
    mpra_with(0, 2, MasterRights { privileged: true, trusted_write: true, trusted_read: true }),
    Some(0x0070_0000)
));
const _: () = assert!(matches!(slot_with(0, 0, Access { trusted_only: true, write_protected: false, supervisor_only: false }), Some(0x1000_0000)));
const _: () = assert!(matches!(slot_shift(7), Some(0)));

/// Errors of the AIPS driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The master has no rights in `MPRA`.
    NoMasterRights,
    /// The peripheral number is beyond the registers.
    PeripheralOutOfRange,
}

/// The AIPS driver.
pub struct Aips<P> {
    aips: P,
}

impl<P: Instance> Aips<P> {
    /// Takes an AIPS. Its registers are left as they are.
    pub fn new(aips: P) -> Self {
        Self { aips }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::aips_0::RegisterBlock {
        &self.aips
    }

    /// Releases the AIPS.
    pub fn free(self) -> P {
        self.aips
    }

    /// Sets the rights of `master` in `MPRA` (read-modify-write).
    pub fn set_master_rights(&mut self, master: u8, rights: MasterRights) -> Result<(), Error> {
        let word = mpra_with(self.aips.mpra().read().bits(), master, rights).ok_or(Error::NoMasterRights)?;
        self.aips.mpra().write(|w| w.set(word));
        Ok(())
    }

    /// The rights of `master` in `MPRA`.
    pub fn master_rights(&self, master: u8) -> Option<MasterRights> {
        let shift = mpra_shift(master)?;
        let mpra = self.aips.mpra().read().bits();
        Some(MasterRights {
            privileged: get_field(mpra, shift, 1) != 0,
            trusted_write: get_field(mpra, shift + 1, 1) != 0,
            trusted_read: get_field(mpra, shift + 2, 1) != 0,
        })
    }

    /// Sets the access of peripheral `n` of the bridge (`PACR[n / 8]`
    /// nibble `n % 8`), for n below 64.
    pub fn set_pacr(&mut self, n: usize, access: Access) -> Result<(), Error> {
        let (reg, slot) = split(n, PACR_COUNT)?;
        let word = slot_with(self.pacr_bits(reg), slot, access).ok_or(Error::PeripheralOutOfRange)?;
        self.write_pacr_bits(reg, word);
        Ok(())
    }

    /// The access of peripheral `n` in `PACR`.
    pub fn pacr(&self, n: usize) -> Result<Access, Error> {
        let (reg, slot) = split(n, PACR_COUNT)?;
        let shift = slot_shift(slot).ok_or(Error::PeripheralOutOfRange)?;
        Ok(Access::from_nibble(get_field(self.pacr_bits(reg), shift, 3)))
    }

    /// Sets the access of off-platform peripheral `n` (`OPACR[n / 8]`
    /// nibble `n % 8`), for n below 256.
    pub fn set_opacr(&mut self, n: usize, access: Access) -> Result<(), Error> {
        let (reg, slot) = split(n, OPACR_COUNT)?;
        let word = slot_with(self.opacr_bits(reg), slot, access).ok_or(Error::PeripheralOutOfRange)?;
        self.write_opacr_bits(reg, word);
        Ok(())
    }

    fn pacr_bits(&self, reg: usize) -> u32 {
        match reg {
            0 => self.aips.pacr(0).read().bits(),
            1 => self.aips.pacr(1).read().bits(),
            2 => self.aips.pacr(2).read().bits(),
            3 => self.aips.pacr(3).read().bits(),
            4 => self.aips.pacr(4).read().bits(),
            5 => self.aips.pacr(5).read().bits(),
            6 => self.aips.pacr(6).read().bits(),
            _ => self.aips.pacr(7).read().bits(),
        }
    }

    fn write_pacr_bits(&mut self, reg: usize, bits: u32) {
        match reg {
            0 => self.aips.pacr(0).write(|w| w.set(bits)),
            1 => self.aips.pacr(1).write(|w| w.set(bits)),
            2 => self.aips.pacr(2).write(|w| w.set(bits)),
            3 => self.aips.pacr(3).write(|w| w.set(bits)),
            4 => self.aips.pacr(4).write(|w| w.set(bits)),
            5 => self.aips.pacr(5).write(|w| w.set(bits)),
            6 => self.aips.pacr(6).write(|w| w.set(bits)),
            _ => self.aips.pacr(7).write(|w| w.set(bits)),
        };
    }

    fn opacr_bits(&self, reg: usize) -> u32 {
        self.aips.opacr(reg).read().bits()
    }

    fn write_opacr_bits(&mut self, reg: usize, bits: u32) {
        self.aips.opacr(reg).write(|w| w.set(bits));
    }
}

/// The register and slot of peripheral `n`, for `regs` registers of eight.
fn split(n: usize, regs: usize) -> Result<(usize, u8), Error> {
    if n >= regs * 8 {
        return Err(Error::PeripheralOutOfRange);
    }
    Ok((n / 8, (n % 8) as u8))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn master_rights_positions() {
        let all = MasterRights { privileged: true, trusted_write: true, trusted_read: true };
        assert_eq!(mpra_with(0, 2, all), Some(0x0070_0000), "as eDMA_MPC5744P");
        assert_eq!(mpra_with(0, 0, all), Some(0x7000_0000));
        assert_eq!(mpra_with(0, 1, all), None, "master 1 has no rights in MPRA");
        let only_read = MasterRights { privileged: false, trusted_write: false, trusted_read: true };
        assert_eq!(mpra_with(0xFFFF_FFFF, 5, only_read), Some(0xFFFF_FCFF), "MPL and MTW cleared, MTR set");
    }

    #[test]
    fn peripheral_nibbles() {
        assert_eq!(slot_shift(0), Some(28));
        assert_eq!(slot_shift(7), Some(0));
        assert_eq!(slot_shift(8), None);
        assert_eq!(slot_with(0xFFFF_FFFF, 0, Access::OPEN), Some(0x0FFF_FFFF));
        let all = Access { trusted_only: true, write_protected: true, supervisor_only: true };
        assert_eq!(slot_with(0, 3, all), Some(0x0007_0000));
        assert_eq!(Access::from_nibble(all.nibble()), all);
    }
}
