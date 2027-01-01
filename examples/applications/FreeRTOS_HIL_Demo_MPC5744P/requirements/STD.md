# Test description

`HIL_TestResult[n]` holds the result of test *n* (0 not run, 1 pass, 2 fail, 3 skipped) and `HIL_TestValue[n]` the value below. The thresholds are calibration parameters, with these defaults. They are engineering estimates: no board has confirmed them yet.

## Tests of the board

| n | ID | Test | Passes when | Value |
| --- | --- | --- | --- | --- |
| 0 | HIL-GPIO-001 | GPIO outputs against inputs, all patterns | no mismatch | mismatches |
| 1 | HIL-GPIO-002 | Edges counted by interrupt | exactly those made | edges off |
| 2 | HIL-GPIO-003 | Blink periods | within 1 % | largest error, % |
| 3 | HIL-PWM-001 | Frequency, default carriers | within 0.5 % | largest error, % |
| 4 | HIL-PWM-002 | Duty cycle, default values | within 0.5 points | largest error, points |
| 5 | HIL-PWM-003 | Carrier 100 Hz to 20 kHz | as 3 and 4 | largest frequency error, % |
| 6 | HIL-PWM-004 | Duty cycle 5 % to 95 % | as 4 | largest error, points |
| 7 | HIL-PWM-005 | Three faults: shutdown, latch, recovery | off within `FAULT_ResponseLimit_us` | slowest, µs |
| 8 | HIL-ETM-001 | Captures at speed | no overrun | overruns |
| 9 | HIL-ETM-002 | Edge count in hardware | within 2 of the time times the frequency: the gate opens and closes between edges | edges off |
| 10 | HIL-ETM-003 | Outputs stopped | reported within `ETIMER_Timeout_ms` | ms |
| 11 | HIL-ADC-004 | 0 % and 100 % duty | within 75 mV | largest error, V |
| 12 | HIL-ADC-001 | 5 % to 95 % in steps of 5 | within 75 mV | largest error, V |
| 13 | HIL-ADC-002 | ADC_0 against ADC_1, same steps | within 25 mV | largest difference, V |
| 14 | HIL-ADC-005 | Step response | time constant within 20 % | farthest from nominal, ms |
| 15 | HIL-ADC-006 | 5 Hz sine behind the filter | power within 10 %, lag within about 5° | tangent of the lag |
| 16 | HIL-ADC-007 | End-of-chain interrupts | one per ms and converter | four channels, µs |
| 17 | HIL-CTU-001 | Hardware trigger | one conversion per trigger | triggers less conversions |
| 18 | HIL-UART-003 | Loopback, five patterns | no bad packet | bad packets |
| 19 | HIL-UART-002 | 9600 to 230400 baud, three parities | no bad packet | bad packets |
| 20 | HIL-UART-004 | Receive ring overflow and timeout | exactly the surplus is lost | bytes lost |
| 21 | HIL-SENT-001 | SENT frames | data and CRC right | frames |
| 22 | HIL-SENT-002 | SENT frames with a wrong CRC | every one found | errors |
| 23 | HIL-PIT-001 | PIT interrupts for 300 ms | count right, jitter at most 50 µs | half the spread, µs |
| 24 | HIL-RTOS-001 | Deadlines since the run started, and for another second | none missed | missed |
| 25 | HIL-RTOS-002 | Stack high-water marks | 20 % left everywhere | least, % |

## Tests of the host

`host/hil_runner.py` judges these itself, so the board does not only vouch for itself.

| ID | Test | Passes when |
| --- | --- | --- |
| HIL-XCP-001 | Connect, disconnect, connect | answered |
| HIL-CAN-001, HIL-CAN-002 | 500 requests on each bus | every answer is the request inverted |
| HIL-CAN-003 | 300 frames through the gateway | none lost, 99th percentile below 5 ms |
| HIL-CAN-004 | Waveform frames | none lost, no bus error |
| HIL-UART-001 | 100 packets echoed | all right |
| HIL-XCP-002 | Duty cycle written | measured by the eTimer |
| HIL-XCP-003 | 1 ms DAQ, 2000 samples | none missing |
| HIL-XCP-004 | `LED_RGB_Enable` cleared | LEDs off, captures go on |
| HIL-XCP-005 | 24 variables every 1 ms | refused |
| HIL-WAVE-001 | CAN against DAQ at the same millisecond | bit for bit equal |
| HIL-WAVE-002 | Frequency of the sine | within 0.5 % |
| HIL-GPIO-004 | Strap removed | stimuli off within 10 ms, by the board's clock |
| HIL-SYS-001, HIL-SYS-002 | All of it for 1 h, 24 h | no failure, no reset |

HIL-ADC-003 of the specification, the sweep of the potentiometer, needs a hand: turn RV1 and watch `HIL_Potentiometer` with `host/can_monitor.py`.
