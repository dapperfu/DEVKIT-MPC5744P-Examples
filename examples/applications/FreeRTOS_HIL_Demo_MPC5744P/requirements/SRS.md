# Software requirements

The MPC5744P on a DEVKIT-MPC5744P Rev. E/E1 tests its own peripherals: it makes stimuli, reads them back through jumpers, judges them, and shows everything on CAN and XCP. Tests and criteria: [STD.md](STD.md). Design: [SDD.md](SDD.md). Which test covers what: [traceability.csv](traceability.csv).

SPI, I²C and DMA are outside the scope.

| ID | The software shall |
| --- | --- |
| HIL-SRS-001 | generate PWM on the A and B outputs of FlexPWM_0 submodules 0 to 2, each submodule with its own carrier from 100 Hz to 20 kHz and each output with its own duty cycle |
| HIL-SRS-002 | set duty cycle, phase, polarity and dead time of each output or pair from calibration parameters |
| HIL-SRS-003 | measure frequency, duty cycle, high time and low time of the six signals with eTimer_0 captures, and count capture overruns and missing pulses |
| HIL-SRS-004 | count the edges of a PWM signal in eTimer hardware over a known time |
| HIL-SRS-005 | shut the PWM outputs down in hardware on each of three fault inputs, latch the fault, and recover only when told to |
| HIL-SRS-006 | convert the three filtered PWM signals with ADC_0 and ADC_1, never both on a shared channel at the same time, and the ground sense and the potentiometer with them |
| HIL-SRS-007 | convert once per FlexPWM trigger through CTU_0, without software in between |
| HIL-SRS-008 | generate a sine, a square and a sawtooth wave at 1 kHz from 64-bit phase accumulators, each with its own parameters, and modulate the PWM duty cycle with them on request |
| HIL-SRS-009 | write every CAN payload byte by byte, little-endian |
| HIL-SRS-010 | toggle three GPIO outputs independently and read them back |
| HIL-SRS-011 | count both edges of the three GPIO inputs by SIUL2 interrupt and measure the latency |
| HIL-SRS-012 | run FlexCAN_0 and FlexCAN_1 at the same time in normal mode, at 125, 250 or 500 kbit/s |
| HIL-SRS-013 | send the messages of the DBC file at their periods, answer test, gateway and command requests, and never block a task on a full transmitter |
| HIL-SRS-014 | exchange CRC-16 protected packets on LINFlexD_0 (OpenSDA) and LINFlexD_1 (jumper) |
| HIL-SRS-015 | synthesize SENT frames on three GPIO outputs and receive them with the SRX modules, intentional CRC errors included |
| HIL-SRS-016 | offer all measurements and calibration parameters over XCP on FlexCAN_0, with ten DAQ event channels from 1 ms to 1 s |
| HIL-SRS-017 | refuse to start DAQ lists that exceed the calibrated share of the bus |
| HIL-SRS-018 | keep time with STM_0 and PIT_0, and count every missed deadline of a periodic task |
| HIL-SRS-019 | drive the stimuli only while the strap on PA8 is grounded and `HIL_Enable` is set, and remove them within 10 ms when that ends or an unexpected PWM fault occurs |
| HIL-SRS-020 | run control models at 1 ms, 10 ms and 100 ms as a workload |
| HIL-SRS-021 | run the selected self-tests in order, keep a result and a value for each, and carry on after a failed one |
| HIL-SRS-022 | show test failure, test success and communication on the RGB LED, each source selectable, with one master switch |
| HIL-SRS-023 | run the core at 160 MHz, check that at start-up, and allocate every FreeRTOS object statically |
| HIL-SRS-024 | run FreeRTOS without a periodic tick while no task is due, without losing time |
