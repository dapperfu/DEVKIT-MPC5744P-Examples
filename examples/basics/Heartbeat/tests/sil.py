"""Run the Heartbeat image on e200-rs and record what it does.

The SIL runner of the Heartbeat tests. ``tests/e200_board.py`` of this
repository starts ``e200-sim``, the emulator of the DEVKIT-MPC5744P, and
gives:

- the changes of the RGB LED, each with its virtual time;
- the frames of FlexCAN_0, each with the virtual time of its end;
- ``heartbeat_diag`` in the SRAM, which the firmware fills.

Every time is virtual time, never host time.

Environment
-----------
E200_SIM
    ``e200-sim``, when it is not in PATH.
HB_ELF, HB_NM
    The image and an nm that reads it.
"""

from __future__ import annotations

import os
import struct
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "tests"))
from e200_board import Board  # noqa: E402

PS_PER_NS = 1000
MS = 1_000_000
S = 1_000_000_000
DIAG_WORDS = 108          # sizeof(hb_diag_t) / 4, see include/heartbeats.h
TASK_WORDS = 11           # hb_task_timing_t
MSG_WORDS = 4             # hb_msg_stats_t
TASK_NAMES = ["HeartbeatU32Task", "HeartbeatU16Task", "HeartbeatU8IncTask",
              "HeartbeatU8DecTask", "LedRedTask", "LedGreenTask",
              "LedBlueTask"]
MSG_NAMES = ["U32_Inc", "U16_Inc", "U8_Inc", "U8_Dec"]
LEDS = {"red": "LED_RED", "green": "LED_GREEN", "blue": "LED_BLUE"}


@dataclass
class Frame:
    """A CAN frame of FlexCAN_0.

    Attributes
    ----------
    t : int
        Virtual time of its end, ns.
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
        Virtual time of the start, ns.
    end_t : int
        Virtual time of the end, ns.
    frames : list[Frame]
        CAN frames, in the order read.
    led_edges : dict[str, list[tuple[int, str]]]
        Per colour, (virtual time ns, value) of every reported change.
    diag : dict[str, Any]
        ``heartbeat_diag`` decoded at the end.
    """

    start_t: int
    end_t: int
    frames: list[Frame] = field(default_factory=list)
    led_edges: dict[str, list[tuple[int, str]]] = field(default_factory=dict)
    diag: dict[str, Any] = field(default_factory=dict)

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
        ``DIAG_WORDS`` big-endian words as read from the SRAM.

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


class Machine:
    """One board with the image, running from reset."""

    def __init__(self, elf: Path) -> None:
        """Start the emulator; its time stands until ``advance``.

        Parameters
        ----------
        elf : Path
            Image to run.
        """
        self.board = Board(elf, step=10 * MS * PS_PER_NS)
        self.board.pot(0)
        self.board.watch(*LEDS.values())
        self.run = Run(start_t=0, end_t=0)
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

    def advance(self, ns: int) -> None:
        """Run on for a time.

        Parameters
        ----------
        ns : int
            Virtual time to run, ns.
        """
        self.board.run(ns * PS_PER_NS)
        frames = self.board.can.frames
        while frames:
            t, raw = frames.popleft()
            can_id, dlc = struct.unpack("=IB", raw[:5])
            self.run.frames.append(Frame(t // PS_PER_NS, can_id & 0x1FFFFFFF,
                                         bytes(raw[8:8 + dlc])))
        for colour, led in LEDS.items():
            self.run.led_edges[colour] = [
                (t // PS_PER_NS, value)
                for t, value in self.board.led_edges(led)]
        self.run.end_t = self.board.time // PS_PER_NS

    def read_diag(self) -> dict[str, Any]:
        """Read and decode ``heartbeat_diag`` now.

        Returns
        -------
        dict[str, Any]
            The decoded record (also kept in ``run.diag``).
        """
        raw = self.board.read(self.diag_addr, 4 * DIAG_WORDS)
        self.run.diag = decode_diag(list(struct.unpack(f">{DIAG_WORDS}I", raw)))
        return self.run.diag

    def reset(self) -> None:
        """Reset the microcontroller."""
        self.board.sim.reset()

    def close(self) -> None:
        """Stop the emulator."""
        self.board.close()


def run_for(elf: Path, seconds: float) -> Run:
    """Start a board, run it, read the diagnostics, stop it.

    Parameters
    ----------
    elf : Path
        Image.
    seconds : float
        Virtual time to run.

    Returns
    -------
    Run
        What was recorded.
    """
    m = Machine(elf)
    try:
        m.advance(int(seconds * S))
        m.read_diag()
        return m.run
    finally:
        m.close()
