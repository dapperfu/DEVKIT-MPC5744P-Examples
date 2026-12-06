//! Self-test control unit (STCU, SVD block `STCU`): the built-in self-test
//! of the logic (LBIST) and the memory (MBIST) and the error flags of the
//! self-test.
//!
//! The SVD gives the control registers, the status of the LBIST and the MBIST
//! per group (`LBS`, `LBE`, `MBSL`, `MBEL` and their `*SW` copies), the error
//! status `ERR_STAT`, and the signature and misr registers. The meaning of
//! the configuration values and the self-test sequence come from the
//! reference manual. The C examples do not use this block (it is only in the
//! device header), so there is no C reference.
//!
//! Every SVD register of the block has an accessor here. The LBIST groups
//! `LB[0]` to `LB[3]` each have `CTRL`, `PCS` and the MISR registers, which
//! are written from the values the application gives, with the bit positions
//! checked; `MB_CTRL[n]` is written the same way, and the software copies and
//! `LBRMSW` are read. The meaning of the values is the reference manual's.
//!
//! The self-test key (`SKC`) is a value the reference manual defines and that
//! is not in the repository. The driver writes the key the application
//! supplies, and never chooses one.
//!
//! # Safety assumptions
//!
//! - A self-test that is not run detects nothing. The application runs the
//!   tests its safety concept needs, from a start-up sequence it controls,
//!   and reads the status after each run.
//! - The configuration (`CFG`) and the control (`CTRL`) are written only
//!   after the key is written, as the reference manual requires; the driver
//!   does not check that the key was accepted, so the application confirms
//!   it from `ERR_STAT` or the status registers.
//! - Error flags are cleared only for the bits the caller names.
//!
//! # Verification status
//!
//! The field positions are checked against the SVD and at compile time. The
//! self-test has not been run on a board from this crate.

use crate::bits::{get_field, set_field, with_bit, with_mask};
use crate::pac;

/// `RUNSW.RUNSW`: start the self-test from software.
pub const RUNSW_RUN: u32 = 1 << 0;

/// `ERR_STAT.INVP`: the invalid-programming error.
pub const ERR_INVP: u32 = 1 << 0;
/// `ERR_STAT.ENGE`: the engineering error.
pub const ERR_ENGE: u32 = 1 << 1;
/// `ERR_STAT.WDTO`: the watchdog time-out error.
pub const ERR_WDTO: u32 = 1 << 3;
/// `ERR_STAT.LOCKE`: the lock error.
pub const ERR_LOCKE: u32 = 1 << 4;
/// `ERR_STAT.NCFSF`: the non-critical fault flag.
pub const ERR_NCFSF: u32 = 1 << 8;
/// `ERR_STAT.CFSF`: the critical fault flag.
pub const ERR_CFSF: u32 = 1 << 9;

/// The error flags of `ERR_STAT` (the software-visible copies `*SW` are
/// separate bits, and are not cleared by this driver).
pub const ERR_FLAGS: u32 = ERR_INVP | ERR_ENGE | ERR_WDTO | ERR_LOCKE | ERR_NCFSF | ERR_CFSF;

/// The number of LBIST groups, each with its own `CTRL`, `PCS` and MISR
/// registers (`LB[0]` to `LB[3]`).
pub const LB_COUNT: usize = 4;
/// The number of MBIST controls (`MB_CTRL[0]` to `MB_CTRL[26]`).
pub const MB_CTRL_COUNT: usize = 27;
/// The width of `PCS` (26 bits).
pub const PCS_MASK: u32 = 0x03FF_FFFF;

/// The `CTRL` value: `CWS` 5:0, `SCEN_ON` 11:8, `SCEN_OFF` 15:12, `SHS` 18:16,
/// `PRPGEN` 19, `PTR` 30:24, `CSM` 31. `None` if a field does not fit.
pub const fn ctrl_value(cws: u8, scen_on: u8, scen_off: u8, shs: u8, prpgen: bool, ptr: u8, csm: bool) -> Option<u32> {
    let w = match set_field(0, 0, 6, cws as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 8, 4, scen_on as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 12, 4, scen_off as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 16, 3, shs as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_bit(w, 19, prpgen);
    let w = match set_field(w, 24, 7, ptr as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 31, csm))
}

