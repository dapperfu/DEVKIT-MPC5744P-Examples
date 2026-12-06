//! Power control unit (MC_PCU, SVD block `MC_PCU`).
//!
//! The MC_PCU sets which power domains are on in each device mode. The SVD
//! gives one configuration register, `PCONF0` (domain 0), with a bit per
//! mode (`DRUN`, `RUN0` to `RUN3`, `HALT0`, `STOP0`) and the reset and test
//! controls (`RST`, `TEST`, `SAFE`), and the status register `PSTAT` with the
//! state of domain 0 (`PD0`).
//!
//! The SVD does not give the meaning of each `PCONF0` bit per mode. The mode
//! names are the SVD's, and the driver sets the bits the caller names without
//! mapping them to a mode table. The C examples do not use this block (it is
//! only in the device header), so there is no C reference.
//!
//! # Safety assumptions
//!
//! - Clearing a mode bit of domain 0 removes power from it in that mode. The
//!   application keeps the modes its safety functions run in enabled.
//! - `RST`, `TEST` and `SAFE` change the reset and test behaviour of the
//!   device. The driver sets them only when the caller asks, and never sets
//!   `TEST`.
//! - Only the bits named in the mask are changed, so the other modes keep
//!   their setting.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! power sequencing has not been exercised on a board from this crate.

use crate::bits::with_mask;
use crate::pac;

/// `PCONF0.RST`: the domain 0 reset control.
pub const RST: u32 = 1 << 0;
/// `PCONF0.TEST`: the test control.
pub const TEST: u32 = 1 << 1;
/// `PCONF0.SAFE`: the safe mode control.
pub const SAFE: u32 = 1 << 2;
/// `PCONF0.DRUN`: domain 0 on in the DRUN mode.
pub const DRUN: u32 = 1 << 3;
/// `PCONF0.RUN0`: domain 0 on in the RUN0 mode.
pub const RUN0: u32 = 1 << 4;
/// `PCONF0.RUN1`: domain 0 on in the RUN1 mode.
pub const RUN1: u32 = 1 << 5;
/// `PCONF0.RUN2`: domain 0 on in the RUN2 mode.
pub const RUN2: u32 = 1 << 6;
/// `PCONF0.RUN3`: domain 0 on in the RUN3 mode.
pub const RUN3: u32 = 1 << 7;
/// `PCONF0.HALT0`: domain 0 on in the HALT0 mode.
pub const HALT0: u32 = 1 << 8;
/// `PCONF0.STOP0`: domain 0 on in the STOP0 mode.
pub const STOP0: u32 = 1 << 10;

/// Every bit of `PCONF0` this driver knows.
pub const PCONF0_BITS: u32 = RST | TEST | SAFE | DRUN | RUN0 | RUN1 | RUN2 | RUN3 | HALT0 | STOP0;

/// `PSTAT.PD0`: the state of power domain 0.
pub const PSTAT_PD0: u32 = 1 << 0;

// The SVD positions, checked at compile time: RST@0, DRUN@3, RUN3@7,
// HALT0@8, STOP0@10.
const _: () = assert!(RST == 1 && DRUN == 1 << 3 && RUN3 == 1 << 7);
const _: () = assert!(HALT0 == 1 << 8 && STOP0 == 1 << 10);

/// Errors of the power control driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The mask names a bit that `PCONF0` does not have.
    UnknownBit,
}

/// The power control unit driver.
pub struct McPcu {
    pcu: pac::McPcu,
}

impl McPcu {
    /// Takes MC_PCU. Its settings are left as they are.
    pub fn new(pcu: pac::McPcu) -> Self {
        Self { pcu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::mc_pcu::RegisterBlock {
        &self.pcu
    }

    /// Releases MC_PCU.
    pub fn free(self) -> pac::McPcu {
        self.pcu
    }

    /// The `PCONF0` bits that are set.
    pub fn power_domain0_config(&self) -> u32 {
        self.pcu.pconf0().read().bits() & PCONF0_BITS
    }

    /// Sets (`on` = true) or clears the `PCONF0` bits in `mask`, keeping the
    /// others.
    pub fn set_power_domain0(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        if mask & !PCONF0_BITS != 0 {
            return Err(Error::UnknownBit);
        }
        self.pcu.pconf0().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        Ok(())
    }

    /// Whether power domain 0 is on (`PSTAT.PD0`).
    pub fn power_domain0_on(&self) -> bool {
        self.pcu.pstat().read().bits() & PSTAT_PD0 != 0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mode_bits_are_distinct_and_known() {
        assert_eq!(PCONF0_BITS, 0x0000_05FF);
        assert_eq!(PCONF0_BITS.count_ones(), 10);
    }

    #[test]
    fn bit_11_is_not_a_pconf0_bit() {
        assert_eq!(PCONF0_BITS & (1 << 9), 0, "bit 9 is reserved in PCONF0");
        assert_eq!(PCONF0_BITS & (1 << 11), 0, "bit 11 is reserved in PCONF0");
    }
}
