//! System status and configuration module (SSCM, SVD block `SSCM`).
//!
//! The SSCM reports the device status: the VLE mode and boot mode, the
//! security state (`SEC`, `PUB`, `NXEN`), the core error reset state
//! (`CERS`, `CER`), the memory configuration (`MEMCONFIG`) and the
//! debug port mode (`DEBUGPORT`). `ERROR` holds the RAM and protection
//! access error flags. `UOPS` and `PSA` hold the user option and the
//! password-status values the reference manual defines.
//!
//! The driver only reads these registers, except for the error flags (which
//! are cleared by the caller) and the debug port mode. The status bits are
//! read as the SVD names them; their values are the reference manual's.
//!
//! # Safety assumptions
//!
//! - The debug port mode changes what the debugger can reach. The driver
//!   writes it only when the caller asks ([`Sscm::set_debug_mode`]).
//! - The error flags are cleared only for the bits the caller names, so an
//!   error recorded earlier is still visible until it is cleared.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! registers have not been read on a board from this crate.

use crate::bits::{get_field, set_field};
use crate::pac;

/// `STATUS.VLE`: the core is in VLE mode.
pub const STATUS_VLE: u32 = 1 << 4;
/// `STATUS.SEC`: the device is in secure mode.
pub const STATUS_SEC: u32 = 1 << 9;
/// `STATUS.PUB`: the public mode bit.
pub const STATUS_PUB: u32 = 1 << 10;
/// `STATUS.NXEN`: the Nexus enable bit.
pub const STATUS_NXEN: u32 = 1 << 11;
/// `STATUS.CERS`: the core error reset state bit.
pub const STATUS_CERS: u32 = 1 << 13;
/// `STATUS.CER`: the core error bit.
pub const STATUS_CER: u32 = 1 << 14;

/// `ERROR.RAE`: the RAM access error flag.
pub const ERROR_RAE: u16 = 1 << 0;
/// `ERROR.PAE`: the protection access error flag.
pub const ERROR_PAE: u16 = 1 << 1;
/// Every error flag of `ERROR`.
pub const ERROR_FLAGS: u16 = ERROR_RAE | ERROR_PAE;

/// The width of `DEBUGPORT.DEBUG_MODE`.
const DEBUG_MODE_WIDTH: u32 = 3;
const DEBUG_MODE_SHIFT: u32 = 0;

// The SVD positions, checked at compile time.
const _: () = assert!(STATUS_VLE == 1 << 4 && STATUS_SEC == 1 << 9 && STATUS_CER == 1 << 14);
const _: () = assert!(ERROR_FLAGS == 0b11);

/// Errors of the system status driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The debug mode does not fit its 3 bits.
    DebugModeOutOfRange,
}

/// The `STATUS` register, as read.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Status(u32);

impl Status {
    /// The raw register value.
    pub const fn bits(self) -> u32 {
        self.0
    }

    /// Whether the core is in VLE mode.
    pub const fn vle(self) -> bool {
        self.0 & STATUS_VLE != 0
    }

    /// The boot mode (`BMODE`, bits 7:5).
    pub const fn boot_mode(self) -> u8 {
        get_field(self.0, 5, 3) as u8
    }

    /// Whether the device is in secure mode.
    pub const fn secure(self) -> bool {
        self.0 & STATUS_SEC != 0
    }

    /// The public mode bit.
    pub const fn public(self) -> bool {
        self.0 & STATUS_PUB != 0
    }

    /// Whether the Nexus interface is enabled.
    pub const fn nexus_enabled(self) -> bool {
        self.0 & STATUS_NXEN != 0
    }

    /// The core error reset state.
    pub const fn core_error_reset_state(self) -> bool {
        self.0 & STATUS_CERS != 0
    }

    /// The core error.
    pub const fn core_error(self) -> bool {
        self.0 & STATUS_CER != 0
    }
}

/// The system status and configuration module driver.
pub struct Sscm {
    sscm: pac::Sscm,
}

impl Sscm {
    /// Takes SSCM. Its settings are left as they are.
    pub fn new(sscm: pac::Sscm) -> Self {
        Self { sscm }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::sscm::RegisterBlock {
        &self.sscm
    }

    /// Releases SSCM.
    pub fn free(self) -> pac::Sscm {
        self.sscm
    }

    /// The device status (`STATUS`).
    pub fn status(&self) -> Status {
        Status(u32::from(self.sscm.status().read().bits()))
    }

    /// The memory configuration (`MEMCONFIG`), as read.
    pub fn memory_config(&self) -> u16 {
        self.sscm.memconfig().read().bits()
    }

    /// The error flags that are set (`ERROR`, masked with [`ERROR_FLAGS`]).
    pub fn errors(&self) -> u16 {
        self.sscm.error().read().bits() & ERROR_FLAGS
    }

    /// Clears the error flags in `mask` (`ERROR`, write 1 to clear).
    pub fn clear_errors(&mut self, mask: u16) {
        self.sscm.error().write(|w| w.set(mask & ERROR_FLAGS));
    }

    /// The debug port mode (`DEBUGPORT.DEBUG_MODE`, 3 bits).
    pub fn debug_mode(&self) -> u8 {
        get_field(u32::from(self.sscm.debugport().read().bits()), DEBUG_MODE_SHIFT, DEBUG_MODE_WIDTH) as u8
    }

    /// Sets the debug port mode (`DEBUGPORT.DEBUG_MODE`, 3 bits). The
    /// values are the reference manual's.
    pub fn set_debug_mode(&mut self, mode: u8) -> Result<(), Error> {
        let v = set_field(0, DEBUG_MODE_SHIFT, DEBUG_MODE_WIDTH, u32::from(mode))
            .ok_or(Error::DebugModeOutOfRange)?;
        self.sscm.debugport().write(|w| w.set(v as u16));
        Ok(())
    }

    /// The user options (`UOPS`), as read.
    pub fn user_options(&self) -> u32 {
        self.sscm.uops().read().bits()
    }

    /// The password status address (`PSA`), as read.
    pub fn password_status(&self) -> u32 {
        self.sscm.psa().read().bits()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn status_fields() {
        let s = Status(STATUS_VLE | STATUS_SEC | 0b011 << 5);
        assert!(s.vle());
        assert!(s.secure());
        assert!(!s.public());
        assert_eq!(s.boot_mode(), 3);
        assert!(!s.core_error());
    }

    #[test]
    fn debug_mode_fits_three_bits() {
        assert_eq!(set_field(0, DEBUG_MODE_SHIFT, DEBUG_MODE_WIDTH, 7), Some(7));
        assert_eq!(set_field(0, DEBUG_MODE_SHIFT, DEBUG_MODE_WIDTH, 8), None);
    }
}
