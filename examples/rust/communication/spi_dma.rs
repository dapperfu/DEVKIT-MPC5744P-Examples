//! SPI_DMA: DMA feeds 256 words to DSPI_1 and collects DSPI_2's bytes.
//!
//! Rust version of `examples/communication/SPI_DMA_MPC5744P` (`main.c`,
//! `spi_dma.c`, `edma.c`, `smpu.c`, `uart.c`, `mode_entry.c`). Needs the
//! DSPI_1-to-DSPI_2 jumpers of [`devkit_mpc5744p::spi`]. DMA channel 16 (DSPI_1
//! transmit request through DMAMUX_1) pushes `TransmitBuffer`'s 256 command
//! words; channel 15 (DSPI_2 receive request through DMAMUX_0) stores the
//! slave's received bytes in `ReceiveBuffer`. The buffers are printed on the
//! USB COM port (19200 8N1) before and after.
//!
//! The C example's quirks are kept: `TransmitBuffer` repeats 120, 154 and
//! 201 where 129, 164 and 202 would be expected, and `ReceiveBuffer` is
//! printed only when its first byte is 0 (otherwise it is called empty).

#![no_std]
#![no_main]

use devkit_mpc5744p::spi::{init_dspi_ports, LoopbackPins};
use devkit_mpc5744p::{ascii, clocks, entry, hal, pac, smpu};
use hal::clock::{Cgm, Pll};
use hal::dma::{self, Dma, DmaBuffer, DmaWords, Size, Tcd, CSR_DREQ};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{strlen, BaudDivisor, Instance, Serial};
use hal::smpu::Smpu;
use hal::spi::{Ctar, Spi, MCR_MASTER, MCR_SLAVE, SR_CLEAR_ALL};

const NUMBER_OF_BYTES: usize = 256;

/// `CTAR0 = 0xB8001111` of the master: double baud rate, 8-bit frames, PCS
/// to SCK, after SCK and after transfer delay scalers 1, baud rate scaler 1.
const CTAR0_MASTER: Ctar = Ctar::frame_size(8).dbr(true).cssck(1).asc(1).dt(1).br(1);
const _: () = assert!(CTAR0_MASTER.bits() == 0xB800_1111);
/// `CTAR0 = 0x38000000` of the slave: 8-bit frames.
const CTAR0_SLAVE: Ctar = Ctar::frame_size(8);
const _: () = assert!(CTAR0_SLAVE.bits() == 0x3800_0000);
/// DSPI_1 `RSER`: transmit FIFO fill flag requests DMA.
const RSER_TX_DMA: u32 = 0x0300_0000;
/// DSPI_2 `RSER`: receive FIFO drain flag requests DMA.
const RSER_RX_DMA: u32 = 0x0003_0000;

/// The command words: CS0 for each byte, end of queue on the last.
const fn transmit_buffer() -> [u32; NUMBER_OF_BYTES] {
    let mut b = [0u32; NUMBER_OF_BYTES];
    let mut i = 0;
    while i < NUMBER_OF_BYTES {
        b[i] = i as u32 | 0x0001_0000;
        i += 1;
    }
    // As typed in the C table.
    b[129] = 120 | 0x0001_0000;
    b[164] = 154 | 0x0001_0000;
    b[202] = 201 | 0x0001_0000;
    b[255] = 255 | 0x0801_0000;
    b
}

/// `TransmitBuffer[]` (in flash, as the C `const` array).
static TRANSMIT_BUFFER: DmaWords<NUMBER_OF_BYTES> = DmaWords(transmit_buffer());
/// `ReceiveBuffer[]`.
static RECEIVE_BUFFER: DmaBuffer<NUMBER_OF_BYTES> = DmaBuffer::new([0; NUMBER_OF_BYTES]);
/// Prints `n` values as "0x%08X, " with a new line after the last.
fn print_words<L: Instance>(serial: &mut Serial<L>, value: impl Fn(usize) -> u32) {
    let mut print_buffer = [0u8; 8];
    for i in 0..NUMBER_OF_BYTES {
        ascii::hex_word(value(i), &mut print_buffer);
        serial.write_bytes(b"0x");
        serial.write_bytes(&print_buffer);
        serial.write_bytes(if i < NUMBER_OF_BYTES - 1 { b", " } else { b"\n\r" });
    }
}

/// `PrintInitialBuffers()`.
fn print_initial_buffers<L: Instance>(serial: &mut Serial<L>) {
    serial.write_bytes(b"\n\rTransmitBuffer's contents are:\n\r");
    print_words(serial, |i| TRANSMIT_BUFFER.0[i]);
    serial.write_bytes(b"\n\rPress any key to continue.\n\r");
    let _ = serial.read_byte();
    if strlen(&RECEIVE_BUFFER.read()) != 0 {
        serial.write_bytes(b"\n\rReceiveBuffer is empty.\n\r");
    } else {
        serial.write_bytes(b"\n\rReceiveBuffer's contents are:\n\r");
        print_words(serial, |i| RECEIVE_BUFFER.get(i) as u32);
        serial.write_bytes(b"\n\rPress any key to continue.\n\r");
        let _ = serial.read_byte();
    }
}

