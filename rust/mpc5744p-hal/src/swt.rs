//! Software watchdog timer (SWT_0, SVD block `SWT_0`).
//!
//! The watchdog counts down from `TO` (the time-out, in clock ticks) and
//! resets the system, or raises an interrupt with `CR.ITR`, when it expires.
//! The application restarts the count by writing the service sequence to
//! `SR`. The control register `CR` and the time-outs are locked against
//! changes by the soft lock `CR.SLK` and the hard lock `CR.HLK`, which are
//! unlocked by writing the key sequence to `SK`.
//!
//! The keys and the service sequence are the ones the MPC57xx SWT uses
//! (`0xC520` then `0xD928` to unlock, `0xA602` then `0xB480` to service).
//! They are not in the SVD, so they are not checked against the SVD here.
//!
//! # Safety assumptions
//!
//! - Servicing the watchdog is the application's safety mechanism. The
//!   service sequence must run from the code that proves the system is
//!   alive; a service from an interrupt that runs while the main code is
//!   stuck defeats the watchdog.
//! - [`Swt::configure`] changes the reset behaviour, so it runs only while
//!   `CR` is unlocked (after [`Swt::unlock`]).
//! - The hard lock is not set by this driver: once set, it stays set until
//!   reset.
//!
//! # Verification status
//!
//! The register encodings are checked at compile time and by host unit
//! tests. The keys are the MPC57xx SWT's, not verified on a board here.

use crate::bits::{get_field, set_field_masked, with_bit};
use crate::pac;

/// First unlock key, written to `SK` (the unlock needs both keys in order).
pub const UNLOCK_KEY_1: u16 = 0xC520;
/// Second unlock key, written to `SK` after [`UNLOCK_KEY_1`].
pub const UNLOCK_KEY_2: u16 = 0xD928;
/// First service key, written to `SR`.
pub const SERVICE_KEY_1: u16 = 0xA602;
/// Second service key, written to `SR` after [`SERVICE_KEY_1`].
pub const SERVICE_KEY_2: u16 = 0xB480;

/// The settings of the watchdog that [`Swt::configure`] writes to `CR`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SwtConfig {
    /// The watchdog is enabled (`CR.WEN`). It can be enabled, not disabled,
    /// once the soft lock is set.
    pub enable: bool,
    /// Stop the watchdog while the core is halted by a debugger (`CR.FRZ`).
    pub freeze_in_debug: bool,
    /// Stop the watchdog in STOP mode (`CR.STP`).
    pub stop_in_stop_mode: bool,
    /// Raise an interrupt instead of a reset when the time-out expires
    /// (`CR.ITR`).
    pub interrupt_instead_of_reset: bool,
    /// Windowed mode: the service must come within the window (`CR.WND`).
    pub window_mode: bool,
    /// Reset on an invalid access to the watchdog (`CR.RIA`).
    pub reset_on_invalid_access: bool,
    /// The service mode (`CR.SMD`, 2 bits), as the reference manual defines
    /// the values.
    pub service_mode: u8,
    /// The master map (`CR.MAP0`..`MAP7`): bit `n` gives master `n` the right
    /// to service the watchdog.
    pub master_map: u8,
}

/// `CR` value of `cfg` with the other bits of `cr` kept. The `MAP` bits are
/// LSB-0 positions 31 - n for master n.
pub const fn cr_value(cr: u32, cfg: SwtConfig) -> u32 {
    let mut w = with_bit(cr, 0, cfg.enable);
    w = with_bit(w, 1, cfg.freeze_in_debug);
    w = with_bit(w, 2, cfg.stop_in_stop_mode);
    w = with_bit(w, 6, cfg.interrupt_instead_of_reset);
    w = with_bit(w, 7, cfg.window_mode);
    w = with_bit(w, 8, cfg.reset_on_invalid_access);
    w = set_field_masked(w, 9, 2, cfg.service_mode as u32);
    let mut n = 0;
    while n < 8 {
        w = with_bit(w, 31 - n, cfg.master_map & (1 << n) != 0);
        n += 1;
    }
    w
}

/// The `SMD` field of `cr` (bits 10:9).
pub const fn service_mode_of(cr: u32) -> u8 {
    get_field(cr, 9, 2) as u8
}

