#!/usr/bin/env python3
"""Run the LIN master and the LIN slave example on two boards with one bus.

LINFlexD_0 sends on PB2 and receives on PB3. On the boards a transceiver
joins both to the LIN bus, which is low when either board sends low. Here
that bus is computed between short steps of two emulators, so an edge comes
up to one step late: 5 us, against 52 us for a bit at 19200 baud.

Usage: lin_pair.py MASTER.elf SLAVE.elf [MS]
"""

from __future__ import annotations

import sys

from e200_board import MS, Board
from e200_sil import HIGH, LOW

STEP = 5_000_000            # ps


def main(master: str, slave: str, ms: int) -> int:
    """Run both and print what each writes to its terminal."""
    boards = [Board(elf, step=MS, uart=("PD9", 19200), networks=()) for elf in (master, slave)]
    level = True
    for board in boards:
        board.watch("PB2")
        board.sim.drive("dut.PB3", HIGH, source="bus")
        points = [(0, HIGH)]                # the terminals press the space bar every 200 ms
        for start in range(200 * MS, ms * MS, 200 * MS):
            points += [(start, LOW), (start + 312_500_000, HIGH),
                       (start + 364_583_333, LOW), (start + 468_750_000, HIGH)]
        board.sim.wave({"dut.PD12": points}, source="terminal")
    changes = 0
    while boards[0].time < ms * MS:
        for board in boards:
            board.run(STEP)
        bus = all(not b.edges["PB2"] or b.edges["PB2"][-1][1] != "low" for b in boards)
        if bus != level:
            level, changes = bus, changes + 1
            for board in boards:
                board.sim.drive("dut.PB3", HIGH if bus else LOW, source="bus")
    for name, board in zip(("master", "slave"), boards):
        print(f"== {name}\n{board.uart.text}")
        board.close()
    print(f"{changes} changes of the bus")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 1000))
