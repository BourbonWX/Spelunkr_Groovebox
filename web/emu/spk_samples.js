// SPDX-License-Identifier: GPL-3.0-only
// The Spelunkr groovebox's user samples (Ed, Nov 22 2026): made in the page (the SAMPLES panel), played by the
// device (felucca_web.c web_spk_*, core.h SPK_NU). A sample is mono, 22.05 kHz: the whole (trimmed) and its slices,
// each encoded IMA ADPCM from a fresh state. Kept in the page: the browser's storage (IndexedDB) and the project file.
// The ADPCM is the FM-1 editor's (web/editor.html imaEncode, a port of tools/sampleio.py).

export const RATE = 22050, NSLOT = 8, NSLICE = 12, MAX_SECONDS = 30, CHOP_KEY = 48;
// (Nov 27 2026, Ed: "keep chopped samples to just 12 per track and then also apply end marks to chops": a CHOP is a
// start and an end of its own, gaps allowed; 12 a sample, one octave, C3..B3; a track's BANK B, another sample's 12, on
// C4..B4: eng_sample.c. The device still takes up to 24, so a slot made before plays as it did until it's edited)

const IMA_STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
  97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
  724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
  4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
  18500, 20350, 22385, 24623, 27086, 29794, 32767];
const IMA_IDX = [-1, -1, -1, -1, 2, 4, 6, 8];

/* Int16 samples -> IMA ADPCM bytes, 4 bit, low nibble first, from predictor 0 / index 0 */
export function imaEncode(s) {
  let pred = 0, idx = 0;
  const out = new Uint8Array((s.length + 1) >> 1);
  for (let n = 0; n < s.length; n++) {
    const step = IMA_STEP[idx];
    let diff = s[n] - pred, code = 0;
    if (diff < 0) { code = 8; diff = -diff; }
    let vd = step >> 3;
    if (diff >= step) { code |= 4; diff -= step; vd += step; }
    if (diff >= step >> 1) { code |= 2; diff -= step >> 1; vd += step >> 1; }
    if (diff >= step >> 2) { code |= 1; vd += step >> 2; }
    pred = Math.max(-32768, Math.min(32767, code & 8 ? pred - vd : pred + vd));
    idx = Math.max(0, Math.min(88, idx + IMA_IDX[code & 7]));
    out[n >> 1] |= n & 1 ? code << 4 : code;
  }
  return out;
}

/* Float32 (-1..1) -> Int16, a short fade at both ends (no click where a slice was cut) */
export function toInt16(x, fade = 32) {
  const n = x.length, out = new Int16Array(n), f = Math.min(fade, n >> 1);
  for (let i = 0; i < n; i++) {
    let g = 1;
    if (i < f) g = i / f;
    else if (i >= n - f) g = (n - 1 - i) / f;
    out[i] = Math.max(-32768, Math.min(32767, Math.round(x[i] * g * 32767)));
  }
  return out;
}

/* starts (ascending; each runs to the next or the end) -> chops [[start, end], ..] (the form before end marks) */
export function chopsOfStarts(starts, len) {
  const s = [...new Set(starts.map((v) => Math.max(0, Math.min(len - 2, Math.round(v)))))].sort((a, b) => a - b);
  return s.map((a, i) => [a, i + 1 < s.length ? s[i + 1] : len]);
}
/* chops as played: in order of their starts, each inside 0..len and at least 32 samples long, NSLICE at most */
export function chopsClean(chops, len) {
  return chops.map(([a, b]) => [Math.max(0, Math.min(len - 32, Math.round(a))), Math.max(0, Math.min(len, Math.round(b)))])
    .filter(([a, b]) => b - a >= 32).sort((x, y) => x[0] - y[0]).slice(0, NSLICE);
}
/* a sample: pcm (Float32 at RATE, already trimmed), its chops ([start, end] sample indexes into pcm; plain starts, as
 * before end marks, run each to the next), root (MIDI note) -> {data, meta} for web_spk_* */
