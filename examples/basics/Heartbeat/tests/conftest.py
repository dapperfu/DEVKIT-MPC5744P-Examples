"""Shared fixtures of the Heartbeat SIL tests.

The nominal run is made once per session and shared: the image runs in
QEMU for the measurement window plus start-up, and the window is aligned
on a common release of all four producers (see ``window``).
"""

from __future__ import annotations

import json
import os
import shutil
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterator

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sil  # noqa: E402

BUILD = Path(__file__).resolve().parent / "build"


def window_seconds() -> int:
    """The acceptance window, s (``HB_WINDOW_S``, default 60).

    Returns
    -------
    int
        Window length in seconds; an even number, so that the 0.5 Hz
        message has whole periods.
    """
    w = int(os.environ.get("HB_WINDOW_S", "60"))
    return w + (w % 2)


def sil_available() -> str:
    """Why the SIL tests cannot run here, or an empty string.

    Returns
    -------
    str
        The reason, or ``""`` when everything is there.
    """
    for name in ("HB_QEMU", "HB_QEMU_SRC", "HB_ELF"):
        if not os.environ.get(name):
            return f"{name} is not set (run through make sil-test)"
    src = Path(os.environ["HB_QEMU_SRC"])
    if not (src / "scripts" / "e200_sil.py").exists():
        return f"{src}/scripts/e200_sil.py not found"
    if shutil.which("ip") is None:
        return "ip (iproute2) not found"
    return ""


@pytest.fixture(scope="session")
def elf() -> Path:
    """The image under test.

    Returns
    -------
    Path
        ``HB_ELF``.
    """
    reason = sil_available()
    if reason:
        pytest.skip(reason)
    return Path(os.environ["HB_ELF"])


@dataclass
class Window:
    """A half-open measurement window [start, end) in virtual ns.

    Attributes
    ----------
    start : int
        First instant inside.
    end : int
        First instant outside.
    seconds : int
        Its length in seconds.
    """

    start: int
    end: int
    seconds: int

    def has(self, t: int) -> bool:
        """Whether an instant is in the window.

        Parameters
        ----------
        t : int
            Virtual time, ns.

        Returns
        -------
        bool
            ``start <= t < end``.
        """
        return self.start <= t < self.end


@pytest.fixture(scope="session")
def nominal(elf: Path) -> sil.Run:
    """The image on a healthy bus for start-up plus the window.

    Returns
    -------
    sil.Run
        The recording.
    """
    return sil.run_for(elf, 3 + window_seconds())


@pytest.fixture(scope="session")
def window(nominal: sil.Run) -> Window:
    """The acceptance window, aligned on a common release.

    Every 2 s all four producers and the three LEDs release on the same
    tick. The window starts at the quantum that holds the second
    Heartbeat_U8_Dec frame (t = 2 s, after start-up) and lasts
    ``window_seconds()``; the common release at its end is outside it.
    CAN frames are stamped with the end of their quantum, so a frame is in
    the window when ``start < stamp <= end``; LED edges have exact times.
    Both are expressed through ``Window.has`` with the bounds below.

    Returns
    -------
    Window
        The window, on the quantum grid.
    """
    dec = nominal.ids(0x105)
    assert len(dec) >= 2, "no second Heartbeat_U8_Dec frame"
    q = sil.MS
    start = dec[1].t - q
    w = window_seconds()
    return Window(start, start + w * sil.S, w)


def frames_in(run: sil.Run, win: Window, can_id: int) -> list[sil.Frame]:
    """Frames of an identifier whose quantum lies in a window.

    Parameters
    ----------
    run : sil.Run
        Recording.
    win : Window
        Window.
    can_id : int
        Identifier.

    Returns
    -------
    list[sil.Frame]
        The frames, in order.
    """
    return [f for f in run.ids(can_id) if win.has(f.t - sil.MS)]


REPORT: dict[str, Any] = {}


@pytest.fixture(scope="session")
def report() -> Iterator[dict[str, Any]]:
    """A dict the tests fill with measurements, written at the end.

    Yields
    ------
    dict[str, Any]
        Written to ``tests/build/sil_report.json``; the stack marks to
        ``tests/build/stack_hwm.json`` for ``make ram-report``.
    """
    yield REPORT
    if REPORT:
        BUILD.mkdir(exist_ok=True)
        (BUILD / "sil_report.json").write_text(
            json.dumps(REPORT, indent=2, sort_keys=True) + "\n")
        if "stack_free_words" in REPORT:
            (BUILD / "stack_hwm.json").write_text(
                json.dumps(REPORT["stack_free_words"], indent=2,
                           sort_keys=True) + "\n")
