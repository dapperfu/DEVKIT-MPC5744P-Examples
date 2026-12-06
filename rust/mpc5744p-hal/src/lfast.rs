//! Low-voltage fast serial link (LFAST_0, SVD block `LFAST_0`): the module
//! control, the PLL, the interrupt enables and flags, and the status.
//!
//! `MCR` enables the data path (`DATAEN`), the transmitter (`TXEN`), the
//! receiver (`RXEN`) and the master (`MSEN`), and holds the clear-to-send and
//! the data-rate-frame enables. `PLLCR` sets the PLL divider: `PREDIV` (2
//! bits), `FBDIV` (6 bits) and `FDIVEN`. `TIER`, `RIER` and `RIIER` enable the
//! transmit, receive and idle-interrupt events, and `TISR`, `RISR` and `RIISR`
//! hold their flags (write 1 to clear). `GSR` and `DFSR` hold the link status.
//!
//! The SVD gives the field names and positions. The meaning of the PLL
//! dividers and of the link modes comes from the reference manual. The C
//! examples enable the LFAST clock (`MC_CGM` AC5) and do not use the link, so
//! there is no C reference for the controller.
//!
//! Partial coverage: the transmit and receive data registers (`UNSTDR`,
//! `UNSRDR`), the transmit and receive counters, the low-power and the
//! wake-up registers (`TMCR`, `ALCR`, `SLCR`, `RFCR`, `PLLLSR`), the coding
//! and the sideband registers (`COCR`, `ICR`, `PICR`, `LCR`, `UNSTCR`,
//! `UNSRSR`) are reachable through [`Lfast::regs`].
//!
//! # Safety assumptions
//!
//! - The PLL is changed only while the transmitter and receiver are disabled,
//!   so no frame is sent at a wrong rate. The application disables them first.
//! - The link carries data that the application checks; the driver does not
//!   check the data.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! link has not been run on a board from this crate.

use crate::bits::{set_field, with_bit, with_mask};
use crate::pac;

/// `MCR.DATAEN`: the data path is enabled.
pub const MCR_DATAEN: u32 = 1 << 0;
/// `MCR.CTSEN`: clear-to-send is enabled.
pub const MCR_CTSEN: u32 = 1 << 3;
/// `MCR.TXEN`: the transmitter is enabled.
pub const MCR_TXEN: u32 = 1 << 13;
/// `MCR.RXEN`: the receiver is enabled.
pub const MCR_RXEN: u32 = 1 << 14;
/// `MCR.DRFEN`: the data-rate frame is enabled.
pub const MCR_DRFEN: u32 = 1 << 15;
/// `MCR.MSEN`: the module is the master.
pub const MCR_MSEN: u32 = 1 << 31;

/// `PLLCR.FDIVEN`: the feedback divider is enabled.
pub const PLLCR_FDIVEN: u32 = 1 << 8;

/// `TIER`/`TISR.TXDTIE` and `TXDTF`: the transmit data event.
pub const TX_DATA: u32 = 1 << 0;
/// `TIER`/`TISR.TXOVIE` and `TXOVF`: the transmit overflow event.
pub const TX_OVERFLOW: u32 = 1 << 16;
/// `RIER`/`RISR.RXDIE` and `RXDF`: the receive data event.
pub const RX_DATA: u32 = 1 << 2;
/// `RIER`/`RISR.RXOFIE` and `RXOFF`: the receive overflow event.
pub const RX_OVERFLOW: u32 = 1 << 19;

// The SVD positions, checked at compile time.
const _: () = assert!(MCR_DATAEN == 1 && MCR_TXEN == 0x2000 && MCR_RXEN == 0x4000 && MCR_MSEN == 0x8000_0000);
const _: () = assert!(PLLCR_FDIVEN == 0x100);
const _: () = assert!(TX_OVERFLOW == 1 << 16 && RX_OVERFLOW == 1 << 19);

/// Errors of the LFAST driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// The PLL is in use: the transmitter or the receiver is enabled.
    LinkEnabled,
}