export const SLOT_CAP = 704 * 1024;                // (felucca_web.c SPK_CAP: a slot's bytes)
/* VOLUME (Ed, Dec 1 2026: "a simple volume editor in the sample section"): a slot's level in dB, kept with the sample
 * (toStored / fromStored: IndexedDB, SAVE PROJECT, share codes) and put in when it's built: the PCM itself stays as it was */
export const VOL_MIN = -24, VOL_MAX = 12;
export const volOf = (v) => (Number.isFinite(+v) ? Math.max(VOL_MIN, Math.min(VOL_MAX, Math.round(+v))) : 0);
export const volGain = (v) => Math.pow(10, volOf(v) / 20);
export function buildSlot(pcm, chops, root, cap = SLOT_CAP, gain = 1, fit = 1) {
  if (gain !== 1) { const g = pcm.slice(); for (let i = 0; i < g.length; i++) g[i] *= gain; pcm = g; }   // (toInt16 clips)
  const c = chopsClean(chops.length && typeof chops[0] === "number" ? chopsOfStarts(chops, pcm.length) : chops, pcm.length);
  const blocks = [imaEncode(toInt16(pcm, 64))], meta = [pcm.length, Math.round(root * 16), c.length, 0];
  let off = blocks[0].length + (blocks[0].length & 1);
  for (let i = 0; i < c.length; i++) {
    const [a, end] = c[i], b = imaEncode(toInt16(pcm.subarray(a, end)));
    meta.push(off, end - a);
    blocks.push(b);
    off += b.length + (b.length & 1);
  }
  // REV (Nov 27, a chop bank's REVERSE): each chop again, backwards, after them, when the slot has the room (meta[3]: how
  // many; 0: this sample can't reverse, about 20 s of chops at most). ADPCM plays forwards only, so it's stored turned
  const rev = c.map(([a, end]) => imaEncode(toInt16(pcm.slice(a, end).reverse())));
  const need = rev.reduce((n, b) => n + b.length + (b.length & 1), 0);
  if (c.length && off + need <= cap) {
    meta[3] = c.length;
    rev.forEach((b, i) => { meta.push(off, c[i][1] - c[i][0]); blocks.push(b); off += b.length + (b.length & 1); });
  }
  const data = new Uint8Array(off);
  let o = 0;
  for (const b of blocks) { data.set(b, o); o += b.length + (b.length & 1); }
  return { data, meta, rate: Math.round(32768 * fitOf(fit)) };
}
/* MATCH TEMPO (Ed, Dec 2: a loop that drifts from the drums): the whole bars a sample of len samples is, at a whole BPM.
 * Of 1, 2, 4 or 8 bars (4/4) the one whose tempo is nearest bpm (the song's) inside 70..170, else nearest it; the BPM
 * is that rounded, and fit the speed it's played at (fitOf: a percent or so) so it is those bars exactly */
export const FIT_MIN = 0.9, FIT_MAX = 1.1;
/* a loop's length: the whole file while its trim is the one it came in with (autoTrim cuts a quiet tail, and a loop's
 * bars run to the file's end); the trimmed part once you've moved the trim yourself */
export function loopLen(s) {
  const t = s.trim || [0, s.pcm.length], a = autoTrim(s.pcm);
  return t[0] === a[0] && t[1] === a[1] ? s.pcm.length : t[1] - t[0];
}
/* what a share code keeps of a slot besides its sound: the pads' order and MATCH TEMPO's trim, when they're set */
export function slotExtras(s) { return { ...(padsOf(s.pads) ? { pads: s.pads.slice() } : {}), ...(fitOf(s.fit) !== 1 ? { fit: fitOf(s.fit) } : {}) }; }
export function fitOf(f) { const v = +f; return Number.isFinite(v) && v >= FIT_MIN && v <= FIT_MAX ? v : 1; }
export function matchTempo(len, bpm = 120, lo = 40, hi = 240) {
  const sec = len / RATE;
  if (!(sec > 0.2)) return null;
  const opts = [1, 2, 4, 8].map((bars) => ({ bars, exact: bars * 240 / sec }));
  const ins = opts.filter((o) => o.exact >= 70 && o.exact <= 170), pool = ins.length ? ins : opts;
  const o = pool.reduce((m, x) => (Math.abs(x.exact - bpm) < Math.abs(m.exact - bpm) ? x : m));
  const whole = Math.min(hi, Math.max(lo, Math.round(o.exact))), fit = whole / o.exact;
  if (fit < FIT_MIN || fit > FIT_MAX) return null;
  return { bars: o.bars, exact: o.exact, bpm: whole, fit };
}

