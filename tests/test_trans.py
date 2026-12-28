#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of the transient shaper's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL, MID, REF = 48000, 0x7f00, 0x4000, -18.0618
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
up, down = (ctypes.c_int32.in_dll(lib, 'trans_' + n) for n in ('up', 'down'))
rng = np.random.default_rng(1)


def knobs(atk=0, sus=0, out=0, mix=100):
    for w, v in ((68, atk / 100), (69, sus / 100), (70, out / 12)):
        P[w] = MID + round(v * (MID if v < 0 else FULL - MID))
    P[71] = round(mix / 100 * FULL)


def run(x, on=1, each=None):
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.trans(P.ctypes.data_as(ctypes.c_void_p), ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((96000, 2), np.int32), 0); up.value = down.value = 0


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


noise = to32(rng.normal(0, .02, (48000, 2)))
rest(); knobs(); assert (run(noise) == noise).all()
rest(); knobs(100, 100, 6); assert (run(noise, 0) == noise).all()
rest(); knobs(100, 100, 0, 0); assert (run(noise) == noise).all()
rest(); knobs(80, 50, 3); run(noise); assert (run(np.concatenate([noise, noise]), 0)[48000:] == noise).all()
print('all at 0, MIX 0, and off: bit-exact')

# what a kick gets, over a quiet bed, at three volumes
bed = rng.normal(0, .3, 96000)
loop = np.concatenate([hit()] * 4) + ours(0) / ours(0) * 10 ** (-24 / 20) * bed
def gains(vol, **k):
    x = to32(loop * ours(vol)); rest(); knobs(**k); y = run(x)
    r = lambda a, ms0, ms1: np.sqrt((a[72000 + int(48 * ms0):72000 + int(48 * ms1)].astype(float) ** 2).mean())
    return [db(r(y, *w) / r(x, *w)) for w in ((0, .5), (.5, 2), (2, 10), (10, 30), (60, 120), (200, 300), (400, 490))]
print('gain at 0-0.5 / 0.5-2 / 2-10 / 10-30 / 60-120 / 200-300 / 400-490 ms after a kick, dB')
for k in (dict(atk=100), dict(atk=50), dict(atk=-100), dict(sus=100), dict(sus=50), dict(sus=-100), dict(atk=60, sus=-60)):
    for vol in (0, -20) if abs(sum(k.values())) == 100 else (0,):
        print(k, 'at %d dB:' % vol, np.round(gains(vol, **k), 1).tolist())

# steady low notes and chords: left alone
for f in (35, 45, 60, 100, 1000):
    t = np.arange(192000) / FS; x = to32(ours(-6) * np.sin(2 * np.pi * f * t))
    rest(); knobs(100, 100); y = run(x)[144000:, 0]
    h = np.sqrt(sum(abs(tone(y, f * k)) ** 2 for k in range(2, 12))) / abs(tone(y, f))
    print('%d Hz steady: level %+.2f dB, distortion %.3f %%' % (f, db(tone(y, f) / ours(-6)), 100 * h))
# a dying low note: how rough SUSTAIN makes it
for f in (45, 80):
    t = np.arange(48000) / FS; s = ours(0) * np.sin(2 * np.pi * f * t) * np.exp(-t / .4)
    rest(); knobs(0, 100); y = run(to32(s))[:, 0] / 2 ** 31
    good = np.abs(s) > ours(-50); g = np.where(good, y / np.where(good, s, 1), np.nan)
    g = db(g[4800:33600]); seg = g[~np.isnan(g)]; k = np.polyfit(np.arange(len(seg)), seg, 3)
    print('%d Hz dying: SUSTAIN gain ripple %.2f dB rms' % (f, np.std(seg - np.polyval(k, np.arange(len(seg))))))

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
def gain_of(names, vol=0, **k):         # the shaper's gain by the sample
    s = sum(parts[p] for p in names) * 10 ** (vol / 20); s = np.concatenate([s, s]); s = np.concatenate([s, np.zeros(-len(s) % 32)])
    probe = 2 ** 25                     # a steady offset would be heard by the detector: so divide instead
    x = to32(s); rest(); knobs(**k); y = run(x)[:, 0].astype(float); x = x[:, 0].astype(float)
    ok = np.abs(x) > 2 ** 16; g = np.interp(np.arange(len(x)), np.flatnonzero(ok), db(y[ok] / x[ok])); return g[len(g) // 2:]
def fast(g):                            # what changes quicker than 20 ms: heard as roughness
    w = np.hanning(1921); w /= w.sum(); return np.std((g - np.convolve(g, w, 'same'))[2000:-2000])
everything = list(parts)
for k in (dict(atk=50), dict(atk=100), dict(atk=-100), dict(sus=50), dict(sus=100), dict(sus=-100)):
    g = gain_of(everything, **k); at = lambda step, a, b: np.mean([g[i * sixteenth + a * 48:i * sixteenth + b * 48].mean() for i in range(1, 63) if i % 8 == step])
    print('whole mix', k, ': 2-10 ms into kick %+.1f, snare %+.1f, hat %+.1f; 60-100 ms after kick %+.1f, snare %+.1f; range %.1f to %.1f' % (at(0, 2, 10), at(4, 2, 10), at(2, 2, 10), at(0, 60, 100), at(4, 60, 100), *np.percentile(g, (1, 99))))
for names in (['chords'], ['bass', 'chords'], ['bass', 'chords', 'melody'], ['kick', 'bass', 'chords', 'melody'], everything):
    a, b = gain_of(names, atk=100), gain_of(names, sus=100)
    print('%-35s ATTACK 100: median %+.1f, 95 %% under %.1f, quick changes %.2f dB; SUSTAIN 100: median %+.1f, 95 %% under %.1f, quick %.2f' % (
        '+'.join(names), np.median(a), np.percentile(a, 95), fast(a), np.median(b), np.percentile(b, 95), fast(b)))

# everything up: clips, never wraps
x = to32(np.concatenate([hit(), hit()])); rest(); knobs(100, 100, 12); y = run(x)
big = np.abs(x) > 2 ** 24; assert (np.sign(y[big]) == np.sign(x[big])).all(); print('overload: clips cleanly')

# switched on in the middle of a steady sound: that is no hit
x = to32(ours(-6) * np.sin(2 * np.pi * 50 * np.arange(48000) / FS)); rest(); knobs(100, 100); run(x, 1, lambda b: b >= 500)
print('switched on in a steady sound: up %.1f, down %.1f dB' % (up.value / 65536 * 6.02, down.value / 65536 * 6.02)); assert up.value < 6553

# clicks: what appears above 3 kHz on a 100 Hz tone when something changes
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return db(abs(np.convolve(y[:, 0] / 2 ** 31, h, 'valid')[9600:]).max()) - REF
t = np.arange(96000) / FS; x = to32(ours(-6) * np.sin(2 * np.pi * 100 * t) * (1 + .5 * np.sin(2 * np.pi * 2 * t)))
base = dict(atk=60, sus=60, out=-3, mix=100)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for k, v in (('atk', -100), ('sus', -100), ('out', 12), ('mix', 0)):
    def each(b):
        new = dict(base); new[k] = base[k] + (v - base[k]) * min(max((b - 1500) / 24, 0), 1); knobs(**new); return 1
    rest(); print('%s to %d: %.0f dB' % (k.upper(), v, high(run(x, 1, each))))
