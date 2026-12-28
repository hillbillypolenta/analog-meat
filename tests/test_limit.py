#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of the limiter's audio part. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, FULL, REF = 48000, 0x7f00, -18.0618
lib = ctypes.CDLL(sys.argv[1])
P = np.zeros(120, np.int16)
GAIN, CEIL, REL, LOOK = range(85, 89)
gr = ctypes.c_int32.in_dll(lib, 'limit_gr')
DELAY = (24, 48, 96)


def knobs(gain=0, ceil=-6, rel=0, look=2):
    P[GAIN], P[CEIL] = round(gain / 12 * FULL), round((ceil + 12) / 12 * FULL)
    P[REL], P[LOOK] = rel * 256, look * 256


def run(x, on=1, each=None):
    a = np.ascontiguousarray(x, dtype=np.int32).copy()
    for b in range(len(a) // 32):
        e = each(b) if each else on
        lib.limit(P.ctypes.data_as(ctypes.c_void_p), ctypes.c_void_p(a.ctypes.data + b * 256), int(e))
    return a


def rest():
    run(np.zeros((9600, 2), np.int32), 0); gr.value = 0


def to32(s):
    s = np.asarray(s)
    if s.ndim == 1:
        s = np.stack([s, s], 1)
    return np.clip(np.round(s * 2 ** 31), -2 ** 31, 2 ** 31 - 1).astype(np.int32)


def db(v):
    return 20 * np.log10(np.abs(v) + 1e-12)


def ours(level):                        # dB on the box's scale -> amplitude
    return 10 ** ((level + REF) / 20)


def true_peak(y):                       # 16 times the rate, by FFT
    y = y.astype(float) / 2 ** 31
    n = len(y); f = np.fft.rfft(y, axis=0); big = np.zeros((8 * n + 1, 2), complex); big[:len(f)] = f
    return db(np.abs(np.fft.irfft(big, 16 * n, axis=0) * 16)[1600:-1600].max()) - REF


def tone(y, f):
    n = len(y); w = np.hanning(n) * np.exp(-2j * np.pi * f * np.arange(n) / FS)
    return (y / 2 ** 31 * w).sum() / n * 4


def kick(level, n=24000, click=.5):
    t = np.arange(n) / FS
    s = np.sin(2 * np.pi * (48 * t + 260 * .03 * (1 - np.exp(-t / .03)))) * np.exp(-t / .16) * (1 - np.exp(-t / .0004))
    s += click * np.random.default_rng(5).normal(0, .4, n) * np.exp(-t / .002)
    return s / np.abs(s).max() * ours(level)


def band(s):
    f = np.fft.rfft(s); f[np.fft.rfftfreq(len(s), 1 / FS) > 18000] = 0
    return np.fft.irfft(f, len(s))


rng = np.random.default_rng(1)
noise = to32(rng.normal(0, .005, (48000, 2)))

# off: bit-exact, no delay. On and quiet: the same sound, exactly as late as it says
knobs(); assert (run(noise, 0) == noise).all()
for look in range(3):
    rest(); knobs(look=look); y = run(noise); d = DELAY[look]
    e = np.abs(y[2000:].astype(np.int64) - noise[2000 - d:-d]).max(); assert e <= 8, e
    y = run(np.concatenate([noise, noise]), 0)[48000:]; assert (y == noise).all()
print('off: bit-exact; on and below the ceiling: only the delay, 0.5 / 1 / 2 ms')

# GAIN on a quiet tone
for g in (3, 6.8, 9.5, 12):
    rest(); knobs(g, 0); y = run(to32(ours(-40) * np.sin(2 * np.pi * 1000 * np.arange(48000) / FS)))[24000:, 0]
    e = db(tone(y, 1000)) - REF + 40 - g; assert abs(e) < .05, (g, e)

# steady tone, with GAIN
for ceil in (-12, -9, -6, 0):
    rest(); knobs(9, ceil); t = np.arange(96000) / FS
    a = min(ceil + 6, 15)
    y = run(to32(ours(a - 9) * np.sin(2 * np.pi * 1000 * t)))[48000:, 0]
    h = np.sqrt(sum(abs(tone(y, 1000 * k)) ** 2 for k in range(2, 9))) / abs(tone(y, 1000))
    print('CEIL %d, 1 kHz %+d dB in after GAIN 9: out %.2f dB, distortion %.3f %%, page %.1f dB' % (
        ceil, a, db(tone(y, 1000)) - REF, 100 * h, gr.value / 65536 * 6.0206))

# drums: peak and true peak out, how much was cut off, and what is left after the kick
for look in range(3):
    for name, s in (('kick', np.concatenate([kick(2)] * 4)),
                    ('kick, no click', np.concatenate([kick(2, click=0)] * 4)),
                    ('noise burst', np.concatenate([np.zeros(4800), rng.normal(0, .25, 48000) * ours(6)])),
                    ('noise to 18 kHz', np.concatenate([np.zeros(4800), band(rng.normal(0, .25, 48000)) * ours(6)])),
                    ('one sample', np.concatenate([np.zeros(24000), [ours(12)], np.zeros(24000 - 1)])),
                    ('square 5 kHz', np.concatenate([np.zeros(4800), ours(6) * np.sign(np.sin(2 * np.pi * 5000.3 * np.arange(43200) / FS))]))):
        s = np.concatenate([np.zeros(960), s]); s = np.concatenate([s, np.zeros(-len(s) % 32)])
        rest(); knobs(look=look); y = run(to32(s)); m = int(np.abs(y.astype(np.int64)).max())
        cut = (np.abs(y).max(1) >= m - 64).mean() * 100
        print('look %d, %s: true peak %.2f in, %.2f out; peak %.2f; %.3f %% of samples cut; most reduction %.1f' % (
            look, name, true_peak(to32(s)), true_peak(y), db(m / 2 ** 31) - REF, cut, gr.value / 65536 * 6.0206))
        assert db(m / 2 ** 31) - REF < -5.99

# release: a kick above a quiet tone; the tone's level later
for rel in range(6):
    t = np.arange(96000) / FS
    burst = np.where((t > .5) & (t < .505), ours(0) * np.sin(2 * np.pi * 200 * t), 0)
    long = np.where((t > .5) & (t < 1), ours(0) * np.sin(2 * np.pi * 200 * t), 0)
    out = []
    for s, end in ((burst, .505), (long, 1.)):
        rest(); knobs(rel=rel, look=1); probe = np.full(96000, ours(-40)); y = run(to32(np.stack([s + probe, s + probe], 1)))
        g = db(y[:, 0] / 2 ** 31 / ours(-40)); after = int((end + .006) * FS)
        k = np.argmax(g[after:] > -1.) if (g[after:] > -1.).any() else -1
        out.append(k / 48)
    print('REL %d: back to within 1 dB %.0f ms after a 5 ms burst, %.0f ms after half a second' % (rel, *out))

# low notes: what the gain's ripple does to them
for f in (50, 100):
    for rel in (0, 1, 3, 5):
        rest(); knobs(rel=rel, look=2); y = run(to32(ours(0) * np.sin(2 * np.pi * f * np.arange(192000) / FS)))[144000:, 0]
        h = np.sqrt(sum(abs(tone(y, f * k)) ** 2 for k in range(2, 12))) / abs(tone(y, f))
        print('%d Hz, 6 dB over, REL %d: distortion %.2f %%' % (f, rel, 100 * h))

# overload: never wraps, never passes the ceiling
rest(); knobs(12, 0, 1, 0)
y = run(to32(np.sign(np.sin(2 * np.pi * 100 * np.arange(48000) / FS)) * .9999)); print('overload peak %.2f dB' % (db(np.abs(y[960:].astype(float)).max() / 2 ** 31) - REF))

# clicks: what appears above 3 kHz on a 100 Hz tone when something changes
def high(y):
    f = np.sinc(np.arange(-256, 257) * 6000 / FS) * np.blackman(513); f /= f.sum()
    h = -f; h[256] += 1
    return db(abs(np.convolve(y[:, 0] / 2 ** 31, h, 'valid')[9600:]).max()) - REF
x = to32(ours(-2) * np.sin(2 * np.pi * 100 * np.arange(96000) / FS))
def glide(b, a, z):
    return a + (z - a) * min(max((b - 1500) / 24, 0), 1)
base = dict(gain=2, ceil=-6, rel=0, look=2)
rest(); knobs(**base); print('steady: %.0f dB' % high(run(x)))
rest(); knobs(**base); print('off and on: %.0f dB' % high(run(x, 1, lambda b: b < 1000 or b > 2000)))
for k, v in dict(gain=12, ceil=-12, rel=1, look=0).items():
    def each(b):
        new = dict(base); new[k] = (v if b > 1500 else base[k]) if k in ('rel', 'look') else glide(b, base[k], v)
        knobs(**new); return 1
    rest(); print('%s to %g: %.0f dB' % (k.upper(), v, high(run(x, 1, each))))
