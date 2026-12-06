//! UART on LINFlexD (MPC5744P RM ch. 52), polled.
//!
//! [`Serial::new`] is the C examples' `LINFlexD_x_Init()` (`uart.c`): enter
//! INIT mode, wait for it, set up the pads, select UART mode with 8 data bits,
//! no parity and both directions on, program the baud rate divider and go
//! back to normal mode. [`Serial::write_byte`] and [`Serial::read_byte`] are
//! one step of `TransmitData()` and `ReceiveData()`.
//!
//! The baud rate is `LIN_CLK / (16 * LFDIV)` with `LFDIV = LINIBRR +
//! LINFBRR / 16` ([`BaudDivisor`]). On the DEVKIT, LINFlexD_1 on PD9/PD12 is
//! the OpenSDA USB virtual COM port, and LINFlexD_0 on PB2/PB3 goes to the
//! motherboard LIN transceiver.

use core::convert::Infallible;

use crate::gpio::{self, Alternate};
use crate::pac;

/// A LINFlexD instance.
pub trait Instance: core::ops::Deref<Target = pac::linflex_d_0::RegisterBlock> {}
impl Instance for pac::LinflexD0 {}
impl Instance for pac::LinflexD1 {}

/// A pad that can carry the transmit output of LINFlexD instance `L`.
pub trait TxPin<L> {
    /// Configures the pad (`MSCR[n]`: SSS, OBE = 1, SRC = 3).
    fn setup(self);
}

/// A pad that can carry the receive input of LINFlexD instance `L`.
pub trait RxPin<L> {
    /// Configures the pad (`MSCR[n].IBE = 1`) and the input multiplexer
    /// (`IMCR[m].SSS`).
    fn setup(self);
}

macro_rules! tx_pin {
    ($pin:ident, $l:ty, $sss:literal) => {
        impl TxPin<$l> for gpio::$pin {
            fn setup(self) {
                let _: gpio::$pin<Alternate<$sss>> = self.into_alternate::<$sss>();
            }
        }
    };
}

macro_rules! rx_pin {
    ($pin:ident, $l:ty, $imcr:literal, $sss:literal) => {
        impl RxPin<$l> for gpio::$pin {
            fn setup(self) {
                let _ = self.into_input();
                gpio::InputMux::steal().select($imcr, $sss);
            }
        }
    };
}

// LIN0_TXD on PB2, LIN0_RXD (IMCR[165]) from PB3.
tx_pin!(PB2, pac::LinflexD0, 1);
rx_pin!(PB3, pac::LinflexD0, 165, 1);
// LIN1_TXD on PD9 (USB COM port) or PF14, LIN1_RXD (IMCR[166]) from PD12
// or PF15.
tx_pin!(PD9, pac::LinflexD1, 2);
tx_pin!(PF14, pac::LinflexD1, 1);
rx_pin!(PD12, pac::LinflexD1, 166, 2);
rx_pin!(PF15, pac::LinflexD1, 166, 3);

/// The baud rate divider `LFDIV = LINIBRR + LINFBRR / 16`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct BaudDivisor {
    /// Integer part (`LINIBRR`).
    pub ibr: u32,
    /// Fraction in sixteenths (`LINFBRR`).
    pub fbr: u32,
}

impl BaudDivisor {
    /// The divider for `baud` from a `clock_hz` LIN clock, truncated as the
    /// C examples compute it: 80 MHz and 19200 Bd give 260 + 6/16, 100 MHz
    /// gives 325 + 8/16.
    pub const fn new(clock_hz: u32, baud: u32) -> Self {
        let lfdiv16 = clock_hz / baud;
        Self { ibr: lfdiv16 / 16, fbr: lfdiv16 % 16 }
    }

    /// Explicit `LINIBRR` and `LINFBRR` values.
    pub const fn from_parts(ibr: u32, fbr: u32) -> Self {
        Self { ibr, fbr }
    }
}

/// A polled UART on a LINFlexD instance.
pub struct Serial<L> {
    linflex: L,
}

