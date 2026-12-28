"""Generate range diagnostics from isolated recordings. Requires NumPy.

Usage: python3 bench/range_cases.py .cache/validation .cache/range
Use --reserve to mix a separate set with plucks 5–8. Indices run from low E (0).
"""
import argparse
import itertools
from pathlib import Path
import wave

import numpy as np
from make_strums import EASY, FULL, RATE, STRINGS, plucks


def cases(frets, full):
    played = [i for i, f in enumerate(frets) if f >= 0]
    for s in played:
        yield 'hard-muted', (s,)
    # An easy shape may leave out a string that the full one has open. Ringing it is no mistake.
    below = [i for i in range(played[0]) if full[i] != 0]
    for n in range(1, len(below) + 1):
        for extra in itertools.combinations(below, n):
            yield 'hard-extra', extra
    yield 'clean', ()


def write(path, x):
    with wave.open(str(path), 'wb') as w:
        w.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        w.writeframes((np.clip(x, -.999, .999) * 32767).astype('<i2').tobytes())


def generate(source, dest, reserve):
    rng = np.random.default_rng(92051 if reserve else 3491)
    count = 8 if reserve else 4
    pool = []
    for name in STRINGS:
        takes = plucks(str(source / (name + '.wav')), count)
        if len(takes) < count:
            raise ValueError(f'{name} needs {count} isolated plucks')
        pool.append(takes[-4:])
    pool = np.array(pool)
    samples = np.arange(int(.65 * RATE))
    for variant, gap in [('down', .012), ('up', .010), ('slow', .027), ('room', .016)]:
        folder = dest / variant
        folder.mkdir(parents=True, exist_ok=True)
        for version, shapes in [('full', FULL), ('easy', EASY)]:
            for chord, frets in shapes.items():
                for kind, changed in cases(frets, FULL.get(chord, frets)):
                    x = np.zeros(int(.85 * RATE))
                    order = range(5, -1, -1) if variant == 'up' else range(6)
                    for j, s in enumerate(order):
                        if (frets[s] < 0) != (s in changed):
                            continue
                        tune = rng.uniform(-.10, .10)
                        at = samples * 2 ** ((max(0, frets[s]) + tune) / 12)
                        i = at.astype(int)
                        raw = pool[s, rng.integers(4)]
                        y = raw[i] + (at - i) * (raw[i + 1] - raw[i])
                        start = int((.05 + j * gap) * RATE)
                        x[start:start + len(y)] += y * 10 ** (rng.uniform(-5, 2) / 20)
                    if variant == 'room':
                        x[1591:] += .22 * x[:-1591]
                        x[2923:] += .12 * x[:-2923]
                        x += rng.normal(0, .003, len(x))
                    suffix = '_s' + ''.join(map(str, changed)) if changed else ''
                    write(folder / f'{version}-{chord}_{kind}_0{suffix}.wav', x)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('dest', type=Path)
    parser.add_argument('--reserve', action='store_true')
    generate(**vars(parser.parse_args()))
