"""Session fixture for the Heartbeats QEMU checks.

The process re-executes itself inside a user and network namespace so vcan0
does not need root and does not leak onto the host.
"""

from __future__ import annotations

import os
import subprocess
import sys
from collections.abc import Iterator
from pathlib import Path

import pytest

from sil_guest import ROOT, Guest, RunResult

ACCEPT_TICK = 60000


def pytest_load_initial_conftests(early_config: object, parser: object, args: list[str]) -> None:
    """Enter a private network namespace before the suite starts.

    Parameters
    ----------
    early_config
        Unused pytest config object. Present because this is a pytest hook.
    parser
        Unused pytest parser.
    args
        Unused collected arguments.
    """
    del early_config, parser, args
    if os.environ.get("HB_NS") == "1":
        return
    os.environ["HB_NS"] = "1"
    os.execvpe(
        "unshare",
        ["unshare", "-Urn", sys.executable, "-m", "pytest", *sys.argv[1:]],
        os.environ,
    )


def pytest_sessionstart(session: pytest.Session) -> None:
    """Bring up loopback so the gdb stub can be reached inside the namespace.

    Parameters
    ----------
    session
        Pytest session. Unused apart from satisfying the hook signature.
    """
    del session
    subprocess.check_call(["ip", "link", "set", "lo", "up"])


def _tool(name: str, default: str) -> str:
    return os.environ.get(name, default)


@pytest.fixture(scope="session")
def acceptance() -> Iterator[RunResult]:
    """Boot the unmodified ELF and stop in the tick window ``[60000, 60010)``.

    Yields
    ------
    RunResult
        CAN frames, diagnostics and any GPIO samples from that stop.
    """
    elf = _tool("ELF", str(ROOT / "Heartbeats-cursor.elf"))
    qemu = _tool("QEMU", "/opt/e200-toolchain/bin/qemu-system-ppc")
    nm = _tool("NM", "/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm")
    guest = Guest(Path(elf), qemu, nm, peer=True)
    guest.start()
    try:
        result = guest.run_until_tick(ACCEPT_TICK, hang_s=180)
        guest.sample_free(30, 0.04)
        yield result
    finally:
        guest.close()
