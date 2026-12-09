# Timing

The kernel tick is a logical millisecond. The hardware time is STM_0.

Tick T is due at `epoch + T * 40000`, where the epoch is the STM count captured in `xPortStartScheduler`. The compare is not "now plus a period". That form would accumulate drift.

A compare more than 2^31 counts ahead (about 53.7 s at 40 MHz) is split. The intermediate interrupt does not invent a deadline. It samples the counter so the software high word can follow the 32-bit wrap (about 107.4 s at 40 MHz) and then arms the real deadline. Normal application deadlines are at most 1 s, so the split path is for a long delay and for the wrap test.

The STM interrupt moves the kernel tick to the hardware tick in one step and unblocks every task whose wake time has been reached. A running lower-priority task is preempted by vector 36 (HBC-T015). This port does not nest interrupts. A CAN or ADC interrupt delays the compare interrupt by the length of that handler. Those handlers clear flags and store timestamps. They do not write mailboxes and they do not run a conversion loop.

The idle task confirms sleep and executes `wait`. It does not step ticks. If the compare fires while the scheduler is suspended inside that wait, the gap is stored and applied when the scheduler resumes, and the compare is armed again for the new deadline.

The LED phase uses the STM counts that actually elapsed, not the 2 ms the task asked to sleep. A late wake does not stretch the breath. Changing the frequency does not clear the phase.

## What is measured

`hbc_diag` keeps, per message, the gaps between release decisions, mailbox submits, and transmit-complete interrupts. Each series has a minimum, a maximum, a mean, and the centered second moment `sumsq - mean * sum` (Welford's m2, updated as two running sums so the interrupt does not divide). A ring of 128 gaps supplies a window 99th percentile. A ring of 128 cannot support a 99.9th percentile. The long-run extreme is the maximum.

Those stamps are the scheduler measurement. `candump` timestamps are the bus measurement. The 10 us release target is an engineering target. It is not a measured result until a board log exists. CPU use is time spent in `wait` divided by STM time since `diag_init`, stored in `hbc_diag.idle_q16` (1.0 is 65536).

The heartbeat task records an overrun when a deadline is late by one or more whole periods, and a busy count when a mailbox refuses a frame. Bus-off events and refused submits are separate counts.