impl<L: Instance> Serial<L> {
    /// Sets up LINFlexD `linflex` as an 8N1 UART on `tx`/`rx`.
    pub fn new<TX: TxPin<L>, RX: RxPin<L>>(linflex: L, tx: TX, rx: RX, baud: BaudDivisor) -> Self {
        // Enter INIT mode (SLEEP = 0, INIT = 1) and wait for it.
        linflex.lincr1().write(|w| w.set(0x0081));
        while linflex.linsr().read().bits() & 0xF000 != 0x1000 {}
        tx.setup();
        rx.setup();
        // UART mode first, then 8 data bits, no parity, Tx and Rx enabled,
        // one-byte buffers.
        linflex.uartcr().write(|w| w.set(0x0001));
        linflex.uartcr().write(|w| w.set(0x0033));
        linflex.linfbrr().write(|w| w.set(baud.fbr));
        linflex.linibrr().write(|w| w.set(baud.ibr));
        // Normal mode.
        linflex.lincr1().write(|w| w.set(0x0080));
        Self { linflex }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::linflex_d_0::RegisterBlock {
        &self.linflex
    }

    /// Releases the LINFlexD instance.
    pub fn free(self) -> L {
        self.linflex
    }

    /// Sends a byte and waits until it is transmitted: `BDRL.B.DATA0 = b`,
    /// wait for `UARTSR[DTFTFF]`, then clear only that flag
    /// (`UARTSR.R = 0x0002`).
    pub fn write_byte(&mut self, b: u8) {
        self.linflex.bdrl().modify(|_, w| w.data0().set(b));
        while !self.linflex.uartsr().read().dtftff().bit() {}
        self.linflex.uartsr().write(|w| w.set(0x0002));
    }

    /// Sends bytes (the C examples' `TransmitData(buf, len)`).
    pub fn write_bytes(&mut self, bytes: &[u8]) {
        for &b in bytes {
            self.write_byte(b);
        }
    }

    /// Sends a NUL-terminated byte string up to its first NUL (the
    /// examples' `TransmitData(s, strlen(s))`).
    pub fn write_cstr(&mut self, s: &[u8]) {
        self.write_bytes(&s[..strlen(s)]);
    }

    /// Waits for a byte and returns it: wait for `UARTSR[DRFRFE]` and
    /// `UARTSR[RMB]`, read the whole `BDRM` (erratum e4897PS), then clear
    /// both flags (`UARTSR.R = 0x0204`).
    pub fn read_byte(&mut self) -> u8 {
        while !self.linflex.uartsr().read().drfrfe().bit() {}
        while !self.linflex.uartsr().read().rmb().bit() {}
        let data = self.linflex.bdrm().read().bits();
        self.linflex.uartsr().write(|w| w.set(0x0204));
        data as u8
    }
}

/// The length of a NUL-terminated byte string (`strlen`); the whole slice
/// if it has no NUL.
pub fn strlen(s: &[u8]) -> usize {
    s.iter().position(|&b| b == 0).unwrap_or(s.len())
}

impl<L: Instance> embedded_io::ErrorType for Serial<L> {
    type Error = Infallible;
}

impl<L: Instance> embedded_io::Write for Serial<L> {
    fn write(&mut self, buf: &[u8]) -> Result<usize, Infallible> {
        self.write_bytes(buf);
        Ok(buf.len())
    }
    fn flush(&mut self) -> Result<(), Infallible> {
        Ok(())
    }
}

impl<L: Instance> embedded_io::Read for Serial<L> {
    fn read(&mut self, buf: &mut [u8]) -> Result<usize, Infallible> {
        match buf.first_mut() {
            Some(b) => {
                *b = self.read_byte();
                Ok(1)
            }
            None => Ok(0),
        }
    }
}

impl<L: Instance> core::fmt::Write for Serial<L> {
    fn write_str(&mut self, s: &str) -> core::fmt::Result {
        self.write_bytes(s.as_bytes());
        Ok(())
    }
}
