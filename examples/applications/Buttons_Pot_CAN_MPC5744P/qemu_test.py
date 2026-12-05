#!/usr/bin/env python3
"""Run Buttons_Pot_CAN_MPC5744P in QEMU and check its CAN and XCP output.

Needs the e200 QEMU fork (github.com/dapperfu/qemu, branch
e200-vle-mpc5744p), which has the devkit-mpc5744p machine, and Linux: the
test makes a virtual CAN interface in a user and network namespace of its
own, so it needs no root and leaves nothing behind.

  ./qemu_test.py --qemu /path/to/qemu-system-ppc [--nm powerpc-eabivle-nm]
                 [Buttons_Pot_CAN_MPC5744P.elf]

Checks: CAN frame 0x120 arrives, its potentiometer and green LED duty follow
the ADC input, XCP CONNECT and SHORT_UPLOAD of potentiometer and
led_green_duty on 0x7E0/0x7E1, and 0x120 keeps coming afterwards. The machine
has no model of the SIUL2 pins, so the buttons and the LEDs are not checked.
Exit status 0 when every check passes.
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

CAN_ID_DEVKIT_IO = 0x120
CAN_ID_XCP_CMD = 0x7E0
CAN_ID_XCP_RES = 0x7E1
IFACE = "vcan0"
TIMEOUT = 60     # seconds, for each thing the test waits for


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

    def qmp(self, command, **arguments):
        self.qmp_file.write(json.dumps({"execute": command,
                                        "arguments": arguments}) + "\n")
        self.qmp_file.flush()
        while True:
            reply = json.loads(self.qmp_file.readline())
            if "return" in reply or "error" in reply:
                return reply

    def run(self, qemu, elf, sym, tmp):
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

            def io_seen(n):
                return lambda f: sum(1 for i, d in f
                                     if i == CAN_ID_DEVKIT_IO) >= n

            io = [d for i, d in self.rx(io_seen(5)) if i == CAN_ID_DEVKIT_IO]
            self.check("CAN 0x120 arrives with 4 bytes",
                       len(io) >= 5 and all(len(d) == 4 for d in io))
            self.check("CAN 0x120 is potentiometer 0, duty 0 for ADC input 0",
                       io and io[-1][1:] == bytes([0, 0, 0]))

            # ADC_1 channel 6: 3000 is duty 3000 >> 4 = 187
            self.qmp("qom-set", path="/machine/soc/adc_1",
                     property="input[6]", value=3000)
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

            self.qmp("qom-set", path="/machine/soc/adc_1",
                     property="input[6]", value=4095)
            want = bytes([0x0F, 0xFF, 255])
            frames = self.rx(lambda f: f and f[-1][0] == CAN_ID_DEVKIT_IO
                             and f[-1][1][1:] == want)
            self.check("CAN 0x120 still follows the ADC input after XCP "
                       "(0x0FFF, duty 255)",
                       frames and frames[-1][1][1:] == want)
            self.check("XCP SHORT_UPLOAD potentiometer == 4095",
                       self.upload(sym["potentiometer"], 2, msb_first) == 4095)
        finally:
            proc.terminate()
            proc.wait()

        return self.ok


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("elf", nargs="?", default="Buttons_Pot_CAN_MPC5744P.elf")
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

    sym = symbols(args.nm, args.elf, ("potentiometer", "led_green_duty", "button1"))
    with tempfile.TemporaryDirectory() as tmp:
        ok = Test().run(args.qemu, args.elf, sym, tmp)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
