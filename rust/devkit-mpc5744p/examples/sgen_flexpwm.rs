//! SGEN_FlexPWM: a sine wave on PD7 and a PWM pair whose duty cycle sweeps
//! up and down.
//!
//! Rust version of `Examples/MPC5744P/SGEN_FlexPWM_MPC5744P` (`main.c`). In
//! RUN0 with the system clock on PLL1 (200 MHz), MOTC_CLK is PLL0 (160 MHz)
//! and SGEN_CLK is PLL0 / 8. The sine wave generator drives PD7 at full
//! amplitude (IOFREQ 128). FlexPWM_0 submodule 0 runs PWM A0 (PA11) and B0
//! (PA10) with a modulo of 4096 on MOTC_CLK / 16; B0 is high for the second
//! half of each period, and A0's falling edge (VAL3) sweeps from 1 to 4095
//! and back, one step per busy-wait of 10000 iterations.

#![no_std]
#![no_main]

use devkit_mpc5744p::{entry, hal, pac};
use hal::clock::{Cgm, Divider, Pll, Pll0Dividers, Pll1Dividers, Source};
use hal::e200::asm::delay;
use hal::gpio::{PadConfig, Siul2Ext};
use hal::intc::Intc;
use hal::mode::{Mode, ModeConfig, ModeEntry, Modes, Peripheral, SysClk};

/// SGEN_CLK divider: PLL0 / (7 + 1).
const AUX0_CLK_DIV1: u8 = 7;
/// Sine frequency control (`SGEN_CTRL[IOFREQ]`).
const SGEN_IOFREQ: u16 = 128;
/// MOTC_CLK divider: PLL0 / (0 + 1).
const AUX0_CLK_DIV0: u8 = 0;
/// FlexPWM prescaler: MOTC_CLK / 2^4.
const PWM_PRESCALER: u16 = 4;
/// FlexPWM period in counts.
const PWM_MODULO: u16 = 4096;

const RUN0_PLL0_IRC: ModeConfig = ModeConfig::new().xosc(true).pll0(true);
const _: () = assert!(RUN0_PLL0_IRC.bits() == 0x0013_0070);
const RUN0_PLL1: ModeConfig = ModeConfig::new().xosc(true).pll0(true).pll1(true).sysclk(SysClk::Pll1Phi);
const _: () = assert!(RUN0_PLL1.bits() == 0x0013_00F4);
/// PLL0 at 160 MHz: PREDIV 1, MFD 8, RFDPHI 2, RFDPHI1 5.
const PLL0_160MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 5, rfdphi: 2, prediv: 1, mfd: 8 };
const _: () = assert!(PLL0_160MHZ.bits() == 0x2802_1008);
/// PLL1 at 200 MHz: MFD 20, RFDPHI 2.
const PLL1_200MHZ: Pll1Dividers = Pll1Dividers { rfdphi: 2, mfd: 20 };
const _: () = assert!(PLL1_200MHZ.bits() == 0x0002_0014);

/// PD7 as SGEN output: output buffer on (`MSCR[55].R = 0x02000000`).
const SGEN_PAD: PadConfig = PadConfig::new().obe(true);
const _: () = assert!(SGEN_PAD.bits() == 0x0200_0000);
/// PA11/PA10 as FlexPWM_0 A[0]/B[0] (`MSCR[n].R = 0x02800002`).
const PWM_PAD: PadConfig = PadConfig::new().obe(true).smc(true).sss(2);
const _: () = assert!(PWM_PAD.bits() == 0x0280_0002);

/// `CTRL1`: full cycle reload, prescaler 2^PWM_PRESCALER.
const PWM_CTRL1: u16 = 0x0400 | PWM_PRESCALER << 4;
/// `CTRL2`: independent A and B outputs.
const PWM_CTRL2: u16 = 0x2000;
/// `OUTEN`: A and B outputs of submodule 0.
const PWM_OUTEN: u16 = 0x110;

