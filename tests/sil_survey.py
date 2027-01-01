#!/usr/bin/env python3
"""Run one MPC5744P image on e200-rs and record what it does at the pins.

The survey runner behind the ``SIL.md`` reports of the examples. It starts
the board with ``tests/e200_board.py`` and records, in virtual time:

- every change of the LEDs and of the pins named with ``--pins``;
- what the program writes to LINFlexD_1 (PD9, the UART of the examples);
- the CAN frames FlexCAN_0 sends, and the frames the stimulus sends to it;
- variables in the SRAM at the end of the run (``--read``);
- why the emulator stopped, if it did: it stops at every register or
  feature that it does not model, so a run to the end used none.

The default stimulus turns the potentiometer and presses both buttons, see
STIMULUS. Another one is JSON: ``{"steps": [{"t_ms": T, "pot": COUNTS},
{"t_ms": T, "press": "SW1"}, {"t_ms": T, "release": "SW1"},
{"t_ms": T, "can": [ID, "hexdata"]}]}``.

Usage::

    sil_survey.py --elf IMAGE.elf --ms 3000 --out RESULT.json \\
        [--pins PA4,PA5] [--wire J2-1=J2-3] [--read SYMBOL] \\
        [--key 500=1] [--signal J5-3=1000] [--pulse NMI_B=1500] \\
        [--stimulus FILE] [--full] [--frame TRACE.parquet]

``--full`` keeps the whole trace in the record; ``--frame`` also saves it as a
pandas DataFrame (one row per edge, CAN frame, UART byte and stimulus step).
A pin with a fast clock on it needs a short run and a short ``--step-us``.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path
from typing import Any

from e200_board import CAN_FRAME, MS, Board
from e200_sil import HIGH, LOW

LEDS = ("LED_RED", "LED_GREEN", "LED_BLUE")
STIMULUS: list[dict[str, Any]] = [
    {"t_ms": 0, "pot": 0},
    {"t_ms": 1000, "press": "SW1"}, {"t_ms": 1200, "release": "SW1"},
    {"t_ms": 1400, "press": "SW2"}, {"t_ms": 1600, "release": "SW2"},
    {"t_ms": 1800, "pot": 4095},
    {"t_ms": 2000, "can": [0x123, "0102030405060708"]},
    {"t_ms": 2200, "pot": 2048},
]


def variable(nm: str, elf: Path, name: str) -> tuple[int, int]:
    """Address and size of a variable, from the symbol table."""
    out = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True,
                         check=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] == name:
            return int(parts[0], 16), int(parts[1], 16)
    raise SystemExit(f"{elf} has no variable {name}")


def apply(board: Board, step: dict[str, Any]) -> None:
    """Do one step of the stimulus."""
    if "pot" in step:
        board.pot(step["pot"])
    elif "press" in step:
        board.button(step["press"], True)
    elif "release" in step:
        board.button(step["release"], False)
    elif "can" in step:
        can_id, data = step["can"]
        raw = bytes.fromhex(data)
        board.can.send(CAN_FRAME.pack(can_id, len(raw), raw.ljust(8, b"\0")))
    else:
        raise SystemExit(f"unknown step {step}")


def press_keys(board: Board, keys: list[str], baud: int) -> None:
    """Send characters to LINFlexD_1 on PD12, as a terminal does, 8N1."""
    points = [(0, HIGH)]
    for key in keys:
        ms, _, char = key.partition("=")
        for i, bit in enumerate([0] + [ord(char) >> n & 1 for n in range(8)] + [1]):
            points.append((int(ms) * MS + round(i * 1e12 / baud), HIGH if bit else LOW))
    board.sim.wave({"dut.PD12": points}, source="terminal")


def run(args: argparse.Namespace) -> dict[str, Any]:
    """Run the image and collect the record."""
    steps = sorted(json.loads(Path(args.stimulus).read_text())["steps"] if args.stimulus
                   else STIMULUS, key=lambda s: s["t_ms"])
    pins = [p for p in args.pins.split(",") if p]
    rec: dict[str, Any] = {"elf": str(args.elf), "ms": args.ms, "stimulus": steps,
                           "pins": pins, "wires": args.wire, "keys": args.key,
                           "signals": args.signal, "pulses": args.pulse,
                           "boot": args.boot, "step_us": args.step_us, "stop": None}
    wall = time.monotonic()
    with Board(args.elf, step=args.step_us * 1_000_000, uart=("PD9", args.baud),
               args=("--boot", args.boot)) as board:
        for i, wire in enumerate(args.wire):
            board.sim.connect(f"wire{i}", ["dut." + p for p in wire.split("=")])
        if args.key:
            press_keys(board, args.key, args.baud)
        for signal in args.signal:
            pin, _, period = signal.partition("=")
            half = round(float(period) * 500_000)
            board.sim.wave({"dut." + pin: [(i * half, LOW if i % 2 else HIGH)
                                           for i in range(args.ms * MS // half)]}, source=pin)
        for pulse in args.pulse:
            pin, _, ms = pulse.partition("=")
            board.sim.wave({"dut." + pin: [(0, HIGH), (int(ms) * MS, LOW),
                                           ((int(ms) + 5) * MS, HIGH)]}, source=pin)
        board.watch(*LEDS, *pins)
        try:
            for step in steps:
                if step["t_ms"] < args.ms:
                    board.run(step["t_ms"] * MS - board.time)
                    apply(board, step)
            board.run(args.ms * MS - board.time)
        except RuntimeError as err:
            rec["stop"] = str(err)
        rec["end_ms"] = board.time / MS
        rec["memory"] = {} if rec["stop"] else {
            name: board.read(*variable(args.nm, args.elf, name)).hex() for name in args.read}
    rec["wall_s"] = round(time.monotonic() - wall, 1)

    edges = {p: [(t / MS, level) for t, level in v] for p, v in board.edges.items()
             if p not in LEDS}
    edges.update({p: [(t / MS, level) for t, level in board.led_edges(p)] for p in LEDS})
    frames = []
    for when, raw in board.can.frames:
        can_id, dlc, data = CAN_FRAME.unpack(raw)
        frames.append({"t_ms": when / MS, "dir": "rx", "id": f"0x{can_id & 0x1FFFFFFF:x}",
                       "data": data[:dlc].hex()})
    rec["edges"] = {p: {"count": len(v), "first": v[:12], "last": v[-4:]}
                    for p, v in edges.items()}
    rec["uart"] = {"bytes": len(board.uart.data), "text": board.uart.text}
    rec["can"] = {"ids": dict(Counter(f["id"] for f in frames)),
                  "first": frames[:20], "last": frames[-6:]}
    if args.full or args.frame:
        rec["trace"] = {"edges": edges, "can": frames, "uart": board.uart.data.hex(),
                        "uart_ms": [t / MS for t in board.uart.times]}
    return rec


def trace_frame(rec: dict[str, Any]) -> Any:
    """The run's trace as a pandas DataFrame, one row per event, by time."""
    import pandas as pd  # optional dependency, only for --frame
    rows: list[dict[str, Any]] = []
    trace = rec["trace"]
    for pin, changes in trace["edges"].items():
        rows += [{"t_ms": t, "kind": "edge", "source": pin, "value": level}
                 for t, level in changes]
    rows += [{"t_ms": f["t_ms"], "kind": "can", "source": f["dir"],
              "can_id": int(f["id"], 16), "data": f["data"]} for f in trace["can"]]
    for i, byte in enumerate(bytes.fromhex(trace["uart"])):
        rows.append({"t_ms": trace["uart_ms"][i], "kind": "uart", "source": "PD9",
                     "byte": i, "value": f"{byte:02x}"})
    for s in rec["stimulus"]:
        what = next(k for k in s if k != "t_ms")
        rows.append({"t_ms": float(s["t_ms"]), "kind": "stimulus", "source": what,
                     "value": json.dumps(s[what])})
    df = pd.DataFrame(rows, columns=["t_ms", "kind", "source", "value", "can_id", "data", "byte"])
    df = df.astype({"kind": "category", "source": "category", "can_id": "Int64",
                    "byte": "Int64"})
    df.attrs.update(elf=rec["elf"], ms=rec["ms"])
    return df.sort_values(["t_ms", "kind"], kind="stable", ignore_index=True)


