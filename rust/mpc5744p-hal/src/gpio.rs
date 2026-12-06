//! General purpose I/O and pad configuration (SIUL2, MPC5744P RM ch. 16).
//!
//! Every pad has a Multiplexed Signal Configuration Register `MSCR[n]` (pad
//! function, buffers, slew rate), an output register `GPDO[n]` and an input
//! register `GPDI[n]`. `n` is the pad number of the C examples' `project.h`
//! (`PA0` = 0, ..., `PC11` = 43, ..., `PJ10` = 154).
//!
//! [`Siul2::split`] hands out every pad as a [`Pin`], whose mode is part of
//! its type. A pin only touches its own `MSCR`/`GPDO`/`GPDI`, so pins can be
//! moved to interrupt handlers independently. Input multiplexing
//! (`IMCR`) and the external interrupt registers are shared and live in
//! [`InputMux`] and [`ExtInterrupts`].
//!
//! The mode changes are the field writes of the C examples:
//! [`Pin::into_output`] is `SIUL2.MSCR[n].B.OBE = 1`, [`Pin::into_input`]
//! is `IBE = 1`, [`Pin::into_analog`] is `APC = 1`, and [`Pin::configure`]
//! writes the whole `MSCR[n].R`. All are read-modify-writes of the
//! register, as in C, except `configure`.

use core::convert::Infallible;
use core::marker::PhantomData;

use crate::pac;

/// Mode marker: the pad as reset left it (GPIO, buffers off).
pub struct Unconfigured;
/// Mode marker: input buffer enabled.
pub struct Input;
/// Mode marker: GPIO output buffer enabled.
pub struct Output;
/// Mode marker: output buffer enabled, driven by peripheral signal `SSS`.
pub struct Alternate<const SSS: u8>;
/// Mode marker: analog pad control enabled (ADC input).
pub struct Analog;
/// Mode marker: configured by a raw [`PadConfig`].
pub struct Custom;

#[inline(always)]
pub(crate) fn siul2() -> &'static pac::siul2::RegisterBlock {
    // SAFETY: SIUL2 registers are memory mapped; each user touches its own
    // registers (see the module documentation).
    unsafe { &*pac::Siul2::ptr() }
}

/// Slew rate control `MSCR[SRC]`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Slew {
    /// Half drive strength with slew rate control.
    HalfWithControl = 0,
    /// Full drive strength with slew rate control.
    FullWithControl = 1,
    /// Half drive strength without slew rate control.
    HalfNoControl = 2,
    /// Full drive strength without slew rate control (the examples' `SRC = 3`).
    FullNoControl = 3,
}

/// A whole `MSCR` value, for the C examples' `SIUL2.MSCR[n].R = ...`.
///
/// Bits (LSB 0): SRC 29:28, OBE 25, ODE 24, SMC 23, APC 22, IBE 19, HYS 18,
/// PUS 17, PUE 16, INV 15, SSS 3:0.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PadConfig(u32);

impl PadConfig {
    /// All fields zero.
    pub const fn new() -> Self {
        Self(0)
    }
    /// From a raw `MSCR` value.
    pub const fn from_bits(bits: u32) -> Self {
        Self(bits)
    }
    /// The raw `MSCR` value.
    pub const fn bits(self) -> u32 {
        self.0
    }
    const fn bit(self, b: u32, on: bool) -> Self {
        Self(if on { self.0 | 1 << b } else { self.0 & !(1 << b) })
    }
    /// Slew rate control.
    pub const fn slew(self, s: Slew) -> Self {
        Self(self.0 & !(3 << 28) | (s as u32) << 28)
    }
    /// Output buffer enable.
    pub const fn obe(self, on: bool) -> Self {
        self.bit(25, on)
    }
    /// Open drain enable.
    pub const fn ode(self, on: bool) -> Self {
        self.bit(24, on)
    }
    /// Safe mode control: keep the output in SAFE mode.
    pub const fn smc(self, on: bool) -> Self {
        self.bit(23, on)
    }
    /// Analog pad control.
    pub const fn apc(self, on: bool) -> Self {
        self.bit(22, on)
    }
    /// Input buffer enable.
    pub const fn ibe(self, on: bool) -> Self {
        self.bit(19, on)
    }
    /// Input hysteresis.
    pub const fn hys(self, on: bool) -> Self {
        self.bit(18, on)
    }
    /// Pull select: up (`true`) or down.
    pub const fn pull_up(self, up: bool) -> Self {
        self.bit(17, up)
    }
    /// Pull enable.
    pub const fn pue(self, on: bool) -> Self {
        self.bit(16, on)
    }
    /// Invert the signal.
    pub const fn inv(self, on: bool) -> Self {
        self.bit(15, on)
    }
    /// Source signal select (pad function; 0 is GPIO).
    pub const fn sss(self, sss: u8) -> Self {
        Self(self.0 & !0xF | (sss as u32 & 0xF))
    }
}