/* slot k of the device (the wasm's exports) <- a built slot and a name; 0 ok, 1 refused (too long) */
export function putSlot(ex, k, built, name) {
  ex.web_spk_clear(k);
  if (!built) return 0;
  const rc = putSlotData(ex, k, built, name);
  if (!rc && built.rate && ex.web_spk_rate) ex.web_spk_rate(k, built.rate);
  return rc;
}
function putSlotData(ex, k, built, name) {
  if (built.data.length > ex.web_spk_cap()) return 1;
  new Uint8Array(ex.memory.buffer, ex.web_spk_data(k), built.data.length).set(built.data);
  new Uint32Array(ex.memory.buffer, ex.web_spk_meta(), built.meta.length).set(built.meta);
  const nm = new TextEncoder().encode(String(name || "").toUpperCase().replace(/[^\x20-\x7E]/g, "").slice(0, 8) + "\0");
  new Uint8Array(ex.memory.buffer, ex.web_spk_name(), 16).set(nm.subarray(0, 16));
  return ex.web_spk_commit(k);
}

/* slice starts: n equal parts of len samples */
export function sliceEqual(len, n) { return Array.from({ length: n }, (_, i) => Math.round(i * len / n)); }
/* chops: n equal parts of len samples, end to end */
export function chopEqual(len, n) { return chopsOfStarts(sliceEqual(len, n), len); }
/* chops at the hits (sliceTransients), each ending where its sound dies away (its level under a tenth of its own peak
 * for 30 ms: the tail it rings with kept), or at the next hit */
export function chopHits(pcm, max = NSLICE) {
  const st = sliceTransients(pcm, max), hop = 128, quiet = Math.round(0.03 * RATE / hop);
  return st.map((a, i) => {
    const lim = i + 1 < st.length ? st[i + 1] : pcm.length;
    let pk = 0, end = lim, run = 0;
    for (let h = a; h + hop <= lim; h += hop) {
      let e = 0;
      for (let j = h; j < h + hop; j++) e = Math.max(e, Math.abs(pcm[j]));
      pk = Math.max(pk, e);
      if (h - a > 0.05 * RATE && e < pk * 0.1) { if (++run >= quiet) { end = Math.min(lim, h + hop); break; } } else run = 0;
    }
    return [a, end];
  });
}

/* slice starts at the hits: where the short-term energy jumps over the slower one (an onset), at least minGap
 * seconds apart, the strongest up to max; always one at 0 */
export function sliceTransients(pcm, max = 16, minGap = 0.08) {
  const hop = 256, nh = Math.floor(pcm.length / hop), e = new Float32Array(nh);
  for (let h = 0; h < nh; h++) { let s = 0; for (let i = h * hop; i < (h + 1) * hop; i++) s += pcm[i] * pcm[i]; e[h] = Math.sqrt(s / hop); }
  const cand = [], emax = e.reduce((m, v) => Math.max(m, v), 0) || 1;
  let slow = e[0] || 0;
  for (let h = 1; h < nh; h++) {                  // (a rise of 8 % of the loudest, a third over the recent level)
    const rise = e[h] - e[h - 1];
    if (rise > 0.08 * emax && e[h] > slow * 1.3) cand.push([rise, h * hop]);
    slow = slow * 0.85 + e[h] * 0.15;
  }
  cand.sort((a, b) => b[0] - a[0]);
  const first = attackAt(pcm, 256, 256), gap = minGap * RATE, picked = [first < 0.02 * RATE ? first : 0];   // (the first chop as tight)
  for (const [, at] of cand) {
    if (picked.length >= max) break;
    if (picked.every((p) => Math.abs(p - at) >= gap)) picked.push(attackAt(pcm, at, hop));
  }
  return picked.sort((a, b) => a - b);
}
/* the attack in the window a rise was seen in (Ed, Dec 2: "my samples don't stay locked in time": a chop started up to
 * 12 ms before its hit, a different amount each): the first sample over a fifth of the hit's peak (and well over the
 * quiet before it), from the window before; a millisecond before that */
