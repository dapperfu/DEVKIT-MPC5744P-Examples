//! FlexCAN: sends "Hello" with ID 0x555 in loop-back and receives it.
//!
//! Rust version of `examples/communication/FlexCAN_MPC5744P` (`main.c`, `can.c`,
//! `uart.c`, `mode_entry.c`). With the board's default configuration
//! (`DEVKIT` and `LOOPBACK`), FlexCAN 2 transmits a 5-byte standard frame
//! from MB0 and receives it in MB4 through its internal loop back, at 500
//! kbit/s from the 40 MHz oscillator. The receive buffer is printed on the USB
//! COM port (19200 8N1) before and after the first transfer. Each received
//! frame starting with 'H' turns the red LED's output on, and the end of each
//! loop turns it off again, so the LED flickers while frames go round.
//!
//! The other configurations of the C example are kept: without `DEVKIT`,
//! FlexCAN 0 and LINFlexD_0 (motherboard) are used, and without `LOOPBACK`,
//! FlexCAN 1 receives what FlexCAN 0 sends over the bus.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::can::{self, BitTiming, Can};
use hal::clock::{Cgm, Pll};
use hal::gpio::{Siul2Ext, PC11};
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{self, strlen, BaudDivisor, Serial};

/// Built for the DEVKIT-MPC5744P: FlexCAN 2 and LINFlexD_1 (`DEVKIT`).
const DEVKIT: bool = true;
/// FlexCAN internal loop back (`LOOPBACK`).
const LOOPBACK: bool = true;
const _: () = assert!(
    !(DEVKIT && !LOOPBACK),
    "Loopback mode must be configured if using XDEVKIT-MPC5744P. Either change the constant or change hardware setup."
);

/// 500 kbit/s from the 40 MHz oscillator: 40 MHz / (4 + 1) = 8 MHz time
/// quanta, 16 per bit (PROPSEG 7, PSEG1 4, PSEG2 4), RJW 4, three samples
/// (`CTRL1 = 0x04DB0086`).
const TIMING: BitTiming = BitTiming { presdiv: 4, rjw: 3, pseg1: 3, pseg2: 3, smp: true, propseg: 6 };
const _: () = assert!(TIMING.bits() == 0x04DB_0086);
/// `MCR`: leave freeze mode with 64 message buffers.
const MCR_RUN_64MB: u32 = 0x0000_003F;
/// Global acceptance mask: every identifier bit must match.
const RXMGMASK: u32 = 0x1FFF_FFFF;
/// The transmitted string, with its NUL (`TxData[] = "Hello"`).
const TX_DATA: &[u8; 6] = b"Hello\0";

/// `initCAN_0()`/`initCAN_2()`: MB0 inactive transmit buffer; with loop back,
/// MB4 receives ID 0x555; then the pads and leave freeze mode.
fn init_can_tx<C: can::Instance, TX: can::TxPin<C>, RX: can::RxPin<C>>(c: C, tx: TX, rx: RX) -> Can<C> {
    let mut can = Can::new(c, TIMING);
    can.set_code(0, can::code::TX_INACTIVE);
    if LOOPBACK {
        can.enable_loopback();
        can.listen_std(4, 0x555);
        can.set_global_mask(RXMGMASK);
    }
    can::setup_pins(tx, rx);
    can.start(MCR_RUN_64MB);
    can
}

/// `initCAN_1()`: MB4 receives ID 0x555, pads PA14/PA15.
fn init_can_1(c: pac::Can1, tx: hal::gpio::PA14, rx: hal::gpio::PA15) -> Can<pac::Can1> {
    let mut can = Can::new(c, TIMING);
    can.listen_std(4, 0x555);
    can.set_global_mask(RXMGMASK);
    can::setup_pins(tx, rx);
    can.start(MCR_RUN_64MB);
    can
}

/// Prints the receive buffer as the C example does twice.
fn print_rx_data<L: serial::Instance>(serial: &mut Serial<L>, rx_data: &[u8; 8]) {
    if strlen(rx_data) == 0 {
        serial.write_bytes(b"RxDATA is empty.\n\r");
    } else {
        serial.write_bytes(b"RxData reads ");
        serial.write_bytes(rx_data);
        serial.write_bytes(b".");
        serial.write_bytes(b"\n\r");
    }
}

/// The program after the set-up: `can` transmits, `can1` (without loop back)
/// or `can` receives.
fn run<C: can::Instance, L: serial::Instance>(
    mut can: Can<C>,
    mut can1: Option<Can<pac::Can1>>,
    mut serial: Serial<L>,
    mut red: PC11,
) -> ! {
    // RxDATA, RxCODE, RxID, RxLENGTH, RxTIMESTAMP of can.c.
    let mut rx_data = [0u8; 8];
    let mut can_msg_count: u32 = 0;
    let mut transmit_done = false;

    serial.write_bytes(b"\n\rWelcome to the MPC5744P FlexCAN code example!\n\r");
    serial.write_bytes(b"\n\rBefore CAN transmission, ");
    print_rx_data(&mut serial, &rx_data);

    loop {
        // TransmitMsg(): one frame from MB0.
        can.transmit_std(0, 0x555, (TX_DATA.len() - 1) as u8, TX_DATA);
        // ReceiveMsg(): wait for MB4 of the receiving module.
        let frame = match can1.as_mut() {
            Some(c1) => c1.receive(4),
            None => can.receive(4),
        };
        let (_rx_code, _rx_id, _rx_timestamp) = (frame.code, frame.id, frame.timestamp);
        let n = (frame.dlc as usize).min(8);
        rx_data[..n].copy_from_slice(&frame.data[..n]);
        if rx_data[0] == b'H' {
            red.modify_mscr(|w| w.obe().set_bit()); // red LED output on
        }
        can_msg_count = core::hint::black_box(can_msg_count).wrapping_add(1);

        // Only print this once.
        if !transmit_done {
            serial.write_bytes(b"\n\rAfter CAN transmission, ");
            print_rx_data(&mut serial, &rx_data);
            serial.write_bytes(b"\n\rMPC5744P CAN transmission test done.\n\r");
            transmit_done = true;
        }
        red.modify_mscr(|w| w.obe().clear_bit()); // red LED output off
    }
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // peri_clock_gating()
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    if !DEVKIT {
        me.set_run_config(Peripheral::Can0, 1);
        me.set_run_config(Peripheral::LinflexD0, 1);
    } else {
        me.set_run_config(Peripheral::Can2, 1);
        me.set_run_config(Peripheral::LinflexD1, 1);
    }
    if !LOOPBACK {
        me.set_run_config(Peripheral::Can1, 1);
    }

    // system160mhz()
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    let pins = dp.siul2.split().pins;
    let baud = BaudDivisor::new(80_000_000, 19200);
    let can1 = if !LOOPBACK { Some(init_can_1(dp.can_1, pins.pa14, pins.pa15)) } else { None };
    if !DEVKIT {
        let can = init_can_tx(dp.can_0, pins.pb0, pins.pb1);
        let serial = Serial::new(dp.linflex_d_0, pins.pb2, pins.pb3, baud);
        run(can, can1, serial, pins.pc11)
    } else {
        let can = init_can_tx(dp.can_2, pins.pf14, pins.pf15);
        let serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, baud);
        run(can, can1, serial, pins.pc11)
    }
}
