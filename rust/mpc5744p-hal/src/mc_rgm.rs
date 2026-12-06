//! Reset generation module (MC_RGM, SVD block `MC_RGM`).
//!
//! The MC_RGM records the events that reset the device, and decides for each
//! event what it does: whether it resets (`*RD`, reset disable), whether the
//! reset is bidirectional (`*BRE`), and whether a functional event takes the
//! short sequence (`FESS`) or an alternate request (`FEAR`). Two groups of
//! events exist: destructive events (`DES`, `DERD`, `DBRE`) and functional
//! events (`FES`, `FERD`, `FEAR`, `FBRE`, `FESS`). The escalation thresholds
//! `FRET` and `DRET` (4 bits each) count the events before the reset is
//! escalated.
//!
//! The SVD gives the field names and positions. The event names below are
//! the SVD's; their meaning, and the write-1-to-clear of `DES` and `FES`, come
//! from the reference manual. The C examples do not use this block (it is
//! only in the device header), so there is no C reference.
//!
//! # Safety assumptions
//!
//! - Disabling the reset of an event (`*RD`) removes that protection. The
//!   application sets it only for events its safety concept handles in
//!   another way, and the driver does not set any disable by default.
//! - The status registers are cleared only for the events the caller names,
//!   so an event recorded by another part of the system is not lost.
//! - An event mask that names a bit outside its register is refused, so a
//!   typo cannot silently change the reset configuration.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! reset behaviour has not been exercised on a board from this crate.

use crate::bits::{get_field, set_field, with_mask};
use crate::pac;

/// Destructive event: power-on reset (`POR`).
pub const D_POR: u32 = 1 << 0;
/// Destructive event: software destructive reset (`SOFT_DEST`).
pub const D_SOFT_DEST: u32 = 1 << 3;
/// Destructive event: FCCU reset request (`FFRR`).
pub const D_FFRR: u32 = 1 << 4;
/// Destructive event: sum-up failure (`SUF`).
pub const D_SUF: u32 = 1 << 5;
/// Destructive event: external reset (`EDR`).
pub const D_EDR: u32 = 1 << 8;
/// Destructive event: fault input failure (`FIF`).
pub const D_FIF: u32 = 1 << 9;
/// Destructive event: temperature sensor reset (`TSR_DEST`).
pub const D_TSR_DEST: u32 = 1 << 23;
/// Destructive event: voltage reset (`VOR_DEST`).
pub const D_VOR_DEST: u32 = 1 << 24;

/// The destructive events, the bits of `DES`, `DERD` and `DBRE`.
pub const DESTRUCTIVE: u32 =
    D_POR | D_SOFT_DEST | D_FFRR | D_SUF | D_EDR | D_FIF | D_TSR_DEST | D_VOR_DEST;

/// Functional event: external reset (`EXR`).
pub const F_EXR: u32 = 1 << 0;
/// Functional event: self-test done (`ST_DONE`).
pub const F_ST_DONE: u32 = 1 << 2;
/// Functional event: software functional reset (`SOFT_FUNC`).
pub const F_SOFT_FUNC: u32 = 1 << 3;
/// Functional event: FCCU hard reset (`FCCU_HARD`).
pub const F_FCCU_HARD: u32 = 1 << 5;
/// Functional event: FCCU soft reset (`FCCU_SOFT`).
pub const F_FCCU_SOFT: u32 = 1 << 6;
/// Functional event: JTAG functional reset (`JTAG_FUNC`).
pub const F_JTAG_FUNC: u32 = 1 << 10;
/// Functional event: temperature sensor reset (`TSR_FUNC`).
pub const F_TSR_FUNC: u32 = 1 << 23;
/// Functional event: voltage reset (`VOR_FUNC`).
pub const F_VOR_FUNC: u32 = 1 << 24;

/// The functional events, the bits of `FES`, `FERD`, `FBRE` and `FESS`.
pub const FUNCTIONAL: u32 =
    F_EXR | F_ST_DONE | F_SOFT_FUNC | F_FCCU_HARD | F_FCCU_SOFT | F_JTAG_FUNC | F_TSR_FUNC | F_VOR_FUNC;

/// The functional events that have an alternate request (`FEAR`).
pub const FEAR_EVENTS: u32 = F_JTAG_FUNC | F_TSR_FUNC | F_VOR_FUNC;

// The SVD positions, checked at compile time.
const _: () = assert!(D_VOR_DEST == 1 << 24 && D_EDR == 1 << 8);
const _: () = assert!(F_EXR == 1 && F_VOR_FUNC == 1 << 24);
const _: () = assert!(FEAR_EVENTS & !FUNCTIONAL == 0);

/// Errors of the reset generator driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The mask names an event that the register does not have.
    UnknownEvent,
    /// The escalation threshold does not fit its 4 bits.
    ThresholdOutOfRange,
}

/// The reset generation module driver.
pub struct McRgm {
    rgm: pac::McRgm,
}

