"""board_config.h, the CSV files, the DBC file and the lists of tests agree."""
import csv
import os
import re
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [os.path.join(ROOT, "host"), os.path.join(ROOT, "sil")]

import make_dbc
import run_sil
from hil_tests import TARGET


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def table(name):
    with open(os.path.join(ROOT, "hardware", name), newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


CONFIG = {m[0]: int(m[1], 0) for m in re.findall(
    r"#define (\w+)\s+(0x[0-9A-F]+|\d+)U", read("hardware", "board_config.h"))}
PINS = table("pinmux.csv")
WIRES = table("harness.csv")


class Hardware(unittest.TestCase):
    def test_pinmux(self):
        pads = {k: v for k, v in CONFIG.items() if k.startswith("PAD_")}
        self.assertEqual({p["macro"]: int(p["mscr"]) for p in PINS}, pads)
        self.assertEqual(len(set(pads.values())), len(pads), "a pad used twice")
        for p in PINS:
            self.assertEqual((ord(p["pad"][1]) - 65) * 16 + int(p["pad"][2:]), int(p["mscr"]))

    def test_harness(self):
        """Wires go from an output to one input, which has no other source."""
        by_pin = {p["header"]: p for p in PINS}
        seen = set()
        for w in WIRES:
            if w["kind"] in ("wire", "rc", "uart"):
                self.assertEqual(by_pin[w["from"]]["direction"], "out", w["id"])
                self.assertIn(by_pin[w["to"]]["direction"], ("in", "analog"), w["id"])
                self.assertNotIn(w["to"], seen, w["id"])
                seen.add(w["to"])
        self.assertEqual(len({w["id"] for w in WIRES}), len(WIRES))

    def test_comments(self):
        """The pad and header in each comment of board_config.h"""
        for macro, pad, pin in re.findall(
                r"#define (PAD_\w+)\s+\d+U\s+/\* (P[A-J]\d+)\s+(J\d-\d+)",
                read("hardware", "board_config.h")):
            p = next(p for p in PINS if p["macro"] == macro)
            head, n = pin.split("-")
            self.assertEqual((p["pad"], p["header"]), (pad, "%s-%d" % (head, int(n))))


class Messages(unittest.TestCase):
    def test_ids(self):
        ids = {v for k, v in CONFIG.items() if k.startswith("ID_")}
        dbc = {m[0] for m in make_dbc.MESSAGES}
        self.assertEqual(dbc, ids | set(range(0x120, 0x126)))

    def test_dbc_is_current(self):
        self.assertEqual(read(os.path.basename(ROOT) + ".dbc"), make_dbc.text())

    def test_signals(self):
        names = [s[0] for m in make_dbc.MESSAGES for s in m[4]
                 if s[0] not in ("Sequence", "Time")]
        self.assertEqual(len(set(names)), len(names))
        for m in make_dbc.MESSAGES:
            self.assertEqual(make_dbc.dlc(m[4]), 1 if m[0] == 0x100 else 8, m[1])


class Tests(unittest.TestCase):
    def test_target_list(self):
        enum = read("firmware", "application", "hil_manager.h")
        enum = enum[enum.index("enum {"):enum.index("T_COUNT")]
        self.assertEqual(len(re.findall(r"\bT_\w+", enum)), len(TARGET))

    def test_sil_parts(self):
        masks = [p for p in run_sil.PARTS if isinstance(p, int)]
        self.assertEqual(sum(masks), (1 << len(TARGET)) - 1)        # each test once

    def test_analog_pads(self):
        """A pad the ADC converts needs its analog path on (MSCR[APC])"""
        code = ""
        for top in ("src", "firmware"):
            for folder, _, names in os.walk(os.path.join(ROOT, top)):
                for name in names:
                    if name.endswith(".c"):
                        with open(os.path.join(folder, name)) as f:
                            code += f.read()
        with open(os.path.join(ROOT, "hardware", "pinmux.csv")) as f:
            pads = [line.split(",")[0] for line in f if "ADC" in line and line.startswith("PAD_")]
        self.assertIn("PAD_GND_SENSE", pads)
        for pad in pads:
            self.assertRegex(code, r"pad_analog(_input)?\(%s\)" % pad)

    def test_requirements(self):
        """Every requirement is implemented, tested and in the matrix."""
        srs = set(re.findall(r"^\| (HIL-SRS-\d+)", read("requirements", "SRS.md"), re.M))
        cited = set()
        for top in ("firmware", "src"):
            for d, _dirs, files in os.walk(os.path.join(ROOT, top)):
                for f in files:
                    if f.endswith((".c", ".h", ".S")):
                        for line in re.findall(r"HIL-SRS(-\d{3}.*)", read(d, f)):
                            cited |= {"HIL-SRS" + n for n in re.findall(r"-\d{3}", line)}
        self.assertEqual(cited, srs)
        rows = list(csv.DictReader(read("requirements", "traceability.csv").splitlines()))
        self.assertEqual({r["requirement"] for r in rows}, srs)
        std = read("requirements", "STD.md")
        for r in rows:
            self.assertTrue(r["tests"], r["requirement"])
            for t in r["tests"].split():
                self.assertIn(t, std if t.startswith("HIL-") else os.listdir(
                    os.path.join(ROOT, "tests", "unit")), r["requirement"])
            for f in r["source"].split():
                self.assertTrue(os.path.exists(os.path.join(ROOT, f)), f)


class Rtos(unittest.TestCase):
    def test_static_and_tickless(self):
        cfg = read("firmware", "freertos", "FreeRTOSConfig.h")

        def value(name):
            return re.search(r"#define %s\s+(\w+)" % name, cfg)[1]
        self.assertEqual(value("configSUPPORT_DYNAMIC_ALLOCATION"), "0")
        self.assertEqual(value("configSUPPORT_STATIC_ALLOCATION"), "1")
        self.assertEqual(value("configUSE_TICKLESS_IDLE"), "1")
        self.assertEqual(value("configCPU_CLOCK_HZ"), "160000000UL")
        self.assertNotIn("heap_4.c", read("Makefile"))


if __name__ == "__main__":
    unittest.main()
