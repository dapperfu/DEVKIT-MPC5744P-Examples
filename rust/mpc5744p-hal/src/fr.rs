//! FlexRay controller (FR_0, SVD block `FR_0`): the module and channel
//! enables, the protocol operation command, the interrupt enables and flags,
//! the channel error flags and the protocol status.
//!
//! The controller has two channels, A and B. `MCR` enables the module (`MEN`)
//! and each channel, and selects the clock and the bit rate. `POCR` sends the
//! protocol operation command (`POCCMD`) that starts and stops the protocol.
//! `GIFER` and `PIER0`/`PIER1` enable the interrupts, `PIFR0`/`PIFR1` and
//! `CHIERFR` hold their flags (write 1 to clear), and `PSR0` to `PSR3` hold the
//! protocol status.
//!
//! The SVD gives the field names and positions. The meanings of the bit rate
//! (`BITRATE`), the clock select (`CLKSEL`), the protocol command codes
//! (`POCCMD`) and the status values come from the reference manual. The C
//! examples do not use the FlexRay controller, so there is no C reference.
//!
//! Partial coverage: the message buffers (`MBDSR`, `MBSSUTR`, the message
//! buffer cycle and filter registers), the slot counters and the timing
//! (`MTCTR`, `CYCTR`, `SLTCTAR`, `SLTCTBR`, `RTCORVR`, `OFCORVR`), the sync
//! frame filters (`SFCNTR`, `SFTCCSR`, `SFIDRFR`, `SFIDAFVR`, `SFIDAFMR`) and
//! the timer and the node-memory registers are not encoded here. A driver
//! for them needs the cluster configuration, which the application owns, and
//! they are reachable through [`Fr::regs`].
//!
//! # Safety assumptions
//!
//! - The protocol parameters (cycle length, slot count, bit rate) must agree
//!   with the other nodes on the cluster. The application configures them
//!   before it enables the module.
//! - Disabling a channel or the module stops its traffic; the application
//!   does this only in a state its safety concept allows.
//! - Waits for the command to be accepted are bounded and return
//!   [`Error::Timeout`].
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! controller has not been run on a board from this crate.

use crate::bits::{get_field, set_field, with_bit, with_mask};
use crate::pac;

/// `MCR.MEN`: the module is enabled.
pub const MCR_MEN: u16 = 1 << 15;
/// `MCR.CHB`: channel B is enabled.
pub const MCR_CHB: u16 = 1 << 12;
/// `MCR.CHA`: channel A is enabled.
pub const MCR_CHA: u16 = 1 << 11;
/// `MCR.CLKSEL`: the clock select.
pub const MCR_CLKSEL: u16 = 1 << 4;

/// `POCR.BSY_WMC`: the controller is busy with a command.
pub const POCR_BSY: u16 = 1 << 7;

/// `GIFER.MIE`: the module interrupt enable.
pub const GIFER_MIE: u16 = 1 << 7;
/// `GIFER.CHIE`: the channel interrupt enable.
pub const GIFER_CHIE: u16 = 1 << 5;
/// `GIFER.TBIE`: the transmit buffer interrupt enable.
pub const GIFER_TBIE: u16 = 1 << 0;
/// `GIFER.RBIE`: the receive buffer interrupt enable.
pub const GIFER_RBIE: u16 = 1 << 1;

/// `CHIERFR` bits, the channel error flags (write 1 to clear).
pub const CHIERFR_FID_EF: u16 = 1 << 5;
/// `CHIERFR.MBU_EF`: a message buffer update error.
pub const CHIERFR_MBU_EF: u16 = 1 << 9;
/// `CHIERFR.LCK_EF`: a lock error.
pub const CHIERFR_LCK_EF: u16 = 1 << 8;

/// `PSR0.PROTSTATE` (bits 10:8): the protocol state.
const PSR0_PROTSTATE_SHIFT: u32 = 8;
const PSR0_PROTSTATE_WIDTH: u32 = 3;

/// The number of polls of a busy flag before [`Error::Timeout`].
pub const POLL_LIMIT: u32 = 1_000_000;

// The SVD positions, checked at compile time.
const _: () = assert!(MCR_MEN == 0x8000 && MCR_CHA == 0x800 && MCR_CHB == 0x1000);
const _: () = assert!(POCR_BSY == 0x80 && GIFER_MIE == 0x80 && GIFER_CHIE == 0x20);
const _: () = assert!(CHIERFR_MBU_EF == 0x200 && CHIERFR_LCK_EF == 0x100);

/// Errors of the FlexRay driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// The controller stayed busy for [`POLL_LIMIT`] polls.
    Timeout,
}

