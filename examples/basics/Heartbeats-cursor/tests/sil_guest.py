"""Boot Heartbeats-cursor under QEMU and read guest state.

Timing checks use ``heartbeat_diag.tick``, which the idle hook copies from
the FreeRTOS tick. ``time.time`` is only a hang timeout. The gdb stub is a
small remote-protocol client: QMP pauses the guest, then memory is read
while it is stopped.
"""

from __future__ import annotations

import json
import os
import socket
import struct
import subprocess
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import IO, Any

ROOT = Path(__file__).resolve().parents[1]
TASK_NAMES = (
    "u32",
    "u16",
    "u8_inc",
    "u8_dec",
    "led_red",
    "led_green",
    "led_blue",
    "can_tx",
)
MSG_NAMES = ("u32", "u16", "u8_inc", "u8_dec")
TASK_BYTES = 0x40
MSG_BYTES = 0x28
MSG_OFFSET = 0x200
DIAG_BYTES = 0x2C8
TICK_OFFSET = 0x2B8
LED_OFFSET = 0x2C4
GPDO_RGB = 0xFFFC132B
INTC_PSR_TX = 0xFC040474
COUNTER_BYTES = 8
ORIGINAL_COUNTERS = bytes((0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF))
ROLLOVER_COUNTERS = bytes((0xFF, 0xFF, 0xFF, 0xFE, 0xFF, 0xFE, 0xFE, 0x01))


@dataclass
class TaskDiag:
    """One periodic task, as stored in ``heartbeat_diag.task``."""

    name: str
    releases: int
    missed: int
    periods: int
    period_min_pit: int
    period_max_pit: int
    phase_min_ticks: int
    phase_max_ticks: int
    stack_free_words: int
    last_level: int


@dataclass
class MsgDiag:
    """One CAN producer, as stored in ``heartbeat_diag.msg``."""

    name: str
    queued: int
    submitted: int
    sent: int
    dropped: int
    aborted: int
    latency_samples: int


@dataclass
class Diag:
    """Decoded ``heartbeat_diag`` object."""

    tick: int
    tasks: list[TaskDiag]
    messages: list[MsgDiag]
    queue_high_water: int
    queue_overflow: int
    flexcan_errors: int
    flexcan_busoff: int
    stack_overflow: int
    idle_stack_free_words: int
    led_red: int
    led_green: int
    led_blue: int

    def task(self, name: str) -> TaskDiag:
        """Return the task record with this name.

        Parameters
        ----------
        name
            Entry of ``TASK_NAMES``.

        Returns
        -------
        TaskDiag
            Matching record.
        """
        for item in self.tasks:
            if item.name == name:
                return item
        raise KeyError(name)

    def message(self, name: str) -> MsgDiag:
        """Return the message record with this name.

        Parameters
        ----------
        name
            Entry of ``MSG_NAMES``.

        Returns
        -------
        MsgDiag
            Matching record.
        """
        for item in self.messages:
            if item.name == name:
                return item
        raise KeyError(name)


@dataclass
class GpioSample:
    """One stopped-guest sample of the RGB pad data registers."""

    tick: int
    raw: bytes
    releases: tuple[int, int, int]


def pad_levels(releases: tuple[int, int, int]) -> bytes:
    """Active-low pad levels after this many toggles from off.

    Parameters
    ----------
    releases
        Red, green and blue release counts. The pads start at off (1).

    Returns
    -------
    bytes
        Three pad values, red then green then blue.
    """
    return bytes(1 if count % 2 == 0 else 0 for count in releases)


@dataclass
class RunResult:
    """Frames and diagnostics captured up to a guest tick."""

    diag: Diag
    frames: list[tuple[int, bytes]]
    gpio: list[GpioSample] = field(default_factory=list)
    gpio_error: str | None = None
    settled_phase_max: dict[str, int] = field(default_factory=dict)


def _u32(blob: bytes, offset: int) -> int:
    return int.from_bytes(blob[offset : offset + 4], "big")


def _i32(blob: bytes, offset: int) -> int:
    return int.from_bytes(blob[offset : offset + 4], "big", signed=True)


