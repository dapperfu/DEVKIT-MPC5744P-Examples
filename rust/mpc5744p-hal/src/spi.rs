//! Deserial serial peripheral interface (DSPI/SPI_0..3, MPC5744P RM ch. 49).
//!
//! A DSPI module is a master or a slave (`MCR[MSTR]`). Transfers go through
//! FIFOs: the master pushes 32-bit command+data words into `PUSHR` (chip
//! select, end of queue and transfer attributes in the upper half, data in
//! the lower), the slave pushes the data it will answer with, and both pop
//! received data from `POPR` once `SR[RFDF]` is set. Clock and frame format
//! come from a clock and transfer attributes register `CTARn` ([`Ctar`]).
//! The DMA example drives the FIFOs by DMA requests (`RSER`).

use crate::pac;

/// A DSPI instance.
pub trait Instance: core::ops::Deref<Target = pac::spi_0::RegisterBlock> {}
impl Instance for pac::Spi0 {}
impl Instance for pac::Spi1 {}
impl Instance for pac::Spi2 {}
impl Instance for pac::Spi3 {}

/// `MCR`: master, PCS0 inactive high, halted (`0x80010001`).
pub const MCR_MASTER: u32 = 0x8001_0001;
/// `MCR`: slave, PCS0 inactive high, halted (`0x00010001`).
pub const MCR_SLAVE: u32 = 0x0001_0001;
/// `SR`: every write-1-to-clear status flag (`0xFCFE0000`).
pub const SR_CLEAR_ALL: u32 = 0xFCFE_0000;

/// A clock and transfer attributes register value (`CTARn`, master mode).
///
/// Bits (LSB 0): DBR 31, FMSZ 30:27 (frame size - 1), CPOL 26, CPHA 25,
/// LSBFE 24, PCSSCK 23:22, PASC 21:20, PDT 19:18, PBR 17:16, CSSCK 15:12,
/// ASC 11:8, DT 7:4, BR 3:0.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Ctar(u32);

impl Ctar {
    /// A frame of `bits` bits (4 to 16), all other fields zero.
    pub const fn frame_size(bits: u8) -> Self {
        Self(((bits as u32 - 1) & 0xF) << 27)
    }
    /// From a raw value.
    pub const fn from_bits(bits: u32) -> Self {
        Self(bits)
    }
    /// The raw value.
    pub const fn bits(self) -> u32 {
        self.0
    }
    const fn field(self, shift: u32, width: u32, v: u8) -> Self {
        let mask = ((1 << width) - 1) << shift;
        Self(self.0 & !mask | ((v as u32) << shift) & mask)
    }
    /// Double baud rate.
    pub const fn dbr(self, on: bool) -> Self {
        self.field(31, 1, on as u8)
    }
    /// Clock polarity: SCK idles high.
    pub const fn cpol(self, high: bool) -> Self {
        self.field(26, 1, high as u8)
    }
    /// Clock phase: data captured on the second edge.
    pub const fn cpha(self, second_edge: bool) -> Self {
        self.field(25, 1, second_edge as u8)
    }
    /// LSB first.
    pub const fn lsb_first(self, on: bool) -> Self {
        self.field(24, 1, on as u8)
    }
    /// PCS to SCK delay prescaler.
    pub const fn pcssck(self, v: u8) -> Self {
        self.field(22, 2, v)
    }
    /// After SCK delay prescaler.
    pub const fn pasc(self, v: u8) -> Self {
        self.field(20, 2, v)
    }
    /// Delay after transfer prescaler.
    pub const fn pdt(self, v: u8) -> Self {
        self.field(18, 2, v)
    }
    /// Baud rate prescaler (0: /2, 1: /3, 2: /5, 3: /7).
    pub const fn pbr(self, v: u8) -> Self {
        self.field(16, 2, v)
    }
    /// PCS to SCK delay scaler.
    pub const fn cssck(self, v: u8) -> Self {
        self.field(12, 4, v)
    }
    /// After SCK delay scaler.
    pub const fn asc(self, v: u8) -> Self {
        self.field(8, 4, v)
    }
    /// Delay after transfer scaler.
    pub const fn dt(self, v: u8) -> Self {
        self.field(4, 4, v)
    }
    /// Baud rate scaler.
    pub const fn br(self, v: u8) -> Self {
        self.field(0, 4, v)
    }
}

/// A master `PUSHR` command word: assert PCS0, end of queue if `eoq`,
/// `CTAR0`, and `data`.
pub const fn pushr_pcs0(data: u16, eoq: bool) -> u32 {
    (eoq as u32) << 27 | 1 << 16 | data as u32
}

/// The DSPI driver.
pub struct Spi<S> {
    spi: S,
}

impl<S: Instance> Spi<S> {
    /// Takes a DSPI module and writes `MCR` (for example [`MCR_MASTER`]).
    pub fn new(spi: S, mcr: u32) -> Self {
        spi.mcr().write(|w| w.set(mcr));
        Self { spi }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::spi_0::RegisterBlock {
        &self.spi
    }

    /// Releases the module.
    pub fn free(self) -> S {
        self.spi
    }

    /// Writes `CTARn` (`MODE.CTAR[n].R`).
    pub fn set_ctar(&mut self, n: usize, ctar: Ctar) {
        self.spi.mode().ctar(n).write(|w| w.set(ctar.bits()));
    }

    /// Writes the DMA/interrupt request select and enable register (`RSER`).
    pub fn set_rser(&mut self, rser: u32) {
        self.spi.rser().write(|w| w.set(rser));
    }

    /// Leaves the halted state: from STOPPED to RUNNING (`MCR.B.HALT = 0`).
    pub fn run(&mut self) {
        self.spi.mcr().modify(|_, w| w.halt().clear_bit());
    }

    /// Clears every status flag (`SR.R = 0xFCFE0000`).
    pub fn clear_status(&mut self) {
        self.spi.sr().write(|w| w.set(SR_CLEAR_ALL));
    }

    /// Pushes a word into the transmit FIFO (`PUSHR.PUSHR.R`).
    pub fn push(&mut self, word: u32) {
        self.spi.pushr().write(|w| w.set(word));
    }

    /// Whether the receive FIFO holds data (`SR[RFDF]`).
    pub fn rx_ready(&self) -> bool {
        self.spi.sr().read().rfdf().bit()
    }

    /// Whether the end of the queue has been transmitted (`SR[EOQF]`).
    pub fn end_of_queue(&self) -> bool {
        self.spi.sr().read().eoqf().bit()
    }

    /// Waits for received data, pops it and clears all status flags (the
    /// examples' `read_data_DSPI_n()`).
    pub fn read(&mut self) -> u32 {
        while !self.rx_ready() {}
        let data = self.spi.popr().read().bits();
        self.clear_status();
        data
    }

    /// The address of `POPR`, for DMA.
    pub fn popr_address(&self) -> u32 {
        self.spi.popr().as_ptr() as u32
    }

    /// The address of `PUSHR`, for DMA.
    pub fn pushr_address(&self) -> u32 {
        self.spi.pushr().as_ptr() as u32
    }
}
