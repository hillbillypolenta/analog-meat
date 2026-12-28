#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes meter_tables.h: sine, decimation filter, K-weighting, band edges."""
import math
import os

FS, N = 48000, 1024
q31 = lambda v: max(-2 ** 31, min(2 ** 31 - 1, round(v * 2 ** 31)))


def rows(v, fmt='%d'):
    v = [fmt % x for x in v]
    return ''.join('    ' + ', '.join(v[i:i + 8]) + ',\n' for i in range(0, len(v), 8))


out = ['/* SPDX-License-Identifier: GPL-2.0-or-later */\n/* Made by meter_tables.py. */\n']
out.append('/* half of cos and -sin of 2 pi i / 1024, Q31 */\nstatic const int32_t meter_turn[1024] = {\n%s};\n'
           % rows([q31(v / 2) for i in range(512) for v in (math.cos(2 * math.pi * i / 1024), -math.sin(2 * math.pi * i / 1024))]))

# 48 kHz -> 6 kHz: 32 taps, half of them; flat to 700 Hz, 60 dB down from 5.4 kHz
taps = [(lambda t: (math.sin(2 * math.pi * 2600 * t) / (math.pi * t)))((i - 15.5) / FS) / FS
        * (.42 + .5 * math.cos(2 * math.pi * (i - 15.5) / 32) + .08 * math.cos(4 * math.pi * (i - 15.5) / 32))
        for i in range(32)]
total = sum(taps)
out.append('static const int32_t meter_taps[16] = {\n%s};\n' % rows([q31(t / total) for t in taps[:16]]))
# 6 kHz -> 3 kHz: 24 taps, half of them; flat to 700 Hz, 60 dB down from 2.3 kHz
taps = [math.sin(2 * math.pi * .25 * (i - 11.5)) / (math.pi * (i - 11.5))
        * (.42 + .5 * math.cos(2 * math.pi * (i - 11.5) / 24) + .08 * math.cos(4 * math.pi * (i - 11.5) / 24))
        for i in range(24)]
total = sum(taps)
out.append('static const int32_t meter_taps2[12] = {\n%s};\n' % rows([q31(t / total) for t in taps[:12]]))
# Hann's window, half
out.append('static const int32_t meter_window[513] = {\n%s};\n' % rows([q31(math.sin(math.pi * i / 1024) ** 2) for i in range(513)]))

# ITU-R BS.1770's two filters at 48 kHz as state-variable filters: g, k, the mix; Q28
q28 = lambda v: round(v * 2 ** 28)


def band(name, f, q, m):
    g, k = math.tan(math.pi * f / FS), 1 / q
    a1 = 1 / (1 + g * (g + k))
    out.append('#define %s { { %d, %d, %d, %d, %d }, %d, %d, %d, { { 0, 0 }, { 0, 0 } }, 1 }\n' % (
        (name, q28(g), q28(k)) + tuple(map(q28, m)) + (q31(a1), q31(g * a1), q31(g * g * a1))))
    return 1 + g * k + g * g


k = 1 / .7071752369554196
vh = 10 ** (3.999843853973347 / 20)
vb = vh ** .4996667741545416
band('K_SHELF', 1681.974450955533, .7071752369554196, (vh, (vb - vh) * k, 1 - vh))
k = 1 / .5003270373238773
extra = band('K_HIGHPASS', 38.13547087602444, .5003270373238773, (1, -k, -1))
out.append('/* what BS.1770\'s second filter has over ours, and its -0.691, as log2 of power, Q16 */\n#define K_OFFSET %d\n'
           % round((-.691 / 10 * math.log2(10) + 2 * math.log2(extra)) * 65536))


def edges(name, count, centre, half):
    """Each band's lower and upper edge in FFT bins, Q8; below 600 Hz in the slow
    FFT (3 kHz), which is marked by the top bit."""
    v = []
    for i in range(count):
        c = centre(i)
        rate = 3000 if c < 600 else FS
        for e in (c * 2 ** -half, c * 2 ** half):
            v.append(min(round(e / rate * N * 256), N // 2 * 256 - 1) | (0x80000000 if rate == 3000 else 0))
    out.append('static const uint32_t %s[%d] = {\n%s};\n' % (name, 2 * count, rows(v, '%#x')))


edges('meter_bars', 31, lambda i: 1000 * 2 ** ((i - 17) / 3), 1 / 6)
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, 'meter_tables.h'), 'w').write(''.join(out))
