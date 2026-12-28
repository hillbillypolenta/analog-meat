/* SPDX-License-Identifier: MIT
 *
 * Unpack and rebuild an Elektron OS file (SysEx around an "ELE3" container),
 * as far as the Analog Heat +FX needs it. A JavaScript port of parts of
 * elektron-firmware-tool, https://github.com/mischa85/elektron-firmware-tool
 * It packs exactly as that tool does, so both give the same file.
 *
 * MIT License
 *
 * Copyright (c) 2026 Marcel Bierling
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

const view = (a) => new DataView(a.buffer, a.byteOffset, a.byteLength);
const align = (n) => (n + 15) & ~15;

export async function sha256(data) {
  return new Uint8Array(await crypto.subtle.digest('SHA-256', data));
}

/* ------------------------------ compression ------------------------------- */

const BIAS = 767, FAR = 3328;           // offsets are stored plus BIAS; from FAR on, a match is one longer
const LONGEST = 2048, FARTHEST = 1 << 20, TRIES = 2048;
const UNREACHED = 0x7fffffff;

/** Unpack a section: an 8-byte header (length and byte sum), then the stream. */
export function unpack(src) {
  let out = new Uint8Array(1 << 20), n = 0, at = 8, tag = 0, last = 1;
  if (src.length < 8) throw new Error('packed section too short');
  const room = (more) => {
    if (n + more <= out.length) return;
    const bigger = new Uint8Array(Math.max(out.length * 2, n + more));
    bigger.set(out);
    out = bigger;
  };
  const byte = () => {
    if (at >= src.length) throw new Error('packed section ends early');
    return src[at++];
  };
  const bit = () => {
    tag = (tag << 1) & 0xffff;
    if ((tag & 0xff) === 0) {
      const b = byte();
      tag = (b << 1) | 1;
      return b >> 7;
    }
    return (tag >> 8) & 1;
  };
  const gamma = () => {
    let v = 1;
    do {
      v = v * 2 + bit();
      if (v > 0x4000000) throw new Error('packed section is damaged');
    } while (!bit());
    return v;
  };
  for (;;) {
    if (bit()) {
      room(1);
      out[n++] = byte();
      continue;
    }
    const g = gamma();
    let off = last;
    if (g !== 2) {
      off = ((g << 8) + byte()) >>> 0;
      if (off === BIAS) return out.slice(0, n);
      off -= BIAS;
      last = off;
    }
    const short = 2 * bit() + bit();
    let len = (short || gamma() + 2) + 1;
    if (off > FAR) len++;
    if (off <= 0 || off > n) throw new Error('packed section is damaged');
    room(len);
    for (; len; len--, n++) out[n] = out[n - off];
  }
}

const gammaCost = (v) => 2 * (31 - Math.clz32(v));

