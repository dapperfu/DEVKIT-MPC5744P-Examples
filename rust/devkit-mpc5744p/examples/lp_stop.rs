//! LP_STOP: enters STOP0 and wakes up on the PIT, alternating red and green.
//!
//! Rust version of `Examples/MPC5744P/LP_STOP_MPC5744P` (`main.c`,
//! `mode_entry.c`). After setting the system clock to 160 MHz (peripheral
//! bridge / 16, so the PIT runs at 10 MHz), the program enables RUN3 and
//! STOP0 and moves to RUN3 on the IRC. Then, forever: turn the red LED on,
//! start a 1 s PIT channel 0 that keeps running in STOP0, enter STOP0; the
//! PIT interrupt wakes the core and flashes the blue LED three times; back in
//! RUN3 the red LED goes off. The same follows with the green LED. The NMI
//! (WKPU channel 0, falling edge, pin J1.2 to GND) also wakes the core.

#![no_std]
#![no_main]

use core::cell::RefCell;

use critical_section::Mutex;
use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::e200::asm::delay;
use hal::gpio::{Output, Siul2Ext, PC13};
use hal::intc::Intc;
use hal::mode::{Mode, ModeConfig, ModeEntry, Modes, Peripheral};
use hal::pit::Pit;
use pac::{interrupt, Interrupt};

/// RUN3 and STOP0 enabled (`ME.R = 0x00000480`).
const ENABLED_MODES: Modes = Modes::NONE.with(Mode::Run3).with(Mode::Stop0);
const _: () = assert!(ENABLED_MODES.bits() == 0x0000_0480);
/// RUN3: main regulator, flash normal, IRC as system clock, as the C value
/// `0x001F0010` (which also sets bits 19:18).
const RUN3_IRC: ModeConfig = ModeConfig::from_bits(0x001F_0010);
const _: () = assert!(RUN3_IRC.bits() & 0x0013_FFFF == ModeConfig::new().bits());
/// STOP0: main regulator, flash normal, IRC as system clock (`0x00130010`).
const STOP0_IRC: ModeConfig = ModeConfig::new();
const _: () = assert!(STOP0_IRC.bits() == 0x0013_0010);
/// Run peripheral configuration 7: DRUN and RUN3 (`RUN_PC[7].R = 0x88`).
const RUN_PC7: Modes = Modes::NONE.with(Mode::Drun).with(Mode::Run3);
const _: () = assert!(RUN_PC7.bits() == 0x88);
/// Low power peripheral configuration 7: STOP0 (`LP_PC[7].R = 0x400`).
const LP_PC7: Modes = Modes::NONE.with(Mode::Stop0);
const _: () = assert!(LP_PC7.bits() == 0x400);

struct Shared {
    pit: Pit,
    intc: Intc,
    blue: PC13<Output>,
}

static SHARED: Mutex<RefCell<Option<Shared>>> = Mutex::new(RefCell::new(None));

/// `PIT0_Init()`: with the PIT disabled, channel 0 counts 10 M PIT clocks
/// (1 s at 10 MHz) with its interrupt on (`TCTRL.R = 3`), priority 15; then
/// the PIT is enabled.
fn pit0_init() {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            s.pit.disable();
            s.pit.set_load(0, 10_000_000);
            s.pit.set_control(0, 0x0000_0003);
            s.intc.set_psr(Interrupt::PIT_0_CH0, 0x800F);
            s.pit.enable();
        }
    });
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut stop_counter: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: the PIT handler only uses SHARED in a critical section.
    unsafe { intc.init() };

    // peri_clock_gating(): PIT_0 uses RUN_PC[7] (DRUN, RUN3) and LP_PC[7]
    // (STOP0): PCTL30.R = 0x3F.
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_pc(7, RUN_PC7);
    me.set_lp_pc(7, LP_PC7);
    me.write_pctl(Peripheral::Pit0, 0x3F);

    // system160mhz(): sysclk 160 MHz, PBRIDGE (PIT) clock / 16 = 10 MHz.
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 15, clocks::PLL1_MFD5, |_| {});

    // Enable STOP0 and RUN3. The MPC574xP cannot go from DRUN to STOP0, so
    // configure RUN3 and STOP0 and enter RUN3 first.
    me.enable_modes(ENABLED_MODES);
    me.configure(Mode::Run3, RUN3_IRC);
    me.configure(Mode::Stop0, STOP0_IRC);
    me.transition(Mode::Run3);
    me.wait_mode(Mode::Run3);

    // RGB LED outputs, off (active low).
    let pins = dp.siul2.split().pins;
    let mut red = pins.pc11.into_output();
    let mut green = pins.pc12.into_output();
    let mut blue = pins.pc13.into_output();
    red.set_high();
    green.set_high();
    blue.set_high();

    // WKPU: NMI (channel 0) as machine check request, falling edge, wake-up
    // enabled.
    let wkpu = dp.wkpu;
    wkpu.ncr().modify(|_, w| w.ndss0().set(0x2));
    wkpu.ncr().modify(|_, w| w.nfee0().set_bit());
    wkpu.ncr().modify(|_, w| w.nwre0().set_bit());

    critical_section::with(|cs| {
        SHARED.borrow(cs).replace(Some(Shared { pit: Pit::new(dp.pit_0), intc, blue }));
    });

    loop {
        // Red LED on (GPDO.B.PDO = 0; bits 7:1 are reserved), sleep until the PIT (or the NMI) wakes the core.
        red.set_low();
        pit0_init();
        me.enter_stop();
        // On STOP0 exit the code continues here.
        me.wait_mode(Mode::Run3);
        red.set_high();
        // Clear the NMI flag (write 1 to clear, read-modify-write as in C);
        // left set, it would wake the core at once.
        wkpu.nsr().modify(|_, w| w.nif0().set_bit());
        delay(500_000);

        // The same with the green LED.
        green.set_low();
        pit0_init();
        me.enter_stop();
        me.wait_mode(Mode::Run3);
        green.set_high();
        wkpu.nsr().modify(|_, w| w.nif0().set_bit());
        delay(500_000);

        stop_counter = core::hint::black_box(stop_counter).wrapping_add(1);
    }
}

/// `PIT0_ISR()`: clear the flag, toggle the blue LED six times with a delay
/// between, then stop channel 0.
#[interrupt]
fn PIT_0_CH0() {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            s.pit.clear_flag(0);
            for _ in 0..6 {
                s.blue.toggle();
                delay(500_000);
            }
            s.pit.stop(0);
        }
    });
}
