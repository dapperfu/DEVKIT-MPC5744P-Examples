//! 12-bit SAR ADCs (ADC_0..3, MPC5744P RM ch. 35).
//!
//! The C examples use normal conversions: the channels enabled in `NCMR0` are
//! converted one after the other when `MCR[NSTART]` is set (once in one-shot
//! mode, repeatedly in scan mode), each result lands in `CDR[ch]`, and
//! `ISR[ECH]` flags the end of the chain. [`Adc::calibrate`] and
//! [`Adc::start_scan`] are the `ADC1_Calibration()` and `ADC1_Init()` of the
//! ADC example (`adc.c`).
//!
//! ADC_0 and ADC_1 also convert the internal channels 10 (band gap) and 15
//! (temperature sensor TSENS0/TSENS1), which the TSENS example reads.

use crate::pac;

/// An ADC instance.
pub trait Instance: core::ops::Deref<Target = pac::adc_0::RegisterBlock> {}
impl Instance for pac::Adc0 {}
impl Instance for pac::Adc1 {}
impl Instance for pac::Adc2 {}
impl Instance for pac::Adc3 {}

/// Conversion clock of `MCR[ADCLKSEL]`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AdcClock {
    /// Half the ADC clock (`ADCLKSEL = 0`).
    Half,
    /// The ADC clock (`ADCLKSEL = 1`).
    Full,
}

/// A conversion result register (`CDR[ch]`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Conversion(u32);

impl Conversion {
    /// Conversion data (`CDATA`).
    pub fn data(self) -> u16 {
        self.0 as u16
    }
    /// The register holds a new result (`VALID`).
    pub fn is_valid(self) -> bool {
        self.0 & 1 << 19 != 0
    }
    /// A result was overwritten before being read (`OVERW`).
    pub fn overwritten(self) -> bool {
        self.0 & 1 << 18 != 0
    }
}

/// The ADC driver.
pub struct Adc<A> {
    adc: A,
}

impl<A: Instance> Adc<A> {
    /// Takes an ADC.
    pub fn new(adc: A) -> Self {
        Self { adc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::adc_0::RegisterBlock {
        &self.adc
    }

    /// Releases the ADC.
    pub fn free(self) -> A {
        self.adc
    }

    /// Adds channel `ch` (0..15) to the normal conversion chain
    /// (`NCMR0.B.CHn = 1`).
    pub fn enable_channel(&mut self, ch: u8) {
        self.adc.ncmr0().modify(|r, w| w.set(r.bits() | 1 << ch));
    }

    /// Calibrates the converter (`ADC1_Calibration()`): power down, ADC
    /// clock / 2, start the calibration test, power up, wait while it is busy.
    /// Returns whether the ADC reports itself calibrated (`MSR[CALIBRTD]`).
    pub fn calibrate(&mut self) -> bool {
        self.adc.mcr().modify(|_, w| w.pwdn().set_bit());
        self.adc.mcr().modify(|_, w| w.adclksel().clear_bit());
        self.adc.calbistreg().modify(|_, w| w.test_en().set_bit());
        self.adc.mcr().modify(|_, w| w.pwdn().clear_bit());
        while self.adc.calbistreg().read().c_t_busy().bit() {}
        self.adc.msr().read().calibrtd().bit()
    }

    /// Starts continuous normal scans (`ADC1_Init()`): power down, allow
    /// overwriting results, scan mode, the given conversion clock, power up,
    /// start.
    pub fn start_scan(&mut self, clock: AdcClock) {
        self.adc.mcr().modify(|_, w| w.pwdn().set_bit());
        self.adc.mcr().modify(|_, w| w.owren().set_bit());
        self.adc.mcr().modify(|_, w| w.mode().set_bit());
        self.adc.mcr().modify(|_, w| w.adclksel().bit(clock == AdcClock::Full));
        self.adc.mcr().modify(|_, w| w.pwdn().clear_bit());
        self.adc.mcr().modify(|_, w| w.nstart().set_bit());
    }

    /// Starts a normal conversion chain (`MCR.B.NSTART = 1`).
    pub fn start_normal(&mut self) {
        self.adc.mcr().modify(|_, w| w.nstart().set_bit());
    }

    /// Whether the normal chain has been converted (`ISR[ECH]`).
    pub fn chain_complete(&self) -> bool {
        self.adc.isr().read().ech().bit()
    }

    /// Clears the end of chain flag (`ISR.R = 1`, write 1 to clear).
    pub fn clear_chain_complete(&mut self) {
        self.adc.isr().write(|w| w.set(1));
    }

    /// The result register of channel `ch`.
    pub fn conversion(&self, ch: usize) -> Conversion {
        Conversion(self.adc.cdr(ch).read().bits())
    }

    /// The conversion data of channel `ch` (`CDR[ch].B.CDATA`).
    pub fn read(&self, ch: usize) -> u16 {
        self.adc.cdr(ch).read().cdata().bits()
    }
}