// The SVD positions and the keys, checked at compile time: WEN@0, SMD@9+2,
// MAP7@24 and MAP0@31.
const _: () = assert!(cr_value(0, SwtConfig {
    enable: true,
    freeze_in_debug: false,
    stop_in_stop_mode: false,
    interrupt_instead_of_reset: false,
    window_mode: false,
    reset_on_invalid_access: false,
    service_mode: 0,
    master_map: 0,
}) == 1);
const _: () = assert!(cr_value(0, SwtConfig {
    enable: false,
    freeze_in_debug: false,
    stop_in_stop_mode: false,
    interrupt_instead_of_reset: false,
    window_mode: false,
    reset_on_invalid_access: false,
    service_mode: 0,
    master_map: 0x80,
}) == 1 << 24);
const _: () = assert!(UNLOCK_KEY_1 == 0xC520 && UNLOCK_KEY_2 == 0xD928);
const _: () = assert!(SERVICE_KEY_1 == 0xA602 && SERVICE_KEY_2 == 0xB480);

/// Errors of the watchdog driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The service mode does not fit its 2 bits.
    ServiceModeOutOfRange,
}

/// The software watchdog driver.
pub struct Swt {
    swt: pac::Swt0,
}

impl Swt {
    /// Takes SWT_0. The watchdog is left as it is.
    pub fn new(swt: pac::Swt0) -> Self {
        Self { swt }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::swt_0::RegisterBlock {
        &self.swt
    }

    /// Releases SWT_0.
    pub fn free(self) -> pac::Swt0 {
        self.swt
    }

    /// Unlocks `CR` and the time-outs with the two unlock keys (`SK`).
    pub fn unlock(&mut self) {
        self.swt.sk().write(|w| w.set(u32::from(UNLOCK_KEY_1)));
        self.swt.sk().write(|w| w.set(u32::from(UNLOCK_KEY_2)));
    }

    /// Writes the settings of `cfg` to `CR`. Call [`Swt::unlock`] first if
    /// the soft lock is set.
    pub fn configure(&mut self, cfg: SwtConfig) -> Result<(), Error> {
        if cfg.service_mode > 3 {
            return Err(Error::ServiceModeOutOfRange);
        }
        let cr = self.swt.cr().read().bits();
        self.swt.cr().write(|w| w.set(cr_value(cr, cfg)));
        Ok(())
    }

    /// Sets the time-out, in clock ticks (`TO`).
    pub fn set_timeout(&mut self, ticks: u32) {
        self.swt.to().write(|w| w.set(ticks));
    }

    /// Sets the window start, in clock ticks (`WN`), for windowed mode.
    pub fn set_window(&mut self, ticks: u32) {
        self.swt.wn().write(|w| w.set(ticks));
    }

    /// Services the watchdog: writes the two service keys to `SR`, which
    /// restarts the count from `TO`.
    pub fn service(&mut self) {
        self.swt.sr().write(|w| w.set(u32::from(SERVICE_KEY_1)));
        self.swt.sr().write(|w| w.set(u32::from(SERVICE_KEY_2)));
    }

    /// The counter value (`CO`).
    pub fn counter(&self) -> u32 {
        self.swt.co().read().bits()
    }

    /// Whether the time-out interrupt is pending (`IR.TIF`).
    pub fn interrupt_pending(&self) -> bool {
        self.swt.ir().read().tif().bit()
    }

    /// Clears the time-out interrupt flag (writes 1 to `IR.TIF`).
    pub fn clear_interrupt(&mut self) {
        self.swt.ir().write(|w| w.set(1));
    }

    /// Sets the soft lock (`CR.SLK`), which protects `CR` and the time-outs
    /// until the unlock keys are written. The driver never clears it.
    pub fn soft_lock(&mut self) {
        self.swt.cr().modify(|r, w| w.set(with_bit(r.bits(), 4, true)));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cfg() -> SwtConfig {
        SwtConfig {
            enable: false,
            freeze_in_debug: false,
            stop_in_stop_mode: false,
            interrupt_instead_of_reset: false,
            window_mode: false,
            reset_on_invalid_access: false,
            service_mode: 0,
            master_map: 0,
        }
    }

    #[test]
    fn control_bits() {
        let mut c = cfg();
        c.freeze_in_debug = true;
        assert_eq!(cr_value(0, c), 0x2);
        c.service_mode = 2;
        assert_eq!(cr_value(0, c), 0x2 | 2 << 9);
        assert_eq!(service_mode_of(0x2 | 2 << 9), 2);
    }

    #[test]
    fn master_map_bits() {
        let mut c = cfg();
        c.master_map = 0b0000_0001;
        assert_eq!(cr_value(0, c), 1 << 31, "master 0 is bit 31");
        c.master_map = 0b1000_0000;
        assert_eq!(cr_value(0, c), 1 << 24, "master 7 is bit 24");
    }

    #[test]
    fn keys_are_the_documented_pairs() {
        assert_eq!(UNLOCK_KEY_1, 0xC520);
        assert_eq!(SERVICE_KEY_2, 0xB480);
    }
}
