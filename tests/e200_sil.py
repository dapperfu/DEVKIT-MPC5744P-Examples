"""Client for the e200-sim SIL protocol, version 1. Standard library only.

Times are integers in picoseconds. The protocol carries them as decimal strings, and this
module converts both ways, so no value passes through a float.

Purpose: Drive a simulation from pytest and other Python programs.
Reference: Req: API-005, API-006, plans/20261230_215228_e200-sim-parallel-build.md
"""

from __future__ import annotations

import base64
import json
import socket
from collections.abc import Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass
from types import TracebackType
from typing import Any

VERSION = 1
NS = 1_000
US = 1_000_000
MS = 1_000_000_000

Drive = Mapping[str, Any]
LOW: Drive = {"state": "low"}
HIGH: Drive = {"state": "high"}
UNKNOWN: Drive = {"state": "unknown"}
RELEASED: Drive = {"state": "released"}
# A resistor outside the chip. It wins against the pull of a pad and loses against an output.
PULL_DOWN: Drive = {"state": "low", "strength": "resistor"}
PULL_UP: Drive = {"state": "high", "strength": "resistor"}


def analog(microvolts: int) -> Drive:
    return {"state": "analog", "microvolts": str(microvolts)}


class SilError(Exception):
    """An error reply. `code` is one of the codes in docs/protocol.html."""

    def __init__(self, error: Mapping[str, Any]) -> None:
        super().__init__(f"{error['code']}: {error['message']}")
        self.code: str = error["code"]
        self.message: str = error["message"]
        self.committed: int | None = _optional(error.get("committed"))
        self.time: int | None = _optional(error.get("time"))


@dataclass(frozen=True)
class Run:
    """The end of a STEP or RUN_UNTIL. `retired` is keyed by device and core."""

    time: int
    state: str
    reason: str
    stop: Mapping[str, Any]
    retired: Mapping[tuple[str, int], int]


@dataclass(frozen=True)
class Observation:
    """`led` is `on`, `off` or `unknown` for an LED of the board, such as `dut.LED_RED`."""

    endpoint: str
    state: str
    microvolts: int | None
    contention: bool
    led: str | None = None


@dataclass(frozen=True)
class Edge:
    seq: int
    time: int
    endpoint: str
    state: str
    microvolts: int | None
    contention: bool


@dataclass(frozen=True)
class CanFrame:
    time: int
    id: int
    data: bytes
    source: str
    extended: bool = False
    remote: bool = False
    fd: bool = False
    brs: bool = False
    esi: bool = False


def _optional(value: str | None) -> int | None:
    return None if value is None else int(value)