/// `PrintTransferredBuffer()`.
fn print_transferred_buffer<L: Instance>(serial: &mut Serial<L>) {
    serial.write_bytes(b"\n\rSPI has transferred.\n\r");
    if strlen(&RECEIVE_BUFFER.read()) != 0 {
        serial.write_bytes(b"\n\rReceiveBuffer is empty.\n\r");
    } else {
        serial.write_bytes(b"\n\rReceiveBuffer's contents are:\n\r");
        print_words(serial, |i| RECEIVE_BUFFER.get(i) as u32);
    }
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut i: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    smpu::smpu_config(&mut Smpu::new(dp.smpu_0));

    // peri_clock_gating(): DSPI_2, DSPI_1, DMAMUX_0, DMAMUX_1, LINFlexD_1.
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Spi2, 1);
    me.set_run_config(Peripheral::Spi1, 1);
    me.set_run_config(Peripheral::Dmamux0, 1);
    me.set_run_config(Peripheral::Dmamux1, 1);
    me.set_run_config(Peripheral::LinflexD1, 1);

    // system160mhz()
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD5, |_| {});

    // bridges_config(): every master gets read, write and user access
    // through both peripheral bridges.
    dp.aips_0.mpra().modify(|r, w| w.set(r.bits() | 0x7777_7770));
    dp.aips_1.mpra().modify(|r, w| w.set(r.bits() | 0x7777_7770));
    // crossbar_config_DMA_highest(): PBRIDGE 0, PBRIDGE 1 and the flash port
    // give the DMA master the highest priority.
    dp.xbar_0.port(4).prs().write(|w| w.set(0x0300_0021));
    dp.xbar_0.port(5).prs().write(|w| w.set(0x0300_0021));
    dp.xbar_0.port(0).prs().write(|w| w.set(0x0300_0021));

    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut imcr = siul2.imcr;
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(80_000_000, 19200));

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P SPI-DMA code example!\n\r");
    print_initial_buffers(&mut serial);

    // init_dma_mux(): channel 15 <- DSPI_2 RX (source 2), channel 16 <- DSPI_1
    // TX (DMAMUX_1 slot 0, source 3).
    dma::route(&dp.dmamux_0, 15, dma::chcfg_enabled(2));
    dma::route(&dp.dmamux_1, 0, dma::chcfg_enabled(3));
    const _: () = assert!(dma::chcfg_enabled(2) == 0x82 && dma::chcfg_enabled(3) == 0x83);

    let pushr_spi_1 = dp.spi_1.pushr().as_ptr() as u32;
    let popr_spi_2 = dp.spi_2.popr().as_ptr() as u32;

    let mut dma = Dma::new(dp.dma_0);
    // init_edma_tcd_16(): DSPI_1 transmit, 4 bytes per request.
    dma.configure(
        16,
        &Tcd {
            saddr: TRANSMIT_BUFFER.address(),
            ssize: Size::Bits32,
            smod: 0,
            soff: 4,
            slast: 0,
            daddr: pushr_spi_1,
            dsize: Size::Bits32,
            dmod: 0,
            doff: 0,
            dlastsga: 0,
            nbytes: 4,
            iterations: NUMBER_OF_BYTES as u16,
            csr: CSR_DREQ,
        },
    );
    // init_edma_tcd_15(): DSPI_2 receive, the low byte of POPR (+3).
    dma.configure(
        15,
        &Tcd {
            saddr: popr_spi_2 + 3,
            ssize: Size::Bits8,
            smod: 0,
            soff: 0,
            slast: 0,
            daddr: RECEIVE_BUFFER.address(),
            dsize: Size::Bits8,
            dmod: 0,
            doff: 1,
            dlastsga: 0,
            nbytes: 1,
            iterations: NUMBER_OF_BYTES as u16,
            csr: CSR_DREQ,
        },
    );
    dma.set_fixed_arbitration();

    // init_dspi_1(): master, transmit by DMA (still halted).
    let mut master = Spi::new(dp.spi_1, MCR_MASTER);
    master.set_ctar(0, CTAR0_MASTER);
    master.set_rser(RSER_TX_DMA);
    // init_dspi_2(): slave, receive by DMA, running, flags cleared.
    let mut slave = Spi::new(dp.spi_2, MCR_SLAVE);
    slave.set_ctar(0, CTAR0_SLAVE);
    slave.set_rser(RSER_RX_DMA);
    slave.run();
    slave.clear_status();
    const _: () = assert!(SR_CLEAR_ALL == 0xFCFE_0000);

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

    // Start the master, enable both DMA channels, wait for the end of queue.
    master.run();
    dma.enable_request(15);
    dma.enable_request(16);
    while !master.end_of_queue() {}

    print_transferred_buffer(&mut serial);
    serial.write_bytes(b"\n\rEnd of MPC5744P SPI_DMA test.\n\r");

    loop {
        i = core::hint::black_box(i).wrapping_add(1);
    }
}
