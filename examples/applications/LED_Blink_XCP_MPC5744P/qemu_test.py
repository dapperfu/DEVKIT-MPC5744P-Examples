#!/usr/bin/env python3
"""Run LED_Blink_XCP_MPC5744P in QEMU and check it over XCP.

Needs the e200 QEMU fork (github.com/dapperfu/qemu, branch
e200-vle-mpc5744p), which has the devkit-mpc5744p machine, and Linux: the
test makes a virtual CAN interface in a user and network namespace of its
own, so it needs no root and leaves nothing behind.

  ./qemu_test.py --qemu /path/to/qemu-system-ppc [--nm powerpc-eabivle-nm]
                 [LED_Blink_XCP_MPC5744P.elf]

The machine has no model of the pins, so the test reads the LEDs from the
read only objects red_led, green_led and blue_led, and the buttons can only
be seen released.

Checks: the six parameters as the program sets them; a DAQ list on the
event of the XCP loop with the LEDs, the buttons and the potentiometer;
each LED changing at its rate, counted in runs of the XCP loop (10 ms); a
new red_rate; green_enabled cleared and set; the potentiometer following
the ADC input. Exit status 0 when every check passes.
"""
import argparse
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time

CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
IFACE = "vcan0"
TIMEOUT = 60     # seconds, for each thing the test waits for
LOOP_MS = 10     # nominal period of the XCP loop

# The DAQ list: name and size, in the order of the packet
DAQ = (("red_led", 1), ("green_led", 1), ("blue_led", 1), ("button1", 1),
       ("button2", 1), ("potentiometer", 2))
RATES = ("blue_rate", "green_rate", "red_rate")
ENABLES = ("blue_enabled", "green_enabled", "red_enabled")
SYMBOLS = tuple(name for name, size in DAQ) + RATES + ENABLES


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

        The guest can run far behind wall time on a busy host, so the test
        waits for what it expects instead of for a fixed time.
        """
        out = []
        end = time.time() + timeout
        while not done(out) and time.time() < end:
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

    def qmp(self, command, **arguments):
        self.qmp_file.write(json.dumps({"execute": command,
                                        "arguments": arguments}) + "\n")
        self.qmp_file.flush()
        while True:
            reply = json.loads(self.qmp_file.readline())
            if "return" in reply or "error" in reply:
                return reply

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

    def check_rate(self, led, rate_ms):
        want = rate_ms // LOOP_MS
        lengths = self.runs(led, 4)
        print("  %s: runs of %s packets" % (led, lengths))
        self.check("%s changes every %d ms (%d runs of the XCP loop)"
                   % (led, rate_ms, want),
                   len(lengths) >= 4 and
                   all(abs(n - want) <= 1 for n in lengths))

    def run(self, qemu, elf, tmp):
        qmp_path = os.path.join(tmp, "qmp.sock")

        subprocess.check_call(["ip", "link", "add", IFACE, "type", "vcan"])
        subprocess.check_call(["ip", "link", "set", IFACE, "up"])
        proc = subprocess.Popen([
            qemu, "-M", "devkit-mpc5744p,canbus0=canbus0",
            "-display", "none", "-monitor", "none",
            "-object", "can-bus,id=canbus0",
            "-object", "can-host-socketcan,id=can0,if=%s,canbus=canbus0"
            % IFACE,
            "-qmp", "unix:%s,server=on,wait=off" % qmp_path,
            "-serial", "null", "-serial", "null",
            "-kernel", elf])
        try:
            self.can = socket.socket(socket.AF_CAN, socket.SOCK_RAW,
                                     socket.CAN_RAW)
            self.can.bind((IFACE,))
            self.can.settimeout(0.2)
            for _ in range(int(TIMEOUT * 10)):
                if os.path.exists(qmp_path):
                    break
                time.sleep(0.1)
            qmp_sock = socket.socket(socket.AF_UNIX)
            qmp_sock.connect(qmp_path)
            self.qmp_file = qmp_sock.makefile("rw")
            self.qmp_file.readline()
            self.qmp("qmp_capabilities")

            res = self.xcp([0xFF, 0x00])
            self.check("XCP CONNECT, Motorola byte order",
                       res and res[0] == 0xFF and res[2] & 1)

            rates = [self.upload(name, 4) for name in RATES]
            enables = [self.upload(name, 1) for name in ENABLES]
            self.check("parameters: rates blue 1000, green 500, red 250 "
                       "ticks", rates == [1000, 500, 250])
            self.check("parameters: every LED enabled", enables == [1, 1, 1])

            self.daq_start()
            samples = self.sample(20)
            self.check("XCP DAQ on the event of the XCP loop",
                       len(samples) == 20)
            self.check("buttons read released, potentiometer 0 for ADC "
                       "input 0",
                       samples and
                       all(s["button1"] == 0 and s["button2"] == 0 and
                           s["potentiometer"] == 0 for s in samples))

            self.check_rate("red_led", 250)
            self.check_rate("green_led", 500)
            self.check_rate("blue_led", 1000)

            # A new rate
            self.download("red_rate", 4, 100)
            self.check("XCP DOWNLOAD red_rate reads back 100",
                       self.upload("red_rate", 4) == 100)
            self.check_rate("red_led", 100)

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
            self.check_rate("green_led", 500)

            # Potentiometer: ADC_1 channel 6
            self.qmp("qom-set", path="/machine/soc/adc_1",
                     property="input[6]", value=3000)
            self.wait("ADC input 3000: potentiometer 3000 in the DAQ list",
                      lambda s: s["potentiometer"] == 3000)
            self.check("XCP SHORT_UPLOAD potentiometer == 3000",
                       self.upload("potentiometer", 2) == 3000)
            self.check("XCP SHORT_UPLOAD button1 and button2 == 0",
                       self.upload("button1", 1) == 0 and
                       self.upload("button2", 1) == 0)
            self.xcp_ok([0xDD, 0])                      # START_STOP_SYNCH: stop
        finally:
            proc.terminate()
            proc.wait()
        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="LED_Blink_XCP_MPC5744P.elf")
    parser.add_argument("--qemu", default="qemu-system-ppc")
    parser.add_argument("--nm", default="nm",
                        help="an nm that reads the ELF (any binutils or "
                             "llvm-nm)")
    args = parser.parse_args()

    if os.environ.get("QEMU_TEST_IN_NS") != "1":
        # Again, as root of a new user and network namespace
        env = dict(os.environ, QEMU_TEST_IN_NS="1")
        os.execvpe("unshare", ["unshare", "-Urn", sys.executable] + sys.argv,
                   env)

    sym = symbols(args.nm, args.elf, SYMBOLS)
    with tempfile.TemporaryDirectory() as tmp:
        ok = Test(sym).run(args.qemu, args.elf, tmp)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
