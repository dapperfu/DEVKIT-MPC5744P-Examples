#!/usr/bin/env python3
"""Run FreeRTOS_XCP_MPC5744P on e200-rs and check its UART, CAN and XCP output.

Needs e200-sim, the emulator of the board, in PATH or named by E200_SIM:
github.com/dapperfu/e200-emu-rs.

  ./sil_test.py [--nm powerpc-eabivle-nm] [FreeRTOS_XCP_MPC5744P.elf]

Checks: the "counter=<n>" lines on the UART, CAN frame 0x100 counting up,
CAN frame 0x101 ten times per 0x100 frame and its payload following the ADC
input,
XCP CONNECT and SHORT_UPLOAD of counter, adc_raw and led_color on
0x7E0/0x7E1. Exit status 0 when every check passes.
"""
import argparse
import os
import socket
import struct
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "../../../tests"))
from e200_board import Board  # noqa: E402

CAN_ID_COUNTER = 0x100
CAN_ID_ADC = 0x101
CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
TIMEOUT = 60     # seconds of the board, for each thing the test waits for


def symbols(nm, elf, names):
    out = subprocess.check_output([nm, elf], text=True)
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in names:
            found[parts[2]] = int(parts[0], 16)
    missing = set(names) - set(found)
    if missing:
        sys.exit("symbols not found in %s: %s" % (elf, ", ".join(missing)))
    return found


class Test:
    def __init__(self):
        self.ok = True
        self.frames = []

    def check(self, name, cond):
        self.ok = self.ok and bool(cond)
        print("%s: %s" % ("PASS" if cond else "FAIL", name))

    def rx(self, done, timeout=TIMEOUT):
        """Collect (id, data) frames until done(frames) or the timeout.

        The time is that of the emulator.
        """
        out = []
        end = self.board.now() + timeout
        while not done(out) and self.board.now() < end:
            try:
                raw = self.can.recv(16)
            except socket.timeout:
                continue
            can_id, dlc = struct.unpack("=IB", raw[:5])
            out.append((can_id & 0x1FFFFFFF, raw[8:8 + dlc]))
        self.frames.extend(out)
        return out

    def xcp(self, cmd):
        self.can.send(struct.pack("=IB3x8s", CAN_ID_XCP_CMD, len(cmd),
                                  bytes(cmd).ljust(8, b"\0")))
        res = [d for i, d in
               self.rx(lambda f: f and f[-1][0] == CAN_ID_XCP_RES)
               if i == CAN_ID_XCP_RES]
        print("  XCP %s -> %s" % (bytes(cmd).hex(), [r.hex() for r in res]))
        return res[0] if res else None

    def upload(self, addr, size, msb_first):
        addr_bytes = struct.pack(">I" if msb_first else "<I", addr)
        res = self.xcp([0xF4, size, 0, 0] + list(addr_bytes))
        if res and res[0] == 0xFF:
            return int.from_bytes(res[1:1 + size],
                                  "big" if msb_first else "little")
        return None

    def run(self, elf, sym):
        with Board(elf, uart=("PD9", 19200)) as self.board:
            self.can = self.board.can
            self.can.settimeout(0.2)
            self.board.pot(0)

            def counters_seen(n):
                return lambda f: sum(1 for i, d in f
                                     if i == CAN_ID_COUNTER) >= n

            frames = self.rx(counters_seen(4))
            counters = [d[0] for i, d in frames if i == CAN_ID_COUNTER]
            adc = [d for i, d in frames if i == CAN_ID_ADC]
            marks = [n for n, (i, d) in enumerate(frames)
                     if i == CAN_ID_COUNTER]
            between = [sum(1 for i, d in frames[a:b] if i == CAN_ID_ADC)
                       for a, b in zip(marks, marks[1:])]
            print("0x100 payloads: %s, 0x101 frames between them: %s"
                  % (counters, between))
            self.check("CAN 0x100 counts up by one",
                       len(counters) == 4 and
                       all(b == (a + 1) & 0xFF
                           for a, b in zip(counters, counters[1:])))
            self.check("CAN 0x101 ten times per 0x100 frame",
                       between and all(9 <= n <= 11 for n in between))
            self.check("CAN 0x101 is colour 0, raw 0 for ADC input 0",
                       adc and adc[-1] == bytes([0, 0, 0]))

            # ADC_1 channel 6: 3000 is colour 3000 >> 9 = 5
            self.board.pot(3000)
            want = (CAN_ID_ADC, bytes([5, 0x0B, 0xB8]))
            frames = self.rx(lambda f: f and f[-1] == want)
            self.check("CAN 0x101 follows the ADC input (colour 5, 0x0BB8)",
                       frames and frames[-1] == want)

            res = self.xcp([0xFF, 0x00])
            self.check("XCP CONNECT", res and res[0] == 0xFF)
            msb_first = bool(res and res[2] & 1)
            self.check("XCP SHORT_UPLOAD adc_raw == 3000",
                       self.upload(sym["adc_raw"], 2, msb_first) == 3000)
            self.check("XCP SHORT_UPLOAD led_color == 5",
                       self.upload(sym["led_color"], 1, msb_first) == 5)
            value = self.upload(sym["counter"], 1, msb_first)
            self.rx(counters_seen(1))
            counters = [d[0] for i, d in self.frames if i == CAN_ID_COUNTER]
            print("counter over XCP: %s, on CAN: %s" % (value, counters))
            self.check("XCP SHORT_UPLOAD counter is a value seen on CAN",
                       value in counters[-3:])

        uart = self.board.uart.text
        print("UART:\n" + uart.replace("\r\n", "\n"))
        self.check("UART counter lines",
                   "counter=0\r\ncounter=1\r\ncounter=2\r\n" in uart)
        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="FreeRTOS_XCP_MPC5744P.elf")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    sym = symbols(args.nm, args.elf, ("counter", "adc_raw", "led_color"))
    ok = Test().run(args.elf, sym)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
