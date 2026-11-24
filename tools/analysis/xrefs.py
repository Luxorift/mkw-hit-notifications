#!/usr/bin/env python3
"""Cross-reference index of the cached main image (work/main.img), vectorised with numpy.

    py -3.12 tools/analysis/xrefs.py build            -> work/xrefs.npz (ADRP+ADD/LDR/STR targets, BL/B calls)
    py -3.12 tools/analysis/xrefs.py str TEXT...      -> where each NUL-terminated string lives and who loads it
    py -3.12 tools/analysis/xrefs.py ref ADDR...      -> instructions that compute or load ADDR (hex, image offset)
    py -3.12 tools/analysis/xrefs.py callers ADDR...  -> BL/B sites that reach ADDR
    py -3.12 tools/analysis/xrefs.py ptr ADDR...      -> 8-byte words in the image equal to ADDR (vtables, tables)
    py -3.12 tools/analysis/xrefs.py func ADDR...     -> start of the function holding ADDR (heuristic, eh_frame free)
"""
import json
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "work"


def image():
    meta = json.loads((WORK / "main.json").read_text())
    img = np.fromfile(WORK / "main.img", dtype=np.uint8)
    return meta, img


def build():
    meta, img = image()
    text_len = meta["text"][1]
    w = img[:text_len].view(np.uint32).astype(np.int64)
    n = len(w)
    pc = np.arange(n, dtype=np.int64) * 4
    srcs, dsts = [], []
    adrp = np.nonzero((w & 0x9F000000) == 0x90000000)[0]
    a = w[adrp]
    immlo = (a >> 29) & 3
    immhi = (a >> 5) & 0x7FFFF
    imm = (immhi << 2) | immlo
    imm = np.where(imm & (1 << 20), imm - (1 << 21), imm)
    page = (pc[adrp] & ~0xFFF) + (imm << 12)
    rd = a & 31
    for k in range(1, 12):
        j = adrp + k
        ok = j < n
        j2 = np.where(ok, j, 0)
        nx = w[j2]
        rn = (nx >> 5) & 31
        same = ok & (rn == rd)
        # ADD (immediate) 64-bit
        is_add = same & ((nx & 0xFF800000) == 0x91000000)
        sh = (nx >> 22) & 1
        add_imm = ((nx >> 10) & 0xFFF) << (sh * 12)
        # LDR/STR (unsigned offset) any size: size bits 31:30, opc 23:22, 0b111001 at 29:24
        is_ls = same & ((nx & 0x3B000000) == 0x39000000)
        size = (nx >> 30) & 3
        vec = (nx >> 26) & 1
        opc = (nx >> 22) & 3
        scale = np.where((vec == 1) & (opc >= 2), 4, size)
        ls_imm = ((nx >> 10) & 0xFFF) << scale
        for mask, off in ((is_add, add_imm), (is_ls, ls_imm)):
            idx = np.nonzero(mask)[0]
            srcs.append(pc[adrp[idx] + k])
            dsts.append(page[idx] + off[idx])
        srcs.append(pc[adrp])
        dsts.append(page)
    src = np.concatenate(srcs)
    dst = np.concatenate(dsts)
    bl = np.nonzero((w & 0x7C000000) == 0x14000000)[0]
    b = w[bl]
    off = b & 0x3FFFFFF
    off = np.where(off & (1 << 25), off - (1 << 26), off)
    csrc = pc[bl]
    cdst = pc[bl] + off * 4
    is_bl = (b >> 31) & 1
    np.savez(WORK / "xrefs.npz", src=src, dst=dst, csrc=csrc, cdst=cdst, cbl=is_bl)
    print(f"{len(src)} data refs, {len(csrc)} branches")


def load():
    return np.load(WORK / "xrefs.npz")


def find_strings(texts):
    meta, img = image()
    raw = img.tobytes()
    x = load()
    for t in texts:
        needle = t.encode() + b"\0"
        start = 0
        while True:
            i = raw.find(needle, start)
            if i < 0:
                break
            start = i + 1
            if i and raw[i - 1] != 0:
                continue
            refs = x["src"][x["dst"] == i]
            ptrs = np.nonzero(img[:len(raw) - len(raw) % 8].view(np.uint64) == i)[0] * 8
            print(f"{t!r} @0x{i:x}: code {[hex(r) for r in refs[:20]]} ptr {[hex(p) for p in ptrs[:10]]}")


def refs(addrs):
    x = load()
    for a in addrs:
        r = x["src"][x["dst"] == a]
        print(f"0x{a:x}: {[hex(v) for v in np.unique(r)[:60]]}")


def callers(addrs):
    x = load()
    for a in addrs:
        m = x["cdst"] == a
        print(f"0x{a:x}: {[(hex(s), 'bl' if k else 'b') for s, k in zip(x['csrc'][m][:80], x['cbl'][m][:80])]}")


def ptrs(addrs):
    meta, img = image()
    q = img[:len(img) - len(img) % 8].view(np.uint64)
    for a in addrs:
        print(f"0x{a:x}: {[hex(p) for p in (np.nonzero(q == a)[0] * 8)[:40]]}")


def func_start(addrs):
    """Walk back to the previous return/branch-terminated boundary followed by a frame setup (STP x29,x30 / SUB sp)."""
    meta, img = image()
    w = img[:meta["text"][1]].view(np.uint32)
    for a in addrs:
        i = a // 4
        while i > 0:
            prev = int(w[i - 1])
            if prev == 0xD65F03C0 or (prev & 0xFC000000) == 0x14000000 or prev == 0:
                break
            i -= 1
        print(f"0x{a:x}: start ~0x{i * 4:x}")


def main():
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "build":
        build()
    elif cmd == "str":
        find_strings(args)
    else:
        nums = [int(v, 16) for v in args]
        {"ref": refs, "callers": callers, "ptr": ptrs, "func": func_start}[cmd](nums)


if __name__ == "__main__":
    main()
