//! SPI: DSPI_1 (master) and DSPI_2 (slave) exchange a word.
//!
//! Rust version of `examples/communication/SPI_MPC5744P` (`main.c`, `spi.c`,
//! `smpu.c`, `uart.c`, `mode_entry.c`). Needs the DSPI_1-to-DSPI_2 jumpers
//! of [`devkit_mpc5744p::spi`]. Every key press on the USB COM port (19200
//! 8N1) makes the slave answer 0x1234 while the master sends 0x5678 (16-bit
//! frames), and prints what each received.

#![no_std]
#![no_main]

use devkit_mpc5744p::spi::{init_dspi_ports, LoopbackPins};
use devkit_mpc5744p::{ascii, clocks, entry, hal, pac, smpu};
use hal::clock::{Cgm, Pll};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{BaudDivisor, Serial};
use hal::smpu::Smpu;
use hal::spi::{pushr_pcs0, Ctar, Spi, MCR_MASTER, MCR_SLAVE};

/// `CTAR0 = 0x78021004`: 16-bit frames, baud rate prescaler 5, scaler 16,
/// PCS to SCK delay scaler 4.
const CTAR0: Ctar = Ctar::frame_size(16).pbr(2).cssck(1).br(4);
const _: () = assert!(CTAR0.bits() == 0x7802_1004);

/// The master's command word: CS0, end of queue, data 0x5678.
const MASTER_WORD: u32 = pushr_pcs0(0x5678, true);
const _: () = assert!(MASTER_WORD == 0x0801_5678);

fn print_received<L: hal::serial::Instance>(serial: &mut Serial<L>, master: u32, slave: u32) {
    let mut print_buffer = [0u8; 8];
    serial.write_bytes(b"\n\rRecDataMaster is 0x");
    ascii::hex_word(master, &mut print_buffer);
    serial.write_bytes(&print_buffer);
    serial.write_bytes(b".\n\r");
    serial.write_bytes(b"\n\rRecDataSlave is 0x");
    ascii::hex_word(slave, &mut print_buffer);
    serial.write_bytes(&print_buffer);
    serial.write_bytes(b".\n\r");
    serial.write_bytes(b"\n\rPress any key to continue.\n\r");
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut i: u32 = 0;
    let mut rec_data_master: u32 = 0;
    let mut rec_data_slave: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    smpu::smpu_config(&mut Smpu::new(dp.smpu_0));

    // peri_clock_gating(): DSPI_1, DSPI_2 and LINFlexD_1 follow RUN_PC[1].
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Spi1, 1);
    me.set_run_config(Peripheral::Spi2, 1);
    me.set_run_config(Peripheral::LinflexD1, 1);

    // system160mhz()
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD5, |_| {});

    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut imcr = siul2.imcr;
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(80_000_000, 19200));

    init_dspi_ports(
        LoopbackPins {
            pa5: pins.pa5,
            pa6: pins.pa6,
            pa7: pins.pa7,
            pa8: pins.pa8,
            pa0: pins.pa0,
            pa1: pins.pa1,
            pa2: pins.pa2,
            pa3: pins.pa3,
        },
        &mut imcr,
    );
    // init_dspi_1(): master; init_dspi_2(): slave; both CTAR0, then run.
    let mut master = Spi::new(dp.spi_1, MCR_MASTER);
    master.set_ctar(0, CTAR0);
    master.run();
    let mut slave = Spi::new(dp.spi_2, MCR_SLAVE);
    slave.set_ctar(0, CTAR0);
    slave.run();

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P SPI transfer code example!\n\r");
    serial.write_bytes(
        b"\n\rSPI has not yet transferred. SPI slave (SPI_2) sends 0x00001234 and SPI master (SPI_1) sends 0x00005678\n\r",
    );
    print_received(&mut serial, rec_data_master, rec_data_slave);
    let _ = serial.read_byte();
    serial.write_bytes(b"\n\rSPI transfer has happened.\n\r");

    loop {
        slave.push(0x0000_1234); // the slave's answer to the master
        master.push(MASTER_WORD); // master to slave, end of queue
        rec_data_slave = slave.read(); // read_data_DSPI_2()
        rec_data_master = master.read(); // read_data_DSPI_1()
        print_received(&mut serial, rec_data_master, rec_data_slave);
        let _ = serial.read_byte();
        i = core::hint::black_box(i).wrapping_add(1);
    }
}
