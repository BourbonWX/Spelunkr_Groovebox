// SPDX-License-Identifier: GPL-3.0-only
// MY SAMPLES, both layouts' (Ed, Dec 13: "one main underlying Groovebox and then classic and studio reference the same
// underlying code"): the eight slots kept in this browser (IndexedDB), a slot as stored and read back, its chops as
// played, the slot as the engine takes it, a sound file read in, DIG A TAPE and DIG A CRATE, and a shared sample's sound
// (its own, or dug up again). The pages keep their SAMPLER screens and words. Before Dec 14 index.html and studio.html
// each had a copy, and they had drifted (the Studio read a file of any size whole, and didn't check a tape's source
// when it dug one)
import * as SPK from "./spk_samples.js";

// ------------------------------------------------------------------ the slots, kept in this browser
/** {all(), put(k, v)}: IndexedDB "spelunkr-groovebox" / "samples"; off() true: nothing written (SAFE START) */
export function slotStore(off = () => false, name = "spelunkr-groovebox", store = "samples") {
  const open = () => new Promise((res, rej) => {
    const r = indexedDB.open(name, 1);
    r.onupgradeneeded = () => r.result.createObjectStore(store);
    r.onsuccess = () => res(r.result);
    r.onerror = () => rej(r.error);
  });
  return {
    async all() {
      try {
        const db = await open();
        return await new Promise((res) => {
          const out = {}, c = db.transaction(store).objectStore(store).openCursor();
          c.onsuccess = () => { const cur = c.result; if (cur) { out[cur.key] = cur.value; cur.continue(); } else res(out); };
          c.onerror = () => res(out);
        });
      } catch { return {}; }
    },
    async put(k, v) {
      if (off()) return;
      try {
        const db = await open();
        await new Promise((res) => {
          const tx = db.transaction(store, "readwrite");
          if (v) tx.objectStore(store).put(v, k); else tx.objectStore(store).delete(k);
          tx.oncomplete = tx.onerror = tx.onabort = () => res();
        });
      } catch {}
    },
  };
}

// ------------------------------------------------------------------ a slot: stored, read back, played
export const stored = (s) => s && { ...SPK.toStored(s), trim: s.trim.slice(), ...(s.src ? { src: { ...s.src } } : {}) };
/** a slot read back (IndexedDB, a file, a code); its tape's or crate's source checked */
export function unstored(o) {
  const s = SPK.fromStored(o);
  s.trim = Array.isArray(o.trim) ? o.trim.slice() : [0, s.pcm.length];
  if (!s.chops) {                                         // (stored before end marks: each slice to the next, the first 12)
    const st = [s.trim[0], ...(s.starts || []).filter((x) => x > s.trim[0] + 64 && x < s.trim[1] - 64)];
    s.chops = st.map((a, i) => [a, i + 1 < st.length ? st[i + 1] : s.trim[1]]).slice(0, SPK.NSLICE);
  }
  delete s.starts;
  if (o.src && typeof o.src === "object") s.src = srcOk(o.src);
  return s;
}
/** the chops as played: the ones inside the trim (an end past it stops there), in order; none: the whole trimmed sample */
export function chopsOf(s) {
  const [t0, t1] = s.trim, c = s.chops.map(([a, b]) => [Math.max(a, t0), Math.min(b, t1)]).filter(([a, b]) => b - a >= 64)
    .sort((x, y) => x[0] - y[0]).slice(0, SPK.NSLICE);
  return c.length ? c : [[t0, t1]];
}
/** the slot as the engine takes it (spk_samples.js buildSlot): {data, meta, rate} */
export function built(s) {
  const [a, b] = s.trim;
  return SPK.buildSlot(s.pcm.subarray(a, b), chopsOf(s).map(([x, y]) => [x - a, y - a]), s.root, undefined, SPK.volGain(s.vol), s.fit);
}
/** mono PCM at RATE as a new slot: as loud as the rest (its peak at -1 dB), trimmed, chopped at the hits */
export function take(pcm, base, k = 0) {
  normalize(pcm);
  const trim = SPK.autoTrim(pcm);
  // (the name trimmed after the cut to 8 too: "my loop C3" is MY LOOP, not "MY LOOP ")
  const s = { name: base.toUpperCase().replace(/[^A-Z0-9 _-]/g, "").trim().slice(0, 8).trim() || `USER ${k + 1}`, root: SPK.rootFromName(base), pcm, trim, chops: [] };
  s.chops = SPK.chopHits(pcm.subarray(trim[0], trim[1])).map(([x, y]) => [x + trim[0], y + trim[0]]);
  return s;
}
function normalize(pcm) {
  let pk = 0;
  for (const v of pcm) pk = Math.max(pk, Math.abs(v));
  if (pk > 0) for (let i = 0; i < pcm.length; i++) pcm[i] *= 0.9 / pk;
  return pcm;
}