/// The `MB_CTRL[n]` value: `PTR` 30:24 and `CSM` 31, as for `CTRL`.
pub const fn mb_ctrl_value(ptr: u8, csm: bool) -> Option<u32> {
    match set_field(0, 24, 7, ptr as u32) {
        Some(w) => Some(with_bit(w, 31, csm)),
        None => None,
    }
}

/// The width of `CFG.CLK_CFG`.
const CLK_CFG_WIDTH: u32 = 3;
/// The width of `CFG.LB_DELAY`.
const LB_DELAY_WIDTH: u32 = 8;

// The SVD positions, checked at compile time: RUNSW@0, ERR INVP@0, CFSF@9,
// CLK_CFG@0+3, LB_DELAY@16+8.
const _: () = assert!(RUNSW_RUN == 1 && ERR_CFSF == 1 << 9 && ERR_NCFSF == 1 << 8);
const _: () = assert!(CLK_CFG_WIDTH == 3 && LB_DELAY_WIDTH == 8);

/// The `CFG` settings that [`Stcu::configure`] writes.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CfgSettings {
    /// The clock configuration (`CLK_CFG`, 3 bits).
    pub clock: u8,
    /// Memory built-in self-test mode (`MBU`).
    pub mbist_user: bool,
    /// The PMOS enable (`PMOSEN`).
    pub pmos_enable: bool,
    /// The write protection (`WRP`).
    pub write_protect: bool,
    /// The LBIST delay (`LB_DELAY`, 8 bits).
    pub lbist_delay: u8,
    /// The pointer (`PTR`, 7 bits).
    pub pointer: u8,
}

/// `CFG` value of `cfg`: `CLK_CFG` 2:0, `MBU` 3, `PMOSEN` 4, `WRP` 8,
/// `LB_DELAY` 23:16, `PTR` 30:24. `None` if a field does not fit.
pub const fn cfg_value(cfg: CfgSettings) -> Option<u32> {
    let w = match set_field(0, 0, CLK_CFG_WIDTH, cfg.clock as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_mask(w, 1 << 3, cfg.mbist_user);
    let w = with_mask(w, 1 << 4, cfg.pmos_enable);
    let w = with_mask(w, 1 << 8, cfg.write_protect);
    let w = match set_field(w, 16, LB_DELAY_WIDTH, cfg.lbist_delay as u32) {
        Some(w) => w,
        None => return None,
    };
    set_field(w, 24, 7, cfg.pointer as u32)
}

// The SVD positions, checked at compile time.
const _: () = assert!(matches!(
    cfg_value(CfgSettings { clock: 0, mbist_user: false, pmos_enable: false, write_protect: false, lbist_delay: 0, pointer: 0 }),
    Some(0)
));
const _: () = assert!(matches!(
    cfg_value(CfgSettings { clock: 0, mbist_user: false, pmos_enable: false, write_protect: false, lbist_delay: 0, pointer: 0x80 }),
    None
));

/// Errors of the self-test driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field of the configuration does not fit its bits.
    FieldOutOfRange,
    /// The mask names an error flag that `ERR_STAT` does not have.
    UnknownFlag,
    /// The MBIST control index is above [`MB_CTRL_COUNT`].
    MbControlOutOfRange,
    /// The LBIST group is above [`LB_COUNT`].
    LbOutOfRange,
}

/// The self-test control unit driver.
pub struct Stcu {
    stcu: pac::Stcu,
}

