//! Sensor receiver (SRX_0 and SRX_1, SVD blocks `SRX_0` and `SRX_1`): the
//! global control, the channel enables and the DMA and ready controls, and per
//! channel the clock prescaler, the status, the interrupt enables and the
//! fast message.
//!
//! The receiver has two channels, 0 and 1. `GBL_CTRL` holds the global
//! enables (`SENT_EN`, `DBG_FRZ`, `FAST_CLR`, `FIFO_EN`), the FIFO watermark
//! (`FIFOWM`) and the time-stamp prescaler (`TSPRSC`). `CHNL_EN` enables the
//! channels. Each channel `n` has its clock control `CH[n].CLK_CTRL`, its
//! error and event status `CH[n].STATUS`, its interrupt enables
//! `CH[n].CONFIG` (the `IE_*` bits sit at the same positions as the status
//! flags they enable), and the received fast message `CHANNEL[n].FMSG_*`.
//!
//! The SVD gives the field names and positions. The meaning of the status
//! flags and of the message nibbles comes from the reference manual. The C
//! examples do not use the block, so there is no C reference.
//!
//! Partial coverage: the slow message registers (`SMSG_*`), the DMA request
//! and ready registers beyond the enables (`FDMA_CTRL`, `SDMA_CTRL`,
//! `FRDY_IE`, `SRDY_IE`) are only written as raw values through
//! [`Srx::regs`]; the data-control register `DATA_CTRL1` is not encoded.
//!
//! # Safety assumptions
//!
//! - A sensor message is checked by its CRC and its status before the
//!   application acts on its data; [`FastMessage`] only decodes the bits.
//! - Error interrupts are enabled by the application for the errors its safety
//!   concept handles; the driver enables only the bits the caller names.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! receiver has not been run on a board from this crate.

use crate::bits::{get_field, set_field, with_mask};
use crate::pac;
use core::ops::Deref;

/// A receiver instance (SRX_0 and SRX_1 share the register layout).
pub trait Instance: Deref<Target = pac::srx_0::RegisterBlock> {}
impl Instance for pac::Srx0 {}
impl Instance for pac::Srx1 {}

/// The number of channels per receiver.
pub const CHANNELS: u8 = 2;

/// `GBL_CTRL.SENT_EN`: the receiver is enabled.
pub const GBL_SENT_EN: u32 = 1 << 0;
/// `GBL_CTRL.DBG_FRZ`: freeze in debug.
pub const GBL_DBG_FRZ: u32 = 1 << 2;
/// `GBL_CTRL.FAST_CLR`: clear the fast message FIFO.
pub const GBL_FAST_CLR: u32 = 1 << 4;
/// `GBL_CTRL.FIFO_EN`: the FIFO is enabled.
pub const GBL_FIFO_EN: u32 = 1 << 6;

/// `STATUS` flags of a channel, which the `IE_*` bits of `CONFIG` enable at
/// the same positions.
pub const ERR_NUM_EDGES: u32 = 1 << 16;
/// `STATUS.FMSG_CRC_ERR`: CRC error in a fast message.
pub const ERR_FMSG_CRC: u32 = 1 << 17;
/// `STATUS.SMSG_CRC_ERR`: CRC error in a slow message.
pub const ERR_SMSG_CRC: u32 = 1 << 18;
/// `STATUS.NIB_VAL_ERR`: a nibble value error.
pub const ERR_NIB_VAL: u32 = 1 << 19;
/// `STATUS.CAL_DIAG_ERR`: calibration diagnostic error.
pub const ERR_CAL_DIAG: u32 = 1 << 20;
/// `STATUS.CAL_LEN_ERR`: calibration length error.
pub const ERR_CAL_LEN: u32 = 1 << 21;
/// `STATUS.PP_DIAG_ERR`: pause pulse diagnostic error.
pub const ERR_PP_DIAG: u32 = 1 << 22;
/// `STATUS.FMSG_OFLW`: fast message overflow.
pub const ERR_FMSG_OFLW: u32 = 1 << 24;
/// `STATUS.SMSG_OFLW`: slow message overflow.
pub const ERR_SMSG_OFLW: u32 = 1 << 25;
/// `STATUS.CAL_RESYNC`: calibration resynchronised.
pub const EVT_CAL_RESYNC: u32 = 1 << 27;
/// `STATUS.BUS_IDLE`: the bus is idle.
pub const STATUS_BUS_IDLE: u32 = 1 << 31;

