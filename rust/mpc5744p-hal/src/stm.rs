//! System timer module (STM_0, SVD block `STM_0`).
//!
//! A 32-bit up-counter, clocked by the system clock divided by
//! `CR.CPS + 1`, that counts while `CR.TEN` is set. It pauses while the core
//! is halted by a debugger when `CR.FRZ` is set. Four compare channels: the
//! flag `CIR[n].CIF` is set when `CNT` equals `CMP[n]` and the channel is
//! enabled (`CCR[n].CEN`); the flag is cleared by writing 1 to it.
//!
//! # Safety assumptions
//!
//! - `CNT` wraps every 2^32 counts. Elapsed time must be computed with
//!   wrapping subtraction ([`elapsed`]), and a compare value must lie in the
//!   next 2^31 counts for a compare to be meaningful.
//! - Enabling a channel with a compare value already passed waits for the
//!   next wrap; the caller checks the value against the counter.
//!
//! # Verification status
//!
//! The register encodings are checked at compile time and by host unit
//! tests. The timer is not verified on a board from this crate.

use crate::bits::{set_field_masked, with_bit};
use crate::pac;

/// The number of compare channels (0 to 3).
pub const CHANNELS: usize = 4;

/// The value `CR` takes: `CPS` (bits 15:8), `FRZ` (bit 1), `TEN` (bit 0).
pub const fn cr_value(cr: u32, prescaler: u8, freeze: bool, enable: bool) -> u32 {
    let w = set_field_masked(cr, 8, 8, prescaler as u32);
    let w = with_bit(w, 1, freeze);
    with_bit(w, 0, enable)
}

/// `CCR` with `CEN` (bit 0) set to `on`.
pub const fn ccr_value(ccr: u32, on: bool) -> u32 {
    with_bit(ccr, 0, on)
}

/// Ticks from `start` to `now`, with the 32-bit wrap of `CNT` taken into
/// account.
pub const fn elapsed(start: u32, now: u32) -> u32 {
    now.wrapping_sub(start)
}

// The SVD positions, checked at compile time: CPS@8+8, FRZ@1, TEN@0, CEN@0.
const _: () = assert!(cr_value(0, 0, true, true) == 0x3);
const _: () = assert!(cr_value(0, 0xFF, false, false) == 0xFF00);
const _: () = assert!(ccr_value(0, true) == 1);

/// Errors of the STM driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The channel is not below [`CHANNELS`].
    ChannelOutOfRange,
}

/// The system timer driver.
pub struct Stm {
    stm: pac::Stm0,
}

impl Stm {
    /// Takes STM_0. The counter is left as it is.
    pub fn new(stm: pac::Stm0) -> Self {
        Self { stm }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::stm_0::RegisterBlock {
        &self.stm
    }

    /// Releases STM_0.
    pub fn free(self) -> pac::Stm0 {
        self.stm
    }

    fn check(ch: usize) -> Result<(), Error> {
        if ch < CHANNELS { Ok(()) } else { Err(Error::ChannelOutOfRange) }
    }

    /// Sets the prescaler (`CR.CPS`): the counter clock is the system clock
    /// divided by `prescaler + 1`. Takes effect while the counter is stopped
    /// or at once.
    pub fn set_prescaler(&mut self, prescaler: u8) {
        self.stm.cr().modify(|r, w| w.set(set_field_masked(r.bits(), 8, 8, prescaler as u32)));
    }

    /// Stops the counter while the core is halted (`CR.FRZ`).
    pub fn freeze_in_debug(&mut self, on: bool) {
        self.stm.cr().modify(|r, w| w.set(with_bit(r.bits(), 1, on)));
    }

    /// Starts the counter (`CR.TEN = 1`).
    pub fn start(&mut self) {
        self.stm.cr().modify(|r, w| w.set(with_bit(r.bits(), 0, true)));
    }

    /// Stops the counter (`CR.TEN = 0`).
    pub fn stop(&mut self) {
        self.stm.cr().modify(|r, w| w.set(with_bit(r.bits(), 0, false)));
    }

    /// The counter value (`CNT`).
    pub fn count(&self) -> u32 {
        self.stm.cnt().read().bits()
    }

    /// Sets the compare value of channel `ch` (`CMP[ch]`).
    pub fn set_compare(&mut self, ch: usize, value: u32) -> Result<(), Error> {
        Self::check(ch)?;
        self.write_cmp(ch, value);
        Ok(())
    }

    /// Enables or disables channel `ch` (`CCR[ch].CEN`).
    pub fn enable_channel(&mut self, ch: usize, on: bool) -> Result<(), Error> {
        Self::check(ch)?;
        match ch {
            0 => self.stm.channel(0).ccr().modify(|r, w| w.set(ccr_value(r.bits(), on))),
            1 => self.stm.channel(1).ccr().modify(|r, w| w.set(ccr_value(r.bits(), on))),
            2 => self.stm.channel(2).ccr().modify(|r, w| w.set(ccr_value(r.bits(), on))),
            _ => self.stm.channel(3).ccr().modify(|r, w| w.set(ccr_value(r.bits(), on))),
        };
        Ok(())
    }

    /// Whether channel `ch` has matched since its flag was cleared (`CIR[ch].CIF`).
    pub fn interrupt_pending(&self, ch: usize) -> Result<bool, Error> {
        Self::check(ch)?;
        Ok(match ch {
            0 => self.stm.channel(0).cir().read().cif().bit(),
            1 => self.stm.channel(1).cir().read().cif().bit(),
            2 => self.stm.channel(2).cir().read().cif().bit(),
            _ => self.stm.channel(3).cir().read().cif().bit(),
        })
    }

    /// Clears the flag of channel `ch` (writes 1 to `CIR[ch].CIF`).
    pub fn clear_interrupt(&mut self, ch: usize) -> Result<(), Error> {
        Self::check(ch)?;
        match ch {
            0 => self.stm.channel(0).cir().write(|w| w.set(1)),
            1 => self.stm.channel(1).cir().write(|w| w.set(1)),
            2 => self.stm.channel(2).cir().write(|w| w.set(1)),
            _ => self.stm.channel(3).cir().write(|w| w.set(1)),
        };
        Ok(())
    }

    fn write_cmp(&mut self, ch: usize, value: u32) {
        match ch {
            0 => self.stm.channel(0).cmp().write(|w| w.set(value)),
            1 => self.stm.channel(1).cmp().write(|w| w.set(value)),
            2 => self.stm.channel(2).cmp().write(|w| w.set(value)),
            _ => self.stm.channel(3).cmp().write(|w| w.set(value)),
        };
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn control_register_fields() {
        assert_eq!(cr_value(0, 3, false, false), 0x300);
        assert_eq!(cr_value(0x300, 0, true, false), 0x002);
        assert_eq!(cr_value(0, 1, true, true), 0x103);
    }

    #[test]
    fn elapsed_across_the_wrap() {
        assert_eq!(elapsed(10, 25), 15);
        assert_eq!(elapsed(u32::MAX - 4, 5), 10);
    }
}
