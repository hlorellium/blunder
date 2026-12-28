#!/usr/bin/env python3
"""Prints the lines of `blunder --bench` as a table, one column per engine."""
import sys

rows, engines, other = {}, [], []
for line in sys.stdin:
    p = line.split()
    if len(p) != 5 or not p[2].isdigit():
        other.append(line.rstrip())
        continue
    if p[0] not in engines:
        engines.append(p[0])
    rows.setdefault(p[1], {})[p[0]] = [int(x) for x in p[2:]]
print(f"\n{sys.argv[1]}: chords accepted (taken for another chord as well)")
print(f"{'':16}" + "".join(f"{e:>16}" for e in engines))
for what, by in rows.items():
    print(f"{what:16}" + "".join(f"{f'{by[e][1]}/{by[e][0]} ({by[e][2]})':>16}" for e in engines))
for e in engines:
    right = [by[e] for w, by in rows.items() if not w.startswith(("wrong", "hard"))]
    wrong = [by[e] for w, by in rows.items() if w.startswith("wrong")]
    print(f"{e}: {sum(r[1] for r in right)} of {sum(r[0] for r in right)} right chords accepted, "
          f"{sum(r[0] - r[1] for r in wrong)} of {sum(r[0] for r in wrong)} wrong ones refused")
if other:
    print("\n".join(other))
