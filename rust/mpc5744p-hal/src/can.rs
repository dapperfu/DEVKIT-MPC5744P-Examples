//! FlexCAN (CAN_0..2, MPC5744P RM ch. 45).
//!
//! Each module has 64 message buffers (MBs) of 16 bytes: control/status
//! (`CS`: CODE, SRR, IDE, RTR, DLC, TIMESTAMP), identifier (`ID`) and 8 data
//! bytes. A buffer's `CODE` makes it inactive (0), an empty receive buffer
//! (4), an inactive transmit buffer (8) or a transmit request (0xC). The
//! module is configured in freeze mode and runs once `MCR` releases the halt.
//!
//! [`Can::new`] is the start of the C examples' `initCAN_n()` (`can.c`): it
//! disables the module, selects the oscillator clock, enables the module in
//! freeze mode, writes the bit timing ([`BitTiming`]) and inactivates every
//! buffer. [`Can::transmit_std`] and [`Can::receive`] are `TransmitMsg()` and
//! `ReceiveMsg()`. The `embedded-can` traits use MB0 to transmit and MB4 to
//! receive, as the example does.

use crate::gpio::{self, Alternate};
use crate::pac;

/// A FlexCAN instance.
pub trait Instance: core::ops::Deref<Target = pac::can_0::RegisterBlock> {}
impl Instance for pac::Can0 {}
impl Instance for pac::Can1 {}
impl Instance for pac::Can2 {}

/// A pad that can carry the transmit output of FlexCAN instance `C`.
pub trait TxPin<C> {
    /// Configures the pad (`MSCR[n]`: SSS, OBE = 1, SRC = 3).
    fn setup(self);
}

/// A pad that can carry the receive input of FlexCAN instance `C`.
pub trait RxPin<C> {
    /// Configures the pad (`MSCR[n].IBE = 1`) and the input multiplexer.
    fn setup(self);
}

macro_rules! tx_pin {
    ($pin:ident, $c:ty, $sss:literal) => {
        impl TxPin<$c> for gpio::$pin {
            fn setup(self) {
                let _: gpio::$pin<Alternate<$sss>> = self.into_alternate::<$sss>();
            }
        }
    };
}

macro_rules! rx_pin {
    ($pin:ident, $c:ty, $imcr:literal, $sss:literal) => {
        impl RxPin<$c> for gpio::$pin {
            fn setup(self) {
                let _ = self.into_input();
                gpio::InputMux::steal().select($imcr, $sss);
            }
        }
    };
}

// CAN0 on PB0/PB1, CAN1 on PA14/PA15, CAN2 on PF14/PF15 (the DEVKIT's CAN
// transceiver).
tx_pin!(PB0, pac::Can0, 1);
rx_pin!(PB1, pac::Can0, 32, 2);
tx_pin!(PA14, pac::Can1, 1);
rx_pin!(PA15, pac::Can1, 33, 1);
tx_pin!(PF14, pac::Can2, 2);
rx_pin!(PF15, pac::Can2, 34, 1);

/// Message buffer codes (`CS[CODE]`).
pub mod code {
    /// Inactive.
    pub const INACTIVE: u8 = 0x0;
    /// Receive buffer, empty.
    pub const RX_EMPTY: u8 = 0x4;
    /// Transmit buffer, inactive.
    pub const TX_INACTIVE: u8 = 0x8;
    /// Transmit a data frame.
    pub const TX_DATA: u8 = 0xC;
}

/// The bit timing fields of `CTRL1` (the clock source bit is 0: oscillator).
///
/// Bit time = (1 + PROPSEG+1 + PSEG1+1 + PSEG2+1) time quanta of
/// (PRESDIV+1) clocks.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct BitTiming {
    /// Prescaler division factor - 1 (bits 31:24).
    pub presdiv: u8,
    /// Resynchronisation jump width - 1 (bits 23:22).
    pub rjw: u8,
    /// Phase segment 1 - 1 (bits 21:19).
    pub pseg1: u8,
    /// Phase segment 2 - 1 (bits 18:16).
    pub pseg2: u8,
    /// Three samples per bit (bit 7).
    pub smp: bool,
    /// Propagation segment - 1 (bits 2:0).
    pub propseg: u8,
}

