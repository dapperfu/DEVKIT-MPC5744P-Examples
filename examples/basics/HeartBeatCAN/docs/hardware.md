# Hardware

Board: DEVKIT-MPC5744P Rev E. Schematic SCH-29333 Rev. E1 (May 23, 2019). MCU manual: MPC5744PRM Rev. 6, plus MPC5744PRMAD Rev. 2.

## Clocks

`system160mhz()` runs the PLL at 160 MHz and the peripheral bridge at 40 MHz. STM_0 counts at the bridge clock (MPC5744PRM Rev. 6, 7.9.1, p. 225), so one 1 ms tick is 40000 counts.

`system160mhz()` does not program the motor-control clock or the ADC clock. After the mode transition, auxiliary clock 0 selects PLL0, divider 0 is 160 MHz for the eTimer, and divider 2 is 160 MHz / 5 for the ADC. The 20 kHz carrier is 8000 counts of that 160 MHz clock, which fits in the 16-bit eTimer counter.

PIT_0 is not given a peripheral clock. HBC-T011.

## LED

The RGB LED is active low (SCH-29333 Rev. E1 sheet 9).

| Colour | Pad | Use |
| --- | --- | --- |
| Red | PC11, MSCR[43] | GPIO, driven high (off) for the whole run |
| Green | PC12, MSCR[44] | eTimer_0 channel 5 |
| Blue | PC13, MSCR[45] | GPIO, driven high (off) for the whole run |

MPC5744PRMAD Rev. 2 Table 2-5, printed p. 45: MSCR[44] SSS `0001` is ETC5, eTimer_0 channel 5. FlexPWM is not an alternate function of this pad. The channel output is inverted (CTRL2[OPS]) so a larger duty makes the active-low LED brighter. The carrier interrupt is off. A duty of 8000 counts is clamped to 7999 so the two compares are not equal.

## Potentiometer

ADC_1 channel 6 on PE12 (MSCR[76] analog pad). The silkscreen `ADC_PB4` is not this channel. The converter is calibrated with a bounded spin, then used in one-shot mode. The end-of-chain interrupt notifies the pot task. The task waits at most 2 ms (HBC-T016). The span used for normalization is 0 to 4095. A zero span returns 1 Hz and records a fault. The breathing frequency is `1 + 9P` hertz, from 1 Hz to 10 Hz.

## CAN

FlexCAN_0, classical CAN, 500 kbit/s, 11-bit identifiers. The timing word `0x04DB0086` uses the 40 MHz oscillator: prescaler 5, 16 time quanta, sample point 75%. PB0 is TX (MSCR SSS 1). PB1 is RX (IMCR[32] SSS 2). Mailboxes 0 through 3 transmit identifiers `0x100`, `0x101`, `0x102`, and `0x103`. The lowest identifier is sent first when more than one mailbox is pending.

On a Rev E board the frames leave through the MC33FS6522 on the 12 V barrel jack, via J174 (SCH-29333 sheet 11). With no 12 V supply the bus has no acknowledge.

### Bus-off (HBC-T014)

`CTRL1[BOFFREC]` stays 0. The module leaves bus-off by itself after 128 sequences of 11 recessive bits (MPC5744PRM Rev. 6, 45.3.3). Software records `ESR1` and `ECR`. It does not submit a frame while `ESR1[FLTCONF]` reports bus-off. The counters keep their absolute deadlines, so the next attempt is the next deadline after the controller is back. Skipped frames are not burst.

An error interrupt masks itself. The next successful submit turns the mask back on, so a missing acknowledge cannot storm the core.
