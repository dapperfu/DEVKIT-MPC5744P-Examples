#!/usr/bin/env python3
"""Run the HIL regression on the board: its own tests, and those of the host.

  ./hil_runner.py --a2l ../FreeRTOS_HIL_Demo_MPC5744P.a2l --can0 can0 \\
                  --can1 can1 --uart /dev/ttyACM0

Results go to reports/<date>.json and .md. Exit status 0: nothing failed.
sil/run_sil.py runs the same class on the emulated board.
"""
import argparse
import datetime
import json
import math
import os
import random
import struct
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import report
from canbus import CanBus
from hil_tests import RESULT, TARGET
from serialport import SerialPort, exchange
from xcp import Xcp, XcpError

WAVES = {0x03A: "Wave_Sine_Value", 0x03B: "Wave_Square_Value", 0x03C: "Wave_Saw_Value"}
STATE = {0: "disarmed", 1: "armed", 2: "running", 3: "passed", 4: "failed"}


class Skip(Exception):
    pass


class Regression:
    """slow: factor for the timeouts. sil: host time says nothing."""

    def __init__(self, bus0, bus1, uart, a2l_path, slow=1.0, sil=False, select=0xFFFFFFFF,
                 settings=None, strap=None):
        self.bus0, self.bus1, self.uart = bus0, bus1, uart
        self.slow, self.sil, self.select = slow, sil, select
        self.settings = settings or {}
        self.strap = strap              # strap(False) opens the jumper: SIL
        self.xcp = Xcp(bus0, a2l_path, timeout=2.0 * slow)
        self.results = []
        self.only = None

    # ---- helpers ----

    def record(self, test_id, name, result, value=None, unit="", note=""):
        self.results.append(dict(id=test_id, name=name, result=result, value=value,
                                 unit=unit, note=note))
        print("%-8s %-13s %-42s %s %s%s" % (
            result.upper(), test_id, name, "" if value is None else "%.4g" % value, unit,
            "  " + note if note else ""), flush=True)

    def host_test(self, test_id, name, fn, unit=""):
        if self.only and not test_id.startswith(self.only + ("HIL-XCP-001",)):
            return
        try:
            ok, value, note = fn()
            self.record(test_id, name, "pass" if ok else "fail", value, unit, note)
        except Skip as e:
            self.record(test_id, name, "skipped", note=str(e))
        except (TimeoutError, XcpError) as e:
            self.record(test_id, name, "fail", note=str(e))

    def wait(self, fn, timeout):
        end = time.monotonic() + timeout * self.slow
        while time.monotonic() < end:
            if fn():
                return True
            time.sleep(0.02)
        return False

    # ---- host tests ----

    def t_connect(self):
        r = self.xcp.connect()
        self.xcp.disconnect()
        self.xcp.connect()
        return r[3] == 8, None, ""

    def t_calibration(self):
        """Blink6 duty cycle written over XCP, seen by the eTimer."""
        x = self.xcp
        old = x.read("Blink6_Duty_pct"), x.read("Blink6_Mode")
        x.write("Blink6_Mode", 1)
        worst = 0.0
        try:
            for duty in (20.0, 65.0):
                x.write("Blink6_Duty_pct", duty)
                near = lambda: max(abs(v - duty) for v in x.read("ETIMER_MeasuredDuty_pct")) < 0.5
                self.wait(near, 5)
                worst = max(worst, max(abs(v - duty) for v in x.read("ETIMER_MeasuredDuty_pct")))
        finally:
            x.write("Blink6_Duty_pct", old[0])
            x.write("Blink6_Mode", old[1])
        return worst < 0.5, worst, ""

    def t_daq_and_waves(self):
        """1 ms DAQ of the sine; every CAN frame has to equal its sample."""
        x, samples, frames = self.xcp, [], []
        enough = threading.Event()

        def on_sample(vals):
            samples.append(vals)
            if len(samples) >= 2000:
                enough.set()

        def on_frame(_when, can_id, data):
            if can_id == 0x03A:
                frames.append(struct.unpack("<fHH", data))
        odts = x.daq_setup(["Wave_Time_ms", "Wave_Sine_Value"], 1)
        self.bus0.add_listener(on_frame)
        try:
            x.daq_start(odts, on_sample)
            enough.wait(10 * self.slow)
        finally:
            x.daq_stop()
            self.bus0.remove_listener(on_frame)
        gaps = sum((b[0] - a[0]) % 65536 != 1 for a, b in zip(samples, samples[1:]))
        self.daq = (len(samples), gaps)
        by_time = {t: v for t, v in samples}
        both = [(v, by_time[t]) for v, _seq, t in frames if t in by_time]
        bad = sum(a != b for a, b in both)
        self.record("HIL-XCP-003", "1 ms DAQ without missing samples",
                    "pass" if len(samples) >= 2000 and gaps == 0 else "fail", gaps, "gaps",
                    "%d samples" % len(samples))
        return len(both) >= 150 and bad == 0, bad, "%d frames" % len(both)

    def t_daq_budget(self):
        """24 variables every 1 ms do not fit: the board has to say no."""
        x = self.xcp
        x.daq_setup([("PWM_CommandedDuty_pct", i % 6) for i in range(24)], 1)
        try:
            x.command(0xDE, 1, 0, 0)
        except XcpError as e:
            x.command(0xD6)
            return e.code == 0x2A, None, str(e)
        x.daq_stop()
        return False, None, "accepted"

    def t_rgb(self):
        x = self.xcp
        names = ("LED_Red_Source", "LED_Green_Source", "LED_Blue_Source")
        old = [x.read(n) for n in names]
        try:
            for n in names:
                x.write(n, 0)
            for n in ("LED_Red_Manual", "LED_Green_Manual", "LED_Blue_Manual"):
                x.write(n, 1)
            on = self.wait(lambda: x.read("LED_RGB_ActualMask") == 7, 2)
            captures = x.read("ETIMER_EdgeCount")
            x.write("LED_RGB_Enable", 0)
            off = self.wait(lambda: x.read("LED_RGB_ActualMask") == 0, 2)
            going = self.wait(lambda: x.read("ETIMER_EdgeCount") != captures, 2)
        finally:
            x.write("LED_RGB_Enable", 1)
            for n, v in zip(names, old):
                x.write(n, v)
            for n in ("LED_Red_Manual", "LED_Green_Manual", "LED_Blue_Manual"):
                x.write(n, 0)
        return on and off and going, None, ""

    def t_wave_frequency(self):
        """Rising zero crossings of the sine, in the time of the board"""
        n = 420
        frames = self.bus0.collect({0x03A}, lambda f: len(f) >= n, 20 * self.slow)
        t, last, cross = 0.0, None, []
        for _when, _id, data in frames:
            v, _seq, ms = struct.unpack("<fHH", data)
            if last is not None:
                t += (ms - last[1]) % 65536
                if last[0] < 0.0 <= v:
                    dt = (ms - last[1]) % 65536
                    cross.append(t - dt * v / (v - last[0]))
            last = (v, ms)
        if len(cross) < 3:
            return False, None, "%d frames" % len(frames)
        hz = 1000.0 * (len(cross) - 1) / (cross[-1] - cross[0])
        err = abs(hz / self.xcp.read("Wave_Sine_Frequency_Hz") - 1.0) * 100.0
        return err <= 0.5, err, ""

    def can_echo(self, bus, n=500):
        if bus is None:
            raise Skip("no CAN1 interface")
        rng, lost, bad = random.Random(5744), 0, 0
        for i in range(n):
            data = struct.pack("<HIH", i, rng.getrandbits(32), i ^ 0xFFFF)
            r = bus.request(0x200, data, bus, 0x201,
                            lambda d: d[:2] == bytes(b ^ 0xFF for b in data[:2]), 0.5 * self.slow)
            lost += r is None
            bad += r is not None and r[1] != bytes(b ^ 0xFF for b in data)
        return lost == 0 and bad == 0, lost + bad, "%d requests" % n

    def t_gateway(self, n=300):
        if self.bus1 is None:
            raise Skip("no CAN1 interface")
        times, lost = [], 0
        for i in range(n):
            a, b = (self.bus0, self.bus1) if i % 2 else (self.bus1, self.bus0)
            data = struct.pack("<II", i, 0xC0DE5744)
            r = a.request(0x210, data, b, 0x211, lambda d: d == data, 0.5 * self.slow)
            if r is None:
                lost += 1
            else:
                times.append(r[0] * 1000.0)
        p99 = sorted(times)[int(0.99 * (len(times) - 1))] if times else math.inf
        note = "%d requests, %d lost" % (n, lost)
        if self.sil:
            return lost == 0, None, note + "; the time is not judged in SIL"
        return lost == 0 and p99 < 5.0, p99, note

    def t_bus_errors(self):
        x = self.xcp
        names = ("CAN_ErrorCount", "CAN_BusOffCount", "CAN_LostCount", "CAN_DroppedCount")
        buses = 1 if self.bus1 is None else 2
        before = [x.read(n)[:buses] for n in names]
        seq = []

        def on_frame(_when, can_id, data):
            if can_id == 0x03A:
                seq.append(struct.unpack_from("<H", data, 4)[0])
        self.bus0.add_listener(on_frame)
        self.wait(lambda: len(seq) >= 500, 20)
        self.bus0.remove_listener(on_frame)
        gaps = sum((b - a) % 65536 != 1 for a, b in zip(seq, seq[1:]))
        after = [x.read(n)[:buses] for n in names]
        new = sum(sum(a) - sum(b) for a, b in zip(after, before))
        return new == 0 and gaps == 0 and len(seq) >= 500, new + gaps, "%d frames" % len(seq)

    def t_uart(self, n=100):
        if self.uart is None:
            raise Skip("no UART")
        rng, bad = random.Random(5744), 0
        for i in range(n):
            data = bytes(rng.getrandbits(8) for _ in range(1 + i % 64))
            bad += exchange(self.uart, 0x01, data, 0.5 * self.slow) != data
        return bad == 0, bad, "%d packets" % n

    def t_disarm(self):
        if self.strap is None:
            raise Skip("needs somebody to pull the jumper J1-12: --strap")
        x = self.xcp
        x.write("Blink6_Mode", 1)
        self.wait(lambda: min(x.read("ETIMER_Valid")) == 1, 5)
        self.strap(False)
        gone = self.wait(lambda: x.read("HIL_Armed") == 0, 30)
        ms = x.read("HIL_DisarmLatency_us") / 1000.0
        still = self.wait(lambda: max(x.read("ETIMER_Valid")) == 0, 5)
        quiet = x.read("PWM_CommandedDuty_pct") == [0.0] * 6 and x.read("GPIO_CommandedMask") == 0
        self.strap(True)
        back = self.wait(lambda: x.read("HIL_Armed") == 1, 30)
        x.write("Blink6_Mode", 2)
        return gone and still and quiet and back and ms <= 10.0, ms, ""

    # ---- the board's tests ----

    def target(self):
        x = self.xcp
        x.write("HIL_TestSelect", self.select)
        runs = x.read("HIL_RunCount")
        x.write("HIL_Command", 1)
        if not self.wait(lambda: x.read("HIL_RunCount") == runs + 1, 5):
            self.record("HIL-RUN", "The board starts its tests", "fail",
                        note="state " + STATE.get(x.read("HIL_State"), "?"))
            return
        self.wait(lambda: x.read("HIL_State") != 2, 120)
        res, val = x.read("HIL_TestResult"), x.read("HIL_TestValue")
        for i, t in enumerate(TARGET):
            r = RESULT.get(res[i], "?")
            shown = val[i] if r in ("pass", "fail") else None
            self.record(t.id, t.name, r, shown, t.unit if shown is not None else "")

    def run(self, host=True, target=True):
        """host: True, False, or the beginnings of the IDs to run"""
        x = self.xcp
        self.only = host if isinstance(host, tuple) else None
        self.host_test("HIL-XCP-001", "Connect and disconnect", self.t_connect)
        for name, value in self.settings.items():
            x.write(name, value)
        if not self.wait(lambda: x.read("HIL_Armed") == 1, 3):
            self.record("HIL-ARM", "The strap J1-12 to J2-13 arms the board", "fail")
            return
        if host:
            self.host_test("HIL-CAN-001", "CAN0 requests answered",
                           lambda: self.can_echo(self.bus0), "bad")
            self.host_test("HIL-CAN-002", "CAN1 requests answered",
                           lambda: self.can_echo(self.bus1), "bad")
            self.host_test("HIL-CAN-003", "Gateway round trip, 99th percentile",
                           self.t_gateway, "ms")
            self.host_test("HIL-CAN-004", "No bus errors, no lost waveform frame",
                           self.t_bus_errors, "")
            self.host_test("HIL-UART-001", "UART packets echoed", self.t_uart, "bad")
            self.host_test("HIL-XCP-002", "Calibrated duty cycle measured",
                           self.t_calibration, "points off")
            self.host_test("HIL-WAVE-001", "CAN and XCP waveform agree",
                           self.t_daq_and_waves, "different")
            self.host_test("HIL-XCP-005", "DAQ over the bandwidth budget refused",
                           self.t_daq_budget)
            self.host_test("HIL-XCP-004", "RGB master disable", self.t_rgb)
            self.host_test("HIL-WAVE-002", "Waveform frequency", self.t_wave_frequency, "% off")
        if target:
            self.target()
        if host:
            self.host_test("HIL-GPIO-004", "Strap removed: stimuli off", self.t_disarm, "ms")

    def failed(self):
        return [r for r in self.results if r["result"] not in ("pass", "skipped")]


