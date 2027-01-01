"""The DEVKIT-MPC5744P on e200-rs, for the tests of the examples.

    with Board("Blink5.elf") as board:
        board.pot(2000)                     # RV1, in counts of a 12-bit ADC
        frame = board.can.recv(16)          # as a raw SocketCAN socket

Time is the virtual time of the emulator, and it moves only while something
waits: in run(), or in can.recv() until a frame comes. So a busy computer
changes nothing, and the same test gives the same result again.

Needs ``e200-sim``, in PATH or named by E200_SIM:
https://github.com/dapperfu/e200-emu-rs
"""

from __future__ import annotations

import collections
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from e200_sil import HIGH, LOW, MS, Client, analog

CAN_FRAME = struct.Struct("=IB3x8s")
VREF_UV = 3_300_000


def find_sim() -> str | None:
    """Path of ``e200-sim``, or None."""
    return os.environ.get("E200_SIM") or shutil.which("e200-sim")


class Uart:
    """Reads the characters that a pin sends, 8N1."""

    def __init__(self, baud: int) -> None:
        self.bit = 1e12 / baud
        self.data = bytearray()
        self.times: list[int] = []          # of the start bits, in ps
        self._edges: collections.deque[tuple[int, bool]] = collections.deque()
        self._level = True

    def edge(self, when: int, level: bool) -> None:
        self._edges.append((when, level))

    def decode(self, now: int) -> None:
        """Take the characters whose stop bit has begun by now."""
        edges = self._edges
        while True:
            while edges and (edges[0][1] or not self._level):
                self._level = edges.popleft()[1]
            if not edges or edges[0][0] + 9.5 * self.bit > now:
                return
            start, level, bits = edges[0][0], True, []
            for i in range(10):
                while edges and edges[0][0] <= start + (i + 0.5) * self.bit:
                    level = edges.popleft()[1]
                bits.append(level)
            self._level = level
            if not bits[0] and bits[9]:
                self.data.append(sum(b << i for i, b in enumerate(bits[1:9])))
                self.times.append(start)

    @property
    def text(self) -> str:
        return self.data.decode("ascii", "replace")


class CanSocket:
    """A CAN network of the board with the calls of a raw SocketCAN socket."""

    def __init__(self, board: Board, network: str) -> None:
        self.board, self.network = board, network
        self.timeout: float | None = None
        self.cursor = 0
        self.frames: collections.deque[tuple[int, bytes]] = collections.deque()

    def settimeout(self, seconds: float | None) -> None:
        """In virtual time"""
        self.timeout = seconds

    def send(self, frame: bytes) -> None:
        can_id, dlc, data = CAN_FRAME.unpack(frame)
        self.board.sim.can_send(self.network, can_id & 0x1FFFFFFF, data[:dlc],
                                extended=bool(can_id & 0x80000000))

    def poll(self) -> None:
        frames, self.cursor = self.board.sim.can_receive(self.network, self.cursor)
        if self.board.sim.lost_frames:
            raise RuntimeError("the emulator lost CAN frames: use a shorter step")
        for f in frames:
            if f.source.startswith("dut"):
                can_id = f.id | (0x80000000 if f.extended else 0)
                self.frames.append((f.time, CAN_FRAME.pack(can_id, len(f.data),
                                                           f.data.ljust(8, b"\0"))))

    def recv_at(self) -> tuple[int, bytes]:
        """The next frame and the time it ended, in ps"""
        end = None if self.timeout is None else self.board.time + round(self.timeout * 1e12)
        while not self.frames:
            if end is not None and self.board.time >= end:
                raise socket.timeout("timed out")
            self.board.run(min(self.board.step, end - self.board.time if end is not None
                               else self.board.step))
        return self.frames.popleft()

    def recv(self, _size: int = 16) -> bytes:
        return self.recv_at()[1]

    def close(self) -> None:
        pass