def decode_diag(blob: bytes) -> Diag:
    """Decode a big-endian ``heartbeat_diag_t``.

    Parameters
    ----------
    blob
        ``DIAG_BYTES`` from guest RAM. Layout matches the e200 ABI
        (``int64_t`` aligned to 8).

    Returns
    -------
    Diag
        Tick, per-task releases and per-message transmit counts.
    """
    if len(blob) < DIAG_BYTES:
        raise ValueError(f"diag is {len(blob)} bytes, need {DIAG_BYTES}")
    tasks: list[TaskDiag] = []
    for index, name in enumerate(TASK_NAMES):
        base = index * TASK_BYTES
        tasks.append(
            TaskDiag(
                name=name,
                releases=_u32(blob, base),
                missed=_u32(blob, base + 4),
                periods=_u32(blob, base + 8),
                period_min_pit=_u32(blob, base + 12),
                period_max_pit=_u32(blob, base + 16),
                phase_min_ticks=_i32(blob, base + 0x2C),
                phase_max_ticks=_i32(blob, base + 0x30),
                stack_free_words=_u32(blob, base + 0x34),
                last_level=blob[base + 0x38],
            )
        )
    messages: list[MsgDiag] = []
    for index, name in enumerate(MSG_NAMES):
        base = MSG_OFFSET + index * MSG_BYTES
        messages.append(
            MsgDiag(
                name=name,
                queued=_u32(blob, base),
                submitted=_u32(blob, base + 4),
                sent=_u32(blob, base + 8),
                dropped=_u32(blob, base + 12),
                aborted=_u32(blob, base + 16),
                latency_samples=_u32(blob, base + 20),
            )
        )
    return Diag(
        tick=_u32(blob, TICK_OFFSET),
        tasks=tasks,
        messages=messages,
        queue_high_water=_u32(blob, 0x2A0),
        queue_overflow=_u32(blob, 0x2A4),
        flexcan_errors=_u32(blob, 0x2A8),
        flexcan_busoff=_u32(blob, 0x2AC),
        stack_overflow=_u32(blob, 0x2BC),
        idle_stack_free_words=_u32(blob, 0x2C0),
        led_red=blob[LED_OFFSET],
        led_green=blob[LED_OFFSET + 1],
        led_blue=blob[LED_OFFSET + 2],
    )


def symbols(nm: str, elf: Path, names: tuple[str, ...]) -> dict[str, int]:
    """Resolve absolute symbol addresses.

    Parameters
    ----------
    nm
        ``llvm-nm`` or ``nm``.
    elf
        Image to read.
    names
        Symbols that must all be present.

    Returns
    -------
    dict[str, int]
        Name to address.
    """
    out = subprocess.check_output([nm, str(elf)], text=True)
    found: dict[str, int] = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in names:
            found[parts[2]] = int(parts[0], 16)
    missing = [name for name in names if name not in found]
    if missing:
        raise RuntimeError(f"{elf} is missing {', '.join(missing)}")
    return found


def _load_segments(elf: bytes) -> list[tuple[int, int, int, int]]:
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 2:
        raise RuntimeError("expected a 32-bit big-endian ELF")
    phoff = struct.unpack_from(">I", elf, 28)[0]
    phentsize = struct.unpack_from(">H", elf, 42)[0]
    phnum = struct.unpack_from(">H", elf, 44)[0]
    loads: list[tuple[int, int, int, int]] = []
    for index in range(phnum):
        entry = phoff + index * phentsize
        p_type, p_offset, p_vaddr, p_paddr, p_filesz = struct.unpack_from(">IIIII", elf, entry)
        if p_type == 1 and p_filesz:
            loads.append((p_offset, p_vaddr, p_paddr, p_filesz))
    return loads


