//! The DSPI loop-back wiring of the SPI examples.
//!
//! The SPI and SPI_DMA examples connect DSPI_1 (master) to DSPI_2 (slave)
//! with jumpers on the DEVKIT headers:
//!
//! | Signal | DSPI_1 master | DSPI_2 slave |
//! | --- | --- | --- |
//! | SCK | PA6 (out) | PA0 (in) |
//! | SOUT -> SIN | PA7 (out) | PA2 (in) |
//! | SIN <- SOUT | PA8 (in) | PA1 (out) |
//! | CS0/SS | PA5 (out) | PA3 (in) |

use hal::gpio::{InputMux, PA0, PA1, PA2, PA3, PA5, PA6, PA7, PA8};

use crate::hal;

/// The pads of the loop-back.
pub struct LoopbackPins {
    /// DSPI_1 CS0.
    pub pa5: PA5,
    /// DSPI_1 SCK.
    pub pa6: PA6,
    /// DSPI_1 SOUT.
    pub pa7: PA7,
    /// DSPI_1 SIN.
    pub pa8: PA8,
    /// DSPI_2 SCK.
    pub pa0: PA0,
    /// DSPI_2 SOUT.
    pub pa1: PA1,
    /// DSPI_2 SIN.
    pub pa2: PA2,
    /// DSPI_2 SS.
    pub pa3: PA3,
}

/// The examples' `init_dspi_ports()`: DSPI_1 master outputs with full drive
/// strength and its input, then the DSPI_2 slave pads and inputs, in the C
/// order.
pub fn init_dspi_ports(pins: LoopbackPins, imcr: &mut InputMux) {
    // Master - DSPI_1
    let _sout = pins.pa7.into_alternate::<1>();
    let _sck = pins.pa6.into_alternate::<1>();
    let _sin = pins.pa8.into_input();
    imcr.select(44, 1);
    let _cs0 = pins.pa5.into_alternate::<1>();
    // Slave - DSPI_2: the clock is an input (SSS = 2, IBE = 1).
    let mut sck = pins.pa0;
    sck.modify_mscr(|w| w.sss().set(2));
    let _sck = sck.into_input();
    imcr.select(48, 1);
    let _sout = pins.pa1.into_alternate::<2>();
    let _sin = pins.pa2.into_input();
    imcr.select(47, 2);
    let _ss = pins.pa3.into_input();
    imcr.select(49, 1);
}
