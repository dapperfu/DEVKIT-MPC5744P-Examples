//! Ethernet MAC (ENET_0, SVD block `ENET_0`): the controller enable, the
//! interrupt events, the MII management interface, the MAC address and the
//! descriptor ring pointers.
//!
//! The controller is reset and enabled through `ECR`. Events are reported in
//! `EIR` (write 1 to clear) and masked by `EIMR`. The MII management interface
//! (clause 22 of IEEE 802.3) reads and writes the PHY registers through
//! `MMFR`, timed by `MSCR`. The MAC address is in `PALR` and `PAUR`. The
//! transmit and receive descriptor rings start at `TDSR` and `RDSR`, and the
//! receive buffer size is in `MRBR`. `RDAR` and `TDAR` tell the controller
//! that a ring has new descriptors.
//!
//! The SVD gives the field positions. The `MMFR` frame codes (start, operation
//! and turn-around) are the IEEE 802.3 clause 22 values, and the MAC address
//! octet order in `PALR` and `PAUR` is the reference manual's; both are
//! documented on the functions that use them. The C examples use the ENET
//! clock only (the eTimer example enables `ENET_CLK` and `ENET_TIME_CLK`), so
//! there is no C reference for the controller.
//!
//! Partial coverage: the buffer descriptors, the statistics counters (`RMON`
//! and `MIB`), the time stamping (`ATCR`, `ATPER`, `ATCOR`), the address hash
//! (`IAUR`, `IALR`, `GAUR`, `GALR`), the transmit and receive accelerators
//! (`TACC`, `RACC`) and the flow control values (`OPD`, `TFWR`, `FTRL`, `TIPG`)
//! are reachable through [`Enet::regs`]. A driver for them needs a network
//! stack that decides buffer ownership, which the repository does not have.
//!
//! # Safety assumptions
//!
//! - The descriptor rings and their buffers are in memory the controller may
//!   write. The application allocates them, keeps them until the controller
//!   stops, and does not change a descriptor the controller owns.
//! - A reset ([`Enet::reset`]) stops the controller and its DMA. The
//!   application stops using the rings before it resets.
//! - MII accesses wait for the controller's completion event with a limit;
//!   a PHY that does not answer gives [`Error::Timeout`], not a hang.
//!
//! # Verification status
//!
//! The bit positions and the frame encodings are checked against the SVD and
//! at compile time, and by host tests. The controller has not been run on a
//! board from this crate.

use crate::bits::{get_field, set_field, with_bit, with_mask};
use crate::pac;

/// `ECR.RESET`: software reset of the controller.
pub const ECR_RESET: u32 = 1 << 0;
/// `ECR.ETHEREN`: the controller is enabled.
pub const ECR_ETHEREN: u32 = 1 << 1;

/// `EIR`/`EIMR.MII`: the MII management frame is complete.
pub const EVT_MII: u32 = 1 << 23;
/// `EIR`/`EIMR.RXF`: a frame was received.
pub const EVT_RXF: u32 = 1 << 25;
/// `EIR`/`EIMR.TXF`: a frame was transmitted.
pub const EVT_TXF: u32 = 1 << 27;
/// `EIR`/`EIMR.EBERR`: a bus error.
pub const EVT_EBERR: u32 = 1 << 22;

/// `RCR.PROM`: promiscuous mode.
pub const RCR_PROM: u32 = 1 << 3;
/// `RCR.MII_MODE`: MII (not RMII) interface.
pub const RCR_MII_MODE: u32 = 1 << 2;
/// `RCR.RMII_MODE`: RMII interface.
pub const RCR_RMII_MODE: u32 = 1 << 8;

/// `RDSR`/`TDSR` hold the ring address from bit 3 up; rings are 8-byte
/// aligned.
pub const RING_ALIGN: u32 = 8;

/// `MMFR` start field for clause 22 frames (`01`).
const MMFR_ST_CLAUSE22: u32 = 0b01;
/// `MMFR` operation of a read (`10`).
const MMFR_OP_READ: u32 = 0b10;
/// `MMFR` operation of a write (`01`).
const MMFR_OP_WRITE: u32 = 0b01;
/// `MMFR` turn-around field (`10`).
const MMFR_TA: u32 = 0b10;

/// The number of polls of a status bit before [`Error::Timeout`].
pub const POLL_LIMIT: u32 = 1_000_000;

// The SVD positions and the frame constants, checked at compile time.
const _: () = assert!(ECR_ETHEREN == 2 && EVT_MII == 1 << 23 && EVT_TXF == 1 << 27);
const _: () = assert!(RCR_RMII_MODE == 0x100 && RCR_PROM == 8);
const _: () = assert!(matches!(mmfr_read(0, 0), Some(0x6002_0000)));

