"""SIL checks of the five TickBench variants in the e200 QEMU.

Each variant runs once (12.5 s of virtual time: start-up, the 10 s
window, a margin) and is checked against what its design promises. The
checks are bounds, not the measured values: those are in
bench/results.md (``make bench``) and README.md.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path
from typing import Any

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import bench_sil  # noqa: E402

US = 40                 # PIT counts per microsecond
RATES = dict(bench_sil.TASKS)
TICK_VARIANTS = ["tick1k", "tick10k", "idle1k"]
TIMER_VARIANTS = ["timer1k", "tickless"]


@pytest.fixture(scope="module")
def runs() -> dict[str, dict[str, Any]]:
    """Run every variant once.

    Returns
    -------
    dict[str, dict[str, Any]]
        ``bench_sil.summarize`` per variant, with the raw diag under
        ``raw``.
    """
    needed = ["TB_QEMU", "TB_QEMU_SRC", "TB_BENCH_DIR"]
    if not all(os.environ.get(n) for n in needed):
        pytest.skip("TB_QEMU, TB_QEMU_SRC and TB_BENCH_DIR are needed "
                    "(make sil-test QEMU_SRC=...)")
    bench_dir = Path(os.environ["TB_BENCH_DIR"])
    out: dict[str, dict[str, Any]] = {}
    for v in bench_sil.VARIANTS:
        run = bench_sil.run_variant(v, bench_dir,
                                    Path(os.environ["TB_QEMU"]),
                                    Path(os.environ["TB_QEMU_SRC"]), 12.5)
        summary = bench_sil.summarize(run)
        summary["raw"] = run.diag
        out[v] = summary
    return out


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_diag_identifies_the_build(runs: dict[str, dict[str, Any]],
                                   variant: str) -> None:
    """The record is TickBench's, of this variant, with an epoch."""
    d = runs[variant]["raw"]
    assert d["magic"] == 0x54424E43
    assert d["variant"] == bench_sil.VARIANTS.index(variant) + 1
    assert d["epoch_valid"] == 1
    assert d["tick_hz"] == (10000 if variant == "tick10k" else 1000)


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_every_release_in_the_window(runs: dict[str, dict[str, Any]],
                                     variant: str) -> None:
    """Each task has exactly rate x window releases: no rate error."""
    d = runs[variant]["raw"]
    for i, (name, rate) in enumerate(bench_sil.TASKS):
        assert d["task"][i]["releases"] == rate * d["window_s"], name


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_never_released_early(runs: dict[str, dict[str, Any]],
                              variant: str) -> None:
    """No release comes before its due time on the exact grid."""
    for i, (name, _) in enumerate(bench_sil.TASKS):
        assert runs[variant]["raw"]["task"][i]["lat_min"] >= 0, name


@pytest.mark.parametrize("variant", ["tick10k"] + TIMER_VARIANTS)
def test_no_missed_release(runs: dict[str, dict[str, Any]],
                           variant: str) -> None:
    """With a 10 kHz tick or the deadline timer every release is within
    one period of its due time."""
    for i, (name, _) in enumerate(bench_sil.TASKS):
        assert runs[variant]["raw"]["task"][i]["missed"] == 0, name


