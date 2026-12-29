#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Analog Meat from your own copy of Elektron's Analog Heat +FX OS 1.02.

    build.py --tool elektron-firmware-tool --stock Analog-Heat+FX_OS1.02.syx --out analog-meat.syx

It replaces seven stock effects with new ones, adds the spectrum and loudness
screens, a load meter (tools/healthlog.py reads it over USB) and a boot
animation. Only the MAIN OS section changes: the FPGA image, bootstrap, updater
and version number stay as they are, and the script unpacks its own result to
confirm that.

This script and prebuilt/ hold no Elektron code beyond the few bytes that are
checked before they are replaced. prebuilt/ is src/ already compiled, so no
compiler is needed. After editing src/, add --assemble (needs m68k-linux-gnu
gcc and binutils).

For development: --empty builds the scaffold alone, five empty slots; --keep-fx
is the stock OS plus the load meter; --trap and --test-effect are test builds.
"""
import argparse
import base64
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, KEPT = os.path.join(HERE, 'src'), os.path.join(HERE, 'prebuilt')
STOCK_SYX = '85abe773c9e2284cd1b2aaaf1f599ec0f800f56f4b34127214fe998f1a2cfe63'
LOAD = 0x40000400

# Code only the removed effects used. The scaffold goes at SCAFFOLD; the rest
# is room for new effects.
FREE = [(0x40015CA8, 0x4001602E), (0x40016264, 0x400168BC),
        (0x40016ACC, 0x40016B64), (0x40016B66, 0x400170E6),
        (0x400175F8, 0x4001788A), (0x400178AC, 0x40017A94),
        (0x40017D4A, 0x4001816E), (0x40018692, 0x40018BEA)]
# The stock compressor, which GLUE replaces. (Its 50 KB table at 0x40113c28 is
# unused then too.)
COMPRESSOR = (0x4001716C, 0x400175D2)
# The noise recording that only warble played: 240,000 bytes, 5 s at 48 kHz.
# New effects, their screens and tables go here.
NOISE = (0x4014479C, 0x4017F11C)
SCAFFOLD = 0x40016264
SCAFFOLD_END = 0x400168BC

# The load meter goes in zeros that only pad the image, in stock too.
HEALTH = (0x402057C4, 0x40206000)

# slot number: (effect id it replaces, FLOW position in the default chain,
#               parameter ids, index of its first 16-bit word in `params`)
SLOTS = {1: (3, 'BITS', range(84, 88), 68), 2: (6, 'WARB', range(117, 125), 101),
         3: (2, 'CHO', range(88, 93), 72), 4: (0, 'DEL', range(93, 101), 77),
         5: (1, 'REV', range(101, 109), 85)}

DISPATCH = 0x40017ABE           # signed 16-bit offsets from here, by effect id
FLOW_NAMES = 0x400F68B0         # char *[8], by effect id
RTS, NOP, ILLEGAL = b'\x4e\x75', b'\x4e\x71', b'\x4a\xfc'


CFLAGS = ['-mcpu=54418', '-O2', '-Wall', '-Wextra', '-ffreestanding', '-fno-pic',
          '-fomit-frame-pointer']
# Variables (.bss) are part of the image too, as zeros.
LINK = '''SECTIONS {
  .text %#x : { "%s"(.text) }
  .fx %#x : { *(.fx) *(.text .text.* .rodata .rodata.* .data .data.* .bss .bss.* COMMON) BYTE(0) }
  /DISCARD/ : { *(.comment .note.*) }
}'''


# The new effects: by the effect id whose slot they take, and their sources.
EFFECTS = {6: 'geq', 5: 'glue', 0: 'smax', 1: 'limit', 7: 'width', 3: 'trans', 2: 'dyn'}
SOURCES = ('geq.c', 'geq_band.s', 'geq_ui.c', 'glue.c', 'glue_ui.c', 'smax.c', 'smax_ui.c',
           'limit.c', 'limit_peaks.s', 'limit_ui.c',
           'width.c', 'width_ui.c', 'trans.c', 'trans_ui.c',
           'dyn.c', 'dyn_band.s', 'dyn_ui.c', 'ui.c',
           'meter.c', 'meter_fft.s', 'meter_hooks.s', 'meter_ui.c',
           'splash.c')


def be32(v):
    return struct.pack('>I', v)


def patches(sym):
    """-> [(address, stock bytes, new bytes, why)]"""
    out = []
    for fx, old in ((0, 0x2E), (1, 0x56), (2, 0x10), (3, 0x7E), (6, 0x104)):
        out.append((DISPATCH + 2 * fx, struct.pack('>h', old),
                    struct.pack('>h', sym['slot_entry'] - DISPATCH),
                    'effect id %d runs its slot' % fx))
    # Memory transfers for the delay lines.
    out += [
        (0x400175F0, bytes.fromhex('4fefffe048d73c3c'),
         bytes.fromhex('a93c00000020') + RTS,
         'line fetch set-up: only its MAC mode setting remains'),
        (0x40015CA6, bytes.fromhex('2239'), RTS, 'chorus line store'),
        (0x40016262, bytes.fromhex('4fef'), RTS, 'delay/reverb line store'),
        (0x40016B64, bytes.fromhex('4fef'), RTS, 'reverb pre-delay line store'),
        (0x400A45BE, bytes.fromhex('66f2'), NOP, 'no wait for the line fetch'),
    ]
    for fx, old, name in ((0, 0x40187E4B, 's_slot4'), (1, 0x40144789, 's_slot5'),
                          (2, 0x40187ECF, 's_slot3'), (3, 0x40199328, 's_slot1'),
                          (6, 0x40144792, 's_slot2')):
        out.append((FLOW_NAMES + 4 * fx, be32(old), be32(sym[name]), 'FLOW name'))
    for at, old, name in (
            (0x40089364, 0x40199328, 's_long1'), (0x4008939E, 0x40199323, 'p1'),
            (0x40089414, 0x40199332, 's_long3'), (0x4008944A, 0x4019932D, 'p3'),
            (0x400894D2, 0x40187951, 's_long4'), (0x40089504, 0x40199339, 'p4a'),
            (0x40089564, 0x40199348, 'p4b'), (0x400895BE, 0x40199357, 's_long5'),
            (0x400895F4, 0x4019935E, 'p5a'), (0x40089652, 0x4019936E, 'p5b'),
            (0x400897C6, 0x4019939A, 's_long2'), (0x40089800, 0x401993A1, 'p2'),
            (0x4008985E, 0x401993B1, 'p2b')):
        out.append((at, be32(old), be32(sym[name]), 'page name'))
    for at, ids in ((0x4010E368, (84, 85, 86, 87)), (0x4010E358, (88, 89, 91, 92)),
                    (0x4010E348, (93, 94, 95, 96)), (0x4010E338, (97, 98, 100, 99)),
                    (0x4010E328, (101, 102, 103, 104)),
                    (0x4010E318, (105, 106, 108, 107)),
                    (0x4010E2E8, (118, 119, 120, 121)),
                    (0x4010E2D8, (123, 124, 122, 117))):
        out.append((at, struct.pack('>4I', *ids), bytes(16), 'page knobs: none'))
    # FLOW's knob for the selected effect turned its dry/wet mix. An empty slot
    # has none, and other effects now use some of those parameters: say N/A.
    for at, old in ((0x4000B8A8, 0x7063), (0x4000B8C2, 0x103C006B),
                    (0x4000B8DE, 0x103C005C), (0x4000B8EE, 0x103C0057),
                    (0x4000B91E, 0x103C0075)):
        old = old.to_bytes(2 if old < 0x10000 else 4, 'big')
        out.append((at, old, old[:-1] + b'\0', 'FLOW: no mix'))
    out.append((0x40080050, be32(0x4009FBB6), be32(sym['boot_hook']),
                'hide the old parameters from modulation'))
    return out


def effect_patches(sym):
    """-> what the new effects need besides their slots. G-EQ's second page has
    settings in what were reverb's last four parameters."""
    def ids(*v):
        return struct.pack('>4I', *v)
    out = [
        (0x4010E2E8, bytes(16), ids(117, 118, 119, 120), 'G-EQ page 1 knobs'),
        (0x4010E2D8, bytes(16), ids(105, 106, 107, 108), 'G-EQ page 2 knobs'),
        (0x4010E348, bytes(16), ids(93, 94, 97, 95), 'SONIC MAX page 1 knobs'),
        (0x4010E338, bytes(16), ids(96, 98, 99, 0), 'SONIC MAX page 2 knobs'),
        (0x4010E328, bytes(16), ids(101, 102, 103, 104), 'limiter page 1 knobs'),
        (0x40089698, b'\x72\x02', b'\x72\x01', 'limiter: one page, not two'),
        (0x4010E368, bytes(16), ids(84, 85, 86, 87), 'transient shaper knobs'),
        (0x4010E358, bytes(16), ids(88, 89, 90, 91), 'dynamic EQ knobs'),
        (0x4010E2C8, ids(128, 125, 127, 126), ids(125, 126, 127, 128), 'width knobs'),
        (DISPATCH + 14, struct.pack('>h', 0x12C),
         struct.pack('>h', sym['slot_entry'] - DISPATCH), 'bass focus runs width'),
        (FLOW_NAMES + 28, be32(0x40144797), be32(sym['s_width']), 'FLOW name'),
        (0x400898AE, be32(0x401993C6), be32(sym['s_long7']), 'page name'),
        (0x400898E8, be32(0x401993C1), be32(sym['p7']), 'page name'),
        # GLUE's pages keep the compressor's knobs.
        (DISPATCH + 10, struct.pack('>h', 0xA2),
         struct.pack('>h', sym['slot_entry'] - DISPATCH), 'the compressor runs GLUE'),
        (FLOW_NAMES + 20, be32(0x4014478D), be32(sym['s_glue']), 'FLOW name'),
        (0x400896F0, be32(0x4019937E), be32(sym['p6a']), 'page name'),
        (0x4008975A, be32(0x4019938C), be32(sym['p6b']), 'page name'),
        (0x40041F16, bytes.fromhex('4feffff448d7001c'),
         bytes.fromhex('4ef9') + be32(sym['kit_read']) + NOP, 'preset reader'),
        (0x40040E7C, bytes.fromhex('356b0122011e'),
         bytes.fromhex('4eb9') + be32(sym['kit_store']), 'preset writer'),
        (0x400821FE, bytes.fromhex('80832f002f05'),
         bytes.fromhex('4eb9') + be32(sym['cc_value']), 'MIDI: CC 127 is the top')]
    # The meters: a copy of each block that goes out, the measuring in the main
    # task's idle loop, and screens that go before the OS's pages.
    out += [
        (0x400A4794, bytes.fromhex('4fef00242007'),
         bytes.fromhex('4ef9') + be32(sym['meter_tap']), 'meters: the sound'),
        (0x400A7E3C, bytes.fromhex('7040c0b94019d0d4670260fe'),
         bytes.fromhex('4ef9') + be32(sym['meter_idle']) + bytes.fromhex('4ef9')
         + be32(sym['meter_spin']), 'meters: the idle loop'),
        (0x400A7E7A, b'\x60\xca', b'\x60\xc6', 'meters: the other way into it'),
        (0x40000444, bytes.fromhex('33c1fc080000'),
         bytes.fromhex('4eb9') + be32(sym['meter_switch']), 'meters: task switch'),
        (0x40080C52, be32(0x4007F6BE), be32(sym['meter_key']), 'meters: keys'),
        (0x40080CE4, be32(0x4007F734), be32(sym['meter_turn']), 'meters: encoders'),
        (0x4007F51C, be32(0x4006E524), be32(sym['meter_dirty']), 'meters: draw now?'),
        (0x4007F584, be32(0x4006E55A), be32(sym['meter_draw']), 'meters: drawing')]
    # The boot animation: our picture, 78 wide, for the rising logo.
    out += [
        (0x4009FEFC, be32(0x4006902E), be32(sym['splash_picture']), 'splash: the picture'),
        (0x4009FF04, bytes.fromhex('48780028'), bytes.fromhex('48780019'), 'splash: its place'),
        (0x4009FEBA, bytes.fromhex('0685ffffff72'), bytes.fromhex('0685ffffff5a'), 'splash: rising, from lower'),
        (0x4009FEC2, bytes.fromhex('720c'), bytes.fromhex('7203'), 'splash: how far'),
        (0x4009FEC8, bytes.fromhex('7a0c'), bytes.fromhex('7a03'), 'splash: how far')]
    # Each effect's pages share one table of functions.
    for table, draw, name in ((0x400F58D0, 0x400134F8, 'geq'),
                              (0x400F3854, 0x4000A5A4, 'glue'),
                              (0x400F5624, 0x4001022C, 'smax'),
                              (0x400F5708, 0x40012D40, 'limit'),
                              (0x400F39F4, 0x4000AE48, 'width'),
                              (0x400F57EC, 0x400132C8, 'trans'),
                              (0x400F5540, 0x4000FFFC, 'dyn')):
        for at, old, new in ((8, 0x40086810, '_key'), (16, draw, '_draw'),
                             (72, 0x40061D50, '_turn'), (128, 0x40062060, '_turn_base')):
            out.append((table + at, be32(old), be32(sym[name + new]), name + new))
    return out


