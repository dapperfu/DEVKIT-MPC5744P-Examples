#!/usr/bin/env python3
"""Write the DBC file: the messages of firmware/application/comms.c.

  host/make_dbc.py [FreeRTOS_HIL_Demo_MPC5744P.dbc]
"""
import os
import sys

U8, U16, U32, F32 = ("B", 8), ("H", 16), ("I", 32), ("f", 32)
BOARD, HOST = "HIL_Board", "Host"
STATES = {0: "Disarmed", 1: "Armed", 2: "Running", 3: "Passed", 4: "Failed"}
ACKS = {0: "OK", 1: "NotArmed", 2: "Unknown", 3: "Busy"}
COMMANDS = {1: "Start", 2: "Stop", 3: "Clear", 4: "Apply"}


def wave(name):
    return [(name, F32, 1, ""), ("Sequence", U16, 1, ""), ("Time", U16, 1, "ms")]


def pwm(i):
    return [("PWM%d_Frequency" % i, F32, 1, "Hz"), ("PWM%d_Duty" % i, U16, 0.01, "%"),
            ("PWM%d_CommandedDuty" % i, U16, 0.01, "%")]


def data(prefix):
    return [("%s_Byte%d" % (prefix, i), U8, 1, "") for i in range(8)]


# id, name, sender, cycle in ms (0: on demand), signals (name, type, factor,
# unit[, values]), comment. Signals follow each other, little-endian.
MESSAGES = [
    (0x03A, "HIL_Wave_Sine", BOARD, 10, wave("Wave_Sine"), "Sine waveform"),
    (0x03B, "HIL_Wave_Square", BOARD, 10, wave("Wave_Square"), "Square waveform"),
    (0x03C, "HIL_Wave_Sawtooth", BOARD, 10, wave("Wave_Sawtooth"), "Sawtooth waveform"),
    (0x100, "HIL_Heartbeat", BOARD, 100, [("Heartbeat", U8, 1, "")], "Counts up"),
    (0x101, "HIL_Status", BOARD, 100,
     [("State", U8, 1, "", STATES), ("CurrentTest", U8, 1, ""), ("TestsPassed", U8, 1, ""),
      ("TestsFailed", U8, 1, ""), ("FailedMask", U32, 1, "")], "State of the self-test"),
    (0x110, "HIL_GPIO", BOARD, 100,
     [("GPIO_Commanded", U8, 1, ""), ("GPIO_Measured", U8, 1, "")] +
     [("GPIO%d_Edges" % i, U16, 1, "") for i in range(3)], "GPIO loops"),
] + [(0x120 + i, "HIL_PWM%d" % i, BOARD, 100, pwm(i), "PWM loop %d" % i) for i in range(6)] + [
    (0x130, "HIL_ADC0", BOARD, 100,
     [("ADC0_Raw%d" % i, U16, 1, "") for i in range(3)] + [("GroundVoltage", U16, 1, "mV")],
     "ADC_0: AN11 to AN13 and the ground sense"),
    (0x131, "HIL_ADC1", BOARD, 100,
     [("ADC1_Raw%d" % i, U16, 1, "") for i in range(3)] + [("PotVoltage", U16, 1, "mV")],
     "ADC_1: AN11 to AN13 and the potentiometer"),
    (0x132, "HIL_Potentiometer", BOARD, 100,
     [("Pot_Voltage", F32, 1, "V"), ("Pot_Filtered", F32, 1, "V")], "Potentiometer"),
    (0x140, "HIL_UART", BOARD, 100,
     [("UART_Packets", U16, 1, ""), ("UART_CrcErrors", U16, 1, ""),
      ("UART_Latency", U16, 1, "us"), ("UART_Timeouts", U16, 1, "")], "UART statistics"),
    (0x150, "HIL_RTOS", BOARD, 1000,
     [("CPU_Load", U16, 0.01, "%"), ("StackFree", U16, 1, "%"), ("Overruns", U16, 1, ""),
      ("TickInterrupts", U16, 1, "Hz")], "FreeRTOS statistics"),
    (0x160, "HIL_Errors", BOARD, 1000,
     [(n, U8, 1, "") for n in ("CAN0_Dropped", "CAN1_Dropped", "CAN0_BusOff", "CAN1_BusOff",
                               "PWM_Faults", "ETIMER_Overruns", "UART_CRC", "SENT_CRC")],
     "Error counters"),
    (0x200, "HIL_TestRequest", HOST, 0, data("Request"), "Answered on the same bus"),
    (0x201, "HIL_TestResponse", BOARD, 0, data("Response"), "The request, inverted"),
    (0x210, "HIL_GatewayRequest", HOST, 0, data("GatewayIn"), "Repeated on the other bus"),
    (0x211, "HIL_GatewayResponse", BOARD, 0, data("GatewayOut"), "The request from the other bus"),
    (0x300, "HIL_Command", HOST, 0,
     [("Command", U8, 1, "", COMMANDS), ("CommandSequence", U8, 1, ""), ("Reserved", U16, 1, ""),
      ("TestSelect", U32, 1, "")], "Command; TestSelect: bit n runs test n"),
    (0x301, "HIL_CommandAck", BOARD, 0,
     [("AckCommand", U8, 1, "", COMMANDS), ("AckSequence", U8, 1, ""), ("Ack", U8, 1, "", ACKS),
      ("AckState", U8, 1, "", STATES),
      ("AckReserved", U32, 1, "")], "Answer to HIL_Command"),
    (0x7E0, "XCP_CRO", HOST, 0, data("CRO"), "XCP command"),
    (0x7E1, "XCP_DTO", BOARD, 0, data("DTO"), "XCP response and DAQ"),
]