export function attackAt(pcm, at, hop = 256) {
  const a = Math.max(0, at - hop), b = Math.min(pcm.length, at + 2 * hop);
  let pk = 0, fl = 0;
  for (let i = a; i < b; i++) pk = Math.max(pk, Math.abs(pcm[i]));
  for (let i = Math.max(0, a - hop); i < a; i++) fl = Math.max(fl, Math.abs(pcm[i]));
  const th = Math.max(pk * 0.2, fl * 1.5);
  let i = a; while (i < b && Math.abs(pcm[i]) <= th) i++;
  if (i >= b) return Math.max(0, at - 64);
  return Math.max(0, i - Math.round(0.001 * RATE));
}

/* where the sound is: from a little before the first sample over rel of the peak to the last one */
export function autoTrim(pcm, rel = 0.02) {
  let pk = 0;
  for (const v of pcm) pk = Math.max(pk, Math.abs(v));
  const th = pk * rel;
  let a = 0, b = pcm.length;
  while (a < b && Math.abs(pcm[a]) < th) a++;
  while (b > a && Math.abs(pcm[b - 1]) < th) b--;
  return [Math.max(0, a - Math.round(0.005 * RATE)), Math.min(pcm.length, b + Math.round(0.02 * RATE))];
}

/* the root from a file name ("piano_C4", "F#3"; C4 = 60), else 60 */
export function rootFromName(name) {
  const m = /(?:^|[^A-Za-z])([A-Ga-g])([#b]?)(-?\d)(?!\d)/.exec(String(name).replace(/\.[^.]*$/, ""));
  if (!m) return 60;
  const NOTE = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
  return Math.max(0, Math.min(127, 12 * (+m[3] + 1) + NOTE[m[1].toUpperCase()] + (m[2] === "#" ? 1 : m[2] === "b" ? -1 : 0)));
}

/* the stored form (IndexedDB, the project file): {name, root, chops, starts (the chops' starts, for a page before end
 * marks), pcm (Int16 at RATE, base64 in JSON)}; read back: chops null in one stored before end marks (the page makes them) */
export function toStored(s) {
  return { name: s.name, root: s.root, vol: volOf(s.vol), chops: s.chops.map((c) => c.slice()), starts: s.chops.map((c) => c[0]), pcm16: toInt16(s.pcm, 0),
           ...(padsOf(s.pads) ? { pads: s.pads.slice() } : {}), ...(fitOf(s.fit) !== 1 ? { fit: fitOf(s.fit) } : {}) };
}
/* the pads' order (Ed, Dec 2: /studio's ARRANGE): pads[p] = the chop pad p plays, a shuffle of 0..NSLICE-1; null: in order */
export function padsOf(a) {
  if (!Array.isArray(a) || a.length !== NSLICE) return null;
  const seen = new Set(a.map((x) => x | 0)); return seen.size === NSLICE && a.every((x) => (x | 0) === x && x >= 0 && x < NSLICE) ? a : null;
}
export function fromStored(o) {
  const p16 = o.pcm16 instanceof Int16Array ? o.pcm16 : new Int16Array(o.pcm16), pcm = new Float32Array(p16.length);
  for (let i = 0; i < p16.length; i++) pcm[i] = p16[i] / 32768;
  return { name: String(o.name || ""), root: o.root ?? 60, vol: volOf(o.vol), starts: Array.isArray(o.starts) ? o.starts.slice() : [0],
           chops: Array.isArray(o.chops) ? o.chops.filter((c) => Array.isArray(c) && c.length === 2).map((c) => [+c[0], +c[1]]) : null, pcm,
           ...(padsOf(o.pads) ? { pads: o.pads.slice() } : {}), ...(fitOf(o.fit) !== 1 ? { fit: fitOf(o.fit) } : {}) };
}
export function b64of(u8) { let s = ""; for (let i = 0; i < u8.length; i += 4096) s += String.fromCharCode.apply(null, u8.subarray(i, i + 4096)); return btoa(s); }
export function u8of(b64) { return Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)); }