/** Pack a section: the cheapest way to each byte, from the cheapest ways to all before it. */
export function pack(data, progress = () => {}) {
  const len = data.length;
  const head = new Int32Array(1 << 16).fill(-1), prev = new Int32Array(len);
  const cost = new Int32Array(len + 1).fill(UNREACHED);
  const lastOff = new Int32Array(len + 1), from = new Int32Array(len + 1);
  const viaOff = new Int32Array(len + 1), viaLen = new Int32Array(len + 1);   // length 0: a plain byte
  cost[0] = 0;
  lastOff[0] = 1;

  // Matches of `lo` to `hi` bytes from i, `off` back, whose offset costs `base` bits.
  const relax = (i, off, lo, hi, base) => {
    const less = off > FAR ? 2 : 1;
    for (let l = lo; l <= hi; l++) {
      const rest = l - less, c = base + 2 + (rest <= 3 ? 0 : gammaCost(rest - 2)), to = i + l;
      if (c < cost[to]) {
        cost[to] = c;
        lastOff[to] = off;
        from[to] = i;
        viaOff[to] = off;
        viaLen[to] = l;
      }
    }
  };

  for (let i = 0; i < len; i++) {
    if ((i & 0x3fff) === 0) progress(i / len);
    const here = cost[i], recent = lastOff[i], cap = Math.min(len - i, LONGEST);
    if (here + 9 < cost[i + 1]) {
      cost[i + 1] = here + 9;
      lastOff[i + 1] = recent;
      from[i + 1] = i;
      viaLen[i + 1] = 0;
    }
    if (i + 1 >= len) break;
    if (i >= recent) {
      let l = 0;
      while (l < cap && data[i - recent + l] === data[i + l]) l++;
      relax(i, recent, recent > FAR ? 3 : 2, l, here + 3);
    }
    const hash = (data[i] << 8) | data[i + 1];
    let best = 1;
    for (let j = head[hash], tries = TRIES; j >= 0 && tries; j = prev[j], tries--) {
      const off = i - j;
      if (off > FARTHEST || best >= cap) break;
      if (data[j + best] !== data[i + best]) continue;
      let l = 0;
      while (l < cap && data[j + l] === data[i + l]) l++;
      if (l <= best) continue;
      const base = here + 1 + (off === recent ? 2 : gammaCost((off + BIAS) >> 8) + 8);
      relax(i, off, Math.max(best + 1, off > FAR ? 3 : 2), l, base);
      best = l;
    }
    prev[i] = head[hash];
    head[hash] = i;
  }

  const path = [];
  for (let j = len; j > 0; j = from[j]) path.push(j);
  const out = new Uint8Array(8 + len + (len >> 3) + 64);
  let n = 8, tagAt = 0, bits = 0, last = 1;
  const bit = (b) => {
    if (!bits) {
      tagAt = n++;
      bits = 8;
    }
    bits--;
    if (b) out[tagAt] |= 1 << bits;
  };
  const gamma = (v) => {
    for (let i = 30 - Math.clz32(v); i >= 0; i--) {
      bit((v >> i) & 1);
      bit(i === 0);
    }
  };
  for (const to of path.reverse()) {
    if (!viaLen[to]) {
      bit(1);
      out[n++] = data[from[to]];
      continue;
    }
    const off = viaOff[to], rest = viaLen[to] - (off > FAR ? 2 : 1);
    bit(0);
    if (off === last) {
      gamma(2);
    } else {
      gamma((off + BIAS) >> 8);
      out[n++] = (off + BIAS) & 0xff;
      last = off;
    }
    bit(rest <= 3 && rest >> 1);
    bit(rest <= 3 && rest & 1);
    if (rest > 3) gamma(rest - 2);
  }
  bit(0);                               // the end: an offset that wraps around to BIAS
  gamma(0x1000002);
  out[n++] = 0xff;
  let sum = 0;
  for (let i = 8; i < n; i++) sum += out[i];
  view(out).setUint32(0, n - 8);
  view(out).setUint32(4, sum);
  progress(1);
  return out.slice(0, n);
}

/* --------------------------------- SysEx ---------------------------------- */

const PACKET = 126, HEADER = 9, SPAN = 119, CARRIES = 101;     // bytes of a data packet, without F0 and F7

function checksum(packet, seed) {
  let sum = seed;
  for (let i = 0; i < SPAN; i++) sum += packet[6 + i] ^ (seed + i);
  return sum & 0x7f;
}

/** A .syx file -> its container, and what is needed to wrap one again. */
export function fromSysex(file) {
  const out = new Uint8Array(file.length);
  let n = 0, marker = null;
  for (let at = file.indexOf(0xf0); at >= 0; at = file.indexOf(0xf0, at)) {
    const end = file.indexOf(0xf7, at);
    if (end < 0) break;
    const m = file.subarray(at + 1, end);
    at = end + 1;
    if (m[5] === 0x7f && m.length === 14) marker ??= m.slice();
    if (m[5] !== 0x7e || m.length !== PACKET) continue;
    if (!marker || checksum(m, marker[7]) !== m[PACKET - 1]) throw new Error('the .syx file is damaged');
    for (let k = HEADER; k < PACKET - 1; k += 8)
      for (let i = 0; i < 7 && k + 1 + i < PACKET - 1; i++)
        out[n++] = m[k + 1 + i] | (((m[k] >> (6 - i)) & 1) << 7);
  }
  if (!marker || n < 8) throw new Error('not an Elektron OS file');
  const size = view(out).getUint32(0);
  if (8 + size > n) throw new Error('the .syx file is not complete');
  return { container: out.slice(8, 8 + size), marker };
}

