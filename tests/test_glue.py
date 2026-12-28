#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of GLUE's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL = 48000, 0x7f00
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
THR, ATK, REL, MKP, RAT, _, SCF, MIX = range(93, 101)


REFERENCE = -18.06      # the knob's 0 dB, in dBFS


def knobs(thr=-20., atk=4, rel=0, mkp=0., rat=0, scf=0, mix=1.):
    """thr in dBFS, like the levels below: -58.06 to -18.06"""
    P[THR] = round(min(max((thr - REFERENCE + 40) / 40, 0), 1) * FULL)
    P[ATK], P[REL], P[RAT], P[SCF] = (256 * v for v in (atk, rel, rat, scf))
    P[MKP], P[MIX] = round(mkp / 15 * FULL), round(mix * FULL)


def run(x, on=1, each=None):
    """x: int32 (n, 2). each(block) may change P and returns on/off"""
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.glue(P.ctypes.data_as(ctypes.c_void_p),
                 ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((9600, 2), np.int32), 0)


def sine(f, db, n, right=None):
    s = 10 ** (db / 20) * np.sin(2 * np.pi * f * np.arange(n) / FS)
    return np.round(np.stack([s, s if right is None else right * s], 1) * (2 ** 31 - 1)).astype(np.int32)


def level(y, f):
    n = len(y)
    w = np.hanning(n) * np.exp(-2j * np.pi * f * np.arange(n) / FS)
    return 20 * np.log10(abs((y / 2 ** 31 * w).sum()) / n * 4)


def ideal(db, thr, ratio, knee=6.02):
    o = db - thr
    if o <= -knee / 2:
        return 0.
    s = 1 - 1 / ratio
    return s * o if o >= knee / 2 else s * (o + knee / 2) ** 2 / (2 * knee)


# the curve: 6 kHz has a peak in every group of 4 frames
worst = 0
for r, ratio in enumerate((2, 4, 10)):
    for thr in (-50, -30, -20):
        for db in (-50, -41, -31, -28, -20, -10, -1):
            rest(); knobs(thr, 3, 0, 0, r)
            y = run(sine(6000, db, 48000))
            got = db - level(y[24000:, 0].astype(float), 6000)
            worst = max(worst, abs(got - ideal(db, thr, ratio)))
print('curve: worst error %.2f dB' % worst)
assert worst < .15

# times: a step from -40 to -10 dBFS and back; 63 % of the way
for name, idx, want in [('attack', i, t) for i, t in enumerate((.1, .3, 1, 3, 10, 30))] + \
                       [('release', i, t) for i, t in enumerate((100, 300, 600, 1200))]:
    rest(); knobs(-30, idx if name == 'attack' else 0, idx if name == 'release' else 0, 0, 1)
    n = 4 * FS if name == 'release' else FS
    x = np.concatenate([sine(6000, -40, 4800), sine(6000, -10, 24000), sine(6000, -40, n)])
    x[:, 1] = np.where(np.arange(len(x)) // 4800 % 2 < 2, 1 << 20, 0)      # a constant shows the gain
    g = -20 * np.log10(np.maximum(run(x)[:, 1], 1) / 2 ** 20)
    if name == 'attack':
        top = 15.; t = np.argmax(g[4800:] > top * .632) / 48
    else:
        s = g[28800:]; t = np.argmax(s < s[0] * .368) / 48
    print('%s %g ms: %.2f ms' % (name, want, t))
    assert abs(t - want) < max(.12, .06 * want)

# AUTO lets go of a short hit faster than of a long squeeze
rest(); knobs(-30, 0, 4, 0, 1)
x = np.concatenate([sine(6000, -10, 9600), sine(6000, -50, 96000)])
x[:, 1] = 1 << 20
g = -20 * np.log10(run(x)[9600:, 1] / 2 ** 20)
print('auto: %.1f dB, after .1 s %.1f, .3 s %.1f, 1 s %.1f' % tuple(g[[0, 4800, 14400, 48000]]))

# side-chain high-pass: 30 Hz against 1 kHz
for i, f in enumerate((0, 60, 90, 150)):
    red = []
    for tone in (30, f or 60, 1000):
        rest(); knobs(-30, 3, 1, 0, 1, i)
        red.append(-10 - level(run(sine(tone, -10, 96000))[48000:, 0].astype(float), tone))
    print('filter %d Hz: reduction at 30 Hz / corner / 1 kHz: %.1f %.1f %.1f dB' % (f, *red))

# bit-exact at rest
rng = np.random.default_rng(1)
noise = np.clip(rng.normal(0, .02 * 2 ** 31, (48000, 2)), -2 ** 31, 2 ** 31 - 1).astype(np.int32)
rest(); knobs(0, 0, 0, 0, 2); assert (run(noise) == noise).all()
rest(); knobs(-40, 0, 0, 15, 2, 0, 0); assert (run(noise) == noise).all()
run(noise); assert (run(noise, 0)[9600:] == noise[9600:]).all()
print('below the threshold, mix 0 and off: bit-exact')

# make-up and mix
rest(); knobs(0, 4, 4, 15); print('make-up 15: %+.2f dB' % (level(run(sine(1000, -40, 96000))[48000:, 0].astype(float), 1000) + 40))
rest(); knobs(-30, 4, 1, 0, 2, 0, .5); print('10:1, mix 50%%: %.2f dB (100%%: %.2f)' % (
    level(run(sine(6000, -10, 96000))[48000:, 0].astype(float), 6000) + 10, -ideal(-10, -30, 10)))
# linked: a quiet right channel keeps its distance
rest(); knobs(-30, 4, 1, 0, 2); y = run(sine(6000, -10, 96000, .1))[48000:].astype(float)
print('left/right distance: %.3f dB' % (level(y[:, 0], 6000) - level(y[:, 1], 6000)))

# overload: full scale with +15 dB clips, never wraps
rest(); knobs(0, 5, 0, 15, 0)
x = sine(100, 0, 48000); y = run(x)
assert (np.sign(y) * np.sign(x.astype(float)) >= 0).all(); print('overload: clips, no wrap')


# clicks: what appears above 3 kHz on a 100 Hz tone
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return 20 * np.log10(abs(np.convolve(y[:, 0] / 2 ** 31, h, 'valid')[9600:]).max() + 1e-9)


x = sine(100, -20, 96000)
def change(**new):
    def each(b):
        if b == 1500:
            knobs(**{**base, **new})
        return 1
    return each
base = dict(thr=-30, rat=2, mkp=9, rel=1)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); knobs(**base); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for new in (dict(mkp=0), dict(mix=0), dict(thr=0), dict(rat=0), dict(scf=3)):
    rest(); knobs(**base); print(new, '%.0f dB' % high(run(x, 1, change(**new))))