/// `SysClk_Init()`.
fn sys_clk_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    cgm.select_pll0_input(Source::XOSC);
    cgm.select_pll1_input(Source::XOSC);
    pll.set_pll0(PLL0_160MHZ);
    me.configure(Mode::Run0, RUN0_PLL0_IRC);
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    pll.set_pll1(PLL1_200MHZ);
    // SGEN and FlexPWM_0 follow RUN_PC[1], which runs in all modes.
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Sgen0, 1);
    me.set_run_config(Peripheral::FlexPwm0, 1);
    me.configure(Mode::Run0, RUN0_PLL1);
    cgm.regs().sc_dc0().write(|w| w.set(Divider::enabled(3).bits()));
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    // Peripheral clocks: auxiliary clock 0 from PLL0; MOTC_CLK and SGEN_CLK.
    cgm.regs().ac0_sc().write(|w| w.set(Source::PLL0_PHI.bits()));
    cgm.regs().ac0_dc0().write(|w| w.set(Divider::enabled(AUX0_CLK_DIV0).bits()));
    cgm.regs().ac0_dc1().write(|w| w.set(Divider::enabled(AUX0_CLK_DIV1).bits()));
}
const _: () = assert!(Divider::enabled(AUX0_CLK_DIV1).bits() == 0x8000_0000 | (AUX0_CLK_DIV1 as u32) << 16);

/// `FlexPWM_Init()`: submodule 0, A0 high from 1 to 4096/3, B0 high from
/// 4096/2 to 4096, then load the buffered values (`MCTRL.B.LDOK = 1`).
fn flexpwm_init(pwm: &pac::flex_pwm_0::RegisterBlock) {
    let sub = pwm.sub(0);
    pwm.outen().write(|w| w.set(PWM_OUTEN));
    sub.ctrl1().write(|w| w.set(PWM_CTRL1));
    sub.ctrl2().write(|w| w.set(PWM_CTRL2));
    sub.dtcnt0().write(|w| w.set(0x0000)); // no dead time
    sub.dtcnt1().write(|w| w.set(0x0000));
    sub.init().write(|w| w.set(0x1));
    sub.val1().write(|w| w.set(PWM_MODULO)); // modulo
    sub.val2().write(|w| w.set(0x1)); // A0 rising edge
    sub.val3().write(|w| w.set(PWM_MODULO / 3)); // A0 falling edge
    sub.val4().write(|w| w.set(PWM_MODULO / 2)); // B0 rising edge
    sub.val5().write(|w| w.set(PWM_MODULO)); // B0 falling edge
    sub.dismap().write(|w| w.set(0x0000)); // no fault disables the outputs
    pwm.mctrl().modify(|_, w| w.ldok().set(0x1));
}

/// `SGEN_Init()`: maximum amplitude, frequency IOFREQ, sine wave.
fn sgen_init(sgen: &pac::sgen_0::RegisterBlock) {
    sgen.ctrl().modify(|_, w| w.ldos().clear_bit());
    sgen.ctrl().modify(|_, w| w.ioampl().set(0xF));
    sgen.ctrl().modify(|_, w| w.iofreq().set(SGEN_IOFREQ));
    sgen.ctrl().modify(|_, w| w.pds().clear_bit());
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut i: u16 = 1;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_clk_init(&mut me, &mut cgm, &mut pll);

    // SUIL2_Init(): PD7 SGEN output, PA11 PWM A[0], PA10 PWM B[0].
    let pins = dp.siul2.split().pins;
    let _sgen_out = pins.pd7.configure(SGEN_PAD);
    let _pwm_a0 = pins.pa11.configure(PWM_PAD);
    let _pwm_b0 = pins.pa10.configure(PWM_PAD);

    let pwm = dp.flex_pwm_0;
    let sgen = dp.sgen_0;
    flexpwm_init(&pwm);
    sgen_init(&sgen);

    // Load the SGEN settings and start the submodule 0 PWM generator.
    sgen.ctrl().modify(|_, w| w.ldos().set_bit());
    pwm.mctrl().modify(|_, w| w.run().set(0x1));

    loop {
        delay(10_000);
        if i < PWM_MODULO {
            pwm.sub(0).val3().write(|w| w.set(i));
        } else if i < 2 * PWM_MODULO {
            pwm.sub(0).val3().write(|w| w.set(2 * PWM_MODULO - i));
        } else {
            i = 1;
        }
        i += 1;
        pwm.mctrl().modify(|_, w| w.ldok().set(0x1));
    }
}
