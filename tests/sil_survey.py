#!/usr/bin/env python3
"""Run one MPC5744P image in the e200 QEMU fork and record what it does.

The survey runner behind the ``SIL.md`` reports of the examples. It starts
the ``devkit-mpc5744p`` machine in strict lockstep with ``-icount`` and
records, in virtual time:

- every net change the harness interface reports (LEDs, pads), through
  ``scripts/e200_sil.py`` of the QEMU source tree;
- what the firmware writes to ``serial0`` (LINFlexD_0) and ``serial1``
  (LINFlexD_1 on PD9/PD12, the UART of the examples; QEMU puts it on the
  LIN transceiver, which echoes every byte sent);
- the CAN frames FlexCAN_0 sends on a SocketCAN interface (``vcan0`` by
  default), and frames the stimulus sends to it;
- the accesses to modules the machine does not model (``-d unimp``),
  grouped by module;
- where the program counter is when the run ends, by symbol.

A stimulus is JSON: ``{"steps": [{"t_ms": T, "drive": ID, "value": V},
{"t_ms": T, "can": [ID, "hexdata"]}]}``. There is no UART input: the
LIN transceiver's echo already gives the firmware back every byte it
sends, which answers the "press any key" prompts of the examples.

Usage::

    sil_survey.py --qemu QEMU --qemu-src SRC --nm NM --elf IMAGE.elf \\
        --ms 3000 [--stimulus FILE] [--can-if vcan0] --out RESULT.json \\
        [--full] [--frame TRACE.parquet]

``--full`` keeps the whole trace in the record; ``--frame`` also saves it as a
pandas DataFrame (one row per edge, CAN frame, UART byte and stimulus step).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

MS = 1_000_000


def load_harness(qemu_src: Path) -> Any:
    """Import ``e200_sil`` from the QEMU source tree.

    Parameters
    ----------
    qemu_src : Path
        The QEMU source tree.

    Returns
    -------
    Any
        The ``e200_sil`` module.
    """
    sys.path.insert(0, str(qemu_src / "scripts"))
    import e200_sil  # type: ignore[import-not-found]
    return e200_sil


def symbols(nm: str, elf: Path) -> list[tuple[int, str]]:
    """Read the function symbols of an image, sorted by address.

    Parameters
    ----------
    nm : str
        An nm that reads the image.
    elf : Path
        The image.

    Returns
    -------
    list[tuple[int, str]]
        Address and name of each text symbol.
    """
    out = subprocess.run([nm, "-n", str(elf)], capture_output=True,
                         text=True, check=False).stdout
    syms = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "tTwW":
            syms.append((int(parts[0], 16), parts[2]))
    return syms


def symbolize(syms: list[tuple[int, str]], addr: int) -> str:
    """Name an address as symbol+offset.

    Parameters
    ----------
    syms : list[tuple[int, str]]
        Sorted symbols.
    addr : int
        The address.

    Returns
    -------
    str
        ``name+0xoff``, or the bare address.
    """
    best = None
    for a, n in syms:
        if a <= addr:
            best = (a, n)
        else:
            break
    if best is None:
        return f"0x{addr:08x}"
    return f"{best[1]}+0x{addr - best[0]:x}"


class Qmp:
    """A minimal QMP client on a Unix socket."""

    def __init__(self, path: Path) -> None:
        self.sock = socket.socket(socket.AF_UNIX)
        deadline = time.monotonic() + 5
        while True:
            try:
                self.sock.connect(str(path))
                break
            except OSError:
                if time.monotonic() > deadline:
                    raise
                time.sleep(0.05)
        self.file = self.sock.makefile("rw")
        self.file.readline()
        self.cmd("qmp_capabilities")

    def cmd(self, name: str, **args: Any) -> Any:
        """Run a command and return its answer."""
        self.file.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.file.flush()
        while True:
            msg = json.loads(self.file.readline())
            if "return" in msg or "error" in msg:
                return msg

    def close(self) -> None:
        """Close the connection."""
        self.file.close()
        self.sock.close()


UNIMP_RE = re.compile(r"(\S+): unimplemented device (read|write)\s+\(size (\d+), "
                      r"offset 0x([0-9a-f]+)")


def parse_unimp(log: str) -> dict[str, dict[str, Any]]:
    """Group the ``-d unimp`` lines of a log by module.

    Parameters
    ----------
    log : str
        The QEMU log.

    Returns
    -------
    dict[str, dict[str, Any]]
        For each module, the read and write counts and the offsets touched.
    """
    mods: dict[str, dict[str, Any]] = defaultdict(
        lambda: {"read": 0, "write": 0, "offsets": set()})
    for m in UNIMP_RE.finditer(log):
        mod = mods[m.group(1)]
        mod[m.group(2)] += 1
        mod["offsets"].add(int(m.group(4), 16))
    return {k: {"read": v["read"], "write": v["write"],
                "offsets": [f"0x{o:x}" for o in sorted(v["offsets"])][:24]}
            for k, v in sorted(mods.items())}


def other_log(log: str) -> list[str]:
    """Return the distinct log lines that are not unimplemented accesses."""
    seen: Counter[str] = Counter()
    for line in log.splitlines():
        if "unimplemented device" in line or not line.strip():
            continue
        key = re.sub(r"0x[0-9a-f]+", "0x…", line.strip())
        seen[key] += 1
    return [f"{n}x {k}" for k, n in seen.most_common(40)]


def gdb_pc(path: Path) -> int:
    """Read the program counter of the stopped machine through its gdbstub.

    Parameters
    ----------
    path : Path
        The gdbstub's Unix socket.

    Returns
    -------
    int
        The PC (GDB register 64 of the PowerPC target).
    """
    sock = socket.socket(socket.AF_UNIX)
    sock.settimeout(10)
    sock.connect(str(path))

    def packet(body: str) -> bytes:
        csum = sum(body.encode()) & 0xFF
        sock.send(f"${body}#{csum:02x}".encode())
        buf = b""
        while not re.search(rb"\$[^#]*#..", buf):
            buf += sock.recv(4096)
        sock.send(b"+")
        found = re.search(rb"\$([^#]*)#", buf)
        assert found
        return found.group(1)

    sock.send(b"\x03")
    packet("?")
    pc = int(packet("p40"), 16)
    sock.close()
    return pc


def run(args: argparse.Namespace) -> dict[str, Any]:
    """Run the image and collect the record."""
    sil_mod = load_harness(args.qemu_src)
    nets = args.qemu_src / "plans" / "devkit-mpc5744p-nets.tsv"
    tmp = tempfile.TemporaryDirectory(prefix="sil-survey-")
    d = Path(tmp.name)
    stim = json.loads(Path(args.stimulus).read_text()) if args.stimulus else {"steps": []}
    steps = sorted(stim.get("steps", []), key=lambda s: s["t_ms"])

    can = None
    machine = "devkit-mpc5744p,sil=sil,sil-strict=on"
    extra: list[str] = []
    if args.can_if:
        can = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
        can.bind((args.can_if,))
        can.setblocking(False)
        machine += ",canbus0=canbus0"
        extra += ["-object", "can-bus,id=canbus0",
                  "-object", f"can-host-socketcan,id=canhost0,if={args.can_if},canbus=canbus0"]
    # serial0 is LINFlexD_0, serial1 is LINFlexD_1 (PD9/PD12, the UART of
    # the examples) on the LIN transceiver, which echoes what it sends
    lin0 = d / "serial0.bin"
    lin1 = d / "serial1.bin"
    serial0 = ["-serial", args.serial0 or f"file:{lin0}"]
    serial1 = ["-serial", f"file:{lin1}"]
    qemu_log = d / "qemu.log"
    cmd = [str(args.qemu), "-M", machine, *extra,
           "-chardev", f"socket,id=sil,path={d / 'sil'},server=on,wait=off",
           "-qmp", f"unix:{d / 'qmp'},server=on,wait=off",
           "-gdb", f"unix:{d / 'gdb'},server=on,wait=off",
           "-icount", "shift=4,sleep=off",
           "-display", "none", "-monitor", "none",
           *serial0, *serial1,
           "-d", "unimp,guest_errors", "-D", str(qemu_log),
           "-kernel", str(args.elf)]
    stderr = open(d / "stderr.txt", "wb")
    proc = subprocess.Popen(cmd, stderr=stderr)
    rec: dict[str, Any] = {"elf": str(args.elf), "ms": args.ms,
                           "stimulus": list(steps), "command": " ".join(cmd)}
    frames: list[dict[str, Any]] = []
    edges: dict[str, list[tuple[float, Any, str]]] = defaultdict(list)
    diags: Counter[str] = Counter()
    resets: list[Any] = []
    h = None
    qmp = None
    try:
        h = sil_mod.Harness(str(d / "sil"), timeout=120)
        qmp = Qmp(d / "qmp")
        h.hello(mode="lockstep", quantum_ns=MS, map_hash=sil_mod.map_hash(str(nets)))
        t0 = h.sync["t"]
        end = t0 + args.ms * MS
        wall0 = time.monotonic()
        while h.sync["t"] < end:
            now_ms = (h.sync["t"] - t0) / MS
            while steps and steps[0]["t_ms"] <= now_ms:
                s = steps.pop(0)
                if "drive" in s:
                    if s.get("mode") == "analog":
                        h.drive(s["drive"], mode="analog", mv=s["mv"])
                    else:
                        h.drive(s["drive"], s.get("value"))
                elif "can" in s and can is not None:
                    cid, data = s["can"]
                    raw = bytes.fromhex(data)
                    can.send(struct.pack("=IB3x8s", cid, len(raw), raw.ljust(8, b"\0")))
                    frames.append({"t_ms": now_ms, "dir": "tx", "id": f"0x{cid:x}",
                                   "data": data})
            h.step()
            t_ms = (h.sync["t"] - t0) / MS
            if can is not None:
                while select.select([can], [], [], 0)[0]:
                    raw = can.recv(16)
                    cid, dlc = struct.unpack("=IB", raw[:5])
                    frames.append({"t_ms": t_ms, "dir": "rx",
                                   "id": f"0x{cid & 0x1FFFFFFF:x}",
                                   "data": raw[8:8 + dlc].hex()})
            for msg in h.events:
                batch = msg["edges"] if msg["type"] == "EDGE_BATCH" else [msg]
                for e in batch:
                    typ = e.get("type", "OBSERVE")
                    if typ == "OBSERVE":
                        edges[e["id"]].append(((e["t"] - t0) / MS, e["value"],
                                               e.get("cause", "")))
                    elif typ == "DIAG":
                        diags[f"{e.get('code')} {e.get('id', '')}"] += 1
                    elif typ == "RESET_DONE":
                        resets.append({"t_ms": (e.get("t", t0) - t0) / MS,
                                       "cause": e.get("cause")})
            h.events.clear()
        rec["wall_s"] = round(time.monotonic() - wall0, 2)
        rec["status"] = qmp.cmd("query-status").get("return")
        nip = gdb_pc(d / "gdb")
        rec["nip"] = f"0x{nip:08x}"
        rec["nip_sym"] = symbolize(symbols(args.nm, args.elf), nip)
    except Exception as err:  # pylint: disable=broad-except
        rec["error"] = f"{type(err).__name__}: {err}"
    finally:
        for c in (qmp, h):
            try:
                if c:
                    c.close()
            except Exception:  # pylint: disable=broad-except
                pass
        proc.kill()
        proc.wait()
        stderr.close()
        if can:
            can.close()
    log = qemu_log.read_text(errors="replace") if qemu_log.exists() else ""
    rec["unimp"] = parse_unimp(log)
    rec["log_other"] = other_log(log)
    rec["stderr"] = (d / "stderr.txt").read_text(errors="replace")[-2000:]
    for name, path in (("serial0_linflexd0", lin0), ("serial1_linflexd1", lin1)):
        data = path.read_bytes() if path.exists() else b""
        rec[name] = {"bytes": len(data),
                     "head": data[:8000].decode("latin-1"),
                     "tail": data[-600:].decode("latin-1") if len(data) > 8000 else ""}
    rec["edges"] = {}
    for k, v in sorted(edges.items()):
        mcu = [x for x in v if x[2] == "mcu"]
        rec["edges"][k] = {"count": len(v), "mcu": len(mcu),
                           "first": v[:12], "last": v[-4:]}
    rec["can"] = {"count": len(frames), "ids": dict(Counter(f"{f['dir']} {f['id']}" for f in frames)),
                  "first": frames[:20], "last": frames[-6:]}
    rec["diag"] = dict(diags)
    rec["resets"] = resets
    if args.full or args.frame:
        rec["trace"] = {
            "edges": {k: [list(x) for x in v] for k, v in sorted(edges.items())},
            "can": frames,
            "serial0": (lin0.read_bytes() if lin0.exists() else b"").hex(),
            "serial1": (lin1.read_bytes() if lin1.exists() else b"").hex(),
        }
    tmp.cleanup()
    return rec


# Purpose: Put one run's full trace in a single long table for analysis and pair comparison.
# Rationale: One row per event (edge, CAN frame, UART byte) keeps every source in one frame that filters and sorts by time.
# Assumptions: rec carries the "trace" section that run() writes when --full or --frame is given.
# Constraints: UART bytes come from a file chardev with no timestamps, so their t_ms is NaN and byte holds the offset.
# Reference: /projects/simulink_DEVKIT-MPC5744P-2/plans/20261223_025308_vendor-example-coder-remakes.md
def trace_frame(rec: dict[str, Any]) -> Any:
    """Return the run's trace as a pandas DataFrame, one row per event."""
    import pandas as pd  # optional dependency, only for --frame
    rows: list[dict[str, Any]] = []
    tr = rec["trace"]
    for net, evs in tr["edges"].items():
        for t, value, cause in evs:
            rows.append({"t_ms": t, "kind": "edge", "source": net,
                         "value": str(value), "cause": cause})
    for f in tr["can"]:
        rows.append({"t_ms": f["t_ms"], "kind": "can", "source": f["dir"],
                     "can_id": int(f["id"], 16), "data": f["data"]})
    for port in ("serial0", "serial1"):
        for i, b in enumerate(bytes.fromhex(tr[port])):
            rows.append({"t_ms": float("nan"), "kind": "uart", "source": port,
                         "byte": i, "value": f"{b:02x}"})
    for s in rec["stimulus"]:
        rows.append({"t_ms": float(s["t_ms"]), "kind": "stimulus",
                     "source": s.get("drive", "can"),
                     "value": json.dumps(s.get("value", s.get("can", s.get("mv"))))})
    cols = ["t_ms", "kind", "source", "value", "cause", "can_id", "data", "byte"]
    df = pd.DataFrame(rows, columns=cols)
    df = df.astype({"kind": "category", "source": "category",
                    "can_id": "Int64", "byte": "Int64"})
    df.attrs.update(elf=rec["elf"], ms=rec["ms"])
    return df.sort_values(["t_ms", "kind"], kind="stable", na_position="last",
                          ignore_index=True)


