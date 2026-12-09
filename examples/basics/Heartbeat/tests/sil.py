"""Run the Heartbeat image in QEMU in lockstep and record what it does.

The SIL runner of the Heartbeat tests. It starts the e200 fork's
``devkit-mpc5744p`` machine with

- the harness interface (``sil=``, strict lockstep, ``-icount``), through
  ``scripts/e200_sil.py`` of the QEMU source tree: the RGB LED changes,
  each with its virtual time in nanoseconds;
- FlexCAN_0 on a ``vcan0`` SocketCAN interface: the frames;
- QMP: reads of ``heartbeat_diag`` in guest RAM, which the firmware fills.

Every time is virtual time (``QEMU_CLOCK_VIRTUAL`` with ``-icount``),
never host time. A CAN frame carries no virtual time of its own: it is
stamped with the end of the lockstep quantum in which it was read, so its
resolution is one quantum (``quantum_ns``).

Environment
-----------
HB_QEMU
    The e200 fork's ``qemu-system-ppc``.
HB_QEMU_SRC
    Its source tree, for ``scripts/e200_sil.py`` and
    ``plans/devkit-mpc5744p-nets.tsv``.
HB_ELF, HB_NM
    The image and an nm that reads it.

The tests run in a user and network namespace of their own
(``unshare -Urn``, see the Makefile), where they create ``vcan0``.
"""

from __future__ import annotations

import errno
import json
import os
import select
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

MS = 1_000_000
S = 1_000_000_000
IFACE = "vcan0"
DIAG_WORDS = 108          # sizeof(hb_diag_t) / 4, see include/heartbeats.h
TASK_WORDS = 11           # hb_task_timing_t
MSG_WORDS = 4             # hb_msg_stats_t
TASK_NAMES = ["HeartbeatU32Task", "HeartbeatU16Task", "HeartbeatU8IncTask",
              "HeartbeatU8DecTask", "LedRedTask", "LedGreenTask",
              "LedBlueTask"]
