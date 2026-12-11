#!/usr/bin/env python3
"""Find in another build of main the code and vtable slots the plugin relies on (tools/analysis/sigs.py lists them).

Each code window of the reference build (work/180) is searched in the new build (work/main.img) with the PC-relative
fields masked (branches, ADRP/ADR, literal loads, and the low-page immediate of the ADD/LDR that follows an ADRP), so
a hit also proves that every struct offset and constant in the window is unchanged. Vtable slots are found by the
pointer to the moved function.

    py -3.12 tools/analysis/port.py [REF_DIR]
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/analysis"))
REF = Path(sys.argv[1]) if __name__ == "__main__" and len(sys.argv) > 1 else ROOT / "work/180"

ref = np.frombuffer((REF / "main.img").read_bytes(), dtype="<u4")
new_bytes = (ROOT / "work/main.img").read_bytes()
new = np.frombuffer(new_bytes, dtype="<u4")
meta = json.loads((ROOT / "work/main.json").read_text())
text_end = meta["text"][1] // 4


def mask_of(w, prev_adrp_rd):
    if (w & 0x7C000000) == 0x14000000:          # B, BL
        return 0xFC000000
    if (w & 0xFF000010) == 0x54000000:          # B.cond
        return 0xFF00001F
    if (w & 0x7E000000) == 0x34000000:          # CBZ, CBNZ
        return 0xFF00001F
    if (w & 0x7E000000) == 0x36000000:          # TBZ, TBNZ
        return 0xFFF8001F
    if (w & 0x1F000000) == 0x10000000:          # ADR, ADRP
        return 0x9F00001F
    if (w & 0x3B000000) == 0x18000000:          # LDR literal
        return 0xFF00001F
    rn = (w >> 5) & 31
    if prev_adrp_rd is not None and rn in prev_adrp_rd:
        if (w & 0x7F800000) == 0x11000000 or (w & 0x3B000000) == 0x39000000:   # ADD imm, LDR/STR unsigned imm
            return 0xFFC003FF
    return 0xFFFFFFFF


def pattern(off, n):
    words = ref[off // 4: off // 4 + n].astype(np.uint64)
    masks = []
    adrp = set()
    for w in words:
        w = int(w)
        masks.append(mask_of(w, adrp))
        if (w & 0x9F000000) == 0x90000000:
            adrp.add(w & 31)
    return [int(w) for w in words], masks


def find(off, n):
    words, masks = pattern(off, n)
    cand = np.nonzero((new[:text_end] & masks[0]) == (words[0] & masks[0]))[0]
    for i in range(1, n):
        if len(cand) == 0:
            break
        idx = cand + i
        idx = idx[idx < text_end]
        cand = cand[: len(idx)]
        cand = cand[(new[idx] & masks[i]) == (words[i] & masks[i])]
    return [int(c) * 4 for c in cand]


def main():
    from sigs import CODE, SLOTS  # noqa: E402
    moved = {}
    ok = True
    for off, n, why in CODE:
        hits = find(off, n)
        if len(hits) == 1:
            moved[off] = hits[0]
            print("ok   0x%-8x -> 0x%-8x %+d  %s" % (off, hits[0], hits[0] - off, why))
        else:
            ok = False
            print("FAIL 0x%-8x %d hits %s  %s" % (off, len(hits), [hex(h) for h in hits[:4]], why))
    print()
    base = meta.get("base", 0)
    data = np.frombuffer(new_bytes[meta["data"][0]: meta["data"][0] + meta["data"][1]], dtype="<u8")
    for slot, target, why in SLOTS:
        nt = next((moved[o] - (o - target) for o in moved if 0 <= o - target < 0x400), None)
        if nt is None:
            print("FAIL slot 0x%x: target 0x%x not mapped  %s" % (slot, target, why)); ok = False; continue
        at = np.nonzero(data == nt + base)[0]
        print("%s slot 0x%-8x -> %s target 0x%x -> 0x%x  %s" % ("ok  " if len(at) else "FAIL", slot,
              [hex(meta["data"][0] + int(a) * 8) for a in at[:4]], target, nt, why))
        ok &= len(at) > 0
    print("\nALL OK" if ok else "\nSOME FAILED")


if __name__ == "__main__":
    main()
