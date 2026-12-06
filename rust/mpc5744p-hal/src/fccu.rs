//! Fault collection and control unit (FCCU, SVD block `FCCU`).
//!
//! The FCCU collects the faults the device reports, the non-critical faults
//! NCF 0 to 95, and reacts to them: an alarm interrupt, a reset, or the
//! FAULT pin. Its configuration is protected by keys. Every change to the
//! configuration takes the FCCU through its operations (`CTRL[OPR]`), each
//! of which is confirmed by `CTRL[OPS] == 3`:
//!
//! - [`Fccu::enter_config`] (OP1, with the `CTRLK` key and `TRANS_LOCK`
//!   unlocked first) is needed before the reaction settings change;
//! - [`Fccu::enter_normal`] (OP2, with its key) goes back to normal mode;
//! - [`Fccu::clear_ncf_status`] clears one word of `NCF_S`, which needs the
//!   `NCFK` key in front of the write;
//! - [`Fccu::read_ncf_status`] reads `NCF_S` through OP10.
//!
//! [`Fccu::simulate_fault`] raises an NCF through `NCFF`, which is how the
//! C example `FCCU_MPC5744P` fakes a fault on SW1.
//!
//! The key values, operation numbers and the sequences are those of the C
//! example `FCCU_MPC5744P` (`main.c`, `FCCU_Init()` and `SIUL_ISR()`).
//!
//! # Safety assumptions
//!
//! - Every operation is bounded: a wait for `OPS` gives up after
//!   [`POLL_LIMIT`] reads and returns [`Error::Timeout`], so a stuck FCCU
//!   cannot hang the caller.
//! - The reaction settings (`NCF_CFG`, `NCFS_CFG`, `NCF_E`, `NCF_TOE`) are
//!   written with read-modify-write, as the C example does; their writes
//!   are only accepted in CONFIG mode, so [`Fccu::configure_ncf`] requires
//!   the caller to have called [`Fccu::enter_config`] first.
//! - The FCCU's own register protection (`TRANS_LOCK`, `PERMNT_LOCK`) is
//!   not changed here; `PERMNT_LOCK` is permanent and is left to the
//!   application.
//!
//! # Verification status
//!
//! The register values and sequences are taken from the C example. The Rust
//! driver has not been run on a board, and the NCF-to-reaction mapping of
//! the C example's comments has not been checked against the reference
//! manual here.

use crate::pac;

/// The number of non-critical faults (NCF 0 to 95).
pub const NCF_COUNT: u8 = 96;

/// The poll limit of [`Fccu::wait_done`] before it gives up.
pub const POLL_LIMIT: u32 = 1_000_000;

/// `NCFK` key that unlocks the next write to an `NCF_S` word.
pub const KEY_NCF: u32 = 0xAB34_98FE;
/// `CTRLK` key for OP1 (enter CONFIG mode).
pub const KEY_CONFIG: u32 = 0x9137_56AF;
/// `CTRLK` key for OP2 (return to NORMAL mode).
pub const KEY_NORMAL: u32 = 0x825A_132B;
/// `TRANS_LOCK` value that unlocks the configuration.
pub const TRANS_LOCK_UNLOCK: u32 = 0xBC;

/// OP1: enter CONFIG mode.
pub const OP_CONFIG: u8 = 0x1;
/// OP2: return to NORMAL mode.
pub const OP_NORMAL: u8 = 0x2;
/// OP3: the operation the C example runs before it reads `STAT`.
pub const OP_READ_STAT: u8 = 0x3;
/// OP10: read `NCF_S` into the register.
pub const OP_READ_NCF_S: u8 = 0xA;

/// `CTRL[OPS]` value of a finished, successful operation.
pub const OPS_DONE: u8 = 0x3;

/// The `CTRL` value of an operation (`CTRL.R = opr`, `OPR` in bits 4:0).
pub const fn ctrl_value(opr: u8) -> u32 {
    (opr & 0x1F) as u32
}

/// `CTRL[OPS]` of a `CTRL` value (bits 7:6).
pub const fn ops_of(ctrl: u32) -> u8 {
    ((ctrl >> 6) & 0x3) as u8
}

/// The word of `NCF_S`, `NCF_CFG`, ... and the bit mask of NCF `ncf`
/// (`NCF_x[ncf / 32]`, bit `ncf % 32`), or `None` for an NCF that does not
/// exist.
pub const fn ncf_word_mask(ncf: u8) -> Option<(usize, u32)> {
    if ncf >= NCF_COUNT {
        None
    } else {
        Some(((ncf / 32) as usize, 1 << (ncf % 32)))
    }
}