// ------------------------------------------------------------------ a sound file read in
/** a compressed file decoded at RATE, mono: {pcm (at most MAX_SECONDS), seconds (all of it)} */
export async function decode(blob) {
  const off = new OfflineAudioContext(1, 1, SPK.RATE);        // (decoded at RATE: the browser resamples it)
  const ab = await off.decodeAudioData(await blob.arrayBuffer());
  const n = Math.min(ab.length, SPK.RATE * SPK.MAX_SECONDS), pcm = new Float32Array(n);
  for (let c = 0; c < ab.numberOfChannels; c++) {
    const d = ab.getChannelData(c);
    for (let i = 0; i < n; i++) pcm[i] += d[i] / ab.numberOfChannels;
  }
  return { pcm, seconds: ab.length / SPK.RATE };
}
export const BIG = 64 * 1024 * 1024;
/** a file (WAV, MP3, OGG, FLAC) as {pcm, cut (more than MAX_SECONDS: the start kept)}; throws with words a visitor can
 *  act on. A long compressed one: only its start decoded (4, then 32 MB), and one past 4 x BIG refused */
export async function readFile(f) {
  let pcm, seconds, cut = false;
  try {
    const head = new Uint8Array(await f.slice(0, 12).arrayBuffer()), tag = String.fromCharCode(...head.subarray(0, 4));
    if ((tag === "RIFF" || tag === "RF64") && String.fromCharCode(...head.subarray(8, 12)) === "WAVE") {
      const w = await SPK.readWav(f);
      pcm = (await SPK.resample(w.frames, w.rate)).subarray(0, SPK.RATE * SPK.MAX_SECONDS);
      seconds = w.seconds;
    } else {
      let r = null;
      for (const size of [4 << 20, 32 << 20]) {           // (its start: enough for 30 s of almost any MP3 / OGG / FLAC)
        if (f.size <= size) break;
        try { r = await decode(f.slice(0, size)); } catch { r = null; }
        if (r && r.seconds >= SPK.MAX_SECONDS) { cut = true; break; }
        r = null;
      }
      if (!r) {
        if (f.size > 4 * BIG) throw new Error(`it's ${Math.round(f.size / 1048576)} MB: too big to read whole. Cut the part you want (30 s at most) or save it as a WAV`);
        r = await decode(f);
      }
      ({ pcm, seconds } = r);
    }
  } catch (err) {
    throw new Error(err && err.message && !/decode|Encoding/i.test(err.name + err.message) ? err.message : "try a WAV, MP3, OGG or FLAC");
  }
  if (SPK.cleanPcm(pcm) > 0.01 || !pcm.length) throw new Error("it didn't come out as sound (the browser misread it): save it as a 16 or 24-bit WAV and try again");
  return { pcm, cut: cut || seconds > SPK.MAX_SECONDS + 0.05 };
}