def save(results, where, folder, name):
    os.makedirs(folder, exist_ok=True)
    data = dict(where=where, time=datetime.datetime.now().isoformat(timespec="seconds"),
                results=results)
    base = os.path.join(folder, name)
    with open(base + ".json", "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)
        f.write("\n")
    with open(base + ".md", "w", encoding="utf-8") as f:
        f.write(report.markdown(data))
    print("written: %s.json, %s.md" % (base, base))


def main():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--a2l", required=True)
    ap.add_argument("--can0", default="can0")
    ap.add_argument("--can1", default="can1", help="'none' without a second interface")
    ap.add_argument("--uart", default="/dev/ttyACM0", help="'none' without it")
    ap.add_argument("--select", type=lambda s: int(s, 0), default=0xFFFFFFFF,
                    help="bit n: run test n of the board")
    ap.add_argument("--hours", type=float, default=0.0, help="repeat for this long")
    ap.add_argument("--strap", action="store_true",
                    help="ask for the jumper J1-12 to be pulled and put back")
    ap.add_argument("--reports", default=os.path.join(here, "reports"))
    args = ap.parse_args()

    def ask(closed):
        print(">>> %s the jumper J1-12 to J2-13 now" % ("Put back" if closed else "Pull"),
              flush=True)

    bus0 = CanBus(args.can0)
    bus1 = None if args.can1 == "none" else CanBus(args.can1)
    uart = None if args.uart == "none" else SerialPort(args.uart)
    reg = Regression(bus0, bus1, uart, args.a2l, select=args.select,
                     strap=ask if args.strap else None)
    end = time.time() + args.hours * 3600.0
    reg.run()
    beat, rounds = reg.xcp.read("HIL_RunCount"), 1
    while time.time() < end and not reg.failed():
        reg.results = [r for r in reg.results if r["id"] == "HIL-GPIO-004"]
        reg.run()
        rounds += 1
        beat += 1
        if reg.xcp.read("HIL_RunCount") != beat:
            reg.record("HIL-SYS-001", "No unexpected reset", "fail")
    if args.hours:
        reg.record("HIL-SYS-001", "Endurance, %g h" % args.hours,
                   "fail" if reg.failed() else "pass", rounds, "rounds")
    save(reg.results, "board", args.reports, time.strftime("hil-%Y%m%d-%H%M%S"))
    return 1 if reg.failed() else 0


if __name__ == "__main__":
    sys.exit(main())
