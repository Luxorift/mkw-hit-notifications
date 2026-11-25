#!/usr/bin/env python3
"""Rebuild nn::ui2d pane trees from a raw guest memory dump (ctl "mem ADDR SIZE PATH").

    py -3.12 tools/analysis/panes.py DUMP BASE_HEX [ROOT_NAME...]

A pane is recognised by its name at +0xb0 (printable, NUL-terminated, <= 24 bytes) and a vtable pointer in main
(0x70_0000_0000 + offset). Layout of nn::ui2d::Pane seen in MKW 1.8.0: +0x18 parent, +0x30 translate xyz,
+0x3c rotate xyz, +0x48 scale xy, +0x50 size wh, +0x58 flag (bit0 visible), +0x59 alpha, +0xb0 name[24].
"""
import struct
import sys

MAIN = 0x7000000000


def main():
    path, base = sys.argv[1], int(sys.argv[2], 16)
    roots = sys.argv[3:]
    b = open(path, "rb").read()
    panes = {}
    for off in range(0, len(b) - 0xc8, 8):
        vt = struct.unpack_from("<Q", b, off)[0]
        if not (MAIN + 0x3400000 <= vt < MAIN + 0x3800000):
            continue
        name = b[off + 0xb0: off + 0xc8].split(b"\0")[0]
        if not (2 <= len(name) <= 24) or not all(48 <= c < 123 for c in name):
            continue
        a = base + off
        parent = struct.unpack_from("<Q", b, off + 0x18)[0]
        tx, ty, tz = struct.unpack_from("<3f", b, off + 0x30)
        sx, sy = struct.unpack_from("<2f", b, off + 0x48)
        w, h = struct.unpack_from("<2f", b, off + 0x50)
        flag, alpha = b[off + 0x58], b[off + 0x59]
        panes[a] = dict(name=name.decode(), vt=vt - MAIN, parent=parent, t=(tx, ty), s=(sx, sy), size=(w, h),
                        flag=flag, alpha=alpha)
    kids = {}
    for a, p in panes.items():
        kids.setdefault(p["parent"], []).append(a)

    def show(a, depth):
        p = panes[a]
        print("%s%-22s vt=%x @%x t=(%.0f,%.0f) s=(%.2f,%.2f) size=(%.0f,%.0f) flag=%02x alpha=%d" % (
            "  " * depth, p["name"], p["vt"], a, p["t"][0], p["t"][1], p["s"][0], p["s"][1], p["size"][0],
            p["size"][1], p["flag"], p["alpha"]))
        for k in sorted(kids.get(a, []), key=lambda k: panes[k]["name"]):
            show(k, depth + 1)

    for a, p in panes.items():
        if p["name"] in roots or (not roots and p["parent"] not in panes):
            show(a, 0)


if __name__ == "__main__":
    main()
