//! LINFlexD_LIN_Slave: LINFlexD_0 as LIN slave receives ID 0x35 and answers
//! ID 0x15 with "World".
//!
//! Rust version of `examples/communication/LINFlexD_LIN_Slave_MPC5744P`
//! (`main.c`, `linflexd_lin.c`, `uart.c`, `mode_entry.c`). LINFlexD_0
//! (PB2/PB3, the LIN transceiver) runs as LIN slave at about 10.4 kBd from
//! an 80 MHz LIN clock, with no identifier filters (bypass filter set);
//! LINFlexD_1 is the USB COM port (19200 8N1). For every header received:
//!
//! - ID 0x35: receive 8 bytes, print them
//! - ID 0x15: send "World   " and report it
//!
//! Its partner is the LINFlexD_LIN_Master example on another board. LIN in
//! this example is register-level, as in C, so it drives the LINFlexD
//! registers through the PAC.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{BaudDivisor, Instance, Serial};
use pac::linflex_d_0::RegisterBlock as Linflexd;

/// `LINCR1`: 13-bit break (MBL 3), slave mode, initialisation mode.
const LINCR1_SLAVE_INIT: u32 = 0x0000_0301;
/// `LINCR1`: slave in normal mode with the bypass filter (BF) set, which a
/// slave without active identifier filters needs to answer headers.
const LINCR1_SLAVE_BF: u32 = 0x0000_0380;

/// `Message1`.
const MESSAGE1: &[u8] = b"\n\rLIN slave has transferred 'World' to master and received a word from master.\n\r";
/// `Message2`.
const MESSAGE2: &[u8] = b"\n\rThe slave receive buffer is now ";
/// `newline`.
const NEWLINE: &[u8] = b".\n\r";

/// `initLINFlexD_0()` without the pads: LIN slave at 80 MHz / (16 * 480).
fn init_linflexd_0(lin: &Linflexd) {
    lin.lincr1().modify(|_, w| w.init().set_bit()); // initialisation mode
    lin.lincr1().write(|w| w.set(LINCR1_SLAVE_INIT));
    lin.linibrr().modify(|_, w| w.ibr().set(480)); // 80 MHz / (16 * 10417 Bd)
    lin.linfbrr().modify(|_, w| w.fbr().set(0));
    lin.lincr1().write(|w| w.set(LINCR1_SLAVE_BF));
}

/// `receiveLINframe_0()` of the slave: wait for a header, then receive the
/// data of ID 0x35 or answer ID 0x15. Other identifiers are left pending,
/// and the next call sees the same header again, as in C.
fn receive_lin_frame_0<L: Instance>(lin: &Linflexd, rx_buffer: &mut [u8; 8], serial: &mut Serial<L>) {
    // Wait for a header.
    while !lin.linsr().read().hrf().bit() {}
    let id = lin.bidr().read().id().bits();
    if id == 0x35 {
        lin.linsr().modify(|r, w| w.set(r.bits() | 0x0000_0001)); // clear HRF (W1C)
        // Receive 8 bytes (DFL = 8 - 1) with enhanced checksum.
        lin.bidr().modify(|_, w| w.dfl().set(7));
        lin.bidr().modify(|_, w| w.ccs().clear_bit());
        lin.bidr().modify(|_, w| w.dir().clear_bit());
        while !lin.linsr().read().drf().bit() {}
        for i in 0..4 {
            rx_buffer[i] = (lin.bdrl().read().bits() >> (i * 8)) as u8;
        }
        for i in 4..8 {
            rx_buffer[i] = (lin.bdrm().read().bits() >> ((i - 4) * 8)) as u8;
        }
        lin.linsr().write(|w| w.set(0x0000_0204)); // clear DRF, release the buffer
        serial.write_bytes(MESSAGE2);
        serial.write_bytes(rx_buffer);
        serial.write_bytes(NEWLINE);
    } else if id == 0x15 {
        // Fill the buffer with "World   ".
        lin.bdrl().modify(|_, w| w.data0().set(b'W'));
        lin.bdrl().modify(|_, w| w.data1().set(b'o'));
        lin.bdrl().modify(|_, w| w.data2().set(b'r'));
        lin.bdrl().modify(|_, w| w.data3().set(b'l'));
        lin.bdrm().modify(|_, w| w.data4().set(b'd'));
        lin.bdrm().modify(|_, w| w.data5().set(b' '));
        lin.bdrm().modify(|_, w| w.data6().set(b' '));
        lin.bdrm().modify(|_, w| w.data7().set(b' '));
        // DIR and DTRQ cannot be set while a reception is in progress.
        while lin.linsr().read().rxbusy().bit() {}
        lin.bidr().modify(|_, w| w.ccs().clear_bit()); // enhanced checksum
        lin.bidr().modify(|_, w| w.dir().set_bit()); // send to the master
        lin.bidr().modify(|_, w| w.dfl().set(7)); // 8 bytes
        lin.lincr2().modify(|r, w| w.set(r.bits() | 0x0000_0400)); // DTRQ: transmit
        // Clear HRF last: DTRQ must be set while HRF is 1.
        lin.linsr().modify(|r, w| w.set(r.bits() | 0x0000_0001));
        while !lin.linsr().read().dtf().bit() {}
        lin.linsr().modify(|r, w| w.set(r.bits() | 0x0000_0002)); // clear DTF
        serial.write_bytes(MESSAGE1);
    }
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    // `RxBuffer` of linflexd_lin.c.
    let mut rx_buffer = [0u8; 8];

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

    // initLINFlexD_0(): LIN slave, then its pads: PB2 LIN0_TXD, PB3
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

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P LIN Slave code example!\n\r");
    // Print the initial buffer contents in ASCII ('A' does not follow '9').
    for b in rx_buffer.iter_mut() {
        *b = if *b > 9 { *b + b'0' + 7 } else { *b + b'0' };
    }
    serial.write_bytes(b"\n\rNo transfer has been made. The LIN slave receive buffer is 0x");
    serial.write_bytes(&rx_buffer);
    serial.write_bytes(NEWLINE);

    loop {
        receive_lin_frame_0(lin, &mut rx_buffer, &mut serial);
    }
}
