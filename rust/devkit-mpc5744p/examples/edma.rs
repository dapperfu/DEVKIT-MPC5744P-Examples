//! eDMA: software-started DMA copies a string and blinks the red LED.
//!
//! Rust version of `Examples/MPC5744P/eDMA_MPC5744P` (`main.c`, `edma.c`,
//! `smpu.c`, `uart.c`, `mode_entry.c`). DMA channel 0 copies the 13 bytes
//! of "Hello World\n" from `TCD0_SourceData` to `TCD0_Destination`, one byte
//! per software-started minor loop; channel 1 then writes 12 alternating
//! bytes to the red LED's `GPDO[PC11]`. The contents of the destination are
//! printed on the USB COM port (19200 8N1) before and after.
//!
//! As in C, the SMPU is enabled with a cache-inhibited SRAM region, a flash
//! region and a peripheral region, and the peripheral bridge lets the DMA
//! master read and write.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac, smpu};
use hal::clock::{Cgm, Pll};
use hal::dma::{Dma, DmaBuffer, Size, Tcd, CSR_DREQ};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{strlen, BaudDivisor, Serial};
use hal::smpu::Smpu;

/// `TCD0_SourceData[] = "Hello World\n"`.
static TCD0_SOURCE_DATA: DmaBuffer<13> = DmaBuffer::new(*b"Hello World\n\0");
/// `TCD0_Destination[13]`.
static TCD0_DESTINATION: DmaBuffer<13> = DmaBuffer::new([0; 13]);
/// `TCD1_SourceData[]`: LED off, on, off, on, ...
static TCD1_SOURCE_DATA: DmaBuffer<12> = DmaBuffer::new([1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0]);

/// `bridges_config()`: DMA (logical master 2) gets read, write and user
/// access through PBRIDGE A (`AIPS_0.MPRA.R |= 0x00700000`).
fn bridges_config(aips: &pac::aips_0::RegisterBlock) {
    aips.mpra().modify(|r, w| w.set(r.bits() | 0x0070_0000));
}

/// Prints the source and the destination as the C example does twice.
fn print_buffers<L: hal::serial::Instance>(serial: &mut Serial<L>) {
    serial.write_bytes(b"TCD0_SourceData reads ");
    serial.write_cstr(&TCD0_SOURCE_DATA.read());
    serial.write_bytes(b"\n\r");
    let destination = TCD0_DESTINATION.read();
    if strlen(&destination) == 0 {
        serial.write_bytes(b"TCD0_Destination is empty.");
    } else {
        serial.write_bytes(b"TCD0_Destination reads ");
        serial.write_bytes(&destination);
        serial.write_bytes(b".");
        serial.write_bytes(b"\n\r");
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

    bridges_config(&dp.aips_0);
    smpu::smpu_config(&mut Smpu::new(dp.smpu_0));

    // system160mhz(), whose PLL_160MHz() also lets LINFlexD_1 run in all
    // modes (RUN_PC[1], PCTL91) before the transition.
    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD5, |me| {
        me.set_run_pc(1, Modes::ALL_RUN);
        me.set_run_config(Peripheral::LinflexD1, 1);
    });

    // Pad PC11: red LED output, off.
    let pins = dp.siul2.split().pins;
    let mut red = pins.pc11.into_output();
    red.set_high();

    let mut dma = Dma::new(dp.dma_0);
    dma.set_fixed_arbitration();
    // initTCDs()
    dma.configure(
        0,
        &Tcd {
            saddr: TCD0_SOURCE_DATA.address(),
            ssize: Size::Bits8,
            smod: 0,
            soff: 1,
            slast: -12,
            daddr: TCD0_DESTINATION.address(),
            dsize: Size::Bits8,
            dmod: 0,
            doff: 1,
            dlastsga: 0,
            nbytes: 1,
            iterations: 13,
            csr: CSR_DREQ,
        },
    );
    dma.configure(
        1,
        &Tcd {
            saddr: TCD1_SOURCE_DATA.address(),
            ssize: Size::Bits8,
            smod: 0,
            soff: 1,
            slast: -12,
            daddr: red.gpdo_address(),
            dsize: Size::Bits8,
            dmod: 0,
            doff: 0,
            dlastsga: 0,
            nbytes: 1,
            iterations: 12,
            csr: CSR_DREQ,
        },
    );

    // LINFlexD_1_Init(): 19200 Bd from 80 MHz on PD9/PD12.
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(80_000_000, 19200));

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P eDMA code example!\n\r");
    serial.write_bytes(b"\n\rBefore eDMA transmission, ");
    print_buffers(&mut serial);

    // Enable channel 0, then run both channels' major loops by software.
    dma.enable_request(0);
    dma.run_by_software(0);
    dma.run_by_software(1);

    serial.write_bytes(b"\n\rAfter eDMA transmission, ");
    print_buffers(&mut serial);
    serial.write_bytes(b"\n\rEnd of MPC5744P eDMA test.\n\r");

    loop {
        i = core::hint::black_box(i).wrapping_add(1);
    }
}
