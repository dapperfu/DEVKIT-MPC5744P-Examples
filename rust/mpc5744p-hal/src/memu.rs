//! Memory error management unit (MEMU, SVD block `MEMU`): the ECC error
//! flags of the system RAM, the peripheral RAM and the flash, and the record
//! of the first uncorrectable error in each.
//!
//! `ERR_FLAG` has one group of bits per source: `SR_*` for the system RAM,
//! `F_*` for the flash and `PR_*` for the peripheral RAM. Each group has a
//! bit for each kind of event: the buffer overflow (`*_EBO`), the
//! uncorrectable overflow (`*_UCO`), the correctable overflow (`*_CEO`), the
//! uncorrectable error (`*_UCE`) and the correctable error (`*_CE`). The
//! uncorrectable error of each source is recorded with its address and the
//! bad bit (`STS`, `ADDR`), and `OFLW` counts the events that were not
//! recorded.
//!
//! The bit positions are the SVD's and agree with the C example's
//! `MPC5744P_MEMU_macros.h`. The C example `FLASH_ECC_Error_Injection_MPC5744P`
//! clears the flags with `ERR_FLAG = 0xFFFFFFFF`, and clears a recorded
//! uncorrectable error with `STS = 0x80000000`; this driver does the same
//! for the bits it is given.
//!
//! The correctable-error records (`SYS_RAM_CERR`, `PERIPH_RAM_CERR`,
//! `FLASH_CERR`), the `DEBUG` register that forces the flags for a test, and
//! the software reset `CTRL.SWR` are wrapped too. The reset resets the MEMU,
//! so [`Memu::software_reset`] is a separate call the application makes.
//!
//! # Safety assumptions
//!
//! - An ECC error that the MEMU does not flag is not reported. The
//!   application enables the non-critical fault reactions it needs (the C
//!   example does this in the FCCU, NCF 15 to 23), and reads the flags.
//! - Flags are cleared only for the bits the caller names, so an error
//!   recorded earlier is not lost by a clear of another source.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD, the C macros and at
//! compile time. The records have not been read on a board from this crate.

use crate::bits::get_field;
use crate::pac;

/// `ERR_FLAG.SR_EBO`: the system RAM buffer overflow (bit 0).
pub const SR_EBO: u32 = 1 << 0;
/// `ERR_FLAG.SR_UCO`: the system RAM uncorrectable overflow.
pub const SR_UCO: u32 = 1 << 1;
/// `ERR_FLAG.SR_CEO`: the system RAM correctable overflow.
pub const SR_CEO: u32 = 1 << 2;
/// `ERR_FLAG.SR_UCE`: the system RAM uncorrectable error.
pub const SR_UCE: u32 = 1 << 3;
/// `ERR_FLAG.SR_CE`: the system RAM correctable error.
pub const SR_CE: u32 = 1 << 4;
/// The system RAM bits of `ERR_FLAG`.
pub const SYSRAM_ALL: u32 = 0x1F;

/// `ERR_FLAG.F_EBO`: the flash buffer overflow (bit 8).
pub const F_EBO: u32 = 1 << 8;
/// `ERR_FLAG.F_UCO`: the flash uncorrectable overflow.
pub const F_UCO: u32 = 1 << 9;
/// `ERR_FLAG.F_CEO`: the flash correctable overflow.
pub const F_CEO: u32 = 1 << 10;
/// `ERR_FLAG.F_UCE`: the flash uncorrectable error.
pub const F_UCE: u32 = 1 << 11;
/// `ERR_FLAG.F_CE`: the flash correctable error.
pub const F_CE: u32 = 1 << 12;
/// The flash bits of `ERR_FLAG`.
pub const FLASH_ALL: u32 = 0x1F00;

/// `ERR_FLAG.PR_EBO`: the peripheral RAM buffer overflow (bit 16).
pub const PR_EBO: u32 = 1 << 16;
/// `ERR_FLAG.PR_UCO`: the peripheral RAM uncorrectable overflow.
pub const PR_UCO: u32 = 1 << 17;
/// `ERR_FLAG.PR_CEO`: the peripheral RAM correctable overflow.
pub const PR_CEO: u32 = 1 << 18;
/// `ERR_FLAG.PR_UCE`: the peripheral RAM uncorrectable error.
pub const PR_UCE: u32 = 1 << 19;
/// `ERR_FLAG.PR_CE`: the peripheral RAM correctable error.
pub const PR_CE: u32 = 1 << 20;
/// The peripheral RAM bits of `ERR_FLAG`.
pub const PERRAM_ALL: u32 = 0x1F_0000;

