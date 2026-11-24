#!/usr/bin/env python3
"""Load the game's main NSO from the user's own install and cache its relocated memory image.

Uses the NSO loader shipped with mkw-recomp (setup/src/recomp/nso.py). Output stays in work/ (ignored by git):
it is game-derived and must never be committed or distributed.

    py -3.12 tools/analysis/nsoimage.py D:/Juegos/mkw-recomp
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "work"


def load(install):
    install = Path(install)
    sys.path.insert(0, str(install / "setup/src/recomp"))
    from nso import Nso  # noqa: E402  (mkw-recomp's loader, MIT)

    nso = Nso(install / "exefs/main")
    img = nso.image
    applied = 0
    for r_off, r_type, r_sym, r_add in getattr(nso, "relocs", []):
        if r_type == 1027:  # R_AARCH64_RELATIVE: image-relative pointers (vtables, tables)
            struct.pack_into("<Q", img, r_off, r_add & (2**64 - 1))
            applied += 1
    return nso, img, applied


def main():
    install = sys.argv[1] if len(sys.argv) > 1 else "D:/Juegos/mkw-recomp"
    nso, img, applied = load(install)
    WORK.mkdir(exist_ok=True)
    (WORK / "main.img").write_bytes(bytes(img))
    meta = {"build_id": nso.build_id, "text": nso.text, "rodata": nso.rodata, "data": nso.data,
            "size": nso.size, "relative_relocs": applied}
    (WORK / "main.json").write_text(json.dumps(meta, indent=1))
    print(json.dumps(meta))


if __name__ == "__main__":
    main()
