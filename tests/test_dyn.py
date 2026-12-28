#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of the dynamic EQ's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL, MID, REF = 48000, 0x7f00, 0x4000, -18.0618
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
rng = np.random.default_rng(1)


def knobs(hz=3000, octaves=1, thr=-60, rng_=-12, speed=2):
    pos = np.log(hz / 20) / np.log(1000) * 255
    P[72] = np.clip(round((pos - 15) / 232 * FULL), 0, FULL)
    o = np.log2(octaves); P[73] = MID + round(o / 2 * (MID if o < 0 else FULL - MID))
    P[74] = round(FULL * (1 + thr / 60)); v = rng_ / 12; P[75] = MID + round(v * (MID if v < 0 else FULL - MID)); P[76] = speed << 8


def run(x, on=1, each=None):
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.dyn(P.ctypes.data_as(ctypes.c_void_p), ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((96000, 2), np.int32), 0)


def to32(s):
    s = np.asarray(s)
    if s.ndim == 1:
        s = np.stack([s, s], 1)
    return np.clip(np.round(s * 2 ** 31), -2 ** 31, 2 ** 31 - 1).astype(np.int32)


def ours(level):
    return 10 ** ((level + REF) / 20)


def db(v):
    return 20 * np.log10(np.abs(v) + 1e-12)


def tone(y, f):
    n = len(y); w = np.hanning(n) * np.exp(-2j * np.pi * f * np.arange(n) / FS)
    return (y / 2 ** 31 * w).sum() / n * 4


def hit(n=24000, f=50, tau=.16, click=.4):
    t = np.arange(n) / FS
    s = np.sin(2 * np.pi * (f * t + 260 * .03 * (1 - np.exp(-t / .03)))) * np.exp(-t / tau) * (1 - np.exp(-t / .0004))
    s += click * np.random.default_rng(5).normal(0, .4, n) * np.exp(-t / .002)
    return s / np.abs(s).max()


def sine(f, level, n=48000):
    return ours(level) * np.sin(2 * np.pi * f * np.arange(n) / FS)


noise = to32(rng.normal(0, .02, (48000, 2)))
rest(); knobs(rng_=0); assert (run(noise) == noise).all()
rest(); knobs(); assert (run(noise, 0) == noise).all()
rest(); knobs(thr=0); assert (run(noise) == noise).all()
rest(); knobs(); run(noise); assert (run(np.concatenate([noise] * 3), 0)[96000:] == noise).all()
print('RANGE 0, below THR, and off: bit-exact')

# level in the band against THR
print('1 kHz, THR -30, RANGE -12: in -> gain', end='')
for lev in (-40, -33, -30, -27, -24, -18, -12, 0, 10):
    x = to32(sine(1000, lev)); rest(); knobs(1000, 1, -30); y = run(x)
    g = db(tone(y[24000:, 0], 1000) / ours(lev)); print('  %d: %.2f' % (lev, g), end='')
print()

# the filter's shape at full RANGE: a loud tone at FREQ holds the gain, a quiet one probes
for hz, o in ((60, 1), (1000, .25), (1000, 1), (1000, 4), (12000, 1)):
    for amount in (-12, 12):
        out = []
        for ratio in (2 ** -(1.5 * o), 2 ** (-o / 2), 1, 2 ** (o / 2), 2 ** (1.5 * o)):
            f = hz * ratio
            if f > 20000: out.append(np.nan); continue
            s = sine(hz, -6, 96000); q = sine(f * 1.003, -46, 96000)
            rest(); knobs(hz, o, -60, amount); a = run(to32(s + q))[48000:, 0]; rest(); knobs(hz, o, -60, amount); b = run(to32(s))[48000:, 0]
            out.append(db(tone(a.astype(float) - b, f * 1.003) / ours(-46)))
        print('%5d Hz, %.2f octaves, RANGE %+d: at -1.5/-0.5/0/+0.5/+1.5 widths' % (hz, o, amount), np.round(out, 1).tolist())

# distortion on steady tones, and detector accuracy, at every speed
for hz in (35, 60, 100, 300, 1000, 8000):
    out = []
    for speed in range(5):
        x = to32(sine(hz, -10, 192000)); rest(); knobs(hz, 1, -20, -12, speed); y = run(x)[144000:, 0]
        h = np.sqrt(sum(abs(tone(y, hz * k)) ** 2 for k in range(2, 12) if hz * k < 23000)) / abs(tone(y, hz))
        out.append('%.2f dB %.3f%%' % (db(tone(y, hz) / ours(-10)), 100 * h))
    print('%d Hz, 10 dB above THR, speeds 1-5:' % hz, out)

# attack and release
for speed in range(5):
    s = np.concatenate([sine(3000, -50, 24000), sine(3000, 0, 48000), sine(3000, -50, 96000)]); x = to32(s)
    g, read = [], ctypes.c_int32.in_dll(lib, 'dyn_gain')
    rest(); knobs(3000, 1, -30, -12, speed); run(x, 1, lambda b: g.append(read.value) or 1); g = np.array(g[1:]) / 65536 * 6.0206
    up, back = np.argmax(g[750:] < -.632 * 12) / 1.5, np.argmax(g[2250:] > -.368 * 12) / 1.5
    print('speed %d: 63 %% of the way after %.1f ms, 63 %% back after %.0f ms' % (speed + 1, up, back))

