#!/usr/bin/env python3
"""Run Blink5 on e200-rs and check its XCP calibrations.

Needs e200-sim, the emulator of the board, in PATH or named by E200_SIM:
github.com/dapperfu/e200-emu-rs.

  ./sil_test.py [--nm llvm-nm] [Blink5.elf]

The LEDs are read from the measurements J1_04_led .. J1_12_led in a DAQ
list on the "10ms" event, so a check resolves 10 ms: J1-04 to J1-08 at
their defaults change too fast for it and are checked at their pins.

Checks: the fifteen parameters as the program sets them; J1-12 and J1-10
on and off for 250 and 125 ms; J1_12_freq_hz 5 (100 ms each); 1 Hz at
J1_12_duty_pct 20 (200 ms on, 800 ms off); J1_08_duty_pct 100 and 0;
J1_10_enabled cleared and set; at the pins, the five default rates, the
heart beat of the red LED and the blue LED with the potentiometer at 1229.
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

CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
HEADER = ("J1-4", "J1-6", "J1-8", "J1-10", "J1-12")
TIMEOUT = 60     # seconds of the board, for each thing the test waits for
LOOP_MS = 10     # nominal period of the XCP loop

PINS = ("J1_04", "J1_06", "J1_08", "J1_10", "J1_12")
# The DAQ list: name and size, in the order of the packet
DAQ = tuple((p + "_led", 1) for p in PINS)
SYMBOLS = (tuple(n for n, s in DAQ) +
           tuple(p + s for p in PINS
                 for s in ("_enabled", "_freq_hz", "_duty_pct")))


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
    def __init__(self, sym):
        self.ok = True
        self.sym = sym
        self.samples = []       # every DAQ packet, as a dictionary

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
            if can_id == CAN_ID_XCP_RES and data[0] == 0 and dlc >= 6:
                values = struct.unpack(">5B", data[1:6])
                self.samples.append(dict(zip((n for n, s in DAQ), values)))
        return out

    def sample(self, count):
        """Wait for count more DAQ packets, return them."""
        start = len(self.samples)
        self.rx(lambda f: len(self.samples) >= start + count)
        return self.samples[start:]

    def wait(self, what, cond):
        """Wait for a DAQ packet at which cond(sample) holds."""
        self.rx(lambda f: self.samples and cond(self.samples[-1]))
        good = bool(self.samples and cond(self.samples[-1]))
        if not good:
            print("  last: %s" % (self.samples[-1] if self.samples else None))
        self.check(what, good)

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

    def upload_float(self, name):
        raw = self.upload(name, 4)
        return None if raw is None else struct.unpack(">f", raw.to_bytes(4, "big"))[0]

    def download_float(self, name, value):
        self.download(name, 4, int.from_bytes(struct.pack(">f", value), "big"))

    def daq_start(self):
        """One DAQ list on event 0, the XCP loop: the read only objects."""
        self.xcp_ok([0xD6])                             # FREE_DAQ
        self.xcp_ok([0xD5, 0, 0, 1])                    # ALLOC_DAQ: 1 list
        self.xcp_ok([0xD4, 0, 0, 0, 1])                 # ALLOC_ODT: 1 ODT
        self.xcp_ok([0xD3, 0, 0, 0, 0, len(DAQ)])       # ALLOC_ODT_ENTRY
        self.xcp_ok([0xE2, 0, 0, 0, 0, 0])              # SET_DAQ_PTR
        for name, size in DAQ:                          # WRITE_DAQ
            self.xcp_ok([0xE1, 0xFF, size, 0] +
                        list(struct.pack(">I", self.sym[name])))
        self.xcp_ok([0xE0, 0, 0, 0, 0, 0, 1, 0])        # SET_DAQ_LIST_MODE
        self.xcp_ok([0xDE, 1, 0, 0])                    # START_STOP_DAQ_LIST

    def runs(self, led, changes):
        """Lengths, in DAQ packets, of whole runs of one LED state."""
        lengths = []
        last = None
        length = 0
        start = len(self.samples)
        # One more change: the run before the first change is not whole,
        # and the run after the last one is not counted
        self.rx(lambda f: sum(
            1 for a, b in zip(self.samples[start:], self.samples[start + 1:])
            if a[led] != b[led]) >= changes + 1)
        for sample in self.samples[start:]:
            if sample[led] == last:
                length += 1
            else:
                lengths.append(length)
                last = sample[led]
                length = 1
        return lengths[2:]      # without the empty and the partial first run

    def on_off(self, led, cycles=3):
        """Whole on and off runs of one LED, in DAQ packets (10 ms)."""
        start = len(self.samples)
        self.rx(lambda f: sum(
            1 for a, b in zip(self.samples[start:], self.samples[start + 1:])
            if a[led] != b[led]) >= 2 * cycles + 2)
        runs = []
        last, length = None, 0
        for s in self.samples[start:]:
            if s[led] == last:
                length += 1
            else:
                if last is not None:
                    runs.append((last, length))
                last, length = s[led], 1
        runs = runs[1:]          # the first run is not whole
        return ([n for v, n in runs if v], [n for v, n in runs if not v])

    def edge_times(self, pin):
        """The times between the edges of a pin, in ms"""
        edges = [t for t, _ in self.board.edges[pin]]
        return [(b - a) / 1e9 for a, b in zip(edges, edges[1:])]

    def check_on_off(self, led, on_ms, off_ms):
        on, off = self.on_off(led)
        print("  %s: on %s, off %s packets" % (led, on, off))
        self.check("%s on %d ms, off %d ms" % (led, on_ms, off_ms),
                   len(on) >= 2 and len(off) >= 2 and
                   all(abs(n - on_ms // LOOP_MS) <= 1 for n in on) and
                   all(abs(n - off_ms // LOOP_MS) <= 1 for n in off))

    def check_rate(self, led, rate_ms):
        want = rate_ms // LOOP_MS
        lengths = self.runs(led, 4)
        print("  %s: runs of %s packets" % (led, lengths))
        self.check("%s changes every %d ms (%d runs of the XCP loop)"
                   % (led, rate_ms, want),
                   len(lengths) >= 4 and
                   all(abs(n - want) <= 1 for n in lengths))

    def run(self, elf):
        with Board(elf) as self.board:
            self.can = self.board.can
            self.can.settimeout(0.2)
            self.board.pot(0)

            res = self.xcp([0xFF, 0x00])
            self.check("XCP CONNECT, Motorola byte order",
                       res and res[0] == 0xFF and res[2] & 1)

            freqs = [self.upload_float(p + "_freq_hz") for p in PINS]
            duties = [self.upload_float(p + "_duty_pct") for p in PINS]
            enables = [self.upload(p + "_enabled", 1) for p in PINS]
            self.check("parameters: J1-04..J1-12 at 32, 16, 8, 4, 2 Hz",
                       freqs == [32.0, 16.0, 8.0, 4.0, 2.0])
            self.check("parameters: every duty cycle 50 %",
                       duties == [50.0] * 5)
            self.check("parameters: every LED enabled", enables == [1] * 5)

            self.daq_start()
            samples = self.sample(20)
            self.check("XCP DAQ on the event of the XCP loop",
                       len(samples) == 20)

            # Defaults: 2 Hz and 4 Hz at 50 %
            self.check_on_off("J1_12_led", 250, 250)
            self.check_on_off("J1_10_led", 125, 125)

            # The same at the pins, and the two LEDs of the board
            self.board.pot(1229)                # blue: 3 ms of 10 ms
            self.board.watch(*HEADER, "LED_RED", "LED_BLUE")
            self.board.run(3 * 10**12)
            for pin, hz in zip(HEADER, (32, 16, 8, 4, 2)):
                times = self.edge_times(pin)
                self.check("%s changes every %.3f ms, within 0.1 ms"
                           % (pin, 500 / hz), len(times) >= 10 and
                           all(abs(t - 500 / hz) < 0.1 for t in times))
            times = self.edge_times("LED_RED")
            beats = [sum(times[i:i + 4]) for i in range(len(times) - 3)]
            self.check("red LED: two pulses of 70 ms in a beat of 1000 ms",
                       beats and sum(abs(t - 70) < 0.1 for t in times) >= 4
                       and all(abs(b - 1000) < 0.1 for b in beats))
            times = self.edge_times("LED_BLUE")[-20:]
            self.check("blue LED: on for 5 ticks (3.125 ms) of every 10 ms",
                       len(times) == 20 and
                       all(min(abs(t - 3.125), abs(t - 6.875)) < 0.1
                           for t in times))

            # Frequency
            self.download_float("J1_12_freq_hz", 5.0)
            self.check("J1_12_freq_hz reads back 5.0",
                       self.upload_float("J1_12_freq_hz") == 5.0)
            self.check_on_off("J1_12_led", 100, 100)

            # Duty cycle: 1 Hz at 20 %
            self.download_float("J1_12_freq_hz", 1.0)
            self.download_float("J1_12_duty_pct", 20.0)
            self.check_on_off("J1_12_led", 200, 800)

            # Duty cycle 100 % and 0 %
            self.download_float("J1_08_duty_pct", 100.0)
            samples = self.sample(60)[5:]
            self.check("J1_08_duty_pct 100: always on",
                       samples and all(s["J1_08_led"] for s in samples))
            self.download_float("J1_08_duty_pct", 0.0)
            samples = self.sample(60)[5:]
            self.check("J1_08_duty_pct 0: always off",
                       samples and not any(s["J1_08_led"] for s in samples))

            # Enable: off at once, back to its blinking
            self.download("J1_10_enabled", 1, 0)
            samples = self.sample(60)[5:]
            self.check("J1_10_enabled 0: the LED stays off",
                       samples and not any(s["J1_10_led"] for s in samples))
            self.check("J1_12 keeps blinking meanwhile",
                       {s["J1_12_led"] for s in self.sample(100)} == {0, 1})
            self.download("J1_10_enabled", 1, 1)
            self.check_on_off("J1_10_led", 125, 125)

            self.xcp_ok([0xDD, 0])                      # START_STOP_SYNCH: stop
        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="Blink5.elf")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    sym = symbols(args.nm, args.elf, SYMBOLS)
    ok = Test(sym).run(args.elf)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
