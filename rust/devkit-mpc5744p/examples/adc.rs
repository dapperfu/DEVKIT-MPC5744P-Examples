//! ADC: the potentiometer on ADC_1 channel 6 drives the RGB LED.
//!
//! Rust version of `Examples/MPC5744P/ADC_MPC5744P` (`main.c`, `adc.c`,
//! `mode_entry.c`). With the system clock at 160 MHz, ADC_1 scans channel 6
//! (PE12, the DEVKIT potentiometer) continuously from an 32 MHz ADC clock
//! (PLL0 PHI / 5). After every scan the three most significant bits of the
//! 12-bit result are shown on the active low RGB LED: bit 11 red (PC11),
//! bit 10 green (PC12), bit 9 blue (PC13).

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::adc::{Adc, AdcClock};
use hal::clock::{Cgm, Divider, Pll, Source};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};

/// ADC reference voltage in mV.
const ADC_VREF: u32 = 3300;

/// ADC analog clock: enabled, PLL0 PHI / 5 (`AC0_DC2.R = 0x80040000`).
const ADC_CLK_DIV: Divider = Divider::enabled(4);
const _: () = assert!(ADC_CLK_DIV.bits() == 0x8004_0000);

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut counter: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // peri_clock_gating(): ADC_1 follows RUN_PC[1], which runs in all modes.
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Adc1, 1);

    // system160mhz(): sysclk = 160 MHz, PBRIDGE = sysclk / 4.
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    // LED_Config(): RGB LED outputs, off (active low).
    let pins = dp.siul2.split().pins;
    let mut red = pins.pc11.into_output();
    let mut green = pins.pc12.into_output();
    let mut blue = pins.pc13.into_output();
    red.set_high();
    green.set_high();
    blue.set_high();

    // PLL0 PHI as ADC analog clock source, divided by 5.
    cgm.regs().ac0_sc().modify(|_, w| w.selctl().set(Source::PLL0_PHI.selctl()));
    cgm.regs().ac0_dc2().write(|w| w.set(ADC_CLK_DIV.bits()));

    // ADC1_PadConfig_ChanSelect(): PE12 (ADC1_AN6) analog, channel 6 scanned.
    let mut adc = Adc::new(dp.adc_1);
    let _pot = pins.pe12.into_analog();
    adc.enable_channel(6);
    // ADC1_Calibration(); the result is not used, as in the C example.
    let _calibrated = adc.calibrate();
    // ADC1_Init(): scan mode, ADC clock = bus clock, start.
    adc.start_scan(AdcClock::Full);

    loop {
        counter = core::hint::black_box(counter).wrapping_add(1);
        if adc.chain_complete() {
            // ADC1_Read_Chan()
            let result = adc.read(6);
            let _result_mv = core::hint::black_box((ADC_VREF * result as u32 / 0xFFF) as u16);
            // update_LEDs(): a 0 bit turns its LED on.
            red.write_output(result & 0x0800 != 0);
            green.write_output(result & 0x0400 != 0);
            blue.write_output(result & 0x0200 != 0);
            adc.clear_chain_complete();
        }
    }
}
