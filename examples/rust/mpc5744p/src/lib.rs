//! Peripheral access crate for the NXP MPC5744P.
//!
//! The register API is generated at build time by
//! [svd2rust](https://docs.rs/svd2rust) from `MPC5744P.svd`, which
//! `rust/tools/header2svd.py` generates from NXP's `MPC5744P.h` (rev 6.0.0),
//! the header of the C examples. Peripheral, register and field names keep the
//! header's spelling in svd2rust's case:
//!
//! | C (`MPC5744P.h`)                  | Rust (`mpc5744p`)                                  |
//! | --------------------------------- | -------------------------------------------------- |
//! | `SIUL2.MSCR[43].B.OBE = 1;`       | `siul2.mscr(43).modify(\|_, w\| w.obe().set_bit());` |
//! | `PIT_0.TIMER[0].LDVAL.R = n;`     | `pit.timer(0).ldval().write(\|w\| unsafe { w.bits(n) });` |
//! | `x = ADC_1.CDR[6].B.CDATA;`       | `let x = adc.cdr(6).read().cdata().bits();`         |
//! | `SPI_1.PUSHR.PUSHR.R = v;`        | `spi.pushr().pushr().write(\|w\| unsafe { w.bits(v) });` |
//!
//! Like `.B.FIELD = v` in C, `modify` reads the register, changes the field
//! and writes the whole register back. Write-1-to-clear flags therefore behave
//! as in the C examples.
//!
//! [`Interrupt`] lists the INTC sources by vector number (MPC5744P RM Table
//! 7-20). With the `rt` feature the crate also provides the INTC software
//! vector table, in which every source without a handler points at
//! `DefaultHandler`, and re-exports the `#[interrupt]` attribute of
//! `mpc5744p-rt`.

#![no_std]
#![allow(non_camel_case_types, non_snake_case, clippy::all)]
#![allow(rustdoc::broken_intra_doc_links, rustdoc::bare_urls)]

include!(concat!(env!("OUT_DIR"), "/pac.rs"));

mod interrupts;

pub use self::interrupts::*;
/// The source names of [`Interrupt`], for `#[interrupt]` handlers to check
/// their name against.
pub use self::Interrupt as interrupt;
#[cfg(feature = "rt")]
pub use mpc5744p_rt::interrupt;
