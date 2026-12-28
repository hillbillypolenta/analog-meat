#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of the meters. Run it with run.py."""
import ctypes
import sys
import numpy as np

FS, REF = 48000, 0
lib = ctypes.CDLL(sys.argv[1])
class Meter(ctypes.Structure):
    _fields_ = [(n, ctypes.c_int32) for n in ('momentary', 'shortterm', 'integrated', 'range', 'loudest', 'both', 'left', 'right', 'seconds')] + [
        ('history', ctypes.c_int16 * 256), ('band', ctypes.c_int32 * 31), ('spectra', ctypes.c_int32), ('lost', ctypes.c_int32)]
M = Meter.in_dll(lib, 'meter'); ring = (ctypes.c_int32 * (64 * 128)).in_dll(lib, 'meter_ring')
into = ctypes.c_uint32.in_dll(lib, 'meter_in'); reset = ctypes.c_int32.in_dll(lib, 'meter_reset'); want = ctypes.c_int32.in_dll(lib, 'meter_spectrum')
dB = lambda v: v / 65536 * 6.0206
def play(x, spectrum=0):
    want.value = spectrum
    x = np.asarray(x); x = np.stack([x, x], 1) if x.ndim == 1 else x
    a = np.ascontiguousarray(np.clip(np.round(x * 10 ** (REF / 20) * 2 ** 31), -2 ** 31, 2 ** 31 - 1).astype(np.int32))
    for b in range(len(a) // 32):
        ctypes.memmove(ctypes.addressof(ring) + (into.value % 128) * 256, a.ctypes.data + b * 256, 256); into.value += 1; lib.meter_run()
def fresh(): reset.value = 1; play(np.zeros((32, 2)))
t = lambda s: np.arange(int(s * FS)) / FS
tone = lambda f, db, s: 10 ** (db / 20) * np.sin(2 * np.pi * f * t(s))
def ref(x):                             # BS.1770 done exactly, by FFT filtering
    n = len(x); f = np.fft.rfftfreq(2 * n, 1 / FS); z = np.exp(-2j * np.pi * f / FS)
    H = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z * z) / (1 - 1.69065929318241 * z + .73248077421585 * z * z) * (1 - 2 * z + z * z) / (1 - 1.99004745483398 * z + .99007225036621 * z * z)
    k = np.stack([np.fft.irfft(np.fft.rfft(x[:, c], 2 * n) * H, 2 * n)[:n] for c in (0, 1)], 1)
    e = (k[:n // 4800 * 4800] ** 2).reshape(-1, 4800, 2).mean(1).sum(1); lu = lambda v: -.691 + 10 * np.log10(v + 1e-12)
    m = np.convolve(e, np.ones(4) / 4)[3:len(e)]; g = m[lu(m) > -70]; g = g[lu(g) > lu(g.mean()) - 10]
    return lu(m[-1]), lu(e[-30:].mean()), lu(g.mean())

for f, lev in ((1000, -23), (1000, -33), (997, 0), (60, -10), (30, -10), (8000, -20), (1000, -60), (1000, -3)):
    fresh(); x = tone(f, lev, 5); play(x); w = ref(np.stack([x, x], 1))
    print('%5d Hz at %d dB: M %.2f S %.2f I %.2f, should be %.2f; true peak %.2f' % (f, lev, dB(M.momentary), dB(M.shortterm), dB(M.integrated), w[0], dB(M.loudest)))
    assert abs(dB(M.momentary) - w[0]) < .15 and abs(dB(M.integrated) - w[2]) < .2
# EBU Tech 3341's gating cases
for name, parts, want_i in (('3', ((-36, 10), (-23, 60), (-36, 10)), -23), ('4', ((-72, 10), (-36, 10), (-23, 60), (-36, 10), (-72, 10)), -23), ('5', ((-26, 20), (-20, 20.1), (-26, 20)), -23)):
    fresh(); play(np.concatenate([tone(1000, a, b) for a, b in parts])); print('EBU 3341 case %s: I %.2f, should be %d' % (name, dB(M.integrated), want_i)); assert abs(dB(M.integrated) - want_i) < .15
fresh(); x = 10 ** (3 / 20) * np.sin(2 * np.pi * FS / 4 * t(2) + np.pi / 4); play(x); print('and above full scale: %.2f, should be 3' % dB(M.loudest)); assert abs(dB(M.loudest) - 3) < .3
# EBU Tech 3342's loudness range cases, 20 s a step
for name, levels, want_r in (('1', (-20, -30), 10), ('2', (-20, -15), 5), ('3', (-40, -20), 20), ('4', (-50, -35, -20, -35, -50), 15)):
    fresh(); play(np.concatenate([tone(1000, a, 20) for a in levels])); print('EBU 3342 case %s: LRA %.2f, should be %d' % (name, dB(M.range), want_r)); assert abs(dB(M.range) - want_r) < 1
fresh(); x = 10 ** (-6 / 20) * np.sin(2 * np.pi * FS / 4 * t(2) + np.pi / 4); play(x); print('true peak between samples: %.2f, should be -6' % dB(M.loudest))
fresh(); a = tone(440, -10, 3); b = tone(660, -10, 3)
for name, x in (('mono', np.stack([a, a], 1)), ('wide', np.stack([a, b], 1)), ('opposite', np.stack([a, -a], 1))):
    play(x); print('correlation, %s: %+.2f' % (name, M.both / np.sqrt(float(M.left) * M.right + 1e-9)))
# spectrum: a sine reads its level in its band, pink noise reads flat
c = [1000 * 2 ** ((i - 17) / 3) for i in range(31)]
for f in (c[1], 50, 100, 450, c[14], c[15], 1000, 5000, c[29]):
    fresh(); play(tone(f, -12, .8), 1); v = np.array([dB(q) for q in M.band]); i = int(v.argmax()); n = np.sort(v)[-2]
    print('%5d Hz at -12: band %d Hz reads %.2f, next %.1f, 3 away %.0f' % (f, c[i], v[i], n, max(v[max(i - 3, 0)] if i > 2 else -99, v[i + 3] if i < 28 else -99)))
rng = np.random.default_rng(4); n = 2 ** 19; s = np.fft.rfft(rng.normal(size=(n, 2)), axis=0); s[1:] /= np.sqrt(np.arange(1, n // 2 + 1))[:, None]; s[0] = 0; x = np.fft.irfft(s, n, axis=0); x *= .1 / x.std()
fresh(); acc = []
for i in range(0, n - 4800, 4800): play(x[i:i + 4800], 1); acc.append([10 ** (dB(q) / 10) for q in M.band])
print('pink noise, bands against their mean:', np.round(10 * np.log10(np.mean(acc[5:], 0)) - np.mean(10 * np.log10(np.mean(acc[5:], 0))), 1).tolist())
