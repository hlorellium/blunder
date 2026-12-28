#!/usr/bin/env python3
"""Builds labelled strums for `./validate.sh --engines` out of real single-string recordings.

    make_strums.py <folder of string recordings> <output folder> <condition>

Every string of a chord is a real pluck, moved up to its fret by resampling. Names follow
`bench.blood`: a condition starting with `wrong` must be refused, and one starting with `hard` is
only reported.
"""
import array, math, random, sys, wave

RATE = 48000
STRINGS = ["0JhHNCUL3io", "7mbgnY36fHc", "tTIy5naytiw", "HzreLtw7NxM", "xvFr2xU_-R0", "ewPnnBvei1k"]
FULL = {"Em": [0, 2, 2, 0, 0, 0], "Am": [-1, 0, 2, 2, 1, 0], "D": [-1, -1, 0, 2, 3, 2], "C": [-1, 3, 2, 0, 1, 0],
        "G": [3, 2, 0, 0, 0, 3], "F": [-1, -1, 3, 2, 1, 1], "Bm": [-1, 2, 4, 4, 3, 2], "E": [0, 2, 2, 1, 0, 0],
        "A": [-1, 0, 2, 2, 2, 0]}
EASY = {"Am": [-1, -1, 2, 2, 1, 0], "C": [-1, -1, -1, 0, 1, 0], "G": [-1, -1, -1, 0, 0, 3], "F": [-1, -1, -1, 2, 1, 1],
        "Bm": [-1, -1, -1, 4, 3, 2], "E": [-1, -1, 2, 1, 0, 0], "A": [-1, -1, 2, 2, 2, 0]}
CONDITIONS = ["clean", "detuned", "uneven", "slow", "noise", "laptop", "wrong-lifted", "wrong-buzz", "wrong-fret",
              "wrong-open", "hard-muted", "hard-extra"]
TAKES = 3


def plucks(path, count):
    """The `count` clearest plucks in a recording, at equal loudness."""
    w = wave.open(path)
    a = array.array("h", w.readframes(w.getnframes()))
    hop = 480
    level = [math.sqrt(sum(x * x for x in a[j * hop:(j + 1) * hop:4]) / (hop / 4)) for j in range(len(a) // hop)]
    marks = sorted(((sum(level[j:j + 100]) / 100 - 2 * sum(level[j - 5:j]) / 5, j) for j in range(5, len(level) - 170)), reverse=True)
    picked = []
    for _, j in marks:
        if all(abs(j - p) > 150 for p in picked):
            picked.append(j)
        if len(picked) == count:
            break
    out = []
    for j in picked:
        x = [v / 32768 for v in a[j * hop:j * hop + int(RATE * 1.7)]]
        loud = math.sqrt(sum(v * v for v in x[:RATE]) / RATE)
        out.append([v * 0.05 / loud for v in x])
    return out


def at_fret(pluck, fret):
    step = 2 ** (fret / 12)
    out = []
    for i in range(int(RATE * 1.0)):
        p = i * step
        j = int(p)
        if j + 1 >= len(pluck):
            break
        out.append(pluck[j] + (pluck[j + 1] - pluck[j]) * (p - j))
    return out


def strum(pool, frets, condition, rnd):
    frets = list(frets)
    original = list(frets)
    played = [s for s in range(6) if frets[s] >= 0]
    fretted = [s for s in played if frets[s] > 0]
    buzz = -1
    if condition in ("wrong-lifted", "wrong-buzz"):
        s = rnd.choice(fretted)
        frets[s] = 0
        buzz = s if condition == "wrong-buzz" else -1
    if condition == "wrong-fret":
        s = rnd.choice(fretted)
        frets[s] += rnd.choice([-1, 1]) if frets[s] > 1 else 1
    if condition == "wrong-open":
        frets = [0 if f >= 0 else f for f in frets] if rnd.random() < 0.5 else [0] * 6
    if condition == "hard-extra":
        frets = [max(f, 0) for f in frets]
    if condition == "hard-muted":
        frets[rnd.choice(played)] = -1
    out = [0.0] * int(RATE * 1.1)
    n = 0
    for s in range(6):
        if frets[s] < 0:
            continue
        x = at_fret(rnd.choice(pool[s]), frets[s] + (rnd.uniform(-0.2, 0.2) if condition == "detuned" else 0))
        start = 2400 + int(n * (0.03 if condition == "slow" else 0.012) * RATE)
        n += 1
        gain = 10 ** (rnd.uniform(-9, 3) / 20) if condition == "uneven" else 1 + 0.3 * rnd.uniform(-1, 1)
        for i, v in enumerate(x):
            if start + i >= len(out):
                break
            # A half-pressed string starts well and dies early.
            out[start + i] += v * gain * (math.exp(-i / (RATE * 0.25)) if s == buzz else 1)
    if condition == "noise":
        loud = math.sqrt(sum(v * v for v in out) / len(out)) * 0.2
        b = 0.0
        for i in range(len(out)):
            b = 0.95 * b + rnd.gauss(0, 1) * 0.31
            out[i] += b * loud
    if condition == "laptop":  # two high-passes at 250 Hz, for a small microphone
        a = 1 / (1 + 2 * math.pi * 250 / RATE)
        for _ in range(2):
            y = px = 0.0
            for i, x in enumerate(out):
                y = a * (y + x - px)
                px = x
                out[i] = y
    changes = [s for s in range(6) if original[s] != frets[s]]
    return out, changes


def main():
    source, target, condition = sys.argv[1:4]
    assert condition in CONDITIONS, f"unknown condition {condition}"
    rnd = random.Random(f"blunder {condition}")
    pool = [plucks(f"{source}/{name}.wav", 4) for name in STRINGS]
    for take in range(TAKES):
        for kind, shapes in (("full", FULL), ("easy", EASY)):
            for chord, frets in shapes.items():
                sound, changes = strum(pool, frets, condition, rnd)
                suffix = ""
                if "--strings" in sys.argv and changes:
                    suffix = "_s" + "".join(map(str, changes))
                w = wave.open(f"{target}/{kind}-{chord}_{condition}_{take}{suffix}.wav", "wb")
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes(array.array("h", [max(-32767, min(32767, int(v * 32767))) for v in sound]).tobytes())


if __name__ == "__main__":
    main()
