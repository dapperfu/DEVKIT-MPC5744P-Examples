#!/usr/bin/env python3
"""Check a ``candump -L`` capture of the Heartbeat board against HB-ACC-001.

Implements the analysis of the physical hardware procedure
(docs/verification.md). The board's bus is captured on a Linux SocketCAN
interface::

    timeout 65s candump -L can0 > heartbeats.log
    analyze_candump.py heartbeats.log [--window 60] [--json result.json]

A ``-L`` line is ``(seconds.micro) can0 101#00000001``. The times are the
host's receive times: they include bus arbitration, transmission and
host latency, so they measure physical CAN timing, not RTOS release
timing.

The window is half open and aligned like the SIL tests': it starts at the
second ``Heartbeat_U8_Dec`` frame (a release common to all four
messages) less half a U32 period, and lasts ``--window`` seconds.
Exit status 0 when every check passes.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any

# id: (name, dlc, bits, step, period s, initial value)
MESSAGES: dict[int, tuple[str, int, int, int, float, int]] = {
    0x101: ("Heartbeat_U32_Inc", 4, 32, +1, 0.010, 0),
    0x102: ("Heartbeat_U16_Inc", 2, 16, +1, 0.100, 0),
    0x104: ("Heartbeat_U8_Inc", 1, 8, +1, 1.000, 0),
    0x105: ("Heartbeat_U8_Dec", 1, 8, -1, 2.000, 255),
}

LINE = re.compile(r"^\((\d+\.\d+)\)\s+(\S+)\s+([0-9A-Fa-f]+)#([0-9A-Fa-f]*)\s*$")


@dataclass(frozen=True)
class Frame:
    """One captured frame.

    Attributes
    ----------
    t : float
        Receive time, s.
    can_id : int
        Identifier.
    data : bytes
        Payload.
    """

    t: float
    can_id: int
    data: bytes


def parse(text: str) -> list[Frame]:
    """Parse ``candump -L`` lines; others are ignored.

    Parameters
    ----------
    text : str
        The log.

    Returns
    -------
    list[Frame]
        The frames in order.
    """
    frames: list[Frame] = []
    for line in text.splitlines():
        m = LINE.match(line.strip())
        if m:
            frames.append(Frame(float(m.group(1)), int(m.group(3), 16),
                                bytes.fromhex(m.group(4))))
    return frames


def stats(samples: list[float]) -> dict[str, float]:
    """Minimum, maximum, mean, standard deviation and peak-to-peak.

    Parameters
    ----------
    samples : list[float]
        Values.

    Returns
    -------
    dict[str, float]
        The statistics; empty for no samples.
    """
    if not samples:
        return {}
    n = len(samples)
    mean = sum(samples) / n
    return {"n": n, "min": min(samples), "max": max(samples), "mean": mean,
            "std": math.sqrt(sum((x - mean) ** 2 for x in samples) / n),
            "p2p": max(samples) - min(samples)}


def analyze(frames: list[Frame], window_s: int) -> dict[str, Any]:
    """Check the capture.

    Parameters
    ----------
    frames : list[Frame]
        Captured frames.
    window_s : int
        Window length, s (even).

    Returns
    -------
    dict[str, Any]
        ``checks`` (name: passed), ``counts``, ``timing`` and ``errors``.
    """
    out: dict[str, Any] = {"checks": {}, "counts": {}, "timing": {},
                           "errors": []}
    checks: dict[str, bool] = out["checks"]
    unexpected = [f for f in frames if f.can_id not in MESSAGES]
    bad_dlc = [f for f in frames if f.can_id in MESSAGES
               and len(f.data) != MESSAGES[f.can_id][1]]
    checks["no unexpected identifiers"] = not unexpected
    checks["no invalid DLC"] = not bad_dlc
    dec = [f for f in frames if f.can_id == 0x105]
    if len(dec) < 2:
        out["errors"].append("fewer than two Heartbeat_U8_Dec frames")
        checks["window found"] = False
        return out
    start = dec[1].t - 0.005
    end = start + window_s
    want = {0x101: 100 * window_s, 0x102: 10 * window_s,
            0x104: window_s, 0x105: window_s // 2}
    total = 0
    for can_id, (name, _, bits, step, period, _) in MESSAGES.items():
        mine = [f for f in frames if f.can_id == can_id]
        inside = [f for f in mine if start <= f.t < end]
        total += len(inside)
        out["counts"][name] = len(inside)
        checks[f"{name}: {want[can_id]} frames"] = len(inside) == want[can_id]
        values = [int.from_bytes(f.data, "big") for f in mine]
        jumps = [(a, b) for a, b in zip(values, values[1:])
                 if (a + step) % (1 << bits) != b]
        checks[f"{name}: no counter discontinuity"] = not jumps
        if jumps:
            out["errors"].append(f"{name} jumps: {jumps[:5]}")
        gaps = [b.t - a.t for a, b in zip(inside, inside[1:])]
        phase = [f.t - inside[0].t - n * period for n, f in enumerate(inside)]
        out["timing"][name] = {"period_s": stats(gaps), "phase_s": stats(phase)}
    out["counts"]["total"] = total
    checks[f"total: {6690 * window_s // 60} frames"] = (
        total == 6690 * window_s // 60)
    return out


def main() -> int:
    """Run the analysis from the command line.

    Returns
    -------
    int
        0 when every check passes.
    """
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("log", type=Path)
    ap.add_argument("--window", type=int, default=60)
    ap.add_argument("--json", type=Path)
    args = ap.parse_args()
    result = analyze(parse(args.log.read_text()), args.window + args.window % 2)
    for name, ok in result["checks"].items():
        print(f"{'PASS' if ok else 'FAIL'}: {name}")
    for name, t in result["timing"].items():
        p = t["period_s"]
        if p:
            print(f"  {name}: period mean {p['mean'] * 1e3:.3f} ms, "
                  f"std {p['std'] * 1e6:.1f} us, p2p {p['p2p'] * 1e6:.1f} us")
    for err in result["errors"]:
        print("  " + err)
    if args.json:
        args.json.write_text(json.dumps(result, indent=2) + "\n")
    return 0 if result["checks"] and all(result["checks"].values()) else 1


if __name__ == "__main__":
    sys.exit(main())