def patch_counters(src: Path, dst: Path, nm: str) -> None:
    """Write the near-rollover counter initialisers into a copy of the ELF.

    The bytes live in the ``.data`` load segment. Its virtual address is the
    RAM location and its physical address is the flash image startup copies
    from. Both views share this file offset.

    Parameters
    ----------
    src
        Unmodified Heartbeats ELF.
    dst
        Copy to boot.
    nm
        Tool used to find ``heartbeat_counters`` and the data load symbols.
    """
    image = bytearray(src.read_bytes())
    sym = symbols(
        nm,
        src,
        ("heartbeat_counters", "__DATA_ROM_ADDR", "__DATA_SRAM_ADDR"),
    )
    vma = sym["heartbeat_counters"]
    lma = sym["__DATA_ROM_ADDR"] + (vma - sym["__DATA_SRAM_ADDR"])
    offsets: set[int] = set()
    for file_off, virt, phys, size in _load_segments(bytes(image)):
        if virt <= vma < virt + size:
            offsets.add(file_off + (vma - virt))
        if phys <= lma < phys + size:
            offsets.add(file_off + (lma - phys))
    if not offsets:
        raise RuntimeError("heartbeat_counters is not in a load segment")
    for offset in offsets:
        current = bytes(image[offset : offset + COUNTER_BYTES])
        if current != ORIGINAL_COUNTERS:
            raise RuntimeError(
                f"counters at file offset {offset:#x} are {current.hex()}, "
                f"expected {ORIGINAL_COUNTERS.hex()}"
            )
        image[offset : offset + COUNTER_BYTES] = ROLLOVER_COUNTERS
    dst.write_bytes(image)


class Rsp:
    """Minimal gdb remote-protocol client for one stopped guest."""

    def __init__(self, port: int) -> None:
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=5)
        self.sock.settimeout(5)
        self.buf = b""
        self.cmd("qSupported")
        self.cmd("?")

    def _recv(self) -> None:
        chunk = self.sock.recv(65536)
        if not chunk:
            raise RuntimeError("gdb stub closed")
        self.buf += chunk

    def _packet(self) -> bytes:
        while True:
            if not self.buf:
                self._recv()
            if self.buf[:1] in (b"+", b"-"):
                self.buf = self.buf[1:]
                continue
            if self.buf[:1] != b"$":
                self.buf = self.buf[1:]
                continue
            while b"#" not in self.buf:
                self._recv()
            end = self.buf.index(b"#")
            payload = self.buf[1:end]
            self.buf = self.buf[end + 3 :]
            self.sock.sendall(b"+")
            return payload

    def cmd(self, text: str) -> bytes:
        """Send one packet and return the payload.

        Parameters
        ----------
        text
            Remote-protocol command, without ``$`` or the checksum.

        Returns
        -------
        bytes
            Reply payload.
        """
        data = text.encode()
        checksum = sum(data) & 0xFF
        self.sock.sendall(b"$" + data + b"#%02x" % checksum)
        return self._packet()

    def read(self, address: int, length: int) -> bytes:
        """Read guest memory.

        Parameters
        ----------
        address
            Guest physical address.
        length
            Byte count.

        Returns
        -------
        bytes
            Memory contents.
        """
        reply = self.cmd(f"m{address:x},{length:x}")
        if reply.startswith(b"E"):
            raise RuntimeError(f"gdb read {address:#x} failed: {reply!r}")
        return bytes.fromhex(reply.decode())

    def write(self, address: int, data: bytes) -> None:
        """Write guest memory.

        Parameters
        ----------
        address
            Guest physical address.
        data
            Bytes to store, big-endian for multi-byte registers.
        """
        reply = self.cmd(f"M{address:x},{len(data):x}:{data.hex()}")
        if reply != b"OK":
            raise RuntimeError(f"gdb write {address:#x} failed: {reply!r}")

    def cont(self) -> bytes:
        """Continue the guest and wait until the stub reports a stop.

        Returns
        -------
        bytes
            Stop reply.
        """
        self.sock.settimeout(30)
        try:
            self.buf = b""
            reply = self.cmd("c")
            if reply == b"OK":
                reply = self._packet()
            return reply
        finally:
            self.sock.settimeout(5)

    def step(self) -> bytes:
        """Execute one instruction and wait for the stop reply.

        Returns
        -------
        bytes
            Stop reply.
        """
        self.sock.settimeout(30)
        try:
            self.buf = b""
            reply = self.cmd("s")
            if reply == b"OK":
                reply = self._packet()
            return reply
        finally:
            self.sock.settimeout(5)


