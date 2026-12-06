//! Serial interface (SIPI_0, SVD block `SIPI_0`): the module control, the four
//! channels (`CCR0` to `CCR3`, with their status, interrupt, timeout, CRC,
//! address and data registers) and the error flags.
//!
//! `MCR` enables the module (`MOEN`, `TEN`), holds the initialisation and
//! halt requests (`INIT`, `HALT`), the freeze in debug (`FRZ`), the prescaler
//! (`PRSCLR`) and the interrupt enables (`MCRIE`, `CRCIE`). Each channel `n`
//! has its configuration `CCRn` (`DEN`, `WRT`, `RRT`, `IDT`, `ST`, `CHEN`,
//! the word length `WL` and `TC`), its interrupt enables `CIRn`, its status
//! `CSRn`, and its address and data registers `CARn` and `CDRn`. `ERR` holds
//! the per-channel error flags.
//!
//! The SVD gives the field names and positions. The meanings of the word
//! length and of the transfer codes come from the reference manual. The C
//! examples do not use the block, so there is no C reference.
//!
//! Partial coverage: the software reset (`MCR.SR`), the frame limits
//! (`MAXCR`, `ARR`, `ACR`) and the channel timeout and CRC registers
//! (`CTORn`, `CCRCn`) are reachable through [`Sipi::regs`]; the reset is not
//! wrapped because it stops every channel at once, which the application
//! decides.
//!
//! # Safety assumptions
//!
//! - A channel is configured while it is disabled (`CHEN` clear). The
//!   application disables the channel before it changes its configuration.
//! - A halt or an initialisation request stops the traffic of every channel.
//! - Waits are bounded; a status that does not change gives
//!   [`Error::Timeout`].
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! interface has not been run on a board from this crate.

use crate::bits::{get_field, set_field, with_bit, with_mask};
use crate::pac;

/// The number of channels (0 to 3).
pub const CHANNELS: usize = 4;

/// `MCR.MOEN`: the module output is enabled.
pub const MCR_MOEN: u32 = 1 << 1;
/// `MCR.INIT`: initialisation request.
pub const MCR_INIT: u32 = 1 << 2;
/// `MCR.TEN`: the timer is enabled.
pub const MCR_TEN: u32 = 1 << 3;
/// `MCR.MCRIE`: the module interrupt enable.
pub const MCR_MCRIE: u32 = 1 << 9;
/// `MCR.HALT`: halt request.
pub const MCR_HALT: u32 = 1 << 29;
/// `MCR.FRZ`: freeze in debug.
pub const MCR_FRZ: u32 = 1 << 31;

/// `CCRn.DEN`: the channel is in the data mode.
pub const CCR_DEN: u32 = 1 << 0;
/// `CCRn.CHEN`: the channel is enabled.
pub const CCR_CHEN: u32 = 1 << 5;
/// `CCRn.TC`: the transfer complete bit (bit 16).
pub const CCR_TC: u32 = 1 << 16;

/// `CIRn.TCIE`: the transfer complete interrupt enable.
pub const CIR_TCIE: u32 = 1 << 3;
/// `CIRn.TOIE`: the time-out interrupt enable.
pub const CIR_TOIE: u32 = 1 << 2;

// The SVD positions, checked at compile time.
const _: () = assert!(MCR_MOEN == 2 && MCR_TEN == 8 && MCR_FRZ == 0x8000_0000 && MCR_HALT == 1 << 29);
const _: () = assert!(CCR_CHEN == 0x20 && CCR_TC == 0x1_0000);
const _: () = assert!(CIR_TCIE == 8 && CIR_TOIE == 4);

/// The word length of `CCRn.WL` (bits 7:6), 2 bits.
pub const fn ccr_word_length(ccr: u32) -> u8 {
    get_field(ccr, 6, 2) as u8
}

/// The `CCRn` value of a channel: `DEN` 0, `WRT` 1, `RRT` 2, `IDT` 3, `ST` 4,
/// `CHEN` 5, `WL` 7:6, `TC` 16. `None` if `word_length` does not fit 2 bits.
pub const fn ccr_value(data: bool, write: bool, read: bool, enable: bool, word_length: u8) -> Option<u32> {
    let w = with_bit(0, 0, data);
    let w = with_bit(w, 1, write);
    let w = with_bit(w, 2, read);
    let w = with_bit(w, 5, enable);
    set_field(w, 6, 2, word_length as u32)
}

/// Errors of the SIPI driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// The channel number is not below 4.
    ChannelOutOfRange,
    /// The channel is enabled, so its configuration cannot change.
    ChannelEnabled,
    /// A status bit did not change within [`POLL_LIMIT`] polls.
    Timeout,
}

/// The number of polls of a status bit before [`Error::Timeout`].
pub const POLL_LIMIT: u32 = 1_000_000;