/* ---- WAV files read here, not by the browser (Ed, Nov 22: a 100 MB+ file came out as static): a browser decodes the
 * whole file before the first 30 seconds are taken (seconds of waiting, hundreds of MB), and some WAVs it gets wrong
 * (64-bit float: Firefox plays noise, Chrome refuses it). Here only the header and the first maxSec seconds are read
 * (File.slice), any PCM (8, 16, 24, 32-bit) or float (32, 64-bit), plain, WAVE_FORMAT_EXTENSIBLE or RF64; mixed to
 * mono. Returns { rate, frames (Float32Array, mono), seconds (the whole file's) } or throws Error(what's wrong). */
const ascii = (u8, o, n) => String.fromCharCode(...u8.subarray(o, o + n));
export async function readWav(file, maxSec = MAX_SECONDS) {
  let head = new Uint8Array(await file.slice(0, Math.min(file.size, 1 << 16)).arrayBuffer());
  const riff = ascii(head, 0, 4);
  if (head.length < 12 || (riff !== "RIFF" && riff !== "RF64") || ascii(head, 8, 4) !== "WAVE") throw new Error("not a WAV file");
  let fmt = null, dataAt = -1, dataLen = 0, ds64 = 0;
  for (let o = 12; ;) {
    if (o + 8 > head.length) {                                   // (a big chunk before the data: read further)
      if (o + 8 > file.size || head.length >= 1 << 24) break;
      head = new Uint8Array(await file.slice(0, Math.min(file.size, Math.max(o + 4096, head.length * 4))).arrayBuffer());
      continue;
    }
    const dv = new DataView(head.buffer), id = ascii(head, o, 4), sz = dv.getUint32(o + 4, true);
    if (id === "ds64" && o + 8 + 16 <= head.length) ds64 = dv.getUint32(o + 8 + 8, true) + dv.getUint32(o + 8 + 12, true) * 2 ** 32;
    if (id === "fmt " && o + 8 + 16 <= head.length) {
      let tag = dv.getUint16(o + 8, true);
      const bits = dv.getUint16(o + 22, true);
      if (tag === 0xFFFE && sz >= 40 && o + 8 + 26 <= head.length) tag = dv.getUint16(o + 8 + 24, true);   // (the subformat)
      fmt = { tag, ch: dv.getUint16(o + 10, true), rate: dv.getUint32(o + 12, true), align: dv.getUint16(o + 20, true), bits };
    }
    if (id === "data") {
      dataAt = o + 8;
      dataLen = sz === 0xFFFFFFFF && ds64 ? ds64 : sz;
      if (!dataLen || dataAt + dataLen > file.size) dataLen = file.size - dataAt;   // (a size left 0 or too big: to the end)
      break;
    }
    o += 8 + sz + (sz & 1);
  }
  if (!fmt) throw new Error("its header has no format");
  if (dataAt < 0) throw new Error("it has no sound in it");
  const { tag, ch, rate, bits } = fmt, bps = bits >> 3, align = fmt.align || ch * bps;
  const ok = (tag === 1 && [8, 16, 24, 32].includes(bits)) || (tag === 3 && (bits === 32 || bits === 64));
  if (!ok || !ch || !rate || rate < 1000 || rate > 768000) throw new Error(`its kind of WAV (format ${tag}, ${bits}-bit) can't be read: save it as a 16 or 24-bit WAV`);
  const total = Math.floor(dataLen / align), n = Math.min(total, Math.ceil(rate * maxSec));
  const raw = new Uint8Array(await file.slice(dataAt, dataAt + n * align).arrayBuffer()), dv = new DataView(raw.buffer);
  const frames = new Float32Array(Math.floor(raw.length / align)), g = 1 / ch;
  for (let i = 0; i < frames.length; i++) {
    let sum = 0;
    for (let c = 0, o = i * align; c < ch; c++, o += bps) {
      let v;
      if (tag === 3) v = bits === 32 ? dv.getFloat32(o, true) : dv.getFloat64(o, true);
      else if (bits === 8) v = (raw[o] - 128) / 128;
      else if (bits === 16) v = dv.getInt16(o, true) / 32768;
      else if (bits === 24) v = ((raw[o] | raw[o + 1] << 8 | raw[o + 2] << 16) << 8 >> 8) / 8388608;
      else v = dv.getInt32(o, true) / 2147483648;
      sum += Number.isFinite(v) ? v : 0;
    }
    frames[i] = sum * g;
  }
  return { rate, frames, seconds: total / rate };
}
/* mono frames at `rate` -> RATE: the browser's own resampler (an OfflineAudioContext), else linear */
export async function resample(frames, rate) {
  if (rate === RATE || !frames.length) return frames.slice();
  const n = Math.max(1, Math.round(frames.length * RATE / rate));
  try {
    const off = new OfflineAudioContext(1, n, RATE), buf = off.createBuffer(1, frames.length, rate);
    buf.copyToChannel(frames, 0);
    const src = off.createBufferSource();
    src.buffer = buf; src.connect(off.destination); src.start();
    return (await off.startRendering()).getChannelData(0).slice();
  } catch {
    const out = new Float32Array(n), k = rate / RATE;
    for (let i = 0; i < n; i++) { const x = i * k, j = Math.floor(x), f = x - j; out[i] = (frames[j] || 0) * (1 - f) + (frames[j + 1] ?? frames[j] ?? 0) * f; }
    return out;
  }
}
/* RESAMPLE (Dec 3): the device's take (stereo at its rate) -> a slot's sample: mono at RATE, at most MAX_SECONDS, peak
 * -1 dB, the whole of it kept (no trim: a loop stays exactly its length) and chopped at its hits */
