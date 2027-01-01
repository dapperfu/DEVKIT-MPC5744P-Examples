# XCP: one client, two servers

ECM1 and ECM2 are two XCP-on-CAN servers for two DEVKIT-MPC5744P boards on
one CAN bus. One XCP client (for example `xcp-client` of xcp-tooling) connects
to both at once, measures a periodic signal from each and calibrates it while
the programs run.

| | ECM1 | ECM2 |
|---|---|---|
| Signal | sine wave, `sineSignal` | square wave, `squareSignal` |
| XCP command ID (client to board, CRO) | `0x7E0` | `0x7E2` |
| XCP response/DAQ ID (board to client, DTO) | `0x7E1` | `0x7E3` |
| CAN database | `ECM1/ECM1.dbc` | `ECM2/ECM2.dbc` |
| Station ID (`GET_ID`) | `ECM1` | `ECM2` |
| LED | green while the sine is above its offset | blue while the square is high |

Each board has its own pair of CAN identifiers, so the two servers never answer
each other's commands. Both use MAX_CTO = MAX_DTO = 8 (classic CAN), Motorola
(big-endian) byte order.

## Common to both

- **Clock:** 160 MHz system clock from the PLL, 40 MHz crystal reference
  (`system160mhz()` in `src/mode_entry.c`).
- **CAN:** FlexCAN_0 (PB0 TX, PB1 RX) on the board's transceiver, connector
  P5 (CAN_0): P5-01 CANH, P5-02 CANL, P5-04 GND. 500 kbit/s, standard
  11-bit identifiers. Terminate the bus at both ends.
- **Signal task:** FreeRTOS task `signal`, every 50 ms. It computes the
  wave, then samples the DAQ lists of the XCP event `50ms`, the only event
  channel.
- **XCP server:** FreeRTOS task `xcp`, highest priority. It blocks on the
  CAN receive queue and answers each command as soon as its frame arrives.
  This replies faster than a 1 ms polling task would and uses no CPU while
  the bus is quiet. The FreeRTOS tick is 1 ms; the DAQ timestamp has 1 ms
  resolution in 1 us units.
- **Tickless FreeRTOS:** `configUSE_TICKLESS_IDLE 1`. When no task is ready,
  the idle task stretches the PIT_0 tick over the idle time (up to 50 ms
  here, until the next signal run) and the core waits (`wait`) for an
  interrupt; a CAN frame wakes it at once. The tick count is then corrected
  (`vPortSuppressTicksAndSleep` in `FreeRTOS/portable/GCC/MPC5744P/port.c`).
- **Memory access:** RAM read/write, flash read only.

## ECM1: sine wave

```
sineSignal = sineOffset + sineAmplitude * sin(2 pi * sineFrequency * t)
```

| Calibration (CHARACTERISTIC) | Type | Default | Unit |
|---|---|---|---|
| `sineAmplitude` | float32 | 1.0 | signal units, peak |
| `sineFrequency` | float32 | 0.5 | Hz |
| `sineOffset` | float32 | 0.0 | signal units, DC offset |

| Measurement (event `50ms`) | Type | Meaning |
|---|---|---|
| `sineSignal` | float32 | the wave |
| `sinePhase` | float32 | 0..1, position in the period |

## ECM2: square wave

```
squareSignal = squareOffset + squareAmplitude   for the first squareDutyCycle % of each period
             = squareOffset - squareAmplitude   for the rest
```

| Calibration (CHARACTERISTIC) | Type | Default | Unit |
|---|---|---|---|
| `squareAmplitude` | float32 | 1.0 | signal units, half of peak to peak |
| `squareFrequency` | float32 | 0.5 | Hz |
| `squareOffset` | float32 | 0.0 | signal units, DC offset |
| `squareDutyCycle` | float32 | 50.0 | % of the period at the high level |

| Measurement (event `50ms`) | Type | Meaning |
|---|---|---|
| `squareSignal` | float32 | the wave |
| `squarePhase` | float32 | 0..1, position in the period |

Calibration values are in RAM: a reset restores the defaults. A frequency of 0
holds the wave at its current phase. The signal is sampled every 50 ms, so
frequencies above 10 Hz (the Nyquist limit) alias.

## Build

```bash
make
```

This builds ECM1 and ECM2 (clang by default, `TOOLCHAIN=gcc` for NXP GCC) and
copies `ECM1.elf`, `ECM1.a2l`, `ECM2.elf` and `ECM2.a2l` to `build/`.
`make gather` copies them without building; `make clean` cleans both
projects and removes `build/`. Writing the A2L files needs `xcp-a2l` on the
PATH (or `XCP_A2L=/path/to/xcp-a2l`).

Each project directory also holds the committed `.elf`, `.map`, `.hex` and
`.a2l` of one default build, so a board can be programmed and measured
without a compiler.

## Connect the client

The A2L files carry no CAN settings. Configure one connection per board:

| Connection | Bitrate | Client sends | Client receives | A2L |
|---|---|---|---|---|
| ECM1 | 500 kbit/s | `0x7E0` | `0x7E1` | `build/ECM1.a2l` |
| ECM2 | 500 kbit/s | `0x7E2` | `0x7E3` | `build/ECM2.a2l` |

Then, for each connection: `CONNECT`, set up a DAQ list with
`sineSignal` (ECM1) or `squareSignal` (ECM2) on event `50ms`, start it, and
plot both signals side by side. Changing a calibration (for example
`squareDutyCycle = 25`) changes the plotted wave within one 50 ms period.

## Test on e200-rs with pyxcp

`tests/test_xcp_ecm.py` starts **two emulated boards** (e200-rs), one per
ECM, on one SocketCAN interface, connects a pyxcp master to each, checks the
station IDs and default calibrations, calibrates both, records a 10 s DAQ of
both signals at once and checks the sine against its formula and the square's
duty cycle. The notebooks `tests/xcp_ecm1_sine.ipynb` and
`tests/xcp_ecm2_square.ipynb` do the same 10 s measurement of both ECMs and plot
it, one notebook per ECM.

```bash
sudo ip link add vcan0 type vcan && sudo ip link set vcan0 up
python3 -m venv tests/.venv && tests/.venv/bin/pip install -r tests/requirements-xcp.txt
tests/.venv/bin/python -m pytest tests/test_xcp_ecm.py
```

`e200-sim` (<https://github.com/dapperfu/e200-emu-rs>) has to be in `PATH`, or
`E200_SIM` names it. It keeps to real time here. `XCP_CAN_IF` names the CAN
interface (default `vcan0`), and `XCP_ELF_DIR` a directory with other ELF and
A2L files (for example `build/`). Open the notebooks with the `tests/.venv`
kernel. The shared code is `tests/xcp_ecm.py`.