# The little pictures in the quick-select menu (hold the main encoder and turn
# it), 7 wide and 5 high, and the CRC-32 of the stock ones they replace. Stored
# as a 32-bit word per column, the bottom row in the highest bit.
ICONS = [
    (0x401dce44, 0x8cdea79c, 'trans: menu picture',
     ('.#.....', '.#.....', '.##....',
      '.###...', '######.')),
    (0x401e39e4, 0x3de2d5ff, 'geq: menu picture',
     ('..#....', '..#.#..', '#.#.#..',
      '#.#.#.#', '#.#.#.#')),
    (0x401fb1d4, 0x6cfc1680, 'glue: menu picture',
     ('...####', '..#....', '..#....',
      '.#.....', '#......')),
    (0x401e4e10, 0xa97bca17, 'width: menu picture',
     ('.#...#.', '##...##', '#######',
      '##...##', '.#...#.')),
    (0x401e3a54, 0xcdb62a43, 'dyn: menu picture',
     ('##...##', '..#.#..', '..#.#..',
      '..#.#..', '...#...')),
    (0x401dcd9c, 0x3736d085, 'smax: menu picture',
     ('...#...', '.#.#.#.', '..###..',
      '.#.#.#.', '...#...')),
    (0x401dcdd4, 0xd0b41295, 'limit: menu picture',
     ('#######', '...#...', '..###..',
      '...#...', '...#...')),
]


