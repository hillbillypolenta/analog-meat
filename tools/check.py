#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pre-flash check for an Analog Heat +FX build, on digiemu.

    cd digiemu && .venv/bin/python .../tools/check.py BUILD.syx --stock STOCK.syx --work DIR

digiemu needs tools/digiemu-heat-fx.patch and its patched Unicorn. Stages:
  container   digiemu's own container checks, plus: every section except MAIN OS
              is identical to stock, and the file is no bigger than stock's
  bootloader  the +FX's real bootstrap unpacks and starts the build
  boot        cold boot in strict mode, then on to the main screen
  run         strict mode while every button is pressed and every knob turned
  timing      audio interrupt cycles against its deadline, and total CPU load
Findings the stock OS also produces are not held against the build. A pass means
the emulator found nothing wrong. It does not cover the FPGA, the analog board,
the real memory's delays, USB, or the real panel.
"""
import argparse
import glob
import hashlib
import json
import math
import os
import random
import struct
import sys
import time

sys.path.insert(0, os.getcwd())
DDR = 64 << 20
# The 2 MB W25Q16JV: the OS container, then the OS's own storage up to the end.
CONTAINER_AT, STORAGE_AT = 0x10000, 0x1A0000
ISR, ISR_LAST, ISR_END = 0x400A3EE6, 0x400A4DEE, 0x400A4DF6
MSG_ADD, MSG_SHOW = 0x4006A69C, 0x4006A8E2     # "missing factory data" notices
FB_FRONT, FRAME, IPS = 0x401B2268, 0x400782AE, 64_000_000
BUTTONS = [(0, b) for b in range(6)] + [(1, 0), (1, 1), (1, 2), (1, 3), (1, 6)] \
    + [(2, b) for b in range(4, 8)]


def meter_loop(main):
    """-> where the main task polls for sound to measure, 0 in builds without meters"""
    at = 0x400A7E42 - 0x40000400
    if main[at:at + 2] != b'\x4e\xf9':
        return 0
    at = int.from_bytes(main[at + 2:at + 6], 'big') - 0x40000400
    while main[at:at + 2] != b'\x4e\xb9' or main[at + 6:at + 12] != \
            b'\x4e\xf9' + (at + 0x40000400).to_bytes(4, 'big'):
        at += 2
    return at + 0x40000400


class Bench:
    """The OS running from a snapshot with timers, audio and panel input."""

    def __init__(self, work, snap, fresh=False, ips=IPS):
        from emu import config, edma_sw, intfrc, longrun, symbols
        from emu.dtim import Dtims, Timers
        from emu.pit import Pits
        self.longrun = longrun
        self.main = os.path.join(work, 'main.bin')
        os.environ['DT2_MAIN_IMAGE'] = self.main
        config.main_image = lambda *a, **k: self.main
        self.prof = symbols.resolve(open(self.main, 'rb').read())
        self.m, self.ev, _st, _pc, _q, self.at = longrun.build(
            snap, syx=os.path.join(work, 'build.syx'), unblock=False,
            softfloat=False, bitmap=False, dsp=False, sdgate=False, esdhc=False,
            deferred_components=('timers',), fast_idle=True, ddr=DDR,
            ssi0_request_hz=48000, ssi0_legacy_upgrade=fresh,
            ssi0_profile='heat-fx')
        self.pits = self.ev['restore_checkpoint_timers']()
        if self.pits is None:
            self.pits = Timers(Pits(self.m, hold=False),
                               Dtims(self.m, channels=(0, 1, 2, 3), hold=False))
            self.ev['claim_checkpoint_component']('timers', self.pits)
        self.ssi = self.ev['ssi0_dma']
        self.ssi.batch = True
        self.src = (self.ssi, edma_sw.install_bank(self.m, self.ev),
                    intfrc.install(self.m, self.ev))
        for s in self.pits.sources:
            s.ips = ips
        self.ssi.ips = ips
        self.ssi.align(self.pits.now)
        self.ips, self.fast, self.stop, self.n = ips, True, None, 0
        self.frames = 0
        self.at(FRAME, self._frame)
        self.ssi.rx_source = self._tone
        self.ssi.sink = lambda b: None

    def _frame(self, *a):
        self.frames += 1

    def _tone(self, size):
        out = bytearray()
        for _ in range(size // 16):
            self.n += 1
            v = int(0.25 * (1 << 23) * math.sin(self.n * 2 * math.pi * 997 / 48000))
            out += struct.pack('>4i', v, v, v, v)
        return bytes(out)

    def ms(self, ms):
        from emu.harness import UC_M68K_REG_PC
        for _ in range(max(1, int(ms // 25))):
            if self.stop:
                return
            pc, _x, stop = self.longrun.spin(
                self.m, self.m.uc.reg_read(UC_M68K_REG_PC), self.ips // 40,
                pits=self.pits, fast=self.fast, async_events=self.src)
            if stop != 'limit':
                self.stop = '%s at %#x' % (stop, pc)

    def skip_notices(self):
        from emu.harness import UC_M68K_REG_PC
        from unicorn.m68k_const import UC_M68K_REG_A7

        def ret(uc, *a):
            sp = uc.reg_read(UC_M68K_REG_A7)
            pc = struct.unpack('>I', uc.mem_read(sp, 4))[0]
            uc.reg_write(UC_M68K_REG_A7, sp + 4)
            uc.reg_write(UC_M68K_REG_PC, pc)
        self.at(MSG_ADD, ret)
        self.at(MSG_SHOW, ret)

    def save(self, path):
        from emu.snapshot import save
        save(self.m, path, extra={'n': 0, 'tasks': {}},
             components=self.ev['checkpoint_components'],
             manifest=self.ev.get('checkpoint_manifest'))

    def screen(self):
        from emu import panel
        return hashlib.sha256(bytes(panel.read(self.m, FB_FRONT))).hexdigest()[:12]


def violations(strict):
    return [[v['kind'], v['what']] for v in strict.report()['violations']]


def check(syx, work, seconds, stock=None):
    """-> report dict for one file."""
    from dt2 import elz
    from emu import bootrom, dspboot, fwcheck
    from emu import strict as strictmod
    from emu.harness import UC_M68K_REG_PC
    from dt2.container import container
    os.makedirs(work, exist_ok=True)
    data = open(syx, 'rb').read()
    build = os.path.join(work, 'build.syx')
    open(build, 'wb').write(data)
    rep = {'sha256': hashlib.sha256(data).hexdigest(), 'errors': [], 'bytes': len(data)}
    err = rep['errors'].append
    t0 = time.time()

    def log(text):
        print('%5.0fs %s: %s' % (time.time() - t0, os.path.basename(work), text),
              flush=True)

    stage = fwcheck.Stage('container')
    table = fwcheck.check_container(build, stage, (stock or {}).get('container'))
    rep['container'] = stage.facts
    rep['errors'] += stage.errors
    c = bytes(container(build))
    rep['container']['flash_end'] = hex(CONTAINER_AT + len(c))
    if CONTAINER_AT + len(c) > STORAGE_AT:
        err('container: runs into the OS storage in flash')
    raw = {sid: c[t['offset']:t['offset'] + t['stored']] for sid, t in table.items()}
    rep['sections'] = {str(s): hashlib.sha256(b).hexdigest()
                       for s, b in raw.items() if s != 3}
    main, boot = (bytes(elz.depack_section(raw[s])) for s in (3, 2))
    open(os.path.join(work, 'main.bin'), 'wb').write(main)
    log('container %s' % ('ok' if not rep['errors'] else rep['errors']))

    r = bootrom.boot(build, boot, main, ddr=DDR, container_at=CONTAINER_AT,
                     flash_part='w25q16jv')
    rep['bootloader'] = {'reached': r.reached, 'matches': r.main_os_matches,
                         'flash_writes': len(r.flash_writes), 'flags': r.boot_flags}
    if not r.reached or not r.main_os_matches or r.flash_writes or r.boot_flags:
        err('bootloader: %s' % rep['bootloader'])
        return rep
    hand = os.path.join(work, 'handoff.npz')
    bootrom.save_handoff(r, hand)
    log('bootloader ok')

    box = {}
    m, st, _ = dspboot.run(build, main, limit=None, coverage=False, machine_out=box,
                           sdgate=False, esdhc=False, ddr=DDR, handoff=hand)
    span = (0x40000400, 0x40000400 + len(main))
    strict = strictmod.Strict(m, ddr_size=DDR, stop=False, prescanned=span)
    pc = box['start_pc']
    from unicorn import UC_HOOK_CODE
    loop, polls = meter_loop(main), [0]
    if loop:                            # the meters replace the idle spin
        m.uc.hook_add(UC_HOOK_CODE, lambda *a: polls.__setitem__(0, polls[0] + 1),
                      None, loop, loop)
        m.uc.ctl_flush_tb()
    for _ in range(60):
        m.halt_vec = None
        m.uc.emu_start(pc, 0, count=1_000_000)
        pc = m.uc.reg_read(UC_M68K_REG_PC)
        if m.halt_vec is not None or st['spin'] > 600000 or polls[0] > 20000:
            break
    else:
        err('boot: never reached its idle task')
    if m.halt_vec is not None:
        err('boot: unhandled exception %s at %#x' % (m.halt_vec, pc))
    rep['boot'] = {'tasks': sorted('%#x' % t for t in st['task_create_hits']),
                   'flash_reads': m.spi.devices[1].read_summary(),
                   'flash_writes': len(m.spi.devices[1].writes),
                   'violations': violations(strict)}
    from emu.snapshot import save
    park, ready = (os.path.join(work, n) for n in ('park.snap', 'ready.snap'))
    save(m, park, extra={'n': 0, 'tasks': {}})
    log('cold boot done, %d findings' % len(rep['boot']['violations']))

    b = Bench(work, park, fresh=True)
    b.skip_notices()
    b.ms(18500)
    if b.stop:
        err('boot: stopped before the main screen: %s' % b.stop)
        return rep
    b.save(ready)
    log('main screen up')

    b = Bench(work, ready)
    from emu import panelin
    strict = strictmod.Strict(b.m, ddr_size=DDR, stop=False, prescanned=span)
    rng, seen, t, start = random.Random(1), set(), time.time(), b.pits.now
    script = [('b', x) for x in BUTTONS * 2] + [('e', c) for c in range(8)] * 2
    presses = 0
    while time.time() - t < seconds and not b.stop:
        if not script:
            script = [('b', x) for x in BUTTONS] + [('e', c) for c in range(8)]
            rng.shuffle(script)
        kind, what = script.pop(0)
        presses += 1
        if kind == 'b':
            panelin.press(b.m, b.prof, *what)
            b.ms(75)
            panelin.release(b.m, b.prof, *what)
        else:
            panelin.encoder(b.m, b.prof, what, rng.choice((-3, -1, 1, 3)))
        b.ms(75)
        seen.add(b.screen())
    rep['run'] = {'emulated_ms': round((b.pits.now - start) / (b.ips / 1000)),
                  'inputs': presses, 'screens': len(seen), 'frames': b.frames,
                  'violations': violations(strict), 'stop': b.stop}
    if b.stop:
        err('run: stopped: %s' % b.stop)
    if len(seen) < 5:
        err('run: the display hardly changed (%d screens)' % len(seen))
    log('run: %d inputs, %d screens, %d findings'
        % (presses, len(seen), len(rep['run']['violations'])))

    from emu import cftiming
    b = Bench(work, ready, ips=cftiming.FSYS)
    idle = set(b.longrun.db.find_idle_spins(main, 0x40000400))
    clock = cftiming.CycleClock(b.m, idle=idle)
    b.fast = cftiming.CycleStepper(clock)
    end = ISR_END
    tail = bytes(b.m.uc.mem_read(ISR_LAST, 6))
    if tail[:2] == b'\x4e\xf9':         # the load meter moved the ending: follow it
        end = int.from_bytes(tail[2:], 'big')
        end += bytes(b.m.uc.mem_read(end, 256)).index(b'\x4e\x5e\x4e\x73') + 2
    began, cost = [None], []
    b.at(ISR, lambda *a: began.__setitem__(0, clock.cycles))
    b.at(end, lambda *a: began[0] is not None
         and cost.append(clock.cycles - began[0]))
    b.ms(200)
    cost = sorted(cost[4:])
    if not cost:
        err('timing: the audio interrupt never finished')
        return rep
    period = cftiming.FSYS * 32 / 48000
    rep['timing'] = {'blocks': len(cost), 'isr_median': cost[len(cost) // 2],
                     'isr_max': cost[-1],
                     'isr_max_pct': round(100 * cost[-1] / period, 1),
                     'busy_pct': round(100 * (1 - clock.idle_cycles / clock.cycles), 1)}
    if cost[-1] > 0.9 * period:
        err('timing: audio needs %.0f%% of its deadline' % (100 * cost[-1] / period))
    if meter_loop(main):
        log('(the meters use all idle time, so CPU says 100%)')
    log('timing: audio %.1f%% max, CPU %.1f%% busy'
        % (rep['timing']['isr_max_pct'], rep['timing']['busy_pct']))
    return rep


def compare(rep, base):
    err = rep['errors'].append
    if rep['sections'] != base['sections']:
        err('container: a section other than MAIN OS differs from stock')
    if rep['bytes'] > base['bytes']:
        err('container: the file is bigger than stock')
    for name in ('boot', 'run'):
        known = {tuple(v) for v in base.get(name, {}).get('violations', ())}
        for v in rep.get(name, {}).get('violations', ()):
            if tuple(v) not in known:
                err('%s: %s: %s (stock does not do this)' % (name, *v))
    for key in ('tasks', 'flash_reads', 'flash_writes'):
        if rep.get('boot', {}).get(key) != base['boot'][key]:
            err('boot: %s differ from stock' % key)


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('build')
    p.add_argument('--stock', required=True)
    p.add_argument('--work', required=True)
    p.add_argument('--seconds', type=float, default=30, help='real time for the run stage')
    a = p.parse_args()
    paths = {}
    for role, syx in (('stock', a.stock), ('build', a.build)):
        folder = os.path.join(a.work, role)
        out = os.path.join(folder, 'report.json')
        # A saved stock report counts only for the same file, digiemu and check.py.
        key = hashlib.sha256()
        for path in [syx, __file__, *sorted(glob.glob('emu/*.py')),
                     *sorted(glob.glob('devices/*.toml'))]:
            key.update(open(path, 'rb').read())
        key = key.hexdigest()
        if role == 'stock' and os.path.exists(out) \
                and json.load(open(out)).get('key') == key:
            paths[role] = json.load(open(out))
            print('stock: using the saved report')
            continue
        rep = check(syx, folder, a.seconds, paths.get('stock'))
        rep = json.loads(json.dumps(rep, default=str))
        rep['key'] = key
        paths[role] = rep
        if role == 'build':
            compare(rep, paths['stock'])
        json.dump(rep, open(out, 'w'), indent=1)
    errors = paths['build']['errors']
    for e in errors:
        print('FAIL', e)
    print('PASS: nothing found that stock does not also do' if not errors
          else 'FAILED with %d finding(s)' % len(errors))
    sys.exit(bool(errors))


if __name__ == '__main__':
    main()
