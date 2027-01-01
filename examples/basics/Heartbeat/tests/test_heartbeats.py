"""SIL tests of the CAN heartbeats, the scheduler and static memory.

Runs the unchanged image on e200-rs (``make sil-test``). Times are
virtual. CAN frames are timed by their end on the bus; task releases are
timed by the firmware's own 25 ns time stamps
(``heartbeat_diag``), which is RTOS release timing, not bus timing.

Verifies: HB-SYS-001, HB-CAN-001 .. HB-CAN-008, HB-CNT-001 .. HB-CNT-004,
HB-RTOS-002, HB-RTOS-003, HB-RTOS-005, HB-TX-002, HB-TX-005, HB-TIM-002,
HB-TIM-003, HB-MEM-001, HB-MEM-002, HB-MEM-004, HB-MEM-006, HB-ACC-001,
HB-ACC-003
"""

from __future__ import annotations

import math
import os
import re
import struct
import subprocess
import sys
from pathlib import Path
from typing import Any

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import sil  # noqa: E402
from conftest import Window, frames_in  # noqa: E402
from elf32 import patch, symbols  # noqa: E402

PROJECT = Path(__file__).resolve().parent.parent
TS_PER_MS = 40_000            # time stamp counts per ms (25 ns)

# id: (name, dlc, width in bits, step, period ms, initial value)
MESSAGES: dict[int, tuple[str, int, int, int, int, int]] = {
    0x101: ("U32_Inc", 4, 32, +1, 10, 0),
    0x102: ("U16_Inc", 2, 16, +1, 100, 0),
    0x104: ("U8_Inc", 1, 8, +1, 1000, 0),
    0x105: ("U8_Dec", 1, 8, -1, 2000, 255),
}

# task in heartbeat_diag: nominal period ms
TASK_PERIOD_MS = {
    "HeartbeatU32Task": 10, "HeartbeatU16Task": 100,
    "HeartbeatU8IncTask": 1000, "HeartbeatU8DecTask": 2000,
    "LedRedTask": 500, "LedGreenTask": 250, "LedBlueTask": 125,
}

STACK_WORDS = {
    "HeartbeatU32Task": 192, "HeartbeatU16Task": 192,
    "HeartbeatU8IncTask": 192, "HeartbeatU8DecTask": 192,
    "LedRedTask": 160, "LedGreenTask": 160, "LedBlueTask": 160,
    "CanTxTask": 256, "idle": 128,
}


def value(frame: sil.Frame) -> int:
    """The counter of a frame, most significant byte first.

    Parameters
    ----------
    frame : sil.Frame
        Frame.

    Returns
    -------
    int
        Big-endian unsigned value of the payload.
    """
    return int.from_bytes(frame.data, "big")


def stats(samples: list[float]) -> dict[str, float]:
    """Minimum, maximum, mean, standard deviation and peak-to-peak.

    Parameters
    ----------
    samples : list[float]
        Values.

    Returns
    -------
    dict[str, float]
        The statistics (population standard deviation).
    """
    n = len(samples)
    mean = sum(samples) / n
    std = math.sqrt(sum((x - mean) ** 2 for x in samples) / n)
    return {"n": n, "min": min(samples), "max": max(samples), "mean": mean,
            "std": std, "p2p": max(samples) - min(samples)}


# --------------------------------------------------------------------------
# Healthy bus, acceptance window (HB-ACC-001)
# --------------------------------------------------------------------------