export async function resampledSample(l, r, rate, name) {
  const n = Math.min(l.length, r.length), mono = new Float32Array(n);
  for (let i = 0; i < n; i++) mono[i] = (l[i] + r[i]) * 0.5;
  let pcm = await resample(mono, rate);
  const cut = pcm.length > RATE * MAX_SECONDS;
  if (cut) pcm = pcm.slice(0, RATE * MAX_SECONDS);
  let pk = 0;
  for (const v of pcm) pk = Math.max(pk, Math.abs(v));
  if (pk > 0) for (let i = 0; i < pcm.length; i++) pcm[i] *= 0.9 / pk;
  const s = { name: String(name).toUpperCase().replace(/[^A-Z0-9 _-]/g, "").trim().slice(0, 8).trim() || "RESAMPLE", root: 60, pcm, trim: [0, pcm.length], chops: [] };
  s.chops = pk > 0 ? chopHits(pcm) : [[0, pcm.length]];
  return { s, cut, silent: !(pk > 1e-4) };
}
/* the share of samples that aren't numbers, and those set to 0 (a file the browser got wrong) */
export function cleanPcm(pcm) {
  let bad = 0;
  for (let i = 0; i < pcm.length; i++) if (!Number.isFinite(pcm[i])) { pcm[i] = 0; bad++; }
  return pcm.length ? bad / pcm.length : 0;
}

/* DIG A CRATE (Ed, Dec 1 2026: "what we did for the Kmart 'Dig A Tape' only this will be 'Dig a Crate' ... it'll just
 * pick one file at random and put it in the sample bank"): one break, whole, from a crate of breaks at the Internet
 * Archive. The list comes from archive.org's metadata (CORS *, cached a week); the file is the original WAV (read
 * here by readWav: the same samples in every browser, so a code's listener gets the very same sound), its first 30 s
 * at most (a Range). The slot keeps where it came from: src {k: "crate", id, f, t, n}; never stored on our servers. */
