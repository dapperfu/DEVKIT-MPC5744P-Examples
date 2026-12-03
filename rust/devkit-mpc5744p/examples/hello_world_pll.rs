//! Hello_World_PLL: system clock 160 MHz from PLL0, CLKOUT0 = PLL0 / 10.
//!
//! Rust version of `Examples/MPC5744P/Hello_World_PLL` (`HelloWorldPLL.c`).
//! The program sets the flash wait states for 160 MHz, runs PLL0 at 160 MHz
//! from the 40 MHz crystal as system clock (peripheral bridge clock
//! undivided), turns the red LED (PC11) output on and routes PLL0 PHI / 10
//! (16 MHz) to CLKOUT0 on PB6.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll, Source};
use hal::flash;
use hal::gpio::{PadConfig, Siul2Ext};
use hal::intc::Intc;
use hal::mode::ModeEntry;

/// PB6 as CLKOUT_0 (`MSCR[PB6].R = 0x02000001`).
const CLKOUT_PAD: PadConfig = PadConfig::new().obe(true).sss(1);
const _: () = assert!(CLKOUT_PAD.bits() == 0x0200_0001);

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut i: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // memory_config_160mhz(); crossbar_config() is an empty placeholder.
    flash::configure_memory(&dp.pflash, &dp.pramc, flash::PFCR1_160MHZ);

    // system160mhz(): PBRIDGE clock = sysclk / 1, PLL0 160 MHz, DRUN.
    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 0, clocks::PLL1_MFD10, |_| {});

    // Pad PC11: red LED output.
    let pins = dp.siul2.split().pins;
    let _red = pins.pc11.into_output();

    // clock_out_PLL(): CLKOUT0 = PLL0 PHI / 10 on PB6.
    cgm.set_clkout0(Source::PLL0_PHI, 9);
    let _clkout = pins.pb6.configure(CLKOUT_PAD);

    loop {
        i = core::hint::black_box(i).wrapping_add(1);
    }
}