class Guest:
    """One QEMU ``devkit-mpc5744p`` process."""

    def __init__(self, elf: Path, qemu: str, nm: str, peer: bool) -> None:
        self.elf = elf
        self.qemu = qemu
        self.nm = nm
        self.peer = peer
        self.proc: subprocess.Popen[bytes] | None = None
        self.rsp: Rsp | None = None
        self.qmp_file: IO[str] | None = None
        self.can: socket.socket | None = None
        self.frames: list[tuple[int, bytes]] = []
        self.gpio: list[GpioSample] = []
        self.gpio_error: str | None = None
        self._frame_lock = threading.Lock()
        self._stop_read = threading.Event()
        self._reader: threading.Thread | None = None
        self._diag_addr = 0
        self._tick_isr = 0
        self._tick_addr = 0
        self._breakpoint = False
        self._on_breakpoint = False
        self._qmp_path = ""
        self._port = 0

    def start(self) -> None:
        """Create vcan0 when a peer is required, then start QEMU."""
        sym = symbols(self.nm, self.elf, ("heartbeat_diag", "vPortTickISR", "xTickCount"))
        self._diag_addr = sym["heartbeat_diag"]
        self._tick_isr = sym["vPortTickISR"]
        self._tick_addr = sym["xTickCount"]
        if self.peer:
            exists = subprocess.run(
                ["ip", "link", "show", "vcan0"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            if exists.returncode != 0:
                subprocess.check_call(["ip", "link", "add", "vcan0", "type", "vcan"])
            subprocess.check_call(["ip", "link", "set", "vcan0", "up"])
            self.can = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
            self.can.bind(("vcan0",))
            self.can.settimeout(0.2)
            self._reader = threading.Thread(target=self._read_can, name="vcan-rx", daemon=True)
            self._reader.start()

        self._port = 20000 + (id(self) % 10000)
        self._qmp_path = f"/tmp/heartbeats-qmp-{os.getpid()}-{id(self)}.sock"
        cmd = [
            self.qemu,
            "-M",
            "devkit-mpc5744p,canbus0=canbus0",
            "-display",
            "none",
            "-monitor",
            "none",
            "-object",
            "can-bus,id=canbus0",
            "-serial",
            "null",
            "-serial",
            "null",
            "-gdb",
            f"tcp:127.0.0.1:{self._port}",
            "-qmp",
            f"unix:{self._qmp_path},server=on,wait=off",
            "-kernel",
            str(self.elf),
        ]
        if self.peer:
            bus = cmd.index("can-bus,id=canbus0") + 1
            cmd[bus:bus] = [
                "-object",
                "can-host-socketcan,id=can0,if=vcan0,canbus=canbus0",
            ]
        self.proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            self._connect_qmp()
        except Exception:
            self.close()
            raise

    def _connect_qmp(self) -> None:
        deadline = time.time() + 10
        while not os.path.exists(self._qmp_path):
            if time.time() > deadline or (self.proc is not None and self.proc.poll() is not None):
                raise RuntimeError("QEMU did not open its QMP socket")
            time.sleep(0.05)
        qmp = socket.socket(socket.AF_UNIX)
        qmp.connect(self._qmp_path)
        qmp.settimeout(5)
        self.qmp_file = qmp.makefile("rw", encoding="utf-8")
        if self.qmp_file.readline() == "":
            raise RuntimeError("QEMU closed QMP before the greeting")
        self._qmp("qmp_capabilities")

    def close(self) -> None:
        """Stop QEMU and the CAN reader."""
        self._stop_read.set()
        proc = self.proc
        if proc is not None and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)
        if self._reader is not None:
            self._reader.join(timeout=2)
        if self.can is not None:
            self.can.close()
        if self._qmp_path:
            try:
                os.unlink(self._qmp_path)
            except OSError:
                pass

    def run_until_tick(self, target: int, hang_s: float) -> RunResult:
        """Run until ``heartbeat_diag.tick`` is in ``[target, target + 10)``.

        Coarse pauses use QMP. The last few dozen ticks single-step the PIT
        tick interrupt so the stop falls in the open window where every
        period's release count is still the count for ``target``.

        Parameters
        ----------
        target
            Guest tick that closes the half-open window.
        hang_s
            Wall-clock limit. This is not the time base.

        Returns
        -------
        RunResult
            Frames received on vcan0 and the diagnostics object.
        """
        if self.proc is None:
            raise RuntimeError("guest is not started")
        deadline = time.time() + hang_s
        while time.time() < deadline:
            if self.proc.poll() is not None:
                raise RuntimeError(f"QEMU exited {self.proc.returncode}")
            self._qmp("stop")
            diag = self.read_diag()
            self._sample_gpio(diag)
            settled = {task.name: task.phase_max_ticks for task in diag.tasks}
            if target <= diag.tick < target + 10:
                self._drain()
                result = RunResult(diag, self._frames(), self.gpio, self.gpio_error)
                result.settled_phase_max = settled
                return result
            if diag.tick + 80 >= target:
                self._step_to(target, deadline)
                diag = self.read_diag()
                self._sample_gpio(diag)
                self._drain()
                if not (target <= diag.tick < target + 10):
                    raise RuntimeError(
                        f"stopped at tick {diag.tick} "
                        f"(kernel {self.read_kernel_tick()}), wanted {target}"
                    )
                result = RunResult(diag, self._frames(), self.gpio, self.gpio_error)
                result.settled_phase_max = settled
                return result
            self._clear_breakpoint()
            self._qmp("cont")
            remaining = target - diag.tick
            if remaining > 3000:
                time.sleep(2.0)
            elif remaining > 400:
                time.sleep(0.2)
            else:
                time.sleep(0.02)
        raise RuntimeError(f"hang: guest did not reach tick {target}")

    def read_diag(self) -> Diag:
        """Read and decode ``heartbeat_diag``.

        The guest must already be stopped.

        Returns
        -------
        Diag
            Current diagnostics.
        """
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        blob = self.rsp.read(self._diag_addr, DIAG_BYTES)
        return decode_diag(blob)

    def read_kernel_tick(self) -> int:
        """Read FreeRTOS ``xTickCount``.

        The guest must already be stopped. This can be one tick ahead of
        ``heartbeat_diag.tick`` when the stop is inside the tick interrupt,
        before the idle hook copies it.

        Returns
        -------
        int
            Current kernel tick.
        """
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        raw = self.rsp.read(self._tick_addr, 4)
        return int.from_bytes(raw, "big")

    def read_diag_tick(self) -> int:
        """Read ``heartbeat_diag.tick`` only.

        Returns
        -------
        int
            Guest tick copied by the idle hook.
        """
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        raw = self.rsp.read(self._diag_addr + TICK_OFFSET, 4)
        return int.from_bytes(raw, "big")

    def mask_tx_irq(self) -> None:
        """Stop transmit completion so a full mailbox stays busy.

        Clears INTC PSR[522] and FlexCAN_0 IMASK1, then sets MCR[FRZ,HALT].
        The controller model otherwise finishes a transmit with no bus peer,
        which returns the mailbox to inactive before the timeout can abort it.
        """
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        self.rsp.write(INTC_PSR_TX, b"\x00\x00")
        self.rsp.write(0xFFEC0028, b"\x00\x00\x00\x00")
        mcr = int.from_bytes(self.rsp.read(0xFFEC0000, 4), "big")
        self.rsp.write(0xFFEC0000, (mcr | 0x50000000).to_bytes(4, "big"))

    def sample_free(self, slices: int, pause_s: float) -> None:
        """Let the guest run and sample the RGB pads between short pauses.

        Parameters
        ----------
        slices
            How many times to pause and read the pads.
        pause_s
            Wall-clock pause between reads. Guest time advances during it.
            This is not the time base; the sample records the guest tick.
        """
        self._clear_breakpoint()
        for _ in range(slices):
            self._qmp("cont")
            time.sleep(pause_s)
            self._qmp("stop")
            self._sample_gpio(self.read_diag())

    def sample_ticks(self, count: int) -> list[GpioSample]:
        """Step the tick interrupt and read the RGB pad registers.

        The guest must already be stopped. Frames collected after this call
        are not part of a count that was snapshotted earlier.

        Parameters
        ----------
        count
            How many tick interrupts to step.

        Returns
        -------
        list[GpioSample]
            One sample per tick, guest tick included.
        """
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        self._arm_breakpoint()
        samples: list[GpioSample] = []
        for _ in range(count):
            stop = self._continue_to_break()
            if stop[:1] in (b"E", b"X", b"W"):
                raise RuntimeError(f"guest stopped unexpectedly: {stop!r}")
            diag = self.read_diag()
            raw = self.rsp.read(GPDO_RGB, 3)
            samples.append(
                GpioSample(
                    tick=diag.tick,
                    raw=raw,
                    releases=(
                        diag.task("led_red").releases,
                        diag.task("led_green").releases,
                        diag.task("led_blue").releases,
                    ),
                )
            )
        return samples

    def _arm_breakpoint(self) -> None:
        if self._breakpoint:
            return
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        reply = self.rsp.cmd(f"Z1,{self._tick_isr:x},4")
        if reply != b"OK":
            raise RuntimeError(f"breakpoint rejected: {reply!r}")
        self._breakpoint = True

    def _clear_breakpoint(self) -> None:
        if not self._breakpoint:
            return
        if self.rsp is None:
            return
        reply = self.rsp.cmd(f"z1,{self._tick_isr:x},4")
        if reply not in (b"OK", b""):
            raise RuntimeError(f"breakpoint clear rejected: {reply!r}")
        self._breakpoint = False
        self._on_breakpoint = False

    def _continue_to_break(self) -> bytes:
        if self.rsp is None:
            raise RuntimeError("gdb is not connected")
        if self._on_breakpoint:
            self._clear_breakpoint()
            stepped = self.rsp.step()
            if stepped[:1] in (b"E", b"X", b"W"):
                raise RuntimeError(f"instruction step failed: {stepped!r}")
            self._arm_breakpoint()
        stop = self.rsp.cont()
        self._on_breakpoint = True
        return stop

    def _step_to(self, target: int, deadline: float) -> None:
        if self.rsp is None:
            self.rsp = Rsp(self._port)
        self._arm_breakpoint()
        last_stop = b""
        last_tick = -1
        steps = 0
        while time.time() < deadline:
            last_stop = self._continue_to_break()
            steps += 1
            if last_stop[:1] in (b"E", b"X", b"W"):
                raise RuntimeError(f"guest stopped unexpectedly: {last_stop!r}")
            last_tick = self.read_diag_tick()
            if last_tick >= target:
                return
        raise RuntimeError(
            f"hang while stepping toward tick {target}: "
            f"steps={steps} diag_tick={last_tick} stop={last_stop[:80]!r}"
        )

    def _sample_gpio(self, diag: Diag) -> None:
        if self.gpio_error is not None or self.rsp is None:
            return
        try:
            raw = self.rsp.read(GPDO_RGB, 3)
        except RuntimeError as exc:
            self.gpio_error = str(exc)
            return
        self.gpio.append(
            GpioSample(
                tick=diag.tick,
                raw=raw,
                releases=(
                    diag.task("led_red").releases,
                    diag.task("led_green").releases,
                    diag.task("led_blue").releases,
                ),
            )
        )

    def _qmp(self, command: str) -> dict[str, Any]:
        if self.qmp_file is None:
            raise RuntimeError("QMP is not connected")
        self.qmp_file.write(json.dumps({"execute": command}) + "\n")
        self.qmp_file.flush()
        while True:
            line = self.qmp_file.readline()
            if line == "":
                raise RuntimeError("QMP closed")
            reply: dict[str, Any] = json.loads(line)
            if "error" in reply:
                raise RuntimeError(f"QMP {command} failed: {reply['error']!r}")
            if "return" in reply:
                return reply

    def _read_can(self) -> None:
        assert self.can is not None
        while not self._stop_read.is_set():
            try:
                raw = self.can.recv(16)
            except socket.timeout:
                continue
            except OSError:
                return
            can_id, dlc = struct.unpack_from("=IB", raw)
            if can_id & 0x80000000:
                frame_id = can_id & 0x1FFFFFFF
            else:
                frame_id = can_id & 0x7FF
            with self._frame_lock:
                self.frames.append((frame_id, bytes(raw[8 : 8 + dlc])))

    def _drain(self) -> None:
        time.sleep(0.2)

    def _frames(self) -> list[tuple[int, bytes]]:
        with self._frame_lock:
            return list(self.frames)
