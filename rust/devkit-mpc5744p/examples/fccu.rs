//! FCCU: a software-faked fault takes the fault collection unit to ALARM,
//! then FAULT, and the program into SAFE mode; SW2 clears it.
//!
//! Rust version of `Examples/MPC5744P/FCCU_MPC5744P` (`main.c`). The system
//! runs RUN0 on PLL0 at 160 MHz. Non-critical fault NCF[7] is enabled as a
//! software recoverable fault with an ALARM timeout and the ALARM interrupt.
//!
//! - SW1 (PF12, SIUL2 REQ30) fakes NCF[7] (`NCFF = 7`): the FCCU enters
//!   ALARM and its interrupt turns the red LED (PC11) on; when the timeout
//!   expires it enters FAULT, the handler saves the current mode and moves
//!   the MCU to SAFE, where the LED blinks.
//! - SW2 (PF13, SIUL2 REQ31) clears the faults (retrying while NCF[7] stays
//!   set); if the FCCU is back in NORMAL and the MCU is in SAFE, it returns
//!   through DRUN to the saved mode, and the LED goes off.
//!
//! The main loop keeps writing the LED off, as the C example does. The two
//! handlers share the FCCU, MC_ME and the LED through a critical-section
//! mutex. SIUL2 flags are cleared with the C example's read-modify-write of
//! `DISR0`, which clears every pending flag.

#![no_std]
#![no_main]

use core::cell::RefCell;

use critical_section::Mutex;
use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Divider, Pll0Dividers, Source};
use hal::gpio::{Output, Siul2Ext, PC11};
use hal::intc::{psr_core0, Intc};
use hal::mode::{Mode, ModeConfig, ModeEntry};
use pac::{interrupt, Interrupt};

/// `COUNTERMAX`: Alarm_ISR() runs this often between LED toggles in SAFE.
const COUNTERMAX: u32 = 50_000;

/// Key for clearing non-critical fault status (`NCFK`).
const FCCU_NCFK_KEY: u32 = 0xAB34_98FE;
/// Operation key of OP1, NORMAL to CONFIG (`CTRLK`).
const KEY_OP1: u32 = 0x9137_56AF;
/// Operation key of OP2, CONFIG to NORMAL (`CTRLK`).
const KEY_OP2: u32 = 0x825A_132B;
/// `TRANS_LOCK` value that unlocks the configuration.
const TRANS_UNLOCK: u32 = 0xBC;
/// `CTRL[OPS]`: the operation was successful.
const OPS_SUCCESSFUL: u8 = 3;
/// OP3: update `STAT` with the FCCU state.
const OP3_READ_STAT: u8 = 3;
/// OP10: update the `NCF_S` registers.
const OP10_READ_NCF_S: u8 = 10;
/// NCF[7], the STCU2 fault the example fakes.
const NCF7: u32 = 0x0000_0080;

/// PLL0 at 160 MHz: 40 MHz * 8 / 2 (`PLL0DV.R = 0x00021008`).
const PLL0_160MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 0, rfdphi: 2, prediv: 1, mfd: 8 };
const _: () = assert!(PLL0_160MHZ.bits() == 0x0002_1008);
/// SAFE mode keeps the pads working (`SAFE_MC.R = 0x00130010`).
const SAFE: ModeConfig = ModeConfig::new();
const _: () = assert!(SAFE.bits() == 0x0013_0010);
const _: () = assert!(Source::XOSC.bits() == 0x0100_0000 && Divider::enabled(3).bits() == 0x8003_0000);
const _: () = assert!(psr_core0(11) == 0x800B && psr_core0(13) == 0x800D);

struct Shared {
    fccu: pac::Fccu,
    me: ModeEntry,
    led: PC11<Output>,
    /// `mode_old`: the mode to return to when the fault is cleared.
    mode_old: u32,
    /// `Alarm_ISR()`'s static counter.
    counter: u32,
}

static SHARED: Mutex<RefCell<Option<Shared>>> = Mutex::new(RefCell::new(None));

/// Waits until the current FCCU operation has succeeded.
fn wait_op(fccu: &pac::fccu::RegisterBlock) {
    while fccu.ctrl().read().ops().bits() != OPS_SUCCESSFUL {}
}