impl Stcu {
    /// Takes STCU. Its settings are left as they are.
    pub fn new(stcu: pac::Stcu) -> Self {
        Self { stcu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::stcu::RegisterBlock {
        &self.stcu
    }

    /// Releases STCU.
    pub fn free(self) -> pac::Stcu {
        self.stcu
    }

    /// Writes the self-test key (`SKC`). The key is the application's, from
    /// the reference manual; the driver does not choose one.
    pub fn write_key(&mut self, key: u32) {
        self.stcu.skc().write(|w| w.set(key));
    }

    /// Writes the configuration (`CFG`). Call [`Stcu::write_key`] first.
    pub fn configure(&mut self, cfg: CfgSettings) -> Result<(), Error> {
        let v = cfg_value(cfg).ok_or(Error::FieldOutOfRange)?;
        self.stcu.cfg().write(|w| w.set(v));
        Ok(())
    }

    /// Starts (`on` = true) or stops the software run of the self-test
    /// (`RUNSW`). The other bits of `RUNSW` are kept.
    pub fn set_software_run(&mut self, on: bool) {
        self.stcu.runsw().modify(|r, w| w.set(with_mask(r.bits(), RUNSW_RUN, on)));
    }

    /// The error flags that are set (`ERR_STAT`, masked with [`ERR_FLAGS`]).
    pub fn errors(&self) -> u32 {
        self.stcu.err_stat().read().bits() & ERR_FLAGS
    }

    /// Clears the error flags in `mask` (`ERR_STAT`, write 1 to clear).
    pub fn clear_errors(&mut self, mask: u32) -> Result<(), Error> {
        if mask & !ERR_FLAGS != 0 {
            return Err(Error::UnknownFlag);
        }
        self.stcu.err_stat().write(|w| w.set(mask));
        Ok(())
    }

    /// The logic self-test status of groups 0 to 3 (`LBS`, 4 bits).
    pub fn lbist_status(&self) -> u32 {
        get_field(self.stcu.lbs().read().bits(), 0, 4)
    }

    /// The logic self-test end status of groups 0 to 3 (`LBE`, 4 bits).
    pub fn lbist_end(&self) -> u32 {
        get_field(self.stcu.lbe().read().bits(), 0, 4)
    }

    /// The memory self-test status (`MBSL`, 27 bits).
    pub fn mbist_status(&self) -> u32 {
        get_field(self.stcu.mbsl().read().bits(), 0, 27)
    }

    /// The memory self-test end status (`MBEL`, 27 bits).
    pub fn mbist_end(&self) -> u32 {
        get_field(self.stcu.mbel().read().bits(), 0, 27)
    }

    fn lb_checked(group: usize) -> Result<usize, Error> {
        if group < LB_COUNT { Ok(group) } else { Err(Error::LbOutOfRange) }
    }

    /// Writes `CTRL` of LBIST group `group` with the fields of [`ctrl_value`].
    /// Call [`Stcu::write_key`] first, as for `CFG`.
    pub fn set_control(&mut self, group: usize, cws: u8, scen_on: u8, scen_off: u8, shs: u8, prpgen: bool, ptr: u8, csm: bool) -> Result<(), Error> {
        let g = Self::lb_checked(group)?;
        let v = ctrl_value(cws, scen_on, scen_off, shs, prpgen, ptr, csm).ok_or(Error::FieldOutOfRange)?;
        self.stcu.lb(g).ctrl().write(|w| w.set(v));
        Ok(())
    }

    /// The `CTRL` register of LBIST group `group`, as read.
    pub fn control(&self, group: usize) -> Result<u32, Error> {
        let g = Self::lb_checked(group)?;
        Ok(self.stcu.lb(g).ctrl().read().bits())
    }

    /// Writes the pattern count control (`PCS`, 26 bits) of LBIST group
    /// `group`. Values above [`PCS_MASK`] are refused.
    pub fn set_pattern_count(&mut self, group: usize, value: u32) -> Result<(), Error> {
        let g = Self::lb_checked(group)?;
        if value > PCS_MASK {
            return Err(Error::FieldOutOfRange);
        }
        self.stcu.lb(g).pcs().write(|w| w.set(value));
        Ok(())
    }

    /// The pattern count control (`PCS`) of LBIST group `group`, as read.
    pub fn pattern_count(&self, group: usize) -> Result<u32, Error> {
        let g = Self::lb_checked(group)?;
        Ok(self.stcu.lb(g).pcs().read().bits() & PCS_MASK)
    }

    /// Writes MBIST control `index` (`MB_CTRL[index]`) with `PTR` and `CSM`.
    pub fn set_mbist_control(&mut self, index: usize, ptr: u8, csm: bool) -> Result<(), Error> {
        if index >= MB_CTRL_COUNT {
            return Err(Error::MbControlOutOfRange);
        }
        let v = mb_ctrl_value(ptr, csm).ok_or(Error::FieldOutOfRange)?;
        self.stcu.mb_ctrl(index).write(|w| w.set(v));
        Ok(())
    }

    /// The MISR registers of LBIST group `group` (`MISRELSW` low, `MISREHSW`
    /// high), as read.
    pub fn misr(&self, group: usize) -> Result<(u32, u32), Error> {
        let g = Self::lb_checked(group)?;
        let lb = self.stcu.lb(g);
        Ok((lb.misrelsw().read().bits(), lb.misrehsw().read().bits()))
    }

    /// Writes the MISR registers of LBIST group `group`.
    pub fn set_misr(&mut self, group: usize, low: u32, high: u32) -> Result<(), Error> {
        let g = Self::lb_checked(group)?;
        let lb = self.stcu.lb(g);
        lb.misrelsw().write(|w| w.set(low));
        lb.misrehsw().write(|w| w.set(high));
        Ok(())
    }

    /// The software copy of the LBIST status (`LBSSW`, 4 bits), as read.
    pub fn lbist_status_sw(&self) -> u32 {
        get_field(self.stcu.lbssw().read().bits(), 0, 4)
    }

    /// The software copy of the LBIST end status (`LBESW`, 4 bits), as read.
    pub fn lbist_end_sw(&self) -> u32 {
        get_field(self.stcu.lbesw().read().bits(), 0, 4)
    }

    /// The software copy of the MBIST status (`MBSLSW`, 27 bits), as read.
    pub fn mbist_status_sw(&self) -> u32 {
        get_field(self.stcu.mbslsw().read().bits(), 0, 27)
    }

    /// The software copy of the MBIST end status (`MBELSW`, 27 bits), as read.
    pub fn mbist_end_sw(&self) -> u32 {
        get_field(self.stcu.mbelsw().read().bits(), 0, 27)
    }

    /// The LBIST restart mask (`LBRMSW`, 16 bits), as read.
    pub fn lbist_restart_mask(&self) -> u32 {
        get_field(self.stcu.lbrmsw().read().bits(), 0, 16)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cfg() -> CfgSettings {
        CfgSettings { clock: 0, mbist_user: false, pmos_enable: false, write_protect: false, lbist_delay: 0, pointer: 0 }
    }

    #[test]
    fn cfg_fields() {
        let mut c = cfg();
        c.clock = 5;
        assert_eq!(cfg_value(c), Some(5));
        c.mbist_user = true;
        c.write_protect = true;
        assert_eq!(cfg_value(c), Some(0x108 | 5));
        c.lbist_delay = 0xAB;
        c.pointer = 0x7F;
        assert_eq!(cfg_value(c), Some(0x7F00_0000 | 0x00AB_0000 | 0x108 | 5));
    }

    #[test]
    fn cfg_range_checks() {
        let mut c = cfg();
        c.clock = 8;
        assert_eq!(cfg_value(c), None);
    }

    #[test]
    fn ctrl_and_mbist_control_fields() {
        assert_eq!(ctrl_value(0x3F, 0xF, 0xF, 0x7, true, 0x7F, true), Some(0xFF0F_FF3F));
        assert_eq!(ctrl_value(0, 0, 0, 0, false, 0x80, false), None, "PTR is 7 bits");
        assert_eq!(mb_ctrl_value(0x7F, true), Some(0xFF00_0000));
        assert_eq!(mb_ctrl_value(0, false), Some(0));
    }

    #[test]
    fn error_flags_are_the_named_bits() {
        assert_eq!(ERR_FLAGS, 0x31B);
        assert_eq!(ERR_FLAGS & (ERR_CFSF | ERR_NCFSF), ERR_CFSF | ERR_NCFSF);
    }
}
