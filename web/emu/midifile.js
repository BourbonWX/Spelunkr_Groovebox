// SPDX-License-Identifier: GPL-3.0-only
// MIDI files (Ed, Dec 3 2026: "tackle 2, then 1": the patterns out to a DAW as notes, a MIDI file in): a Standard MIDI
// File writer (type 1: a tempo track, then one track a channel), a reader (types 0 and 1, running status, the first
// tempo), and the steps a part's notes land on (IMPORT: felucca_web.c web_midi_import). No page in here: the export
// runs in bounce.js's worker (the notes the device plays, felucca_web.c ncap), the pages use the rest.

export const PPQ = 480;

const vlq = (n) => { const out = [n & 127]; while ((n >>= 7) > 0) out.unshift((n & 127) | 128); return out; };
const ascii = (t) => [...String(t)].map((c) => c.charCodeAt(0) & 127);
const meta = (type, data) => [0xFF, type, ...vlq(data.length), ...data];
function chunk(id, bytes) { const n = bytes.length; return [...ascii(id), n >>> 24, (n >>> 16) & 255, (n >>> 8) & 255, n & 255, ...bytes]; }

// {bpm, name, tracks: [{name, ch 0..15, notes: [{tick, len, note, vel}]}]} -> Uint8Array (type 1, PPQ ticks a beat)
export function smfWrite({ bpm = 120, name = "", tracks = [] }) {
  const us = Math.round(60e6 / Math.max(20, Math.min(400, bpm)));
  const t0 = [0, ...meta(0x03, ascii(name || "Spelunkr")), 0, ...meta(0x51, [us >>> 16, (us >>> 8) & 255, us & 255]),
    0, ...meta(0x58, [4, 2, 24, 8]), 0, ...meta(0x2F, [])];
  const out = [...chunk("MThd", [0, 1, 0, tracks.length + 1, PPQ >> 8, PPQ & 255]), ...chunk("MTrk", t0)];
  for (const tr of tracks) {
    const ch = tr.ch & 15, ev = [];
    for (const n of tr.notes) {
      ev.push({ t: Math.max(0, Math.round(n.tick)), on: 1, note: n.note & 127, vel: Math.max(1, Math.min(127, n.vel | 0)) });
      ev.push({ t: Math.max(0, Math.round(n.tick + Math.max(1, n.len))), on: 0, note: n.note & 127, vel: 0 });
    }
    ev.sort((a, b) => a.t - b.t || a.on - b.on);       // (at one time: the offs first)
    const b = [0, ...meta(0x03, ascii(tr.name || ""))];
    let last = 0;
    for (const e of ev) { b.push(...vlq(e.t - last), (e.on ? 0x90 : 0x80) | ch, e.note, e.on ? e.vel : 64); last = e.t; }
    b.push(0, ...meta(0x2F, []));
    out.push(...chunk("MTrk", b));
  }
  return Uint8Array.from(out);
}

// the device's caught notes (felucca_web.c ncap: [time in samples, k | note << 8 | vel << 16]) -> notes a track, ticks
export function notesOfCapture(cap, { rate = 44100, bpm = 120, end = Infinity } = {}) {
  const per = rate * 60 / bpm / PPQ, open = new Map(), by = new Map();
  const tick = (t) => Math.round(t / per), endT = Number.isFinite(end) ? tick(end) : Infinity;
  for (let i = 0; i + 1 < cap.length; i += 2) {
    const t = cap[i], w = cap[i + 1], k = w & 255, note = (w >>> 8) & 127, vel = (w >>> 16) & 255, key = k * 128 + note;
    if (!by.has(k)) by.set(k, []);
    const prev = open.get(key);
    if (prev) { prev.len = Math.max(1, tick(t) - prev.tick); open.delete(key); }   // (an off, or the same note again)
    if (vel && tick(t) < endT) { const n = { tick: tick(t), len: 0, note, vel }; by.get(k).push(n); open.set(key, n); }
  }
  for (const n of open.values()) n.len = Math.max(1, (Number.isFinite(endT) ? endT : n.tick + PPQ / 4) - n.tick);
  for (const ns of by.values()) for (const n of ns) if (Number.isFinite(endT)) n.len = Math.max(1, Math.min(n.len, endT - n.tick));
  return by;                                            // Map k -> [{tick, len, note, vel}]
}

