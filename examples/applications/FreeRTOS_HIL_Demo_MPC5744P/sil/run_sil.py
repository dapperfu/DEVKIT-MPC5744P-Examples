#!/usr/bin/env python3
"""Run the HIL regression on e200-rs, the emulator of the board.

  sil/run_sil.py --elf FreeRTOS_HIL_Demo_MPC5744P.elf --a2l ....a2l

Same firmware file, same A2L, same tests as host/hil_runner.py. Needs
e200-sim, in PATH or named by E200_SIM: github.com/dapperfu/e200-emu-rs.

Emulation is slower than the board, so the tests are split over six boards
that run side by side; --part runs one of them alone.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(ROOT, "host")]

# Tests of the host, or of the board (a mask), in each part
PARTS = [("HIL-CAN", "HIL-UART"), ("HIL-XCP", "HIL-WAVE", "HIL-GPIO"),
         0x000007FF, 0x00001800, 0x0301C000, 0x00FE2000]


def all_parts(args):
    from hil_runner import save

    procs = [subprocess.Popen([sys.executable] + sys.argv + ["--part", str(i)])
             for i in range(len(PARTS))]
    codes = [p.wait() for p in procs]
    results = {}
    for i in range(len(PARTS)):
        name = os.path.join(args.reports, "sil-part%d.json" % i)
        if codes[i] not in (0, 1):
            results["HIL-RUN-%d" % i] = dict(id="HIL-RUN", name="Part %d" % i, result="fail",
                                             value=None, unit="", note="exit %d" % codes[i])
            continue
        with open(name, encoding="utf-8") as f:
            for r in json.load(f)["results"]:
                old = results.get(r["id"])      # skipped there, run here
                if old is None or old["result"] == "skipped" or r["result"] == "fail":
                    results[r["id"]] = r
        os.remove(name)
        os.remove(name[:-5] + ".md")
    save(list(results.values()), "e200-rs", args.reports, "sil")
    bad = [r["id"] for r in results.values() if r["result"] not in ("pass", "skipped")]
    print("%d tests, %d failed%s" % (len(results), len(bad), ": " + ", ".join(bad) if bad else ""))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--elf", required=True)
    ap.add_argument("--a2l", required=True)
    ap.add_argument("--config", default=os.path.join(HERE, "harness.toml"))
    ap.add_argument("--select", type=lambda s: int(s, 0), help="bit n: test n of the board")
    ap.add_argument("--part", type=int, choices=range(len(PARTS)))
    ap.add_argument("--without", action="append", default=[], metavar="ID",
                    help="leave out this wire of harness.csv, to see tests fail")
    ap.add_argument("--reports", default=os.path.join(ROOT, "reports"))
    ap.add_argument("--sim", default=os.environ.get("E200_SIM") or shutil.which("e200-sim"))
    args = ap.parse_args()
    if not args.sim:
        ap.error("e200-sim is not in PATH. Install it from github.com/dapperfu/e200-emu-rs, "
                 "or name it in E200_SIM")

    if args.part is None:
        return all_parts(args)
    from harness import Harness, SimCan, SimPort, connect
    from hil_runner import Regression, save

    with open(args.config, "rb") as f:
        cfg = tomllib.load(f)
    hc, tc = cfg["harness"], cfg["tests"]
    mine = PARTS[args.part]
    board = isinstance(mine, int)
    select = (tc["select"] if args.select is None else args.select) & (mine if board else 0)
    with tempfile.TemporaryDirectory(prefix="hil_sil_") as tmp:
        path = os.path.join(tmp, "sim")
        sim = subprocess.Popen([args.sim, "serve", args.elf, "--board", "DEVKIT-MPC5744P",
                                "--timing", "instruction-timed", "--unix", path, "--once"])
        try:
            while not os.path.exists(path):
                if sim.poll() is not None:
                    return 2
                time.sleep(0.02)
            harness = Harness(connect(path), os.path.join(ROOT, "hardware", "harness.csv"),
                              hc["rc_tau_ms"], hc["quantum_us"], args.without)
            t0 = time.time()
            reg = Regression(SimCan(harness, "dut.CAN0"), SimCan(harness, "dut.CAN_1"),
                             SimPort(harness), args.a2l, select=select,
                             strap=lambda closed: harness.ground("J1-12", closed))
            reg.run(host=not board and mine, target=board)
            print("%.1f s on the board in %.1f s" % (harness.now(), time.time() - t0))
        finally:
            sim.terminate()
            sim.wait(10)
    save(reg.results, "e200-rs", args.reports, "sil-part%d" % args.part)
    return 1 if reg.failed() else 0


if __name__ == "__main__":
    sys.exit(main())
