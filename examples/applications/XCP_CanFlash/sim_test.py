#!/usr/bin/env python3
"""Program the DEVKIT-MPC5744P over CAN in a simulator.

Needs e200-sim (https://github.com/dapperfu/e200-emu-rs), which models the
flash controller, and its Python client:

  ./sim_test.py --e200-rs /path/to/e200-rs     (or E200_RS=...)

Every case starts with a board that has only the bootloader in flash. The
cases run at the same time, each with a simulator of its own, in virtual time
(no CAN interface needed). Exit status 0 when every check passes.
"""
import argparse
import concurrent.futures
import os
import re
import struct
import subprocess
import sys

import xcp_flash

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, "XCP_CanFlash.hex")
BOOT = os.path.join(HERE, "XCP_CanFlash_Boot", "XCP_CanFlash_Boot.elf")
NET = "dut.CAN0"
CMD, RES, IO = 0x7E0, 0x7E1, 0x120
MS = 10**9                                  # the simulator counts picoseconds


class Board:
    """A simulated board. Also the bus of xcp_flash.Flasher."""

    def __init__(self, root):
        sys.path.insert(0, os.path.join(root, "clients", "python"))
        import e200_sil
        self.sil = e200_sil
        self.proc = subprocess.Popen(
            [os.path.join(root, "target", "release", "e200-sim"), "serve",
             BOOT, "--board", "DEVKIT-MPC5744P-rev-E1", "--once",
             "--tcp", "127.0.0.1:0"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        port = None
        lines = []
        while port is None:
            line = self.proc.stdout.readline()
            if not line:
                raise RuntimeError("e200-sim: " + "".join(lines))
            lines.append(line)
            port = re.search(r"127\.0\.0\.1:(\d+)", line)
        self.sim = e200_sil.Client.tcp("127.0.0.1", int(port[1]), timeout=300)
        self.cursor = 0
        self.answers = []
        self.io = 0                         # frames 0x120 of the application
        self.pending = 0                    # EV_CMD_PENDING

    def close(self):
        self.sim.close()
        self.proc.terminate()
        self.proc.wait()

    def run(self, ms):
        run = self.sim.run_for(int(ms * MS))
        if run.reason != "time_reached":
            raise RuntimeError("the simulation stopped: %s" % run.stop)
        frames, self.cursor = self.sim.can_receive(NET, self.cursor)
        for frame in frames:
            if frame.id == RES:
                self.answers.append(frame.data)
                self.pending += frame.data == b"\xfd\x05"
            self.io += frame.id == IO

    def send(self, data):
        self.sim.can_send(NET, CMD, bytes(data))

    def recv(self, timeout):
        waited = 0.0
        while not self.answers:
            if waited >= timeout * 1000:
                return None
            step = 0.25 if waited < 5 else 5
            self.run(step)
            waited += step
        return self.answers.pop(0)

    def ask(self, *data):
        """The answer to one command, without the events before it."""
        self.answers.clear()
        self.send(data)
        while True:
            res = self.recv(2.0)
            if res is None or res[0] != 0xFD:
                return res

    def app_runs(self):
        self.run(100)
        self.io = 0
        self.run(100)
        return self.io >= 8                 # one every 10 ms

    def flash(self, path=APP):
        self.answers.clear()
        xcp_flash.flash(self, path, log=lambda text: None)

    def load_app(self):
        """Bootloader and application in flash at once."""
        segments = [segment for path in (BOOT[:-3] + "hex", APP)
                    for segment in xcp_flash.read_hex(path)]
        self.sim.load_image("dut", 0, segments, boot="boot_header")
        self.sim.reset()


def write_hex(path, segments):
    def record(kind, offset, data):
        body = struct.pack(">BHB", len(data), offset, kind) + data
        return ":%s%02X\n" % (body.hex().upper(), -sum(body) & 0xFF)

    with open(path, "w", encoding="ascii") as file:
        for addr, data in segments:
            for i in range(0, len(data), 16):
                at = addr + i
                file.write(record(4, 0, struct.pack(">H", at >> 16)))
                file.write(record(0, at & 0xFFFF, data[i:i + 16]))
        file.write(record(1, 0, b""))


def case_flash(b, check):
    """Program from the bootloader, then from the running application."""
    b.run(100)
    check("without an application the bootloader waits", b.io == 0)
    res = b.ask(0xFF, 0)
    check("bootloader: CONNECT offers programming", res and res[1] == 0x10)
    b.flash()
    check("the application starts after programming", b.app_runs())
    check("EV_CMD_PENDING was sent during the erase", b.pending > 5)

    res = b.ask(0xFF, 0)
    check("application: CONNECT offers CAL, DAQ and programming",
          res and res[1] == 0x15)
    check("application: GET_SECTOR_INFO",
          b.ask(0xCD, 0, 6) == bytes.fromhex("ff06060001000000"))
    check("application: PROGRAM_CLEAR before PROGRAM_START is refused",
          b.ask(0xD1, 0, 0, 0, 0, 1, 0, 0) == b"\xfe\x29")
    check("the application still runs", b.app_runs())
    b.flash()
    check("programmed from the running application, and it starts again",
          b.app_runs())

    b.ask(0xFF, 0)
    res = b.ask(0xD2)
    check("PROGRAM_START is answered by the bootloader",
          res == bytes.fromhex("ff0001082b0000"))
    check("the application is stopped", not b.app_runs())
    b.ask(0xFE)
    check("DISCONNECT without a change returns to it", b.app_runs())


def power_loss(clears, share):
    """Power loss after so many erased sectors and 1/share of the data."""
    def case(b, check):
        b.load_app()
        check("the application runs", b.app_runs())
        xcp = xcp_flash.Flasher(b)
        b.answers.clear()
        xcp.connect()
        xcp.program_start()
        if clears == 0:
            # Only the second sector, which leaves the header to the bootloader
            xcp.set_mta(0x01000000)
            b.send(bytes.fromhex("d100000000040000"))
            b.run(700)                      # 315 ms header, then 884 ms
        else:
            xcp.clear(0x00FA0000, 0x10000)
            xcp.clear(0x01000000, 0x40000)
        for addr, data in xcp_flash.read_hex(APP) if share else ():
            xcp.program(addr, data[:len(data) // share])
        b.sim.reset()
        check("the bootloader waits", not b.app_runs())
        b.flash()
        check("programmed again", b.app_runs())
    return case


def case_button(b, check):
    """An application without XCP, and the way back."""
    other = os.path.join(HERE, "..", "..", "basics",
                         "Hello_World_PLL_Interrupt",
                         "Hello_World_PLL_Interrupt.hex")
    if not os.path.exists(other):
        print("SKIP  button: build Hello_World_PLL_Interrupt first")
        return
    b.flash(other)
    b.run(200)
    check("Hello_World_PLL_Interrupt runs and knows no XCP",
          b.ask(0xFF, 0) is None)
    b.sim.drive("dut.SW1", b.sil.HIGH)
    b.sim.reset()
    b.run(100)
    b.sim.drive("dut.SW1", b.sil.LOW)
    check("SW1 during a reset starts the bootloader",
          (b.ask(0xFF, 0) or b"\0\0")[1] == 0x10)
    b.flash()
    check("the example is back", b.app_runs())


def case_errors(b, check):
    """What the bootloader has to refuse."""
    b.run(50)
    xcp = xcp_flash.Flasher(b)
    check("silent before CONNECT", b.ask(0xFD) is None)
    xcp.connect()
    check("PROGRAM needs PROGRAM_START",
          b.ask(0xD0, 1, 0) == b"\xfe\x29")
    xcp.program_start()
    xcp.set_mta(0x01000000)
    check("PROGRAM needs PROGRAM_CLEAR", b.ask(0xD0, 1, 0) == b"\xfe\x29")

    def clear(addr, size):
        xcp.set_mta(addr)
        return b.ask(0xD1, 0, 0, 0, *struct.pack(">I", size))

    check("the bootloader cannot be erased",
          clear(0x00F98000, 0x4000) == b"\xfe\x24")
    check("nor data flash", clear(0x00800000, 0x4000) == b"\xfe\x24")
    check("nor beyond the flash", clear(0x011C0000, 0x40001) == b"\xfe\x24")
    check("a range from the middle of a sector is refused",
          clear(0x01001000, 0x1000) == b"\xfe\x22")
    check("a sector is erased", clear(0x00FB0000, 0x10000) == b"\xff")

    # The end of one segment and the start of the next in one doubleword
    data = bytes(range(1, 14))
    xcp.program(0x00FB0000, data)
    xcp.program(0x00FB000E, b"\xaa\xbb")
    xcp.set_mta(0x00FB0008)
    check("UPLOAD shows collected bytes",
          b.ask(0xF5, 7) == b"\xff" + data[8:] + b"\xff\xaa")
    check("CRC-32 of two segments in one doubleword",
          xcp.checksum(0x00FB0000, 16) ==
          xcp_flash.zlib.crc32(data + b"\xff\xaa\xbb"))

    xcp.set_mta(0x00FB0100)
    b.send(bytes([0xD0, 12, 1, 2, 3, 4, 5, 6]))
    check("a lost PROGRAM_NEXT is noticed",
          b.ask(0xCA, 5, 1, 2, 3, 4, 5) == b"\xfe\x29")
    check("PROGRAM_VERIFY refuses an image without a header",
          b.ask(0xC8, 0, 0, 0, 0, 0, 0, 0) == b"\xfe\x32")
    check("and PROGRAM_RESET does not start it", b.ask(0xCF) == b"\xfe\x32")
    xcp.program(0x00FB0000, b"\0")
    check("a doubleword cannot be programmed twice",
          b.ask(0xF3, 0, 0, 0, 0, 0, 0, 1) == b"\xfe\x31")

    bad = os.path.join(b.tmp, "boot_area.hex")
    write_hex(bad, [(0x00F98000, b"\0" * 16)])
    try:
        b.flash(bad)
        refused = False
    except xcp_flash.XcpError as error:
        refused = "not application flash" in str(error)
    check("xcp_flash.py refuses a file for the bootloader's flash", refused)
    b.flash()
    check("a good image can still be programmed", b.app_runs())


def case_ecc(b, check):
    """Unreadable flash, as an interrupted erase can leave it."""
    b.load_app()
    check("the application runs", b.app_runs())
    b.sim.fault_memory_cell("dut", 0x00FA0000, wrong_bits=2)
    b.sim.reset()
    check("uncorrectable boot header: the bootloader waits",
          not b.app_runs())
    check("and answers", (b.ask(0xFF, 0) or b"\0\0")[1] == 0x10)
    b.flash()
    check("programming repairs it", b.app_runs())


CASES = {"flash": case_flash, "button": case_button,
         "errors": case_errors, "ecc": case_ecc,
         "power-loss-erase": power_loss(0, 0),
         "power-loss-erased": power_loss(2, 0),
         "power-loss-half": power_loss(2, 2),
         "power-loss-end": power_loss(2, 1)}


def run_case(name, root):
    import tempfile
    results = []

    def check(text, good):
        results.append(bool(good))
        print("%s  %s: %s" % ("PASS" if good else "FAIL", name, text),
              flush=True)

    try:
        board = Board(root)
    except (OSError, ImportError, RuntimeError) as error:
        check(error, False)
        return False
    try:
        with tempfile.TemporaryDirectory() as board.tmp:
            CASES[name](board, check)
    except Exception as error:              # a check could not be reached
        check("%s: %s" % (type(error).__name__, error), False)
    finally:
        board.close()
    return all(results)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--e200-rs", default=os.environ.get("E200_RS"),
                        help="the source tree of e200-rs, built with "
                             "cargo build --release -p e200-cli")
    parser.add_argument("cases", nargs="*", metavar="case",
                        help="of %s (default: all)" % ", ".join(CASES))
    args = parser.parse_args()
    if not args.e200_rs:
        parser.error("--e200-rs or E200_RS is needed")
    unknown = set(args.cases) - set(CASES)
    if unknown:
        parser.error("no such case: %s" % ", ".join(sorted(unknown)))
    names = args.cases or list(CASES)
    with concurrent.futures.ProcessPoolExecutor(
            min(len(names), os.cpu_count() or 1)) as pool:
        good = list(pool.map(run_case, names, [args.e200_rs] * len(names)))
    sys.exit(0 if all(good) else 1)


if __name__ == "__main__":
    main()
