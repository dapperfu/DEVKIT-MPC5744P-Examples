//! SIUL2 parallel pad registers and input filters: `PGPDO[n]` and `PGPDI[n]`
//! (16 pads per register), `MPGPDO[n]` (a masked parallel write), `IFMCR[n]`
//! and `IFCPR` (the input filter), and the `MIDR1`/`MIDR2` identification.
//!
//! The pads are also reachable one at a time through [`crate::gpio`]. These
//! registers write or read a group of 16 pads in one access, which the
//! application uses when the pads must change together.
//!
//! The `MPGPDO` mask semantics and the input filter's clock prescaler are the
//! reference manual's; the SVD gives the field names and positions only, and
//! the driver documents the field it writes. The C examples do not use the
//! parallel registers, so there is no C reference for them.
//!
//! # Safety assumptions
//!
//! - A parallel write drives every selected pad at once. The application
//!   configures those pads as outputs (through [`crate::gpio`]) first.
//! - The input filter changes what the input pads report. The application
//!   sets it for the pads its safety function reads, and not for the others.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! registers have not been exercised on a board from this crate.

use crate::bits::{get_field, set_field};
use crate::gpio::siul2;

/// The number of parallel groups (`PGPDO[0]` to `PGPDO[9]`, 16 pads each).
pub const PARALLEL_GROUPS: usize = 10;
/// The number of input filters (`IFMCR[0]` to `IFMCR[31]`).
pub const INPUT_FILTERS: usize = 32;

/// Errors of the SIUL2 port driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The parallel group number is not below [`PARALLEL_GROUPS`].
    GroupOutOfRange,
    /// The input filter number is not below [`INPUT_FILTERS`].
    FilterOutOfRange,
    /// The filter maximum count does not fit its 4 bits.
    CountOutOfRange,
}

/// The `MPGPDO[n]` value of a masked parallel write: the pad values in bits
/// 15:0 (`MPPDO`) and the mask in bits 31:16 (`MASK`), as the SVD gives them.
pub const fn masked_parallel_value(value: u16, mask: u16) -> u32 {
    ((mask as u32) << 16) | value as u32
}

/// The `IFMCR[n]` value of a maximum filter count (`MAXCNT`, 4 bits).
pub const fn filter_count_value(count: u8) -> Option<u32> {
    set_field(0, 0, 4, count as u32)
}

/// Identification of the device, from `MIDR1` and `MIDR2`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Identification {
    /// The minor mask revision (`MIDR1.MINOR_MASK`, 4 bits).
    pub minor_mask: u8,
    /// The major mask revision (`MIDR1.MAJOR_MASK`, 4 bits).
    pub major_mask: u8,
    /// The package code (`MIDR1.PKG`, 5 bits).
    pub package: u8,
    /// The engineering device bit (`MIDR1.ED`).
    pub engineering_device: bool,
    /// The part number (`MIDR1.PARTNUM`, 16 bits).
    pub part_number: u16,
    /// The flash size code of the first array (`MIDR2.FLASH_SIZE_1`, 4 bits).
    pub flash_size_1: u8,
    /// The flash size code of the second array (`MIDR2.FLASH_SIZE_2`, 4 bits).
    pub flash_size_2: u8,
    /// The `SF` bit of `MIDR2`.
    pub safety_feature: bool,
}

/// Decodes `MIDR1` and `MIDR2`.
pub const fn decode_identification(midr1: u32, midr2: u32) -> Identification {
    Identification {
        minor_mask: get_field(midr1, 0, 4) as u8,
        major_mask: get_field(midr1, 4, 4) as u8,
        package: get_field(midr1, 10, 5) as u8,
        engineering_device: get_field(midr1, 15, 1) != 0,
        part_number: get_field(midr1, 16, 16) as u16,
        flash_size_1: get_field(midr2, 27, 4) as u8,
        flash_size_2: get_field(midr2, 23, 4) as u8,
        safety_feature: get_field(midr2, 31, 1) != 0,
    }
}

// The SVD positions and the encodings, checked at compile time.
const _: () = assert!(masked_parallel_value(0x1234, 0xFFFF) == 0xFFFF_1234);
const _: () = assert!(filter_count_value(15).unwrap() == 0xF);
const _: () = assert!(filter_count_value(16).is_none());

/// The SIUL2 parallel pad and input filter driver. It is handed out with the
/// other SIUL2 parts; it does not hold the register block.
pub struct Ports {
    _private: (),
}

impl Ports {
    pub(crate) fn steal() -> Self {
        Self { _private: () }
    }

    fn group(port: usize) -> Result<(), Error> {
        if port < PARALLEL_GROUPS { Ok(()) } else { Err(Error::GroupOutOfRange) }
    }

    /// Writes the 16 pads of group `port` (`PGPDO[port]`).
    pub fn parallel_output(&mut self, port: usize, value: u16) -> Result<(), Error> {
        Self::group(port)?;
        siul2().pgpdo(port).write(|w| w.set(value));
        Ok(())
    }

    /// Reads the 16 pads of group `port` (`PGPDI[port]`).
    pub fn parallel_input(&self, port: usize) -> Result<u16, Error> {
        Self::group(port)?;
        Ok(siul2().pgpdi(port).read().bits() as u16)
    }

    /// Writes the pads of group `port` selected by `mask` (`MPGPDO[port]`),
    /// with the encoding of [`masked_parallel_value`].
    pub fn masked_parallel_output(&mut self, port: usize, value: u16, mask: u16) -> Result<(), Error> {
        Self::group(port)?;
        siul2().mpgpdo(port).write(|w| w.set(masked_parallel_value(value, mask)));
        Ok(())
    }

    /// Sets the maximum count of input filter `index` (`IFMCR[index].MAXCNT`).
    pub fn set_filter_count(&mut self, index: usize, count: u8) -> Result<(), Error> {
        if index >= INPUT_FILTERS {
            return Err(Error::FilterOutOfRange);
        }
        let v = filter_count_value(count).ok_or(Error::CountOutOfRange)?;
        siul2().ifmcr(index).write(|w| w.set(v));
        Ok(())
    }

    /// Sets the input filter clock prescaler (`IFCPR.IFCP`, 4 bits).
    pub fn set_filter_clock_prescaler(&mut self, value: u8) -> Result<(), Error> {
        let v = filter_count_value(value).ok_or(Error::CountOutOfRange)?;
        siul2().ifcpr().write(|w| w.set(v));
        Ok(())
    }

    /// The device identification (`MIDR1`, `MIDR2`).
    pub fn identification(&self) -> Identification {
        let regs = siul2();
        decode_identification(regs.midr1().read().bits(), regs.midr2().read().bits())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn masked_write_splits_value_and_mask() {
        assert_eq!(masked_parallel_value(0x00FF, 0x0F0F), 0x0F0F_00FF);
    }

    #[test]
    fn identification_fields() {
        let midr1 = 0x0001_0000 | 1 << 15 | 0x5 << 10 | 0x3 << 4 | 0x2;
        let midr2 = 1 << 31 | 0xA << 27 | 0x4 << 23;
        let id = decode_identification(midr1, midr2);
        assert_eq!(id.minor_mask, 2);
        assert_eq!(id.major_mask, 3);
        assert_eq!(id.package, 5);
        assert!(id.engineering_device);
        assert_eq!(id.part_number, 1);
        assert_eq!(id.flash_size_1, 0xA);
        assert_eq!(id.flash_size_2, 4);
        assert!(id.safety_feature);
    }
}