/** A container -> a .syx file; `marker` as fromSysex() gave it. */
export function toSysex(container, marker) {
  const count = Math.floor((8 + container.length) / CARRIES) + 1;
  const stream = new Uint8Array(count * CARRIES);
  const words = view(container);
  let sum = 0;
  for (let k = 0; 4 * k + 4 <= container.length; k++) sum = (sum + ((k + 1) ^ words.getUint32(4 * k))) >>> 0;
  view(stream).setUint32(0, container.length);
  view(stream).setUint32(4, sum);
  stream.set(container, 8);

  const out = new Uint8Array(2 * 16 + count * (PACKET + 2));
  let n = 0;
  const send = (body) => {
    out[n] = 0xf0;
    out.set(body, n + 1);
    n += body.length + 2;
    out[n - 1] = 0xf7;
  };
  const mark = (kind) => {
    const m = marker.slice();
    m[6] = kind;
    m.set([(count >> 14) & 0x7f, (count >> 7) & 0x7f, count & 0x7f], 11);
    send(m);
  };
  mark(1);
  const p = new Uint8Array(PACKET);
  p.set(marker.subarray(0, 5));
  p[5] = 0x7e;
  for (let k = 0; k < count; k++) {
    const seq = marker[10] + k, block = ((marker[8] << 7) | marker[9]) + (seq >> 7);
    p.set([(block >> 7) & 0x7f, block & 0x7f, seq & 0x7f], 6);
    let o = HEADER;
    for (let i = 0; i < CARRIES; i += 7) {
      const group = stream.subarray(k * CARRIES + i, Math.min(k * CARRIES + i + 7, (k + 1) * CARRIES));
      const top = o++;
      p[top] = 0;
      group.forEach((v, j) => {
        p[top] |= (v >> 7) << (6 - j);
        p[o++] = v & 0x7f;
      });
    }
    p[PACKET - 1] = checksum(p, marker[7]);
    send(p);
  }
  mark(2);
  return out;
}

/* ------------------------------- container -------------------------------- */

/** -> [{ entry, id, offset, data }], in the order they are stored */
export function sections(container) {
  const v = view(container), found = [];
  if (String.fromCharCode(...container.subarray(0, 4)) !== 'ELE3') throw new Error('not an ELE3 container');
  for (let i = 0; i < v.getUint32(0x1c); i++) {
    const entry = 0x20 + 16 * i, offset = v.getUint32(entry + 4), length = v.getUint32(entry + 8);
    if (offset + length > container.length) throw new Error('a section lies outside the file');
    found.push({ entry, id: v.getUint32(entry), offset, data: container.subarray(offset, offset + length) });
  }
  return found.sort((a, b) => a.offset - b.offset);
}

/** Put a new packed section `id` in a container. */
export function replaceSection(container, id, packed) {
  const all = sections(container), last = all[all.length - 1];
  // Some models have a digest after the last section. The +FX has none.
  if (align(last.offset + last.data.length) !== container.length) throw new Error('unexpected data after the sections');
  const out = new Uint8Array(container.length + packed.length + 64), v = view(out);
  let at = all[0].offset;
  out.set(container.subarray(0, at));
  for (const s of all) {
    const data = s.id === id ? packed : s.data;
    at = align(at);
    out.set(data, at);
    v.setUint32(s.entry + 4, at);
    v.setUint32(s.entry + 8, data.length);
    at += data.length;
  }
  return out.slice(0, align(at));
}