/// The error flags that `CONFIG.IE_*` can enable.
pub const ERROR_FLAGS: u32 = ERR_NUM_EDGES
    | ERR_FMSG_CRC
    | ERR_SMSG_CRC
    | ERR_NIB_VAL
    | ERR_CAL_DIAG
    | ERR_CAL_LEN
    | ERR_PP_DIAG
    | ERR_FMSG_OFLW
    | ERR_SMSG_OFLW
    | EVT_CAL_RESYNC;

// The SVD positions, checked at compile time.
const _: () = assert!(GBL_SENT_EN == 1 && GBL_FIFO_EN == 0x40 && GBL_FAST_CLR == 0x10);
const _: () = assert!(ERR_NUM_EDGES == 1 << 16 && EVT_CAL_RESYNC == 1 << 27);
const _: () = assert!(STATUS_BUS_IDLE == 0x8000_0000);

/// The `CLK_CTRL` value of a channel: `PRSC` 13:0 (14 bits), `COMP_EN` 15,
/// `CM_PRSC` 30:16 (15 bits). `None` if a field does not fit.
pub const fn clk_ctrl_value(prescaler: u16, comp_enable: bool, comp_prescaler: u16) -> Option<u32> {
    let w = match set_field(0, 0, 14, prescaler as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = if comp_enable { w | 1 << 15 } else { w };
    set_field(w, 16, 15, comp_prescaler as u32)
}

/// The `GBL_CTRL.FIFOWM` value (bits 20:16, 5 bits). `None` if it does not fit.
pub const fn fifo_watermark_value(watermark: u8) -> Option<u32> {
    set_field(0, 16, 5, watermark as u32)
}

/// A decoded fast message (`CHANNEL[n].FMSG_DATA`, `FMSG_CRC`, `FMSG_TS`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FastMessage {
    /// The channel the message came from (`CHNUM`, 4 bits).
    pub channel: u8,
    /// The status and communication nibble (`SCNIB`).
    pub status_nibble: u8,
    /// The six data nibbles, `DNIB1` first.
    pub data: [u8; 6],
    /// The CRC nibble (`CRC4b`, 4 bits).
    pub crc: u8,
    /// The time stamp (`TS`).
    pub timestamp: u32,
}

/// Decodes the `FMSG_DATA` word, `FMSG_CRC` and `FMSG_TS` of a message.
pub const fn decode_fast_message(data_word: u32, crc_word: u32, timestamp: u32) -> FastMessage {
    FastMessage {
        channel: get_field(data_word, 28, 4) as u8,
        status_nibble: get_field(data_word, 24, 4) as u8,
        data: [
            get_field(data_word, 20, 4) as u8,
            get_field(data_word, 16, 4) as u8,
            get_field(data_word, 12, 4) as u8,
            get_field(data_word, 8, 4) as u8,
            get_field(data_word, 4, 4) as u8,
            get_field(data_word, 0, 4) as u8,
        ],
        crc: get_field(crc_word, 16, 4) as u8,
        timestamp,
    }
}

/// Errors of the sensor receiver driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// The channel number is not below 2.
    ChannelOutOfRange,
}

/// The sensor receiver driver.
pub struct Srx<S> {
    srx: S,
}

