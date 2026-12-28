// SPDX-License-Identifier: GPL-2.0-or-later
// Tests the web builder in docs/: node tests/test_web.mjs [Analog-Heat+FX_OS1.02.syx]
// With the stock file it also makes the whole firmware, and checks the result. Needs Node 22.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { applyPatch, build, checkFile, WrongFile } from '../docs/builder.js';
import { fromSysex, pack, replaceSection, sections, toSysex, unpack } from '../docs/elektron.js';

const read = (name) => new Uint8Array(readFileSync(new URL('../' + name, import.meta.url)));
const patch = JSON.parse(readFileSync(new URL('../docs/patch.json', import.meta.url)));
const equal = (a, b, why) => assert.equal(Buffer.compare(a, b), 0, why);

// Packing: code, long runs, one byte, and matches from far back.
const code = read('prebuilt/effects.fx').subarray(0, 60000);
const far = new Uint8Array(70000);
far.set(code.subarray(0, 9000));
far.set(code.subarray(0, 9000), 61000);
for (const data of [code, far, Uint8Array.of(7), new Uint8Array(5000)]) equal(unpack(pack(data)), data, 'packing');

// A made-up file, there and back, with one section replaced.
const box = new Uint8Array(0x60 + 48), v = new DataView(box.buffer);
box.set(Buffer.from('ELE3'));
v.setUint32(0x1c, 2);
[[2, 0x60, 20], [3, 0x80, 16]].forEach((s, i) => s.forEach((n, k) => v.setUint32(0x20 + 16 * i + 4 * k, n)));
box.fill(0xa5, 0x60, 0x74);
const marker = Uint8Array.from(Buffer.from('00203c13007f010e000172004b02', 'hex'));
const made = replaceSection(box, 3, code.subarray(0, 30000));
const back = fromSysex(toSysex(made, marker)).container;
equal(back, made, 'SysEx');
const [first, second] = sections(back);
equal(first.data, box.subarray(0x60, 0x74), 'the other section');
equal(second.data, code.subarray(0, 30000), 'the new section');
const broken = toSysex(made, marker);
broken[5000] ^= 1;
assert.throws(() => fromSysex(broken), /damaged/);
await assert.rejects(checkFile(broken, patch), WrongFile);

// patch.json is as new as prebuilt/: it puts all of it in place.
const main = applyPatch(new Uint8Array(2174964), patch);
for (const [name, at] of [['effects.bin', 0x40016264], ['effects.fx', 0x4014479c], ['health.bin', 0x402057c4]]) {
  const data = read('prebuilt/' + name);
  equal(main.subarray(at - patch.load, at - patch.load + data.length), data, 'docs/patch.json is out of date: ' + name);
}

if (process.argv[2]) {
  await build(new Uint8Array(readFileSync(process.argv[2])), patch);      // checks its own SHA-256
  console.log('passed, with the whole build');
} else {
  console.log('passed, without the whole build');
}
