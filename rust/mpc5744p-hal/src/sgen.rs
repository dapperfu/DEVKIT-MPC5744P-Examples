//! Sine wave generator (SGEN_0, SVD block `SGEN_0`).
//!
//! The SGEN produces a sine wave on a pin, for the FlexPWM to synchronise
//! with (the C example `SGEN_FlexPWM_MPC5744P`). `CTRL` sets the output
//! frequency (`IOFREQ`, 16 bits), the amplitude (`IOAMPL`, 4 bits, 0xF is
//! the maximum) and the power down (`PDS`). The new settings take effect when
//! `LDOS` (load on the next cycle) is set, so the C example clears `LDOS`,
//! writes the settings and sets it again. [`Sgen::configure`] does the same.
//!
//! `STAT` reports the phase (`PHERR`), frequency (`FERR`) and sine (`SERR`)
//! errors of the generator.
//!
//! # Safety assumptions
//!
//! - The generator drives a pin, so its output is only as safe as the pin's
//!   configuration and the load the application puts on it. The amplitude
//!   and frequency are not checked against the load.
//! - The trigger inputs (`TRIG_EN`, `TRIG_SEL`) and the synchronisation mask
//!   (`SEMASK`) are not changed by this driver.
//!
//! # Verification status
//!
//! The C example's settings are encoded and checked at compile time. The
//! generator's output has not been checked on a board from this crate.

use crate::bits::{get_field, set_field, with_bit};
use crate::pac;

/// Highest `IOFREQ` value (16 bits).
pub const MAX_FREQUENCY: u16 = u16::MAX;
/// Highest `IOAMPL` value (4 bits; 0xF is the maximum amplitude).
pub const MAX_AMPLITUDE: u8 = 0xF;

/// The settings of the generator, as the C example's `SGEN_Init()` writes
/// them.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SgenConfig {
    /// Output frequency (`IOFREQ`).
    pub frequency: u16,
    /// Output amplitude (`IOAMPL`, 0 to 15).
    pub amplitude: u8,
    /// Power down the generator (`PDS`).
    pub power_down: bool,
}

/// The error flags of `STAT`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SgenStatus {
    /// Phase error (`PHERR`).
    pub phase_error: bool,
    /// Frequency error (`FERR`).
    pub frequency_error: bool,
    /// Sine error (`SERR`).
    pub sine_error: bool,
}

impl SgenStatus {
    /// Decodes a `STAT` value.
    pub const fn from_stat(stat: u32) -> Self {
        Self {
            phase_error: stat & (1 << 18) != 0,
            frequency_error: stat & (1 << 19) != 0,
            sine_error: stat & (1 << 23) != 0,
        }
    }
}

/// `CTRL` with `LDOS` (bit 31) set to `load` and the settings of `cfg`
/// written (`IOFREQ` 15:0, `PDS` 16, `IOAMPL` 29:26), the other bits of
/// `ctrl` kept. `None` if the amplitude does not fit its 4 bits.
pub const fn ctrl_with(ctrl: u32, cfg: SgenConfig, load: bool) -> Option<u32> {
    let w = match set_field(ctrl, 0, 16, cfg.frequency as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_bit(w, 16, cfg.power_down);
    let w = match set_field(w, 26, 4, cfg.amplitude as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 31, load))
}

/// The `CTRL` value of `cfg` with `LDOS` clear, as the C example writes it
/// before it loads it: the settings are in place, and `LDOS` is set
/// afterwards with [`Sgen::load`].
pub const fn settings_value(cfg: SgenConfig) -> Option<u32> {
    ctrl_with(0, cfg, false)
}

// The C example's values, checked at compile time: IOFREQ 128, IOAMPL 0xF
// (bits 29:26), PDS 0, LDOS set afterwards.
const _: () = assert!(matches!(
    settings_value(SgenConfig { frequency: 128, amplitude: 0xF, power_down: false }),
    Some(0x3C00_0080)
));
const _: () = assert!(get_field(0x3C00_0080, 26, 4) == 0xF);

/// Errors of the SGEN driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The amplitude does not fit its 4 bits.
    AmplitudeOutOfRange,
}

/// The sine wave generator driver.
pub struct Sgen {
    sgen: pac::Sgen0,
}

impl Sgen {
    /// Takes SGEN_0. The settings are left as they are.
    pub fn new(sgen: pac::Sgen0) -> Self {
        Self { sgen }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::sgen_0::RegisterBlock {
        &self.sgen
    }

    /// Releases SGEN_0.
    pub fn free(self) -> pac::Sgen0 {
        self.sgen
    }

    /// Writes the settings of `cfg` with `LDOS` clear, as the C example does
    /// before it loads them. Call [`Sgen::load`] to make them take effect.
    pub fn configure(&mut self, cfg: SgenConfig) -> Result<(), Error> {
        let ctrl = settings_value(cfg).ok_or(Error::AmplitudeOutOfRange)?;
        self.sgen.ctrl().write(|w| w.set(ctrl));
        Ok(())
    }

    /// Loads the settings (`CTRL.LDOS = 1`).
    pub fn load(&mut self) {
        self.sgen.ctrl().modify(|r, w| w.set(with_bit(r.bits(), 31, true)));
    }

    /// The error flags (`STAT`).
    pub fn status(&self) -> SgenStatus {
        SgenStatus::from_stat(self.sgen.stat().read().bits())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn settings_fields() {
        let cfg = SgenConfig { frequency: 128, amplitude: 0xF, power_down: false };
        assert_eq!(settings_value(cfg), Some(0x3C00_0080));
        assert_eq!(ctrl_with(0, cfg, true), Some(0xBC00_0080), "LDOS is bit 31");
        let pds = SgenConfig { frequency: 0, amplitude: 0, power_down: true };
        assert_eq!(settings_value(pds), Some(0x0001_0000));
        let bad = SgenConfig { frequency: 0, amplitude: 16, power_down: false };
        assert_eq!(settings_value(bad), None);
    }

    #[test]
    fn status_flags() {
        let st = SgenStatus::from_stat(1 << 19 | 1 << 23);
        assert!(!st.phase_error);
        assert!(st.frequency_error);
        assert!(st.sine_error);
    }
}