/// `word` with the bits of `mask` set or cleared.
pub const fn with_bits(word: u32, mask: u32, on: bool) -> u32 {
    if on { word | mask } else { word & !mask }
}

// The values the C example writes, checked at compile time.
const _: () = assert!(KEY_CONFIG == 0x9137_56AF);
const _: () = assert!(KEY_NORMAL == 0x825A_132B);
const _: () = assert!(ctrl_value(OP_CONFIG) == 0x1);
const _: () = assert!(ctrl_value(OP_READ_NCF_S) == 0xA);
// OPS is bits 7:6 of CTRL (SVD: OPS@6+2), OPR bits 4:0 (OPR@0+5).
const _: () = assert!(ops_of(0x0000_00C0) == OPS_DONE);
const _: () = assert!(ops_of(0x0000_001F) == 0);
// NCF 7 is bit 7 of word 0 (C: NCF_CFG[0] = 0x80).
const _: () = assert!(matches!(ncf_word_mask(7), Some((0, 0x80))));

/// Errors of the FCCU driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// An operation did not finish within [`POLL_LIMIT`] reads.
    Timeout,
    /// The NCF number is not below [`NCF_COUNT`].
    NcfOutOfRange,
}

/// The reaction settings of one NCF, as written by [`Fccu::configure_ncf`].
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct NcfConfig {
    /// NCF is software recoverable (`NCF_CFG[n]`, the C example's "SW
    /// recoverable fault").
    pub sw_recoverable: bool,
    /// Short functional reset as the reaction (`NCFS_CFG[n]`, as the C
    /// example's comment describes it).
    pub short_functional_reset: bool,
    /// The NCF is enabled (`NCF_E[n]`).
    pub enabled: bool,
    /// The NCF starts the time-out, and so the ALARM and FAULT sequence
    /// (`NCF_TOE[n]`).
    pub timeout: bool,
}

/// The FCCU driver.
pub struct Fccu {
    fccu: pac::Fccu,
}

