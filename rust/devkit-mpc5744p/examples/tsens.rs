//! TSENS: the two on-chip temperature sensors, read through ADC_0 and ADC_1.
//!
//! Rust version of `Examples/MPC5744P/TSENS_MPC5744P` (`main.c`, `uart.c`).
//! The program runs RUN0 on PLL1 (200 MHz) with the ADC clock at 80 MHz,
//! reads the TSENS calibration constants K1..K4 of both sensors from the test
//! flash (UTEST, 0x004000C0) and prints them and the conversion formula on
//! the USB COM port (19200 8N1). Then, after every key press, ADC_0 and ADC_1
//! convert the band gap (channel 10) and their sensor (channel 15), the
//! temperatures are computed, and they are printed if the 1 s PIT channel 0
//! has expired since the last print. CLKOUT0 (PB6) outputs PLL0 / 10.
//!
//! The arithmetic is the C example's, including its mix of `int`, `float`
//! and `double`: the numerators are computed as `i32`, `* 2^-10` and
//! `- 273.15` in `f64`, the rest in `f32`. Its TSENS1 temperature also uses
//! TSENS0's code, as the C does. The ASCII buffers keep their contents from
//! one measurement to the next and `itoa` writes no terminating NUL, so a
//! shorter number leaves digits of a longer one behind, as in C.

#![no_std]
#![no_main]

use devkit_mpc5744p::{ascii, entry, hal, pac};
use hal::adc::Adc;
use hal::clock::{Cgm, Divider, Pll, Pll0Dividers, Pll1Dividers, Source};
use hal::gpio::{PadConfig, Siul2Ext, Slew};
use hal::intc::Intc;
use hal::mode::{Mode, ModeConfig, ModeEntry, Modes, SysClk};
use hal::pit::Pit;
use hal::serial::{BaudDivisor, Serial};

/// Print on the terminal (`USE_TERMINAL`).
const USE_TERMINAL: bool = true;

/// Where the TSENS calibration constants are in the test flash: K1, K2, K3,
/// K4 of TSENS0, then of TSENS1, as 16-bit signed values.
const TEST_FLASH_TSENS: *const u16 = 0x0040_00C0 as *const u16;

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

/// PB6 as CLKOUT0 (`MSCR[22].R = 0x22800001`).
const CLKOUT_PAD: PadConfig = PadConfig::new().slew(Slew::HalfNoControl).obe(true).smc(true).sss(1);
const _: () = assert!(CLKOUT_PAD.bits() == 0x2280_0001);
/// PC11 GPIO output, full drive (`MSCR[43].R = 0x32000000`).
const LED_PAD: PadConfig = PadConfig::new().slew(Slew::FullNoControl).obe(true);
const _: () = assert!(LED_PAD.bits() == 0x3200_0000);

/// `SysClk_Init()`: RUN0 on PLL1 at 200 MHz, then MOTC_CLK = 160 MHz,
/// ADC_CLK = 80 MHz and CLKOUT0 = 16 MHz from PLL0.
fn sys_clk_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    cgm.select_pll0_input(Source::XOSC);
    cgm.select_pll1_input(Source::XOSC);
    pll.set_pll0(PLL0_160MHZ);
    me.configure(Mode::Run0, RUN0_PLL0_IRC);
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    pll.set_pll1(PLL1_200MHZ);
    me.set_run_pc(0, Modes::ALL_RUN);
    me.configure(Mode::Run0, RUN0_PLL1);
    cgm.regs().sc_dc0().write(|w| w.set(Divider::enabled(3).bits()));
    me.transition(Mode::Run0);
    me.wait_mode(Mode::Run0);
    let c = cgm.regs();
    c.ac0_sc().write(|w| w.set(Source::PLL0_PHI.bits()));
    c.ac0_dc0().write(|w| w.set(Divider::enabled(0).bits())); // MOTC_CLK /1
    c.ac0_dc2().write(|w| w.set(Divider::enabled(1).bits())); // ADC_CLK /2
    c.ac6_sc().write(|w| w.set(Source::PLL0_PHI.bits()));
    c.ac6_dc0().write(|w| w.set(Divider::enabled(9).bits())); // CLKOUT0 /10
}
const _: () = assert!(Divider::enabled(1).bits() == 0x8001_0000 && Divider::enabled(9).bits() == 0x8009_0000);

