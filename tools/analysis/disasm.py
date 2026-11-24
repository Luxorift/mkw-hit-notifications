#!/usr/bin/env python3
"""Disassemble the cached main image with capstone, annotating ADRP pairs (strings) and branch targets.

    py -3.12 tools/analysis/disasm.py ADDR [COUNT] [--back N]    ADDR hex image offset; --back starts N insns earlier
"""
import json
import struct
import sys
from pathlib import Path

import capstone

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "work"


def cstr(raw, a):
    if not (0 <= a < len(raw)):
        return None
    end = raw.find(b"\0", a, a + 120)
    if end <= a:
        return None
    s = raw[a:end]
    if all(32 <= c < 127 for c in s) and len(s) >= 3:
        return s.decode()
    return None


def main():
    args = [v for v in sys.argv[1:] if not v.startswith("--")]
    back = 0
    if "--back" in sys.argv:
        back = int(sys.argv[sys.argv.index("--back") + 1])
        args = [v for v in args if v != str(back)]
    addr = int(args[0], 16) - back * 4
    count = int(args[1]) if len(args) > 1 else 80
    raw = (WORK / "main.img").read_bytes()
    md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
    md.detail = True
    regs = {}
    for ins in md.disasm(raw[addr:addr + count * 4], addr):
        note = ""
        ops = ins.operands
        if ins.mnemonic == "adrp":
            regs[ops[0].reg] = ops[1].imm
        elif ins.mnemonic in ("add",) and len(ops) == 3 and ops[1].reg in regs and ops[2].type == capstone.arm64.ARM64_OP_IMM:
            t = regs[ops[1].reg] + ops[2].imm
            s = cstr(raw, t)
            note = f"; =0x{t:x}" + (f' "{s}"' if s else "")
        elif ins.mnemonic.startswith(("ldr", "str")) and len(ops) >= 2 and ops[-1].type == capstone.arm64.ARM64_OP_MEM and ops[-1].mem.base in regs:
            t = regs[ops[-1].mem.base] + ops[-1].mem.disp
            v = struct.unpack_from("<Q", raw, t)[0] if t + 8 <= len(raw) else 0
            note = f"; [0x{t:x}] = 0x{v:x}"
        if ins.mnemonic in ("bl", "b") and ops and ops[0].type == capstone.arm64.ARM64_OP_IMM:
            note = f"; -> 0x{ops[0].imm:x}"
        print(f"{ins.address:8x}: {ins.mnemonic:8} {ins.op_str:40} {note}")
        if ins.mnemonic != "adrp" and ops and ops[0].type == capstone.arm64.ARM64_OP_REG                 and not ins.mnemonic.startswith(("st", "cmp", "cbz", "cbnz", "tbz", "tbnz", "tst", "ccmp")):
            if ins.mnemonic == "add" and note.startswith("; =0x"):
                regs[ops[0].reg] = int(note[5:].split()[0], 16)
            else:
                regs.pop(ops[0].reg, None)
        if ins.mnemonic == "ret":
            regs.clear()


if __name__ == "__main__":
    main()
