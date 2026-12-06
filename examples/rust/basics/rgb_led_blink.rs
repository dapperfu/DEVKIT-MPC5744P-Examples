//! RGB LED blink: the three colours of the RGB LED blink, each on a timer
//! of its own.
//!
//! The Rust counterpart of `examples/basics/Hello_World_FreeRTOS`, with the
//! same timings:
//!
//! | LED          | Timer         | Blinks at | Changes every |
//! | ------------ | ------------- | --------- | ------------- |
//! | red (PC11)   | PIT channel 0 | 0.5 Hz    | 1000 ms       |
//! | green (PC12) | PIT channel 1 | 1 Hz      | 500 ms        |
//! | blue (PC13)  | PIT channel 2 | 2 Hz      | 250 ms        |
//!
//! One blink is the LED on and then off, so a LED that blinks at 1 Hz
//! changes twice a second: every 500 ms.
//!
//! The C example has one FreeRTOS task for each LED. There is no RTOS here:
//! each LED has one channel of the periodic interrupt timer (PIT) instead.
//! A channel counts down, sets its flag when it reaches zero and starts
//! again by itself. The main loop looks at the three flags in turn, and
//! changes a LED when its flag is set. No interrupts are used.
//!
//! With the system clock at 160 MHz the PIT is clocked at 40 MHz.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::Siul2Ext;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::pit::Pit;

/// The clock of the PIT: the system clock (160 MHz) divided by 4.
const PIT_CLOCK_HZ: u32 = 40_000_000;

/// The time from one change of each LED to the next, in milliseconds: half
/// of the time of one blink.
const RED_DELAY_MS: u32 = 1000; // 0.5 Hz
const GREEN_DELAY_MS: u32 = 500; // 1 Hz
const BLUE_DELAY_MS: u32 = 250; // 2 Hz

/// The PIT channel of each LED.
const RED_CHANNEL: usize = 0;
const GREEN_CHANNEL: usize = 1;
const BLUE_CHANNEL: usize = 2;

/// The load value of a PIT channel that sets its flag every `ms`
/// milliseconds. A channel counts from the load value down to 0, so one
/// period is the load value + 1 clocks.
const fn pit_load(ms: u32) -> u32 {
    PIT_CLOCK_HZ / 1000 * ms - 1
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // Clocks of the peripherals in use: on in every run mode. This takes
    // effect when system_160mhz() changes the mode.
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Pit0, 1);

    // System clock 160 MHz from the PLL; the PIT clock is that divided by
    // 3 + 1.
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    // The LED pins: outputs, LEDs on. A LED is on when its pin is low.
    let pins = dp.siul2.split().pins;
    let mut red = pins.pc11.into_gpio_output();
    let mut green = pins.pc12.into_gpio_output();
    let mut blue = pins.pc13.into_gpio_output();
    red.set_low();
    green.set_low();
    blue.set_low();

    // One PIT channel for each LED.
    let mut pit = Pit::new(dp.pit_0);
    pit.enable();
    pit.set_load(RED_CHANNEL, pit_load(RED_DELAY_MS));
    pit.set_load(GREEN_CHANNEL, pit_load(GREEN_DELAY_MS));
    pit.set_load(BLUE_CHANNEL, pit_load(BLUE_DELAY_MS));
    pit.start(RED_CHANNEL);
    pit.start(GREEN_CHANNEL);
    pit.start(BLUE_CHANNEL);

    loop {
        if pit.has_expired(RED_CHANNEL) {
            pit.clear_flag(RED_CHANNEL);
            red.toggle();
        }
        if pit.has_expired(GREEN_CHANNEL) {
            pit.clear_flag(GREEN_CHANNEL);
            green.toggle();
        }
        if pit.has_expired(BLUE_CHANNEL) {
            pit.clear_flag(BLUE_CHANNEL);
            blue.toggle();
        }
    }
}