/// The `PLLCR` value: `PREDIV` 1:0, `FBDIV` 7:2, `FDIVEN` 8. `None` if a
/// field does not fit.
pub const fn pllcr_value(prediv: u8, fbdiv: u8, feedback_enable: bool) -> Option<u32> {
    let w = match set_field(0, 0, 2, prediv as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 2, 6, fbdiv as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 8, feedback_enable))
}

/// The LFAST_0 controller driver.
pub struct Lfast {
    lfast: pac::Lfast0,
}

impl Lfast {
    /// Takes LFAST_0. The controller is left as it is.
    pub fn new(lfast: pac::Lfast0) -> Self {
        Self { lfast }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::lfast_0::RegisterBlock {
        &self.lfast
    }

    /// Releases LFAST_0.
    pub fn free(self) -> pac::Lfast0 {
        self.lfast
    }

    /// Sets or clears the transmitter and receiver enables (`MCR.TXEN`,
    /// `MCR.RXEN`), keeping the other bits.
    pub fn set_link_enable(&mut self, tx: bool, rx: bool) {
        self.lfast.mcr().modify(|r, w| {
            let v = with_mask(r.bits(), MCR_TXEN | MCR_RXEN, false);
            w.set(v | if tx { MCR_TXEN } else { 0 } | if rx { MCR_RXEN } else { 0 })
        });
    }

    /// Sets or clears the master and data-path enables (`MCR.MSEN`,
    /// `MCR.DATAEN`), keeping the other bits.
    pub fn set_master_and_data(&mut self, master: bool, data: bool) {
        self.lfast.mcr().modify(|r, w| {
            let v = with_mask(r.bits(), MCR_MSEN | MCR_DATAEN, false);
            w.set(v | if master { MCR_MSEN } else { 0 } | if data { MCR_DATAEN } else { 0 })
        });
    }

    /// Writes the PLL divider (`PLLCR`). Only while the transmitter and the
    /// receiver are disabled.
    pub fn set_pll(&mut self, prediv: u8, fbdiv: u8, feedback_enable: bool) -> Result<(), Error> {
        let link = self.lfast.mcr().read().bits() & (MCR_TXEN | MCR_RXEN) != 0;
        if link {
            return Err(Error::LinkEnabled);
        }
        let v = pllcr_value(prediv, fbdiv, feedback_enable).ok_or(Error::FieldOutOfRange)?;
        self.lfast.pllcr().write(|w| w.set(v));
        Ok(())
    }

    /// Sets or clears the transmit interrupt enables in `mask` (`TIER`).
    pub fn set_tx_interrupts(&mut self, mask: u32, on: bool) {
        self.lfast.tier().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
    }

    /// Sets or clears the receive interrupt enables in `mask` (`RIER`).
    pub fn set_rx_interrupts(&mut self, mask: u32, on: bool) {
        self.lfast.rier().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
    }

    /// The transmit flags that are set (`TISR`).
    pub fn tx_flags(&self) -> u32 {
        self.lfast.tisr().read().bits()
    }

    /// The receive flags that are set (`RISR`).
    pub fn rx_flags(&self) -> u32 {
        self.lfast.risr().read().bits()
    }

    /// Clears the transmit flags in `mask` (`TISR`, write 1 to clear).
    pub fn clear_tx_flags(&mut self, mask: u32) {
        self.lfast.tisr().write(|w| w.set(mask));
    }

    /// Clears the receive flags in `mask` (`RISR`, write 1 to clear).
    pub fn clear_rx_flags(&mut self, mask: u32) {
        self.lfast.risr().write(|w| w.set(mask));
    }

    /// The link status (`GSR`), as read.
    pub fn status(&self) -> u32 {
        self.lfast.gsr().read().bits()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pll_fields() {
        assert_eq!(pllcr_value(3, 0, false), Some(3));
        assert_eq!(pllcr_value(0, 0x3F, true), Some(0x3F << 2 | PLLCR_FDIVEN));
        assert_eq!(pllcr_value(4, 0, false), None, "PREDIV is 2 bits");
        assert_eq!(pllcr_value(0, 0x40, false), None, "FBDIV is 6 bits");
    }

    #[test]
    fn event_bits_match_their_registers() {
        assert_eq!(TX_DATA, 1);
        assert_eq!(RX_DATA, 4);
    }
}
