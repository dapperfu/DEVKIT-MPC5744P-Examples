//! Enhanced DMA (DMA_0, MPC5744P RM ch. 22) and its request multiplexers
//! (DMAMUX_0/1, ch. 23).
//!
//! Each of the 32 channels runs a transfer control descriptor (TCD): a
//! *minor loop* moves `NBYTES` from `SADDR` to `DADDR` in reads and writes of
//! `SSIZE`/`DSIZE`, stepping the addresses by `SOFF`/`DOFF`; the *major loop*
//! repeats it `BITER` times (`CITER` counts down), then adds `SLAST` and
//! `DLASTSGA` to the addresses. A minor loop starts on a hardware request
//! routed by a DMAMUX (if the channel's request is enabled, `SERQ`) or when
//! software sets the channel's `START` bit (`SSRT`).
//!
//! [`Tcd`] describes a descriptor and [`Dma::configure`] writes it whole; the
//! C examples write the same fields one by one, which ends in the same TCD.
//! [`Dma::set_fixed_arbitration`] is their `init_edma_channel_arbitration()`.

use core::cell::UnsafeCell;

use crate::pac;

/// Transfer size of `ATTR[SSIZE]`/`ATTR[DSIZE]`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Size {
    /// 8 bits.
    Bits8 = 0,
    /// 16 bits.
    Bits16 = 1,
    /// 32 bits.
    Bits32 = 2,
    /// 64 bits.
    Bits64 = 3,
    /// 32-byte burst.
    Burst32 = 5,
}

/// Disable the channel's request when the major loop completes
/// (`CSR[DREQ]`).
pub const CSR_DREQ: u16 = 1 << 3;
/// Interrupt when the major loop completes (`CSR[INTMAJOR]`).
pub const CSR_INTMAJOR: u16 = 1 << 1;
/// Interrupt at half the major loop (`CSR[INTHALF]`).
pub const CSR_INTHALF: u16 = 1 << 2;

/// A transfer control descriptor, without channel linking.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Tcd {
    /// Source address.
    pub saddr: u32,
    /// Source read size.
    pub ssize: Size,
    /// Source address modulo (0: off).
    pub smod: u8,
    /// Added to the source address after each read.
    pub soff: i16,
    /// Added to the source address after the major loop.
    pub slast: i32,
    /// Destination address.
    pub daddr: u32,
    /// Destination write size.
    pub dsize: Size,
    /// Destination address modulo (0: off).
    pub dmod: u8,
    /// Added to the destination address after each write.
    pub doff: i16,
    /// Added to the destination address after the major loop.
    pub dlastsga: i32,
    /// Bytes per minor loop.
    pub nbytes: u32,
    /// Major loop iterations (`BITER` and the initial `CITER`).
    pub iterations: u16,
    /// Control and status flags (`CSR`), for example [`CSR_DREQ`];
    /// START, ACTIVE and DONE start cleared.
    pub csr: u16,
}

impl Tcd {
    /// The `ATTR` value.
    pub const fn attr(&self) -> u16 {
        (self.smod as u16) << 11 | (self.ssize as u16) << 8 | (self.dmod as u16) << 3 | self.dsize as u16
    }
}

/// The eDMA driver.
pub struct Dma {
    dma: pac::Dma0,
}

