#!/usr/bin/env python3
"""HeartBeatCAN on the emulator e200-rs: CAN counters and the LED's carrier.

Usage: sil_test.py HeartBeatCAN.elf

Runs the image for 5 s of virtual time and writes the frames as a candump
log for tools/validate_heartbeat.py, then checks the breathing LED. Needs
e200-sim in PATH or in E200_SIM. A pass here is no board measurement.
"""

import collections
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "tests"))

from e200_board import CAN_FRAME, MS, Board  # noqa: E402

SECONDS = 5
CARRIER_PS = 50_000_000         # 20 kHz


def check(name, passed, detail):
    print("%-4s %s: %s" % ("PASS" if passed else "FAIL", name, detail))
    return passed


def main():
    with Board(sys.argv[1], step=5 * MS) as board:
        board.pot(2048)
        board.watch("LED_GREEN")
        board.run(SECONDS * 1000 * MS)
        frames = [(t, *CAN_FRAME.unpack(raw)) for t, raw in board.can.frames]
        rises = [t for t, state in board.led_edges("LED_GREEN") if state == "on"]

    with tempfile.NamedTemporaryFile("w", suffix=".log", delete=False) as log:
        for t, can_id, dlc, data in frames:
            log.write("(%.6f) can0 %03X#%s\n" % (t * 1e-12, can_id, data[:dlc].hex().upper()))
    tool = os.path.join(HERE, "..", "tools", "validate_heartbeat.py")
    result = subprocess.run([sys.executable, tool, log.name], capture_output=True, text=True)
    os.unlink(log.name)
    print(result.stdout + result.stderr, end="")
    ok = check("validate_heartbeat.py", result.returncode == 0, "exit %d" % result.returncode)

    count = collections.Counter(f[1] for f in frames)
    for can_id, period in ((0x100, 1000), (0x101, 500), (0x102, 100), (0x103, 50)):
        expected = SECONDS * 1000 / period
        ok &= check("0x%03X every %d ms" % (can_id, period), abs(count[can_id] - expected) <= 1,
                    "%d frames in %d s" % (count[can_id], SECONDS))
    ok &= check("identifiers", set(count) == {0x100, 0x101, 0x102, 0x103},
                ", ".join("0x%03X" % i for i in sorted(count)))

    # While the LED is dark it has no edge, so a gap may be several periods
    gaps = [b - a for a, b in zip(rises, rises[1:])]
    ok &= check("20 kHz carrier", len(gaps) > 1000 and all(g % CARRIER_PS == 0 for g in gaps),
                "%d rising edges, shortest period %.3f us" % (len(rises), min(gaps) * 1e-6))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
