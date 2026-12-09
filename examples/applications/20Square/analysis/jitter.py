"""Jitter and timing metrics for physical and SIL captures.

Verifies: SQ-ANA-001

Every metric is computed by this module for both hardware and SIL imports.
Outliers are never removed from the primary results.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Sequence

import math


@dataclass(frozen=True)
class Edge:
    """A single pin transition.

    Parameters
    ----------
    t_ns : int
        Timestamp in nanoseconds (guest virtual time for SIL).
    channel : str
        Signal name.
    level : int
        0 or 1 after the transition.
    """

    t_ns: int
    channel: str
    level: int


@dataclass(frozen=True)
class DistStats:
    """Distribution summary; outliers are retained."""

    n: int
    minimum: float
    maximum: float
    mean: float
    std: float
    median: float
    p95: float
    p99: float
    p99_9: float
    p99_99: float


def _percentile(sorted_vals: Sequence[float], p: float) -> float:
    if not sorted_vals:
        return float("nan")
    if len(sorted_vals) == 1:
        return float(sorted_vals[0])
    k = (len(sorted_vals) - 1) * (p / 100.0)
    f = math.floor(k)
    c = math.ceil(k)
    if f == c:
        return float(sorted_vals[int(k)])
    return float(sorted_vals[f] * (c - k) + sorted_vals[c] * (k - f))


def distribution(values: Sequence[float]) -> DistStats:
    """Return min/max/mean/std/median and high percentiles."""
    if not values:
        nan = float("nan")
        return DistStats(0, nan, nan, nan, nan, nan, nan, nan, nan, nan)
    s = sorted(float(v) for v in values)
    n = len(s)
    mean = sum(s) / n
    var = sum((x - mean) ** 2 for x in s) / n
    return DistStats(
        n=n,
        minimum=s[0],
        maximum=s[-1],
        mean=mean,
        std=math.sqrt(var),
        median=_percentile(s, 50.0),
        p95=_percentile(s, 95.0),
        p99=_percentile(s, 99.0),
        p99_9=_percentile(s, 99.9),
        p99_99=_percentile(s, 99.99),
    )


def rising_times(edges: Sequence[Edge], channel: str) -> list[int]:
    """Return timestamps of rising edges on ``channel``."""
    return [e.t_ns for e in edges if e.channel == channel and e.level == 1]


def periods_ns(rise_times: Sequence[int]) -> list[float]:
    """Adjacent rising-edge intervals."""
    return [float(rise_times[i + 1] - rise_times[i]) for i in range(len(rise_times) - 1)]


def mean_frequency_hz(rise_times: Sequence[int]) -> float:
    """Measured cycles divided by elapsed time."""
    if len(rise_times) < 2:
        return float("nan")
    elapsed = rise_times[-1] - rise_times[0]
    if elapsed <= 0:
        return float("nan")
    cycles = len(rise_times) - 1
    return cycles * 1e9 / elapsed


def frequency_error_ppm(measured_hz: float, nominal_hz: float) -> float:
    """Difference from nominal frequency in ppm."""
    if nominal_hz == 0.0 or math.isnan(measured_hz):
        return float("nan")
    return (measured_hz - nominal_hz) * 1e6 / nominal_hz


def period_jitter_ns(periods: Sequence[float], nominal_ns: float) -> list[float]:
    """J_n = (t_{n+1} - t_n) - T_nominal."""
    return [p - nominal_ns for p in periods]


def peak_to_peak_ns(jitters: Sequence[float]) -> float:
    """J_pp = max(J_n) - min(J_n)."""
    if not jitters:
        return float("nan")
    return max(jitters) - min(jitters)


def rms_jitter_ns(jitters: Sequence[float]) -> float:
    """RMS of period error relative to the reference."""
    if not jitters:
        return float("nan")
    return math.sqrt(sum(j * j for j in jitters) / len(jitters))


def cycle_to_cycle_ns(periods: Sequence[float]) -> list[float]:
    """Difference between adjacent periods."""
    return [periods[i + 1] - periods[i] for i in range(len(periods) - 1)]


def tie_ns(rise_times: Sequence[int], t0: int, nominal_ns: float) -> list[float]:
    """Time interval error against an ideal edge schedule."""
    return [float(rise_times[n] - (t0 + n * nominal_ns)) for n in range(len(rise_times))]


def fitted_tie_ns(rise_times: Sequence[int]) -> list[float]:
    """TIE against a fitted mean frequency from the first to last edge."""
    if len(rise_times) < 2:
        return []
    t0 = rise_times[0]
    mean_period = (rise_times[-1] - rise_times[0]) / (len(rise_times) - 1)
    return [float(rise_times[n] - (t0 + n * mean_period)) for n in range(len(rise_times))]


def duty_cycle_error(
    edges: Sequence[Edge], channel: str, commanded: float
) -> float:
    """Measured duty cycle minus commanded duty cycle (fraction 0..1)."""
    ch = [e for e in edges if e.channel == channel]
    if len(ch) < 3:
        return float("nan")
    high = 0
    total = ch[-1].t_ns - ch[0].t_ns
    if total <= 0:
        return float("nan")
    for i in range(len(ch) - 1):
        if ch[i].level == 1:
            high += ch[i + 1].t_ns - ch[i].t_ns
    measured = high / total
    return measured - commanded


def interchannel_skew_ns(
    edges: Sequence[Edge], channel_a: str, channel_b: str
) -> list[float]:
    """Skew between rising edges expected to be simultaneous."""
    a = rising_times(edges, channel_a)
    b = rising_times(edges, channel_b)
    n = min(len(a), len(b))
    return [float(a[i] - b[i]) for i in range(n)]


def missing_edges(expected: int, observed: int) -> int:
    """Expected transitions not observed."""
    miss = expected - observed
    return miss if miss > 0 else 0


def channel_report(
    edges: Sequence[Edge],
    channel: str,
    nominal_hz: float,
    commanded_duty: float,
) -> dict[str, float | int | DistStats]:
    """Full metric set for one channel."""
    rises = rising_times(edges, channel)
    periods = periods_ns(rises)
    nominal_ns = 1e9 / nominal_hz if nominal_hz else float("nan")
    jitters = period_jitter_ns(periods, nominal_ns)
    mean_hz = mean_frequency_hz(rises)
    return {
        "channel": channel,  # type: ignore[dict-item]
        "mean_frequency_hz": mean_hz,
        "frequency_error_ppm": frequency_error_ppm(mean_hz, nominal_hz),
        "mean_period_ns": sum(periods) / len(periods) if periods else float("nan"),
        "min_period_ns": min(periods) if periods else float("nan"),
        "max_period_ns": max(periods) if periods else float("nan"),
        "peak_to_peak_jitter_ns": peak_to_peak_ns(jitters),
        "rms_jitter_ns": rms_jitter_ns(jitters),
        "period_jitter": distribution(jitters),
        "cycle_to_cycle": distribution(cycle_to_cycle_ns(periods)),
        "tie_nominal": distribution(tie_ns(rises, rises[0], nominal_ns) if rises else []),
        "tie_fitted": distribution(fitted_tie_ns(rises)),
        "duty_cycle_error": duty_cycle_error(edges, channel, commanded_duty),
        "rising_edges": len(rises),
    }
