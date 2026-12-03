//! Hello_World: CLKOUT0 = IRC / 10 (1.6 MHz) on PB6.
//!
//! Rust version of `Examples/MPC5744P/Hello_World` (`HelloWorld.c`). The
//! MPC5744P runs from its 16 MHz IRC; the program sets the flash wait states
//! for 16 MHz, turns the red LED (PC11) output on, routes IRC / 10 to CLKOUT0
//! on PB6 (J1_16) and then idles.

#![no_std]
#![no_main]

use devkit_mpc5744p::{entry, hal, pac};
use hal::clock::{Cgm, Source};
use hal::flash;
use hal::gpio::{PadConfig, Siul2Ext};
use hal::intc::Intc;

/// PB6 as CLKOUT_0: output buffer on, SSS = 1 (`MSCR[PB6].R = 0x02000001`).
const CLKOUT_PAD: PadConfig = PadConfig::new().obe(true).sss(1);
const _: () = assert!(CLKOUT_PAD.bits() == 0x0200_0001);

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut counter: u32 = 0;

    // xcptn_xmpl(): configure and enable interrupts.
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // memory_config_16mhz(): flash wait states, flash master access.
    flash::configure_memory(&dp.pflash, &dp.pramc, flash::PFCR1_16MHZ);

    // Pad PC11: red LED output.
    let pins = dp.siul2.split().pins;
    let _red = pins.pc11.into_output();

    // clock_out_FIRC(): CLKOUT0 = IRC / 10 on PB6.
    let mut cgm = Cgm::new(dp.mc_cgm);
    cgm.set_clkout0(Source::IRC, 9);
    let _clkout = pins.pb6.configure(CLKOUT_PAD);

    loop {
        counter = core::hint::black_box(counter).wrapping_add(1);
    }
}
