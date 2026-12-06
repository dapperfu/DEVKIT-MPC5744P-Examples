//! Clock generation (MC_CGM, MPC5744P RM ch. 27) and the PLLs (PLLDIG,
//! ch. 25).
//!
//! The DEVKIT's oscillators are the 16 MHz IRCOSC and a 40 MHz crystal
//! (XOSC). PLL0 takes its input from the auxiliary clock selector 3 (IRC or
//! XOSC), PLL1 from selector 4 (XOSC or PLL0 PHI1). The system clock is
//! chosen by the current mode's configuration ([`crate::mode`]); the
//! dividers here derive the peripheral bridge, motor control, ADC, SGEN,
//! CAN, CLKOUT and other clocks from it or from the auxiliary selectors.

use crate::pac;

/// Value of a clock divider register (`SC_DC0`, `ACx_DCy`): divider enable
/// `DE` (bit 31) and `DIV` (bits 16+); the clock is divided by `DIV + 1`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Divider(u32);

impl Divider {
    /// Enabled, dividing by `div + 1`.
    pub const fn enabled(div: u8) -> Self {
        Self(1 << 31 | (div as u32) << 16)
    }
    /// Disabled.
    pub const fn disabled() -> Self {
        Self(0)
    }
    /// The raw register value.
    pub const fn bits(self) -> u32 {
        self.0
    }
}

/// Value of an auxiliary clock selector register (`ACx_SC`): `SELCTL`
/// (bits 26:24). The sources each selector offers are in MPC5744P RM
/// Table 27-x; the ones the examples use:
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Source(u8);

impl Source {
    /// 16 MHz internal RC oscillator.
    pub const IRC: Self = Self(0);
    /// External crystal oscillator.
    pub const XOSC: Self = Self(1);
    /// PLL0 PHI output.
    pub const PLL0_PHI: Self = Self(2);
    /// PLL0 PHI1 output (PLL1 input, selector 4).
    pub const PLL0_PHI1: Self = Self(3);
    /// PLL1 PHI output.
    pub const PLL1_PHI: Self = Self(4);

    /// A raw `SELCTL` value.
    pub const fn from_selctl(sel: u8) -> Self {
        Self(sel)
    }
    /// The `SELCTL` value.
    pub const fn selctl(self) -> u8 {
        self.0
    }
    /// The raw `ACx_SC` register value.
    pub const fn bits(self) -> u32 {
        (self.0 as u32) << 24
    }
}

/// PLL0 dividers (`PLLDIG_PLL0DV`): PLL0_PHI = fin * MFD / (PREDIV * RFDPHI),
/// PLL0_PHI1 = fin * MFD / (PREDIV * RFDPHI1).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Pll0Dividers {
    /// PHI1 reduced frequency divider (bits 30:27).
    pub rfdphi1: u8,
    /// PHI reduced frequency divider (bits 21:16).
    pub rfdphi: u8,
    /// Input clock predivider (bits 14:12).
    pub prediv: u8,
    /// Loop multiplication factor divider (bits 6:0).
    pub mfd: u8,
}

impl Pll0Dividers {
    /// The raw `PLL0DV` value.
    pub const fn bits(self) -> u32 {
        (self.rfdphi1 as u32) << 27 | (self.rfdphi as u32) << 16 | (self.prediv as u32) << 12 | self.mfd as u32
    }
}

/// PLL1 dividers (`PLLDIG_PLL1DV`): PLL1_PHI = fin * MFD / (2 * RFDPHI).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Pll1Dividers {
    /// PHI reduced frequency divider (bits 21:16).
    pub rfdphi: u8,
    /// Loop multiplication factor divider (bits 6:0).
    pub mfd: u8,
}

impl Pll1Dividers {
    /// The raw `PLL1DV` value.
    pub const fn bits(self) -> u32 {
        (self.rfdphi as u32) << 16 | self.mfd as u32
    }
}