impl Dma {
    /// Takes DMA_0.
    pub fn new(dma: pac::Dma0) -> Self {
        Self { dma }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::dma_0::RegisterBlock {
        &self.dma
    }

    /// Fixed priority arbitration with channel n at priority n in its group
    /// (`init_edma_channel_arbitration()`: `CR = 0x0000E400`, `DCHPRI[n] = n`
    /// for the 32 channels).
    pub fn set_fixed_arbitration(&mut self) {
        self.dma.cr().write(|w| w.set(0x0000_E400));
        for n in 0..32 {
            self.dma.dchpri(n).write(|w| w.set(n as u8));
        }
    }

    /// Writes the descriptor of channel `ch`.
    pub fn configure(&mut self, ch: usize, tcd: &Tcd) {
        let t = self.dma.tcd(ch);
        t.saddr().write(|w| w.set(tcd.saddr));
        t.attr().write(|w| w.set(tcd.attr()));
        t.soff().write(|w| w.set(tcd.soff as u16));
        t.nbytes().mlno().write(|w| w.set(tcd.nbytes));
        t.slast().write(|w| w.set(tcd.slast as u32));
        t.daddr().write(|w| w.set(tcd.daddr));
        t.citer().elinkno().write(|w| w.set(tcd.iterations & 0x7FFF));
        t.doff().write(|w| w.set(tcd.doff as u16));
        t.dlastsga().write(|w| w.set(tcd.dlastsga as u32));
        t.biter().elinkno().write(|w| w.set(tcd.iterations & 0x7FFF));
        t.csr().write(|w| w.set(tcd.csr & !(1 << 0 | 1 << 6 | 1 << 7)));
    }

    /// Enables the hardware request of channel `ch` (`SERQ.R = ch`).
    pub fn enable_request(&mut self, ch: u8) {
        self.dma.serq().write(|w| w.set(ch));
    }

    /// Starts a minor loop of channel `ch` from software (`SSRT.R = ch`).
    pub fn start(&mut self, ch: u8) {
        self.dma.ssrt().write(|w| w.set(ch));
    }

    /// The current major loop count of channel `ch` (`CITER.ELINKNO.CITER`).
    pub fn current_iteration(&self, ch: usize) -> u16 {
        self.dma.tcd(ch).citer().elinkno().read().citer().bits()
    }

    /// Whether channel `ch` has been started or is running (`CSR[START]` or
    /// `CSR[ACTIVE]`).
    pub fn is_busy(&self, ch: usize) -> bool {
        let csr = self.dma.tcd(ch).csr().read();
        csr.start().bit() | csr.active().bit()
    }

    /// Runs the major loop of channel `ch` by software, one minor loop after
    /// the other, as the eDMA example does: start, then until `CITER` is 1,
    /// wait for the channel to be idle and start it again.
    pub fn run_by_software(&mut self, ch: u8) {
        self.start(ch);
        while self.current_iteration(ch as usize) != 1 {
            while self.is_busy(ch as usize) {}
            self.start(ch);
        }
    }
}

/// A DMA request multiplexer (DMAMUX_0 feeds channels 0..15, DMAMUX_1
/// channels 16..31).
pub trait MuxInstance: core::ops::Deref<Target = pac::dmamux_0::RegisterBlock> {}
impl MuxInstance for pac::Dmamux0 {}
impl MuxInstance for pac::Dmamux1 {}

/// A `CHCFG` value: request enabled, from `source` (`0x80 | source`).
pub const fn chcfg_enabled(source: u8) -> u8 {
    0x80 | (source & 0x3F)
}

/// Routes a request source to a channel of a DMAMUX (`CHCFG[slot].R`).
pub fn route<M: MuxInstance>(mux: &M, slot: usize, chcfg: u8) {
    mux.chcfg(slot).write(|w| w.set(chcfg));
}

/// A buffer in RAM that DMA reads or writes.
///
/// It lives in a `static` like the C examples' global arrays. The CPU reads
/// and writes it only with volatile accesses, since the DMA engine changes
/// it behind the compiler's back.
#[repr(C, align(4))]
pub struct DmaBuffer<const N: usize>(UnsafeCell<[u8; N]>);

// SAFETY: all CPU accesses are volatile and the buffer holds plain bytes.
unsafe impl<const N: usize> Sync for DmaBuffer<N> {}

impl<const N: usize> DmaBuffer<N> {
    /// A buffer with the given initial contents.
    pub const fn new(init: [u8; N]) -> Self {
        Self(UnsafeCell::new(init))
    }

    /// The address, for a TCD.
    pub fn address(&self) -> u32 {
        self.0.get() as u32
    }

    /// Reads byte `i`.
    pub fn get(&self, i: usize) -> u8 {
        assert!(i < N);
        // SAFETY: in bounds; volatile because DMA may change it.
        unsafe { (self.0.get() as *const u8).add(i).read_volatile() }
    }

    /// Writes byte `i`.
    pub fn set(&self, i: usize, value: u8) {
        assert!(i < N);
        // SAFETY: in bounds; volatile because DMA may read it.
        unsafe { (self.0.get() as *mut u8).add(i).write_volatile(value) }
    }

    /// A copy of the contents.
    pub fn read(&self) -> [u8; N] {
        core::array::from_fn(|i| self.get(i))
    }
}

/// A buffer of 32-bit words in RAM or flash that DMA reads (the SPI_DMA
/// example's `TransmitBuffer`).
#[repr(C, align(4))]
pub struct DmaWords<const N: usize>(pub [u32; N]);

impl<const N: usize> DmaWords<N> {
    /// The address, for a TCD.
    pub fn address(&self) -> u32 {
        self.0.as_ptr() as u32
    }
}
