#!/usr/bin/env python3
"""Show the decoded messages of the board: the last value of each.

  ./can_monitor.py can0
  ./can_monitor.py can0 --ids 03A,101 --log
"""
import argparse
import sys
import time

from canbus import CanBus
from make_dbc import MESSAGES, decode

NAMES = {m[0]: m[1] for m in MESSAGES}


def line(can_id, count, values):
    return "%03X %-20s %7d  %s" % (can_id, NAMES[can_id], count, "  ".join(
        "%s=%s" % (k, "%.4g" % v if isinstance(v, float) else v) for k, v in values.items()))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("interface")
    ap.add_argument("--ids", help="only these, hexadecimal, with commas")
    ap.add_argument("--log", action="store_true", help="every frame on a line of its own")
    ap.add_argument("--seconds", type=float, default=float("inf"))
    args = ap.parse_args()
    ids = {int(i, 16) for i in args.ids.split(",")} if args.ids else set(NAMES)
    last, count = {}, {}

    def fn(when, can_id, data):
        values = decode(can_id, data) if can_id in ids else None
        if values is None:
            return
        count[can_id] = count.get(can_id, 0) + 1
        last[can_id] = values
        if args.log:
            print("%.6f " % when + line(can_id, count[can_id], values), flush=True)

    CanBus(args.interface).add_listener(fn)
    end = time.time() + args.seconds
    try:
        while time.time() < end:
            time.sleep(min(0.5, max(0.0, end - time.time())))
            if not args.log:
                print("\033[H\033[J" + "\n".join(
                    line(i, count[i], v) for i, v in sorted(last.copy().items())), flush=True)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