MSG_NAMES = ["U32_Inc", "U16_Inc", "U8_Inc", "U8_Dec"]
LEDS = {"red": "led:D7-red", "green": "led:D7-green", "blue": "led:D7-blue"}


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
        If the variable is not set.
    """
    value = os.environ.get(name, "")
    if not value:
        raise RuntimeError(f"{name} is not set (see tests/sil.py)")
    return Path(value)


def load_e200_sil(qemu_src: Path) -> ModuleType:
    """Import ``scripts/e200_sil.py`` from the QEMU source tree.

    Parameters
    ----------
    qemu_src : Path
        The e200 fork's source tree.

    Returns
    -------
    ModuleType
        The ``e200_sil`` module.
    """
    sys.path.insert(0, str(qemu_src / "scripts"))
    import e200_sil  # type: ignore[import-not-found]
    mod: ModuleType = e200_sil
    return mod


@dataclass
class Frame:
    """A CAN frame read from ``vcan0``.

    Attributes
    ----------
    t : int
        Virtual time, ns: the end of the quantum it was read in.
    can_id : int
        Identifier.
    data : bytes
        Payload, DLC bytes.
    """

    t: int
    can_id: int
    data: bytes


@dataclass
class Run:
    """What one run recorded.

    Attributes
    ----------
    start_t : int
        Virtual time of the first SYNC, ns.
    end_t : int
        Virtual time of the last SYNC, ns.
    frames : list[Frame]
        CAN frames, in the order read.
    led_edges : dict[str, list[tuple[int, str]]]
        Per colour, (virtual time ns, value) of every reported change.
    diag : dict[str, Any]
        ``heartbeat_diag`` decoded at the end.
    messages : list[dict[str, Any]]
        Every harness event (OBSERVE, ...), for determinism checks.
    """

    start_t: int
    end_t: int
    frames: list[Frame] = field(default_factory=list)
    led_edges: dict[str, list[tuple[int, str]]] = field(default_factory=dict)
    diag: dict[str, Any] = field(default_factory=dict)
    messages: list[dict[str, Any]] = field(default_factory=list)

    def ids(self, can_id: int) -> list[Frame]:
        """Frames of one identifier.

        Parameters
        ----------
        can_id : int
            Identifier.

        Returns
        -------
        list[Frame]
            Its frames in order.
        """
        return [f for f in self.frames if f.can_id == can_id]


def decode_diag(words: list[int]) -> dict[str, Any]:
    """Decode ``heartbeat_diag`` from its 32-bit words.

    Parameters
    ----------
    words : list[int]
        ``DIAG_WORDS`` big-endian words as read from guest RAM.

    Returns
    -------
    dict[str, Any]
        The fields by name; tasks and messages as nested dicts.
    """
    def s32(v: int) -> int:
        return v - (1 << 32) if v & 0x80000000 else v

    out: dict[str, Any] = {"magic": words[0], "version": words[1]}
    i = 2
    tasks: dict[str, dict[str, int]] = {}
    for name in TASK_NAMES:
        w = words[i:i + TASK_WORDS]
        tasks[name] = {
            "releases": w[0], "missed": w[1], "period_min": w[2],
            "period_max": w[3], "dev_sum": s32(w[4]),
            "dev_sq": (w[5] << 32) | w[6], "phase_last": s32(w[7]),
            "phase_min": s32(w[8]), "phase_max": s32(w[9]),
            "stack_free_min": w[10],
        }
        i += TASK_WORDS
    out["task"] = tasks
    msgs: dict[str, dict[str, int]] = {}
    for name in MSG_NAMES:
        w = words[i:i + MSG_WORDS]
        msgs[name] = {"queued": w[0], "overflow": w[1], "sent": w[2],
                      "aborted": w[3]}
        i += MSG_WORDS
    out["msg"] = msgs
    for name in ("queue_high_water", "tx_timeouts", "can_error_irqs",
                 "can_bus_off", "can_ecr_last", "can_esr1_last",
                 "submit_min", "submit_max", "submit_sum", "submit_count",
                 "can_tx_stack_free_min", "idle_stack_free_min",
                 "idle_hook_calls"):
        out[name] = words[i]
        i += 1
    assert i == DIAG_WORDS, i
    return out


class Qmp:
    """A minimal QMP client on a Unix socket."""

    def __init__(self, path: Path) -> None:
        """Connect and leave capabilities negotiation.

        Parameters
        ----------
        path : Path
            QMP socket.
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
        """Run a QMP command.

        Parameters
        ----------
        name : str
            Command.
        **args : Any
            Its arguments.

        Returns
        -------
        Any
            The ``return`` value.
        """
        self.file.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.file.flush()
        while True:
            reply = json.loads(self.file.readline())
            if "return" in reply:
                return reply["return"]
            if "error" in reply:
                raise RuntimeError(f"QMP {name}: {reply['error']}")

    def read_words(self, addr: int, count: int) -> list[int]:
        """Read 32-bit words of guest physical memory.

        Parameters
        ----------
        addr : int
            Address.
        count : int
            Number of words.

        Returns
        -------
        list[int]
            The words, as the guest (big-endian) sees them.
        """
        with tempfile.TemporaryDirectory(prefix="heartbeat-qmp-") as tmp:
            dump = Path(tmp) / "mem"
            self.command("pmemsave", val=addr, size=4 * count,
                         filename=str(dump))
            data = dump.read_bytes()
        return list(struct.unpack(f">{count}I", data[:4 * count]))

    def close(self) -> None:
        """Close the connection."""
        self.file.close()
        self.sock.close()


def ensure_vcan() -> None:
    """Create and raise ``vcan0`` in this network namespace if missing."""
    if subprocess.run(["ip", "link", "show", IFACE],
                      capture_output=True).returncode != 0:
        subprocess.run(["ip", "link", "add", IFACE, "type", "vcan"], check=True)
    subprocess.run(["ip", "link", "set", IFACE, "up"], check=True)


def set_vcan(up: bool) -> None:
    """Take ``vcan0`` down (the bus is gone) or bring it back up.

    Parameters
    ----------
    up : bool
        True for up.
    """
    subprocess.run(["ip", "link", "set", IFACE, "up" if up else "down"],
                   check=True)