/// The MC_CGM driver.
pub struct Cgm {
    cgm: pac::McCgm,
}

impl Cgm {
    /// Takes MC_CGM.
    pub fn new(cgm: pac::McCgm) -> Self {
        Self { cgm }
    }

    /// The registers, for the divider and selector writes of the examples.
    pub fn regs(&self) -> &pac::mc_cgm::RegisterBlock {
        &self.cgm
    }

    /// Releases MC_CGM.
    pub fn free(self) -> pac::McCgm {
        self.cgm
    }

    /// Sets the peripheral bridge clock divider as the examples' `system160mhz()`:
    /// `SC_DC0.B.DIV = div; SC_DC0.B.DE = 1` (two read-modify-writes).
    pub fn set_system_divider(&mut self, div: u8) {
        self.cgm.sc_dc0().modify(|_, w| w.div().set(div));
        self.cgm.sc_dc0().modify(|_, w| w.de().set_bit());
    }

    /// Selects the PLL0 input (`AC3_SC.B.SELCTL`, read-modify-write).
    pub fn select_pll0_input(&mut self, src: Source) {
        self.cgm.ac3_sc().modify(|_, w| w.selctl().bit(src.selctl() != 0));
    }

    /// Selects the PLL1 input (`AC4_SC.B.SELCTL`, read-modify-write).
    pub fn select_pll1_input(&mut self, src: Source) {
        self.cgm.ac4_sc().modify(|_, w| w.selctl().set(src.selctl()));
    }

    /// Routes `src / (div + 1)` to CLKOUT0 as the examples' `clock_out_*()`:
    /// `AC6_SC.B.SELCTL = src; AC6_DC0.B.DE = 1; AC6_DC0.B.DIV = div`.
    pub fn set_clkout0(&mut self, src: Source, div: u8) {
        self.cgm.ac6_sc().modify(|_, w| w.selctl().set(src.selctl()));
        self.cgm.ac6_dc0().modify(|_, w| w.de().set_bit());
        self.cgm.ac6_dc0().modify(|_, w| w.div().set(div));
    }
}

/// The PLLDIG driver.
pub struct Pll {
    pll: pac::Plldig,
}

impl Pll {
    /// Takes PLLDIG.
    pub fn new(pll: pac::Plldig) -> Self {
        Self { pll }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::plldig::RegisterBlock {
        &self.pll
    }

    /// Releases PLLDIG.
    pub fn free(self) -> pac::Plldig {
        self.pll
    }

    /// Writes the PLL0 dividers in one write (`PLL0DV.R = ...`).
    pub fn set_pll0(&mut self, dv: Pll0Dividers) {
        self.pll.pll0dv().write(|w| w.set(dv.bits()));
    }

    /// Writes the PLL1 dividers in one write (`PLL1DV.R = ...`).
    pub fn set_pll1(&mut self, dv: Pll1Dividers) {
        self.pll.pll1dv().write(|w| w.set(dv.bits()));
    }

    /// Writes the PLL0 dividers field by field, as the examples'
    /// `PLL_160MHz()`: RFDPHI1, RFDPHI, PREDIV, then MFD.
    pub fn set_pll0_fields(&mut self, dv: Pll0Dividers) {
        self.pll.pll0dv().modify(|_, w| w.rfdphi1().set(dv.rfdphi1));
        self.pll.pll0dv().modify(|_, w| w.rfdphi().set(dv.rfdphi));
        self.pll.pll0dv().modify(|_, w| w.prediv().set(dv.prediv));
        self.pll.pll0dv().modify(|_, w| w.mfd().set(dv.mfd));
    }

    /// Writes the PLL1 dividers field by field (RFDPHI, then MFD).
    pub fn set_pll1_fields(&mut self, dv: Pll1Dividers) {
        self.pll.pll1dv().modify(|_, w| w.rfdphi().set(dv.rfdphi));
        self.pll.pll1dv().modify(|_, w| w.mfd().set(dv.mfd));
    }
}