class Board:
    """One board with one program, running from reset.

    step: how often frames and edges are fetched, in ps. args: more options of
    ``e200-sim serve``. uart: pad and baud rate of a UART to read into .uart.
    """

    def __init__(self, elf: str | Path, step: int = MS, args: tuple[str, ...] = (),
                 uart: tuple[str, int] | None = None, networks: tuple[str, ...] = ("CAN0",),
                 timing: str = "instruction-timed") -> None:
        sim = find_sim()
        if sim is None:
            raise SystemExit("e200-sim is not in PATH. Install it from "
                             "https://github.com/dapperfu/e200-emu-rs, or name it in E200_SIM")
        self.step, self.time = step, 0
        self.edges: dict[str, list[tuple[int, str]]] = {}
        self.uart = Uart(uart[1]) if uart else None
        self._uart_pin = "dut." + uart[0] if uart else None
        self._captured: list[str] = []
        self._tmp = tempfile.TemporaryDirectory(prefix="e200_")
        path = os.path.join(self._tmp.name, "sim")
        self.proc = subprocess.Popen(
            [sim, "serve", str(elf), "--board", "DEVKIT-MPC5744P", "--timing", timing,
             "--unix", path, "--once", *args], stdout=subprocess.DEVNULL)
        try:
            while True:
                if self.proc.poll() is not None:
                    raise RuntimeError("e200-sim ended with %d" % self.proc.returncode)
                try:
                    self.sim = Client.unix(path, 900)
                    break
                except (FileNotFoundError, ConnectionRefusedError):
                    time.sleep(0.01)        # it does not listen yet
        except BaseException:
            self.close()
            raise
        self.cans = {n: CanSocket(self, "dut." + n) for n in networks}
        self.can = self.cans[networks[0]] if networks else None
        if self._uart_pin:
            self._capture(self._uart_pin)

    def __enter__(self) -> Board:
        return self

    def __exit__(self, *_exc: object) -> None:
        self.close()

    def close(self) -> None:
        self.proc.terminate()
        self.proc.wait(10)
        self._tmp.cleanup()

    def _capture(self, *endpoints: str) -> None:
        self._captured += [e for e in endpoints if e not in self._captured]
        self.sim.capture(*self._captured)

    def watch(self, *pins: str) -> None:
        """Record the edges of these pins or parts in .edges[pin], as (ps, state)"""
        for p in pins:
            self.edges.setdefault(p, [])
        self._capture(*("dut." + p for p in pins))

    def now(self) -> float:
        """Virtual time in seconds"""
        return self.time * 1e-12

    def run(self, duration: int) -> None:
        """Let this many ps pass."""
        end = self.time + duration
        while self.time < end:
            run = self.sim.run_until(min(end, self.time + self.step))
            if run.reason != "time_reached":
                raise RuntimeError("the emulator stopped at %.6f s: %s" % (run.time * 1e-12, run.stop))
            self.time = run.time
            if self._captured:
                for e in self.sim.edges():
                    if e.endpoint == self._uart_pin:
                        self.uart.edge(e.time, e.state != "low")
                    if e.endpoint[4:] in self.edges:
                        self.edges[e.endpoint[4:]].append((e.time, e.state))
                if self.sim.lost_edges:
                    raise RuntimeError("the emulator lost edges: use a shorter step")
            if self.uart:
                self.uart.decode(self.time)
            for can in self.cans.values():
                can.poll()

    def pot(self, counts: int) -> None:
        """Turn RV1, in counts of the 12-bit ADC"""
        self.sim.drive("dut.RV1", analog((2 * counts + 1) * VREF_UV // 8192))

    def button(self, name: str, pressed: bool) -> None:
        """SW1 or SW2"""
        self.sim.drive("dut." + name, HIGH if pressed else LOW)

    def state(self, pin: str) -> str:
        """low, high, ... of a pin; on or off of an LED of the board"""
        o = self.sim.observe("dut." + pin)[0]
        return o.led or o.state
