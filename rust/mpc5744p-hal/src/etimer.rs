//! Enhanced motor control timers (eTimer_0..2, MPC5744P RM ch. 39).
//!
//! Each eTimer has six 16-bit counter channels. A channel counts edges of its
//! primary source (the motor control clock MC_CLK through a prescaler, an
//! input pin or another channel's output), compares against `COMP1`/`COMP2`
//! and can capture its counter into the two-entry `CAPT1`/`CAPT2` FIFOs on
//! input edges. Channels are started together through `ENBL`.

use crate::pac;

/// An eTimer instance.
pub trait Instance: core::ops::Deref<Target = pac::etimer_0::RegisterBlock> {}
impl Instance for pac::Etimer0 {}
impl Instance for pac::Etimer1 {}
impl Instance for pac::Etimer2 {}

/// Count mode of `CTRL1[CNTMODE]`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum CountMode {
    /// Stopped.
    Off = 0,
    /// Rising edges of the primary source.
    RisingEdges = 1,
    /// Both edges of the primary source.
    BothEdges = 2,
    /// Rising primary edges while the secondary input is high.
    Gated = 3,
    /// Quadrature.
    Quadrature = 4,
    /// Rising primary edges, direction from the secondary input.
    Direction = 5,
    /// Edge of the secondary input triggers primary counting.
    Triggered = 6,
    /// Cascaded: counts the carry/borrow of the channel selected as primary.
    Cascaded = 7,
}

/// Primary count source of `CTRL1[PRISRC]`: input or channel output `n`
/// (0..15), or the MC_CLK prescaled by `2^n` with [`Ctrl1::mc_clk_div`].
pub mod prisrc {
    /// Output of counter 0 (cascading).
    pub const COUNTER0_OUTPUT: u8 = 0x10;
    /// MC_CLK / 1.
    pub const MC_CLK_DIV1: u8 = 0x18;
    /// MC_CLK / 128.
    pub const MC_CLK_DIV128: u8 = 0x1F;
}

/// A `CTRL1` value.
///
/// Bits: CNTMODE 15:13, PRISRC 12:8, ONCE 7, LENGTH 6, DIR 5, SECSRC 4:0.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Ctrl1(u16);

impl Ctrl1 {
    /// Count mode and primary source; count up, repeatedly, roll over.
    pub const fn new(mode: CountMode, prisrc: u8) -> Self {
        Self((mode as u16) << 13 | ((prisrc as u16) & 0x1F) << 8)
    }
    /// The raw value.
    pub const fn bits(self) -> u16 {
        self.0
    }
    /// Count once instead of repeatedly.
    pub const fn once(self, on: bool) -> Self {
        Self(self.0 & !(1 << 7) | (on as u16) << 7)
    }
    /// Count until compare, then reinitialise (instead of rolling over).
    pub const fn until_compare(self, on: bool) -> Self {
        Self(self.0 & !(1 << 6) | (on as u16) << 6)
    }
    /// Count down.
    pub const fn count_down(self, on: bool) -> Self {
        Self(self.0 & !(1 << 5) | (on as u16) << 5)
    }
    /// Secondary count source (input or channel output 0..31).
    pub const fn secsrc(self, src: u8) -> Self {
        Self(self.0 & !0x1F | (src as u16 & 0x1F))
    }
}

/// A `CCCTRL` (compare and capture control) value.
///
/// Bits: CLC2 15:13, CLC1 12:10, CMPMODE 9:8, CPT2MODE 7:6, CPT1MODE 5:4,
/// CFWM 3:2, ONESHOT 1, ARM 0.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Ccctrl(u16);

