#!/usr/bin/env python3
"""Item matrix from plugin logs (MKW_HIT_NOTIFICATIONS_LOG=1): for each hit, the attacker's last item used and how
long before; a hit is credited to that item when the item was used at most 6 s before (projectiles, traps) or the
attacker is still under its effect (star, mega mushroom, bullet bill: up to 10 s). Hits whose attacker used no item
in that window are listed as "contact" (bumps under an effect not logged, or a trap placed earlier).

    py -3.12 tools/analysis/matrix.py runs/LOG...
"""
import collections
import re
import sys

LONG = {"star", "mega mushroom", "bullet bill", "golden mushroom", "banana", "boomerang", "hammer"}


def main():
    hits = collections.Counter()
    notices = collections.Counter()
    effects = collections.Counter()
    for path in sys.argv[1:]:
        last = None
        for line in open(path, encoding="utf-8", errors="replace"):
            m = re.search(r"hit: racer (\d+) hit by racer (\d+) \(reaction (\d+); its last item: ([^,]+), ([\d.]+) s ago\)", line)
            if m:
                item, age = m.group(4), float(m.group(5))
                limit = 10 if item in LONG else 6
                key = item if age <= limit and item != "none" else "contact / earlier trap"
                hits[(key, int(m.group(3)))] += 1
                last = (key, m.group(1), m.group(2))
                continue
            m = re.search(r"notice: (TOMA|AY) racer (\d+) -> racer (\d+)", line)
            if m and last and last[1] == m.group(3) and last[2] == m.group(2):
                notices[(last[0], m.group(1))] += 1
            m = re.search(r"item: racer (\d+) (used a Boo on racer (-?\d+)|used a lightning|inked by racer (-?\d+))", line)
            if m:
                kind = "boo" if "Boo" in m.group(2) else "lightning" if "lightning" in m.group(2) else "blooper"
                effects[kind] += 1
    print("hits by item and reaction (reaction: 1 spin, 2 small, 3 tumble, 4 squash, 6 lightning, 7 big, 8 other)")
    for (item, r), n in sorted(hits.items()):
        print(f"  {item:24s} reaction {r}: {n}")
    print("notices shown for the local player")
    for (item, side), n in sorted(notices.items()):
        print(f"  {item:24s} {side}: {n}")
    print("effects", dict(effects))


if __name__ == "__main__":
    main()
