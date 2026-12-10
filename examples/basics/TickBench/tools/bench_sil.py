#!/usr/bin/env python3
"""Run every TickBench variant in the e200 QEMU and compare them.

Each ``bench/TickBench-<variant>.elf`` runs in the fork's
``devkit-mpc5744p`` machine, in strict lockstep with ``-icount
shift=4,sleep=off`` (16 ns of virtual time per instruction), through the
harness of ``scripts/e200_sil.py``. Two independent views are recorded:

- ``bench_diag`` in guest RAM, read with QMP ``pmemsave`` at the end: per
  task the release latency against the exact grid, from PIT_0 channel 1
  (25 ns); the interrupts, the time in their handlers, and idle time.
- The harness's OBSERVE events of the RGB LED, in virtual ns: every
  release of T1024 toggles green, so its edges time the releases from
  outside the firmware. The smoke-test thread, not part of the workload,
  beats red at 1 Hz (on 0-70 ms and 250-320 ms of each second, the Linux
  ledtrig-heartbeat pattern) and lights blue for a share of every 10 ms
  set by the potentiometer; both are checked against that. The machine's
  potentiometer is set to ``POT``.

It also times each run on the host: with ``sleep=off`` QEMU jumps over
time the core spends in ``wait``, so a kernel that sleeps more simulates
faster.

Environment
-----------
TB_QEMU, TB_QEMU_SRC
    The e200 fork's ``qemu-system-ppc`` and its source tree.
TB_BENCH_DIR
    Where ``TickBench-<variant>.elf`` are (``make bench-build``).
TB_NM
    An nm that reads the ELF.

Writes ``results.json`` and ``results.md`` into ``TB_BENCH_DIR``.
"""

from __future__ import annotations

import json
import math
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path
from types import ModuleType
from typing import Any

