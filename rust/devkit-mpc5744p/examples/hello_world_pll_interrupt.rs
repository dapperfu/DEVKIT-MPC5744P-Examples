//! Hello_World_PLL_Interrupt: three PIT channels and a software interrupt
//! blink four LEDs.
//!
//! Rust version of `Examples/MPC5744P/Hello_World_PLL_Interrupt`
//! (`HelloWorldPLLInterrupt.c`, `pit.c`, `gpio.c`, `mode_entry.c`). With the
//! system clock at 160 MHz and the PIT clocked at 40 MHz:
//!
//! - PIT channel 0 (1 s, priority 10) toggles the red LED (PC11) and, every
//!   fourth time, raises software interrupt 1
//! - PIT channel 1 (0.5 s, priority 9) toggles the green LED (PC12)
//! - PIT channel 2 (0.25 s, priority 11) toggles the blue LED (PC13)
//! - software interrupt 1 (priority 15) toggles an external LED on PA0
//!
//! The handlers share the LEDs, the PIT and the INTC through a
//! critical-section mutex; the set-up runs in a critical section, so no
//! handler can run before they are in place.

#![no_std]
#![no_main]

use core::cell::RefCell;

use critical_section::Mutex;
use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::{Output, Siul2Ext, PA0, PC11, PC12, PC13};
use hal::intc::{psr_core0, Intc};
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::pit::Pit;
use pac::{interrupt, Interrupt};

struct Shared {
    pit: Pit,
    intc: Intc,
    led1: PC11<Output>,
    led2: PC12<Output>,
    led3: PC13<Output>,
    led4: PA0<Output>,
}

static SHARED: Mutex<RefCell<Option<Shared>>> = Mutex::new(RefCell::new(None));

/// `PITn_init(LDVAL)`: load value, interrupt enable, INTC priority, start.
fn pit_init(pit: &mut Pit, intc: &mut Intc, ch: usize, ldval: u32, irq: Interrupt, psr: u16) {
    pit.set_load(ch, ldval);
    pit.listen(ch);
    intc.set_psr(irq, psr);
    pit.start(ch);
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut counter: u32 = 0;

    // xcptn_xmpl(): configure and enable interrupts.
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: SHARED is only used inside critical sections.
    unsafe { intc.init() };

    // peri_clock_gating(): RUN_PC[0] gates everything off, RUN_PC[1] runs in
    // every mode, PIT_0 follows RUN_PC[1].
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Pit0, 1);

    // system160mhz(): sysclk 160 MHz from PLL0, PBRIDGE (PIT) clock / 4.
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    // initGPIO(): LEDs off (active low), buttons as inputs, test outputs low.
    let pins = dp.siul2.split().pins;
    let mut led1 = pins.pc11.into_gpio_output();
    led1.set_high();
    let mut led2 = pins.pc12.into_gpio_output();
    led2.set_high();
    let mut led3 = pins.pc13.into_gpio_output();
    led3.set_high();
    let mut led4 = pins.pa0.into_gpio_output();
    led4.set_high();
    let _sw1 = pins.pf12.into_gpio_input();
    let _sw2 = pins.pf13.into_gpio_input();
    let mut test1 = pins.pc10.into_gpio_output();
    test1.set_low();
    let mut test2 = pins.pc14.into_gpio_output();
    test2.set_low();

    let mut pit = Pit::new(dp.pit_0);
    critical_section::with(|cs| {
        // Enable the PIT before writing its registers; freeze in debug.
        pit.enable();
        pit.freeze_in_debug(true);
        // 40M PIT clocks * 4 sysclks / 160 MHz = 1 s; then 0.5 s, 0.25 s.
        pit_init(&mut pit, &mut intc, 0, 40_000_000, Interrupt::PIT_0_CH0, 0x800A);
        pit_init(&mut pit, &mut intc, 1, 20_000_000, Interrupt::PIT_0_CH1, 0x8009);
        pit_init(&mut pit, &mut intc, 2, 10_000_000, Interrupt::PIT_0_CH2, 0x800B);
        // SW_INT_1_init()
        intc.set_psr(Interrupt::INTC_SSCIR1, 0x800F);
        // Unfreeze the timers.
        pit.freeze_in_debug(false);
        SHARED.borrow(cs).replace(Some(Shared { pit, intc, led1, led2, led3, led4 }));
    });
    const _: () = assert!(psr_core0(10) == 0x800A && psr_core0(15) == 0x800F);

    loop {
        counter = core::hint::black_box(counter).wrapping_add(1);
    }
}

fn with_shared(f: impl FnOnce(&mut Shared)) {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            f(s);
        }
    });
}

/// `PIT0_isr()`: toggle LED1; every fourth time request software interrupt 1.
#[interrupt]
fn PIT_0_CH0() {
    static mut COUNTER: u8 = 0;
    *COUNTER = COUNTER.wrapping_add(1);
    let counter = &mut *COUNTER;
    with_shared(|s| {
        s.led1.toggle();
        if *counter == 4 {
            *counter = 0;
            s.intc.set_software_interrupt(1);
        }
        s.pit.clear_flag_rmw(0);
    });
}

/// `PIT1_isr()`: toggle LED2.
#[interrupt]
fn PIT_0_CH1() {
    with_shared(|s| {
        s.led2.toggle();
        s.pit.clear_flag_rmw(1);
    });
}

/// `PIT2_isr()`: toggle LED3.
#[interrupt]
fn PIT_0_CH2() {
    with_shared(|s| {
        s.led3.toggle();
        s.pit.clear_flag_rmw(2);
    });
}

/// `SW_INT_1_isr()`: toggle the external LED on PA0.
#[interrupt]
fn INTC_SSCIR1() {
    with_shared(|s| {
        s.led4.toggle();
        s.intc.clear_software_interrupt(1);
    });
}
