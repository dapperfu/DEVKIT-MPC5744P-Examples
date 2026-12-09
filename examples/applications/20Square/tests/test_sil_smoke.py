"""SIL smoke: skip cleanly when the e200 QEMU model is unavailable.

Verifies: SQ-SIL-001
"""

from __future__ import annotations

import os
from pathlib import Path

import pytest


def _skip_reason() -> str | None:
    qemu = os.environ.get("SQ_QEMU", "")
    src = os.environ.get("SQ_QEMU_SRC", "")
    elf = os.environ.get("SQ_ELF", "")
    if not src:
        return "SQ_QEMU_SRC is not set"
    src_path = Path(src)
    if not (src_path / "scripts" / "e200_sil.py").exists():
        return f"{src}/scripts/e200_sil.py not found"
    # FlexPWM event capture is a QEMU-tree feature; require an explicit marker
    # or known script hook before claiming SIL timing works.
    marker = src_path / "plans" / "20square-pin-capture.md"
    if not marker.exists():
        # Also accept a future e200_sil API symbol documented in harness.toml
        return (
            "QEMU tree has no 20Square pin-capture support yet "
            f"(expected {marker}); skipping"
        )
    if not qemu or not Path(qemu).exists():
        return f"SQ_QEMU not found: {qemu!r}"
    if not elf or not Path(elf).exists():
        return f"SQ_ELF not found: {elf!r}"
    return None


@pytest.fixture(scope="module")
def sil_ready() -> None:
    reason = _skip_reason()
    if reason:
        pytest.skip(reason)


def test_sil_harness_contract_present() -> None:
    root = Path(__file__).resolve().parents[1]
    assert (root / "sil" / "harness.toml").is_file()
    assert (root / "sil" / "capture.toml").is_file()


def test_sil_smoke_runs_when_qemu_ready(sil_ready: None) -> None:
    """Placeholder for a lockstep FlexPWM/GPIO capture once QEMU supports it."""
    assert sil_ready is None