impl Fccu {
    /// Takes the FCCU. Its mode is left as it is.
    pub fn new(fccu: pac::Fccu) -> Self {
        Self { fccu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::fccu::RegisterBlock {
        &self.fccu
    }

    /// Releases the FCCU.
    pub fn free(self) -> pac::Fccu {
        self.fccu
    }

    /// The operating state of the FCCU (`STAT[STATUS]`, 3 bits).
    pub fn status(&self) -> u8 {
        self.fccu.stat().read().status().bits()
    }

    /// Whether the alarm interrupt is pending (`IRQ_STAT[ALRM_STAT]`).
    pub fn alarm_pending(&self) -> bool {
        self.fccu.irq_stat().read().alrm_stat().bit()
    }

    /// Waits until `CTRL[OPS]` reports a finished operation.
    fn wait_done(&self) -> Result<(), Error> {
        for _ in 0..POLL_LIMIT {
            if ops_of(self.fccu.ctrl().read().bits()) == OPS_DONE {
                return Ok(());
            }
        }
        Err(Error::Timeout)
    }

    /// Runs operation `opr` (`CTRL.R = opr`) and waits for it.
    fn operate(&mut self, opr: u8) -> Result<(), Error> {
        self.fccu.ctrl().write(|w| w.set(ctrl_value(opr)));
        self.wait_done()
    }

    /// Enters CONFIG mode (OP1): `TRANS_LOCK` unlocked, the OP1 key, then
    /// OP1, as `FCCU_Init()` does.
    pub fn enter_config(&mut self) -> Result<(), Error> {
        self.fccu.trans_lock().write(|w| w.set(TRANS_LOCK_UNLOCK));
        self.fccu.ctrlk().write(|w| w.set(KEY_CONFIG));
        self.operate(OP_CONFIG)
    }

    /// Returns to NORMAL mode (OP2) with the OP2 key.
    pub fn enter_normal(&mut self) -> Result<(), Error> {
        self.fccu.ctrlk().write(|w| w.set(KEY_NORMAL));
        self.operate(OP_NORMAL)
    }

    /// Clears the faults of `NCF_S` word `word` (the write of all ones after
    /// the `NCFK` key, as the C example's ALARM interrupt handler does).
    pub fn clear_ncf_status(&mut self, word: usize) -> Result<(), Error> {
        if word >= NCF_COUNT as usize / 32 {
            return Err(Error::NcfOutOfRange);
        }
        self.fccu.ncfk().write(|w| w.set(KEY_NCF));
        self.fccu.ncf_s(word).write(|w| w.set(0xFFFF_FFFF));
        self.wait_done()
    }

    /// Reads `NCF_S` word `word` through OP10 (the C example then checks
    /// `NCF_S[0] & 0x80` for NCF 7).
    pub fn read_ncf_status(&mut self, word: usize) -> Result<u32, Error> {
        if word >= NCF_COUNT as usize / 32 {
            return Err(Error::NcfOutOfRange);
        }
        self.operate(OP_READ_NCF_S)?;
        Ok(self.fccu.ncf_s(word).read().bits())
    }

    /// Sets the reaction of NCF `ncf` (read-modify-write of its bits in
    /// `NCF_CFG`, `NCFS_CFG`, `NCF_E` and `NCF_TOE`). Only in CONFIG mode.
    pub fn configure_ncf(&mut self, ncf: u8, cfg: NcfConfig) -> Result<(), Error> {
        let (word, mask) = ncf_word_mask(ncf).ok_or(Error::NcfOutOfRange)?;
        self.fccu
            .ncf_cfg(word)
            .modify(|r, wr| wr.set(with_bits(r.bits(), mask, cfg.sw_recoverable)));
        self.fccu
            .ncfs_cfg(word)
            .modify(|r, wr| wr.set(with_bits(r.bits(), mask, cfg.short_functional_reset)));
        self.fccu
            .ncf_e(word)
            .modify(|r, wr| wr.set(with_bits(r.bits(), mask, cfg.enabled)));
        self.fccu
            .ncf_toe(word)
            .modify(|r, wr| wr.set(with_bits(r.bits(), mask, cfg.timeout)));
        Ok(())
    }

    /// Enables or disables the alarm interrupt of NCF `ncf`
    /// (`IRQ_ALARM_EN[n]`, as the C example does for NCF 7).
    pub fn set_alarm_interrupt(&mut self, ncf: u8, on: bool) -> Result<(), Error> {
        let (word, mask) = ncf_word_mask(ncf).ok_or(Error::NcfOutOfRange)?;
        self.fccu
            .irq_alarm_en(word)
            .modify(|r, w| w.set(with_bits(r.bits(), mask, on)));
        Ok(())
    }

    /// Sets the NCF time-out counter (`NCF_TO`), in the FCCU's 16 MHz IRC
    /// clock ticks.
    pub fn set_ncf_timeout(&mut self, ticks: u32) {
        self.fccu.ncf_to().write(|w| w.set(ticks));
    }

    /// Simulates fault `ncf` (`NCFF[FNCFC] = ncf`, the C example's SW1
    /// handler).
    pub fn simulate_fault(&mut self, ncf: u8) -> Result<(), Error> {
        if ncf >= NCF_COUNT {
            return Err(Error::NcfOutOfRange);
        }
        // SAFETY: every value of the 7-bit field is a valid NCF number, and
        // `ncf` was checked against NCF_COUNT above.
        self.fccu.ncff().write(|w| unsafe { w.fncfc().bits(ncf) });
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ncf_words_and_bits() {
        assert_eq!(ncf_word_mask(0), Some((0, 1)));
        assert_eq!(ncf_word_mask(7), Some((0, 0x80)));
        assert_eq!(ncf_word_mask(31), Some((0, 0x8000_0000)));
        assert_eq!(ncf_word_mask(32), Some((1, 1)));
        assert_eq!(ncf_word_mask(95), Some((2, 0x8000_0000)));
        assert_eq!(ncf_word_mask(96), None);
    }

    #[test]
    fn operation_and_status_fields() {
        assert_eq!(ctrl_value(OP_CONFIG), 1);
        assert_eq!(ctrl_value(0x23), 0x3, "OPR is 5 bits");
        assert_eq!(ops_of(0x40), 1);
        assert_eq!(ops_of(0x80), 2);
        assert_eq!(ops_of(0xC0), OPS_DONE);
    }

    #[test]
    fn bit_updates_keep_other_bits() {
        assert_eq!(with_bits(0, 0x80, true), 0x80);
        assert_eq!(with_bits(0xFF, 0x80, false), 0x7F);
        assert_eq!(with_bits(0x80, 0x80, true), 0x80);
    }

    #[test]
    fn keys_match_the_c_example() {
        assert_eq!(KEY_NCF, 0xAB3498FE);
        assert_eq!(KEY_CONFIG, 0x913756AF);
        assert_eq!(KEY_NORMAL, 0x825A132B);
    }
}