/// Errors of the ENET driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// A field does not fit its bits.
    FieldOutOfRange,
    /// A descriptor ring address is not 8-byte aligned.
    RingNotAligned,
    /// A status bit did not change within [`POLL_LIMIT`] polls.
    Timeout,
}

/// The `MMFR` value of a clause 22 read of register `reg` of PHY `phy`.
/// `None` if `phy` is above 31 or `reg` above 31.
pub const fn mmfr_read(phy: u8, reg: u8) -> Option<u32> {
    mmfr_frame(MMFR_OP_READ, phy, reg, 0)
}

/// The `MMFR` value of a clause 22 write of `data` to register `reg` of PHY
/// `phy`. `None` if `phy` or `reg` is above 31.
pub const fn mmfr_write(phy: u8, reg: u8, data: u16) -> Option<u32> {
    mmfr_frame(MMFR_OP_WRITE, phy, reg, data)
}

const fn mmfr_frame(op: u32, phy: u8, reg: u8, data: u16) -> Option<u32> {
    let w = match set_field(0, 30, 2, MMFR_ST_CLAUSE22) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 28, 2, op) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 23, 5, phy as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 18, 5, reg as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 16, 2, MMFR_TA) {
        Some(w) => w,
        None => return None,
    };
    Some(w | data as u32)
}

