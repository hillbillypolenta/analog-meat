#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of the width control's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL, MID = 48000, 0x7f00, 0x4000
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
both, everything = (ctypes.c_int32.in_dll(lib, 'width_' + n) for n in ('both', 'all'))
MONO = (0, 60, 90, 120, 150, 200, 250)
SPLIT = (1000, 1500, 2000, 3000, 4000, 6000)


def knobs(mono=0, mid=100, high=100, split=3):
    P[109], P[112] = mono * 256, split * 256
    for w, v in ((110, mid), (111, high)):
        P[w] = MID + round((v - 100) / 100 * (MID if v < 100 else FULL - MID))


def run(x, on=1, each=None):
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.width(P.ctypes.data_as(ctypes.c_void_p), ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((48000, 2), np.int32), 0)


def to32(l, r):
    return np.clip(np.round(np.stack([l, r], 1) * 2 ** 31), -2 ** 31, 2 ** 31 - 1).astype(np.int32)


def tone(y, f):
    n = len(y); w = np.hanning(n) * np.exp(-2j * np.pi * f * np.arange(n) / FS)
    return (y / 2 ** 31 * w).sum() / n * 4


def db(v):
    return 20 * np.log10(np.abs(v) + 1e-12)


rng = np.random.default_rng(1)
noise = to32(*rng.normal(0, .05, (2, 48000)))
t = np.arange(96000) / FS

rest(); knobs(); assert (run(noise) == noise).all()
rest(); knobs(3, 0, 200); assert (run(noise, 0) == noise).all()
run(noise); assert (run(np.concatenate([noise, noise]), 0)[48000:] == noise).all()
print('100 % without MONO, and off: bit-exact')

# the mono sum never changes, and a mono sound never changes
for set_ in ((3, 0, 200, 3), (6, 200, 0, 0), (1, 200, 200, 5)):
    rest(); knobs(*set_); y = run(noise)
    e = np.abs(y.astype(np.int64).sum(1) - noise.astype(np.int64).sum(1)).max(); assert e == 0, e
    m = to32(*[rng.normal(0, .05, 48000)] * 2); rest(); assert (run(m) == m).all()
print('the mono sum and a mono sound: bit-exact')

# the side against the ideal filters
def ideal(f, mono, mid, high, split):
    z = np.exp(-2j * np.pi * f / FS); hp = 1
    if mono:
        s = 1j * np.tan(np.pi * f / FS) / np.tan(np.pi * MONO[mono] / FS); hp = s * s / (s * s + 2 ** .5 * s + 1)
    a = 1 - np.exp(-2 * np.pi * SPLIT[split] / FS); lp = a / (1 - (1 - a) * z)
    return hp * (mid / 100 * lp + high / 100 * (1 - lp))
worst = 0
for set_ in ((3, 100, 100, 3), (1, 50, 150, 0), (6, 200, 20, 5), (0, 0, 200, 3)):
    out = []
    for f in (30, 60, 120, 240, 1000, 3000, 10000):
        rest(); knobs(*set_); s = .05 * np.sin(2 * np.pi * f * t); y = run(to32(s, -s))[48000:]
        g, want = db(tone(y[:, 0], f) / .05), db(ideal(f, *set_)); out.append(g)
        if want > -60: worst = max(worst, abs(g - want))
    print('MONO %d MID %d HIGH %d SPLIT %d: side at 30/60/120/240/1k/3k/10k Hz' % (MONO[set_[0]], *set_[1:3], SPLIT[set_[3]]), np.round(out, 1).tolist())
print('worst error %.3f dB' % worst); assert worst < .05

# the correlation figure
for name, l, r in (('mono', 1, 1), ('sides apart', 1, 0), ('opposite', 1, -1)):
    a, b = rng.normal(0, .05, (2, 48000)); rest(); knobs()
    run(to32(a * l, a * r if r else b)); print('%s: %+.2f' % (name, both.value / everything.value))

# overload: clips, never wraps
s = np.sign(np.sin(2 * np.pi * 100 * t)) * .99
rest(); knobs(0, 200, 200); y = run(to32(s, -s)); assert (np.sign(y[100:, 0]) == np.sign(s[100:])).all()
l, r = rng.uniform(-1, 1, (2, 48000)); rest(); y = run(to32(l, r)).astype(float); x = to32(l, r).astype(float)
want = np.clip(x + .5 * (x - x[:, ::-1]), -2 ** 31, 2 ** 31 - 1); assert np.abs(y - want)[4800:].max() < 1e5, np.abs(y - want)[4800:].max()
print('overload: clips cleanly')

# clicks: what appears above 3 kHz on a one-sided 100 Hz tone
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return max(db(abs(np.convolve(y[:, c] / 2 ** 31, h, 'valid')[9600:]).max()) for c in (0, 1))
x = to32(.1 * np.sin(2 * np.pi * 100 * t), .05 * np.sin(2 * np.pi * 100 * t + 1))
base = dict(mono=3, mid=70, high=130, split=3)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for k, v in (('mono', 0), ('mono', 6), ('mono', 1), ('mid', 200), ('high', 0), ('split', 0)):
    def each(b):
        new = dict(base); new[k] = v if b > 1500 else base[k]
        if k in ('mid', 'high'): new[k] = base[k] + (v - base[k]) * min(max((b - 1500) / 24, 0), 1)
        knobs(**new); return 1
    rest(); print('%s to %d: %.0f dB' % (k.upper(), v, high(run(x, 1, each))))
