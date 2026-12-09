"""CAN counts, rollover and a transmit fault, observed in QEMU.

Verifies: HB-ACC-001, HB-CNT-002, HB-CNT-003, HB-LED-005, HB-TX-004
"""

from __future__ import annotations

import os
import tempfile
from pathlib import Path

import cantools.database

from sil_guest import (
    ROOT,
    Diag,
    Guest,
    RunResult,
    patch_counters,
)

ACCEPT_TICK = 60000
IDS = {
    "u32": (0x101, 4, 10),
    "u16": (0x102, 2, 100),
    "u8_inc": (0x104, 1, 1000),
    "u8_dec": (0x105, 1, 2000),
}


def _database() -> cantools.database.Database:
    loaded = cantools.database.load_file(str(ROOT / "dbc" / "heartbeats.dbc"))
    assert isinstance(loaded, cantools.database.Database)
    return loaded


def _values(database: cantools.database.Database, frames: list[tuple[int, bytes]], frame_id: int) -> list[int]:
    message = database.get_message_by_frame_id(frame_id)
    values: list[int] = []
    for ident, payload in frames:
        if ident != frame_id:
            continue
        assert len(payload) == message.length
        decoded = message.decode(payload)
        assert isinstance(decoded, dict)
        counter = decoded["Counter"]
        assert isinstance(counter, int)
        values.append(counter)
    return values


def _tools() -> tuple[Path, str, str]:
    elf = Path(os.environ.get("ELF", str(ROOT / "Heartbeats-cursor.elf")))
    qemu = os.environ.get("QEMU", "/opt/e200-toolchain/bin/qemu-system-ppc")
    nm = os.environ.get("NM", "/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm")
    return elf, qemu, nm


def test_can_counts_for_60s(acceptance: RunResult) -> None:
    """A half-open 60000-tick window holds 6000, 600, 60 and 30 frames.

    Identifiers, DLC and big-endian counters come from the DBC. Missed
    releases and queue overflows stay at zero.
    """
    diag = acceptance.diag
    assert ACCEPT_TICK <= diag.tick < ACCEPT_TICK + 10
    assert diag.queue_overflow == 0
    assert diag.stack_overflow == 0
    assert diag.flexcan_busoff == 0
    database = _database()
    seen = {ident for ident, _payload in acceptance.frames}
    assert seen == {0x101, 0x102, 0x104, 0x105}
    for name, (frame_id, _dlc, period) in IDS.items():
        values = _values(database, acceptance.frames, frame_id)
        expected = diag.tick // period
        task = diag.task(name)
        message = diag.message(name)
        assert task.missed == 0
        assert task.releases == expected
        assert task.periods == expected - 1
        assert message.dropped == 0
        assert message.queued == expected
        assert message.sent == expected
        assert message.aborted == 0
        assert len(values) == expected
        if name == "u8_dec":
            assert values[0] == 255
            assert all(nxt == (prev - 1) & 0xFF for prev, nxt in zip(values, values[1:]))
        else:
            assert values[0] == 0
            assert values[-1] == expected - 1
            assert all(nxt == prev + 1 for prev, nxt in zip(values, values[1:]))
    assert len(acceptance.frames) == 6690


def test_release_jitter_is_one_tick(acceptance: RunResult) -> None:
    """Phase error stays inside a single 1 ms tick before the final single-step.

    The idle hook also stored a non-zero stack watermark for every task.
    The last few ticks are single-stepped so the stop lands in the window,
    and that probe can add a tick of phase. The check uses the phase recorded
    on the pause before that single-step.
    """
    for name in ("u32", "u16", "u8_inc", "u8_dec", "led_red", "led_green", "led_blue"):
        task = acceptance.diag.task(name)
        phase_max = acceptance.settled_phase_max.get(name, task.phase_max_ticks)
        assert -1 <= task.phase_min_ticks <= phase_max <= 1
        assert task.period_max_pit > 0
        assert 64 <= task.stack_free_words < 256
    assert 64 <= acceptance.diag.idle_stack_free_words < 256
    assert 64 <= acceptance.diag.task("can_tx").stack_free_words < 256


def test_rollover_patched_elf() -> None:
    """A patched copy starts one count before each unsigned boundary.

    The running sources are unchanged. Only the ``.data`` initialiser in
    the copy is rewritten.
    """
    elf, qemu, nm = _tools()
    with tempfile.TemporaryDirectory() as tmp:
        patched = Path(tmp) / "rollover.elf"
        patch_counters(elf, patched, nm)
        guest = Guest(patched, qemu, nm, peer=True)
        guest.start()
        try:
            # The decrement wraps on its third release, which is tick 6000.
            result = guest.run_until_tick(6010, hang_s=60)
        finally:
            guest.close()
    database = _database()
    sequences = {
        0x101: (0xFFFFFFFE, 1),
        0x102: (0xFFFE, 1),
        0x104: (254, 1),
        0x105: (1, -1),
    }
    for frame_id, (start, step) in sequences.items():
        values = _values(database, result.frames, frame_id)
        assert len(values) >= 3
        assert values[0] == start
        for index, value in enumerate(values):
            assert value == (start + step * index) & ((1 << (8 * IDS[_name(frame_id)][1])) - 1)


def _name(frame_id: int) -> str:
    for name, (ident, _dlc, _period) in IDS.items():
        if ident == frame_id:
            return name
    raise KeyError(frame_id)


def _aborted(diag: Diag) -> int:
    return sum(item.aborted for item in diag.messages)


def _led_releases(diag: Diag) -> tuple[int, int, int]:
    return (
        diag.task("led_red").releases,
        diag.task("led_green").releases,
        diag.task("led_blue").releases,
    )


def test_can_fault_leds_continue() -> None:
    """With no CAN peer, mailboxes abort and the LED tasks keep releasing.

        If the model still completes transmits without a peer, the test
        masks the transmit interrupt and freezes FlexCAN_0 so a mailbox
        stays busy until the timeout aborts it.
        """
    elf, qemu, nm = _tools()
    guest = Guest(elf, qemu, nm, peer=False)
    guest.start()
    try:
        first = guest.run_until_tick(400, hang_s=30)
        if _aborted(first.diag) == 0:
            guest.mask_tx_irq()
        second = guest.run_until_tick(first.diag.tick + 500, hang_s=30)
    finally:
        guest.close()
    before = _led_releases(first.diag)
    after = _led_releases(second.diag)
    assert after[0] > before[0]
    assert after[1] > before[1]
    assert after[2] > before[2]
    assert _aborted(second.diag) > _aborted(first.diag), [
        (item.name, item.sent, item.aborted) for item in second.diag.messages
    ]
    for name in ("led_red", "led_green", "led_blue"):
        assert second.diag.task(name).missed == 0
