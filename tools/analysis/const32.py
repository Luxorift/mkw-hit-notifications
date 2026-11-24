#!/usr/bin/env python3
"""Find code that builds a 32-bit constant with MOVZ lo16 + MOVK hi16 (within 8 instructions, same register).

    py -3.12 tools/analysis/const32.py 0x89fac60e [...]
"""
import json
import sys
from pathlib import Path

import numpy as np

WORK = Path(__file__).resolve().parents[2] / "work"


def main():
    meta = json.loads((WORK / "main.json").read_text())
    w = np.fromfile(WORK / "main.img", dtype=np.uint32, count=meta["text"][1] // 4)
    for v in (int(a, 16) for a in sys.argv[1:]):
        lo, hi = v & 0xFFFF, v >> 16
        # MOVZ (32/64-bit), hw=0: sf x 10 100101 00 imm16 rd
        movz = np.nonzero(((w & 0x7FFFFFE0) == (0x52800000 | (lo << 5))))[0]
        hits = []
        for i in movz:
            rd = int(w[i]) & 31
            for k in range(1, 9):
                if i + k >= len(w):
                    break
                n = int(w[i + k])
                if (n & 0x7FFFFFFF) == (0x72A00000 | (hi << 5) | rd):
                    hits.append(int(i) * 4)
                    break
        print(f"0x{v:08x}: {[hex(h) for h in hits]}")


if __name__ == "__main__":
    main()