impl BitTiming {
    /// The `CTRL1` value.
    pub const fn bits(self) -> u32 {
        (self.presdiv as u32) << 24
            | (self.rjw as u32 & 3) << 22
            | (self.pseg1 as u32 & 7) << 19
            | (self.pseg2 as u32 & 7) << 16
            | (self.smp as u32) << 7
            | self.propseg as u32 & 7
    }
}

/// A received or transmitted standard data frame.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Frame {
    /// Message buffer code when read.
    pub code: u8,
    /// 11-bit identifier.
    pub id: u16,
    /// Data length code.
    pub dlc: u8,
    /// Data bytes (the first `dlc` are valid).
    pub data: [u8; 8],
    /// Free-running timer value at reception.
    pub timestamp: u16,
}

impl embedded_can::Frame for Frame {
    fn new(id: impl Into<embedded_can::Id>, data: &[u8]) -> Option<Self> {
        let id = match id.into() {
            embedded_can::Id::Standard(id) => id.as_raw(),
            embedded_can::Id::Extended(_) => return None,
        };
        if data.len() > 8 {
            return None;
        }
        let mut d = [0; 8];
        d[..data.len()].copy_from_slice(data);
        Some(Frame { code: 0, id, dlc: data.len() as u8, data: d, timestamp: 0 })
    }
    fn new_remote(_: impl Into<embedded_can::Id>, _: usize) -> Option<Self> {
        None
    }
    fn is_extended(&self) -> bool {
        false
    }
    fn is_remote_frame(&self) -> bool {
        false
    }
    fn id(&self) -> embedded_can::Id {
        embedded_can::Id::Standard(embedded_can::StandardId::new(self.id).unwrap_or(embedded_can::StandardId::ZERO))
    }
    fn dlc(&self) -> usize {
        self.dlc as usize
    }
    fn data(&self) -> &[u8] {
        &self.data[..(self.dlc as usize).min(8)]
    }
}

/// The FlexCAN driver.
pub struct Can<C> {
    can: C,
}

impl<C: Instance> Can<C> {
    /// The start of `initCAN_n()`: `MCR.MDIS = 1`, `CTRL1.CLKSRC = 0`
    /// (oscillator), `MCR.MDIS = 0` (enters freeze mode), wait for
    /// `MCR.FRZACK`, `CTRL1.R = timing`, and `CODE = 0` in all 64 buffers.
    pub fn new(can: C, timing: BitTiming) -> Self {
        can.mcr().modify(|_, w| w.mdis().set_bit());
        can.ctrl1().modify(|_, w| w.clksrc().clear_bit());
        can.mcr().modify(|_, w| w.mdis().clear_bit());
        while !can.mcr().read().frzack().bit() {}
        can.ctrl1().write(|w| w.set(timing.bits()));
        let mut can = Self { can };
        for mb in 0..64 {
            can.set_code(mb, code::INACTIVE);
        }
        can
    }

    /// The registers.
    pub fn regs(&self) -> &pac::can_0::RegisterBlock {
        &self.can
    }

    /// Writes the code of buffer `mb` (`MB[mb].CS.B.CODE`).
    pub fn set_code(&mut self, mb: usize, code: u8) {
        self.can.mb(mb).cs().modify(|_, w| w.code().set(code));
    }

    /// Internal loop back: transmitted frames are received by this module
    /// (`CTRL1.B.LPB = 1`).
    pub fn enable_loopback(&mut self) {
        self.can.ctrl1().modify(|_, w| w.lpb().set_bit());
    }

    /// Makes buffer `mb` an empty receive buffer for standard identifier `id`:
    /// `CS.IDE = 0; ID.ID_STD = id; CS.CODE = 4`.
    pub fn listen_std(&mut self, mb: usize, id: u16) {
        let m = self.can.mb(mb);
        m.cs().modify(|_, w| w.ide().clear_bit());
        m.id().modify(|_, w| w.id_std().set(id));
        m.cs().modify(|_, w| w.code().set(code::RX_EMPTY));
    }