/// Every flag of `ERR_FLAG`.
pub const ERR_FLAG_ALL: u32 = SYSRAM_ALL | FLASH_ALL | PERRAM_ALL;

/// `STS.VLD`: the record holds an uncorrectable error (bit 31).
pub const STS_VLD: u32 = 1 << 31;

// The SVD positions and the C macro values, checked at compile time.
const _: () = assert!(SR_CE == 0x10 && SR_UCE == 0x08 && SR_EBO == 0x01);
const _: () = assert!(F_CE == 0x1000 && F_EBO == 0x100);
const _: () = assert!(PR_CE == 0x0010_0000 && PR_EBO == 0x0001_0000);
const _: () = assert!(ERR_FLAG_ALL == 0x001F_1F1F);
const _: () = assert!(STS_VLD == 0x8000_0000);

/// The memory that an uncorrectable error can be recorded for.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Region {
    /// The system RAM (`SYS_RAM_UNCERR_*`).
    SystemRam,
    /// The peripheral RAM (`PERIPH_RAM_UNCERR_*`).
    PeripheralRam,
    /// The flash (`FLASH_UNCERR_*`).
    Flash,
}

/// The recorded uncorrectable error of one region.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct UncorrectableRecord {
    /// The record holds an error (`STS.VLD`).
    pub valid: bool,
    /// The bad bits of the error (`STS.BAD_BIT`, 8 bits).
    pub bad_bits: u8,
    /// The address of the error (`ADDR.ERR_ADD`).
    pub address: u32,
}

/// `CTRL.SWR`: software reset of the MEMU (bit 15).
pub const CTRL_SWR: u32 = 1 << 15;

/// The number of correctable-error records of the system RAM.
pub const SYS_RAM_CERR_COUNT: usize = 10;
/// The number of peripheral RAM correctable-error records.
pub const PERIPH_RAM_CERR_COUNT: usize = 2;
/// The number of flash correctable-error records.
pub const FLASH_CERR_COUNT: usize = 20;

/// Errors of the MEMU driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The record index is above the region's record count.
    IndexOutOfRange,
}

/// The MEMU driver.
pub struct Memu {
    memu: pac::Memu,
}