VARIANTS = ["tick1k", "tick10k", "idle1k", "timer1k", "tickless"]
DESCRIPTION = {
    "tick1k": "1 kHz tick, xTaskDelayUntil, idle spins",
    "tick10k": "10 kHz tick, xTaskDelayUntil, idle spins",
    "idle1k": "1 kHz tick, xTaskDelayUntil, tickless idle",
    "timer1k": "1 kHz tick, deadline-timer releases, idle spins",
    "tickless": "deadline-timer releases, tickless idle",
}
TASKS = [("T3000", 3000), ("T1024", 1024), ("T128", 128), ("T100", 100)]
LED_OF_TASK = {"T1024": "led:D7-green"}
HEART_LED = "led:D7-red"
BLUE_LED = "led:D7-blue"
# The potentiometer's travel, 0..4095, and blue's duty from it
# (bench_pot_duty in src/bench_heart.c): lit ms of every 10 ms
POT = 1229
POT_PERIOD_MS = 10
POT_DUTY_MS = (POT * POT_PERIOD_MS + 4095 // 2) // 4095
# The heartbeat (include/bench.h): (ms into the beat, value) of its edges
HEART_EDGES = [(0, "on"), (70, "off"), (250, "on"), (320, "off")]
HEART_PERIOD_NS = 1000 * 1_000_000
PIT_HZ = 40_000_000
NS_PER_COUNT = 25
MS = 1_000_000
S = 1_000_000_000
DIAG_BYTES = 256
QUANTUM_NS = 10 * MS


def env_path(name: str) -> Path:
    """Read a path from the environment.

    Parameters
    ----------
    name : str
        Variable name.

    Returns
    -------
    Path
        Its value.

    Raises
    ------
    RuntimeError
        If it is not set.
    """
    value = os.environ.get(name, "")
    if not value:
        raise RuntimeError(f"{name} is not set (see tools/bench_sil.py)")
    return Path(value)


def load_e200_sil(qemu_src: Path) -> ModuleType:
    """Import ``scripts/e200_sil.py`` from the QEMU source tree.

    Parameters
    ----------
    qemu_src : Path
        The fork's source tree.

    Returns
    -------
    ModuleType
        The module.
    """
    sys.path.insert(0, str(qemu_src / "scripts"))
    import e200_sil  # type: ignore[import-not-found]
    mod: ModuleType = e200_sil
    return mod


def decode_diag(raw: bytes) -> dict[str, Any]:
    """Decode ``bench_diag`` (include/bench.h).

    Parameters
    ----------
    raw : bytes
        ``DIAG_BYTES`` bytes of guest RAM, big-endian.

    Returns
    -------
    dict[str, Any]
        Fields by name; ``task`` is a list of one dict per task.
    """
    head = struct.unpack_from(">8IQ", raw, 0)
    names = ["magic", "version", "variant", "tick_hz", "window_s", "start_s",
             "work_loops", "epoch_valid", "epoch"]
    out: dict[str, Any] = dict(zip(names, head))
    tasks: list[dict[str, int]] = []
    for i in range(len(TASKS)):
        w = struct.unpack_from(">IIiiIIqQ", raw, 40 + 40 * i)
        tasks.append({"releases": w[0], "missed": w[1], "lat_min": w[2],
                      "lat_max": w[3], "period_min": w[4],
                      "period_max": w[5], "lat_sum": w[6], "lat_sq": w[7]})
    out["task"] = tasks
    tail = struct.unpack_from(">7Q", raw, 40 + 40 * len(TASKS))
    for name, value in zip(["tick_isrs", "deadline_isrs", "isr_counts",
                            "idle_spin_counts", "idle_sleep_counts", "sleeps",
                            "idle_hook_calls"], tail):
        out[name] = value
    return out


class Qmp:
    """A minimal QMP client."""

    def __init__(self, path: Path) -> None:
        """Connect and leave capabilities negotiation.

        Parameters
        ----------
        path : Path
            QMP Unix socket.
        """
        self.sock = socket.socket(socket.AF_UNIX)
        deadline = time.monotonic() + 10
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
        self.command("qmp_capabilities")

    def command(self, name: str, **args: Any) -> Any:
        """Run a command.

        Parameters
        ----------
        name : str
            Command.
        **args : Any
            Arguments.

        Returns
        -------
        Any
            Its ``return`` value.
        """
        self.file.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.file.flush()
        while True:
            reply = json.loads(self.file.readline())
            if "return" in reply:
                return reply["return"]
            if "error" in reply:
                raise RuntimeError(f"QMP {name}: {reply['error']}")

    def read(self, addr: int, size: int) -> bytes:
        """Read guest physical memory.

        Parameters
        ----------
        addr : int
            Address.
        size : int
            Bytes.

        Returns
        -------
        bytes
            The memory.
        """
        with tempfile.TemporaryDirectory(prefix="tickbench-qmp-") as tmp:
            dump = Path(tmp) / "mem"
            self.command("pmemsave", val=addr, size=size, filename=str(dump))
            return dump.read_bytes()[:size]

    def close(self) -> None:
        """Close the connection."""
        self.file.close()
        self.sock.close()


def symbol(elf: Path, name: str) -> int:
    """Address of a symbol.

    Parameters
    ----------
    elf : Path
        Image.
    name : str
        Symbol.

    Returns
    -------
    int
        Its address.
    """
    nm = os.environ.get("TB_NM", "nm")
    out = subprocess.run([nm, str(elf)], check=True, capture_output=True,
                         text=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == name:
            return int(parts[0], 16)
    raise RuntimeError(f"{name} not in {elf}")


@dataclass
class Run:
    """One variant's run.

    Attributes
    ----------
    variant : str
        Variant name.
    diag : dict[str, Any]
        ``bench_diag`` at the end.
    edges : dict[str, list[tuple[int, str]]]
        Per LED id, (virtual time ns, ``on``/``off``) of its changes.
    virtual_s : float
        Virtual time run.
    host_s : float
        Host time the run took.
    """

    variant: str
    diag: dict[str, Any] = field(default_factory=dict)
    edges: dict[str, list[tuple[int, str]]] = field(default_factory=dict)
    virtual_s: float = 0.0
    host_s: float = 0.0


def run_variant(variant: str, bench_dir: Path, qemu: Path, qemu_src: Path,
                virtual_s: float) -> Run:
    """Run one variant in QEMU.

    Parameters
    ----------
    variant : str
        Variant name.
    bench_dir : Path
        Directory of the ELFs.
    qemu : Path
        ``qemu-system-ppc``.
    qemu_src : Path
        Its source tree.
    virtual_s : float
        Virtual seconds to run.

    Returns
    -------
    Run
        What it recorded.
    """
    elf = bench_dir / f"TickBench-{variant}.elf"
    sil = load_e200_sil(qemu_src)
    nets = qemu_src / "plans" / "devkit-mpc5744p-nets.tsv"
    leds = list(LED_OF_TASK.values()) + [HEART_LED, BLUE_LED]
    run = Run(variant, edges={led: [] for led in leds})
    with tempfile.TemporaryDirectory(prefix="tickbench-sil-") as tmp:
        sil_path = Path(tmp) / "sil"
        qmp_path = Path(tmp) / "qmp"
        with open(Path(tmp) / "qemu.log", "wb") as log:
            proc = subprocess.Popen([
                str(qemu), "-M", f"devkit-mpc5744p,sil=sil,sil-strict=on,potentiometer={POT}",
                "-chardev", f"socket,id=sil,path={sil_path},server=on,wait=off",
                "-qmp", f"unix:{qmp_path},server=on,wait=off",
                "-icount", "shift=4,sleep=off",
                "-display", "none", "-monitor", "none", "-serial", "null",
                "-kernel", str(elf)], stderr=log)
            try:
                h: Any = sil.Harness(str(sil_path), timeout=300)
                qmp = Qmp(qmp_path)
                h.hello(mode="lockstep", quantum_ns=QUANTUM_NS,
                        map_hash=sil.map_hash(str(nets)))
                start = h.sync["t"]
                until = start + int(virtual_s * S) // QUANTUM_NS * QUANTUM_NS
                t0 = time.monotonic()
                while h.sync["t"] < until:
                    h.step()
                    for msg in h.events:
                        batch = msg["edges"] if msg["type"] == "EDGE_BATCH" else [msg]
                        for e in batch:
                            if (e.get("type", "OBSERVE") == "OBSERVE"
                                    and e.get("id") in run.edges):
                                run.edges[e["id"]].append((int(e["t"]),
                                                           str(e["value"])))
                    h.events.clear()
                run.host_s = time.monotonic() - t0
                run.virtual_s = (h.sync["t"] - start) / S
                run.diag = decode_diag(qmp.read(symbol(elf, "bench_diag"),
                                                DIAG_BYTES))
                qmp.close()
                h.close()
            finally:
                proc.kill()
                proc.wait()
    return run


def task_metrics(t: dict[str, int]) -> dict[str, float]:
    """Latency and period statistics of one task, in microseconds.

    Parameters
    ----------
    t : dict[str, int]
        A decoded task record.

    Returns
    -------
    dict[str, float]
        releases, missed, latency min/mean/max/std and period min/max.
    """
    n = t["releases"]
    us = NS_PER_COUNT / 1000
    mean = t["lat_sum"] / n if n else 0.0
    var = max(t["lat_sq"] / n - mean * mean, 0.0) if n else 0.0
    return {"releases": float(n), "missed": float(t["missed"]),
            "lat_min_us": t["lat_min"] * us, "lat_mean_us": mean * us,
            "lat_max_us": t["lat_max"] * us, "lat_std_us": math.sqrt(var) * us,
            "period_min_us": t["period_min"] * us,
            "period_max_us": t["period_max"] * us}


def pin_metrics(edges: list[int], rate: int, start_ns: int,
                end_ns: int) -> dict[str, float]:
    """Timing of one pin's edges against an ideal grid.

    Parameters
    ----------
    edges : list[int]
        Edge times, ns.
    rate : int
        Releases per second (one edge each).
    start_ns, end_ns : int
        Window.

    Returns
    -------
    dict[str, float]
        Edge count, and the spread of edge n against first + n * period
        (peak-to-peak and standard deviation, us).
    """
    inside = [t for t in edges if start_ns <= t < end_ns]
    if len(inside) < 2:
        return {"edges": float(len(inside))}
    period = S / rate
    dev = [t - inside[0] - n * period for n, t in enumerate(inside)]
    mean = sum(dev) / len(dev)
    std = math.sqrt(sum((d - mean) ** 2 for d in dev) / len(dev))
    return {"edges": float(len(inside)),
            "phase_p2p_us": (max(dev) - min(dev)) / 1000,
            "phase_std_us": std / 1000}


def stats(samples: list[float]) -> dict[str, float]:
    """Minimum, maximum, mean and standard deviation.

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
    mean = sum(samples) / len(samples)
    return {"n": float(len(samples)), "min": min(samples),
            "max": max(samples), "mean": mean,
            "std": math.sqrt(sum((x - mean) ** 2 for x in samples)
                             / len(samples))}


def heart_metrics(edges: list[tuple[int, str]], start_ns: int,
                  end_ns: int) -> dict[str, Any]:
    """The red LED's heartbeat against its ideal pattern.

    Each beat is on 0-70 ms, off, on 250-320 ms, off to 1000 ms. The first
    "lub" (an ``on`` edge followed by the next ``on`` a quarter beat
    later) in the window starts beat 0; edge k is due at that time plus
    k // 4 beats plus the k % 4 offset of the pattern.

    Parameters
    ----------
    edges : list[tuple[int, str]]
        (time ns, value) of the red LED's changes.
    start_ns, end_ns : int
        Window.

    Returns
    -------
    dict[str, Any]
        ``beats``, ``edges``, ``pattern_ok`` (the values follow
        on/off/on/off), pulse widths, gap between the pulses and beat
        period (ms statistics), and the phase of every edge against the
        ideal pattern (us: peak-to-peak and standard deviation).
    """
    inside = [e for e in edges if start_ns <= e[0] < end_ns]
    # Beat 0 starts at the first "lub": an "on" edge whose next "on" (the
    # "dub") is a quarter beat later, not three quarters
    first = next((i for i, e in enumerate(inside[:-2])
                  if e[1] == "on" and inside[i + 2][1] == "on"
                  and inside[i + 2][0] - e[0] < HEART_PERIOD_NS // 2), None)
    if first is None:
        return {"beats": 0.0, "edges": float(len(inside)), "pattern_ok": False}
    seq = inside[first:]
    seq = seq[:len(seq) // 4 * 4]           # whole beats
    t0 = seq[0][0] if seq else 0
    pattern_ok = bool(seq) and all(
        v == HEART_EDGES[k % 4][1] for k, (_, v) in enumerate(seq))
    phase = [t - t0 - (k // 4) * HEART_PERIOD_NS - HEART_EDGES[k % 4][0] * MS
             for k, (t, _) in enumerate(seq)]
    beats = [seq[k:k + 4] for k in range(0, len(seq), 4)]
    lub = [(b[1][0] - b[0][0]) / MS for b in beats]
    dub = [(b[3][0] - b[2][0]) / MS for b in beats]
    gap = [(b[2][0] - b[1][0]) / MS for b in beats]
    period = [(b2[0][0] - b1[0][0]) / MS for b1, b2 in zip(beats, beats[1:])]
    p_mean = sum(phase) / len(phase) if phase else 0.0
    return {
        "beats": float(len(beats)), "edges": float(len(inside)),
        "pattern_ok": pattern_ok,
        "lub_ms": stats(lub), "dub_ms": stats(dub), "gap_ms": stats(gap),
        "period_ms": stats(period),
        "phase_p2p_us": (max(phase) - min(phase)) / 1000 if phase else 0.0,
        "phase_std_us": math.sqrt(sum((x - p_mean) ** 2 for x in phase)
                                  / len(phase)) / 1000 if phase else 0.0,
    }


def blue_metrics(edges: list[tuple[int, str]], start_ns: int,
                 end_ns: int) -> dict[str, Any]:
    """The blue LED's PWM from the potentiometer.

    Parameters
    ----------
    edges : list[tuple[int, str]]
        (time ns, value) of the blue LED's changes.
    start_ns, end_ns : int
        Window.

    Returns
    -------
    dict[str, Any]
        ``edges`` in the window, ``duty_pct`` (time lit in the window),
        and the lit pulse widths and periods (ms statistics).
    """
    inside = [e for e in edges if start_ns <= e[0] < end_ns]
    before = [e for e in edges if e[0] < start_ns]
    level = before[-1][1] if before else "off"
    lit = 0
    t_prev = start_ns
    for t, v in inside:
        if level == "on":
            lit += t - t_prev
        level, t_prev = v, t
    if level == "on":
        lit += end_ns - t_prev
    on = [t for t, v in inside if v == "on"]
    off = [t for t, v in inside if v == "off"]
    widths = [(next(b for b in off if b > a) - a) / MS
              for a in on if any(b > a for b in off)]
    return {"edges": float(len(inside)),
            "duty_pct": 100 * lit / (end_ns - start_ns),
            "pulse_ms": stats(widths),
            "period_ms": stats([(b - a) / MS for a, b in zip(on, on[1:])])}


def summarize(run: Run) -> dict[str, Any]:
    """The comparison figures of one run.

    Parameters
    ----------
    run : Run
        A finished run.

    Returns
    -------
    dict[str, Any]
        Per task and per pin figures, interrupt rates, CPU use, host speed.
    """
    d = run.diag
    window = d["window_s"]
    counts = window * PIT_HZ
    idle = d["idle_spin_counts"] + d["idle_sleep_counts"]
    start_ns = d["start_s"] * S + 50 * MS     # epoch is a few ms after reset
    end_ns = start_ns + window * S - 100 * MS
    return {
        "variant": run.variant,
        "description": DESCRIPTION[run.variant],
        "tick_hz": d["tick_hz"],
        "window_s": window,
        "tasks": {name: task_metrics(d["task"][i])
                  for i, (name, _) in enumerate(TASKS)},
        "pins": {name: pin_metrics([t for t, _ in run.edges[LED_OF_TASK[name]]],
                                   rate, start_ns, end_ns)
                 for name, rate in TASKS if name in LED_OF_TASK},
        "heart": heart_metrics(run.edges[HEART_LED], start_ns, end_ns),
        "blue": blue_metrics(run.edges[BLUE_LED], start_ns, end_ns),
        "pin_window_s": (end_ns - start_ns) / S,
        "tick_isrs_per_s": d["tick_isrs"] / window,
        "deadline_isrs_per_s": d["deadline_isrs"] / window,
        "isrs_per_s": (d["tick_isrs"] + d["deadline_isrs"]) / window,
        "isr_time_pct": 100 * d["isr_counts"] / counts,
        "idle_pct": 100 * idle / counts,
        "busy_pct": 100 - 100 * idle / counts,
        "sleeps_per_s": d["sleeps"] / window,
        "host_s": run.host_s,
        "virtual_s": run.virtual_s,
        "speed": run.virtual_s / run.host_s if run.host_s else 0.0,
        "diag": {k: v for k, v in d.items() if k != "task"},
    }


def _table(head: list[str], rows: list[list[str]], right: int = 1) -> list[str]:
    """A Markdown table; columns from ``right`` on are right-aligned."""
    align = ["---" if k < right else "---:" for k in range(len(head))]
    return (["| " + " | ".join(head) + " |", "| " + " | ".join(align) + " |"]
            + ["| " + " | ".join(r) + " |" for r in rows])


def markdown(results: list[dict[str, Any]]) -> str:
    """Every table of the results, as RESULTS.md uses them.

    Parameters
    ----------
    results : list[dict[str, Any]]
        ``summarize`` of each variant.

    Returns
    -------
    str
        Markdown.
    """
    names = [n for n, _ in TASKS]
    v = [f"`{r['variant']}`" for r in results]
    out: list[str] = ["## Interrupts, CPU and simulation speed", ""]
    out += _table(["Variant", "Interrupts/s", "Tick/s", "Deadline timer/s",
                   "Time in handlers", "Idle", "Busy", "Sleeps/s",
                   "Host s for the run", "Host s per virtual s"],
                  [[v[k], f"{r['isrs_per_s']:,.0f}", f"{r['tick_isrs_per_s']:,.0f}",
                    f"{r['deadline_isrs_per_s']:,.0f}", f"{r['isr_time_pct']:.2f} %",
                    f"{r['idle_pct']:.1f} %", f"{r['busy_pct']:.1f} %",
                    f"{r['sleeps_per_s']:,.0f}", f"{r['host_s']:.2f}",
                    f"{1 / r['speed']:.3f}"] for k, r in enumerate(results)])
    out += ["", "## Release latency, us: min / mean / max", ""]
    out += _table(["Variant"] + names,
                  [[v[k]] + [f"{r['tasks'][n]['lat_min_us']:.1f} / "
                             f"{r['tasks'][n]['lat_mean_us']:.1f} / "
                             f"{r['tasks'][n]['lat_max_us']:.1f}" for n in names]
                   for k, r in enumerate(results)], right=99)
    out += ["", "## Release latency standard deviation, us", ""]
    out += _table(["Variant"] + names,
                  [[v[k]] + [f"{r['tasks'][n]['lat_std_us']:.1f}" for n in names]
                   for k, r in enumerate(results)])
    out += ["", "## Release latency spread (max - min), us", ""]
    out += _table(["Variant"] + names,
                  [[v[k]] + [f"{r['tasks'][n]['lat_max_us'] - r['tasks'][n]['lat_min_us']:.1f}"
                             for n in names] for k, r in enumerate(results)])
    out += ["", "## Release period min / max, us", ""]
    out += _table(["Variant"] + [f"{n} ({1e6 / rate:.1f})" for n, rate in TASKS],
                  [[v[k]] + [f"{r['tasks'][n]['period_min_us']:.1f} / "
                             f"{r['tasks'][n]['period_max_us']:.1f}" for n in names]
                   for k, r in enumerate(results)], right=99)
    total = sum(rate for _, rate in TASKS) * results[0]["window_s"]
    out += ["", f"## Missed releases (of {total:,})", ""]
    out += _table(["Variant"] + names + ["Total"],
                  [[v[k]] + [f"{int(r['tasks'][n]['missed']):,}" for n in names]
                   + [f"{sum(int(r['tasks'][n]['missed']) for n in names):,}"]
                   for k, r in enumerate(results)])
    pins = list(LED_OF_TASK)
    out += ["", "## Toggling pins: edge phase p2p / std, us, and edges", ""]
    out += _table(["Variant"] + [f"{n} p2p" for n in pins]
                  + [f"{n} std" for n in pins] + [f"{n} edges" for n in pins],
                  [[v[k]] + [f"{r['pins'][n]['phase_p2p_us']:.1f}" for n in pins]
                   + [f"{r['pins'][n]['phase_std_us']:.1f}" for n in pins]
                   + [f"{int(r['pins'][n]['edges']):,}" for n in pins]
                   for k, r in enumerate(results)])
    out += ["", "## Heartbeat on the red LED", ""]
    rows = []
    for k, r in enumerate(results):
        h = r["heart"]
        rows.append([v[k], f"{int(h['beats'])}", "yes" if h["pattern_ok"] else "no",
                     f"{h['lub_ms']['min']:.3f} / {h['lub_ms']['max']:.3f}",
                     f"{h['gap_ms']['min']:.3f} / {h['gap_ms']['max']:.3f}",
                     f"{h['dub_ms']['min']:.3f} / {h['dub_ms']['max']:.3f}",
                     f"{h['period_ms']['min']:.3f} / {h['period_ms']['max']:.3f}",
                     f"{h['phase_p2p_us']:.1f}", f"{h['phase_std_us']:.1f}"])
    out += _table(["Variant", "Beats", "Pattern", "Lub ms (70)", "Gap ms (180)",
                   "Dub ms (70)", "Beat ms (1000)", "Edge phase p2p us",
                   "Edge phase std us"], rows)
    out += ["", f"## Blue LED from the potentiometer (travel {POT} of 4095: "
            f"{POT_DUTY_MS} ms of every {POT_PERIOD_MS} ms)", ""]
    rows = []
    for k, r in enumerate(results):
        b = r["blue"]
        rows.append([v[k], f"{b['duty_pct']:.2f} %",
                     f"{b['pulse_ms']['min']:.3f} / {b['pulse_ms']['max']:.3f}",
                     f"{b['period_ms']['min']:.3f} / {b['period_ms']['max']:.3f}",
                     f"{int(b['edges']):,}"])
    out += _table(["Variant", "Lit", "Pulse ms min / max", "Period ms min / max",
                   "Edges"], rows)
    out += ["", "## Raw counters (PIT counts in the window)", ""]
    out += _table(["Variant", "Epoch", "Idle hook calls", "Idle spinning",
                   "Idle in wait", "In handlers"],
                  [[v[k], f"{r['diag']['epoch']:,}", f"{r['diag']['idle_hook_calls']:,}",
                    f"{r['diag']['idle_spin_counts']:,}",
                    f"{r['diag']['idle_sleep_counts']:,}",
                    f"{r['diag']['isr_counts']:,}"] for k, r in enumerate(results)])
    return "\n".join(out) + "\n"


def main() -> int:
    """Run every variant and write the results.

    Returns
    -------
    int
        0.
    """
    bench_dir = env_path("TB_BENCH_DIR")
    qemu = env_path("TB_QEMU")
    qemu_src = env_path("TB_QEMU_SRC")
    results = []
    for v in VARIANTS:
        run = run_variant(v, bench_dir, qemu, qemu_src, 12.5)
        r = summarize(run)
        results.append(r)
        print(f"{v}: {r['isrs_per_s']:.0f} interrupts/s, busy "
              f"{r['busy_pct']:.1f} %, host {run.host_s:.2f} s")
    (bench_dir / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    (bench_dir / "results.md").write_text(markdown(results))
    print(markdown(results))
    return 0


if __name__ == "__main__":
    sys.exit(main())
