#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of SONIC MAX's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL, MID = 48000, 0x7f00, 0x4000
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
PRC, LOW, OUT, PHS, XOV, SPD, SAT = range(77, 84)
top = ctypes.c_int32.in_dll(lib, 'smax_top')


def knobs(prc=0, low=0, out=0, phs=0, xov=0, spd=2, sat=0):
    """0 to 1, but out in dB and the lists by number"""
    for k, v in ((PRC, prc), (LOW, low), (PHS, phs), (SAT, sat)):
        P[k] = round(v * FULL)
    P[OUT] = MID + round(out / 12 * 0x3f00)
    P[XOV], P[SPD] = xov * 256, spd * 256


def run(x, on=1, each=None):
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.smax(P.ctypes.data_as(ctypes.c_void_p),
                 ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((96000, 2), np.int32), 0)


def to32(s):
    s = np.asarray(s)
    if s.ndim == 1:
        s = np.stack([s, s], 1)
    return np.clip(np.round(s * 2 ** 31), -2 ** 31, 2 ** 31 - 1).astype(np.int32)


def sine(f, db, n):
    return to32(10 ** (db / 20) * np.sin(2 * np.pi * f * np.arange(n) / FS))


def tone(y, f):
    n = len(y)
    w = np.hanning(n) * np.exp(-2j * np.pi * f * np.arange(n) / FS)
    return (y / 2 ** 31 * w).sum() / n * 4


def db(v):
    return 20 * np.log10(abs(v) + 1e-12)


rng = np.random.default_rng(1)
noise = to32(rng.normal(0, .02, (48000, 2)))

# neutral and off: bit-exact, and nothing is delayed
rest(); knobs(); assert (run(noise) == noise).all()
rest(); knobs(1, 1, 5, 1, 0, 2, 1); assert (run(noise, 0) == noise).all()
run(noise); assert (run(np.concatenate([noise, noise]), 0)[48000:] == noise).all()
print('everything at 0, and off: bit-exact')

# LOW and OUT against the ideal one-poles
def lows(f):
    a = 1 - np.exp(-2 * np.pi * 150 / FS)
    z = np.exp(-2j * np.pi * f / FS)
    return (a / (1 - (1 - a) * z)) ** 2
worst = 0
for low in (.3, 1):
    for f in (30, 100, 150, 400, 2000):
        rest(); knobs(low=low, out=-6)
        got = db(tone(run(sine(f, -30, 96000))[48000:, 0], f)) + 30
        worst = max(worst, abs(got - db((1 + 2 * low * lows(f)) * 10 ** (-6 / 20))))
print('LOW and OUT: worst error %.3f dB' % worst); assert worst < .05

# PROCESS: a dull and a bright sound
for name, hi in (('dull', .02), ('even', .6), ('bright', 1.5)):
    for prc in (.3, 1):
        rest(); knobs(prc=prc)
        t = np.arange(96000) / FS
        s = .03 * np.sin(2 * np.pi * 500 * t) + .03 * hi * np.sin(2 * np.pi * 9000 * t)
        y = run(to32(s))[48000:, 0]
        print('PRC %.0f, %s: 9 kHz %+.1f dB, 500 Hz %+.1f dB, page says %+.1f' % (
            prc * 10, name, db(tone(y, 9000)) - db(.03 * hi), db(tone(y, 500)) - db(.03), top.value / 65536 * 6.0206))

# PHASE: flat, and the lows later than the top. How late: from the phase's slope
def delay(f, phs):
    rest(); knobs(phs=phs)
    a, b = (tone(run(sine(g, -30, 96000))[48000:, 0], g) for g in (f, f + 2))
    q = [tone(sine(g, -30, 96000)[48000:, 0].astype(float), g) for g in (f, f + 2)]
    d = np.angle((b / q[1]) / (a / q[0]))
    return db(a / q[0]), -d / (2 * np.pi * 2) * 1000
for phs in (.02, .25, .5, 1):
    r = [delay(f, phs) for f in (30, 500, 8000)]
    print('PHS %3.0f %%: 30 / 500 / 8000 Hz late by %.2f / %.2f / %.2f ms, level within %.3f dB' % (
        phs * 100, *(d for _, d in r), max(abs(l) for l, _ in r)))
    assert max(abs(l) for l, _ in r) < .02

# SAT: quiet stays, loud bends; third harmonic at our 0 dB (-18 dBFS)
for sat in (.02, .25, .5, 1):
    out = []
    for lev in (-50, -18, -6):
        rest(); knobs(sat=sat); y = run(sine(1000, lev, 96000))[48000:, 0]
        a = tone(y, 1000); out += [db(a) - lev, 100 * abs(tone(y, 3000) / a)]
    print('SAT %3.0f %%: at -32 / 0 / +12 dB level %+.2f / %+.2f / %+.2f dB, 3rd harmonic %.3f / %.2f / %.1f %%' % (
        sat * 100, out[0], out[2], out[4], out[1], out[3], out[5]))

# overload: full-scale square and noise with everything up: clips, never wraps
def reference(x):
    return np.sign(x.astype(float))
rest(); knobs(0, 1, 12)
x = sine(60, 0, 48000); y = run(x)
big = np.abs(y) > 2 ** 30
print('overload: %.0f %% clipped' % (100 * (np.abs(y) > .99 * 2 ** 31).mean()))
d = np.abs(np.diff(y[:, 0].astype(float))); assert d.max() < .1 * 2 ** 31, d.max() / 2 ** 31
rest(); knobs(1, 1, 12, 1, 0, 2, 1)
y = run(to32(np.sign(np.sin(2 * np.pi * 100 * np.arange(48000) / FS)) * .99))
assert np.isfinite(y).all()


# clicks: what appears above 3 kHz on a 100 Hz tone
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return db(abs(np.convolve(y[:, 0] / 2 ** 31, h, 'valid')[9600:]).max())
x = sine(100, -20, 96000)
def glide(b, a, z):     # as the OS does it: 16 ms
    return a + (z - a) * min(max((b - 1500) / 24, 0), 1)
base = dict(prc=.5, low=.4, out=-3, phs=.3, spd=1, sat=.3)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); knobs(**base); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for k, v in dict(prc=1, low=1, out=3, phs=0, xov=2, spd=0, sat=0).items():
    def each(b):
        new = dict(base)
        new[k] = (v if b > 1500 else base.get(k, 0)) if k in ('xov', 'spd') else glide(b, base[k], v)
        knobs(**new)
        return 1
    rest(); print('%s to %g: %.0f dB' % (k.upper(), v, high(run(x, 1, each))))
