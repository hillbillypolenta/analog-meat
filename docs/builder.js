/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Makes Analog Meat from a stock OS file, like build.py. index.html runs this as a worker. */
import { fromSysex, pack, replaceSection, sections, sha256, toSysex, unpack } from './elektron.js';

const MAIN_OS = 3;
const hex = (a) => Array.from(a, (b) => b.toString(16).padStart(2, '0')).join('');

/** Something the person can put right. */
export class WrongFile extends Error {}

export async function checkFile(file, patch) {
  const sum = hex(await sha256(file));
  if (sum === patch.stock) return;
  if (sum === patch.result)
    throw new WrongFile('This file already is Analog Meat. Choose the stock file from Elektron.');
  if (file[0] === 0x50 && file[1] === 0x4b)
    throw new WrongFile('This is a zip file. Unzip it first, then choose the .syx file inside.');
  throw new WrongFile('This isn’t the stock Analog Heat +FX OS 1.02 file, so nothing was built. '
    + 'Other versions, other devices and modified files don’t work.');
}

/** Apply patch.json, which `build.py --web` wrote, to the unpacked main OS. */
export function applyPatch(main, patch) {
  const out = main.slice();
  for (const [from, to, bytes] of patch.fills)
    for (let i = from; i < to; i++) out[i - patch.load] = bytes[(i - from) % bytes.length];
  for (const [at, data] of patch.writes)
    out.set(Uint8Array.from(atob(data), (c) => c.charCodeAt(0)), at - patch.load);
  return out;
}

export async function build(file, patch, progress = () => {}) {
  await checkFile(file, patch);
  const { container, marker } = fromSysex(file);
  const stock = unpack(sections(container).find((s) => s.id === MAIN_OS).data);
  const packed = pack(applyPatch(stock, patch), progress);
  const made = toSysex(replaceSection(container, MAIN_OS, packed), marker);
  // The same stock file always gives the same result, so this checks every step.
  if (hex(await sha256(made)) !== patch.result)
    throw new Error('the result is not the file that was tested');
  return made;
}

if (typeof WorkerGlobalScope !== 'undefined') {
  self.onmessage = async ({ data: file }) => {
    try {
      const answer = await fetch('patch.json', { cache: 'no-cache' });
      if (!answer.ok) throw new Error('patch.json could not be loaded');
      const made = await build(file, await answer.json(), (done) => self.postMessage({ done }));
      self.postMessage({ made }, [made.buffer]);
    } catch (e) {
      self.postMessage({ error: e.message, wrongFile: e instanceof WrongFile });
    }
  };
}
