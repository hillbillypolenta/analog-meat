#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Record how busy an Analog Heat +FX is, over USB. For Windows, Python 3.8+,
nothing to install. The device needs a build with
the load meter, which is in by default.

    python healthlog.py                 log once a second until Ctrl+C
    python healthlog.py --seconds 60    stop after a minute
    python healthlog.py --peek 0x40000400 64

While it runs, type a word and press Enter to put a note in the log ("heat on").
The log is a .csv file next to where you started it.

The MIDI part and message format come from DigiHealth
(https://github.com/elekloader/digihealth), GPL-2.0-or-later.
"""
import argparse
import csv
import struct
import sys
import threading
import time

HEADER = bytes.fromhex('F000203C7D00')
HELLO, STATS, PEEK = 1, 2, 3
WORDS = ['now', 'blocks', 'renders', 'render', 'render_max', 'idle', 'render_idle',
         'gap_max', 'switches'] + ['fx_time%d' % i for i in range(8)] + [
         'fx_max%d' % i for i in range(8)]       # as in health.s
# Effect ids 0-3 and 6 are the slots in the empty firmware.
STOCK = ['delay', 'reverb', 'chorus', 'bits', 'heat', 'compressor', 'warble', 'bass']
MEAT = ['sonic max', 'limiter', 'dynamic eq', 'transients', 'heat', 'glue', 'g-eq', 'width']
EMPTY = ['slot4', 'slot5', 'slot3', 'slot1', 'heat', 'compressor', 'slot2', 'bass']
SLOT_ENTRY = 0x40017ABE         # the dispatcher's table: tells the builds apart


def pack7(data):
    out = bytearray()
    for i in range(0, len(data), 7):
        part = data[i:i + 7]
        out.append(sum((b >> 7) << (6 - k) for k, b in enumerate(part)))
        out += bytes(b & 0x7F for b in part)
    return bytes(out)


def unpack7(data):
    out = bytearray()
    for i in range(0, len(data), 8):
        top, part = data[i], data[i + 1:i + 8]
        out += bytes(b | (top >> (6 - k) & 1) << 7 for k, b in enumerate(part))
    return bytes(out)


def message(command, seq, payload=b''):
    return HEADER + pack7(bytes([command, seq]) + payload) + b'\xf7'


def answer(sysex, command, seq):
    """-> the reply's data, or None if this is some other message"""
    if not sysex.startswith(HEADER) or sysex[-1] != 0xF7:
        return None
    body = unpack7(sysex[6:-1])
    return body[2:] if body[:2] == bytes([command | 0x80, seq]) else None


def decode(data):
    return dict(zip(WORDS, struct.unpack('>%dI' % len(WORDS), data)))


def compare(a, b, names):
    """Two readings -> one row, in percent of the time between them."""
    d = {k: (b[k] - a[k]) & 0xFFFFFFFF for k in WORDS}
    if not d['now'] or not d['blocks']:
        return None
    period = d['now'] / d['blocks']             # ticks per audio block
    row = {'audio_avg': 100 * d['render'] / d['now'],
           'audio_max': 100 * b['render_max'] / period,
           'cpu': 100 * (1 - (d['idle'] - d['render_idle']) / d['now']),
           'lost_blocks': d['blocks'] - d['renders'],
           'longest_gap': 100 * b['gap_max'] / period,
           'switches': d['switches']}
    for i, name in enumerate(names):
        row[name] = 100 * d['fx_time%d' % i] / d['now']
        row[name + '_max'] = 100 * b['fx_max%d' % i] / period
    return row


class Device:
    def __init__(self, port):
        self.port, self.seq = port, 0

    def call(self, command, payload=b'', tries=3):
        for _ in range(tries):
            self.seq = self.seq % 126 + 1
            want = lambda msgs: any(answer(m, command, self.seq) is not None for m in msgs)
            self.port.send(message(command, self.seq, payload))
            for m in self.port.receive(1.0, until=want):
                data = answer(m, command, self.seq)
                if data is not None:
                    return data
        raise OSError('the +FX did not answer')

    def peek(self, addr, length):
        out = b''
        while len(out) < length:
            n = min(240, length - len(out))
            data = self.call(PEEK, struct.pack('>IH', addr + len(out), n))
            out += data[4:]
        return out


def open_port(name):
    """The +FX's USB MIDI port, through the MIDI functions built into Windows."""
    import ctypes
    from ctypes import wintypes
    winmm = ctypes.WinDLL('winmm')
    done = 1

    class Header(ctypes.Structure):
        pass
    Header._fields_ = [
        ('data', ctypes.c_void_p), ('size', wintypes.DWORD), ('used', wintypes.DWORD),
        ('user', ctypes.c_void_p), ('flags', wintypes.DWORD),
        ('next', ctypes.POINTER(Header)), ('reserved', ctypes.c_void_p),
        ('offset', wintypes.DWORD), ('reserved2', ctypes.c_void_p * 8)]

    class Caps(ctypes.Structure):       # the longer of the in and out versions
        _fields_ = [('mid', wintypes.WORD), ('pid', wintypes.WORD),
                    ('version', wintypes.UINT), ('name', wintypes.WCHAR * 32),
                    ('rest', wintypes.DWORD * 3)]

    in_size = Caps.rest.offset + 4      # MIDIINCAPSW
    out_size = Caps.rest.offset + 12    # MIDIOUTCAPSW

    def names(kind, size):
        out = []
        for i in range(getattr(winmm, 'midi%sGetNumDevs' % kind)()):
            caps = Caps()
            getattr(winmm, 'midi%sGetDevCapsW' % kind)(
                ctypes.c_size_t(i), ctypes.byref(caps), size)
            out.append(caps.name)
        return out

    def pick(ports, what):
        found = [i for i, n in enumerate(ports) if name.lower() in n.lower()]
        if len(found) != 1:
            sys.exit('Expected one MIDI %s port with "%s" in its name, found %d.\n'
                     'Ports here: %s\nIs the +FX on and connected over USB? If its name is '
                     'different, add --port NAME.'
                     % (what, name, len(found), ', '.join(ports) or 'none'))
        return found[0]

    class Port:
        def __init__(self):
            i = pick(names('In', in_size), 'input')
            o = pick(names('Out', out_size), 'output')
            self.input, self.output = wintypes.HANDLE(), wintypes.HANDLE()
            null = ctypes.c_size_t(0)
            if winmm.midiInOpen(ctypes.byref(self.input), i, null, null, 0):
                sys.exit('The MIDI port is in use. Close Overbridge, Transfer, your DAW '
                         'and browser tabs that use MIDI.')
            if winmm.midiOutOpen(ctypes.byref(self.output), o, null, null, 0):
                winmm.midiInClose(self.input)
                sys.exit('The MIDI output port could not be opened. Close other MIDI programs.')
            self.buffers = []
            for _ in range(16):
                memory = ctypes.create_string_buffer(4096)
                h = Header(data=ctypes.cast(memory, ctypes.c_void_p), size=4096)
                winmm.midiInPrepareHeader(self.input, ctypes.byref(h), ctypes.sizeof(h))
                winmm.midiInAddBuffer(self.input, ctypes.byref(h), ctypes.sizeof(h))
                self.buffers.append((h, memory))
            winmm.midiInStart(self.input)

        def send(self, data):
            memory = ctypes.create_string_buffer(bytes(data), len(data))
            h = Header(data=ctypes.cast(memory, ctypes.c_void_p), size=len(data))
            winmm.midiOutPrepareHeader(self.output, ctypes.byref(h), ctypes.sizeof(h))
            if winmm.midiOutLongMsg(self.output, ctypes.byref(h), ctypes.sizeof(h)):
                raise OSError('sending failed: is the +FX still connected?')
            end = time.monotonic() + 2
            while not h.flags & done and time.monotonic() < end:
                time.sleep(0.001)
            winmm.midiOutUnprepareHeader(self.output, ctypes.byref(h), ctypes.sizeof(h))

        def receive(self, seconds, until):
            got, end = [], time.monotonic() + seconds
            while time.monotonic() < end and not until(got):
                for h, memory in self.buffers:
                    if h.flags & done:
                        if h.used:
                            got.append(memory.raw[:h.used])
                        h.used = 0
                        h.flags &= ~done
                        winmm.midiInAddBuffer(self.input, ctypes.byref(h), ctypes.sizeof(h))
                time.sleep(0.002)
            return got

        def close(self):
            winmm.midiInStop(self.input)
            winmm.midiInReset(self.input)
            for h, _memory in self.buffers:
                winmm.midiInUnprepareHeader(self.input, ctypes.byref(h), ctypes.sizeof(h))
            winmm.midiInClose(self.input)
            winmm.midiOutClose(self.output)

    return Port()


def log(device, seconds, path):
    # In the empty build all five slots lead to the same place; in the full one, all seven.
    table = struct.unpack('>8h', device.peek(SLOT_ENTRY, 16))
    empty = len({table[i] for i in (0, 1, 2, 3, 6)}) == 1
    meat = empty and table[0] == table[5] == table[7]
    names = MEAT if meat else EMPTY if empty else STOCK
    notes = []

    def listen():
        for line in sys.stdin:
            notes.append(line.strip())
    threading.Thread(target=listen, daemon=True).start()

    print('%s effects. Writing %s' % ('Analog Meat' if meat else 'Empty firmware, no removed' if empty else 'Stock', path))
    print('Type a note and press Enter to mark what you are doing. Ctrl+C stops.\n')
    print('  time   CPU  audio  audio max  lost blocks')
    rows, start = [], time.monotonic()
    with open(path, 'w', newline='') as f:
        out = None
        before, t_before = decode(device.call(STATS)), time.monotonic()
        first, t_first = before, t_before
        try:
            while not seconds or time.monotonic() - start < seconds:
                time.sleep(max(0, t_before + 1 - time.monotonic()))
                try:
                    now, t = decode(device.call(STATS)), time.monotonic()
                except OSError as e:
                    print('  (%s, trying again)' % e)
                    t_before = time.monotonic()
                    continue
                note = '; '.join(notes[:])
                del notes[:]
                row = None
                # The counters wrap after 32 s, and start again after a restart.
                if t - t_before < 25 and now['switches'] >= before['switches']:
                    row = compare(before, now, names)
                if row:
                    row = {'seconds': t - start, **row,
                           'bus_mhz': ((now['now'] - before['now']) & 0xFFFFFFFF)
                           / (t - t_before) / 1e6, 'note': note}
                    if out is None:
                        out = csv.DictWriter(f, list(row))
                        out.writeheader()
                    out.writerow({k: round(v, 2) if isinstance(v, float) else v
                                  for k, v in row.items()})
                    f.flush()
                    rows.append(row)
                    print('%6d %4.0f%% %5.1f%% %9.1f%% %12d  %s'
                          % (row['seconds'], row['cpu'], row['audio_avg'], row['audio_max'],
                             row['lost_blocks'], note))
                before, t_before = now, t
        except KeyboardInterrupt:
            pass
    if not rows:
        return
    mean = lambda k: sum(r[k] for r in rows) / len(rows)
    most = lambda k: max(r[k] for r in rows)
    print('\n%d readings (all in %% of the time available)' % len(rows))
    print('CPU          %5.1f average  %5.1f highest second' % (mean('cpu'), most('cpu')))
    print('Audio        %5.1f average  %5.1f longest block' % (mean('audio_avg'), most('audio_max')))
    for name in names:
        print('  %-10s %5.1f average  %5.1f longest' % (name, mean(name), most(name + '_max')))
    print('Lost blocks  %d' % sum(r['lost_blocks'] for r in rows))
    print('Bus clock    %.1f MHz' % mean('bus_mhz'))
    print('Log: ' + path)


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port', default='heat', help='part of the MIDI port name (heat)')
    p.add_argument('--seconds', type=float, default=0, help='stop after this long')
    p.add_argument('--out', help='log file (heat-load-DATE-TIME.csv)')
    p.add_argument('--peek', nargs=2, metavar=('ADDRESS', 'LENGTH'),
                   type=lambda s: int(s, 0), help='print memory and exit')
    a = p.parse_args()
    port = open_port(a.port)
    try:
        device = Device(port)
        try:
            hello = device.call(HELLO)
        except OSError:
            sys.exit('The port is there but the load meter does not answer. Is the --health '
                     'build on the +FX, and is USB MIDI allowed in its settings?')
        if hello != b'AHFX\0\1':
            sys.exit('Unexpected answer from the load meter: ' + hello.hex())
        if a.peek:
            data = device.peek(*a.peek)
            for i in range(0, len(data), 16):
                print('%08x  %s' % (a.peek[0] + i, data[i:i + 16].hex(' ')))
        else:
            log(device, a.seconds, a.out or time.strftime('heat-load-%Y%m%d-%H%M%S.csv'))
    finally:
        port.close()


if __name__ == '__main__':
    main()
