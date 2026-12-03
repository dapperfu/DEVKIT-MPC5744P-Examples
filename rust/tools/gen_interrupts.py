#!/usr/bin/env python3
"""Generate the MPC5744P INTC interrupt enum, vector table and device.x.

Input is NXP's ``intc_SW_mode_isr_vectors_MPC5744P.c`` (the INTC software
vector table of the C examples, after MPC5744P RM Table 7-20). Each line's
comment ``Vector # N <source> <module>`` becomes one ``Interrupt`` variant,
named ``<PAC peripheral>_<source>`` so that it reads like the PAC:
``PIT_0_CH0``, ``FCCU_ALRM``, ``ETIMER_0_TC0IR``, ``CAN_2_BUF_00_03``.
Reserved and "Not used" vectors get no name and point at ``DefaultHandler``,
as the C table points them at ``dummy``.

Outputs:
  interrupts.rs  ``Interrupt`` (discriminant = vector = INTC PSR index) and,
                 with the PAC's ``rt`` feature, ``__INTERRUPTS`` in section
                 ``.intc_vector_table``, the table INTC_IACKR0 points at
  device.x       ``PROVIDE(<name> = DefaultHandler);`` for every named vector

Usage: gen_interrupts.py VECTORS.c -o SRC_DIR/interrupts.rs -x device.x
"""

import argparse
import re

LINE = re.compile(r"\(uint32_t\)\s*&\s*\w+\s*,\s*/\*\s*Vector\s*#\s*(\d+)\s+(.*?)\s*\*/")

# (regex on "<source> <module>", name template). The first match wins.
RULES = [
    (r"^Reserved", None),
    (r"^Not used", None),
    (r"^Software settable flag (\d+) INTC \(Software\)$", "INTC_SSCIR{0}"),
    (r"^Platform software watchdog timeout", "SWT_0"),
    (r"^Platform periodic timer 0_(\d) \(STM\) STM$", "STM_0_CIR{0}"),
    (r"^eDMA Combined Error eDMA$", "DMA_ERR"),
    (r"^eDMA Channel (\d+) eDMA$", "DMA_CH{0}"),
    (r"^Flash controller Prog/Erase/Suspend", "C55FMC"),
    (r"^Timer IRQ Ethernet 0 ENET_0$", "ENET_0_TIMER"),
    (r"^TX IRQ Ethernet 0 ENET_0$", "ENET_0_TX"),
    (r"^RX IRQ Ethernet 0 ENET_0$", "ENET_0_RX"),
    (r"^Error/Generic IRQ1 Ethernet 0 ENET_0$", "ENET_0_ERR"),
    (r"^Periodic Interrupt Timer \(PIT_0\) channel (\d) PIT_0$", "PIT_0_CH{0}"),
    (r"^XOSC counter expired", "XOSC"),
    (r"^SIUL2 External Interrupt_(\d) SIUL2$", "SIUL2_EIRQ{0}"),
    (r"^Safe Mode Interrupt MC_ME$", "MC_ME_SAFE"),
    (r"^Mode Transition Interrupt MC_ME$", "MC_ME_MTC"),
    (r"^Invalid Mode Interrupt MC_ME$", "MC_ME_IMODE"),
    (r"^Invalid Mode Config MC_ME$", "MC_ME_ICONF"),
    (r"^Functional and destructive reset alternate event interrupt MC_RGM$", "MC_RGM"),
    (r"^DSPI_SR\[TFUF\] \| DSPI_SR\[RFOF\] DSPI(\d)$", "SPI_{0}_TFUF_RFOF"),
    (r"^DSPI_SR\[(EOQF|TFFF|TCF|RFDF)\] DSPI(\d)$", "SPI_{1}_{0}"),
    (r"^LINFlex_(RXI|TXI|ERR) LINFlex_(\d)$", "LINFLEXD_{1}_{0}"),
    (r"^LRNEIF \| DRNEIF FlexRay_0$", "FR_0_LRNE_DRNE"),
    (r"^LRCEIF \| DRCEIF FlexRay_0$", "FR_0_LRCE_DRCE"),
    (r"^(FNEA|FNEB|WUP|PR|CH|TB|RB|M)IF FlexRay_0$", "FR_0_{0}I"),
    (r"^Power Monitor Unit PMU$", "PMC_PMU"),
    (r"^Power management Unit \(temp sensor\) PMU$", "PMC_TEMP"),
    (r"^Alarm Interrupt \(ALRM\) FCCU$", "FCCU_ALRM"),
    (r"^Configuration Time-out \(CFG_TO\) FCCU$", "FCCU_CFG_TO"),
    (r"^ADC_(EOC|ER|WD) ADC_(\d)$", "ADC_{1}_{0}"),
    (r"^FLEXCAN_ESR\[ERR_INT\] FlexCAN_(\d)$", "CAN_{0}_ERR"),
    (r"^FLEXCAN_ESR_BOFF \| FLEXCAN_Transmit_Warning \| FLEXCAN_Receive_Warning FlexCAN_(\d)$", "CAN_{0}_BOFF_TWRN_RWRN"),
    (r"^FLEXCAN_BUF_(\d\d)_(\d\d) FlexCAN_(\d)$", "CAN_{2}_BUF_{0}_{1}"),
    (r"^Valid Fast Message Received on Channel (\d) SENT_(\d)$", "SRX_{1}_FAST{0}"),
    (r"^Valid Slow Message Received on Channel (\d) SENT_(\d)$", "SRX_{1}_SLOW{0}"),
    (r"^Receive Error Interrupt Channel (\d) SENT_(\d)$", "SRX_{1}_RXERR{0}"),
    (r"^Read interrupt channel (\d) SIPI$", "SIPI_0_RD{0}"),
    (r"^Error (\d) SIPI$", "SIPI_0_ERR{0}"),
    (r"^Trigger command SIPI$", "SIPI_0_TRIG"),
    (r"^Tx interrupt LFAST0$", "LFAST_0_TX"),
    (r"^Tx exception LFAST0$", "LFAST_0_TXEXC"),
    (r"^Rx interrupt LFAST0$", "LFAST_0_RX"),
    (r"^Rx exception LFAST0$", "LFAST_0_RXEXC"),
    (r"^Rx ICLC LFAST0$", "LFAST_0_RXICLC"),
    (r"^(TC\dIR|WTIF|RCF) eTimer_(\d)$", "ETIMER_{1}_{0}"),
    (r"^(RF\d|COF\d|CAF\d|FFLAG|REF) FlexPWM_(\d)$", "FLEXPWM_{1}_{0}"),
    (r"^(MRS|T\d|FIFO\d|ADC|ERR)_I CTU_(\d)$", "CTU_{1}_{0}"),
    (r"^sgen_error SGEN$", "SGEN_0_ERR"),
]


