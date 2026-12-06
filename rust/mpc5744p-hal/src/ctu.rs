//! Cross triggering unit (CTU_0 and CTU_1, SVD blocks `CTU_0` and `CTU_1`).
//!
//! The CTU routes trigger events from the timers and the ADC to the ADC
//! conversions, with a trigger generator (`TGSCR`, `TGSCRR`, `TGSCCR`) that
//! produces the trigger timing. `THCR1` and `THCR2` hold, for each of the
//! eight triggers `T0` to `T7`, the enables of its ADC conversion (`ADCE`),
//! of the trigger to the other triggers (`T1E` to `T4E`), of the ETimer
//! (`ETE`) and of the event (`E`). `CR` holds the global run enables,
//! `IR` the interrupt enables and `IFR` the interrupt flags.
//!
//! This driver encodes the trigger-routing bits, the trigger generator
//! control, the interrupt enables and flags, and the global run bits. The
//! FIFO (`FR`, `FL`, `FCR`, `FST`, `FTH`, `FDCR`), the channel configuration
//! (`A`, `B`, `C`), the conversion list (`CLCR1`, `CLCR2`), the error
//! reporting (`EFR`, `DFR`, `EXPAR`, `EXPBR`) and the list registers are not
//! encoded here; they are reachable through [`Ctu::regs`]. The C examples do
//! not use the CTU, so there is no C reference.
//!
//! # Safety assumptions
//!
//! - A trigger that is not routed does not start its conversion. The
//!   application routes the triggers its timing needs and leaves the others
//!   disabled.
//! - [`Ctu::set_trigger_field`] changes the routing while the CTU may be
//!   running; the application disables the global run (`CR.GRE`) first when
//!   the routing must not change mid-sequence.
//! - Interrupt flags are cleared only for the bits the caller names.
//!
//! # Verification status
//!
//! The bit positions are checked against the SVD and at compile time, and
//! the field-to-bit mapping is checked by host tests. The unit has not been
//! run on a board from this crate.

use crate::bits::{set_field, with_bit, with_mask};
use crate::pac;
use core::ops::Deref;

/// A CTU instance (CTU_0 and CTU_1 share the register layout).
pub trait Instance: Deref<Target = pac::ctu_0::RegisterBlock> {}
impl Instance for pac::Ctu0 {}
impl Instance for pac::Ctu1 {}

/// The number of triggers (`T0` to `T7`).
pub const TRIGGERS: u8 = 8;

/// `CR.GRE`: the global run enable.
pub const CR_GRE: u32 = 1 << 1;
/// `CR.CTU_ODIS`: disable the CTU output.
pub const CR_CTU_ODIS: u32 = 1 << 6;

/// `IR.IEE`: the event interrupt enable.
pub const IR_IEE: u32 = 1 << 0;
/// `IR.MRS_IE`: the MRS interrupt enable.
pub const IR_MRS_IE: u32 = 1 << 1;

/// `IFR.MRS_I`: the MRS interrupt flag.
pub const IFR_MRS_I: u32 = 1 << 0;
/// `IFR.ADC_I`: the ADC interrupt flag.
pub const IFR_ADC_I: u32 = 1 << 9;

/// A field of the trigger routing of one trigger (`THCR1` or `THCR2`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TriggerField {
    /// The ADC conversion of the trigger (`ADCE`).
    Adc,
    /// Route to trigger 1 (`T1E`).
    ToT1,
    /// Route to trigger 2 (`T2E`).
    ToT2,
    /// Route to trigger 3 (`T3E`).
    ToT3,
    /// Route to trigger 4 (`T4E`).
    ToT4,
    /// Route to the ETimer (`ETE`).
    ToEtimer,
    /// The event (`E`).
    Event,
}

/// The bit of a trigger field: which of `THCR1` (`false`) or `THCR2`
/// (`true`), and the bit position in that register. Triggers 0 to 3 are in
/// `THCR1`, triggers 4 to 7 in `THCR2`, each trigger takes 8 bits.
pub const fn trigger_bit(trigger: u8, field: TriggerField) -> Option<(bool, u32)> {
    if trigger >= TRIGGERS {
        return None;
    }
    let second = trigger >= 4;
    let base = 8 * (trigger as u32 % 4);
    let offset = match field {
        TriggerField::Adc => 0,
        TriggerField::ToT1 => 1,
        TriggerField::ToT2 => 2,
        TriggerField::ToT3 => 3,
        TriggerField::ToT4 => 4,
        TriggerField::ToEtimer => 5,
        TriggerField::Event => 6,
    };
    Some((second, base + offset))
}

/// The `IR` bit of the interrupt enable of trigger `trigger` (`T0_IE` at 8).
pub const fn trigger_interrupt_bit(trigger: u8) -> Option<u32> {
    if trigger < TRIGGERS { Some(8 + trigger as u32) } else { None }
}

/// The `IFR` bit of the interrupt flag of trigger `trigger` (`T0_I` at 1).
pub const fn trigger_flag_bit(trigger: u8) -> Option<u32> {
    if trigger < TRIGGERS { Some(1 + trigger as u32) } else { None }
}