// ------------------------------------------------------------------ DIG A TAPE (index.html's notes: Ed, Nov 29 2026)
// The tapes' index lives with the share service (GET /tapes), kept a week in this browser; a dig picks a tape (every
// minute as likely), a moment in it, and asks archive.org for those bytes only, from the first whole MP3 frame. The
// slot keeps where it came from: a SHARE code carries that, and the listener digs the same bytes up again
const TAPE_KEY = "spelunkr-groovebox-tapes", TAPE_DAYS = 7, TAPE_LEAD = 2;   // (TAPE_LEAD: frames left out at the start: the bit reservoir's)
let tapeIx = null;
export async function tapeIndex(api, storage = localStorage, f = fetch) {
  if (tapeIx) return tapeIx;
  try {
    const c = JSON.parse(storage.getItem(TAPE_KEY) || "null");
    if (c && c.at > Date.now() - TAPE_DAYS * 864e5 && c.ix && Array.isArray(c.ix.tapes) && c.ix.tapes.length) return (tapeIx = c.ix);
  } catch {}
  if (!api) throw new Error("the tapes aren't set up on this copy of the groovebox");
  const r = await f(`${api.replace(/\/+$/, "")}/tapes`);
  if (!r.ok) throw new Error(`the tape list said ${r.status}`);
  const ix = await r.json();
  if (!ix || !Array.isArray(ix.tapes) || !ix.tapes.length) throw new Error("the tape list is empty");
  try { storage.setItem(TAPE_KEY, JSON.stringify({ at: Date.now(), ix })); } catch {}
  return (tapeIx = ix);
}
export const tapeUrl = (id, f) => `https://archive.org/download/${encodeURIComponent(id)}/${String(f).split("/").map(encodeURIComponent).join("/")}`;
export const tapePage = (id) => `https://archive.org/details/${encodeURIComponent(id)}`;
/** a tape's source (a code's, a file's, a dig's) checked: ids and names as archive.org has them; null if not */
export function tapeSrcOk(o) {
  const id = String(o.id || ""), f = String(o.f || ""), at = Math.floor(+o.at), n = Math.floor(+o.n);
  if (!/^[A-Za-z0-9._-]{1,100}$/.test(id) || !f || f.length > 300 || /(^|\/)\.\.(\/|$)/.test(f) || !/\.mp3$/i.test(f)) return null;
  if (!(at >= 0 && n > 0 && n <= 4 << 20)) return null;
  return { id, f, at, n, t: String(o.t || id).slice(0, 120), d: String(o.d || "").slice(0, 10), s: +o.s || 0, sec: +o.sec || 0 };
}
/** a tape's or a crate's source, checked */
export const srcOk = (o) => (o && o.k === "crate" ? SPK.crateSrcOk(o) : tapeSrcOk(o || {}));
const MP3_BR = [[0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320], [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160]];
/** the MP3 frame (MPEG 1 / 2 / 2.5, layer III) at i: {len, sr, spf}; null if none starts there */
export function mp3Frame(u8, i) {
  if (i + 4 > u8.length || u8[i] !== 0xff || (u8[i + 1] & 0xe0) !== 0xe0) return null;
  const ver = (u8[i + 1] >> 3) & 3, lay = (u8[i + 1] >> 1) & 3, bi = u8[i + 2] >> 4, si = (u8[i + 2] >> 2) & 3, pad = (u8[i + 2] >> 1) & 1;
  if (ver === 1 || lay !== 1 || bi === 0 || bi === 15 || si === 3) return null;
  const sr = [44100, 48000, 32000][si] / (ver === 3 ? 1 : ver === 2 ? 2 : 4), br = MP3_BR[ver === 3 ? 0 : 1][bi] * 1000;
  return { len: Math.floor((ver === 3 ? 144 : 72) * br / sr) + pad, sr, spf: ver === 3 ? 1152 : 576 };
}
/** the first frame whose next two follow where its header says: {at, len, sr, spf}; null if none */
export function mp3Sync(u8) {
  for (let i = 0; i + 4 < u8.length; i++) {
    const a = mp3Frame(u8, i); if (!a) continue;
    const b = mp3Frame(u8, i + a.len); if (!b) continue;
    if (mp3Frame(u8, i + a.len + b.len)) return { at: i, ...a };
  }
  return null;
}
/** a tape's bytes as 30 s at RATE: the same bytes give the same sound, here and in a code's listener */
export async function tapeSound(src, f = fetch) {
  const r = await f(tapeUrl(src.id, src.f), { headers: { Range: `bytes=${src.at}-${src.at + src.n - 1}` } });
  if (r.status !== 206 && r.status !== 200) throw new Error(`archive.org said ${r.status}`);
  let u8 = new Uint8Array(await r.arrayBuffer());
  if (r.status === 200) u8 = u8.subarray(src.at, src.at + src.n);      // (a server that ignored the Range: rare)
  const sy = mp3Sync(u8);
  if (!sy) throw new Error("that part of the tape isn't MP3 audio");
  const { pcm } = await decode(new Blob([u8.subarray(sy.at)]));
  const lead = Math.round(TAPE_LEAD * sy.spf * SPK.RATE / sy.sr);
  if (pcm.length < lead + SPK.RATE * 5) throw new Error("that part of the tape came out too short");
  return pcm.slice(lead, lead + SPK.RATE * SPK.MAX_SECONDS);
}
/** a slot's name for a tape: KM YY-MM from its date, or its number */
export function tapeName(t) {
  const m = /(\d{4})-(\d{2})/.exec(t.d || "");
  if (m) return `KM ${m[1].slice(2)}-${m[2]}`;
  const w = String(t.t || "TAPE").toUpperCase().replace(/[^A-Z0-9 ]/g, " ").split(/\s+/).filter(Boolean), d = w.filter((x) => /\d/.test(x)).pop();
  return (d ? `TAPE ${d}` : w.join(" ")).slice(0, 8);
}
/** where in a tape, as 1:02:03 or 2:03 */
export function tapeAt(t) {
  const ms = (x) => `${Math.floor(x / 60)}:${String(Math.floor(x % 60)).padStart(2, "0")}`;
  return t >= 3600 ? `${Math.floor(t / 3600)}:${ms(t % 3600).padStart(5, "0")}` : ms(t);
}
/** a random moment of a random tape (by length: every minute as likely): its source, checked */
export function tapePick(ix, rnd = Math.random) {
  const files = [];
  for (const t of ix.tapes) for (const f of t.files || []) if (f.s >= 60 && f.b > 0) files.push({ t, f });
  if (!files.length) throw new Error("no tapes in the list");
  let pick = rnd() * files.reduce((a, x) => a + x.f.s, 0), x = files[0];
  for (const y of files) { x = y; if ((pick -= y.f.s) <= 0) break; }
  const bps = x.f.b / x.f.s, sec = 10 + rnd() * Math.max(1, x.f.s - 50);
  const src = tapeSrcOk({ id: x.t.id, f: x.f.f, at: Math.floor(bps * sec), n: Math.min(4 << 20, Math.ceil(bps * (SPK.MAX_SECONDS + 3) * 1.4)),
                          t: x.t.t, d: x.t.d, s: x.f.s, sec: Math.round(sec) });
  if (!src) throw new Error("the tape list has a tape it shouldn't");
  return { src, name: tapeName(x.t) };
}
/** DIG A TAPE: a new slot (slot number k for its default name), its source kept */
export async function digTape(api, k = 0) {
  const { src, name } = tapePick(await tapeIndex(api));
  const s = take(await tapeSound(src), name, k);
  s.src = src;
  return s;
}
/** DIG A CRATE (Ed, Dec 1): one whole break at random (spk_samples.js cratePick / crateSound), chopped at its hits */
export async function digCrate(k = 0) {
  const src = await SPK.cratePick();
  if (!src) throw new Error("the crate's list looks wrong");
  const s = take(await SPK.crateSound(src), SPK.crateName(src.t), k);
  s.name = SPK.crateName(src.t);
  s.src = src;
  return s;
}
/** a shared or stored sample's slot: its own sound, or dug up again from where it came from; null if neither */
export async function sampleOf(o) {
  if (typeof o.pcm16 === "string") { const u8 = SPK.u8of(o.pcm16); return unstored({ ...o, pcm16: new Int16Array(u8.buffer, 0, u8.length >> 1) }); }
  const src = o.src && srcOk(o.src);
  if (!src) return null;
  const pcm = normalize(src.k === "crate" ? await SPK.crateSound(src) : await tapeSound(src));
  const sm = unstored({ ...o, pcm16: new Int16Array(0) });
  sm.pcm = pcm;                                           // (the float itself, as the digger's slot had it: the same bits stored)
  sm.src = src;
  sm.trim = [Math.min(sm.trim[0], pcm.length), Math.min(sm.trim[1], pcm.length)];
  return sm;
}
