"""Correlate physical and SIL channel reports.

Verifies: SQ-ANA-003
"""

from __future__ import annotations

from typing import Any, Mapping


def correlate_peak_to_peak(
    physical: Mapping[str, Any], sil: Mapping[str, Any]
) -> dict[str, float]:
    """Return physical and SIL peak-to-peak jitter for matching channels."""
    out: dict[str, float] = {}
    for key in physical:
        if key not in sil:
            continue
        p = physical[key].get("peak_to_peak_jitter_ns")
        s = sil[key].get("peak_to_peak_jitter_ns")
        if p is None or s is None:
            continue
        out[f"{key}_physical_ns"] = float(p)
        out[f"{key}_sil_ns"] = float(s)
        out[f"{key}_delta_ns"] = float(p) - float(s)
    return out