/// The `MCR` value: `MEN` 15, `CHB` 12, `CHA` 11, `CLKSEL` 4 and `BITRATE`
/// 3:1 (the reference manual's bit-rate code). `None` if `bitrate` does not
/// fit its 3 bits.
pub const fn mcr_value(module: bool, channel_a: bool, channel_b: bool, clock_select: bool, bitrate: u8) -> Option<u16> {
    let w = match set_field(0, 1, 3, bitrate as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_bit(w, 4, clock_select);
    let w = with_bit(w, 11, channel_a);
    let w = with_bit(w, 12, channel_b);
    let w = with_bit(w, 15, module);
    Some(w as u16)
}

/// The `POCR.POCCMD` field value of a command code (4 bits, the reference
/// manual's codes). `None` if `command` does not fit.
pub const fn pocr_command(command: u8) -> Option<u16> {
    match set_field(0, 0, 4, command as u32) {
        Some(w) => Some(w as u16),
        None => None,
    }
}

/// The protocol state (`PSR0.PROTSTATE`) of a `PSR0` value.
pub const fn protocol_state(psr0: u16) -> u8 {
    get_field(psr0 as u32, PSR0_PROTSTATE_SHIFT, PSR0_PROTSTATE_WIDTH) as u8
}

// Field checks of the encoders, at compile time.
const _: () = assert!(mcr_value(true, true, false, false, 0).unwrap() == 0x8800);
const _: () = assert!(pocr_command(0xF).unwrap() == 0xF);
const _: () = assert!(pocr_command(0x10).is_none());
const _: () = assert!(protocol_state(0x0500) == 5);

/// The FlexRay controller driver.
pub struct Fr {
    fr: pac::Fr0,
}

impl Fr {
    /// Takes FR_0. The controller is left as it is.
    pub fn new(fr: pac::Fr0) -> Self {
        Self { fr }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::fr_0::RegisterBlock {
        &self.fr
    }

    /// Releases FR_0.
    pub fn free(self) -> pac::Fr0 {
        self.fr
    }

    /// Writes `MCR` with the settings of [`mcr_value`].
    pub fn configure(
        &mut self,
        module: bool,
        channel_a: bool,
        channel_b: bool,
        clock_select: bool,
        bitrate: u8,
    ) -> Result<(), Error> {
        let v = mcr_value(module, channel_a, channel_b, clock_select, bitrate).ok_or(Error::FieldOutOfRange)?;
        self.fr.mcr().write(|w| w.set(v));
        Ok(())
    }

    /// Sends a protocol operation command (`POCR.POCCMD`), after waiting for
    /// the controller to be free of a previous command.
    pub fn send_command(&mut self, command: u8) -> Result<(), Error> {
        let c = pocr_command(command).ok_or(Error::FieldOutOfRange)?;
        self.wait_not_busy()?;
        self.fr.pocr().modify(|r, w| w.set(with_mask(u32::from(r.bits()), 0xF, false) as u16 | c));
        Ok(())
    }

    fn wait_not_busy(&self) -> Result<(), Error> {
        for _ in 0..POLL_LIMIT {
            if self.fr.pocr().read().bits() & POCR_BSY == 0 {
                return Ok(());
            }
        }
        Err(Error::Timeout)
    }

    /// Sets or clears the global interrupt enables in `mask` (`GIFER`).
    pub fn set_global_interrupts(&mut self, mask: u16, on: bool) {
        self.fr.gifer().modify(|r, w| w.set(with_mask(u32::from(r.bits()), u32::from(mask), on) as u16));
    }

    /// The protocol interrupt flags, `PIFR0` in the low half and `PIFR1` in
    /// the high half.
    pub fn interrupt_flags(&self) -> u32 {
        u32::from(self.fr.pifr0().read().bits()) | u32::from(self.fr.pifr1().read().bits()) << 16
    }

    /// Clears the protocol interrupt flags in `mask` (`PIFR0` low half,
    /// `PIFR1` high half; write 1 to clear).
    pub fn clear_interrupt_flags(&mut self, mask: u32) {
        self.fr.pifr0().write(|w| w.set(mask as u16));
        self.fr.pifr1().write(|w| w.set((mask >> 16) as u16));
    }

    /// The channel error flags that are set (`CHIERFR`).
    pub fn channel_errors(&self) -> u16 {
        self.fr.chierfr().read().bits()
    }

    /// Clears the channel error flags in `mask` (`CHIERFR`, write 1 to clear).
    pub fn clear_channel_errors(&mut self, mask: u16) {
        self.fr.chierfr().write(|w| w.set(mask));
    }

    /// The protocol state (from `PSR0`, see [`protocol_state`]).
    pub fn state(&self) -> u8 {
        protocol_state(self.fr.psr0().read().bits())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mcr_channels_and_bitrate() {
        assert_eq!(mcr_value(true, true, true, false, 0), Some(MCR_MEN | MCR_CHA | MCR_CHB));
        assert_eq!(mcr_value(false, false, false, true, 7), Some(MCR_CLKSEL | 0xE));
        assert_eq!(mcr_value(false, false, false, false, 8), None);
    }

    #[test]
    fn command_field_is_four_bits() {
        assert_eq!(pocr_command(0), Some(0));
        assert_eq!(pocr_command(15), Some(15));
        assert_eq!(pocr_command(16), None);
    }

    #[test]
    fn interrupt_flag_split() {
        let mask = 0x0001_0002u32;
        assert_eq!(mask as u16, 2);
        assert_eq!((mask >> 16) as u16, 1);
    }
}