impl Default for PadConfig {
    fn default() -> Self {
        Self::new()
    }
}

/// A pad. `N` is the pad number (`MSCR` index), `MODE` its configuration.
pub struct Pin<const N: u8, MODE = Unconfigured> {
    _mode: PhantomData<MODE>,
}

impl<const N: u8, MODE> Pin<N, MODE> {
    const fn new() -> Self {
        Self { _mode: PhantomData }
    }

    /// The pad number (index of `MSCR`, `GPDO` and `GPDI`).
    pub const fn number(&self) -> u8 {
        N
    }

    #[inline(always)]
    fn mscr(&self) -> &'static pac::siul2::Mscr {
        siul2().mscr(N as usize)
    }

    /// `MSCR[n].OBE = 1`: GPIO output (the examples' LED setup).
    pub fn into_output(self) -> Pin<N, Output> {
        self.mscr().modify(|_, w| w.obe().set_bit());
        Pin::new()
    }

    /// `SSS = 0; OBE = 1; IBE = 0`, three field writes as the examples'
    /// `initGPIO()`.
    pub fn into_gpio_output(self) -> Pin<N, Output> {
        self.mscr().modify(|_, w| w.sss().set(0));
        self.mscr().modify(|_, w| w.obe().set_bit());
        self.mscr().modify(|_, w| w.ibe().clear_bit());
        Pin::new()
    }

    /// `MSCR[n].IBE = 1`: input buffer on.
    pub fn into_input(self) -> Pin<N, Input> {
        self.mscr().modify(|_, w| w.ibe().set_bit());
        Pin::new()
    }

    /// `SSS = 0; OBE = 0; IBE = 1`, three field writes as `initGPIO()` does
    /// for buttons.
    pub fn into_gpio_input(self) -> Pin<N, Input> {
        self.mscr().modify(|_, w| w.sss().set(0));
        self.mscr().modify(|_, w| w.obe().clear_bit());
        self.mscr().modify(|_, w| w.ibe().set_bit());
        Pin::new()
    }

    /// `MSCR[n].APC = 1`: analog input (ADC channel).
    pub fn into_analog(self) -> Pin<N, Analog> {
        self.mscr().modify(|_, w| w.apc().set_bit());
        Pin::new()
    }

    /// Peripheral output `SSS` with the output buffer on and full drive
    /// strength without slew rate control: `SSS = sss; OBE = 1; SRC = 3`,
    /// as the examples set up UART, CAN and SPI outputs.
    pub fn into_alternate<const SSS: u8>(self) -> Pin<N, Alternate<SSS>> {
        self.mscr().modify(|_, w| w.sss().set(SSS));
        self.mscr().modify(|_, w| w.obe().set_bit());
        self.mscr().modify(|_, w| w.src().set(Slew::FullNoControl as u8));
        Pin::new()
    }

    /// Writes the whole `MSCR[n]` (`SIUL2.MSCR[n].R = cfg`).
    pub fn configure(self, cfg: PadConfig) -> Pin<N, Custom> {
        self.mscr().write(|w| w.set(cfg.bits()));
        Pin::new()
    }

    /// Changes single `MSCR[n]` fields (read-modify-write).
    pub fn modify_mscr<F>(&mut self, f: F)
    where
        F: for<'w> FnOnce(&'w mut pac::siul2::mscr::W) -> &'w mut pac::siul2::mscr::W,
    {
        self.mscr().modify(|_, w| f(w));
    }

    /// The current `MSCR[n]` value.
    pub fn mscr_bits(&self) -> u32 {
        self.mscr().read().bits()
    }

    /// Reads the pad (`GPDI[n]`). Needs the input buffer on to see the pin.
    pub fn read_input(&self) -> bool {
        siul2().gpdi(N as usize).read().pdi().bit()
    }

    /// The output latch (`GPDO[n]`).
    pub fn output_latch(&self) -> bool {
        siul2().gpdo(N as usize).read().pdo().bit()
    }

    /// Writes the output latch (`GPDO[n].R = level`).
    pub fn write_output(&mut self, high: bool) {
        siul2().gpdo(N as usize).write(|w| w.pdo().bit(high));
    }

    /// Inverts the output latch (`GPDO[n].R ^= 1`).
    pub fn toggle_output(&mut self) {
        siul2().gpdo(N as usize).modify(|r, w| w.pdo().bit(!r.pdo().bit()));
    }

    /// The address of `GPDO[n]`, for example as a DMA destination.
    pub fn gpdo_address(&self) -> u32 {
        siul2().gpdo(N as usize).as_ptr() as u32
    }
}

