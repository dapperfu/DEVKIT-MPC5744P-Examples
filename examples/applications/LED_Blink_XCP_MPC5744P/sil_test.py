#!/usr/bin/env python3
"""Run LED_Blink_XCP_MPC5744P on e200-rs and check it over XCP.

Needs e200-sim, the emulator of the board, in PATH or named by E200_SIM:
github.com/dapperfu/e200-emu-rs.

  ./sil_test.py [--nm powerpc-eabivle-nm] [LED_Blink_XCP_MPC5744P.elf]

The test reads the LEDs from the read only objects red_led, green_led and
blue_led and from their pins, and presses SW1 and SW2 of the board.

Checks: the nine parameters as the program sets them; a DAQ list on the
event of the XCP loop with the LEDs, the buttons and the potentiometer;
each LED blinking at its rate in Hz, counted in runs of the XCP loop (10 ms); a
new red_rate; green_enabled cleared and set; a blue_rate of 0; the potentiometer following
the ADC input; the period of the sine, square and sawtooth wave in CAN message
0x170 at 1 Hz and at new frequencies, and frequencies out of range; the waves
in a DAQ list; the LEDs, the buttons and the potentiometer in CAN message 0x171,
unpacked as the DBC file says. Exit status 0 when every check passes.
"""
import argparse
import os
import re
import socket
import struct
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "../../../tests"))
from e200_board import Board  # noqa: E402

CAN_ID_WAVEFORMS = 0x170
CAN_ID_IO = 0x171
CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
TIMEOUT = 60     # seconds of the board, for each thing the test waits for
LOOP_MS = 10     # nominal period of the XCP loop

# The DAQ list: name and size, in the order of the packet
DAQ = (("red_led", 1), ("green_led", 1), ("blue_led", 1), ("button1", 1),
       ("button2", 1), ("potentiometer", 2))
