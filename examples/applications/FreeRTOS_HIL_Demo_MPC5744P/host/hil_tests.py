"""The tests the board runs itself, in the order of application/hil_manager.h."""
from collections import namedtuple

Test = namedtuple("Test", "id name unit")

TARGET = [
    Test("HIL-GPIO-001", "GPIO output and input agree", "mismatches"),
    Test("HIL-GPIO-002", "GPIO interrupts count every edge", "edges off"),
    Test("HIL-GPIO-003", "GPIO blink periods", "% off"),
    Test("HIL-PWM-001", "PWM frequency", "% off"),
    Test("HIL-PWM-002", "PWM duty cycle", "points off"),
    Test("HIL-PWM-003", "PWM frequency sweep, 100 Hz to 20 kHz", "% off"),
    Test("HIL-PWM-004", "PWM duty sweep, 5 % to 95 %", "points off"),
    Test("HIL-PWM-005", "PWM fault shutdown, latch and recovery", "us"),
    Test("HIL-ETM-001", "Period capture without overruns", "overruns"),
    Test("HIL-ETM-002", "Hardware edge counting", "edges off"),
    Test("HIL-ETM-003", "Missing pulses found in time", "ms"),
    Test("HIL-ADC-004", "ADC at ground and at full scale", "V off"),
    Test("HIL-ADC-001", "PWM-derived voltages, 5 % steps", "V off"),
    Test("HIL-ADC-002", "ADC0 against ADC1", "V apart"),
    Test("HIL-ADC-005", "RC step response", "ms"),
    Test("HIL-ADC-006", "Sine behind the RC filter: gain and lag", "tan(lag)"),
    Test("HIL-ADC-007", "ADC interrupts and conversion time", "us"),
    Test("HIL-CTU-001", "One conversion per hardware trigger", "difference"),
    Test("HIL-UART-003", "UART loopback, five patterns", "bad packets"),
    Test("HIL-UART-002", "UART loopback, baud rates and parity", "bad packets"),
    Test("HIL-UART-004", "UART receive timeout and overflow", "bytes lost"),
    Test("HIL-SENT-001", "SENT frames received", "frames"),
    Test("HIL-SENT-002", "SENT CRC errors found", "errors"),
    Test("HIL-PIT-001", "PIT period and jitter", "us"),
    Test("HIL-RTOS-001", "Task deadlines", "overruns"),
    Test("HIL-RTOS-002", "Stack left", "%"),
]
RESULT = {0: "not run", 1: "pass", 2: "fail", 3: "skipped"}