def save_frame(df: Any, path: Path) -> None:
    """Write the frame; the suffix picks the format (.parquet, .csv, .pkl)."""
    suffix = path.suffix.lower()
    if suffix == ".parquet":
        df.to_parquet(path, index=False)
    elif suffix == ".csv":
        df.to_csv(path, index=False)
    elif suffix in (".pkl", ".pickle"):
        df.to_pickle(path)
    else:
        raise ValueError(f"--frame {path}: use .parquet, .csv or .pkl")


def main() -> int:
    """Parse the arguments, run, write the record."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--qemu", type=Path, default=Path(os.environ.get(
        "QEMU", "/opt/e200-toolchain/bin/qemu-system-ppc")))
    ap.add_argument("--qemu-src", type=Path, required=True)
    ap.add_argument("--nm", default="/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm")
    ap.add_argument("--elf", type=Path, required=True)
    ap.add_argument("--ms", type=int, default=3000)
    ap.add_argument("--stimulus")
    ap.add_argument("--can-if", default="")
    ap.add_argument("--serial0", default="", help="LINFlexD_0 chardev, e.g. for a LIN pair")
    ap.add_argument("--out", required=True)
    ap.add_argument("--full", action="store_true",
                    help="keep every edge, CAN frame and UART byte in the record's 'trace'")
    ap.add_argument("--frame", type=Path,
                    help="also save the full trace as a pandas DataFrame (.parquet, .csv, .pkl)")
    args = ap.parse_args()
    if args.frame and args.frame.suffix.lower() not in (".parquet", ".csv", ".pkl", ".pickle"):
        ap.error("--frame needs a .parquet, .csv or .pkl file name")
    rec = run(args)
    if args.frame and "trace" in rec:
        save_frame(trace_frame(rec), args.frame)
    if args.frame and not args.full:
        del rec["trace"]
    Path(args.out).write_text(json.dumps(rec, indent=1, default=list))
    return 1 if "error" in rec else 0


if __name__ == "__main__":
    sys.exit(main())
