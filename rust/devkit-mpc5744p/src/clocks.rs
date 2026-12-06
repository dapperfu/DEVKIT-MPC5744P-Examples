//! The system clock setup of the C examples' `mode_entry.c`.
//!
//! `system160mhz()` sets the peripheral bridge divider, then
//! `PLL_160MHz()` runs PLL0 from the 40 MHz crystal at 160 MHz (and PLL1 from
//! PLL0 PHI1), selects PLL0 PHI as the DRUN system clock and re-enters DRUN.
//! The examples' copies differ in the bridge divider (`SC_DC0.DIV` 0, 3 or
//! 15), in PLL1's MFD (10 or 5) and in whether they set up a peripheral
//! configuration just before the transition; [`system_160mhz`] takes these
//! as arguments.

use hal::clock::{Cgm, Pll, Pll0Dividers, Pll1Dividers, Source};
use hal::mode::{Mode, ModeConfig, ModeEntry, SysClk};

use crate::hal;

/// DRUN with the crystal and PLL0 on and PLL0 PHI as system clock
/// (`DRUN_MC = 0x00130072`).
pub const DRUN_PLL0: ModeConfig = ModeConfig::new().xosc(true).pll0(true).sysclk(SysClk::Pll0Phi);
const _: () = assert!(DRUN_PLL0.bits() == 0x0013_0072);

/// PLL0 at 160 MHz from the 40 MHz crystal: 40 MHz * 16 / (1 * 4); PHI1 is
/// also 160 MHz.
pub const PLL0_160MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 4, rfdphi: 4, prediv: 1, mfd: 16 };

/// PLL1 at PLL0's frequency, as most examples program it (RFDPHI 10, MFD 10).
pub const PLL1_MFD10: Pll1Dividers = Pll1Dividers { rfdphi: 10, mfd: 10 };
/// PLL1 as the SPI, SPI_DMA, eDMA, LP_STOP and register protection examples
/// program it (RFDPHI 10, MFD 5).
pub const PLL1_MFD5: Pll1Dividers = Pll1Dividers { rfdphi: 10, mfd: 5 };

/// The examples' `PLL_160MHz()`.
///
/// Connects the crystal to PLL0 (`AC3_SC`) and PLL0 PHI1 to PLL1 (`AC4_SC`),
/// programs PLL1 and PLL0 field by field, runs `before_transition` (where
/// some examples configure a peripheral's run configuration), sets
/// [`DRUN_PLL0`] and re-enters DRUN.
pub fn pll_160mhz(
    me: &mut ModeEntry,
    cgm: &mut Cgm,
    pll: &mut Pll,
    pll1: Pll1Dividers,
    before_transition: impl FnOnce(&mut ModeEntry),
) {
    cgm.select_pll0_input(Source::XOSC);
    cgm.select_pll1_input(Source::PLL0_PHI1);
    pll.set_pll1_fields(pll1);
    pll.set_pll0_fields(PLL0_160MHZ);
    before_transition(me);
    me.configure(Mode::Drun, DRUN_PLL0);
    me.transition(Mode::Drun);
}

/// The examples' `system160mhz()`: peripheral bridge clock = system clock /
/// (`pbridge_div` + 1), then [`pll_160mhz`].
pub fn system_160mhz(
    me: &mut ModeEntry,
    cgm: &mut Cgm,
    pll: &mut Pll,
    pbridge_div: u8,
    pll1: Pll1Dividers,
    before_transition: impl FnOnce(&mut ModeEntry),
) {
    cgm.set_system_divider(pbridge_div);
    pll_160mhz(me, cgm, pll, pll1, before_transition);
}