impl McRgm {
    /// Takes MC_RGM. Its settings are left as they are.
    pub fn new(rgm: pac::McRgm) -> Self {
        Self { rgm }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::mc_rgm::RegisterBlock {
        &self.rgm
    }

    /// Releases MC_RGM.
    pub fn free(self) -> pac::McRgm {
        self.rgm
    }

    fn destructive(mask: u32) -> Result<u32, Error> {
        if mask & !DESTRUCTIVE != 0 {
            Err(Error::UnknownEvent)
        } else {
            Ok(mask)
        }
    }

    fn functional(mask: u32) -> Result<u32, Error> {
        if mask & !FUNCTIONAL != 0 {
            Err(Error::UnknownEvent)
        } else {
            Ok(mask)
        }
    }

    /// The destructive events that have occurred (`DES`).
    pub fn destructive_events(&self) -> u32 {
        self.rgm.des().read().bits() & DESTRUCTIVE
    }

    /// Clears the destructive events in `mask` (`DES`, write 1 to clear).
    pub fn clear_destructive_events(&mut self, mask: u32) -> Result<(), Error> {
        let m = Self::destructive(mask)?;
        self.rgm.des().write(|w| w.set(m));
        Ok(())
    }

    /// Disables (`on` = true) or enables the reset of the destructive events
    /// in `mask` (`DERD`).
    pub fn set_destructive_reset_disable(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        let m = Self::destructive(mask)?;
        self.rgm.derd().modify(|r, w| w.set(with_mask(r.bits(), m, on)));
        Ok(())
    }

    /// Sets or clears the bidirectional reset of the destructive events in
    /// `mask` (`DBRE`).
    pub fn set_destructive_bidirectional(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        let m = Self::destructive(mask)?;
        self.rgm.dbre().modify(|r, w| w.set(with_mask(r.bits(), m, on)));
        Ok(())
    }

    /// The functional events that have occurred (`FES`).
    pub fn functional_events(&self) -> u32 {
        self.rgm.fes().read().bits() & FUNCTIONAL
    }

    /// Clears the functional events in `mask` (`FES`, write 1 to clear).
    pub fn clear_functional_events(&mut self, mask: u32) -> Result<(), Error> {
        let m = Self::functional(mask)?;
        self.rgm.fes().write(|w| w.set(m));
        Ok(())
    }

    /// Disables (`on` = true) or enables the reset of the functional events
    /// in `mask` (`FERD`).
    pub fn set_functional_reset_disable(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        let m = Self::functional(mask)?;
        self.rgm.ferd().modify(|r, w| w.set(with_mask(r.bits(), m, on)));
        Ok(())
    }

    /// Sets or clears the alternate request of the functional events in
    /// `mask` (`FEAR`). Only the events in [`FEAR_EVENTS`] have one.
    pub fn set_functional_alternate(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        if mask & !FEAR_EVENTS != 0 {
            return Err(Error::UnknownEvent);
        }
        self.rgm.fear().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        Ok(())
    }

    /// Sets or clears the bidirectional reset of the functional events in
    /// `mask` (`FBRE`).
    pub fn set_functional_bidirectional(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        let m = Self::functional(mask)?;
        self.rgm.fbre().modify(|r, w| w.set(with_mask(r.bits(), m, on)));
        Ok(())
    }

    /// Sets or clears the short sequence of the functional events in `mask`
    /// (`FESS`).
    pub fn set_functional_short_sequence(&mut self, mask: u32, on: bool) -> Result<(), Error> {
        let m = Self::functional(mask)?;
        self.rgm.fess().modify(|r, w| w.set(with_mask(r.bits(), m, on)));
        Ok(())
    }

    /// Sets the functional escalation threshold (`FRET`, 4 bits).
    pub fn set_functional_escalation(&mut self, threshold: u8) -> Result<(), Error> {
        let v = set_field(0, 0, 4, u32::from(threshold)).ok_or(Error::ThresholdOutOfRange)?;
        self.rgm.fret().write(|w| w.set(v as u8));
        Ok(())
    }

    /// Sets the destructive escalation threshold (`DRET`, 4 bits).
    pub fn set_destructive_escalation(&mut self, threshold: u8) -> Result<(), Error> {
        let v = set_field(0, 0, 4, u32::from(threshold)).ok_or(Error::ThresholdOutOfRange)?;
        self.rgm.dret().write(|w| w.set(v as u8));
        Ok(())
    }

    /// The functional escalation threshold currently set (`FRET`).
    pub fn functional_escalation(&self) -> u8 {
        get_field(u32::from(self.rgm.fret().read().bits()), 0, 4) as u8
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn event_masks_cover_the_svd_fields() {
        // Destructive TSR and VOR share bit positions with functional TSR and
        // VOR, but they are bits of different registers.
        assert_eq!(DESTRUCTIVE, 0x0180_0339);
        assert_eq!(FUNCTIONAL, 0x0180_046D);
    }

    #[test]
    fn mask_check_refuses_unknown_bits() {
        assert_eq!(McRgm::destructive(D_POR), Ok(D_POR));
        assert_eq!(McRgm::destructive(1 << 1), Err(Error::UnknownEvent));
        assert_eq!(McRgm::functional(1 << 31), Err(Error::UnknownEvent));
    }

    #[test]
    fn threshold_fits_four_bits() {
        assert_eq!(set_field(0, 0, 4, 15), Some(15));
        assert_eq!(set_field(0, 0, 4, 16), None);
    }
}