def name_of(text):
    for pattern, template in RULES:
        m = re.match(pattern, text)
        if m:
            return template.format(*m.groups()) if template else None
    raise SystemExit(f"no naming rule for vector description {text!r}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("vectors")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("-x", "--device-x", required=True)
    args = ap.parse_args()
    entries = []
    with open(args.vectors, encoding="latin-1") as f:
        for line in f:
            m = LINE.search(line)
            if m:
                entries.append((int(m.group(1)), " ".join(m.group(2).split())))
    if [n for n, _ in entries] != list(range(len(entries))):
        raise SystemExit("vector numbers are not contiguous from 0")
    named = [(n, name_of(d), d) for n, d in entries]
    names = [x for _, x, _ in named if x]
    if len(names) != len(set(names)):
        raise SystemExit("duplicate interrupt names")
    total = len(entries)

    rs = []
    w = rs.append
    w("// Generated by rust/tools/gen_interrupts.py from NXP's")
    w("// intc_SW_mode_isr_vectors_MPC5744P.c (MPC5744P RM Table 7-20). Do not edit.")
    w("")
    w(f"/// Number of INTC vectors, and entries in the software vector table.")
    w(f"pub const NUM_VECTORS: usize = {total};")
    w("")
    w("/// INTC interrupt sources.")
    w("///")
    w("/// The discriminant is the INTC vector number, which is also the index of")
    w("/// the source's priority select register `INTC_0.PSR[n]`.")
    w("#[derive(Copy, Clone, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]")
    w("#[repr(u16)]")
    w("#[allow(non_camel_case_types)]")
    w("pub enum Interrupt {")
    for n, x, d in named:
        if x:
            w(f"    #[doc = \"{n} - {d}\"]")
            w(f"    {x} = {n},")
    w("}")
    w("")
    w("impl Interrupt {")
    w("    /// The INTC vector number of this source.")
    w("    #[inline(always)]")
    w("    pub const fn number(self) -> u16 {")
    w("        self as u16")
    w("    }")
    w("")
    w("    /// The source with INTC vector number `n`, if `n` is not reserved.")
    w("    pub const fn from_number(n: u16) -> Option<Self> {")
    w("        Some(match n {")
    for n, x, _ in named:
        if x:
            w(f"            {n} => Interrupt::{x},")
    w("            _ => return None,")
    w("        })")
    w("    }")
    w("}")
    w("")
    w("#[cfg(feature = \"rt\")]")
    w("pub use self::vectors::{Vector, __INTERRUPTS};")
    w("")
    w("#[cfg(feature = \"rt\")]")
    w("mod vectors {")
    w("    unsafe extern \"C\" {")
    for name in names:
        w(f"        fn {name}();")
    w("        fn DefaultHandler();")
    w("    }")
    w("")
    w("    /// An entry of the INTC software vector table: the address that")
    w("    /// `INTC_IACKR0` returns for the vector, which the external input")
    w("    /// handler loads and calls.")
    w("    #[doc(hidden)]")
    w("    pub union Vector {")
    w("        _handler: unsafe extern \"C\" fn(),")
    w("        _reserved: u32,")
    w("    }")
    w("")
    w("    /// The INTC software vector table (NXP's `IntcIsrVectorTable`).")
    w("    #[doc(hidden)]")
    w("    #[unsafe(link_section = \".intc_vector_table\")]")
    w("    #[unsafe(no_mangle)]")
    w("    #[used]")
    w(f"    pub static __INTERRUPTS: [Vector; {total}] = [")
    for n, x, d in named:
        w(f"        Vector {{ _handler: {x or 'DefaultHandler'} }}, // {n}{'' if x else ' ' + d}")
    w("    ];")
    w("}")
    with open(args.output, "w") as f:
        f.write("\n".join(rs) + "\n")

    with open(args.device_x, "w") as f:
        f.write("/* Default handlers of the MPC5744P INTC vectors. Generated by\n")
        f.write("   rust/tools/gen_interrupts.py; do not edit. An application overrides one\n")
        f.write("   by defining the symbol, for example with #[interrupt] fn PIT_0_CH0(). */\n")
        for name in names:
            f.write(f"PROVIDE({name} = DefaultHandler);\n")
    print(f"{total} vectors, {len(names)} named")


if __name__ == "__main__":
    main()