/// The serial interface driver.
pub struct Sipi {
    sipi: pac::Sipi0,
}

impl Sipi {
    /// Takes SIPI_0. The interface is left as it is.
    pub fn new(sipi: pac::Sipi0) -> Self {
        Self { sipi }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::sipi_0::RegisterBlock {
        &self.sipi
    }

    /// Releases SIPI_0.
    pub fn free(self) -> pac::Sipi0 {
        self.sipi
    }

    fn check(ch: usize) -> Result<(), Error> {
        if ch < CHANNELS { Ok(()) } else { Err(Error::ChannelOutOfRange) }
    }

    /// Sets or clears the module control bits in `mask` (`MCR`), keeping the
    /// others. Use the `MCR_*` constants.
    pub fn set_module_control(&mut self, mask: u32, on: bool) {
        self.sipi.mcr().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
    }

    /// Writes the configuration of channel `ch` (`CCRn`). The channel must be
    /// disabled.
    pub fn configure_channel(&mut self, ch: usize, data: bool, write: bool, read: bool, word_length: u8) -> Result<(), Error> {
        Self::check(ch)?;
        if self.channel_enabled(ch)? {
            return Err(Error::ChannelEnabled);
        }
        let v = ccr_value(data, write, read, false, word_length).ok_or(Error::FieldOutOfRange)?;
        self.write_ccr(ch, v);
        Ok(())
    }

    /// Enables or disables channel `ch` (`CCRn.CHEN`), keeping the other bits.
    pub fn enable_channel(&mut self, ch: usize, on: bool) -> Result<(), Error> {
        Self::check(ch)?;
        let v = with_mask(self.read_ccr(ch), CCR_CHEN, on);
        self.write_ccr(ch, v);
        Ok(())
    }

    /// Whether channel `ch` is enabled.
    pub fn channel_enabled(&self, ch: usize) -> Result<bool, Error> {
        Self::check(ch)?;
        Ok(self.read_ccr(ch) & CCR_CHEN != 0)
    }

    /// The channel's configuration word (`CCRn`), as read.
    pub fn channel_config(&self, ch: usize) -> Result<u32, Error> {
        Self::check(ch)?;
        Ok(self.read_ccr(ch))
    }

    /// Sets or clears the interrupt enables in `mask` of channel `ch`
    /// (`CIRn`).
    pub fn set_channel_interrupts(&mut self, ch: usize, mask: u32, on: bool) -> Result<(), Error> {
        Self::check(ch)?;
        match ch {
            0 => self.sipi.cir0().modify(|r, w| w.set(with_mask(r.bits(), mask, on))),
            1 => self.sipi.cir1().modify(|r, w| w.set(with_mask(r.bits(), mask, on))),
            2 => self.sipi.cir2().modify(|r, w| w.set(with_mask(r.bits(), mask, on))),
            _ => self.sipi.cir3().modify(|r, w| w.set(with_mask(r.bits(), mask, on))),
        };
        Ok(())
    }

    /// The status of channel `ch` (`CSRn`), as read.
    pub fn channel_status(&self, ch: usize) -> Result<u32, Error> {
        Self::check(ch)?;
        Ok(match ch {
            0 => self.sipi.csr0().read().bits(),
            1 => self.sipi.csr1().read().bits(),
            2 => self.sipi.csr2().read().bits(),
            _ => self.sipi.csr3().read().bits(),
        })
    }

    /// The error flags that are set (`ERR`).
    pub fn errors(&self) -> u32 {
        self.sipi.err().read().bits()
    }

    /// Clears the error flags in `mask` (`ERR`, write 1 to clear).
    pub fn clear_errors(&mut self, mask: u32) {
        self.sipi.err().write(|w| w.set(mask));
    }

    fn read_ccr(&self, ch: usize) -> u32 {
        match ch {
            0 => self.sipi.ccr0().read().bits(),
            1 => self.sipi.ccr1().read().bits(),
            2 => self.sipi.ccr2().read().bits(),
            _ => self.sipi.ccr3().read().bits(),
        }
    }

    fn write_ccr(&mut self, ch: usize, v: u32) {
        match ch {
            0 => self.sipi.ccr0().write(|w| w.set(v)),
            1 => self.sipi.ccr1().write(|w| w.set(v)),
            2 => self.sipi.ccr2().write(|w| w.set(v)),
            _ => self.sipi.ccr3().write(|w| w.set(v)),
        };
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn channel_config_fields() {
        assert_eq!(ccr_value(true, false, false, true, 0), Some(0x21));
        assert_eq!(ccr_value(false, true, true, false, 3), Some(0xC0 | 0x6));
        assert_eq!(ccr_value(false, false, false, false, 4), None, "WL is 2 bits");
        assert_eq!(ccr_word_length(0xC0), 3);
    }
}
