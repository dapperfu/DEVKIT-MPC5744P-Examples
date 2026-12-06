//! The SMPU set-up of the DMA and SPI examples (`smpu.c`).

use hal::smpu::{Region, Smpu};

use crate::hal;

/// All of the 384 KiB SRAM, cache inhibited, for every bus master.
pub const SRAM: Region = Region { start: 0x4000_0000, end: 0x4005_FFFF, permissions: 0xFFFF_FFFF, cache_inhibit: true };
/// The large flash blocks, where the program is.
pub const FLASH: Region = Region { start: 0x0100_0000, end: 0x01FF_FFFF, permissions: 0xFFFF_FFFF, cache_inhibit: false };
/// The peripheral space.
pub const PERIPHERALS: Region =
    Region { start: 0xF800_0000, end: 0xFFFF_FFFF, permissions: 0xFFFF_FFFF, cache_inhibit: false };

/// The examples' `smpu_config()`: with the SMPU off, regions 0 to 2 are
/// [`SRAM`], [`FLASH`] and [`PERIPHERALS`]; then the SMPU is enabled. After
/// that, an access outside these regions faults.
pub fn smpu_config(smpu: &mut Smpu) {
    smpu.disable();
    smpu.set_region(0, &SRAM);
    smpu.set_region(1, &FLASH);
    smpu.set_region(2, &PERIPHERALS);
    smpu.enable();
}
