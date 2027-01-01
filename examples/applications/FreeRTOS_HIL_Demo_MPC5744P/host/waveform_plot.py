#!/usr/bin/env python3
"""Plot the three waveforms from CAN. Needs matplotlib (make venv).

  ./waveform_plot.py can0 --seconds 2 --out waves.png
"""
import argparse
import sys

from canbus import CanBus
from make_dbc import decode

WAVES = {0x03A: "Sine", 0x03B: "Square", 0x03C: "Sawtooth"}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("interface")
    ap.add_argument("--seconds", type=float, default=2.0)
    ap.add_argument("--out", default="waves.png")
    args = ap.parse_args()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    frames = CanBus(args.interface).collect(set(WAVES), lambda f: False, args.seconds)
    fig, axes = plt.subplots(3, 1, sharex=True, figsize=(9, 6))
    for ax, (can_id, name) in zip(axes, WAVES.items()):
        pts = [decode(i, d) for _t, i, d in frames if i == can_id]
        if not pts:
            print("no frame", hex(can_id), file=sys.stderr)
            return 1
        t0 = pts[0]["Time"]
        ax.step([((p["Time"] - t0) % 65536) / 1000 for p in pts],
                [p["Wave_" + name] for p in pts], where="post")
        ax.set_ylabel(name)
        ax.grid(True, alpha=0.3)
    axes[-1].set_xlabel("Time of the board (s)")
    fig.savefig(args.out, dpi=120)
    print("written:", args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
