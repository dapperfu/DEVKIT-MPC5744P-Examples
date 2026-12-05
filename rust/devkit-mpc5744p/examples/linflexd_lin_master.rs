//! LINFlexD_LIN_Master: LINFlexD_0 as LIN master sends "Hello" to ID 0x35
//! and requests a frame from ID 0x15.
//!
//! Rust version of `examples/communication/LINFlexD_LIN_Master_MPC5744P`
//! (`main.c`, `linflexd_lin.c`, `uart.c`, `mode_entry.c`). LINFlexD_0
//! (PB2/PB3, the LIN transceiver) runs as LIN master at about 10.4 kBd from
//! an 80 MHz LIN clock; LINFlexD_1 is the USB COM port (19200 8N1). Each key
//! press alternately sends the frame "Hello   " to ID 0x35 and receives an
//! 8-byte response from ID 0x15 (the LINFlexD_LIN_Slave example answers
//! "World   "), which is printed.
//!
//! The C file's `SELFTEST` build (internal loop-back, the master also
//! receiving its own frame) is kept as [`SELFTEST`]. LIN in this example is
//! register-level, as in C, so it drives the LINFlexD registers through the
//! PAC.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{BaudDivisor, Serial};
use pac::linflex_d_0::RegisterBlock as Linflexd;

/// `SELFTEST` of `linflexd_lin.h`: loop-back mode, master receives its own
/// header and data.
const SELFTEST: bool = false;

/// A `BIDR` value: data field length `bytes`, transmit (`tx`) or receive,
/// enhanced checksum, identifier `id`. DFL 15:10, DIR 9, CCS 8, ID 5:0.
const fn bidr(id: u8, tx: bool, bytes: u8) -> u32 {
    ((bytes as u32 - 1) & 0x3F) << 10 | (tx as u32) << 9 | (id as u32 & 0x3F)
}
/// Header for ID 0x35, 8 bytes sent by the master.
const BIDR_TX_35: u32 = bidr(0x35, true, 8);
const _: () = assert!(BIDR_TX_35 == 0x0000_1E35);
/// Header for ID 0x15, 8 bytes received from a slave.
const BIDR_RX_15: u32 = bidr(0x15, false, 8);
const _: () = assert!(BIDR_RX_15 == 0x0000_1C15);

/// `LINCR1`: 13-bit break (MBL 3), master mode, initialisation mode.
const LINCR1_MASTER_INIT: u32 = 0x0000_0311;
/// `LINCR1`: as [`LINCR1_MASTER_INIT`] but normal mode.
const LINCR1_MASTER: u32 = 0x0000_0310;
/// `LINCR1`: master, loop-back (LBKM) and bypass filter (BF), init mode.
const LINCR1_SELFTEST_INIT: u32 = 0x0000_03B1;
/// `LINCR1`: master, loop-back and bypass filter, normal mode.
const LINCR1_SELFTEST: u32 = 0x0000_03B0;

/// `initLINFlexD_0()` without the pads: LIN master at 80 MHz / (16 * 480).
fn init_linflexd_0(lin: &Linflexd) {
    lin.lincr1().modify(|_, w| w.init().set_bit()); // initialisation mode
    lin.lincr1().write(|w| w.set(if SELFTEST { LINCR1_SELFTEST_INIT } else { LINCR1_MASTER_INIT }));
    lin.linibrr().modify(|_, w| w.ibr().set(480)); // 80 MHz / (16 * 10417 Bd)
    lin.linfbrr().modify(|_, w| w.fbr().set(0));
    lin.lincr1().write(|w| w.set(if SELFTEST { LINCR1_SELFTEST } else { LINCR1_MASTER }));
}

