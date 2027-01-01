"""Boot Heartbeats-cursor on e200-rs and read its state.

``tests/e200_board.py`` of this repository starts ``e200-sim``, the emulator
of the DEVKIT-MPC5744P. Timing checks use ``heartbeat_diag.tick``, which the
idle hook copies from the FreeRTOS tick, and the virtual times of the LED
edges. Host time plays no part.
"""

from __future__ import annotations

import struct
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parents[2] / "tests"))
from e200_board import CAN_FRAME, Board  # noqa: E402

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
LEDS = {"led_red": "LED_RED", "led_green": "LED_GREEN", "led_blue": "LED_BLUE"}
MS = 10**9                # in ps, the time unit of the emulator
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
class RunResult:
    """Frames, LED edges and diagnostics captured up to a tick."""

    diag: Diag
    frames: list[tuple[int, bytes]]
    edges: dict[str, list[tuple[int, str]]] = field(default_factory=dict)


def _u32(blob: bytes, offset: int) -> int:
    return int.from_bytes(blob[offset : offset + 4], "big")


def _i32(blob: bytes, offset: int) -> int:
    return int.from_bytes(blob[offset : offset + 4], "big", signed=True)


def decode_diag(blob: bytes) -> Diag:
    """Decode a big-endian ``heartbeat_diag_t``.

    Parameters
    ----------
    blob
        ``DIAG_BYTES`` from the SRAM. Layout matches the e200 ABI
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


class Guest:
    """One board with the program, running from reset."""

    def __init__(self, elf: Path, nm: str) -> None:
        self._diag_addr = symbols(nm, elf, ("heartbeat_diag",))["heartbeat_diag"]
        self.board = Board(elf, step=10 * MS)
        self.board.pot(0)
        self.board.watch(*LEDS.values())
        self.frames: list[tuple[int, bytes]] = []

    def close(self) -> None:
        """Stop the emulator."""
        self.board.close()

    def run_until_tick(self, target: int) -> RunResult:
        """Run until ``heartbeat_diag.tick`` is in ``[target, target + 10)``.

        Parameters
        ----------
        target
            Tick that closes the half-open window.

        Returns
        -------
        RunResult
            Frames since reset, LED edges and the diagnostics object.
        """
        while True:
            diag = self.read_diag()
            if diag.tick >= target:
                break
            # The tick is 1 ms; the last steps are single ticks
            self.board.run(max(target - diag.tick - 2, 1) * MS)
        if diag.tick >= target + 10:
            raise RuntimeError(f"stopped at tick {diag.tick}, wanted {target}")
        self.board.run(MS // 2)     # the frames of the last release
        for _time, raw in self.board.can.frames:
            can_id, dlc, data = CAN_FRAME.unpack(raw)
            self.frames.append((can_id & 0x1FFFFFFF, data[:dlc]))
        self.board.can.frames.clear()
        edges = {name: self.board.led_edges(led) for name, led in LEDS.items()}
        return RunResult(diag, list(self.frames), edges)

    def read_diag(self) -> Diag:
        """Read and decode ``heartbeat_diag``.

        Returns
        -------
        Diag
            Current diagnostics.
        """
        return decode_diag(self.board.read(self._diag_addr, DIAG_BYTES))
