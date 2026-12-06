//! Crossbar switch (XBAR_0, SVD block `XBAR_0`).
//!
//! The crossbar connects the bus masters (the cores, the DMA, the Ethernet,
//! ...) to the slave ports (the flash, the SRAM, the peripheral bridges).
//! The SVD gives each slave port `PORT[n]` (n = 0 to 7) two registers:
//!
//! - `PRS`, the priority of the masters on that port: `M0`, `M1`, `M5` and
//!   `M6` have a 3-bit field each, in bits 2:0, 6:4, 22:20 and 26:24 (LSB-0,
//!   as the SVD gives them);
//! - `CRS`, the control: the parked master (`PARK`), the parking control
//!   (`PCTL`), the arbitration mode (`ARB`), the high priority enables of
//!   masters 0, 1, 5 and 6 (`HPE0`, `HPE1`, `HPE5`, `HPE6`), `HLP` and the
//!   read-only lock `RO`.
//!
//! The SVD names the fields but does not give the meaning of each value of
//! `PCTL`, `ARB` or `HLP`; the drivers take those values as the reference
//! manual defines them and do not interpret them.
//!
//! The C examples do not write `PRS` or `CRS`, so the reset values are the
//! ones the examples run with.
//!
//! # Safety assumptions
//!
//! - Changing the priorities or the arbitration changes the latency of every
//!   master on that port. A master that must meet a deadline needs its
//!   priority set so that the deadline holds, which the application checks.
//! - `CRS[RO]` makes a port's registers read-only until reset. This driver
//!   reads it but never sets it.
//!
//! # Verification status
//!
//! The field positions are checked against the SVD and at compile time.
//! The behaviour of the arbitration on a board is not verified by this crate.

use crate::bits::{get_field, set_field, with_bit};
use crate::pac;

/// The number of slave ports (`PORT[0]` to `PORT[7]`).
pub const PORTS: usize = 8;

/// `CRS.HLP`: the high-level priority bit (bit 30).
pub const HLP_BIT: u32 = 1 << 30;

/// The masters with a priority field in `PRS`.
pub const PRIORITY_MASTERS: [u8; 4] = [0, 1, 5, 6];

/// The `PRS` field shift of `master`, or `None` if it has no priority field.
pub const fn priority_shift(master: u8) -> Option<u32> {
    match master {
        0 => Some(0),
        1 => Some(4),
        5 => Some(20),
        6 => Some(24),
        _ => None,
    }
}

/// The `CRS` bit of the high priority enable of `master` (`HPEn` at bit
/// `16 + n`).
pub const fn hpe_bit(master: u8) -> Option<u32> {
    match master {
        0 | 1 | 5 | 6 => Some(16 + master as u32),
        _ => None,
    }
}

/// `PRS` with the priority of `master` set to `prio` (3 bits).
pub const fn prs_with_priority(prs: u32, master: u8, prio: u8) -> Option<u32> {
    match priority_shift(master) {
        Some(shift) => set_field(prs, shift, 3, prio as u32),
        None => None,
    }
}

/// The priority of `master` in `prs`.
pub const fn prs_priority(prs: u32, master: u8) -> Option<u8> {
    match priority_shift(master) {
        Some(shift) => Some(get_field(prs, shift, 3) as u8),
        None => None,
    }
}

// The SVD positions, checked at compile time: M1@4+3, M5@20+3, HPE5@21.
const _: () = assert!(HLP_BIT == 0x4000_0000);
const _: () = assert!(matches!(priority_shift(1), Some(4)));
const _: () = assert!(matches!(priority_shift(2), None));
const _: () = assert!(matches!(hpe_bit(5), Some(21)));
const _: () = assert!(matches!(prs_with_priority(0, 6, 7), Some(0x0700_0000)));

/// Errors of the crossbar driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The slave port number is not below [`PORTS`].
    PortOutOfRange,
    /// The master has no priority field in `PRS`.
    NoPriorityField,
    /// The value does not fit its field.
    FieldOutOfRange,
    /// The master has no high priority enable in `CRS`.
    NoHighPriorityEnable,
}

/// The crossbar driver.
pub struct Xbar {
    xbar: pac::Xbar0,
}