@pytest.mark.parametrize("variant", ["tick1k", "idle1k"])
def test_1khz_tick_cannot_time_the_fast_tasks(
        runs: dict[str, dict[str, Any]], variant: str) -> None:
    """At a 1 kHz tick T3000 (period 333 us) is released up to two thirds
    of a tick late, so most of its releases are later than one period;
    the tasks slower than the tick are never that late."""
    task = dict(zip(RATES, runs[variant]["raw"]["task"]))
    assert task["T3000"]["missed"] > 0
    assert task["T3000"]["lat_max"] >= 600 * US
    for name in ("T128", "T100"):
        assert task[name]["missed"] == 0, name


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_latency_bound(runs: dict[str, dict[str, Any]], variant: str) -> None:
    """Worst latency: within one tick plus 250 us for tick releases,
    within 250 us for the deadline timer."""
    tick_us = 1_000_000 // runs[variant]["raw"]["tick_hz"]
    bound = (250 if variant in TIMER_VARIANTS else tick_us + 250) * US
    for i, (name, _) in enumerate(bench_sil.TASKS):
        assert runs[variant]["raw"]["task"][i]["lat_max"] <= bound, name


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_interrupt_rates(runs: dict[str, dict[str, Any]],
                         variant: str) -> None:
    """The tick runs at its rate except in tickless; only the timer
    variants take deadline-timer interrupts."""
    r = runs[variant]
    if variant == "tickless":
        assert r["tick_isrs_per_s"] < 100
    else:
        assert abs(r["tick_isrs_per_s"] - r["tick_hz"]) <= 1
    if variant in TIMER_VARIANTS:
        assert r["deadline_isrs_per_s"] > 3000
    else:
        assert r["deadline_isrs_per_s"] == 0


def test_tickless_idle_sleeps_only_without_fast_tick_tasks(
        runs: dict[str, dict[str, Any]]) -> None:
    """idle1k never finds two idle ticks (T3000 and T1024 are always due
    within one), so it never sleeps; tickless sleeps between releases."""
    assert runs["idle1k"]["raw"]["sleeps"] == 0
    assert runs["tickless"]["sleeps_per_s"] > 1000
    assert runs["tickless"]["idle_pct"] > 50


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_pins_follow_releases(runs: dict[str, dict[str, Any]],
                              variant: str) -> None:
    """Each release toggles its pin: the edges in the harness's window
    match the rate, and with the deadline timer their phase spread stays
    within 250 us."""
    r = runs[variant]
    for name, pin in r["pins"].items():
        expected = RATES[name] * r["pin_window_s"]
        assert abs(pin["edges"] - expected) <= 2, name
        if variant in TIMER_VARIANTS:
            assert pin["phase_p2p_us"] < 250, name


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_red_led_heartbeat(runs: dict[str, dict[str, Any]],
                           variant: str) -> None:
    """The smoke test beats the red LED at 1 Hz: on 70 ms, off 180 ms, on
    70 ms, off 680 ms (Linux ledtrig-heartbeat with a 1 s period), every
    beat in the window, each edge within 1 ms of the ideal pattern, from
    the lowest priority above idle."""
    h = runs[variant]["heart"]
    window = runs[variant]["pin_window_s"]
    assert h["pattern_ok"]
    assert int(window) - 1 <= h["beats"] <= int(window)
    for part, nominal in (("lub_ms", 70.0), ("dub_ms", 70.0),
                          ("gap_ms", 180.0), ("period_ms", 1000.0)):
        assert abs(h[part]["min"] - nominal) < 1.0, part
        assert abs(h[part]["max"] - nominal) < 1.0, part
    assert h["phase_p2p_us"] < 1000


@pytest.mark.parametrize("variant", bench_sil.VARIANTS)
def test_blue_led_follows_the_pot(runs: dict[str, dict[str, Any]],
                                  variant: str) -> None:
    """The smoke test lights blue for POT_DUTY_MS of every 10 ms, from the
    potentiometer on ADC_1 channel 6: the share of time lit, each pulse and
    each period within 1 ms."""
    b = runs[variant]["blue"]
    duty = 100 * bench_sil.POT_DUTY_MS / bench_sil.POT_PERIOD_MS
    assert 0 < bench_sil.POT_DUTY_MS < bench_sil.POT_PERIOD_MS
    assert abs(b["duty_pct"] - duty) < 1.0
    assert abs(b["pulse_ms"]["min"] - bench_sil.POT_DUTY_MS) < 1.0
    assert abs(b["pulse_ms"]["max"] - bench_sil.POT_DUTY_MS) < 1.0
    assert abs(b["period_ms"]["min"] - bench_sil.POT_PERIOD_MS) < 1.0
    assert abs(b["period_ms"]["max"] - bench_sil.POT_PERIOD_MS) < 1.0