/// `ADC_Init()` for one ADC: overwrite results, longest conversion time,
/// channels 10 (band gap) and 15 (TSENS) in the normal chain.
fn adc_init(adc: &pac::adc_0::RegisterBlock) {
    adc.mcr().write(|w| w.set(0x8000_0000));
    adc.ctr1().write(|w| w.set(0x0000_0016));
    adc.ncmr0().write(|w| w.set(0x0000_8400));
}

/// One sensor's calibration constants.
#[derive(Clone, Copy)]
struct Constants {
    k1: i16,
    k2: i16,
    k3: i16,
    k4: i16,
}

/// The temperature of the C formula
/// `T = (K1*Vbg/2 + K2*TSENS*8) / ((K3*Vbg*4 + K4*TSENS) * 2^-10) / 4 - 273.15`.
fn temperature(k: Constants, vbg_code: u16, tsens_code: u16) -> f32 {
    let (vbg, ts) = (vbg_code as i32, tsens_code as i32);
    // temp1 = K1 * Vbg_code / 2 + K2 * TSENS_code * 8; (int, then float)
    let temp1 = ((k.k1 as i32).wrapping_mul(vbg) / 2).wrapping_add((k.k2 as i32).wrapping_mul(ts).wrapping_mul(8)) as f32;
    // temp2 = (K3 * Vbg_code * 4 + K4 * TSENS_code) * 0.0009765625; (double)
    let temp2 = ((k.k3 as i32).wrapping_mul(vbg).wrapping_mul(4).wrapping_add((k.k4 as i32).wrapping_mul(ts)) as f64
        * 0.0009765625) as f32;
    // T = temp1 / temp2 / 4 - 273.15; (float, then double for the subtraction)
    ((temp1 / temp2 / 4.0) as f64 - 273.15) as f32
}

