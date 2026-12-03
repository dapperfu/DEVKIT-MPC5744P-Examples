//! eTimer: eTimer_0 channel 0 interrupts every second and blinks the red
//! LED.
//!
//! Rust version of `Examples/MPC5744P/eTimer_MPC5744P` (`main.c`). The
//! program enters RUN0 with the system clock on PLL1 (200 MHz), sets up the
//! auxiliary clocks (MC_CLK = PLL0 50 MHz / 10 = 5 MHz), and lets eTimer_0
//! channel 0 count MC_CLK / 128 up to 0x9896 (1 s) repeatedly; the COMP1
//! interrupt (priority 1) toggles PC11.

#![no_std]
#![no_main]

use core::cell::RefCell;

use critical_section::Mutex;
use devkit_mpc5744p::{entry, hal, pac};
use hal::clock::{Cgm, Divider, Pll, Pll0Dividers, Pll1Dividers, Source};
use hal::etimer::{prisrc, Ccctrl, CountMode, Ctrl1, Etimer, STS_TCF1};
use hal::gpio::{Custom, PadConfig, Siul2Ext, Slew, PC11};
use hal::intc::Intc;
use hal::mode::{Mode, ModeConfig, ModeEntry, Modes, SysClk};
use pac::{interrupt, Interrupt};

/// RUN0 with IRC, XOSC and PLL0 on and the IRC as system clock
/// (`RUN0_MC = 0x00130070`).
const RUN0_PLL0_IRC: ModeConfig = ModeConfig::new().xosc(true).pll0(true);
const _: () = assert!(RUN0_PLL0_IRC.bits() == 0x0013_0070);
/// RUN0 with PLL1 also on and PLL1 as system clock (`0x001300F4`).
const RUN0_PLL1: ModeConfig = ModeConfig::new().xosc(true).pll0(true).pll1(true).sysclk(SysClk::Pll1Phi);
const _: () = assert!(RUN0_PLL1.bits() == 0x0013_00F4);
/// PLL0 at 50 MHz from 40 MHz: PREDIV 1, MFD 10, RFDPHI 8, RFDPHI1 6.
const PLL0_50MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 6, rfdphi: 8, prediv: 1, mfd: 10 };
const _: () = assert!(PLL0_50MHZ.bits() == 0x3008_100A);
/// PLL1 at 200 MHz: MFD 20, RFDPHI 2.
const PLL1_200MHZ: Pll1Dividers = Pll1Dividers { rfdphi: 2, mfd: 20 };
const _: () = assert!(PLL1_200MHZ.bits() == 0x0002_0014);

/// PC11 as GPIO output with full drive strength (`MSCR[43].R = 0x32000000`).
const LED_PAD: PadConfig = PadConfig::new().slew(Slew::FullNoControl).obe(true);
const _: () = assert!(LED_PAD.bits() == 0x3200_0000);

/// Channel 0: rising edges of MC_CLK / 128, count up until COMP1, then
/// reinitialise (`CTRL1 = 0x3F40`).
const CTRL1: Ctrl1 = Ctrl1::new(CountMode::RisingEdges, prisrc::MC_CLK_DIV128).until_compare(true);
const _: () = assert!(CTRL1.bits() == 0x3F40);
/// Compare on COMP1 counting up (`CCCTRL = 0x0240`).
const CCCTRL: Ccctrl = Ccctrl::new().cmpmode(2).cpt2mode(1);
const _: () = assert!(CCCTRL.bits() == 0x0240);

struct Shared {
    etimer: Etimer<pac::Etimer0>,
    led: PC11<Custom>,
}

static SHARED: Mutex<RefCell<Option<Shared>>> = Mutex::new(RefCell::new(None));

/// `SysClk_Init()`: RUN0 on PLL1 at 200 MHz, peripheral bridge / 4.
fn sys_clk_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    cgm.select_pll0_input(Source::XOSC);
    cgm.select_pll1_input(Source::XOSC);
    pll.set_pll0(PLL0_50MHZ);
    me.configure(Mode::Run0, RUN0_PLL0_IRC);
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    pll.set_pll1(PLL1_200MHZ);
    me.set_run_pc(0, Modes::ALL_RUN);
    me.configure(Mode::Run0, RUN0_PLL1);
    cgm.regs().sc_dc0().write(|w| w.set(Divider::enabled(3).bits()));
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
}

