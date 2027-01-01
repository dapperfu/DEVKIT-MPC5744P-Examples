#!/usr/bin/env python3
"""Run Buttons_Pot_CAN_MPC5744P on e200-rs and check its CAN and XCP output.

Needs e200-sim, the emulator of the board, in PATH or named by E200_SIM:
github.com/dapperfu/e200-emu-rs.

  ./sil_test.py [--nm powerpc-eabivle-nm] [Buttons_Pot_CAN_MPC5744P.elf]

Checks: CAN frame 0x120 arrives, its potentiometer and green LED duty follow
the ADC input, XCP CONNECT and SHORT_UPLOAD of potentiometer and
led_green_duty on 0x7E0/0x7E1, and 0x120 keeps coming afterwards;
SW1 and SW2 pressed on the board, in 0x120 and on the blue and the red LED.
Exit status 0 when every check passes.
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

CAN_ID_DEVKIT_IO = 0x120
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
        with Board(elf) as self.board:
            self.can = self.board.can
            self.can.settimeout(0.2)
            self.board.pot(0)

            def io_seen(n):
                return lambda f: sum(1 for i, d in f
                                     if i == CAN_ID_DEVKIT_IO) >= n

            io = [d for i, d in self.rx(io_seen(5)) if i == CAN_ID_DEVKIT_IO]
            self.check("CAN 0x120 arrives with 4 bytes",
                       len(io) >= 5 and all(len(d) == 4 for d in io))
            self.check("CAN 0x120 is potentiometer 0, duty 0 for ADC input 0",
                       io and io[-1][1:] == bytes([0, 0, 0]))

            # ADC_1 channel 6: 3000 is duty 3000 >> 4 = 187
            self.board.pot(3000)
            want = bytes([0x0B, 0xB8, 187])
            frames = self.rx(lambda f: f and f[-1][0] == CAN_ID_DEVKIT_IO
                             and f[-1][1][1:] == want)
            self.check("CAN 0x120 follows the ADC input (0x0BB8, duty 187)",
                       frames and frames[-1][1][1:] == want)

            res = self.xcp([0xFF, 0x00])
            self.check("XCP CONNECT", res and res[0] == 0xFF)
            msb_first = bool(res and res[2] & 1)
            self.check("XCP SHORT_UPLOAD potentiometer == 3000",
                       self.upload(sym["potentiometer"], 2, msb_first) == 3000)
            self.check("XCP SHORT_UPLOAD led_green_duty == 187",
                       self.upload(sym["led_green_duty"], 1, msb_first) == 187)
            self.check("XCP SHORT_UPLOAD button1 == 0",
                       self.upload(sym["button1"], 1, msb_first) == 0)

            self.board.pot(4095)
            want = bytes([0x0F, 0xFF, 255])
            frames = self.rx(lambda f: f and f[-1][0] == CAN_ID_DEVKIT_IO
                             and f[-1][1][1:] == want)
            self.check("CAN 0x120 still follows the ADC input after XCP "
                       "(0x0FFF, duty 255)",
                       frames and frames[-1][1][1:] == want)
            self.check("XCP SHORT_UPLOAD potentiometer == 4095",
                       self.upload(sym["potentiometer"], 2, msb_first) == 4095)

            # Byte 0: SW1, SW2, blue LED, red LED
            for sw, led, down, up in (("SW1", "LED_BLUE", 0x05, 0x04),
                                      ("SW2", "LED_RED", 0x0E, 0x0C)):
                for pressed, bits in ((True, down), (False, up)):
                    self.board.button(sw, pressed)
                    frames = self.rx(lambda f: f and f[-1][0] ==
                                     CAN_ID_DEVKIT_IO and f[-1][1][0] == bits)
                    self.check("%s %s: CAN 0x120 byte 0 is %02X, %s is lit"
                               % (sw, "down" if pressed else "up", bits, led),
                               frames and frames[-1][1][0] == bits and
                               self.board.state(led) == "on")

        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="Buttons_Pot_CAN_MPC5744P.elf")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    sym = symbols(args.nm, args.elf, ("potentiometer", "led_green_duty", "button1"))
    ok = Test().run(args.elf, sym)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
