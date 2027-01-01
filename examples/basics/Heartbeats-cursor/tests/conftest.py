"""Session fixture for the Heartbeats checks on e200-rs."""

from __future__ import annotations

import os
from collections.abc import Iterator
from pathlib import Path

import pytest

from sil_guest import ROOT, Guest, RunResult

ACCEPT_TICK = 60000


def _tool(name: str, default: str) -> str:
    return os.environ.get(name, default)


@pytest.fixture(scope="session")
def acceptance() -> Iterator[RunResult]:
    """Boot the unmodified ELF and stop in the tick window ``[60000, 60010)``.

    Yields
    ------
    RunResult
        CAN frames, LED edges and diagnostics up to that stop.
    """
    elf = _tool("ELF", str(ROOT / "Heartbeats-cursor.elf"))
    nm = _tool("NM", "/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm")
    guest = Guest(Path(elf), nm)
    try:
        yield guest.run_until_tick(ACCEPT_TICK)
    finally:
        guest.close()