/// `InitPeriClkGen()`: every auxiliary clock on; MC_CLK = 5 MHz.
fn init_peri_clk_gen(cgm: &Cgm) {
    let c = cgm.regs();
    c.ac0_sc().write(|w| w.set(Source::PLL0_PHI.bits())); // aux clock 0 <- PLL0
    c.ac0_dc0().write(|w| w.set(Divider::enabled(9).bits())); // MOTC_CLK /10: 5 MHz
    c.ac0_dc1().write(|w| w.set(Divider::enabled(7).bits())); // SGEN_CLK /8
    c.ac0_dc2().write(|w| w.set(Divider::enabled(1).bits())); // ADC_CLK /2
    c.ac6_sc().write(|w| w.set(Source::PLL1_PHI.bits())); // aux clock 6 <- PLL1
    c.ac6_dc0().write(|w| w.set(Divider::enabled(1).bits())); // CLKOUT0 /2
    c.ac10_sc().write(|w| w.set(Source::PLL1_PHI.bits())); // aux clock 10 <- PLL1
    c.ac10_dc0().write(|w| w.set(Divider::enabled(3).bits())); // ENET_CLK /4
    c.ac11_sc().write(|w| w.set(Source::PLL1_PHI.bits())); // aux clock 11 <- PLL1
    c.ac11_dc0().write(|w| w.set(Divider::enabled(3).bits())); // ENET_TIME_CLK /4
    c.ac5_sc().write(|w| w.set(Source::PLL0_PHI.bits())); // aux clock 5 <- PLL0
    c.ac5_dc0().write(|w| w.set(Divider::enabled(0).bits())); // LFAST_CLK /1
    c.ac2_dc0().write(|w| w.set(Divider::enabled(1).bits())); // CAN_PLL_CLK /2
    c.ac1_dc0().write(|w| w.set(Divider::enabled(1).bits())); // FRAY_PLL_CLK /2
    c.ac1_dc1().write(|w| w.set(Divider::enabled(1).bits())); // SENT_CLK /2
}
const _: () = assert!(Source::PLL0_PHI.bits() == 0x0200_0000 && Source::PLL1_PHI.bits() == 0x0400_0000);
const _: () = assert!(Divider::enabled(9).bits() == 0x8009_0000 && Divider::enabled(0).bits() == 0x8000_0000);

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut counter: u32 = 0;

    // HW_Init(): interrupts, clocks, auxiliary clocks, LED.
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: the eTimer handler only uses SHARED in a critical section.
    unsafe { intc.init() };
    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_clk_init(&mut me, &mut cgm, &mut pll);
    init_peri_clk_gen(&cgm);
    let pins = dp.siul2.split().pins;
    let mut led = pins.pc11.configure(LED_PAD);
    led.write_output(true);

    critical_section::with(|cs| {
        intc.set_psr(Interrupt::ETIMER_0_TC0IR, 0x8001);
        // ETimer_Init(): channel 0 counts to 0x9896 (1 s at 5 MHz / 128) and
        // interrupts on COMP1.
        let mut etimer = Etimer::new(dp.etimer_0);
        etimer.set_enabled_channels(0);
        etimer.set_ctrl1(0, CTRL1);
        etimer.set_comp1(0, 0x9896);
        etimer.set_intdma(0, STS_TCF1);
        etimer.set_ccctrl(0, CCCTRL);
        etimer.set_enabled_channels(0x0003);
        SHARED.borrow(cs).replace(Some(Shared { etimer, led }));
    });

    loop {
        counter = core::hint::black_box(counter).wrapping_add(1);
    }
}

/// `ETimer_ISR()`: clear the COMP1 flag and toggle the LED.
#[interrupt]
fn ETIMER_0_TC0IR() {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            s.etimer.clear_status(0, STS_TCF1);
            s.led.toggle_output();
        }
    });
}