RATES = ("blue_rate", "green_rate", "red_rate")
ENABLES = ("blue_enabled", "green_enabled", "red_enabled")
WAVES = ("sine", "square", "sawtooth")
FREQS = ("sine_freq", "square_freq", "sawtooth_freq")
SYMBOLS = (tuple(name for name, size in DAQ) + RATES + ENABLES + WAVES +
           FREQS)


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
            if can_id == CAN_ID_XCP_RES and data[0] == 0 and dlc == 8:
                values = struct.unpack(">5BH", data[1:])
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

    def io(self):
        """The next message 0x171, by the signals of the DBC file."""
        self.rx(lambda f: f and f[-1][0] == CAN_ID_IO)      # may be an old one
        data = self.rx(lambda f: f and f[-1][0] == CAN_ID_IO)[-1][1]
        out = {"dlc": len(data)}
        for name, start, size, order in self.dbc:
            start, size = int(start), int(size)
            if order == "1":                                # Intel
                raw = int.from_bytes(data, "little") >> start
            else:                                           # Motorola
                top = start // 8 * 8 + 7 - start % 8
                raw = int.from_bytes(data, "big") >> (8 * len(data) - top - size)
            out[name] = raw & ((1 << size) - 1)
        return out

    def check_io(self):
        """Each signal of message 0x171 alone, then all of them."""
        leds = ("LED_Red", "LED_Green", "LED_Blue")
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                               "LED_Blink_XCP_MPC5744P.dbc")) as f:
            block = re.search(r"BO_ %d IO: 3 .*\n((?: SG_ .*\n)+)" % CAN_ID_IO,
                              f.read()).group(1)
        self.dbc = re.findall(r"SG_ (\w+) : (\d+)\|(\d+)@([01])\+", block)
        for name in RATES:
            self.set_freq(name, 0)          # an enabled LED stays on

        def check(on, pot):
            for led in leds:
                self.download(led[4:].lower() + "_enabled", 1, int(led in on))
            for n in (1, 2):
                self.board.button("SW%d" % n, "Button%d" % n in on)
            self.board.pot(pot)
            self.waves(6)                   # the buttons are debounced
            want = {name: int(name in on)
                    for name in leds + ("Button1", "Button2")}
            want.update(dlc=3, Potentiometer=pot)
            got = self.io()
            if got != want:
                print("  want %s\n  got  %s" % (want, got))
            self.check("message 0x171: %s, potentiometer %d"
                       % (", ".join(on) or "all off", pot), got == want)

        check((), 0)
        for name in leds + ("Button1", "Button2"):
            check((name,), 0)
        check((), 0xA5C)
        check(leds + ("Button1", "Button2"), 4095)

    def upload_float(self, name):
        value = self.upload(name, 4)
        return None if value is None else struct.unpack(
            ">f", value.to_bytes(4, "big"))[0]

    def set_freq(self, name, hz):
        self.download(name, 4, int.from_bytes(struct.pack(">f", hz), "big"))

    def waves(self, count):
        """count samples of message 0x170, as a list per wave."""
        frames = self.rx(lambda f: sum(i == CAN_ID_WAVEFORMS
                                       for i, d in f) >= count)
        rows = [struct.unpack(">3h", d) for i, d in frames
                if i == CAN_ID_WAVEFORMS and len(d) == 6]
        return dict(zip(WAVES, zip(*rows))) if rows else {}

    def check_waves(self, hz):
        """Shape and period of each wave, for hz = {wave: frequency}."""
        waves = self.waves(int(4 * 1000 / LOOP_MS / min(hz.values())))
        for name, freq in hz.items():
            v = waves.get(name, ())
            # A period starts at a rise through 0, for the sawtooth at a fall
            sign = -1 if name == "sawtooth" else 1
            starts = [n for n, (a, b) in enumerate(zip(v, v[1:]))
                      if sign * a < 0 <= sign * b]
            periods = [b - a for a, b in zip(starts, starts[1:])]
            want = 1000 / LOOP_MS / freq
            self.check("%s: period %g samples at %g Hz" % (name, want, freq),
                       len(periods) >= 2 and
                       all(abs(n - want) <= 1 for n in periods))
            if name == "square":
                shape = set(v) == {-10000, 10000}
            elif name == "sine":
                shape = max(v, default=0) >= 9500 and min(v, default=0) <= -9500
            else:
                step = 20000 / want
                shape = bool(v) and all(
                    abs(b - a - step) <= 2 or b < a for a, b in zip(v, v[1:]))
            self.check("%s: shape, -1 to 1" % name,
                       shape and max(map(abs, v)) <= 10000)

    def check_waves_daq(self):
        """A DAQ list with one wave in each of its three ODTs."""
        self.xcp_ok([0xD6])                             # FREE_DAQ
        self.xcp_ok([0xD5, 0, 0, 1])                    # ALLOC_DAQ
        self.xcp_ok([0xD4, 0, 0, 0, len(WAVES)])        # ALLOC_ODT
        for odt, name in enumerate(WAVES):
            self.xcp_ok([0xD3, 0, 0, 0, odt, 1])        # ALLOC_ODT_ENTRY
        for odt, name in enumerate(WAVES):
            self.xcp_ok([0xE2, 0, 0, 0, odt, 0])        # SET_DAQ_PTR
            self.xcp_ok([0xE1, 0xFF, 4, 0] +            # WRITE_DAQ
                        list(struct.pack(">I", self.sym[name])))
        self.xcp_ok([0xE0, 0, 0, 0, 0, 0, 1, 0])        # SET_DAQ_LIST_MODE
        self.xcp_ok([0xDE, 1, 0, 0])                    # START_STOP_DAQ_LIST
        frames = self.rx(lambda f: sum(i == CAN_ID_WAVEFORMS
                                       for i, d in f) >= 50)
        self.xcp_ok([0xDD, 0])                          # START_STOP_SYNCH: stop
        daq, can, row = [], [], {}
        for can_id, data in frames:
            if can_id == CAN_ID_WAVEFORMS:
                can.append(struct.unpack(">3h", data))
            elif data[0] < len(WAVES) and len(data) == 5:
                row[data[0]] = struct.unpack(">f", data[1:])[0]
                if data[0] == len(WAVES) - 1:
                    daq.append([row.get(n, 9) for n in range(len(WAVES))])
                    row = {}

        def same(skip):
            pairs = list(zip(daq, can[skip:]))
            return len(pairs) >= 45 and all(
                abs(x * 10000 - c) <= 1
                for floats, counts in pairs for x, c in zip(floats, counts))

        # Message 0x170 has the lower identifier and overtakes DAQ packets
        # that wait, and the list may start after the first message
        self.check("XCP DAQ: sine, square and sawtooth, as in message 0x170",
                   any(same(skip) for skip in range(3)))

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

    def check_rate(self, led, hz):
        half_ms = 500 / hz      # on for half a period, off for the other
        want = half_ms / LOOP_MS
        lengths = self.runs(led, 4)
        print("  %s: runs of %s packets" % (led, lengths))
        self.check("%s blinks at %g Hz: changes every %g runs of the "
                   "XCP loop" % (led, hz, want),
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

            rates = [self.upload_float(name) for name in RATES]
            enables = [self.upload(name, 1) for name in ENABLES]
            self.check("parameters: rates blue 0.5, green 1, red 2 Hz",
                       rates == [0.5, 1, 2])
            self.check("parameters: every LED enabled", enables == [1, 1, 1])

            self.check("parameters: every wave at 1 Hz",
                       [self.upload_float(name) for name in FREQS] == [1.0] * 3)

            self.daq_start()
            samples = self.sample(20)
            self.check("XCP DAQ on the event of the XCP loop",
                       len(samples) == 20)
            self.check("buttons read released, potentiometer 0 for ADC "
                       "input 0",
                       samples and
                       all(s["button1"] == 0 and s["button2"] == 0 and
                           s["potentiometer"] == 0 for s in samples))

            self.board.watch("LED_RED", "LED_GREEN", "LED_BLUE")
            self.check_rate("red_led", 2)
            self.check_rate("green_led", 1)
            self.check_rate("blue_led", 0.5)
            for led, rate in (("RED", 250), ("GREEN", 500), ("BLUE", 1000)):
                edges = [t for t, _ in self.board.edges["LED_" + led]]
                times = [(b - a) / 1e9 for a, b in zip(edges, edges[1:])]
                self.check("the %s LED changes every %d ms, within 2 ms"
                           % (led.lower(), rate), len(times) >= 3 and
                           all(abs(t - rate) <= 2 for t in times))

            # A new rate
            self.set_freq("red_rate", 5)
            self.check("XCP DOWNLOAD red_rate reads back 5 Hz",
                       self.upload_float("red_rate") == 5)
            self.check_rate("red_led", 5)

            # Enable: off at once, on again at once
            self.wait("green LED on", lambda s: s["green_led"])
            self.download("green_enabled", 1, 0)
            samples = self.sample(120)[5:]
            self.check("green_enabled 0: the green LED stays off",
                       len(samples) == 115 and
                       not any(s["green_led"] for s in samples))
            self.check("the other LEDs keep blinking",
                       all({s[led] for s in samples} == {0, 1}
                           for led in ("red_led", "blue_led")))
            self.download("green_enabled", 1, 1)
            samples = self.sample(5)
            self.check("green_enabled 1: the green LED is on",
                       samples and samples[-1]["green_led"] == 1)
            self.check_rate("green_led", 1)

            # A rate of 0: the LED stays as it is
            self.wait("blue LED on", lambda s: s["blue_led"])
            self.set_freq("blue_rate", 0)
            samples = self.sample(120)
            self.check("blue_rate 0: the blue LED stays on",
                       len(samples) == 120 and
                       all(s["blue_led"] for s in samples))
            self.set_freq("blue_rate", 0.5)

            # Potentiometer: ADC_1 channel 6
            self.board.pot(3000)
            self.wait("ADC input 3000: potentiometer 3000 in the DAQ list",
                      lambda s: s["potentiometer"] == 3000)
            self.check("XCP SHORT_UPLOAD potentiometer == 3000",
                       self.upload("potentiometer", 2) == 3000)
            self.check("XCP SHORT_UPLOAD button1 and button2 == 0",
                       self.upload("button1", 1) == 0 and
                       self.upload("button2", 1) == 0)
            for n, name in enumerate(("SW1", "SW2"), 1):
                self.board.button(name, True)
                self.wait("%s down: button%d is 1" % (name, n),
                          lambda s: s["button%d" % n] == 1)
                self.board.button(name, False)
                self.wait("%s up: button%d is 0" % (name, n),
                          lambda s: s["button%d" % n] == 0)
            self.xcp_ok([0xDD, 0])                      # START_STOP_SYNCH: stop

            # The waves: each frequency acts on its own wave only
            self.check_waves({"sine": 1, "square": 1, "sawtooth": 1})
            for name, hz in zip(FREQS, (2, 5, 4)):
                self.set_freq(name, hz)
            self.check("XCP DOWNLOAD of the frequencies reads back 2, 5, 4",
                       [self.upload_float(n) for n in FREQS] == [2, 5, 4])
            self.check_waves({"sine": 2, "square": 5, "sawtooth": 4})
            self.check_waves_daq()

            # Out of range: 0, negative and NaN stand still, above 50 Hz is 50
            for name, hz in zip(FREQS, (0, -3, float("nan"))):
                self.set_freq(name, hz)
            self.waves(3)
            waves = self.waves(50)
            self.check("frequency 0, -3 and NaN: the wave stands still",
                       len(waves) == 3 and
                       all(len(set(v)) == 1 for v in waves.values()))
            self.set_freq("square_freq", 1000)
            self.waves(3)
            v = self.waves(50).get("square", ())
            self.check("square_freq 1000 is taken as 50 Hz",
                       len(v) >= 50 and all(a == -b for a, b in zip(v, v[1:])))

            self.check_io()
        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="LED_Blink_XCP_MPC5744P.elf")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    sym = symbols(args.nm, args.elf, SYMBOLS)
    ok = Test(sym).run(args.elf)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
