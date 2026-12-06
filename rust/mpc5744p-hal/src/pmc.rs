//! Power management controller (PMC, SVD block `PMC`): the voltage and
//! temperature detectors and their events.
//!
//! The SVD gives the PMC's event registers by group:
//!
//! - the voltage detectors VD3 (core), VD4 and VD6: `ESR_0` (event status),
//!   `REE_0` (reset enable), `RES_0` (reset event status) and `IER` (the
//!   interrupt enables, with `IE_EN` as the master enable), and `RSSR` (the
//!   reset status of the detectors);
//! - the temperature sensors TS0 and TS1: `ESR_TD`, `REE_TD`, `RES_TD`,
//!   `CTL_TD`;
//! - `FIR`, the fault flags of the low voltage, high voltage, temperature and
//!   self-test detectors.
//!
//! Status flags are cleared by writing 1, which the driver does with a plain
//! write of the mask, so no other flag is touched.
//!
//! # Safety assumptions
//!
//! - A voltage event that is not enabled in `REE_0` does not reset the
//!   device, and one not enabled in `IER` raises no interrupt. The
//!   application enables the reactions its safety concept needs.
//! - The detectors' thresholds and the regulator settings (`PMCSR`,
//!   `PMCCR`, `VD_UTST`) are not changed by this driver: they belong to the
//!   start-up sequence, which the reference manual defines.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time. The
//! detectors have not been exercised on a board from this crate.

use crate::pac;

/// `ESR_0`, `REE_0`, `RES_0` and `IER` bits of the core supply detector VD3.
pub const VD3_C: u32 = 1 << 3;
/// `ESR_0` bit of the VD3 high (`VD3_H`).
pub const VD3_H: u32 = 1 << 4;
/// `ESR_0` bit of the VD4 (`VD4_C`).
pub const VD4_C: u32 = 1 << 7;
/// `ESR_0` bit of the VD6 (`VD6_C`).
pub const VD6_C: u32 = 1 << 10;
/// `ESR_0` bit of the VD6 fault (`VD6_F`).
pub const VD6_F: u32 = 1 << 11;
/// `ESR_0` bit of the VD6 interrupt monitor (`VD6_IM`).
pub const VD6_IM: u32 = 1 << 12;
/// `ESR_0` bit of the VD6 ADC monitor (`VD6_ADC`).
pub const VD6_ADC: u32 = 1 << 13;
/// `ESR_0` bit of the VD6 output (`VD6_O`).
pub const VD6_O: u32 = 1 << 14;

/// The voltage event bits of `ESR_0`, `REE_0`, `RES_0` and `IER`.
pub const VOLTAGE_EVENTS: u32 = VD3_C | VD3_H | VD4_C | VD6_C | VD6_F | VD6_IM | VD6_ADC | VD6_O;

/// `RSSR` bit of VD3 reset (`VD3`).
pub const RSSR_VD3: u32 = 1 << 3;
/// `RSSR` bit of VD4 reset (`VD4`).
pub const RSSR_VD4: u32 = 1 << 4;
/// `RSSR` bit of VD6 reset (`VD6`).
pub const RSSR_VD6: u32 = 1 << 6;

/// `IER.IE_EN`: the master enable of the PMC interrupts.
pub const IE_EN: u32 = 1 << 31;

// The SVD positions, checked at compile time: VD3_C@3, VD4_C@7, VD6_O@14,
// IE_EN@31.
const _: () = assert!(VD3_C == 0x8 && VD4_C == 0x80 && VD6_O == 0x4000);
const _: () = assert!(VOLTAGE_EVENTS == 0x7C98);
const _: () = assert!(IE_EN == 0x8000_0000);

/// The PMC driver.
pub struct Pmc {
    pmc: pac::Pmc,
}

impl Pmc {
    /// Takes the PMC. Its settings are left as they are.
    pub fn new(pmc: pac::Pmc) -> Self {
        Self { pmc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::pmc::RegisterBlock {
        &self.pmc
    }

    /// Releases the PMC.
    pub fn free(self) -> pac::Pmc {
        self.pmc
    }

    /// The voltage events that are set (`ESR_0`, masked with
    /// [`VOLTAGE_EVENTS`]).
    pub fn voltage_events(&self) -> u32 {
        self.pmc.esr_0().read().bits() & VOLTAGE_EVENTS
    }

    /// Clears the voltage events that are set in `mask` (`ESR_0`, write 1 to
    /// clear).
    pub fn clear_voltage_events(&mut self, mask: u32) {
        self.pmc.esr_0().write(|w| w.set(mask & VOLTAGE_EVENTS));
    }

    /// Sets the reset enable of the voltage events in `mask` (`REE_0`), or
    /// clears it.
    pub fn set_voltage_reset(&mut self, mask: u32, on: bool) {
        self.pmc.ree_0().modify(|r, w| {
            let m = mask & VOLTAGE_EVENTS;
            w.set(if on { r.bits() | m } else { r.bits() & !m })
        });
    }

    /// Sets the interrupt enable of the voltage events in `mask` (`IER`).
    pub fn set_voltage_interrupt(&mut self, mask: u32, on: bool) {
        self.pmc.ier().modify(|r, w| {
            let m = mask & VOLTAGE_EVENTS;
            w.set(if on { r.bits() | m } else { r.bits() & !m })
        });
    }

    /// Sets or clears the PMC interrupt master enable (`IER.IE_EN`).
    pub fn set_interrupt_master(&mut self, on: bool) {
        self.pmc.ier().modify(|r, w| w.set(if on { r.bits() | IE_EN } else { r.bits() & !IE_EN }));
    }

    /// The detectors that reset the device since the flags were cleared
    /// (`RSSR`).
    pub fn reset_status(&self) -> u32 {
        self.pmc.rssr().read().bits()
    }

    /// Clears the reset flags in `mask` (`RSSR`, write 1 to clear).
    pub fn clear_reset_status(&mut self, mask: u32) {
        self.pmc.rssr().write(|w| w.set(mask & (RSSR_VD3 | RSSR_VD4 | RSSR_VD6)));
    }

    /// The fault flags (`FIR`: bit 0 low voltage, 1 high voltage, 2
    /// temperature, 3 self-test).
    pub fn fault_flags(&self) -> u32 {
        self.pmc.fir().read().bits() & 0xF
    }

    /// The temperature sensor events (`ESR_TD`).
    pub fn temperature_events(&self) -> u32 {
        self.pmc.esr_td().read().bits()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn groups_do_not_overlap_the_wrong_bits() {
        assert_eq!(VD6_C & VD6_F, 0);
        assert_eq!(RSSR_VD3 | RSSR_VD4 | RSSR_VD6, 0x58);
        assert_eq!(VOLTAGE_EVENTS & IE_EN, 0);
    }
}
