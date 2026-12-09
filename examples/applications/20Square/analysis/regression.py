"""Timing regression helpers for identical SIL virtual-time captures.

Verifies: SQ-ANA-004
"""

from __future__ import annotations

from analysis.jitter import Edge


def edges_identical(a: list[Edge], b: list[Edge]) -> bool:
    """True when two deterministic virtual-time captures match exactly."""
    if len(a) != len(b):
        return False
    return all(
        x.t_ns == y.t_ns and x.channel == y.channel and x.level == y.level
        for x, y in zip(a, b)
    )
