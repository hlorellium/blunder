"""Fit the shared string-presence classifier with NumPy. No player audio or test clips.

Use synthetic plucks with randomized tone, tuning, touch, mic response and order.
Training uses *all* six candidate pitches, including silent bass strings. Only
the intended fret (or open for an excluded string) is known to the classifier.
"""
from pathlib import Path
import numpy as np
from make_strums import EASY, FULL

RATE, FFT, HOP = 48000, 8192, 1024
OPEN = np.array([40, 45, 50, 55, 59, 64])
AGES = (5, 8, 12)
PARTIALS = np.arange(1, 7)


def hz(midi):
    return 440 * 2.0 ** ((midi - 69) / 12)


def examples(rng, n):
    # Vary capo and voicing. Include plucks on strings outside the target.
    chords = np.array(list(FULL.values()) + list(EASY.values()))
    frets = chords[rng.integers(len(chords), size=n)]
    notes = OPEN + np.maximum(0, frets) + rng.integers(0, 5, (n, 1))
    rings = rng.random((n, 6)) < np.where(frets >= 0, .80, .35)
    rings[rings.sum(1) < 2, 2:5] = True
    # The physical attack falls somewhere within hop zero. The first
    # sounded string defines time zero even when some strings were skipped.
    order = np.where(rng.random((n, 1)) < .5, np.arange(6), np.arange(5, -1, -1))
    onset = order * rng.uniform(.006, .027, (n, 1))
    onset -= np.min(np.where(rings, onset, 1), axis=1, keepdims=True)
    onset += rng.uniform(0, HOP / RATE, (n, 1))
    total = (AGES[-1] + 1) * HOP
    x = rng.normal(0, rng.uniform(.001, .065, (n, 1)), (n, total))
    low_cut = rng.choice([30., 60., 100., 160., 240.], (n, 1))
    for s in range(6):
        t = np.maximum(0, np.arange(total) / RATE - onset[:, s:s+1])
        pitch = hz(notes[:, s:s+1] + rng.uniform(-.14, .14, (n, 1)))
        decay = rng.uniform(.6, 4, (n, 1))
        touch = rng.uniform(.10, .28, (n, 1))
        stiff = rng.uniform(0, .00016, (n, 1))
        gain = 10 ** rng.uniform(-.40, .14, (n, 1))
        env = (1 - np.exp(-800*t)) * rings[:, s:s+1] * gain
        tilt = rng.uniform(.35, 1.4, (n, 1))
        for h in range(1, 13):
            freq = pitch * h * (1 + stiff * h*h)
            amp = np.abs(np.sin(np.pi * touch * h)) / h ** tilt
            amp *= rng.lognormal(0, .38, (n, 1)) / (1 + (low_cut / freq)**2)
            phase = rng.uniform(-np.pi, np.pi, (n, 1))
            x += env * amp * np.sin(2*np.pi*freq*t + phase) * np.exp(-t * decay * (1+.20*h))
    return x, notes, rings


def features(x, notes):
    # Kept in step with range.blood. Select local peaks at three points in a strum.
    freq = hz(notes)
    bins = freq[:, :, None] * PARTIALS * FFT / RATE
    observed = []
    for age in AGES:
        end = (age + 1) * HOP
        window = np.pad(x[:, max(0, end-FFT):end], ((0, 0), (max(0, FFT-end), 0)))
        spectrum = np.abs(np.fft.rfft(window * np.hanning(FFT)))
        spectrum /= np.maximum(1e-8, spectrum[:, 12:188].max(1, keepdims=True))
        radius = 1 + np.floor(bins * .007).astype(int)
        center = np.rint(bins).astype(int)
        peak = np.zeros_like(bins)
        for offset in range(-5, 6):
            peak = np.maximum(peak, np.where(abs(offset) <= radius,
                              spectrum[np.arange(len(x))[:, None, None], center+offset], 0))
        observed.append(np.minimum(peak, 1))
    # How much can other strings explain at each partial? Include harmonics
    # above six here because they can still mask the top strings.
    overlap = np.zeros_like(bins)
    for s in range(6):
        base = freq[:, s, None, None] * FFT / RATE
        harmonic = np.clip(np.rint(bins / base), 1, 12)
        close = np.abs(bins - harmonic * base) < 2.0 + .012*bins
        close[:, s] = False
        overlap += close * observed[-1][:, s, 0, None, None] / harmonic
    return np.log2(.0125 + np.concatenate(observed + [overlap], axis=2)) / 6


def fit(x, y, rng):
    # One hidden layer with ReLU. Mini-batch binary cross entropy and Adam.
    params = [rng.normal(0, .30, (24, 12)), np.zeros(12),
              rng.normal(0, .3, (12, 1)), np.zeros(1)]
    m, v = [[np.zeros_like(p) for p in params] for _ in range(2)]
    step = 0
    for _ in range(65):
        for batch in np.array_split(rng.permutation(len(y)), len(y)//256):
            step += 1
            w, b, out, bias = params
            hidden = np.maximum(0, x[batch] @ w + b)
            err = (1 / (1 + np.exp(-(hidden @ out + bias))) - y[batch]) / len(batch)
            grad = (err @ out.T) * (hidden > 0)
            grads = [x[batch].T @ grad, grad.sum(0), hidden.T @ err, err.sum(0)]
            for j, g in enumerate(grads):
                m[j] = .9*m[j] + .1*g
                v[j] = .999*v[j] + .001*g*g
                params[j] -= .004 * m[j] / (1-.9**step) / (np.sqrt(v[j]/(1-.999**step)) + 1e-8)
    return params


def export(params):
    w, b, out, bias = params
    rows = np.column_stack((w.T, b, out))
    lines = ['/// String presence weights. Refit with python3 bench/train_strings.py.',
             'namespace blunder', '', f'const PRESENCE_BIAS: f32 = {bias[0]:.7f}',
             '/// Each unit has 24 input weights, its bias and its output weight.',
             'const PRESENCE_UNITS: [f32; 312] = [']
    for row in rows:
        for chunk in (row[:12], row[12:24], row[24:]):
            lines.append('    ' + ', '.join(f'{v:.7f}' for v in chunk) + ',')
    path = Path(__file__).resolve().parents[1] / 'string_model.blood'
    path.write_text('\n'.join(lines) + '\n]\n')


if __name__ == '__main__':
    rng = np.random.default_rng(20261227)
    data = []
    for _ in range(100):
        x, notes, y = examples(rng, 64)
        data.append((features(x, notes).reshape(-1, 24), y.reshape(-1, 1)))
    train, test = data[:90], data[90:]
    params = fit(*(np.concatenate(a) for a in zip(*train)), rng)
    w, b, out, bias = params
    x, y = [np.concatenate(a) for a in zip(*test)]
    score = np.maximum(0, x @ w + b) @ out + bias
    print(f'Synthetic validation, per-string accuracy {np.mean((score > 0) == y):.3%}')
    export(params)