impl<const N: u8> Pin<N, Output> {
    /// Drives the pad high.
    pub fn set_high(&mut self) {
        self.write_output(true);
    }
    /// Drives the pad low.
    pub fn set_low(&mut self) {
        self.write_output(false);
    }
    /// Inverts the pad.
    pub fn toggle(&mut self) {
        self.toggle_output();
    }
    /// Whether the pad is set high.
    pub fn is_set_high(&self) -> bool {
        self.output_latch()
    }
}

impl<const N: u8> Pin<N, Input> {
    /// Whether the pad reads high.
    pub fn is_high(&self) -> bool {
        self.read_input()
    }
    /// Whether the pad reads low.
    pub fn is_low(&self) -> bool {
        !self.read_input()
    }
}

impl<const N: u8, MODE> embedded_hal::digital::ErrorType for Pin<N, MODE> {
    type Error = Infallible;
}

impl<const N: u8> embedded_hal::digital::OutputPin for Pin<N, Output> {
    fn set_low(&mut self) -> Result<(), Infallible> {
        self.write_output(false);
        Ok(())
    }
    fn set_high(&mut self) -> Result<(), Infallible> {
        self.write_output(true);
        Ok(())
    }
}

impl<const N: u8> embedded_hal::digital::StatefulOutputPin for Pin<N, Output> {
    fn is_set_high(&mut self) -> Result<bool, Infallible> {
        Ok(self.output_latch())
    }
    fn is_set_low(&mut self) -> Result<bool, Infallible> {
        Ok(!self.output_latch())
    }
    fn toggle(&mut self) -> Result<(), Infallible> {
        self.toggle_output();
        Ok(())
    }
}

impl<const N: u8> embedded_hal::digital::InputPin for Pin<N, Input> {
    fn is_high(&mut self) -> Result<bool, Infallible> {
        Ok(self.read_input())
    }
    fn is_low(&mut self) -> Result<bool, Infallible> {
        Ok(!self.read_input())
    }
}

/// Input multiplexing: which pad drives a peripheral input
/// (`IMCR[n].SSS`; the signal numbers are in the MPC5744P IO signal table).
pub struct InputMux {
    _private: (),
}

impl InputMux {
    /// `SIUL2.IMCR[signal].B.SSS = source` (read-modify-write).
    pub fn select(&mut self, signal: u16, source: u8) {
        siul2().imcr(signal as usize).modify(|_, w| w.sss().set(source));
    }

    pub(crate) fn steal() -> Self {
        Self { _private: () }
    }
}

/// SIUL2 external interrupts/DMA requests `REQ0..REQ31` (`DISR0`,
/// `DIRER0`, `DIRSR0`, `IREER0`, `IFEER0`, `IFER0`).
pub struct ExtInterrupts {
    _private: (),
}

