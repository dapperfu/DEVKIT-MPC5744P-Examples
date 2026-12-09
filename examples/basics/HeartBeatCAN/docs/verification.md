# Verification

No ASIL was assigned. Nothing in this directory is an ISO 26262 compliance claim. FreeRTOS V11.2.0 is unqualified third-party software.

## Host

`make unit-test` builds four C89 programs and runs them.

| Program | Covers |
| --- | --- |
| `tests/test_timebase` | STM arm, wrap, compare-write race, wake at tick N and not at N-1 (HBC-T011, HBC-T012, HBC-T013, HBC-T016) |
| `tests/test_heartbeat` | initial values, little-endian layout, steps, rollover, one frame when a period is missed, not before the deadline (HBC-T001 through HBC-T006, HBC-T013) |
| `tests/test_led` | 1 Hz and 10 Hz endpoints, zero span, raised-cosine ends, phase over a half second and a full second, phase kept when the frequency changes (HBC-T007, HBC-T008, HBC-T009) |
| `tests/test_diag` | min, max, mean, second moment, window percentile (HBC-T005) |

`make dbc-test` checks that `HeartBeatCAN.dbc` names identifiers 0x100 through 0x103, little-endian signals (`@1+`), the DLC values, and the cycle times.

`make tool-test` runs `tools/validate_heartbeat.py` on `tests/fixtures/good.log` and expects `tests/fixtures/bad_endian.log` to fail. The tool reads a log file or a SocketCAN interface that is already up. It does not call sudo and it does not configure the interface.

`make` with the default LLVM toolchain and `make TOOLCHAIN=gcc` both link. The image is rejected if an allocator or a FreeRTOS heap object is present (HBC-T010).

The tick-advance contract is checked on the host in `test_timebase`. `xTaskAdvanceTicks` in the forked `tasks.c` is the implementation of that contract. The host test does not link the kernel.

## SIL

`make sil-test` prints **BLOCKED** and exits 0 so a script can record the status. The exit code is not a functional pass.

- STM_0 is unimplemented (`SIL_BLOCKING.md` B3). The image waits on STM_0, so the guest cannot run the scheduler. There is no second image that swaps in PIT.
- eTimer_0 is unimplemented (`SIL_BLOCKING.md` B4), so the PWM carrier cannot be checked.

QEMU models PIT, FlexCAN_0, ADC_1, and GPIO. That does not help an image whose time base is STM_0. SIL jitter is not hardware jitter.

HBC-T011 on the host is the arming test plus vector 226 pointing at `dummy`, and PIT_0 being left without a clock. It is **NOT VERIFIED** on a board here.

## Hardware

HBC-T007, HBC-T008, HBC-T009, HBC-T014, and HBC-T015 on real pins and a real bus are **NOT VERIFIED**. No DEVKIT-MPC5744P Rev E was run for this tree.

A later board run, with the 12 V supply connected so the transceiver can acknowledge:

```
ip link set can0 up type can bitrate 500000
candump -l can0
python3 tools/validate_heartbeat.py candump-*.log
```

`ip link` is an operator command. `validate_heartbeat.py` does not run it. On a live interface that is already up:

```
python3 tools/validate_heartbeat.py can0 --seconds 5
```

The 10 us release target, the mean frequency error, and the missed-deadline count stay engineering targets until that log exists. Read `hbc_diag` from a debugger for the on-target stamps. Do not treat a QEMU log as that measurement.