/// Converts and returns the band gap and TSENS codes of one ADC: start the
/// normal chain and wait for channel 15's result.
fn convert<A: hal::adc::Instance>(adc: &mut Adc<A>) -> (u16, u16) {
    adc.start_normal();
    while !adc.conversion(15).is_valid() {}
    (adc.read(10), adc.read(15))
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // The C example's global ASCII buffers.
    let mut k_ascii = [[0u8; 100]; 8]; // K1_0, K1_1, K2_0, K2_1, ...
    let mut vbg0_code_ascii = [0u8; 100];
    let mut vbg1_code_ascii = [0u8; 100];
    let mut tsens0_code_ascii = [0u8; 100];
    let mut tsens1_code_ascii = [0u8; 100];
    let mut tsens0_t_ascii = [0u8; 100];
    let mut tsens1_t_ascii = [0u8; 100];

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_clk_init(&mut me, &mut cgm, &mut pll);

    // SUIL2_Init(): CLKOUT0 on PB6, LED on PC11.
    let pins = dp.siul2.split().pins;
    let _clkout = pins.pb6.configure(CLKOUT_PAD);
    let mut led = pins.pc11.configure(LED_PAD);

    // PIT_Init(): channel 0 expires every second (PIT clock 50 MHz).
    let mut pit = Pit::new(dp.pit_0);
    pit.enable();
    pit.set_load(0, 50_000_000 - 1);
    pit.start(0);

    // ADC_Init()
    adc_init(&dp.adc_0);
    adc_init(&dp.adc_1);
    let mut adc0 = Adc::new(dp.adc_0);
    let mut adc1 = Adc::new(dp.adc_1);

    // LINFlexD_1_Init(): divider for a 100 MHz clock.
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(100_000_000, 19200));

    let intro2: &[u8] = b"\n\rPress any key to continue...\r\n";
    if USE_TERMINAL {
        serial.write_bytes(b"\n\r");
        serial.write_bytes(b"\n\rTSENS0/TSENS1 temperature measurement.\n\r");
        serial.write_bytes(intro2);
        let _ = serial.read_byte();
        serial.write_bytes(b"\n\r");
    }

    // Read the calibration constants from the test flash.
    // SAFETY: UTEST is readable flash; the eight half words are in it.
    let k: [i16; 8] = core::array::from_fn(|i| unsafe { TEST_FLASH_TSENS.add(i).read_volatile() } as i16);
    let tsens0 = Constants { k1: k[0], k2: k[1], k3: k[2], k4: k[3] };
    let tsens1 = Constants { k1: k[4], k2: k[5], k3: k[6], k4: k[7] };

    // To ASCII for printing, as signed 16-bit numbers, in the C order.
    for (j, value) in [tsens0.k1, tsens1.k1, tsens0.k2, tsens1.k2, tsens0.k3, tsens1.k3, tsens0.k4, tsens1.k4]
        .into_iter()
        .enumerate()
    {
        ascii::itoa(value as i32 as u32, &mut k_ascii[j], true);
    }

    if USE_TERMINAL {
        serial.write_bytes(b"Calibration constants read from Test Flash\n\r");
        serial.write_bytes(b"\n\r");
        serial.write_bytes(b"TSENS0 \t\t\t\t TSENS1\n\r");
        serial.write_bytes(b"\n\r");
        for (n, pair) in k_ascii.chunks(2).enumerate() {
            let name = [b'K', b'1' + n as u8];
            serial.write_bytes(&name);
            serial.write_bytes(b" = ");
            serial.write_cstr(&pair[0]);
            serial.write_bytes(b"\t\t\t ");
            serial.write_bytes(&name);
            serial.write_bytes(b" = ");
            serial.write_cstr(&pair[1]);
            serial.write_bytes(b" \n\r");
        }
        serial.write_bytes(b"\n\r");
        serial.write_bytes(b"\tK1 * Vbg_code * 2^-1 + K2 * TSENS_code * 2^3\n\r");
        serial.write_bytes(b"T = ---------------------------------------------- / 4 - 273.15 [degC]\n\r");
        serial.write_bytes(b"    [K3 * Vbg_code * 2^2 + K4 * TSENS_code] * 2^-10\n\r");
        serial.write_bytes(b"\n\r");
    }

    loop {
        // TSENS0 temperature
        let (vbg0_code, tsens0_code) = convert(&mut adc0);
        ascii::itoa(vbg0_code as u32, &mut vbg0_code_ascii, false);
        ascii::itoa(tsens0_code as u32, &mut tsens0_code_ascii, false);
        let tsens0_t = temperature(tsens0, vbg0_code, tsens0_code);
        ascii::ftoa(tsens0_t, &mut tsens0_t_ascii, 2);

        // TSENS1 temperature (with TSENS0's code, as the C example)
        let (vbg1_code, tsens1_code) = convert(&mut adc1);
        ascii::itoa(vbg1_code as u32, &mut vbg1_code_ascii, false);
        ascii::itoa(tsens1_code as u32, &mut tsens1_code_ascii, false);
        let tsens1_t = temperature(tsens1, vbg1_code, tsens0_code);
        ascii::ftoa(tsens1_t, &mut tsens1_t_ascii, 2);

        if USE_TERMINAL && pit.has_expired(0) {
            serial.write_bytes(b"Vbg0_code   = ");
            serial.write_cstr(&vbg0_code_ascii);
            serial.write_bytes(b" \t\t Vbg1_code   = ");
            serial.write_cstr(&vbg1_code_ascii);
            serial.write_bytes(b"\n\r");
            serial.write_bytes(b"TSENS0_code = ");
            serial.write_cstr(&tsens0_code_ascii);
            serial.write_bytes(b" \t\t TSENS1_code = ");
            serial.write_cstr(&tsens1_code_ascii);
            serial.write_bytes(b"\n\r");
            serial.write_bytes(b"\n\r");
            serial.write_bytes(b"TSENS0 temp = ");
            serial.write_cstr(&tsens0_t_ascii);
            serial.write_bytes(b" degC \t TSENS1 temp = ");
            serial.write_cstr(&tsens1_t_ascii);
            serial.write_bytes(b" degC\r");
            serial.write_bytes(b"\n");
            pit.clear_flag_rmw(0);
        }

        led.toggle_output();
        serial.write_bytes(intro2);
        let _ = serial.read_byte();
    }
}