# a whole mix: four bars at 124 bpm of kick, snare, hats, bass, chords and melody
def mix():
    n = round(FS * 60 / 124 / 4); total = 64 * n; g = np.random.default_rng(9)
    part = {k: np.zeros(total + FS) for k in ('kick', 'snare', 'hats', 'bass', 'chords', 'melody')}
    def put(k, at, s): part[k][at:at + len(s)] += s
    def saw(f, m, top): t = np.arange(m) / FS; return sum(np.sin(2 * np.pi * f * h * t + h) / h * np.exp(-(f * h / top) ** 2) for h in range(1, 40) if f * h < 16000)
    t = np.arange(FS // 5) / FS
    for i in range(64):
        if i % 4 == 0: put('kick', i * n, hit())
        if i % 8 == 4: put('snare', i * n, (.7 * g.normal(0, .5, len(t)) + .6 * np.sin(2 * np.pi * 190 * t)) * np.exp(-t / .06))
        put('hats', i * n, (1 if i % 4 == 2 else .5) * np.diff(g.normal(0, .35, len(t) + 1)) * np.exp(-t / (.05 if i % 4 == 2 else .015)))
        if i % 4: m = round(n * .8); put('bass', i * n, saw((55, 55, 65.4, 49)[i // 16], m, 500) * np.minimum(1, np.minimum(np.arange(m), np.arange(m)[::-1]) / 200))
        if i % 3 == 0: m = 3 * n; k = np.arange(m) / FS; put('melody', i * n, saw((440, 523, 659, 587, 784)[i // 3 % 5], m, 4000) * np.exp(-k / .15) * np.minimum(1, k / .002))
    for i in range(4):
        m = 16 * n; edge = np.minimum(1, np.minimum(np.arange(m), np.arange(m)[::-1]) / 2400)
        for f in ((220, 261.6, 329.6), (220, 261.6, 349.2), (196, 261.6, 329.6), (196, 246.9, 293.7))[i]:
            put('chords', i * m, sum(saw(f * d, m, 2500) for d in (.997, 1.003)) * edge)
    for k, v in dict(kick=0, snare=-4, hats=-16, bass=-8, chords=-17, melody=-13).items():
        part[k] = part[k][:total] / np.abs(part[k]).max() * ours(-3 + v)
    return part, n
parts, sixteenth = mix()
parts, sixteenth = mix()
full = sum(parts.values()); full = np.concatenate([full, full]); full = np.concatenate([full, np.zeros(-len(full) % 32)])
def spec(a):                            # third-octave levels
    f = np.fft.rfftfreq(len(a), 1 / FS); p = abs(np.fft.rfft(a)) ** 2
    return {c: 10 * np.log10(p[(f > c / 1.122) & (f < c * 1.122)].sum() + 1e-9) for c in (50, 100, 200, 400, 1000, 2500, 5000, 10000)}
x = to32(full)
for what, k in (('kick boom, 55 Hz', dict(hz=55, octaves=1, thr=-12, rng_=-6)), ('snare and melody, 3 kHz', dict(hz=3000, octaves=1.5, thr=-36, rng_=-6)),
                ('hats, 9 kHz', dict(hz=9000, octaves=2, thr=-48, rng_=-6)), ('3 kHz up', dict(hz=3000, octaves=1.5, thr=-36, rng_=6))):
    gains = []; g = ctypes.c_int32.in_dll(lib, 'dyn_gain'); lv = ctypes.c_int32.in_dll(lib, 'dyn_level')
    def each(b): gains.append((g.value, lv.value)); lv.value = -10 ** 7; return 1
    rest(); knobs(**k); y = run(x, 1, each); a, b = spec(x[:, 0] / 2 ** 31), spec(y[:, 0] / 2 ** 31)
    q = np.array(gains) / 65536 * 6.0206; print('whole mix, %s: gain 5/50/95 %% %s dB, band level %s; change by third octave' % (what, np.round(np.percentile(q[:, 0], (5, 50, 95)), 1), np.round(np.percentile(q[9:, 1], (5, 50, 95)), 0)), {c: round(float(b[c] - a[c]), 1) for c in a})

# everything up: clips, never wraps
x = to32(np.concatenate([hit(), hit()]))
for hz in (30, 55, 200, 3000, 16000):
    for o in (.25, 1, 4):
        rest(); knobs(hz, o, -60, 12, 0); y = run(x); far = np.abs(y.astype(float) - x).max() / 2 ** 31
        jump = np.abs(np.diff(y[:, 0].astype(float))).max() / 2 ** 31; assert jump < 1.5, (hz, o, jump)
print('overload: clips cleanly')

# clicks: what appears above 3 kHz on a 100 Hz tone when something changes
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return db(abs(np.convolve(y[:, 0] / 2 ** 31, h, 'valid')[9600:]).max()) - REF
t = np.arange(96000) / FS; x = to32(ours(-6) * np.sin(2 * np.pi * 100 * t) * (1 + .5 * np.sin(2 * np.pi * 2 * t)))
base = dict(hz=100, octaves=1, thr=-30, rng_=-12, speed=2)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for k, v in (('hz', 1000), ('octaves', .25), ('thr', 0), ('rng_', 12), ('speed', 0)):
    def each(b):
        new = dict(base); new[k] = base[k] + (v - base[k]) * min(max((b - 1500) / 24, 0), 1); new['speed'] = round(new['speed']); knobs(**new); return 1
    rest(); print('%s to %s: %.0f dB' % (k, v, high(run(x, 1, each))))