def test_frame_counts_in_window(nominal: sil.Run, window: Window,
                                report: dict[str, Any]) -> None:
    """6000, 600, 60 and 30 frames, 6690 in total, per 60 s."""
    w = window.seconds
    counts = {hex(i): len(frames_in(nominal, window, i)) for i in MESSAGES}
    report["can_frames_in_window"] = dict(counts, seconds=w)
    assert counts == {"0x101": 100 * w, "0x102": 10 * w, "0x104": w,
                      "0x105": w // 2}
    total = sum(1 for f in nominal.frames if window.has(f.t))
    assert total == 6690 * w // 60


def test_identifiers_and_lengths(nominal: sil.Run) -> None:
    """No other identifier, no other DLC, standard identifiers only."""
    for f in nominal.frames:
        assert f.can_id in MESSAGES, f"unexpected identifier 0x{f.can_id:x}"
        assert len(f.data) == MESSAGES[f.can_id][1], f
        assert f.can_id <= 0x7FF


@pytest.mark.parametrize("can_id", sorted(MESSAGES))
def test_counter_sequence(nominal: sil.Run, can_id: int) -> None:
    """Starts at its initial value; every frame is the previous +/- 1."""
    _, _, bits, step, _, initial = MESSAGES[can_id]
    values = [value(f) for f in nominal.ids(can_id)]
    assert values[0] == initial
    mod = 1 << bits
    bad = [(a, b) for a, b in zip(values, values[1:]) if (a + step) % mod != b]
    assert not bad, f"discontinuities: {bad[:5]}"


@pytest.mark.parametrize("can_id", sorted(MESSAGES))
def test_frame_period(nominal: sil.Run,
                                            can_id: int,
                                            report: dict[str, Any]) -> None:
    """Each message every period, within 1 ms, with no drift."""
    period = MESSAGES[can_id][4] * sil.MS
    t = [f.t for f in nominal.ids(can_id)]
    gaps = [b - a for a, b in zip(t, t[1:])]
    report.setdefault("can_period_ns", {})[hex(can_id)] = stats(
        [float(g) for g in gaps])
    assert all(abs(g - period) <= sil.MS for g in gaps), sorted(set(gaps))
    # No cumulative drift: the n-th frame is n periods after the first
    assert abs((t[-1] - t[0]) - (len(t) - 1) * period) <= sil.MS


def test_diagnostics_healthy(nominal: sil.Run, report: dict[str, Any]) -> None:
    """Nothing dropped, aborted, missed or in error on a healthy bus."""
    d = nominal.diag
    report["diag"] = d
    assert d["magic"] == 0x48424447 and d["version"] == 1
    for name, m in d["msg"].items():
        assert m["overflow"] == 0, name
        assert m["aborted"] == 0, name
        assert m["sent"] == m["queued"], name
    assert d["tx_timeouts"] == 0
    assert d["can_error_irqs"] == 0 and d["can_bus_off"] == 0
    assert d["queue_high_water"] < 16
    for name, t in d["task"].items():
        assert t["missed"] == 0, name
    # Frames queued = frames seen on the bus
    sent = {i: d["msg"][MESSAGES[i][0]]["sent"] for i in MESSAGES}
    seen = {i: len(nominal.ids(i)) for i in MESSAGES}
    for i in MESSAGES:
        assert sent[i] - seen[i] in (0, 1), (hex(i), sent[i], seen[i])


def test_release_timing(nominal: sil.Run, report: dict[str, Any]) -> None:
    """Task release jitter within 1 ms and no cumulative phase error.

    From the firmware's 25 ns time stamps of each release (HB-TIM-002).
    """
    out: dict[str, dict[str, float]] = {}
    for name, t in nominal.diag["task"].items():
        nominal_counts = TASK_PERIOD_MS[name] * TS_PER_MS
        n = t["releases"] - 1          # periods measured
        assert n > 0, name
        mean_dev = t["dev_sum"] / n
        var = max(t["dev_sq"] / n - mean_dev ** 2, 0.0)
        out[name] = {
            "releases": t["releases"],
            "period_min_us": t["period_min"] / 40,
            "period_max_us": t["period_max"] / 40,
            "period_mean_us": (nominal_counts + mean_dev) / 40,
            "period_std_us": math.sqrt(var) / 40,
            "period_p2p_us": (t["period_max"] - t["period_min"]) / 40,
            "phase_last_us": t["phase_last"] / 40,
            "phase_min_us": t["phase_min"] / 40,
            "phase_max_us": t["phase_max"] / 40,
        }
        assert t["period_min"] >= nominal_counts - TS_PER_MS, name
        assert t["period_max"] <= nominal_counts + TS_PER_MS, name
        assert -TS_PER_MS <= t["phase_min"] <= t["phase_max"] <= TS_PER_MS, name
    report["release_timing"] = out
    d = nominal.diag
    report["submit_latency_us"] = {
        "min": d["submit_min"] / 40, "max": d["submit_max"] / 40,
        "mean": d["submit_sum"] / d["submit_count"] / 40,
        "count": d["submit_count"]}
    # Release to mailbox write: well inside one tick
    assert d["submit_max"] < TS_PER_MS


def test_stack_high_water(nominal: sil.Run, report: dict[str, Any]) -> None:
    """Every stack keeps at least a quarter free (HB-MEM-006)."""
    d = nominal.diag
    free = {name: t["stack_free_min"] for name, t in d["task"].items()}
    free["CanTxTask"] = d["can_tx_stack_free_min"]
    free["idle"] = d["idle_stack_free_min"]
    report["stack_free_words"] = free
    for name, words in free.items():
        assert 0 < words, name
        assert words >= STACK_WORDS[name] // 4, (name, words)


# --------------------------------------------------------------------------
# Static allocation (HB-MEM-001, HB-MEM-002, HB-MEM-004)
# --------------------------------------------------------------------------

def test_no_allocator_linked(elf: Path) -> None:
    """No allocator symbol and no dynamic task creation in the image."""
    nm = os.environ.get("HB_NM", "nm")
    out = subprocess.run([nm, str(elf)], check=True, capture_output=True,
                         text=True).stdout
    names = {line.split()[-1] for line in out.splitlines() if line.strip()}
    for bad in ("malloc", "calloc", "realloc", "free", "pvPortMalloc",
                "vPortFree", "xTaskCreate", "xQueueGenericCreate"):
        assert bad not in names, bad
    for good in ("xTaskCreateStatic", "xQueueGenericCreateStatic",
                 "vApplicationGetIdleTaskMemory"):
        assert good in names, good


def test_config_is_static_only() -> None:
    """FreeRTOSConfig.h and the build select static allocation only."""
    cfg = (PROJECT / "include" / "FreeRTOSConfig.h").read_text()

    def define(name: str) -> str:
        m = re.search(rf"#define\s+{name}\s+(\S+)", cfg)
        assert m, name
        return m.group(1)

    assert define("configSUPPORT_STATIC_ALLOCATION") == "1"
    assert define("configSUPPORT_DYNAMIC_ALLOCATION") == "0"
    assert define("configTOTAL_HEAP_SIZE") == "0"
    assert define("configTICK_RATE_HZ") == "1000U"
    assert define("configMAX_PRIORITIES") == "8"
    assert define("configCHECK_FOR_STACK_OVERFLOW") == "2"
    assert define("configUSE_TRACE_FACILITY") == "1"
    assert define("configUSE_IDLE_HOOK") == "1"
    for build in ("Makefile", "CMakeLists.txt"):
        assert not re.search(r"heap_[1-5]\.c", (PROJECT / build).read_text())


# --------------------------------------------------------------------------
# Rollover (HB-CNT-002, HB-CNT-003)
# --------------------------------------------------------------------------

def test_rollover_every_width(elf: Path, tmp_path: Path) -> None:
    """Counters started near their boundaries roll over correctly.

    The constant ``heartbeat_initial_values`` is patched in a copy of the
    image: the same code, other initial data.
    """
    nm = os.environ.get("HB_NM", "nm")
    sym = symbols(nm, elf)["heartbeat_initial_values"]
    assert sym.size == 8
    patched = tmp_path / "Heartbeat-rollover.elf"
    patch(elf, patched, sym.addr,
          struct.pack(">IHBB", 0xFFFFFFFD, 0xFFFD, 0xFD, 0x02))
    run = sil.run_for(patched, 6.5)
    seq = {i: [value(f) for f in run.ids(i)] for i in MESSAGES}
    assert seq[0x101][:5] == [0xFFFFFFFD, 0xFFFFFFFE, 0xFFFFFFFF, 0, 1]
    assert seq[0x102][:5] == [0xFFFD, 0xFFFE, 0xFFFF, 0, 1]
    assert seq[0x104][:5] == [0xFD, 0xFE, 0xFF, 0x00, 0x01]
    assert seq[0x105][:4] == [0x02, 0x01, 0x00, 0xFF]


# --------------------------------------------------------------------------
# Start-up, reset and determinism (HB-SYS-001)
# --------------------------------------------------------------------------

def test_deterministic_startup(elf: Path) -> None:
    """Two runs of the same image give the same frames at the same times."""
    a = sil.run_for(elf, 3.0)
    b = sil.run_for(elf, 3.0)
    key_a = [(f.t - a.start_t, f.can_id, f.data) for f in a.frames]
    key_b = [(f.t - b.start_t, f.can_id, f.data) for f in b.frames]
    assert key_a == key_b
    assert a.led_edges == b.led_edges


def test_reset_restarts_counters(elf: Path) -> None:
    """After a reset the counters start again from their initial values."""
    m = sil.Machine(elf)
    try:
        m.advance(2500 * sil.MS)
        before = len(m.run.frames)
        m.reset()
        m.advance(2500 * sil.MS)
        after = m.run.frames[before:]
    finally:
        m.close()
    for can_id, (_, _, bits, step, _, initial) in MESSAGES.items():
        vals = [value(f) for f in after if f.can_id == can_id]
        assert len(vals) >= 2, hex(can_id)
        assert vals[0] == initial, (hex(can_id), vals[:3])
        assert vals[1] == (initial + step) % (1 << bits), (hex(can_id), vals[:3])


# --------------------------------------------------------------------------
# CAN faults (HB-CNT-004, HB-LED-005, HB-TX-002)
# --------------------------------------------------------------------------

def test_bus_taken_and_back(elf: Path) -> None:
    """Counters follow the releases, not the transmissions.

    Another node keeps the bus busy for 2 s: the frames of that time are
    lost, their mailboxes are aborted. When the bus is free again, each
    counter has advanced by the releases it missed.
    """
    m = sil.Machine(elf)
    try:
        m.advance(3000 * sil.MS)
        m.board.occupy(2000 * sil.MS * sil.PS_PER_NS)
        m.advance(5000 * sil.MS)
        diag = m.read_diag()
    finally:
        m.close()
    u32 = m.run.ids(0x101)
    gap = max(zip(u32, u32[1:]), key=lambda p: p[1].t - p[0].t)
    assert gap[1].t - gap[0].t >= 1900 * sil.MS
    # The frame after the gap is the oldest that was not aborted yet
    waited = value(gap[1]) - value(gap[0])
    periods = (gap[1].t - gap[0].t) / (10 * sil.MS)
    assert periods - 16 <= waited <= periods + 1
    # and the last frame is where it would have been without the gap
    n = value(u32[-1]) - value(u32[0])
    assert abs((u32[-1].t - u32[0].t) - n * 10 * sil.MS) <= sil.MS
    assert diag["tx_timeouts"] > 0
    assert diag["msg"]["U32_Inc"]["aborted"] >= 150
    for name, t in diag["task"].items():
        assert t["missed"] == 0, name
    assert all(x["overflow"] == 0 for x in diag["msg"].values())


def test_bus_never_free(elf: Path) -> None:
    """With the bus taken from the start no frame gets out; everything
    else runs on."""
    m = sil.Machine(elf)
    try:
        m.board.occupy(4400 * sil.MS * sil.PS_PER_NS)
        m.advance(4300 * sil.MS)
        diag = m.read_diag()
    finally:
        m.close()
    assert m.run.frames == []
    assert len(m.run.led_edges["blue"]) >= 33
    assert diag["task"]["HeartbeatU32Task"]["releases"] >= 420
    assert all(t["missed"] == 0 for t in diag["task"].values())
