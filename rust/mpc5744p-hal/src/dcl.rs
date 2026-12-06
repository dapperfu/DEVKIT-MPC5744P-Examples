//! Digital clock-line module (DCL, SVD block `DCL`): the `IPS0` register.
//!
//! The SVD gives `IPS0` as one 32-bit field (`DCL_IPS`) and does not name
//! its bits. The reference manual defines them, and this driver does not
//! encode them: it reads and writes the register as the value the caller
//! gives. The C examples do not use this block (it is only in the device
//! header), so there is no C reference.
//!
//! # Safety assumptions
//!
//! - The register's meaning comes from the reference manual, and the caller
//!   is responsible for writing a value that the manual defines.
//! - Because the bits are not named here, the driver cannot check a value
//!   against its meaning, so it does not change the register on its own.
//!
//! # Verification status
//!
//! Only the register width (32 bits) is checked against the SVD. The bits
//! have not been exercised on a board from this crate.

use crate::pac;

/// The DCL driver.
pub struct Dcl {
    dcl: pac::Dcl,
}

impl Dcl {
    /// Takes DCL. Its register is left as it is.
    pub fn new(dcl: pac::Dcl) -> Self {
        Self { dcl }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::dcl::RegisterBlock {
        &self.dcl
    }

    /// Releases DCL.
    pub fn free(self) -> pac::Dcl {
        self.dcl
    }

    /// The `IPS0` register, as read.
    pub fn ips0(&self) -> u32 {
        self.dcl.ips0().read().bits()
    }

    /// Writes the `IPS0` register with `value`, whose bits the reference
    /// manual defines.
    pub fn set_ips0(&mut self, value: u32) {
        self.dcl.ips0().write(|w| w.set(value));
    }
}
