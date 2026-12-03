//! eTimer_Freq_Measurement: measures period, frequency, pulse widths and
//! duty cycle of a signal on PA1.
//!
//! Rust version of `Examples/MPC5744P/eTimer_Freq_Measurement_MPC5744P`
//! (`main.c`, `uart.c`). eTimer_0 channel 0 counts MC_CLK (100 MHz) and
//! cascades into channel 1, making a 32-bit timer; both capture on the
//! rising (CAPT1) and falling (CAPT2) edges of the input on PA1 (J5_3), two
//! of each. The results are printed on the USB COM port (19200 8N1) when the
//! 1 s PIT channel 0 has expired, and the program waits for a key after
//! every measurement. CLKOUT0 (PB6) outputs PLL1 / 81 (about 2 MHz), a test
//! signal that can be wired to PA1.

#![no_std]
#![no_main]

use devkit_mpc5744p::{ascii, entry, hal, pac};
use hal::clock::{Cgm, Divider, Pll, Pll0Dividers, Pll1Dividers, Source};
use hal::etimer::{prisrc, Ccctrl, CountMode, Ctrl1, Etimer, STS_ICF2};
use hal::gpio::{PadConfig, Siul2Ext, Slew};
use hal::intc::Intc;
use hal::mode::{Mode, ModeConfig, ModeEntry, Modes, Peripheral, SysClk};
use hal::pit::Pit;
use hal::serial::{BaudDivisor, Serial};

/// Print the results on the terminal (`USE_TERMINAL`).
const USE_TERMINAL: bool = true;

const RUN0_PLL0_IRC: ModeConfig = ModeConfig::new().xosc(true).pll0(true);
const _: () = assert!(RUN0_PLL0_IRC.bits() == 0x0013_0070);
/// RUN0 with PLL1 on and PLL0 as system clock (`RUN0_MC = 0x001300F2`).
const RUN0_PLL0: ModeConfig = ModeConfig::new().xosc(true).pll0(true).pll1(true).sysclk(SysClk::Pll0Phi);
const _: () = assert!(RUN0_PLL0.bits() == 0x0013_00F2);
/// PLL0 at 200 MHz: PREDIV 1, MFD 10, RFDPHI 2, RFDPHI1 6.
const PLL0_200MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 6, rfdphi: 2, prediv: 1, mfd: 10 };
const _: () = assert!(PLL0_200MHZ.bits() == 0x3002_100A);
/// PLL1 at 160 MHz: MFD 16, RFDPHI 2.
const PLL1_160MHZ: Pll1Dividers = Pll1Dividers { rfdphi: 2, mfd: 16 };
const _: () = assert!(PLL1_160MHZ.bits() == 0x0002_0010);

/// PB6 as CLKOUT0, half drive without slew control, safe mode kept
/// (`MSCR[22].R = 0x22800001`).
const CLKOUT_PAD: PadConfig = PadConfig::new().slew(Slew::HalfNoControl).obe(true).smc(true).sss(1);
const _: () = assert!(CLKOUT_PAD.bits() == 0x2280_0001);
/// PC11 GPIO output, full drive (`MSCR[43].R = 0x32000000`).
const LED_PAD: PadConfig = PadConfig::new().slew(Slew::FullNoControl).obe(true);
const _: () = assert!(LED_PAD.bits() == 0x3200_0000);

/// Channel 0: rising edges of MC_CLK / 1, secondary input 1, roll over
/// (`CTRL1 = 0x3801`).
const CTRL1_CH0: Ctrl1 = Ctrl1::new(CountMode::RisingEdges, prisrc::MC_CLK_DIV1).secsrc(1);
const _: () = assert!(CTRL1_CH0.bits() == 0x3801);
/// Channel 1: cascaded on channel 0, secondary input 1 (`CTRL1 = 0xF001`).
const CTRL1_CH1: Ctrl1 = Ctrl1::new(CountMode::Cascaded, prisrc::COUNTER0_OUTPUT).secsrc(1);
const _: () = assert!(CTRL1_CH1.bits() == 0xF001);
/// Compare on COMP1 up, CAPT2 on falling and CAPT1 on rising edges, flags
/// at two entries (`CCCTRL = 0x0264`).
const CCCTRL: Ccctrl = Ccctrl::new().cmpmode(2).cpt2mode(1).cpt1mode(2).cfwm(1);
const _: () = assert!(CCCTRL.bits() == 0x0264);

