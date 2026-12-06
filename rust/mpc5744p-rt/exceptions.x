/* Core interrupt targets of mpc5744p-rt, included by link.x and link-ram.x.
 *
 * Each vector of VTABLE (asm/vectors.S) branches to IVORn_Target. Without a
 * handler that is the vector itself, an endless loop as in the C examples'
 * Vector.c; with an #[exception] handler it is the trampoline that saves the
 * volatile registers, calls the handler and returns from the interrupt.
 *
 * DefaultHandler is what INTC vectors without a handler run (the C
 * examples' dummy); a program may define its own.
 */

PROVIDE(DefaultHandler = DefaultHandler_);

IVOR0_Target  = DEFINED(CriticalInput)      ? __e200_trampoline_0  : IVOR0_Vector;
IVOR1_Target  = DEFINED(MachineCheck)       ? __e200_trampoline_1  : IVOR1_Vector;
IVOR2_Target  = DEFINED(DataStorage)        ? __e200_trampoline_2  : IVOR2_Vector;
IVOR3_Target  = DEFINED(InstructionStorage) ? __e200_trampoline_3  : IVOR3_Vector;
IVOR5_Target  = DEFINED(Alignment)          ? __e200_trampoline_5  : IVOR5_Vector;
IVOR6_Target  = DEFINED(Program)            ? __e200_trampoline_6  : IVOR6_Vector;
IVOR7_Target  = DEFINED(PerformanceMonitor) ? __e200_trampoline_7  : IVOR7_Vector;
IVOR9_Target  = DEFINED(Debug)              ? __e200_trampoline_9  : IVOR9_Vector;
IVOR10_Target = DEFINED(EfpData)            ? __e200_trampoline_10 : IVOR10_Vector;
IVOR11_Target = DEFINED(EfpRound)           ? __e200_trampoline_11 : IVOR11_Vector;