/// Clears the faults of `NCF_S[i]`: key, write all ones, wait.
fn clear_ncf_s(fccu: &pac::fccu::RegisterBlock, i: usize) {
    fccu.ncfk().write(|w| w.set(FCCU_NCFK_KEY));
    fccu.ncf_s(i).write(|w| w.set(0xFFFF_FFFF));
    wait_op(fccu);
}

/// NORMAL to CONFIG: unlock, key, OP1, wait.
fn enter_config(fccu: &pac::fccu::RegisterBlock) {
    fccu.trans_lock().write(|w| w.set(TRANS_UNLOCK));
    fccu.ctrlk().write(|w| w.set(KEY_OP1));
    fccu.ctrl().write(|w| w.set(1));
    wait_op(fccu);
}

/// CONFIG to NORMAL: key, OP2, wait.
fn enter_normal(fccu: &pac::fccu::RegisterBlock) {
    fccu.ctrlk().write(|w| w.set(KEY_OP2));
    fccu.ctrl().write(|w| w.set(2));
    wait_op(fccu);
}

/// Runs operation `op` (`CTRL.B.OPR = op`, read-modify-write) and waits.
fn run_op(fccu: &pac::fccu::RegisterBlock, op: u8) {
    fccu.ctrl().modify(|_, w| w.opr().set(op));
    wait_op(fccu);
}

/// Requests `mode` (raw `MCTL[TARGET_MODE]`) and waits for the transition.
fn mode_transition(me: &ModeEntry, mode: u32) {
    me.regs().mctl().write(|w| w.set(mode << 28 | 0x5AF0));
    me.regs().mctl().write(|w| w.set(mode << 28 | 0xA50F));
    me.wait_transition();
}

/// `CLK_Init()`: DRUN, then RUN0, on PLL0 at 160 MHz; peripheral bridge / 4;
/// SAFE mode with the pads on.
fn clk_init(cgm: &pac::mc_cgm::RegisterBlock, plldig: &pac::plldig::RegisterBlock, me: &mut ModeEntry) {
    cgm.ac3_sc().write(|w| w.set(Source::XOSC.bits()));
    plldig.pll0dv().write(|w| w.set(PLL0_160MHZ.bits()));
    me.configure(Mode::Drun, clocks::DRUN_PLL0);
    me.transition(Mode::Drun);
    cgm.sc_dc0().write(|w| w.set(Divider::enabled(3).bits()));
    me.configure(Mode::Safe, SAFE);
    me.configure(Mode::Run0, clocks::DRUN_PLL0);
    me.transition(Mode::Run0);
}

/// `FCCU_Init()`: clear old faults; NCF[7] software recoverable, no reset
/// reaction, enabled, with ALARM timeout 0xFFFF IRC clocks and the ALARM
/// interrupt (each step in its own CONFIG session); then the interrupts.
fn fccu_init(fccu: &pac::fccu::RegisterBlock, siul2: &pac::siul2::RegisterBlock, intc: &mut Intc) {
    for i in 0..3 {
        clear_ncf_s(fccu, i);
    }
    enter_config(fccu);
    fccu.ncf_cfg(0).write(|w| w.set(NCF7));
    fccu.ncfs_cfg(0).write(|w| w.set(0));
    enter_normal(fccu);
    enter_config(fccu);
    fccu.ncf_e(0).write(|w| w.set(NCF7));
    enter_normal(fccu);
    enter_config(fccu);
    fccu.ncf_toe(0).write(|w| w.set(NCF7));
    enter_normal(fccu);
    enter_config(fccu);
    fccu.ncf_to().write(|w| w.set(0x0000_FFFF));
    enter_normal(fccu);
    enter_config(fccu);
    fccu.irq_alarm_en(0).write(|w| w.set(NCF7));
    enter_normal(fccu);

    // FCCU ALARM interrupt, priority 11.
    intc.set_psr(Interrupt::FCCU_ALRM, 0x800B);
    // SW1 (REQ30) and SW2 (REQ31): interrupts on rising edges.
    siul2.direr0().modify(|_, w| w.eire30().set_bit());
    siul2.dirsr0().modify(|_, w| w.dirsr30().clear_bit());
    siul2.ireer0().modify(|_, w| w.iree30().set_bit());
    siul2.direr0().modify(|_, w| w.eire31().set_bit());
    siul2.dirsr0().modify(|_, w| w.dirsr31().clear_bit());
    siul2.ireer0().modify(|_, w| w.iree31().set_bit());
    // SIUL2 external interrupts 24..31, priority 13.
    intc.set_psr(Interrupt::SIUL2_EIRQ3, 0x800D);
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: the handlers only use SHARED in a critical section.
    unsafe { intc.init() };

    let mut me = ModeEntry::new(dp.mc_me);
    clk_init(&dp.mc_cgm, &dp.plldig, &mut me);

    // SIUL_Init(): SW1 (PF12) to REQ30 (IMCR[203]), SW2 (PF13) to REQ31
    // (IMCR[204]), red LED output and off.
    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut imcr = siul2.imcr;
    let _sw1 = pins.pf12.into_input();
    imcr.select(203, 1);
    let _sw2 = pins.pf13.into_input();
    imcr.select(204, 1);
    let mut led = pins.pc11.into_output();
    led.set_high();

    critical_section::with(|cs| {
        fccu_init(&dp.fccu, siul2.eirq.regs(), &mut intc);
        SHARED.borrow(cs).replace(Some(Shared { fccu: dp.fccu, me, led, mode_old: 0, counter: 0 }));
    });

    loop {
        // Keep the red LED off while the main loop runs.
        critical_section::with(|cs| {
            if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
                s.led.set_high();
            }
        });
    }
}