impl Xbar {
    /// Takes XBAR_0. Its registers are left as they are.
    pub fn new(xbar: pac::Xbar0) -> Self {
        Self { xbar }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::xbar_0::RegisterBlock {
        &self.xbar
    }

    /// Releases XBAR_0.
    pub fn free(self) -> pac::Xbar0 {
        self.xbar
    }

    fn check_port(port: usize) -> Result<(), Error> {
        if port < PORTS { Ok(()) } else { Err(Error::PortOutOfRange) }
    }

    /// Sets the priority of `master` on slave port `port` (`PORT[port].PRS`).
    pub fn set_priority(&mut self, port: usize, master: u8, prio: u8) -> Result<(), Error> {
        Self::check_port(port)?;
        if priority_shift(master).is_none() {
            return Err(Error::NoPriorityField);
        }
        let prs = self.xbar.port(port).prs();
        let value = prs_with_priority(prs.read().bits(), master, prio).ok_or(Error::FieldOutOfRange)?;
        prs.write(|w| w.set(value));
        Ok(())
    }

    /// The priority of `master` on slave port `port`.
    pub fn priority(&self, port: usize, master: u8) -> Result<u8, Error> {
        Self::check_port(port)?;
        prs_priority(self.xbar.port(port).prs().read().bits(), master).ok_or(Error::NoPriorityField)
    }

    /// Sets the parked master of slave port `port` (`CRS.PARK`, 3 bits).
    pub fn set_park(&mut self, port: usize, master: u8) -> Result<(), Error> {
        self.crs_field(port, 0, 3, master as u32)
    }

    /// Sets the parking control of slave port `port` (`CRS.PCTL`, 2 bits),
    /// as the reference manual defines the values.
    pub fn set_parking_control(&mut self, port: usize, pctl: u8) -> Result<(), Error> {
        self.crs_field(port, 4, 2, pctl as u32)
    }

    /// Sets the arbitration mode of slave port `port` (`CRS.ARB`, 2 bits),
    /// as the reference manual defines the values.
    pub fn set_arbitration(&mut self, port: usize, arb: u8) -> Result<(), Error> {
        self.crs_field(port, 8, 2, arb as u32)
    }

    /// Enables or disables the high priority of `master` on slave port `port`
    /// (`CRS.HPEn`).
    pub fn set_high_priority(&mut self, port: usize, master: u8, on: bool) -> Result<(), Error> {
        Self::check_port(port)?;
        let bit = hpe_bit(master).ok_or(Error::NoHighPriorityEnable)?;
        self.xbar.port(port).crs().modify(|r, w| w.set(with_bit(r.bits(), bit, on)));
        Ok(())
    }

    /// Sets or clears the high-level priority of slave port `port`
    /// (`CRS.HLP`, bit 30). The reference manual defines its effect.
    pub fn set_high_level_priority(&mut self, port: usize, on: bool) -> Result<(), Error> {
        Self::check_port(port)?;
        self.xbar.port(port).crs().modify(|r, w| w.set(with_bit(r.bits(), HLP_BIT, on)));
        Ok(())
    }

    /// Whether the registers of slave port `port` are read-only (`CRS.RO`).
    /// Set only by the hardware; this driver never sets it.
    pub fn is_read_only(&self, port: usize) -> Result<bool, Error> {
        Self::check_port(port)?;
        Ok(self.xbar.port(port).crs().read().bits() & (1 << 31) != 0)
    }

    fn crs_field(&mut self, port: usize, shift: u32, width: u32, value: u32) -> Result<(), Error> {
        Self::check_port(port)?;
        let crs = self.xbar.port(port).crs();
        let word = set_field(crs.read().bits(), shift, width, value).ok_or(Error::FieldOutOfRange)?;
        crs.write(|w| w.set(word));
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn priority_fields() {
        assert_eq!(prs_with_priority(0, 0, 7), Some(7));
        assert_eq!(prs_with_priority(0, 1, 2), Some(0x20));
        assert_eq!(prs_with_priority(0, 5, 3), Some(0x0030_0000));
        assert_eq!(prs_with_priority(0, 6, 8), None, "priority is 3 bits");
        assert_eq!(prs_with_priority(0, 2, 1), None, "no field for master 2");
        assert_eq!(prs_priority(0x0700_0000, 6), Some(7));
        assert_eq!(prs_priority(0x0700_0000, 4), None);
    }

    #[test]
    fn high_priority_bits() {
        assert_eq!(hpe_bit(0), Some(16));
        assert_eq!(hpe_bit(6), Some(22));
        assert_eq!(hpe_bit(2), None);
    }
}
