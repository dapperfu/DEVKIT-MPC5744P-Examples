#!/usr/bin/env python3
"""Run the HIL regression on the emulated board.

  sil/run_sil.py --elf FreeRTOS_HIL_Demo_MPC5744P.elf --a2l ....a2l

Same firmware file, same A2L, same tests as host/hil_runner.py. Makes two
virtual CAN interfaces in a network namespace of its own, so it needs no root
and leaves nothing behind. Needs Linux, and the QEMU of sil/harness.toml.

Emulation is slower than the board, so the tests are split over six boards
that run side by side; --part runs one of them alone.
"""
import argparse
import json
import os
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
    save(list(results.values()), "emulated board", args.reports, "sil")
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
    args = ap.parse_args()

    if args.part is None:
        return all_parts(args)
    if "HIL_SIL_NS" not in os.environ:
        os.execvpe("unshare", ["unshare", "-Urn", sys.executable] + sys.argv,
                   dict(os.environ, HIL_SIL_NS="1"))
    for cmd in ("link set lo up", "link add vcan0 type vcan", "link add vcan1 type vcan",
                "link set vcan0 up", "link set vcan1 up"):
        subprocess.check_call(["ip"] + cmd.split())

    from canbus import CanBus
    from harness import Echo, SilHarness, SocketPort
    from hil_runner import Regression, save

    with open(args.config, "rb") as f:
        cfg = tomllib.load(f)
    q, hc, tc = cfg["qemu"], cfg["harness"], cfg["tests"]
    mine = PARTS[args.part]
    board = isinstance(mine, int)
    select = (tc["select"] if args.select is None else args.select) & (mine if board else 0)
    wires = os.path.join(ROOT, "hardware", "harness.csv")
    if args.without:
        with open(wires, encoding="utf-8") as f:
            lines = [l for l in f if l.split(",")[0] not in args.without]
        os.makedirs(args.reports, exist_ok=True)
        wires = os.path.join(args.reports, "harness-partial%d.csv" % args.part)
        with open(wires, "w", encoding="utf-8") as f:
            f.writelines(lines)
    # Unix sockets: parallel runs cannot get hold of each other's, and the
    # delayed ACK of TCP would cost 40 ms for each QMP command
    tmp = tempfile.TemporaryDirectory(prefix="hil_sil_")
    sil, uart0, uart1, qmp = (os.path.join(tmp.name, n) for n in ("sil", "uart0", "uart1", "qmp"))
    cmd = [os.environ.get("QEMU", q["binary"]),
           "-M", "devkit-mpc5744p,sil=unix:%s,sil-strict=on,canbus0=c0,canbus1=c1,"
           "jumpers=J175=3-5+4-6" % sil,     # LINFlexD_1 off the LIN transceiver
           "-object", "can-bus,id=c0", "-object", "can-host-socketcan,id=h0,if=vcan0,canbus=c0",
           "-object", "can-bus,id=c1", "-object", "can-host-socketcan,id=h1,if=vcan1,canbus=c1",
           "-serial", "unix:%s,server=on,wait=off" % uart0,
           "-serial", "unix:%s,server=on,wait=off" % uart1,
           "-icount", "shift=%d,sleep=off" % q["icount_shift"],
           "-display", "none", "-monitor", "none",
           "-qmp", "unix:%s,server=on,wait=off" % qmp, "-kernel", args.elf]
    bus0, bus1 = CanBus("vcan0"), CanBus("vcan1")
    qemu = subprocess.Popen(cmd)
    reg = harness = None

    def broken(error):              # nothing will answer any more
        print("harness: %r" % error, file=sys.stderr, flush=True)
        qemu.kill()
        os._exit(2)

    try:
        harness = SilHarness(os.path.join(q["source"], "scripts"), sil,
                             os.path.join(q["source"], "plans", "devkit-mpc5744p-nets.tsv"),
                             wires, hc["quantum_us"] * 1000, hc["rc_tau_ms"], broken, qmp)
        port = SocketPort(uart0)
        if "F1" not in args.without:
            Echo(uart1).start()
        harness.drive_pot(hc["pot"])
        t0, v0 = time.time(), harness.now
        harness.start()
        reg = Regression(bus0, bus1, port, args.a2l, slow=tc["slow"], sil=True,
                         select=select,
                         settings=cfg["calibrations"],
                         strap=lambda closed: harness.strap("J1-12", closed))
        reg.run(host=not board and mine, target=board)
        print("%.1f s on the board in %.1f s" % ((harness.now - v0) * 1e-9, time.time() - t0))
    finally:
        if harness:
            harness.close()
        qemu.terminate()
        qemu.wait(10)
    save(reg.results, "emulated board", args.reports, "sil-part%d" % args.part)
    return 1 if reg.failed() else 0


if __name__ == "__main__":
    sys.exit(main())