fn siul2() -> &'static pac::siul2::RegisterBlock {
    // SAFETY: only DISR0 is used here, with the C example's accesses.
    unsafe { &*pac::Siul2::ptr() }
}

/// `SIUL_ISR()`, called again by itself while NCF[7] stays set.
fn siul_isr(s: &mut Shared) {
    let disr0 = siul2().disr0();
    if disr0.read().eif30().bit() {
        // SW1: clear the flag and fake NCF[7].
        disr0.modify(|_, w| w.eif30().set_bit());
        s.fccu.ncff().modify(|_, w| w.fncfc().set(7));
    } else if disr0.read().eif31().bit() {
        // SW2: clear the faults, reading NCF_S back after each.
        for i in 0..3 {
            clear_ncf_s(&s.fccu, i);
            run_op(&s.fccu, OP10_READ_NCF_S);
        }
        run_op(&s.fccu, OP10_READ_NCF_S);
        let mut tempval = s.fccu.ncf_s(0).read().bits() & NCF7;
        if tempval != 0 {
            siul_isr(s);
        }
        // Read the FCCU state; back from SAFE through DRUN if NORMAL.
        run_op(&s.fccu, OP3_READ_STAT);
        tempval = s.fccu.stat().read().bits();
        if tempval & 0x7 == 0 && s.me.current_mode_bits() == Mode::Safe as u8 {
            mode_transition(&s.me, Mode::Drun as u32);
            mode_transition(&s.me, s.mode_old);
        }
        s.led.set_high();
        disr0.modify(|_, w| w.eif31().set_bit());
    }
}

/// SW1 and SW2 (SIUL2 external interrupts 24..31).
#[interrupt]
fn SIUL2_EIRQ3() {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            siul_isr(s);
        }
    });
}

/// `Alarm_ISR()`: in FAULT, save the mode and go to SAFE; in SAFE blink the
/// red LED; otherwise (ALARM) turn it on.
#[interrupt]
fn FCCU_ALRM() {
    critical_section::with(|cs| {
        if let Some(s) = SHARED.borrow_ref_mut(cs).as_mut() {
            run_op(&s.fccu, OP3_READ_STAT);
            let tempval = s.fccu.stat().read().bits();
            if tempval & 0x7 == 3 && s.me.current_mode_bits() != Mode::Safe as u8 {
                s.mode_old = (s.me.regs().gs().read().bits() & 0xF000_0000) >> 28;
                mode_transition(&s.me, Mode::Safe as u32);
            }
            if s.me.current_mode_bits() == Mode::Safe as u8 {
                s.counter += 1;
                if s.counter > COUNTERMAX {
                    s.led.toggle();
                    s.counter = 0;
                }
            } else {
                s.led.set_low();
            }
        }
    });
}