impl Memu {
    /// Takes MEMU. Its settings are left as they are.
    pub fn new(memu: pac::Memu) -> Self {
        Self { memu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::memu::RegisterBlock {
        &self.memu
    }

    /// Releases MEMU.
    pub fn free(self) -> pac::Memu {
        self.memu
    }

    /// The flags that are set (`ERR_FLAG`, masked with [`ERR_FLAG_ALL`]).
    pub fn error_flags(&self) -> u32 {
        self.memu.err_flag().read().bits() & ERR_FLAG_ALL
    }

    /// Clears the flags in `mask` (`ERR_FLAG`, write 1 to clear).
    pub fn clear_error_flags(&mut self, mask: u32) {
        self.memu.err_flag().write(|w| w.set(mask & ERR_FLAG_ALL));
    }

    /// The recorded uncorrectable error of `region`.
    pub fn uncorrectable(&self, region: Region) -> UncorrectableRecord {
        let (sts, addr) = match region {
            Region::SystemRam => (
                self.memu.sys_ram_uncerr_sts().read().bits(),
                self.memu.sys_ram_uncerr_addr().read().bits(),
            ),
            Region::PeripheralRam => (
                self.memu.periph_ram_uncerr_sts().read().bits(),
                self.memu.periph_ram_uncerr_addr().read().bits(),
            ),
            Region::Flash => (
                self.memu.flash_uncerr_sts().read().bits(),
                self.memu.flash_uncerr_addr().read().bits(),
            ),
        };
        UncorrectableRecord {
            valid: sts & STS_VLD != 0,
            bad_bits: get_field(sts, 0, 8) as u8,
            address: addr,
        }
    }

    /// Clears the recorded uncorrectable error of `region` (writes `VLD`).
    pub fn clear_uncorrectable(&mut self, region: Region) {
        match region {
            Region::SystemRam => self.memu.sys_ram_uncerr_sts().write(|w| w.set(STS_VLD)),
            Region::PeripheralRam => self.memu.periph_ram_uncerr_sts().write(|w| w.set(STS_VLD)),
            Region::Flash => self.memu.flash_uncerr_sts().write(|w| w.set(STS_VLD)),
        };
    }

    /// The correctable-error record `index` of `region` (`SYS_RAM_CERR[i]`,
    /// `PERIPH_RAM_CERR[i]` or `FLASH_CERR[i]`).
    pub fn correctable(&self, region: Region, index: usize) -> Result<UncorrectableRecord, Error> {
        let (sts, addr) = match region {
            Region::SystemRam => {
                let c = self.memu.sys_ram_cerr(Self::checked(index, SYS_RAM_CERR_COUNT)?);
                (c.sts().read().bits(), c.addr().read().bits())
            }
            Region::PeripheralRam => {
                let c = self.memu.periph_ram_cerr(Self::checked(index, PERIPH_RAM_CERR_COUNT)?);
                (c.sts().read().bits(), c.addr().read().bits())
            }
            Region::Flash => {
                let c = self.memu.flash_cerr(Self::checked(index, FLASH_CERR_COUNT)?);
                (c.sts().read().bits(), c.addr().read().bits())
            }
        };
        Ok(UncorrectableRecord {
            valid: sts & STS_VLD != 0,
            bad_bits: get_field(sts, 0, 8) as u8,
            address: addr,
        })
    }

    /// Clears the correctable-error record `index` of `region` (writes `VLD`).
    pub fn clear_correctable(&mut self, region: Region, index: usize) -> Result<(), Error> {
        match region {
            Region::SystemRam => {
                let i = Self::checked(index, SYS_RAM_CERR_COUNT)?;
                self.memu.sys_ram_cerr(i).sts().write(|w| w.set(STS_VLD));
            }
            Region::PeripheralRam => {
                let i = Self::checked(index, PERIPH_RAM_CERR_COUNT)?;
                self.memu.periph_ram_cerr(i).sts().write(|w| w.set(STS_VLD));
            }
            Region::Flash => {
                let i = Self::checked(index, FLASH_CERR_COUNT)?;
                self.memu.flash_cerr(i).sts().write(|w| w.set(STS_VLD));
            }
        }
        Ok(())
    }

    fn checked(index: usize, count: usize) -> Result<usize, Error> {
        if index < count { Ok(index) } else { Err(Error::IndexOutOfRange) }
    }

    /// The flags that the `DEBUG` register forces (masked with
    /// [`ERR_FLAG_ALL`]).
    pub fn debug_flags(&self) -> u32 {
        self.memu.debug().read().bits() & ERR_FLAG_ALL
    }

    /// Writes the `DEBUG` register with the flags in `mask`. This forces the
    /// flags; it is a test facility and is not for production code.
    pub fn set_debug_flags(&mut self, mask: u32) {
        self.memu.debug().write(|w| w.set(mask & ERR_FLAG_ALL));
    }

    /// Sets the software reset of the MEMU (`CTRL.SWR`). The reference manual
    /// says whether the bit clears itself; the application decides when.
    pub fn software_reset(&mut self) {
        self.memu.ctrl().modify(|r, w| w.set(r.bits() | CTRL_SWR));
    }

    /// The number of errors of `region` that were not recorded (`OFLW`, the
    /// first overflow counter).
    pub fn overflow(&self, region: Region) -> u32 {
        match region {
            Region::SystemRam => self.memu.sys_ram_oflw(0).read().bits(),
            Region::PeripheralRam => self.memu.periph_ram_oflw0().read().bits(),
            Region::Flash => self.memu.flash_oflw0().read().bits(),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn groups_do_not_overlap() {
        assert_eq!(SYSRAM_ALL & FLASH_ALL, 0);
        assert_eq!(FLASH_ALL & PERRAM_ALL, 0);
        assert_eq!(ERR_FLAG_ALL.count_ones(), 15);
    }

    #[test]
    fn bad_bit_field_is_eight_bits() {
        assert_eq!(get_field(0x8000_00A5, 0, 8), 0xA5);
        assert_eq!(get_field(0x8000_00A5, 0, 8) as u8, 0xA5);
    }
}