def save_frame(df: Any, path: Path) -> None:
    """Write the frame; the suffix picks the format (.parquet, .csv, .pkl)."""
    if path.suffix == ".parquet":
        df.to_parquet(path, index=False)
    elif path.suffix == ".csv":
        df.to_csv(path, index=False)
    else:
        df.to_pickle(path)


def main() -> int:
    """Parse the arguments, run, write the record."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--elf", type=Path, required=True)
    ap.add_argument("--ms", type=int, default=3000, help="virtual time to run")
    ap.add_argument("--pins", default="", help="pins to record beside the LEDs: PA4,J1-5")
    ap.add_argument("--wire", action="append", default=[], metavar="PIN=PIN",
                    help="a jumper wire between pins")
    ap.add_argument("--key", action="append", default=[], metavar="MS=CHAR",
                    help="a character to send to LINFlexD_1 at this time")
    ap.add_argument("--signal", action="append", default=[], metavar="PIN=PERIOD_US",
                    help="a square wave into a pin")
    ap.add_argument("--pulse", action="append", default=[], metavar="PIN=MS",
                    help="hold a pin high, and low for 5 ms at this time")
    ap.add_argument("--boot", default="header", choices=("header", "entry"),
                    help="entry: start at the ELF entry point, for an image without boot header")
    ap.add_argument("--read", action="append", default=[], metavar="SYMBOL",
                    help="a variable in the SRAM to read at the end")
    ap.add_argument("--stimulus", help="JSON file, instead of the default stimulus")
    ap.add_argument("--baud", type=int, default=19200, help="of LINFlexD_1")
    ap.add_argument("--step-us", type=int, default=5000, help="how often edges are fetched")
    ap.add_argument("--nm", default="/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm")
    ap.add_argument("--out", required=True)
    ap.add_argument("--full", action="store_true",
                    help="keep every edge, CAN frame and UART byte in the record's 'trace'")
    ap.add_argument("--frame", type=Path,
                    help="also save the trace as a pandas DataFrame (.parquet, .csv, .pkl)")
    args = ap.parse_args()
    if args.frame and args.frame.suffix not in (".parquet", ".csv", ".pkl"):
        ap.error("--frame needs a .parquet, .csv or .pkl file name")
    rec = run(args)
    if args.frame:
        save_frame(trace_frame(rec), args.frame)
        if not args.full:
            del rec["trace"]
    Path(args.out).write_text(json.dumps(rec, indent=1))
    return 1 if rec["stop"] else 0


if __name__ == "__main__":
    sys.exit(main())