// Uint8Array -> {ppq, bpm, parts: [{name, ch, prog, notes: [{tick, len, note, vel}]}], tempos: [[tick, bpm]], end} (one
// part a track and channel; prog: its first Program Change, -1 none; end: the last note's end, in ticks)
export function smfRead(u8) {
  const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
  const id = (o) => String.fromCharCode(u8[o], u8[o + 1], u8[o + 2], u8[o + 3]);
  if (u8.length < 14 || id(0) !== "MThd") throw new Error("not a MIDI file");
  const hl = dv.getUint32(4), ntr = dv.getUint16(10), div = dv.getUint16(12);
  if (div & 0x8000) throw new Error("its timing is in SMPTE frames, not beats");
  const ppq = div || 480, parts = [];
  let o = 8 + hl, bpm = 0, tn = 0, end = 0;
  const tempos = [], progAt = new Map();
  while (o + 8 <= u8.length && tn < ntr + 8) {
    const len = dv.getUint32(o + 4), start = o + 8, stop = Math.min(u8.length, start + len);
    if (id(o) !== "MTrk") { o = stop; continue; }
    tn++;
    let p = start, t = 0, run = 0, name = "";
    const open = new Map(), byCh = new Map(), prog = new Map();
    const rd = () => { let v = 0, b; do { b = u8[p++]; v = (v << 7) | (b & 127); } while (b & 128 && p < stop); return v; };
    while (p < stop) {
      t += rd();
      let st = u8[p];
      if (st & 0x80) p++; else st = run;
      if (st === 0xFF) { const ty = u8[p++], l = rd(); if (ty === 0x51 && l === 3) { const b = 60e6 / ((u8[p] << 16) | (u8[p + 1] << 8) | u8[p + 2]); if (!bpm) bpm = b; tempos.push([t, Math.round(b)]); } if (ty === 0x03 && !name) name = String.fromCharCode(...u8.subarray(p, p + Math.min(l, 32))).replace(/[^\x20-\x7E]/g, "").trim(); p += l; continue; }
      if (st === 0xF0 || st === 0xF7) { p += rd(); continue; }
      if (st < 0x80) break;                               // (a broken track: what came before is kept)
      run = st;
      const hi = st & 0xF0, ch = st & 15, d1 = u8[p++], d2 = hi === 0xC0 || hi === 0xD0 ? 0 : u8[p++];
      if (hi === 0xC0) { if (!prog.has(ch)) prog.set(ch, d1 & 127); if (!progAt.has(ch)) progAt.set(ch, d1 & 127); }
      if (hi === 0x90 || hi === 0x80) {
        const key = ch * 128 + d1, prev = open.get(key);
        if (prev) { prev.len = Math.max(1, t - prev.tick); open.delete(key); }
        if (hi === 0x90 && d2) {
          if (!byCh.has(ch)) byCh.set(ch, []);
          const n = { tick: t, len: 0, note: d1 & 127, vel: d2 & 127 };
          byCh.get(ch).push(n); open.set(key, n);
        }
      }
    }
    for (const n of open.values()) n.len = Math.max(1, t - n.tick) || ppq / 4;
    for (const [ch, notes] of [...byCh.entries()].sort((a, b) => a[0] - b[0])) if (notes.length) {
      parts.push({ name: name || `Track ${tn}`, ch, prog: prog.has(ch) ? prog.get(ch) : -1, notes });
      for (const n of notes) end = Math.max(end, n.tick + n.len);
    }
    o = stop;
  }
  if (!parts.length) throw new Error("it has no notes");
  for (const pt of parts) if (pt.prog < 0 && progAt.has(pt.ch)) pt.prog = progAt.get(pt.ch);   // (a program set in another track)
  tempos.sort((a, b) => a[0] - b[0]);
  return { ppq, bpm: bpm ? Math.round(bpm) : 0, parts, tempos, end };
}
// what a part is, from its General MIDI program (channel 10: drums) and its track's name
const GM_FAMILY = ["PIANO", "KEYS", "ORGAN", "GUITAR", "BASS", "STRINGS", "ENSEMBLE", "BRASS", "REED", "PIPE", "SYNTH LEAD",
  "SYNTH PAD", "SYNTH FX", "ETHNIC", "PERCUSSIVE", "SOUND FX"];
const GM_SOME = { 0: "PIANO", 4: "E.PIANO", 6: "HARPSICHORD", 16: "ORGAN", 19: "CHURCH ORGAN", 24: "NYLON GUITAR", 25: "STEEL GUITAR",
  29: "OVERDRIVE GUITAR", 30: "DISTORTION GUITAR", 33: "BASS", 34: "PICK BASS", 38: "SYNTH BASS", 40: "VIOLIN", 42: "CELLO", 47: "TIMPANI",
  48: "STRINGS", 52: "CHOIR", 53: "VOICE OOHS", 56: "TRUMPET", 57: "TROMBONE", 60: "HORN", 61: "BRASS", 65: "SAX", 73: "FLUTE", 80: "SQUARE LEAD", 81: "SAW LEAD" };
export function partKind(p) {
  if (p.ch === 9) return "DRUMS";
  if (p.prog >= 0) return GM_SOME[p.prog] || GM_FAMILY[p.prog >> 3];
  return "";
}
export function partLabel(p) {
  const k = partKind(p), nm = /^Track \d+$/.test(p.name) ? "" : p.name;
  return [k || "PART", nm && nm.toUpperCase() !== k ? nm : ""].filter(Boolean).join(" · ");
}
// the tempo at tick t (the file's map; bpm0 before its first)
export function tempoAt(tempos, t, bpm0 = 120) {
  let b = bpm0;
  for (const [tt, v] of tempos || []) { if (tt <= t) b = v; else break; }
  return b;
}

// a part's notes from bar `bar` (1 = the start; 4/4) -> the steps they land on (16ths: up to max), each
// [step, note, vel, steps held, nudge + 8] (nudge: 1/16 of a step, -8..+7; snap: 0), and the pattern's LEN for them
// (whole bars of 16 steps, at least 1 bar); what lies past max steps is left out (cut: how many)
export function stepsOf(notes, ppq, { bar = 1, max = 64, snap = false } = {}) {
  const st = ppq / 4, from = (Math.max(1, bar | 0) - 1) * 4 * ppq, out = [];
  let last = -1, cut = 0;
  for (const n of notes) {
    if (n.tick < from - st / 2) continue;
    const pos = (n.tick - from) / st, idx = Math.max(0, Math.round(pos));
    if (idx >= max) { cut++; continue; }
    const nud = snap ? 0 : Math.max(-8, Math.min(7, Math.round((pos - idx) * 16)));
    out.push([idx, n.note & 127, Math.max(1, Math.min(127, n.vel | 0)), Math.max(1, Math.min(max, Math.round(n.len / st) || 1)), nud + 8]);
    last = Math.max(last, idx);
  }
  out.sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const len = Math.min(max, Math.max(16, Math.ceil((last + 1) / 16) * 16));
  return { steps: out, len, cut };
}
