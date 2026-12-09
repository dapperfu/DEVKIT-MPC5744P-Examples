"""Tests of tools/analyze_candump.py on synthetic ``candump -L`` logs.

Verifies the analysis used by the hardware procedure (HB-ACC-001,
HB-ACC-004) without a board.
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from analyze_candump import analyze, parse  # noqa: E402

T0 = 1700000000.0


def synthetic(seconds: int, drop: int | None = None,
              extra: str = "") -> str:
    """A log of the four heartbeats as the board sends them.

    Parameters
    ----------
    seconds : int
        Length, s.
    drop : int or None
        Index of a U32 frame to leave out.
    extra : str
        Lines to append.

    Returns
    -------
    str
        ``candump -L`` text.
    """
    lines: list[tuple[float, str]] = []
    u32 = u16 = u8i = 0
    u8d = 255
    for ms in range(0, seconds * 1000, 10):
        t = T0 + ms / 1000 + 0.0002
        if drop is None or ms // 10 != drop:
            lines.append((t, f"101#{u32:08X}"))
        u32 += 1
        if ms % 100 == 0:
            lines.append((t + 0.0003, f"102#{u16:04X}"))
            u16 += 1
        if ms % 1000 == 0:
            lines.append((t + 0.0004, f"104#{u8i:02X}"))
            u8i = (u8i + 1) & 0xFF
        if ms % 2000 == 0:
            lines.append((t + 0.0005, f"105#{u8d:02X}"))
            u8d = (u8d - 1) & 0xFF
    text = "\n".join(f"({t:.6f}) can0 {f}" for t, f in lines)
    return text + "\n" + extra


def test_good_capture_passes() -> None:
    """A complete 65 s capture passes every check with 6690 frames."""
    result = analyze(parse(synthetic(65)), 60)
    assert all(result["checks"].values()), result["checks"]
    assert result["counts"] == {"Heartbeat_U32_Inc": 6000,
                                "Heartbeat_U16_Inc": 600,
                                "Heartbeat_U8_Inc": 60,
                                "Heartbeat_U8_Dec": 30, "total": 6690}


def test_lost_frame_is_found() -> None:
    """One lost U32 frame is a wrong count and a discontinuity."""
    result = analyze(parse(synthetic(65, drop=1000)), 60)
    assert not result["checks"]["Heartbeat_U32_Inc: 6000 frames"]
    assert not result["checks"]["Heartbeat_U32_Inc: no counter discontinuity"]


def test_unexpected_frames_are_found() -> None:
    """An unknown identifier and a wrong DLC fail their checks."""
    extra = f"({T0 + 30:.6f}) can0 123#00\n({T0 + 31:.6f}) can0 101#0001\n"
    result = analyze(parse(synthetic(65, extra=extra)), 60)
    assert not result["checks"]["no unexpected identifiers"]
    assert not result["checks"]["no invalid DLC"]