/// The `MSCR` value: `MII_SPEED` 6:1 (the management clock divider),
/// `DIS_PRE` 7, `HOLDTIME` 10:8. `None` if a field does not fit.
pub const fn mscr_value(speed: u8, disable_preamble: bool, holdtime: u8) -> Option<u32> {
    let w = match set_field(0, 1, 6, speed as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = with_bit(w, 7, disable_preamble);
    set_field(w, 8, 3, holdtime as u32)
}

/// The `RDSR`/`TDSR` value of a descriptor ring at `address`: the address
/// with bits 2:0 clear, which the register holds from bit 3 up. `None` if the
/// address is not 8-byte aligned.
pub const fn ring_value(address: u32) -> Option<u32> {
    if address % RING_ALIGN != 0 { None } else { Some(address) }
}

/// The `PALR` value of the first four octets of a MAC address, octet 0 in bits
/// 31:24 (the reference manual's order).
pub const fn palr_value(mac: [u8; 6]) -> u32 {
    (mac[0] as u32) << 24 | (mac[1] as u32) << 16 | (mac[2] as u32) << 8 | mac[3] as u32
}

/// The `PAUR` value of the last two octets of a MAC address, octet 4 in bits
/// 31:24 (the reference manual's order). The type field (bits 15:0) is zero.
pub const fn paur_value(mac: [u8; 6]) -> u32 {
    (mac[4] as u32) << 24 | (mac[5] as u32) << 16
}

// Field checks of the frame and the ring, at compile time.
const _: () = assert!(get_field(0x4000_0000, 30, 2) == 1);
const _: () = assert!(mscr_value(0x3F, false, 7).unwrap() == 0x0000_077E);
const _: () = assert!(ring_value(0x1008).unwrap() == 0x1008);
const _: () = assert!(matches!(ring_value(0x1003), None));

/// The ENET_0 controller driver.
pub struct Enet {
    enet: pac::Enet0,
}

impl Enet {
    /// Takes ENET_0. The controller is left as it is.
    pub fn new(enet: pac::Enet0) -> Self {
        Self { enet }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::enet_0::RegisterBlock {
        &self.enet
    }

    /// Releases ENET_0.
    pub fn free(self) -> pac::Enet0 {
        self.enet
    }

    /// Resets the controller (`ECR.RESET`) and waits until the reset clears.
    pub fn reset(&mut self) -> Result<(), Error> {
        self.enet.ecr().modify(|r, w| w.set(with_mask(r.bits(), ECR_RESET, true)));
        for _ in 0..POLL_LIMIT {
            if self.enet.ecr().read().bits() & ECR_RESET == 0 {
                return Ok(());
            }
        }
        Err(Error::Timeout)
    }

    /// Enables or disables the controller (`ECR.ETHEREN`).
    pub fn enable(&mut self, on: bool) {
        self.enet.ecr().modify(|r, w| w.set(with_mask(r.bits(), ECR_ETHEREN, on)));
    }

    /// Sets or clears the interrupt enables in `mask` (`EIMR`).
    pub fn set_interrupts(&mut self, mask: u32, on: bool) {
        self.enet.eimr().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
    }

    /// The events that are set (`EIR`).
    pub fn events(&self) -> u32 {
        self.enet.eir().read().bits()
    }

    /// Clears the events in `mask` (`EIR`, write 1 to clear).
    pub fn clear_events(&mut self, mask: u32) {
        self.enet.eir().write(|w| w.set(mask));
    }

    /// Sets the MII management clock (`MSCR`).
    pub fn set_mii_speed(&mut self, speed: u8, disable_preamble: bool, holdtime: u8) -> Result<(), Error> {
        let v = mscr_value(speed, disable_preamble, holdtime).ok_or(Error::FieldOutOfRange)?;
        self.enet.mscr().write(|w| w.set(v));
        Ok(())
    }

    /// Reads register `reg` of PHY `phy` (clause 22), waiting for the MII
    /// completion event.
    pub fn mii_read(&mut self, phy: u8, reg: u8) -> Result<u16, Error> {
        let frame = mmfr_read(phy, reg).ok_or(Error::FieldOutOfRange)?;
        self.mii_transfer(frame)?;
        Ok(get_field(self.enet.mmfr().read().bits(), 0, 16) as u16)
    }

    /// Writes `data` to register `reg` of PHY `phy` (clause 22), waiting for
    /// the MII completion event.
    pub fn mii_write(&mut self, phy: u8, reg: u8, data: u16) -> Result<(), Error> {
        let frame = mmfr_write(phy, reg, data).ok_or(Error::FieldOutOfRange)?;
        self.mii_transfer(frame)
    }

    fn mii_transfer(&mut self, frame: u32) -> Result<(), Error> {
        self.enet.eir().write(|w| w.set(EVT_MII));
        self.enet.mmfr().write(|w| w.set(frame));
        for _ in 0..POLL_LIMIT {
            if self.enet.eir().read().bits() & EVT_MII != 0 {
                self.enet.eir().write(|w| w.set(EVT_MII));
                return Ok(());
            }
        }
        Err(Error::Timeout)
    }

    /// Sets the MAC address (`PALR`, `PAUR`), octets as in [`palr_value`] and
    /// [`paur_value`].
    pub fn set_mac_address(&mut self, mac: [u8; 6]) {
        self.enet.palr().write(|w| w.set(palr_value(mac)));
        self.enet.paur().modify(|r, w| w.set(with_mask(r.bits(), 0xFFFF_0000, false) | paur_value(mac)));
    }

    /// Sets the receive descriptor ring start (`RDSR`).
    pub fn set_rx_ring(&mut self, address: u32) -> Result<(), Error> {
        let v = ring_value(address).ok_or(Error::RingNotAligned)?;
        self.enet.rdsr().write(|w| w.set(v));
        Ok(())
    }

    /// Sets the transmit descriptor ring start (`TDSR`).
    pub fn set_tx_ring(&mut self, address: u32) -> Result<(), Error> {
        let v = ring_value(address).ok_or(Error::RingNotAligned)?;
        self.enet.tdsr().write(|w| w.set(v));
        Ok(())
    }

    /// Tells the controller that the receive ring has new empty descriptors
    /// (`RDAR`).
    pub fn rx_descriptors_ready(&mut self) {
        self.enet.rdar().write(|w| w.set(1 << 24));
    }

    /// Tells the controller that the transmit ring has new descriptors
    /// (`TDAR`).
    pub fn tx_descriptors_ready(&mut self) {
        self.enet.tdar().write(|w| w.set(1 << 24));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mii_read_frame() {
        // ST 01, OP 10, PA 1, RA 2, TA 10.
        assert_eq!(mmfr_read(1, 2), Some(0x4000_0000 | 0x2000_0000 | 1 << 23 | 2 << 18 | 0x2_0000));
    }

    #[test]
    fn mii_write_frame_carries_data() {
        let w = mmfr_write(0x1F, 0x1F, 0xABCD).unwrap();
        assert_eq!(w & 0xFFFF, 0xABCD);
        assert_eq!(get_field(w, 28, 2), MMFR_OP_WRITE);
        assert_eq!(get_field(w, 23, 5), 0x1F);
    }

    #[test]
    fn phy_and_register_ranges() {
        assert_eq!(mmfr_read(32, 0), None);
        assert_eq!(mmfr_write(0, 32, 0), None);
    }

    #[test]
    fn mac_address_octets() {
        let mac = [0x00, 0x11, 0x22, 0x33, 0x44, 0x55];
        assert_eq!(palr_value(mac), 0x0011_2233);
        assert_eq!(paur_value(mac), 0x4455_0000);
    }

    #[test]
    fn ring_must_be_aligned() {
        assert_eq!(ring_value(0x40), Some(0x40));
        assert_eq!(ring_value(0x44), None);
    }
}