export const CRATES = [
  { id: "bag-of-items-all-the-breaks-1-2-3", title: "All The Breaks Vol. 1, 2, 3", by: "Bag of Items" },
];
const CRATE_KEY = "spelunkr-groovebox-crates", CRATE_DAYS = 7, CRATE_MAX = 6 << 20;
const archUrl = (id, f) => `https://archive.org/download/${encodeURIComponent(id)}/${String(f).split("/").map(encodeURIComponent).join("/")}`;
export const cratePage = (id) => `https://archive.org/details/${encodeURIComponent(id)}`;
export function crateSrcOk(o) {                    // (a code's or a file's src, checked)
  if (!o || o.k !== "crate") return null;
  const id = String(o.id || ""), f = String(o.f || ""), n = Math.floor(+o.n);
  if (!CRATES.some((c) => c.id === id) || !f || f.length > 300 || /(^|\/)\.\.(\/|$)/.test(f) || !/\.wav$/i.test(f)) return null;
  if (!(n > 44 && n <= CRATE_MAX)) return null;
  return { k: "crate", id, f, n, t: String(o.t || f).slice(0, 160) };
}
async function crateFiles(id) {
  try {
    const c = JSON.parse(localStorage.getItem(CRATE_KEY) || "null");
    if (c && c[id] && c[id].at > Date.now() - CRATE_DAYS * 864e5 && c[id].files.length) return c[id].files;
  } catch {}
  const r = await fetch(`https://archive.org/metadata/${encodeURIComponent(id)}`);
  if (!r.ok) throw new Error(`archive.org said ${r.status}`);
  const j = await r.json();
  const files = (j.files || []).filter((f) => /\.wav$/i.test(f.name) && +f.size > 44)
    .map((f) => ({ f: f.name, b: +f.size }));
  if (!files.length) throw new Error("that crate is empty");
  try { const c = JSON.parse(localStorage.getItem(CRATE_KEY) || "{}") || {}; c[id] = { at: Date.now(), files }; localStorage.setItem(CRATE_KEY, JSON.stringify(c)); } catch {}
  return files;
}
const crateTitle = (f) => String(f).split("/").pop().replace(/\.wav$/i, "");
/* a crate's break as a src (picked at random) */
export async function cratePick() {
  const crate = CRATES[Math.floor(Math.random() * CRATES.length)], files = await crateFiles(crate.id);
  const x = files[Math.floor(Math.random() * files.length)];
  return crateSrcOk({ k: "crate", id: crate.id, f: x.f, n: Math.min(x.b, CRATE_MAX), t: crateTitle(x.f) });
}
/* a crate src's sound: mono frames at RATE, 30 s at most */
export async function crateSound(src) {
  const r = await fetch(archUrl(src.id, src.f), { headers: { Range: `bytes=0-${src.n - 1}` } });
  if (r.status !== 206 && r.status !== 200) throw new Error(`archive.org said ${r.status}`);
  let u8 = new Uint8Array(await r.arrayBuffer());
  if (u8.length > src.n) u8 = u8.subarray(0, src.n);
  const { rate, frames } = await readWav(new Blob([u8]));
  const pcm = await resample(frames, rate);
  if (pcm.length < RATE * 0.25) throw new Error("that break came out too short");
  return pcm.slice(0, RATE * MAX_SECONDS);
}
/* the slot's name (8 letters) from the break's title: "04 The Honeydrippers - Impeach the President" -> IMPEACH */
export function crateName(t) {
  const song = String(t).includes(" - ") ? String(t).split(" - ").slice(1).join(" ") : String(t).replace(/^\d+\s*/, "");
  const w = song.toUpperCase().replace(/\(.*?\)/g, " ").replace(/[^A-Z0-9 ]/g, "").split(/\s+/).filter(Boolean);
  let s = "";
  const k = [];
  for (const x of w) { if (!k.length || [...k, x].join(" ").length <= 8) k.push(x); else break; }
  while (k.length > 1 && /^(THE|A|AN|OF|TO|IN|ON|AND|MY|YOUR|FROM)$/.test(k[k.length - 1])) k.pop();   // (not "TAKE THE")
  return (k.join(" ") || "BREAK").slice(0, 8);
}
export function crateCredit(src) {                 // -> [title, page, the words after it]
  const c = CRATES.find((x) => x.id === src.id) || { title: src.id, by: "" };
  return [src.t, cratePage(src.id), `: from ${c.title}${c.by ? ` (${c.by})` : ""}, a crate of breaks at the Internet Archive. These are other artists' records: chop away, but clear the sample before you release music that uses it. When shared through a code, the listener's browser fetches the same break from the Internet Archive; it's never stored on our servers.`];
}