impl ExtInterrupts {
    /// The SIUL2 registers, for the bit-level accesses the examples make.
    pub fn regs(&self) -> &'static pac::siul2::RegisterBlock {
        siul2()
    }

    /// Enables request `n` as an interrupt on a rising edge:
    /// `DIRER0.EIREn = 1; DIRSR0.DIRSRn = 0; IREER0.IREEn = 1`.
    pub fn enable_rising_edge_interrupt(&mut self, n: u8) {
        let m = 1u32 << n;
        siul2().direr0().modify(|r, w| w.set(r.bits() | m));
        siul2().dirsr0().modify(|r, w| w.set(r.bits() & !m));
        siul2().ireer0().modify(|r, w| w.set(r.bits() | m));
    }

    /// Whether request `n` is pending (`DISR0.EIFn`).
    pub fn is_pending(&self, n: u8) -> bool {
        siul2().disr0().read().bits() & 1 << n != 0
    }

    /// `SIUL2.DISR0.B.EIFn = 1`, as the C examples write it: a
    /// read-modify-write of the write-1-to-clear `DISR0`, which also clears
    /// every other pending flag.
    pub fn clear_pending_rmw(&mut self, n: u8) {
        siul2().disr0().modify(|r, w| w.set(r.bits() | 1 << n));
    }

    /// Clears only flag `n` (writes 1 to that bit alone).
    pub fn clear_pending(&mut self, n: u8) {
        siul2().disr0().write(|w| w.set(1 << n));
    }
}

/// Extension trait splitting SIUL2 into pins and shared parts.
pub trait Siul2Ext {
    /// Takes SIUL2 apart.
    fn split(self) -> Parts;
}

impl Siul2Ext for pac::Siul2 {
    fn split(self) -> Parts {
        Parts::new()
    }
}

macro_rules! pins {
    ($(($field:ident, $name:ident) = $n:literal),* $(,)?) => {
        $(
            #[doc = concat!("Pad ", stringify!($name), " (`MSCR[", stringify!($n), "]`).")]
            pub type $name<MODE = Unconfigured> = Pin<$n, MODE>;
        )*

        /// The SIUL2 parts.
        pub struct Parts {
            /// Input multiplexing (IMCR).
            pub imcr: InputMux,
            /// External interrupts (REQ0..31).
            pub eirq: ExtInterrupts,
            /// Parallel pad groups and input filters (PGPDO, PGPDI, MPGPDO, IFMCR).
            pub ports: crate::siul2_ports::Ports,
            /// Every pad, by its `project.h` name in lower case.
            pub pins: Pins,
        }

        /// Every pad of the MPC5744P, named as in the C examples' `project.h`.
        pub struct Pins {
            $(
                #[doc = concat!("Pad ", stringify!($name), " (number ", stringify!($n), ").")]
                pub $field: Pin<$n>,
            )*
        }

        impl Parts {
            fn new() -> Self {
                Parts {
                    imcr: InputMux::steal(),
                    eirq: ExtInterrupts { _private: () },
                    ports: crate::siul2_ports::Ports::steal(),
                    pins: Pins { $($field: Pin::new(),)* },
                }
            }
        }
    };
}