impl<S: Instance> Srx<S> {
    /// Takes a receiver. Its settings are left as they are.
    pub fn new(srx: S) -> Self {
        Self { srx }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::srx_0::RegisterBlock {
        &self.srx
    }

    /// Releases the receiver.
    pub fn free(self) -> S {
        self.srx
    }

    fn check(ch: u8) -> Result<(), Error> {
        if ch < CHANNELS { Ok(()) } else { Err(Error::ChannelOutOfRange) }
    }

    /// Sets or clears the global control bits in `mask` (`GBL_CTRL`), keeping
    /// the others. Use the `GBL_*` constants.
    pub fn set_global_control(&mut self, mask: u32, on: bool) {
        self.srx.gbl_ctrl().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
    }

    /// Sets the FIFO watermark (`GBL_CTRL.FIFOWM`).
    pub fn set_fifo_watermark(&mut self, watermark: u8) -> Result<(), Error> {
        let f = fifo_watermark_value(watermark).ok_or(Error::FieldOutOfRange)?;
        self.srx.gbl_ctrl().modify(|r, w| w.set((r.bits() & !(0x1F << 16)) | f));
        Ok(())
    }

    /// Enables or disables channel `ch` (`CHNL_EN`).
    pub fn set_channel_enable(&mut self, ch: u8, on: bool) -> Result<(), Error> {
        Self::check(ch)?;
        self.srx.chnl_en().modify(|r, w| w.set(with_mask(r.bits(), 1 << ch, on)));
        Ok(())
    }

    /// Writes the clock control of channel `ch` (`CH[ch].CLK_CTRL`).
    pub fn set_clock(&mut self, ch: u8, prescaler: u16, comp_enable: bool, comp_prescaler: u16) -> Result<(), Error> {
        Self::check(ch)?;
        let v = clk_ctrl_value(prescaler, comp_enable, comp_prescaler).ok_or(Error::FieldOutOfRange)?;
        match ch {
            0 => self.srx.ch(0).clk_ctrl().write(|w| w.set(v)),
            _ => self.srx.ch(1).clk_ctrl().write(|w| w.set(v)),
        };
        Ok(())
    }

    /// The error and event flags that are set on channel `ch` (`STATUS`,
    /// masked with [`ERROR_FLAGS`]).
    pub fn errors(&self, ch: u8) -> Result<u32, Error> {
        Self::check(ch)?;
        let s = match ch {
            0 => self.srx.ch(0).status().read().bits(),
            _ => self.srx.ch(1).status().read().bits(),
        };
        Ok(s & ERROR_FLAGS)
    }

    /// Clears the flags in `mask` on channel `ch` (`STATUS`, write 1 to
    /// clear). Only [`ERROR_FLAGS`] bits are written.
    pub fn clear_errors(&mut self, ch: u8, mask: u32) -> Result<(), Error> {
        Self::check(ch)?;
        let m = mask & ERROR_FLAGS;
        match ch {
            0 => self.srx.ch(0).status().write(|w| w.set(m)),
            _ => self.srx.ch(1).status().write(|w| w.set(m)),
        };
        Ok(())
    }

    /// Sets or clears the interrupt enables in `mask` on channel `ch`
    /// (`CONFIG.IE_*`). Only [`ERROR_FLAGS`] bits are changed.
    pub fn set_error_interrupts(&mut self, ch: u8, mask: u32, on: bool) -> Result<(), Error> {
        Self::check(ch)?;
        let m = mask & ERROR_FLAGS;
        match ch {
            0 => self.srx.ch(0).config().modify(|r, w| w.set(with_mask(r.bits(), m, on))),
            _ => self.srx.ch(1).config().modify(|r, w| w.set(with_mask(r.bits(), m, on))),
        };
        Ok(())
    }

    /// The fast message of channel `ch`, decoded.
    pub fn fast_message(&self, ch: u8) -> Result<FastMessage, Error> {
        Self::check(ch)?;
        let (d, c, t) = match ch {
            0 => {
                let c = self.srx.channel(0);
                (c.fmsg_data().read().bits(), c.fmsg_crc().read().bits(), c.fmsg_ts().read().bits())
            }
            _ => {
                let c = self.srx.channel(1);
                (c.fmsg_data().read().bits(), c.fmsg_crc().read().bits(), c.fmsg_ts().read().bits())
            }
        };
        Ok(decode_fast_message(d, c, t))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clock_fields() {
        assert_eq!(clk_ctrl_value(0x3FFF, false, 0), Some(0x3FFF));
        assert_eq!(clk_ctrl_value(0, true, 1), Some(1 << 15 | 1 << 16));
        assert_eq!(clk_ctrl_value(0x4000, false, 0), None, "PRSC is 14 bits");
    }

    #[test]
    fn watermark_is_five_bits() {
        assert_eq!(fifo_watermark_value(31), Some(0x1F << 16));
        assert_eq!(fifo_watermark_value(32), None);
    }

    #[test]
    fn fast_message_nibbles() {
        // CHNUM 1, SCNIB 2, DNIB1 = 0xA ... DNIB6 = 0xF.
        let d = 0x1200_0000 | 0xA << 20 | 0xB << 16 | 0xC << 12 | 0xD << 8 | 0xE << 4 | 0xF;
        let m = decode_fast_message(d, 0x0005_0000, 77);
        assert_eq!(m.channel, 1);
        assert_eq!(m.status_nibble, 2);
        assert_eq!(m.data, [0xA, 0xB, 0xC, 0xD, 0xE, 0xF]);
        assert_eq!(m.crc, 5);
        assert_eq!(m.timestamp, 77);
    }
}