/// `transmitLINframe_0()`: "Hello   " to ID 0x35.
fn transmit_lin_frame_0(lin: &Linflexd) {
    lin.bdrm().write(|w| w.set(0x2020_206F)); // most significant bytes "   o"
    lin.bdrl().write(|w| w.set(0x6C6C_6548)); // least significant bytes "lleH"
    lin.bidr().write(|w| w.set(BIDR_TX_35));
    lin.lincr2().modify(|_, w| w.htrq().set_bit()); // request the header
    while !lin.linsr().read().dtf().bit() {} // data transmission complete
    lin.linsr().write(|w| w.set(0x0000_0002)); // clear DTF
}

/// Copies the 8 received data bytes, least significant byte of `BDRL`
/// first, re-reading the register for each byte as the C code does.
fn read_data(lin: &Linflexd, rx_buffer: &mut [u8; 8]) {
    for i in 0..4 {
        rx_buffer[i] = (lin.bdrl().read().bits() >> (i * 8)) as u8;
    }
    for i in 4..8 {
        rx_buffer[i] = (lin.bdrm().read().bits() >> ((i - 4) * 8)) as u8;
    }
}

/// `receiveLINframe_0()`: request the frame of ID 0x15 and read its data.
/// The program waits here if no slave answers.
fn receive_lin_frame_0(lin: &Linflexd, rx_buffer: &mut [u8; 8]) {
    if !SELFTEST {
        lin.bidr().write(|w| w.set(BIDR_RX_15));
        lin.lincr2().modify(|_, w| w.htrq().set_bit());
        while !lin.linsr().read().drf().bit() {} // data reception complete
        read_data(lin, rx_buffer);
        lin.linsr().write(|w| w.set(0x0000_0204)); // clear DRF and RMB
    } else {
        // Loop-back: the master receives its own header and data.
        while !lin.linsr().read().hrf().bit() {}
        lin.linsr().modify(|r, w| w.set(r.bits() | 0x0000_0001)); // clear HRF (W1C)
        while !lin.linsr().read().drf().bit() {}
        read_data(lin, rx_buffer);
        lin.linsr().write(|w| w.set(0x0000_0204)); // clear DRF, release the buffer
    }
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    // `RxBuffer` of linflexd_lin.c.
    let mut rx_buffer = [0u8; 8];
    let newline: &[u8] = b".\n\r";
    let continue_message: &[u8] = b"\n\rPress any key to continue...\n\r";

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // peri_clock_gating(): LINFlexD_0 and LINFlexD_1 follow RUN_PC[1].
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::LinflexD0, 1);
    me.set_run_config(Peripheral::LinflexD1, 1);

    // system160mhz()
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    // initLINFlexD_0(): LIN master, then its pads: PB2 LIN0_TXD, PB3
    // LIN0_RXD (IMCR[165]).
    let lin = &dp.linflex_d_0;
    init_linflexd_0(lin);
    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut imcr = siul2.imcr;
    let _tx = pins.pb2.into_alternate::<1>();
    let _rx = pins.pb3.into_input();
    imcr.select(165, 1);

    // LINFlexD_1_Init(): 19200 Bd from 80 MHz.
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(80_000_000, 19200));

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P LIN Master code example!\n\r");
    // Print the initial buffer contents in ASCII ('A' does not follow '9').
    for b in rx_buffer.iter_mut() {
        *b = if *b > 9 { *b + b'0' + 7 } else { *b + b'0' };
    }
    serial.write_bytes(b"\n\rThe LIN Master receive buffer is 0x");
    serial.write_bytes(&rx_buffer);
    serial.write_bytes(newline);
    serial.write_bytes(continue_message);
    let _ = serial.read_byte();

    loop {
        transmit_lin_frame_0(lin);
        serial.write_bytes(b"\n\rMaster has transferred 'Hello' to the slave.\n\r");
        serial.write_bytes(continue_message);
        let _ = serial.read_byte();
        receive_lin_frame_0(lin, &mut rx_buffer);
        serial.write_bytes(
            b"\n\rMaster has requested the slave to send a word back. The LIN master has received ",
        );
        serial.write_bytes(&rx_buffer);
        serial.write_bytes(newline);
        serial.write_bytes(continue_message);
        let _ = serial.read_byte();
    }
}