pins! {
    (pa0, PA0) = 0, (pa1, PA1) = 1, (pa2, PA2) = 2, (pa3, PA3) = 3,
    (pa4, PA4) = 4, (pa5, PA5) = 5, (pa6, PA6) = 6, (pa7, PA7) = 7,
    (pa8, PA8) = 8, (pa9, PA9) = 9, (pa10, PA10) = 10, (pa11, PA11) = 11,
    (pa12, PA12) = 12, (pa13, PA13) = 13, (pa14, PA14) = 14, (pa15, PA15) = 15,
    (pb0, PB0) = 16, (pb1, PB1) = 17, (pb2, PB2) = 18, (pb3, PB3) = 19,
    (pb4, PB4) = 20, (pb5, PB5) = 21, (pb6, PB6) = 22, (pb7, PB7) = 23,
    (pb8, PB8) = 24, (pb9, PB9) = 25, (pb10, PB10) = 26, (pb11, PB11) = 27,
    (pb12, PB12) = 28, (pb13, PB13) = 29, (pb14, PB14) = 30, (pb15, PB15) = 31,
    (pc0, PC0) = 32, (pc1, PC1) = 33, (pc2, PC2) = 34, (pc3, PC3) = 35,
    (pc4, PC4) = 36, (pc5, PC5) = 37, (pc6, PC6) = 38, (pc7, PC7) = 39,
    (pc8, PC8) = 40, (pc9, PC9) = 41, (pc10, PC10) = 42, (pc11, PC11) = 43,
    (pc12, PC12) = 44, (pc13, PC13) = 45, (pc14, PC14) = 46, (pc15, PC15) = 47,
    (pd0, PD0) = 48, (pd1, PD1) = 49, (pd2, PD2) = 50, (pd3, PD3) = 51,
    (pd4, PD4) = 52, (pd5, PD5) = 53, (pd6, PD6) = 54, (pd7, PD7) = 55,
    (pd8, PD8) = 56, (pd9, PD9) = 57, (pd10, PD10) = 58, (pd11, PD11) = 59,
    (pd12, PD12) = 60, (pd13, PD13) = 61, (pd14, PD14) = 62, (pd15, PD15) = 63,
    (pe0, PE0) = 64, (pe1, PE1) = 65, (pe2, PE2) = 66, (pe3, PE3) = 67,
    (pe4, PE4) = 68, (pe5, PE5) = 69, (pe6, PE6) = 70, (pe7, PE7) = 71,
    (pe8, PE8) = 72, (pe9, PE9) = 73, (pe10, PE10) = 74, (pe11, PE11) = 75,
    (pe12, PE12) = 76, (pe13, PE13) = 77, (pe14, PE14) = 78, (pe15, PE15) = 79,
    (pf0, PF0) = 80, (pf1, PF1) = 81, (pf2, PF2) = 82, (pf3, PF3) = 83,
    (pf4, PF4) = 84, (pf5, PF5) = 85, (pf6, PF6) = 86, (pf7, PF7) = 87,
    (pf8, PF8) = 88, (pf9, PF9) = 89, (pf10, PF10) = 90, (pf11, PF11) = 91,
    (pf12, PF12) = 92, (pf13, PF13) = 93, (pf14, PF14) = 94, (pf15, PF15) = 95,
    (pg0, PG0) = 96, (pg1, PG1) = 97, (pg2, PG2) = 98, (pg3, PG3) = 99,
    (pg4, PG4) = 100, (pg5, PG5) = 101, (pg6, PG6) = 102, (pg7, PG7) = 103,
    (pg8, PG8) = 104, (pg9, PG9) = 105, (pg10, PG10) = 106, (pg11, PG11) = 107,
    (pg12, PG12) = 108, (pg13, PG13) = 109, (pg14, PG14) = 110, (pg15, PG15) = 111,
    (ph0, PH0) = 112, (ph1, PH1) = 113, (ph2, PH2) = 114, (ph3, PH3) = 115,
    (ph4, PH4) = 116, (ph5, PH5) = 117, (ph6, PH6) = 118, (ph7, PH7) = 119,
    (ph8, PH8) = 120, (ph9, PH9) = 121, (ph10, PH10) = 122, (ph11, PH11) = 123,
    (ph12, PH12) = 124, (ph13, PH13) = 125, (ph14, PH14) = 126, (ph15, PH15) = 127,
    (pi0, PI0) = 128, (pi1, PI1) = 129, (pi2, PI2) = 130, (pi3, PI3) = 131,
    (pi4, PI4) = 132, (pi5, PI5) = 133, (pi6, PI6) = 134, (pi7, PI7) = 135,
    (pi8, PI8) = 136, (pi9, PI9) = 137, (pi10, PI10) = 138, (pi11, PI11) = 139,
    (pi12, PI12) = 140, (pi13, PI13) = 141, (pi14, PI14) = 142, (pi15, PI15) = 143,
    (pj0, PJ0) = 144, (pj1, PJ1) = 145, (pj2, PJ2) = 146, (pj3, PJ3) = 147,
    (pj4, PJ4) = 148, (pj5, PJ5) = 149, (pj6, PJ6) = 150, (pj7, PJ7) = 151,
    (pj8, PJ8) = 152, (pj9, PJ9) = 153, (pj10, PJ10) = 154,
}
