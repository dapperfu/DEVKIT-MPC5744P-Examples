"""Compile the register-free modules for the host and run core_test.c."""
import os
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.join(os.path.dirname(os.path.dirname(HERE)), "firmware")
SOURCES = ["drivers/flexpwm/pwm_math.c", "drivers/etimer/capture_math.c",
           "drivers/sent/sent_frame.c", "application/waveform.c", "application/packet.c",
           "application/models.c", "xcp/daq_budget.c"]


class Core(unittest.TestCase):
    def test_core(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "core_test")
            subprocess.check_call(
                [os.environ.get("HOSTCC", "cc"), "-std=c99", "-O1", "-Wall", "-Wextra", "-o", exe,
                 os.path.join(HERE, "core_test.c")] + [os.path.join(FW, s) for s in SOURCES] +
                ["-I" + d for d in {os.path.dirname(os.path.join(FW, s)) for s in SOURCES}] +
                ["-lm"])
            r = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout)


if __name__ == "__main__":
    unittest.main()