/// The `TGSCR` value: `TGS_M` 0, `MRS_SM` 5:1, `PRES` 7:6, `ET_TM` 8.
/// `None` if a field does not fit.
pub const fn tgscr_value(tgs_master: bool, mrs_sm: u8, prescaler: u8, et_tm: bool) -> Option<u32> {
    let w = with_bit(0, 0, tgs_master);
    let w = match set_field(w, 1, 5, mrs_sm as u32) {
        Some(w) => w,
        None => return None,
    };
    let w = match set_field(w, 6, 2, prescaler as u32) {
        Some(w) => w,
        None => return None,
    };
    Some(with_bit(w, 8, et_tm))
}

// The SVD positions, checked at compile time.
const _: () = assert!(CR_GRE == 2 && CR_CTU_ODIS == 0x40);
const _: () = assert!(IFR_ADC_I == 0x200 && IFR_MRS_I == 1);
const _: () = assert!(matches!(trigger_bit(0, TriggerField::Adc), Some((false, 0))));
const _: () = assert!(matches!(trigger_bit(5, TriggerField::Event), Some((true, 14))));
const _: () = assert!(matches!(tgscr_value(true, 0, 0, false), Some(1)));

/// Errors of the CTU driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The trigger number is not below 8.
    TriggerOutOfRange,
    /// A field of the trigger generator does not fit its bits.
    FieldOutOfRange,
}

/// The cross triggering unit driver.
pub struct Ctu<C> {
    ctu: C,
}

impl<C: Instance> Ctu<C> {
    /// Takes a CTU. Its settings are left as they are.
    pub fn new(ctu: C) -> Self {
        Self { ctu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::ctu_0::RegisterBlock {
        &self.ctu
    }

    /// Releases the CTU.
    pub fn free(self) -> C {
        self.ctu
    }

    /// Sets (`on` = true) or clears a routing field of trigger `trigger`
    /// (`THCR1` or `THCR2`), keeping the other fields.
    pub fn set_trigger_field(&mut self, trigger: u8, field: TriggerField, on: bool) -> Result<(), Error> {
        let (second, bit) = trigger_bit(trigger, field).ok_or(Error::TriggerOutOfRange)?;
        let mask = 1u32 << bit;
        if second {
            self.ctu.thcr2().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        } else {
            self.ctu.thcr1().modify(|r, w| w.set(with_mask(r.bits(), mask, on)));
        }
        Ok(())
    }

    /// Writes the trigger generator control (`TGSCR`). The value is the one
    /// [`tgscr_value`] encodes.
    pub fn set_trigger_generator(&mut self, tgs_master: bool, mrs_sm: u8, prescaler: u8, et_tm: bool) -> Result<(), Error> {
        let v = tgscr_value(tgs_master, mrs_sm, prescaler, et_tm).ok_or(Error::FieldOutOfRange)?;
        self.ctu.tgscr().write(|w| w.set(v as u16));
        Ok(())
    }

    /// Sets or clears the global run enable (`CR.GRE`), keeping the other bits.
    pub fn set_global_run(&mut self, on: bool) {
        self.ctu.cr().modify(|r, w| w.set(with_mask(u32::from(r.bits()), CR_GRE, on) as u16));
    }

    /// Sets or clears the interrupt enable of trigger `trigger` (`IR`).
    pub fn set_trigger_interrupt(&mut self, trigger: u8, on: bool) -> Result<(), Error> {
        let bit = trigger_interrupt_bit(trigger).ok_or(Error::TriggerOutOfRange)?;
        self.ctu.ir().modify(|r, w| w.set(with_bit(u32::from(r.bits()), bit, on) as u16));
        Ok(())
    }

    /// The interrupt flags that are set (`IFR`).
    pub fn interrupt_flags(&self) -> u32 {
        u32::from(self.ctu.ifr().read().bits())
    }

    /// Clears the interrupt flags in `mask` (`IFR`, write 1 to clear).
    pub fn clear_interrupt_flags(&mut self, mask: u32) {
        self.ctu.ifr().write(|w| w.set(mask as u16));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn trigger_fields_map_to_the_right_register() {
        assert_eq!(trigger_bit(0, TriggerField::Adc), Some((false, 0)));
        assert_eq!(trigger_bit(1, TriggerField::Adc), Some((false, 8)));
        assert_eq!(trigger_bit(3, TriggerField::Event), Some((false, 30)));
        assert_eq!(trigger_bit(4, TriggerField::Adc), Some((true, 0)));
        assert_eq!(trigger_bit(7, TriggerField::ToEtimer), Some((true, 29)));
        assert_eq!(trigger_bit(8, TriggerField::Adc), None);
    }

    #[test]
    fn interrupt_and_flag_bits() {
        assert_eq!(trigger_interrupt_bit(0), Some(8));
        assert_eq!(trigger_interrupt_bit(7), Some(15));
        assert_eq!(trigger_flag_bit(0), Some(1));
        assert_eq!(trigger_flag_bit(7), Some(8));
    }

    #[test]
    fn tgscr_fields() {
        assert_eq!(tgscr_value(false, 0x1F, 3, true), Some(0x1F << 1 | 3 << 6 | 0x100));
        assert_eq!(tgscr_value(false, 0x20, 0, false), None, "MRS_SM is 5 bits");
        assert_eq!(tgscr_value(false, 0, 4, false), None, "PRES is 2 bits");
    }
}