def dlc(signals):
    return sum(s[1][1] for s in signals) // 8


def text():
    out = ['VERSION ""', "", "NS_ :", "", "BS_:", "", "BU_: %s %s" % (BOARD, HOST), ""]
    comments, attrs, values, types = [], [], [], []
    for can_id, name, sender, cycle, signals, comment in MESSAGES:
        out.append("BO_ %d %s: %d %s" % (can_id, name, dlc(signals), sender))
        receiver = HOST if sender == BOARD else BOARD
        bit = 0
        for s in signals:
            sig, (code, bits), factor, unit = s[:4]
            top = (2 ** bits - 1) * factor if code != "f" else 0
            out.append(' SG_ %s : %d|%d@1%s (%g,0) [0|%s] "%s" %s' % (
                sig, bit, bits, "-" if code == "f" else "+", factor, "%.10g" % top, unit, receiver))
            bit += bits
            if code == "f":
                types.append("SIG_VALTYPE_ %d %s : 1;" % (can_id, sig))
            if len(s) > 4:
                values.append("VAL_ %d %s %s ;" % (
                    can_id, sig, " ".join('%d "%s"' % v for v in s[4].items())))
        out.append("")
        comments.append('CM_ BO_ %d "%s";' % (can_id, comment))
        if cycle:
            attrs.append('BA_ "GenMsgCycleTime" BO_ %d %d;' % (can_id, cycle))
    return "\n".join(out + comments + [
        'BA_DEF_ BO_ "GenMsgCycleTime" INT 0 65535;', 'BA_DEF_DEF_ "GenMsgCycleTime" 0;'] +
        attrs + values + types) + "\n"


def decode(can_id, payload):
    """{signal: value} of a frame, None for an unknown one"""
    import struct
    for mid, _name, _sender, _cycle, signals, _comment in MESSAGES:
        if mid == can_id and len(payload) == dlc(signals):
            v = struct.unpack("<" + "".join(s[1][0] for s in signals), payload)
            return {s[0]: x * s[2] for s, x in zip(signals, v)}
    return None


if __name__ == "__main__":
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, os.path.basename(root) + ".dbc")
    with open(path, "w", encoding="ascii", newline="\n") as f:
        f.write(text())
    print("written:", path)