def draw_icons(data):
    for at, crc, why, rows in ICONS:
        o = at - LOAD
        if zlib.crc32(data[o:o + 28]) != crc:
            sys.exit('%#x (%s): not the stock picture' % (at, why))
        data[o:o + 28] = b''.join(be32(sum(1 << (27 + y) for y in range(5) if rows[y][x] == '#'))
                                  for x in range(7))


def health_patches(sym):
    """-> the load meter's hooks, in the form of patches()"""
    def jump(op, name, stock):
        new = bytes.fromhex(op) + be32(sym[name])
        return new + NOP * ((len(stock) - len(new)) // 2)
    return [(at, bytes.fromhex(old), jump(op, name, bytes.fromhex(old)), why)
            for at, old, op, name, why in (
        (0x40000438, '203cffffdfff', '4eb9', 'hook_switch', 'task switch'),
        (0x400A3EE6, '4e56ff7848d73fff', '4ef9', 'hook_in', 'audio interrupt, start'),
        (0x400A4DEE, '4cee3fffff78', '4ef9', 'hook_out', 'audio interrupt, end'),
        (0x40017A94, '4feffff07207', '4ef9', 'hook_fx', 'effect dispatcher'),
        (0x40071B0C, '45f940109c86', '4eb9', 'hook_sysex', 'SysEx router'))]


def assemble_health():
    """health.s -> (bytes, symbols)"""
    pre = 'm68k-linux-gnu-'
    with tempfile.TemporaryDirectory() as tmp:
        obj, elf, raw = (os.path.join(tmp, n) for n in ('o', 'elf', 'bin'))
        subprocess.run([pre + 'as', '-mcpu=54418', '-o', obj,
                        os.path.join(SRC, 'health.s')], check=True)
        subprocess.run([pre + 'ld', '-Ttext=%#x' % HEALTH[0], '-e', 'hook_in',
                        '-o', elf, obj], check=True)
        subprocess.run([pre + 'objcopy', '-O', 'binary', elf, raw], check=True)
        names = subprocess.run([pre + 'nm', elf], check=True,
                               capture_output=True, text=True).stdout
        sym = {n: int(v, 16) for v, k, n in map(str.split, names.splitlines())
               if k == 'T'}
        return open(raw, 'rb').read(), sym


def add_health(main, blob, sym):
    data = bytearray(main)
    lo, hi = HEALTH
    if any(main[lo - LOAD:hi - LOAD]):
        sys.exit('the load meter\'s place is not empty')
    if len(blob) > hi - lo:
        sys.exit('the load meter is too big: %d bytes' % len(blob))
    data[lo - LOAD:lo - LOAD + len(blob)] = blob
    replace(data, health_patches(sym))
    return bytes(data)


def assemble(effects, test, sources=()):
    """slots.s -> (scaffold bytes, effect bytes, symbols): .text is linked at
    SCAFFOLD, section .fx and all of the C sources at the start of NOISE."""
    pre = 'm68k-linux-gnu-'
    with tempfile.TemporaryDirectory() as tmp:
        obj, elf, raw = (os.path.join(tmp, n) for n in ('o', 'elf', 'bin'))
        cmd = [pre + 'as', '-mcpu=54418', '-o', obj]
        if test:
            cmd += ['--defsym', 'TEST_EFFECT=1']
        if sources:
            cmd += ['--defsym', 'EFFECTS=1']
        src = open(os.path.join(SRC, 'slots.s')).read()
        for fx in (0, 1, 2, 3, 5, 6, 7):
            src = src.replace('SLOT_ID%d' % fx, effects.get(fx, '0'))
        subprocess.run(cmd + ['-'], input=src.encode(), check=True)
        script = os.path.join(tmp, 'script')
        open(script, 'w').write(LINK % (SCAFFOLD, obj, NOISE[0]))
        objs = [obj]
        for name in sources:
            objs.append(os.path.join(tmp, name + '.o'))
            subprocess.run([pre + 'gcc', *CFLAGS, '-c', '-o', objs[-1],
                            os.path.join(SRC, name)], check=True)
        subprocess.run([pre + 'ld', '--no-warn-rwx-segments', '-z', 'noexecstack',
                        '-T', script, '-e', 'slot_entry',
                        '-o', elf, *objs], check=True)
        subprocess.run([pre + 'objcopy', '-O', 'binary', '-j', '.text', elf, raw],
                       check=True)
        names = subprocess.run([pre + 'nm', elf], check=True,
                               capture_output=True, text=True).stdout
        sym = {}
        for line in names.splitlines():
            value, kind, name = line.split()
            if kind == 'T':
                sym[name] = int(value, 16)
        fx = os.path.join(tmp, 'fx')
        subprocess.run([pre + 'objcopy', '-O', 'binary', '-j', '.fx', elf, fx],
                       check=True, stderr=subprocess.DEVNULL)
        fx = open(fx, 'rb').read() if os.path.exists(fx) else b''
        return open(raw, 'rb').read(), fx, sym


def replace(data, changes):
    for at, old, new, why in changes:
        o = at - LOAD
        assert len(old) == len(new), why
        if data[o:o + len(old)] != old:
            sys.exit('%#x (%s): found %s, expected %s'
                     % (at, why, data[o:o + len(old)].hex(), old.hex()))
        data[o:o + len(new)] = new


def patch_main(main, blob, fx, sym, fill, effects):
    data = bytearray(main)
    for lo, hi in FREE + ([COMPRESSOR] if effects else []):
        data[lo - LOAD:hi - LOAD] = fill * ((hi - lo) // 2)
    if SCAFFOLD + len(blob) > SCAFFOLD_END:
        sys.exit('the scaffold is too big: %d bytes' % len(blob))
    data[SCAFFOLD - LOAD:SCAFFOLD - LOAD + len(blob)] = blob
    lo, hi = NOISE
    if len(fx) > hi - lo:
        sys.exit('the effects are too big: %d bytes' % len(fx))
    pad = hi - lo - len(fx)
    # Zeros, or traps from the first even address on.
    rest = b'\0' * (pad % 2) + (fill if fill == ILLEGAL else bytes(2)) * (pad // 2)
    data[lo - LOAD:hi - LOAD] = fx + rest
    replace(data, patches(sym))
    if effects:
        replace(data, effect_patches(sym))
        draw_icons(data)
    return bytes(data)


def write_web(path, stock, patched, result):
    """Write what docs/builder.js needs to make the same file: areas to fill,
    then bytes to write. It holds only our bytes, none of the stock ones."""
    fills = [(lo, hi, RTS) for lo, hi in FREE + [COMPRESSOR]] + [(*NOISE, b'\0')]
    data = bytearray(stock)
    ours = bytearray(len(data))
    for lo, hi, fill in fills:
        data[lo - LOAD:hi - LOAD] = fill * ((hi - lo) // len(fill))
    for lo, hi in [(lo, hi) for lo, hi, _ in fills] + [HEALTH]:
        ours[lo - LOAD:hi - LOAD] = b'\1' * (hi - lo)
    spans = []
    for i in (i for i in range(len(data)) if data[i] != patched[i]):
        # Go on over a short gap, but never over stock bytes.
        if spans and i - spans[-1][1] <= 16 and all(ours[spans[-1][1]:i]):
            spans[-1][1] = i + 1
        else:
            spans.append([i, i + 1])
    with open(path, 'w') as f:
        json.dump({'stock': STOCK_SYX, 'result': hashlib.sha256(result).hexdigest(), 'load': LOAD,
                   'fills': [(lo, hi, list(fill)) for lo, hi, fill in fills],
                   'writes': [(LOAD + lo, base64.b64encode(patched[lo:hi]).decode())
                              for lo, hi in spans]}, f, indent=0)
        f.write('\n')


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('--tool', required=True, help='elektron-firmware-tool program')
    p.add_argument('--stock', required=True, help='stock OS 1.02 .syx')
    p.add_argument('--out', required=True, help='.syx to write')
    p.add_argument('--main-out', help='also write the patched MAIN OS section')
    p.add_argument('--assemble', action='store_true', help='compile src/ and update prebuilt/')
    p.add_argument('--web', metavar='FILE',
                   help='also write the web builder\'s data, docs/patch.json')
    kind = p.add_mutually_exclusive_group()
    kind.add_argument('--empty', action='store_true',
                      help='only remove the stock effects: five empty slots')
    kind.add_argument('--keep-fx', action='store_true',
                      help='the stock OS and its effects, plus the load meter')
    kind.add_argument('--test-effect', type=int, choices=SLOTS, metavar='SLOT',
                      help='test build: empty, with a -6 dB trim in this slot and traps in freed code')
    p.add_argument('--no-health', action='store_true', help='leave out the load meter')
    p.add_argument('--trap', action='store_true',
                   help='test build: fill freed code with illegal instructions')
    a = p.parse_args()
    a.effects = not (a.empty or a.keep_fx or a.test_effect)
    a.health = not a.no_health
    if a.keep_fx and (a.no_health or a.trap):
        p.error('--keep-fx goes with neither --no-health nor --trap')
    if a.web and (a.no_health or a.trap or not a.effects):
        p.error('--web is for the full build only')

    stock = open(a.stock, 'rb').read()
    if hashlib.sha256(stock).hexdigest() != STOCK_SYX:
        sys.exit('%s is not the stock OS 1.02 file' % a.stock)
    if os.path.abspath(a.out) == os.path.abspath(a.stock):
        sys.exit('--out would overwrite the stock file')

    kept = [os.path.join(KEPT, ('effects' if a.effects else 'slots') + n)
            for n in ('.bin', '.json', '.fx')]
    if a.test_effect:
        blob, fx, sym = assemble({SLOTS[a.test_effect][0]: 'test_trim'}, True)
    elif a.assemble:
        blob, fx, sym = assemble(EFFECTS if a.effects else {}, False,
                                 SOURCES if a.effects else ())
        open(kept[0], 'wb').write(blob)
        if a.effects:
            open(kept[2], 'wb').write(fx)
        json.dump(sym, open(kept[1], 'w'), indent=1, sort_keys=True)
    else:
        fx = open(kept[2], 'rb').read() if a.effects else b''
        blob, sym = open(kept[0], 'rb').read(), json.load(open(kept[1]))

    if a.health:
        kept = [os.path.join(KEPT, n) for n in ('health.bin', 'health.json')]
        if a.assemble:
            meter = assemble_health()
            open(kept[0], 'wb').write(meter[0])
            json.dump(meter[1], open(kept[1], 'w'), indent=1, sort_keys=True)
        else:
            meter = open(kept[0], 'rb').read(), json.load(open(kept[1]))

    fill = ILLEGAL if a.trap or a.test_effect else RTS
    with tempfile.TemporaryDirectory() as tmp:
        def tool(*args):
            r = subprocess.run([a.tool, *args], capture_output=True, text=True)
            if r.returncode:
                sys.exit('elektron-firmware-tool failed:\n' + r.stdout + r.stderr)
            return r.stdout

        def sections(syx, name):
            out = os.path.join(tmp, name)
            tool('-i', syx, '-o', out)
            return {n: open(os.path.join(out, n), 'rb').read()
                    for n in os.listdir(out)}

        before = sections(a.stock, 'stock')
        name = next(n for n in before if n.startswith('section_3'))
        patched = stock_main = before[name]
        if not a.keep_fx:
            patched = patch_main(patched, blob, fx, sym, fill, a.effects)
        if a.health:
            patched = add_health(patched, *meter)
        section = os.path.join(tmp, 'main.bin')
        open(section, 'wb').write(patched)
        tool('-i', a.stock, '-c', '3', section, '-o', a.out)
        # Unpack the result again: only the MAIN OS section may differ.
        after = sections(a.out, 'built')
        before[name] = patched
        if after != before:
            sys.exit('the built file does not unpack to what went in')
        if 'checksums : ok' not in tool('-i', a.out):
            sys.exit('the built file has a bad checksum')
    if a.main_out:
        open(a.main_out, 'wb').write(patched)
    if a.web:
        write_web(a.web, stock_main, patched, open(a.out, 'rb').read())
    print('%s: %d bytes, sha256 %s' % (a.out, os.path.getsize(a.out), hashlib.sha256(
        open(a.out, 'rb').read()).hexdigest()))
    if a.health:
        print('load meter: %d of %d bytes' % (len(meter[0]), HEALTH[1] - HEALTH[0]))
    if a.keep_fx:
        return
    free = sum(hi - lo for lo, hi in FREE + ([COMPRESSOR] if a.effects else [])) - len(blob)
    print('scaffold %d bytes; free: %d bytes in the noise area, %d in the old code'
          % (len(blob), NOISE[1] - NOISE[0] - len(fx), free))


if __name__ == '__main__':
    main()