class Client:
    """One connection. The server lets one client at a time control the simulation."""

    def __init__(self, sock: socket.socket) -> None:
        self._sock = sock
        self._reader = sock.makefile("rb")
        self._next_id = 0
        self.edge_cursor = 0
        self.lost_edges = 0
        self.lost_frames = 0
        try:
            self.server = self.call("HELLO", versions=[VERSION], client="e200_sil.py")
        except BaseException:
            self.close()
            raise

    @classmethod
    def tcp(cls, host: str, port: int, timeout: float | None = None) -> Client:
        """Connects over TCP. A timeout has to be longer than the longest run."""
        sock = socket.create_connection((host, port), timeout)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        return cls(sock)

    @classmethod
    def unix(cls, path: str, timeout: float | None = None) -> Client:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(timeout)
        try:
            sock.connect(path)
        except OSError:
            sock.close()
            raise
        return cls(sock)

    def close(self) -> None:
        self._reader.close()
        self._sock.close()

    def __enter__(self) -> Client:
        return self

    def __exit__(
        self,
        kind: type[BaseException] | None,
        error: BaseException | None,
        trace: TracebackType | None,
    ) -> None:
        self.close()

    # ---- Messages ----

    def send(self, op: str, **params: Any) -> str:
        """Sends a request without waiting and returns its id."""
        self._next_id += 1
        request = {"v": VERSION, "id": str(self._next_id), "op": op, "params": params}
        self._sock.sendall(json.dumps(request).encode() + b"\n")
        return str(self._next_id)

    def receive(self, request: str) -> dict[str, Any]:
        """Reads the next reply, which has to answer `request`. Replies come in order."""
        line = self._reader.readline()
        if not line.endswith(b"\n"):
            raise ConnectionError("the server closed the connection")
        reply = json.loads(line)
        if not reply["ok"]:
            raise SilError(reply["error"])
        if reply["id"] != request:
            raise ConnectionError(f"reply {reply['id']!r} does not answer {request!r}")
        result: dict[str, Any] = reply["result"]
        return result

    def call(self, op: str, **params: Any) -> dict[str, Any]:
        """Sends a request and waits for its result. Parameters that are None are left out."""
        given = {k: v for k, v in params.items() if v is not None}
        return self.receive(self.send(op, **given))

    # ---- Setup ----

    def describe(self) -> dict[str, Any]:
        return self.call("DESCRIBE")

    def ready(self) -> dict[str, Any]:
        return self.call("READY")

    def configure(self, config: Mapping[str, Any]) -> None:
        self.call("CONFIGURE", config=config)
        self.edge_cursor = 0

    def load_file(self, device: str, content: bytes, boot: str = "boot_header") -> None:
        """Loads a firmware file, if the server says `load_file` in its HELLO reply."""
        file = base64.b64encode(content).decode()
        self.call("LOAD", device=device, boot=boot, file=file)

    def load_image(
        self, device: str, entry: int, segments: Iterable[tuple[int, bytes]], boot: str = "entry"
    ) -> None:
        parts = [{"address": a, "data": base64.b64encode(d).decode()} for a, d in segments]
        self.call("LOAD", device=device, boot=boot, image={"entry": entry, "segments": parts})

    def reset(self, device: str | None = None) -> None:
        self.call("RESET", device=device)

    # ---- Execution ----

    def _run(self, op: str, **params: Any) -> Run:
        r = self.call(op, **params)
        return Run(
            time=int(r["time"]),
            state=r["state"],
            reason=r["stop"]["reason"],
            stop=r["stop"],
            retired={(c["device"], c["core"]): int(c["retired"]) for c in r["instructions"]},
        )

    def run_until(self, time: int) -> Run:
        return self._run("RUN_UNTIL", until=str(time))

    def run_for(self, duration: int) -> Run:
        return self._run("RUN_UNTIL", **{"for": str(duration)})

    def step(self, device: str, core: int = 0, count: int = 1) -> Run:
        return self._run("STEP", device=device, core=core, count=str(count))

    # ---- Signals ----

    def connect(self, net: str, endpoints: Sequence[str]) -> None:
        self.call("CONNECT", net=net, endpoints=list(endpoints))

    def disconnect(self, endpoint: str) -> None:
        self.call("DISCONNECT", endpoint=endpoint)

    def drive(
        self, endpoint: str, drive: Drive, at: int | None = None, source: str = "client"
    ) -> None:
        when = None if at is None else str(at)
        self.call("DRIVE", source=source, endpoint=endpoint, drive=drive, at=when)

    def release(self, endpoint: str, at: int | None = None, source: str = "client") -> None:
        when = None if at is None else str(at)
        self.call("RELEASE", source=source, endpoint=endpoint, at=when)

    def wave(
        self, tracks: Mapping[str, Iterable[tuple[int, Drive]]], source: str = "client"
    ) -> None:
        """Schedules points of (time, drive) for each endpoint, all or none of them."""
        listed = [
            {"endpoint": e, "points": [{"at": str(t), "drive": d} for t, d in points]}
            for e, points in tracks.items()
        ]
        self.call("WAVE", source=source, tracks=listed)

    def fault(self, name: str, fault: Mapping[str, Any], at: int | None = None) -> None:
        self.call("FAULT", name=name, fault=fault, at=None if at is None else str(at))

    def fault_memory_cell(
        self, device: str, address: int, wrong_bits: int = 1, at: int | None = None
    ) -> None:
        """Makes one or two bits of the doubleword of SRAM or flash at `address` wrong.

        This is a faulty cell and not a write. Only a read shows it, and a write by the firmware
        repairs it. `ready()` lists such faults under `memory_cell_faults`.
        """
        fault = {"kind": "memory_cell", "device": device, "address": address}
        self.fault("memory cell", {**fault, "wrong_bits": wrong_bits}, at)

    def fault_core(
        self,
        name: str,
        device: str,
        core: str,
        target: str,
        mask: int,
        mode: str = "flip",
        after_instructions: int | None = None,
        at: int | None = None,
    ) -> None:
        """Makes bits of core 0 (`main`) or its `checker` wrong, as a hardware fault does.

        `target` is a register such as `r3`, or `address`, `write_data` or `read_data` of the next
        access. `mode` is `flip`, `stuck_high` or `stuck_low`. `fault(name, {"kind": "clear"})` ends
        a fault that sticks. `ready()` lists such faults with their outcome under `core_faults`.
        """
        fault = {"kind": "core", "device": device, "core": core, "target": target}
        fault |= {"mask": str(mask), "mode": mode}
        if after_instructions is not None:
            fault["after_instructions"] = str(after_instructions)
        self.fault(name, fault, at)

    def observe(self, *endpoints: str) -> list[Observation]:
        r = self.call("OBSERVE", endpoints=endpoints)
        return [
            Observation(
                o["endpoint"],
                o["state"],
                _optional(o.get("microvolts")),
                o["contention"],
                o.get("led"),
            )
            for o in r["observations"]
        ]

    def capture(self, *endpoints: str) -> None:
        self.call("CAPTURE", endpoints=endpoints)

    def edges(self) -> Iterator[Edge]:
        """All captured edges that were not returned yet. `lost_edges` counts dropped ones."""
        more = True
        while more:
            r = self.call("EDGE_BATCH", cursor=str(self.edge_cursor))
            self.edge_cursor = int(r["next"])
            self.lost_edges += int(r["lost"])
            more = r["more"]
            for e in r["edges"]:
                yield Edge(
                    int(e["seq"]),
                    int(e["time"]),
                    e["endpoint"],
                    e["state"],
                    _optional(e.get("microvolts")),
                    e["contention"],
                )

    # ---- CAN ----

    def can_send(
        self, network: str, id: int, data: bytes, at: int | None = None, **flags: bool
    ) -> None:
        """Queues a frame. Flags are `extended`, `remote`, `fd`, and with `fd` also `brs` and `esi`."""
        when = None if at is None else str(at)
        self.call("CAN_SEND", network=network, id=id, data=data.hex(), at=when, **flags)

    def can_receive(self, network: str, cursor: int = 0) -> tuple[list[CanFrame], int]:
        """Frames completed since `cursor`, and the next cursor. `lost_frames` counts dropped ones."""
        r = self.call("CAN_RECEIVE", network=network, cursor=str(cursor))
        self.lost_frames += int(r["lost"])
        frames = [
            CanFrame(**{**f, "time": int(f["time"]), "data": bytes.fromhex(f["data"])})
            for f in r["frames"]
        ]
        return frames, int(r["next"])

    # ---- State ----

    def snapshot(self) -> bytes:
        return base64.b64decode(self.call("SNAPSHOT")["data"])

    def restore(self, data: bytes) -> None:
        """Restores a snapshot. Edges are read from the start of the capture again."""
        self.call("RESTORE", data=base64.b64encode(data).decode())
        self.edge_cursor = 0
