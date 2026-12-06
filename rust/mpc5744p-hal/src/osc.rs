//! Internal and external oscillators (IRCOSC and XOSC, SVD blocks `IRCOSC`
//! and `XOSC`).
//!
//! The internal RC oscillator (IRC, 16 MHz) is the clock after reset. Its
//! user trim (`IRCOSC.CTL[USER_TRIM]`, 5 bits) moves its frequency by a
//! small amount on top of the factory trim, and the C examples use the
//! factory trim as it is.
//!
//! The external oscillator (XOSC, 40 MHz crystal on the DEVKIT board) is
//! switched on and off with the mode entry (`MC_ME.DRUN_MC.XOSCON`, see
//! [`crate::mode`]); its control register holds the start-up counter end
//! value (`EOCV`), the bypass for an external clock input (`OSCBYP`) and
//! the oscillator monitor (`OSCM`, `MON`). The C examples leave the XOSC
//! control register at its reset value, and so does [`Xosc::new`].
//!
//! # Safety assumptions
//!
//! - The user trim changes the system clock frequency. Changing it while
//!   the system clock comes from the IRC changes the timing of every
//!   peripheral that depends on it (the PIT, the eTimer, the UART baud rate);
//!   the caller must reconfigure those or change the trim before they start.
//! - The XOSC bypass and the start-up counter are changed only while the
//!   XOSC is not the system clock source (the mode entry switches the source).
//!
//! # Verification status
//!
//! The fields are encoded from the SVD names. The C examples do not write
//! these registers, so no C value is checked here, and the behaviour on a
//! board is not verified by this crate.

use crate::pac;

/// Errors of the oscillator drivers.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The user trim does not fit its 5 bits.
    TrimOutOfRange,
}

/// `IRCOSC.CTL` with `USER_TRIM` (bits 20:16) set to `trim`, the other
/// bits of `ctl` kept.
pub const fn irc_ctl_with_trim(ctl: u32, trim: u8) -> Result<u32, Error> {
    if trim > 0x1F {
        return Err(Error::TrimOutOfRange);
    }
    Ok((ctl & !(0x1F << 16)) | ((trim as u32) << 16))
}

/// `XOSC.CTL` with the start-up counter end value `EOCV` (bits 23:16),
/// `OSCM` (bit 30) and `OSCBYP` (bit 31) set, the other bits of `ctl`
/// kept.
pub const fn xosc_ctl(ctl: u32, eocv: u8, monitor: bool, bypass: bool) -> u32 {
    let mut v = ctl & !(0xFF << 16 | 1 << 30 | 1 << 31);
    v |= (eocv as u32) << 16;
    if monitor {
        v |= 1 << 30;
    }
    if bypass {
        v |= 1 << 31;
    }
    v
}

// The SVD bit positions, checked at compile time: USER_TRIM@16+5,
// EOCV@16+8, OSCM@30+1, OSCBYP@31+1.
const _: () = assert!(matches!(irc_ctl_with_trim(0, 0x1F), Ok(0x001F_0000)));
const _: () = assert!(xosc_ctl(0, 0xFF, false, false) == 0x00FF_0000);
const _: () = assert!(xosc_ctl(0, 0, true, true) == 0xC000_0000);

/// The internal RC oscillator (IRCOSC).
pub struct Irc {
    irc: pac::Ircosc,
}

impl Irc {
    /// Takes IRCOSC.
    pub fn new(irc: pac::Ircosc) -> Self {
        Self { irc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::ircosc::RegisterBlock {
        &self.irc
    }

    /// Releases IRCOSC.
    pub fn free(self) -> pac::Ircosc {
        self.irc
    }

    /// The user trim (`CTL[USER_TRIM]`).
    pub fn user_trim(&self) -> u8 {
        self.irc.ctl().read().user_trim().bits()
    }

    /// Sets the user trim (`CTL[USER_TRIM]`, 0 to 31).
    pub fn set_user_trim(&mut self, trim: u8) -> Result<(), Error> {
        let ctl = irc_ctl_with_trim(self.irc.ctl().read().bits(), trim)?;
        self.irc.ctl().write(|w| w.set(ctl));
        Ok(())
    }
}

/// The external oscillator (XOSC).
pub struct Xosc {
    xosc: pac::Xosc,
}

impl Xosc {
    /// Takes XOSC.
    pub fn new(xosc: pac::Xosc) -> Self {
        Self { xosc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::xosc::RegisterBlock {
        &self.xosc
    }

    /// Releases XOSC.
    pub fn free(self) -> pac::Xosc {
        self.xosc
    }

    /// Whether the oscillator monitor reports the oscillator as running
    /// (`CTL[MON]`).
    pub fn monitor_status(&self) -> bool {
        self.xosc.ctl().read().mon().bit()
    }

    /// Sets the start-up counter end value (`CTL[EOCV]`), the time the
    /// oscillator is given to start.
    pub fn set_end_of_count(&mut self, eocv: u8) {
        let old = self.xosc.ctl().read().bits();
        let ctl = xosc_ctl(old, eocv, old & (1 << 30) != 0, old & (1 << 31) != 0);
        self.xosc.ctl().write(|w| w.set(ctl));
    }

    /// Sets the external clock input bypass (`CTL[OSCBYP]`) and the monitor
    /// (`CTL[OSCM]`) together.
    pub fn set_bypass_and_monitor(&mut self, bypass: bool, monitor: bool) {
        let old = self.xosc.ctl().read().bits();
        // The end value is bits 23:16, so the low byte of `old >> 16`.
        let ctl = xosc_ctl(old, (old >> 16) as u8, monitor, bypass);
        self.xosc.ctl().write(|w| w.set(ctl));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn trim_keeps_other_bits() {
        assert_eq!(irc_ctl_with_trim(0xFFFF_FFFF, 0), Ok(0xFFE0_FFFF));
        assert_eq!(irc_ctl_with_trim(0, 5), Ok(0x0005_0000));
        assert_eq!(irc_ctl_with_trim(0, 32), Err(Error::TrimOutOfRange));
    }

    #[test]
    fn xosc_fields() {
        assert_eq!(xosc_ctl(0, 0x12, false, false), 0x0012_0000);
        assert_eq!(xosc_ctl(0x8000_0000, 0, true, false), 0x4000_0000);
        assert_eq!(xosc_ctl(0x0000_0080, 0, false, false), 0x80, "other bits are kept");
    }
}
