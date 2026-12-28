#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Christmas ham for the boot animation, drawn from curves: our own artwork.
Run it to write splash_art.h, and docs/images/ham.svg for the web page; with
--plain, splash_art.h without the words.

leg() gives two bitmaps, picture and mask, [y][x] with y = 0 at the top.
`fizz` (0 to 1) is how much of the skin's shading is still noise."""
import math
import os
import random
import sys

W, H = 78, 46
PITCH = 14                                      # of the scoring
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))


def grid(f):
    return [[bool(f(x, y)) for x in range(W)] for y in range(H)]


def edge(a):                                    # the pixels of a shape that touch its outside
    def at(x, y):
        return 0 <= x < W and 0 <= y < H and a[y][x]
    return grid(lambda x, y: a[y][x] and not (at(x - 1, y) and at(x + 1, y) and at(x, y - 1) and at(x, y + 1)))


def grow(a):
    def at(x, y):
        return 0 <= x < W and 0 <= y < H and a[y][x]
    return grid(lambda x, y: any(at(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)))


TILT = math.radians(-17)                        # the bone at the upper left
MIDDLE, HALF = (41, 21), 17                     # of the ham, and half its width
PLATE = (38.5, 38.5, 38, 6)                     # centre and radii


def turn(x, y):                                 # along the ham, and across it
    x, y = x - MIDDLE[0], y - MIDDLE[1]
    return (x * math.cos(TILT) - y * math.sin(TILT), x * math.sin(TILT) + y * math.cos(TILT))


def meat(x, y):                                 # u, and v as a part of the half width there
    u, v = turn(x, y)
    s = (u + 27) / 54
    if not 0 < s < 1:
        return None
    r = max(HALF * math.sin(math.pi * s ** 1.25) ** .62, 5 if s < .3 else 0)
    return (u, v / r) if abs(v) <= r else None


def bone_at(x, y):
    u, v = turn(x, y)
    return -34 < u < -20 and abs(v) <= 2.4 or math.hypot(u + 34.5, abs(v) - 3) <= 3.4


def leg(fizz=0, seed=0):
    rng = random.Random(seed)
    body = grid(meat)
    near = grow(body)
    bone = grid(lambda x, y: bone_at(x, y) and not near[y][x])
    ham = grow(grid(lambda x, y: body[y][x] or bone[y][x]))
    plate = grid(lambda x, y: math.hypot((x - PLATE[0]) / PLATE[2], (y - PLATE[1]) / PLATE[3]) <= 1)
    lip = grid(lambda x, y: math.hypot((x - PLATE[0]) / (PLATE[2] - 5), (y - PLATE[1] + 1) / (PLATE[3] - 2.5)) <= 1)
    rim, plate_rim, lip_rim = edge(body), edge(plate), edge(lip)
    inner = edge(grid(lambda x, y: body[y][x] and not rim[y][x]))

    def skin(x, y):                             # light from above; scored in diamonds, a clove in each
        u, v = meat(x, y)
        if u > -17:
            a, b = (x + y) % PITCH, (x - y) % PITCH
            if a < 2 or b < 2:
                return False
            if 6 <= a <= 8 and 6 <= b <= 8:
                return False
        shade = 1.12 - .85 * max(v + .1, 0) - max(u - 14, 0) / 40
        if fizz and rng.random() < fizz:
            return rng.random() < .35
        return shade > .72 or shade * 16 > BAYER[y & 3][x & 3] + .5

    def picture(x, y):
        if body[y][x]:
            return rim[y][x] or not inner[y][x] and skin(x, y)
        if ham[y][x]:
            return bone[y][x]
        return plate_rim[y][x] or lip_rim[y][x]
    whole = grid(lambda x, y: ham[y][x] or plate[y][x])
    return grid(picture), grow(whole)


WORDS, ROOM = 'ANALOG MEAT', 12                 # below the leg, 5 by 7 pixels a letter
FONT = {'A': '0e11111f111111', 'E': '1f10101e10101f', 'G': '0f10101713110f', 'L': '1010101010101f',
        'M': '111b1515111111', 'N': '11191513111111', 'O': '0e11111111110e', 'T': '1f040404040404',
        ' ': '00' * 7}
RISING = 4                                      # pictures with shimmering skin, in turn
SETTLING = (.65, .5, .4, .3, .2, .1, 0)         # and then one each


def words(picture, mask, shown):
    picture += [[False] * W for _ in range(ROOM)]
    mask += [[shown and y > 3] * W for y in range(ROOM)]
    left = (W - 6 * len(WORDS) + 1) // 2
    for i, c in enumerate(WORDS if shown else ''):
        for y, row in enumerate(bytes.fromhex(FONT[c])):
            for x in range(5):
                picture[H + 5 + y][left + 6 * i + x] = bool(row >> (4 - x) & 1)


def pack(rows):
    """The OS's bitmaps: column by column, 32 pixels a word, the bottom one in the highest bit."""
    h = len(rows)
    n = (h + 31) // 32
    out = []
    for x in range(W):
        v = sum(1 << (32 * n - 1 - y) for y in range(h) if rows[h - 1 - y][x])
        out += [v >> 32 * (n - 1 - i) & 0xffffffff for i in range(n)]
    return out


def svg(rows):
    runs = []
    for y, row in enumerate(rows):
        x = 0
        while x < W:
            n = 0
            while x + n < W and row[x + n]:
                n += 1
            if n:
                runs.append('M%d %dh%dv1h-%dz' % (x, y, n, n))
            x += n + 1
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" shape-rendering="crispEdges">'
            '<path fill="#fff" d="%s"/></svg>\n' % (W, len(rows), ''.join(runs)))


def main():
    plain = '--plain' in sys.argv
    pictures, masks = [], []
    for i, fizz in enumerate([.75] * RISING + list(SETTLING)):
        p, m = leg(fizz, i)
        if not plain:
            words(p, m, i >= RISING)
        pictures.append(pack(p))
        if pack(m) not in masks:
            masks.append(pack(m))
    high = H if plain else H + ROOM

    def table(name, lists):
        body = ',\n'.join('  { ' + ', '.join('%#x' % v for v in a) + ' }' for a in lists)
        return 'static const uint32_t %s[%d][%d] = {\n%s\n};\n' % (name, len(lists), len(lists[0]), body)
    here = os.path.dirname(os.path.abspath(__file__))
    if not plain:
        with open(os.path.join(here, '..', 'docs', 'images', 'ham.svg'), 'w') as f:
            f.write(svg(p))
    with open(os.path.join(here, 'splash_art.h'), 'w') as f:
        f.write('/* SPDX-License-Identifier: GPL-2.0-or-later */\n/* Written by splash_art.py. */\n'
                'enum { WIDE = %d, HIGH = %d, WORDS = %d, RISING = %d, SETTLING = %d };\n'
                % (W, high, (high + 31) // 32, RISING, len(SETTLING)))
        f.write(table('pictures', pictures) + table('masks', masks))


if __name__ == '__main__':
    main()
