#!/usr/bin/env python3
"""Run Fault_Manager_MPC5744P on e200-rs and check its CAN, UART and XCP output.

Needs e200-sim, the emulator of the board, in PATH or named by E200_SIM:
github.com/dapperfu/e200-emu-rs.

  ./sil_test.py [--nm powerpc-eabivle-nm] [Fault_Manager_MPC5744P.elf]

The test presses SW1 and SW2 and turns the potentiometer of the board, and
reads the LEDs from the CAN messages and from their pins.

Checks: CAN messages 0x150 and 0x151; the fault of ADC input 0 confirmed
at start-up, healed with the input in range and cleared by SW1; an XCP DAQ
list on the 1 ms event giving about 100 packets per CAN message; the open
circuit of SW2 held, confirmed and healed; a fault made by calibrating
cal_limit_high; XCP SHORT_UPLOAD against the CAN values; the UART lines.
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

CAN_ID_IO = 0x150
CAN_ID_STATUS = 0x151
CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
TIMEOUT = 60     # seconds of the board, for each thing the test waits for

OK, PENDING, LIMP_HOME, HEALING = range(4)
SW1, SW2 = 1, 2
TEST_FAILED, DTC_PENDING, CONFIRMED, ACTIVE = 1, 2, 4, 8     # DTC status bits

SYMBOLS = ("button1", "button2", "potentiometer", "fault_state",
           "sensor_value", "dtc_high_timer_ms", "heal_timer_ms",
           "cal_limit_high", "cal_confirm_ms", "sim_enable", "sim_buttons")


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


def decode(can_id, data):
    """A CAN message as a dictionary of its signals (see the DBC file)."""
    if can_id == CAN_ID_IO and len(data) == 3:
        return {"button1": data[0] & 1, "button2": data[0] >> 1 & 1,
                "red": data[0] >> 2 & 1, "green": data[0] >> 3 & 1,
                "blue": data[0] >> 4 & 1,
                "pot": int.from_bytes(data[1:3], "big")}
    if can_id == CAN_ID_STATUS and len(data) == 7:
        return {"state": data[0] & 3, "inject": data[0] >> 2 & 1,
                "low": data[1] & 15, "high": data[1] >> 4,
                "raw": int.from_bytes(data[2:4], "big"),
                "value": int.from_bytes(data[4:6], "big"),
                "count": data[6]}
    return None


class Test:
    def __init__(self, sym):
        self.ok = True
        self.sym = sym
        self.io = None          # latest decoded 0x150
        self.status = None      # latest decoded 0x151
        self.history = []       # (io, status) at every 0x151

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
            can_id &= 0x1FFFFFFF
            data = raw[8:8 + dlc]
            out.append((can_id, data))
            if can_id == CAN_ID_IO:
                self.io = decode(can_id, data)
            elif can_id == CAN_ID_STATUS:
                self.status = decode(can_id, data)
                self.history.append((self.io, self.status))
        return out

    def wait(self, what, cond, timeout=TIMEOUT):
        """Wait for a 0x151 message at which cond(io, status) holds."""
        def done(frames):
            return (frames and frames[-1][0] == CAN_ID_STATUS and
                    self.io and self.status and cond(self.io, self.status))
        self.rx(done, timeout)
        good = bool(self.io and self.status and cond(self.io, self.status))
        if not good:
            print("  last: %s %s" % (self.io, self.status))
        self.check(what, good)
        return good

    def xcp(self, cmd, quiet=False):
        """Send a command, return its response (not a DAQ packet)."""
        self.can.send(struct.pack("=IB3x8s", CAN_ID_XCP_CMD, len(cmd),
                                  bytes(cmd).ljust(8, b"\0")))

        def is_response(frame):
            return frame[0] == CAN_ID_XCP_RES and frame[1][0] >= 0xFC

        res = [d for i, d in self.rx(lambda f: f and is_response(f[-1]))
               if is_response((i, d))]
        if not quiet:
            print("  XCP %s -> %s" % (bytes(cmd).hex(),
                                      [r.hex() for r in res]))
        return res[0] if res else None

    def xcp_ok(self, cmd):
        res = self.xcp(cmd, quiet=True)
        if not res or res[0] != 0xFF:
            print("  XCP %s failed: %s" % (bytes(cmd).hex(),
                                           res.hex() if res else None))
            self.ok = False
        return res

    def upload(self, name, size):
        res = self.xcp([0xF4, size, 0, 0] +
                       list(struct.pack(">I", self.sym[name])))
        if res and res[0] == 0xFF:
            return int.from_bytes(res[1:1 + size], "big")
        return None

    def download(self, name, size, value):
        """SET_MTA and DOWNLOAD: write a calibration value."""
        self.xcp_ok([0xF6, 0, 0, 0] + list(struct.pack(">I", self.sym[name])))
        self.xcp_ok([0xF0, size] + list(value.to_bytes(size, "big")))

    def buttons(self, bits):
        """Press SW1 and SW2, or let them go"""
        self.board.button("SW1", bits & SW1)
        self.board.button("SW2", bits & SW2)

    def sim_buttons(self):
        """The buttons as calibration values, without the real ones"""
        self.download("sim_enable", 1, 1)
        self.download("sim_buttons", 1, SW2)
        self.wait("sim_enable, sim_buttons 2: SW2 reads pressed",
                  lambda io, st: io["button2"] and not io["button1"])
        self.download("sim_buttons", 1, 0)
        self.wait("sim_buttons 0: SW2 reads released",
                  lambda io, st: not io["button2"])

    def leds_on(self):
        """(red, green, blue) as the pins light them"""
        return tuple(int(self.board.state("LED_" + c) == "on")
                     for c in ("RED", "GREEN", "BLUE"))

    def daq(self):
        """One DAQ list on event 0 (1 ms): button1, button2, potentiometer."""
        entries = (("button1", 1), ("button2", 1), ("potentiometer", 2))
        self.xcp_ok([0xD6])                             # FREE_DAQ
        self.xcp_ok([0xD5, 0, 0, 1])                    # ALLOC_DAQ: 1 list
        self.xcp_ok([0xD4, 0, 0, 0, 1])                 # ALLOC_ODT: 1 ODT
        self.xcp_ok([0xD3, 0, 0, 0, 0, len(entries)])   # ALLOC_ODT_ENTRY
        self.xcp_ok([0xE2, 0, 0, 0, 0, 0])              # SET_DAQ_PTR
        for name, size in entries:                      # WRITE_DAQ
            self.xcp_ok([0xE1, 0xFF, size, 0] +
                        list(struct.pack(">I", self.sym[name])))
        self.xcp_ok([0xE0, 0, 0, 0, 0, 0, 1, 0])        # SET_DAQ_LIST_MODE
        self.xcp_ok([0xDE, 1, 0, 0])                    # START_STOP_DAQ_LIST

        def io_seen(n):
            return lambda f: sum(1 for i, d in f if i == CAN_ID_IO) >= n

        frames = self.rx(io_seen(5))
        self.xcp_ok([0xDD, 0])                          # START_STOP_SYNCH: stop
        marks = [n for n, (i, d) in enumerate(frames) if i == CAN_ID_IO]
        packets = [d for i, d in frames
                   if i == CAN_ID_XCP_RES and d[0] < 0xFC]
        between = [sum(1 for i, d in frames[a:b]
                       if i == CAN_ID_XCP_RES and d[0] < 0xFC)
                   for a, b in zip(marks, marks[1:])]
        print("DAQ packets between 0x150 messages: %s, last: %s"
              % (between, packets[-1].hex() if packets else None))
        self.check("XCP DAQ on the 1 ms event: about 100 packets per CAN "
                   "message", len(between) == 4 and
                   all(90 <= n <= 110 for n in between))
        self.check("XCP DAQ packet is ODT 0 with buttons 0, potentiometer "
                   "2000", packets and
                   packets[-1] == bytes([0, 0, 0, 0x07, 0xD0]))

    def run(self, elf):
        with Board(elf, uart=("PD9", 19200)) as self.board:
            self.can = self.board.can
            self.can.settimeout(0.2)
            self.board.pot(0)

            def leds(io):
                return (io["red"], io["green"], io["blue"])

            # ADC input 0 is below cal_limit_low (200): a fault from the start
            frames = self.rx(lambda f: sum(1 for i, d in f
                                           if i == CAN_ID_STATUS) >= 4)
            ids = [i for i, d in frames if i in (CAN_ID_IO, CAN_ID_STATUS)]
            print("identifiers: %s" % " ".join("%X" % i for i in ids))
            self.check("CAN 0x150 and 0x151 take turns",
                       all(a != b for a, b in zip(ids, ids[1:])))
            self.wait("ADC input 0: limp home, red LED, low fault confirmed, "
                      "substitute value 1000",
                      lambda io, st: st == {
                          "state": LIMP_HOME, "inject": 0,
                          "low": TEST_FAILED | CONFIRMED | ACTIVE, "high": 0,
                          "raw": 0, "value": 1000, "count": 1} and
                      leds(io) == (1, 0, 0) and io["pot"] == 0)
            self.check("the red LED is lit, green and blue are not",
                       self.leds_on() == (1, 0, 0))
            self.check("before that: pending with the blue LED, value held",
                       any(st["state"] == PENDING and leds(io) == (0, 0, 1)
                           and st["low"] == TEST_FAILED | DTC_PENDING
                           and st["value"] == 0
                           for io, st in self.history if io))

            # Potentiometer: ADC_1 channel 6
            self.board.pot(2000)
            self.wait("ADC input 2000: healing, red and blue LED, still the "
                      "substitute",
                      lambda io, st: st["state"] == HEALING and
                      leds(io) == (1, 0, 1) and st["raw"] == 2000 and
                      st["value"] == 1000 and st["low"] == CONFIRMED | ACTIVE)
            self.wait("healed: ok, yellow LED, sensor value 2000, fault "
                      "still in the memory",
                      lambda io, st: st["state"] == OK and
                      leds(io) == (1, 1, 0) and st["value"] == 2000 and
                      st["low"] == CONFIRMED and st["count"] == 1)

            res = self.xcp([0xFF, 0x00])
            self.check("XCP CONNECT, Motorola byte order",
                       res and res[0] == 0xFF and res[2] & 1)
            self.daq()

            # Buttons
            self.buttons(SW1)
            self.wait("SW1: fault memory cleared, green LED",
                      lambda io, st: io["button1"] and st["low"] == 0 and
                      st["count"] == 0 and leds(io) == (0, 1, 0))
            self.buttons(0)
            self.wait("SW1 up", lambda io, st: not io["button1"])
            self.check("the green LED is lit, red and blue are not",
                       self.leds_on() == (0, 1, 0))

            # Open circuit. A long confirmation time, so that the pending
            # state can be read in any case.
            self.download("cal_confirm_ms", 2, 3000)
            self.buttons(SW2)
            self.wait("SW2: open circuit, raw 4095, pending, blue LED, "
                      "value held at 2000",
                      lambda io, st: st["inject"] and st["raw"] == 4095 and
                      st["state"] == PENDING and leds(io) == (0, 0, 1) and
                      st["high"] == TEST_FAILED | DTC_PENDING and
                      st["value"] == 2000 and io["pot"] == 2000)
            self.buttons(0)
            timer = self.upload("dtc_high_timer_ms", 2)
            self.check("XCP SHORT_UPLOAD dtc_high_timer_ms is running",
                       timer is not None and 0 < timer <= 3000)
            self.wait("confirmed: limp home, red LED, substitute value 1000",
                      lambda io, st: st["state"] == LIMP_HOME and
                      leds(io) == (1, 0, 0) and st["value"] == 1000 and
                      st["high"] == TEST_FAILED | CONFIRMED | ACTIVE and
                      st["count"] == 1)
            self.check("XCP SHORT_UPLOAD fault_state == 2 (limp home)",
                       self.upload("fault_state", 1) == LIMP_HOME)
            self.check("XCP SHORT_UPLOAD sensor_value == 1000",
                       self.upload("sensor_value", 2) == 1000)
            self.download("cal_confirm_ms", 2, 500)

            self.buttons(SW2)
            self.wait("SW2 again: no open circuit, healing",
                      lambda io, st: not st["inject"] and st["raw"] == 2000
                      and st["state"] == HEALING and st["value"] == 1000)
            self.buttons(0)
            timer = self.upload("heal_timer_ms", 2)
            self.check("XCP SHORT_UPLOAD heal_timer_ms is running",
                       timer is not None and 0 < timer <= 2000)
            self.wait("healed: ok, yellow LED, sensor value 2000",
                      lambda io, st: st["state"] == OK and
                      leds(io) == (1, 1, 0) and st["value"] == 2000 and
                      st["high"] == CONFIRMED)

            # Calibration: with the limit below the input, 2000 is a fault
            self.download("cal_limit_high", 2, 1500)
            self.wait("cal_limit_high 1500: limp home again, second fault",
                      lambda io, st: st["state"] == LIMP_HOME and
                      st["raw"] == 2000 and st["value"] == 1000 and
                      st["count"] == 2)
            self.download("cal_limit_high", 2, 3900)
            self.wait("cal_limit_high 3900: ok again",
                      lambda io, st: st["state"] == OK and
                      st["value"] == 2000)
            self.sim_buttons()

        uart = self.board.uart.text
        lines = uart.split("\r\n")
        print("UART: %d lines, among them:" % len(lines))
        shown = set()
        for line in lines:
            state = line.partition(" state=")[2].split(" ")[0]
            if state and state not in shown:
                shown.add(state)
                print("  " + line)
        self.check("UART first line: pending",
                   "sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending "
                   "inject=0 raw=0 value=0 low=3 high=0 count=0\r\n"
                   in uart)
        self.check("UART lines of every state",
                   shown >= {"ok", "pending", "limp", "healing"})
        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="Fault_Manager_MPC5744P.elf")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    sym = symbols(args.nm, args.elf, SYMBOLS)
    ok = Test(sym).run(args.elf)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