class Machine:
    """One QEMU process with its harness, CAN socket and QMP connection."""

    def __init__(self, elf: Path, *, quantum_ns: int = MS,
                 ext_12v: bool = True) -> None:
        """Start QEMU, stopped in strict lockstep until the first step.

        Parameters
        ----------
        elf : Path
            Image to run.
        quantum_ns : int
            Lockstep quantum, ns.
        ext_12v : bool
            12 V at the barrel jack (the SBC's CAN transceiver supply).
        """
        self.qemu = env_path("HB_QEMU")
        qemu_src = env_path("HB_QEMU_SRC")
        self.sil = load_e200_sil(qemu_src)
        nets = qemu_src / "plans" / "devkit-mpc5744p-nets.tsv"
        self.tmp = tempfile.TemporaryDirectory(prefix="heartbeat-sil-")
        sil_path = Path(self.tmp.name) / "sil"
        qmp_path = Path(self.tmp.name) / "qmp"
        ensure_vcan()
        self.can = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
        self.can.bind((IFACE,))
        self.can.setblocking(False)
        # QEMU's warnings go to a file: a pipe nobody reads would fill up
        # (one warning per lost frame while vcan0 is down) and stop QEMU
        self.stderr_path = Path(self.tmp.name) / "qemu.log"
        self.stderr = open(self.stderr_path, "wb")
        machine = "devkit-mpc5744p,sil=sil,sil-strict=on,canbus0=canbus0"
        if not ext_12v:
            machine += ",ext-12v=off"
        self.proc = subprocess.Popen([
            str(self.qemu), "-M", machine,
            "-object", "can-bus,id=canbus0",
            "-object", f"can-host-socketcan,id=canhost0,if={IFACE},canbus=canbus0",
            "-chardev", f"socket,id=sil,path={sil_path},server=on,wait=off",
            "-qmp", f"unix:{qmp_path},server=on,wait=off",
            "-icount", "shift=4,sleep=off",
            "-display", "none", "-monitor", "none", "-serial", "null",
            "-kernel", str(elf)], stderr=self.stderr)
        self.h: Any = self.sil.Harness(str(sil_path), timeout=120)
        self.qmp = Qmp(qmp_path)
        self.quantum = quantum_ns
        self.h.hello(mode="lockstep", quantum_ns=quantum_ns,
                     map_hash=self.sil.map_hash(str(nets)))
        self.run = Run(start_t=self.h.sync["t"], end_t=self.h.sync["t"],
                       led_edges={c: [] for c in LEDS})
        self.diag_addr = self._symbol(elf, "heartbeat_diag")

    @staticmethod
    def _symbol(elf: Path, name: str) -> int:
        nm = os.environ.get("HB_NM", "nm")
        out = subprocess.run([nm, str(elf)], check=True, capture_output=True,
                             text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[2] == name:
                return int(parts[0], 16)
        raise RuntimeError(f"{name} not in {elf}")

    def _drain_can(self, t: int) -> None:
        while True:
            ready, _, _ = select.select([self.can], [], [], 0)
            if not ready:
                return
            try:
                raw = self.can.recv(16)
            except OSError as err:
                if err.errno == errno.ENETDOWN:   # vcan0 taken down
                    return
                raise
            can_id, dlc = struct.unpack("=IB", raw[:5])
            self.run.frames.append(Frame(t, can_id & 0x1FFFFFFF,
                                         bytes(raw[8:8 + dlc])))

    def _collect_events(self) -> None:
        by_id = {v: k for k, v in LEDS.items()}
        for msg in self.h.events:
            self.run.messages.append(msg)
            edges = msg["edges"] if msg["type"] == "EDGE_BATCH" else [msg]
            for e in edges:
                if e.get("type", "OBSERVE") == "OBSERVE" and e.get("id") in by_id:
                    self.run.led_edges[by_id[e["id"]]].append((e["t"], e["value"]))
        self.h.events.clear()

    def advance(self, ns: int) -> None:
        """Run the machine on for a time, one quantum at a time.

        Parameters
        ----------
        ns : int
            Virtual time to run, ns; a multiple of the quantum.
        """
        until = self.h.sync["t"] + ns
        while self.h.sync["t"] < until:
            self.h.step()
            self._drain_can(self.h.sync["t"])
            self._collect_events()
        self.run.end_t = self.h.sync["t"]

    def read_diag(self) -> dict[str, Any]:
        """Read and decode ``heartbeat_diag`` now.

        Returns
        -------
        dict[str, Any]
            The decoded record (also kept in ``run.diag``).
        """
        self.run.diag = decode_diag(self.qmp.read_words(self.diag_addr,
                                                        DIAG_WORDS))
        return self.run.diag

    def reset(self) -> None:
        """Reset the machine through the harness (RESET)."""
        self.h.reset()

    def close(self) -> None:
        """Stop QEMU and release everything."""
        try:
            self.qmp.close()
            self.h.close()
        finally:
            self.proc.kill()
            self.proc.wait()
            self.can.close()
            self.stderr.close()
            self.qemu_log = self.stderr_path.read_text(errors="replace")
            self.tmp.cleanup()


def run_for(elf: Path, seconds: float, *, quantum_ns: int = MS,
            ext_12v: bool = True) -> Run:
    """Start a machine, run it, read the diagnostics, stop it.

    Parameters
    ----------
    elf : Path
        Image.
    seconds : float
        Virtual time to run.
    quantum_ns : int
        Lockstep quantum, ns.
    ext_12v : bool
        12 V at the barrel jack.

    Returns
    -------
    Run
        What was recorded.
    """
    m = Machine(elf, quantum_ns=quantum_ns, ext_12v=ext_12v)
    try:
        m.advance(int(seconds * S) // quantum_ns * quantum_ns)
        m.read_diag()
        return m.run
    finally:
        m.close()