    /// Sets the global receive acceptance mask (`RXMGMASK.R`).
    pub fn set_global_mask(&mut self, mask: u32) {
        self.can.rxmgmask().write(|w| w.set(mask));
    }

    /// Leaves freeze mode: `MCR.R = mcr` (`0x3F`: 64 buffers, not halted),
    /// then waits while both FRZACK and NOTRDY are set.
    pub fn start(&mut self, mcr: u32) {
        self.can.mcr().write(|w| w.set(mcr));
        loop {
            let r = self.can.mcr().read();
            if !(r.frzack().bit() & r.notrdy().bit()) {
                break;
            }
        }
    }

    /// Sends a standard data frame from buffer `mb` (`TransmitMsg()`): IDE =
    /// 0, ID_STD = id, RTR = 0, DLC = dlc, the data bytes, SRR = 1, then CODE
    /// = 0xC. Writes all of `data` into the buffer, as the C example copies
    /// `sizeof(TxData)` bytes.
    pub fn transmit_std(&mut self, mb: usize, id: u16, dlc: u8, data: &[u8]) {
        let m = self.can.mb(mb);
        m.cs().modify(|_, w| w.ide().clear_bit());
        m.id().modify(|_, w| w.id_std().set(id));
        m.cs().modify(|_, w| w.rtr().clear_bit());
        m.cs().modify(|_, w| w.dlc().set(dlc));
        for (i, &b) in data.iter().enumerate().take(8) {
            m.data().b(i).write(|w| w.set(b));
        }
        m.cs().modify(|_, w| w.srr().set_bit());
        m.cs().modify(|_, w| w.code().set(code::TX_DATA));
    }

    /// The buffers 4..1 interrupt flags (`IFLAG1[BUF4TO1I]`; 8 is MB4).
    pub fn flags_4_to_1(&self) -> u8 {
        self.can.iflag1().read().buf4to1i().bits()
    }

    /// Reads buffer `mb` once its flag is set (`ReceiveMsg()`): CODE, ID,
    /// DLC, the DLC data bytes and the time stamp; then reads `TIMER` to
    /// unlock the buffers and clears the flag (`IFLAG1.R = 1 << mb`).
    /// Waits as the C example does, for `IFLAG1[BUF4TO1I] == 8` when
    /// `mb` is 4, otherwise for bit `mb` of `IFLAG1`.
    pub fn receive(&mut self, mb: usize) -> Frame {
        if mb == 4 {
            while self.flags_4_to_1() != 8 {}
        } else {
            while self.can.iflag1().read().bits() & 1 << mb == 0 {}
        }
        let m = self.can.mb(mb);
        let code = m.cs().read().code().bits();
        let id = m.id().read().id_std().bits();
        let dlc = m.cs().read().dlc().bits();
        let mut data = [0u8; 8];
        for (j, d) in data.iter_mut().enumerate().take(dlc as usize) {
            *d = m.data().b(j).read().bits();
        }
        let timestamp = m.cs().read().timestamp().bits();
        let _ = self.can.timer().read().bits();
        self.can.iflag1().write(|w| w.set(1 << mb));
        Frame { code, id, dlc, data, timestamp }
    }
}

/// Configures the pads of a FlexCAN instance.
pub fn setup_pins<C, TX: TxPin<C>, RX: RxPin<C>>(tx: TX, rx: RX) {
    tx.setup();
    rx.setup();
}

/// The blocking driver cannot fail: it waits instead.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {}

impl embedded_can::Error for Error {
    fn kind(&self) -> embedded_can::ErrorKind {
        match *self {}
    }
}

impl<C: Instance> embedded_can::blocking::Can for Can<C> {
    type Frame = Frame;
    type Error = Error;

    /// Sends from MB0 and returns once the request is queued.
    fn transmit(&mut self, frame: &Frame) -> Result<(), Error> {
        self.transmit_std(0, frame.id, frame.dlc, &frame.data[..frame.dlc as usize]);
        Ok(())
    }

    /// Waits for a frame in MB4.
    fn receive(&mut self) -> Result<Frame, Error> {
        Ok(Can::receive(self, 4))
    }
}
