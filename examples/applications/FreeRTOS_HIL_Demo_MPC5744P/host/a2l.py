"""The measurements and characteristics of an A2L file made by xcp-a2l."""
import re
import struct
from collections import namedtuple

Symbol = namedtuple("Symbol", "name address fmt count writable")

TYPES = {"UBYTE": "B", "SBYTE": "b", "UWORD": "H", "SWORD": "h", "ULONG": "I",
         "SLONG": "i", "A_UINT64": "Q", "A_INT64": "q", "FLOAT32_IEEE": "f",
         "FLOAT64_IEEE": "d"}


def load(path):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    out = {}
    for kind, name, body in re.findall(
            r"/begin (MEASUREMENT|CHARACTERISTIC) (\w+) (.*?)/end \1", text, re.S):
        if kind == "MEASUREMENT":
            dtype = re.match(r'"[^"]*" (\w+)', body).group(1)
            addr = int(re.search(r"ECU_ADDRESS (0x[0-9A-Fa-f]+)", body).group(1), 16)
        else:
            m = re.match(r'"[^"]*" \w+ (0x[0-9A-Fa-f]+) RL_(\w+)', body)
            addr, dtype = int(m.group(1), 16), m.group(2)
        dim = re.search(r"MATRIX_DIM (\d+)", body)
        out[name] = Symbol(name, addr, TYPES[dtype],
                           int(dim.group(1)) if dim else 1, kind != "MEASUREMENT")
    return out


def size(sym):
    return sym.count * struct.calcsize(">" + sym.fmt)