impl Ccctrl {
    /// All fields zero.
    pub const fn new() -> Self {
        Self(0)
    }
    /// The raw value.
    pub const fn bits(self) -> u16 {
        self.0
    }
    /// Compare mode (2: COMP1 when counting up, COMP2 when counting down).
    pub const fn cmpmode(self, v: u8) -> Self {
        Self(self.0 & !(3 << 8) | ((v as u16) & 3) << 8)
    }
    /// Capture 2 mode (1: falling edge, 2: rising edge, 3: both).
    pub const fn cpt2mode(self, v: u8) -> Self {
        Self(self.0 & !(3 << 6) | ((v as u16) & 3) << 6)
    }
    /// Capture 1 mode (1: falling edge, 2: rising edge, 3: both).
    pub const fn cpt1mode(self, v: u8) -> Self {
        Self(self.0 & !(3 << 4) | ((v as u16) & 3) << 4)
    }
    /// Capture FIFO water mark: flags set at more than `v` entries.
    pub const fn cfwm(self, v: u8) -> Self {
        Self(self.0 & !(3 << 2) | ((v as u16) & 3) << 2)
    }
}

impl Default for Ccctrl {
    fn default() -> Self {
        Self::new()
    }
}

/// Status flag: COMP1 compare (`STS[TCF1]`).
pub const STS_TCF1: u16 = 1 << 1;
/// Status flag: capture 1 (`STS[ICF1]`).
pub const STS_ICF1: u16 = 1 << 6;
/// Status flag: capture 2 (`STS[ICF2]`).
pub const STS_ICF2: u16 = 1 << 7;

/// The eTimer driver.
pub struct Etimer<E> {
    etimer: E,
}

impl<E: Instance> Etimer<E> {
    /// Takes an eTimer.
    pub fn new(etimer: E) -> Self {
        Self { etimer }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::etimer_0::RegisterBlock {
        &self.etimer
    }

    /// Enables the channels set in `mask` and disables the others (`ENBL.R`).
    pub fn set_enabled_channels(&mut self, mask: u16) {
        self.etimer.enbl().write(|w| w.set(mask));
    }

    /// Writes `CTRL1` of channel `ch`.
    pub fn set_ctrl1(&mut self, ch: usize, v: Ctrl1) {
        self.etimer.ch(ch).ctrl1().write(|w| w.set(v.bits()));
    }

    /// Writes `COMP1` of channel `ch`.
    pub fn set_comp1(&mut self, ch: usize, v: u16) {
        self.etimer.ch(ch).comp1().write(|w| w.set(v));
    }

    /// Writes `INTDMA` (interrupt and DMA enables) of channel `ch`, for
    /// example [`STS_TCF1`] for the COMP1 compare interrupt.
    pub fn set_intdma(&mut self, ch: usize, v: u16) {
        self.etimer.ch(ch).intdma().write(|w| w.set(v));
    }

    /// Writes `CCCTRL` of channel `ch`.
    pub fn set_ccctrl(&mut self, ch: usize, v: Ccctrl) {
        self.etimer.ch(ch).ccctrl().write(|w| w.set(v.bits()));
    }

    /// Writes `CTRL3` of channel `ch`.
    pub fn set_ctrl3(&mut self, ch: usize, v: u16) {
        self.etimer.ch(ch).ctrl3().write(|w| w.set(v));
    }

    /// Starts the input capture of channel `ch` (`CCCTRL.B.ARM = 1`).
    pub fn arm(&mut self, ch: usize) {
        self.etimer.ch(ch).ccctrl().modify(|_, w| w.arm().set_bit());
    }

    /// The status flags of channel `ch` (`STS`).
    pub fn status(&self, ch: usize) -> u16 {
        self.etimer.ch(ch).sts().read().bits()
    }

    /// Clears status flags of channel `ch` (`STS.R = mask`, write 1 to clear).
    pub fn clear_status(&mut self, ch: usize, mask: u16) {
        self.etimer.ch(ch).sts().write(|w| w.set(mask));
    }

    /// Pops the capture 1 FIFO of channel `ch`.
    pub fn capt1(&mut self, ch: usize) -> u16 {
        self.etimer.ch(ch).capt1().read().bits()
    }

    /// Pops the capture 2 FIFO of channel `ch`.
    pub fn capt2(&mut self, ch: usize) -> u16 {
        self.etimer.ch(ch).capt2().read().bits()
    }
}