/// `SysClk_Init()`.
fn sys_clk_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    cgm.select_pll0_input(Source::XOSC);
    cgm.select_pll1_input(Source::XOSC);
    pll.set_pll0(PLL0_200MHZ);
    me.configure(Mode::Run0, RUN0_PLL0_IRC);
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    pll.set_pll1(PLL1_160MHZ);
    // PIT_0, DMAMUX_0, eTimer_0 and LINFlexD_1 follow RUN_PC[1].
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Pit0, 1);
    me.set_run_config(Peripheral::Dmamux0, 1);
    me.set_run_config(Peripheral::Etimer0, 1);
    me.set_run_config(Peripheral::LinflexD1, 1);
    me.configure(Mode::Run0, RUN0_PLL0);
    cgm.regs().sc_dc0().write(|w| w.set(Divider::enabled(3).bits()));
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    // CLKOUT0 = PLL1 / 81; MOTC_CLK = PLL0 / 2 = 100 MHz.
    cgm.regs().ac6_sc().write(|w| w.set(Source::PLL1_PHI.bits()));
    cgm.regs().ac6_dc0().write(|w| w.set(Divider::enabled(80).bits()));
    cgm.regs().ac0_sc().write(|w| w.set(Source::PLL0_PHI.bits()));
    cgm.regs().ac0_dc0().write(|w| w.set(Divider::enabled(1).bits()));
}
const _: () = assert!(Divider::enabled(80).bits() == 0x8050_0000);

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_clk_init(&mut me, &mut cgm, &mut pll);

    // SUIL2_Init(): CLKOUT0 on PB6, LED on PC11, eTimer_0 channel 1 input
    // from PA1 (IMCR[60]).
    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut imcr = siul2.imcr;
    let _clkout = pins.pb6.configure(CLKOUT_PAD);
    let mut led = pins.pc11.configure(LED_PAD);
    let _input = pins.pa1.into_input();
    imcr.select(60, 2);

    // PIT_Init(): channel 0 expires every second (PIT clock 50 MHz).
    let mut pit = Pit::new(dp.pit_0);
    pit.enable();
    pit.set_load(0, 50_000_000 - 1);
    pit.start(0);

    // eTimer_Init()
    let mut etimer = Etimer::new(dp.etimer_0);
    etimer.set_enabled_channels(0);
    etimer.set_ctrl1(0, CTRL1_CH0);
    etimer.set_comp1(0, 0xFFFF);
    etimer.set_ccctrl(0, CCCTRL);
    etimer.set_ctrl3(0, 1);
    etimer.set_ctrl1(1, CTRL1_CH1);
    etimer.set_comp1(1, 0xFFFF);
    etimer.set_ccctrl(1, CCCTRL);
    etimer.set_ctrl3(1, 1);
    etimer.set_enabled_channels(0x0003);

    // LINFlexD_1_Init(): divider for a 100 MHz clock.
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(100_000_000, 19200));

    let intro4: &[u8] = b"press any key to continue...\r\n";
    let intro5: &[u8] = b"\x0c";
    if USE_TERMINAL {
        serial.write_bytes(b"\x0c");
        serial.write_bytes(b"eTimer - wide frequency measurement\n\r");
        serial.write_bytes(b"Connect periodic pulse signal to the eTimer0 channel1 input\n\r");
        serial.write_bytes(b"J5_3 on the XDEVKIT-MPC5744P EVB\n\r");
        serial.write_bytes(intro4);
        let _ = serial.read_byte();
        serial.write_bytes(intro5);
    }

    // Start the input capture.
    etimer.arm(0);
    etimer.arm(1);

    loop {
        // Wait for the capture 2 flag of channel 1, then of channel 0.
        while etimer.status(1) & STS_ICF2 == 0 {}
        while etimer.status(0) & STS_ICF2 == 0 {}
        // CAPTn are 2-deep FIFOs: first rising, first falling, second
        // rising, second falling edge.
        let capture_ch0 = [etimer.capt1(0), etimer.capt2(0), etimer.capt1(0), etimer.capt2(0)].map(u32::from);
        let capture_ch1 = [etimer.capt1(1), etimer.capt2(1), etimer.capt1(1), etimer.capt2(1)].map(u32::from);
        let edge = |i: usize| capture_ch1[i].wrapping_mul(65536).wrapping_add(capture_ch0[i]);
        let (edge1, edge2, edge3) = (edge(0), edge(1), edge(2));
        let _edge4 = edge(3);

        let mut counts = if edge3 > edge1 {
            edge3 - edge1
        } else {
            (0xFFFF_FFFFu32 - edge1).wrapping_add(1).wrapping_add(edge3)
        };
        let freq = 100_000_000.0f32 / counts as f32;
        let period = (counts as f32 / 100_000.0f32) * 1_000_000.0;
        counts = if edge2 > edge1 {
            edge2 - edge1
        } else {
            (0xFFFF_FFFFu32 - edge1).wrapping_add(1).wrapping_add(edge2)
        };
        let pulse_h = (counts as f32 / 100_000.0f32) * 1_000_000.0;
        let pulse_l = period - pulse_h;
        let duty = pulse_h / period * 100.0;

        if USE_TERMINAL && pit.has_expired(0) {
            let mut ascii_buf = [0u8; 100];
            ascii::ftoa_unsigned(period, &mut ascii_buf, 2);
            serial.write_bytes(b"Period = ");
            serial.write_cstr(&ascii_buf);
            serial.write_bytes(b" ns\n\r");
            ascii::ftoa_unsigned(freq, &mut ascii_buf, 4);
            serial.write_bytes(b"Freq = ");
            serial.write_cstr(&ascii_buf);
            serial.write_bytes(b"Hz\n\n\r");
            ascii::ftoa_unsigned(pulse_h, &mut ascii_buf, 2);
            serial.write_bytes(b"PulseH = ");
            serial.write_cstr(&ascii_buf);
            serial.write_bytes(b" ns\n\r");
            ascii::ftoa_unsigned(pulse_l, &mut ascii_buf, 2);
            serial.write_bytes(b"PulseL = ");
            serial.write_cstr(&ascii_buf);
            serial.write_bytes(b" ns\n\r");
            ascii::ftoa_unsigned(duty, &mut ascii_buf, 1);
            serial.write_bytes(b"Duty = ");
            serial.write_cstr(&ascii_buf);
            serial.write_bytes(b"%\n\r");
            serial.write_bytes(b"\n\r");
            serial.write_bytes(b"\x0c");
            pit.clear_flag_rmw(0);
        }

        // Clear the capture flags of channels 1 and 0.
        etimer.clear_status(1, 0x00C0);
        etimer.clear_status(0, 0x00C0);
        led.toggle_output();
        serial.write_bytes(intro4);
        let _ = serial.read_byte();
        serial.write_bytes(intro5);
    }
}
