// SPDX-License-Identifier: GPL-3.0-only
// The Spelunkr sounds, heard one by one in the built emulator (node): every sampled kit's eight rows and a beat,
// every SAMPLE preset across the keys. Checks each sounds and none clips; with OUTDIR, the WAVs to listen to.
//   node web/emu/spk_audition.mjs [build/emu/felucca.wasm] [OUTDIR]
import fs from "fs";
import { WASI_STUB, getSong, putSong, packSong, unpackSong } from "./worklet.js";

const wasmPath = process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url).pathname;
const out = process.argv[3];
const wasm = fs.readFileSync(wasmPath);
let fails = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fails++; };
const KIT0 = 40, CKIT = 14, SAMPLE = 4;
const KITS = ["CRATE", "BEDROOM", "VAPOR 808", "LINN", "GATED", "NES", "GAMEBOY", "SNES", "CLUB 909", "BREAKS", "GM KIT"];   // (presets 40..50)
const GM = 32;                                       // (Nov 30) the GM engine: FluidR3 GM's 128 programs
const ROWS = [["BD", 36], ["SD", 38], ["CP", 39], ["CH", 42], ["OH", 46], ["TM", 45], ["RS", 37], ["CB", 56]];
const PRESETS = ["LOFI PIANO", "MALL EP", "DREAM VIBES", "SMOOTH SAX", "GLASS PAD", "KALIMBA", "MUSIC BOX", "WORN TAPE",
  "MARIMBA", "UPRIGHT", "FM PIANO", "VIBES", "GLOCK", "NIGHT SAX", "8BIT KEYS", "VHS VIBES",
  "ORCH HIT", "BRASS STAB", "HOUSE PIANO", "RAVE PIANO", "HOOVER", "VAPOR ORCH"];   // (Nov 29: the stabs, after the user slots)

async function device() {
  const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB);
  const ex = instance.exports;
  ex._initialize();
  ex.web_nor_erase();
  ex.web_seed(7);
  ex.web_boot();
  for (let i = 0; i < 44100 * 1.5 / 128; i++) ex.web_render(128);      // past the splash
  for (let p = 0; p < ex.web_ntrk(); p++) ex.web_test_note(p, 255, 0, 0, 0);
  return ex;
}
// plays events [[t, part, note, vel]] for dur s -> {l, r} Float32Arrays
function play(ex, events, dur) {
  const n = Math.round(dur * 44100), l = new Float32Array(n), r = new Float32Array(n);
  const ev = [...events].sort((a, b) => a[0] - b[0]);
  let e = 0;
  for (let o = 0; o < n; o += 128) {
    while (e < ev.length && ev[e][0] * 44100 <= o) { const [, p, nt, v] = ev[e++]; ex.web_test_note(p, 255, 0, nt, v); }
    const k = Math.min(128, n - o);
    ex.web_render(k);
    l.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), k), o);
    r.set(new Float32Array(ex.memory.buffer, ex.web_out_r(), k), o);
  }
  return { l, r };
}
const peak = ({ l, r }) => { let p = 0; for (let i = 0; i < l.length; i++) p = Math.max(p, Math.abs(l[i]), Math.abs(r[i])); return p; };
const rms = ({ l }) => { let s = 0; for (const v of l) s += v * v; return Math.sqrt(s / l.length); };
function wav(path, { l, r }) {
  const n = l.length, b = Buffer.alloc(44 + n * 4);
  b.write("RIFF", 0); b.writeUInt32LE(36 + n * 4, 4); b.write("WAVEfmt ", 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20);
  b.writeUInt16LE(2, 22); b.writeUInt32LE(44100, 24); b.writeUInt32LE(44100 * 4, 28); b.writeUInt16LE(4, 32); b.writeUInt16LE(16, 34);
  b.write("data", 36); b.writeUInt32LE(n * 4, 40);
  for (let i = 0; i < n; i++) { b.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(l[i] * 32767))), 44 + 4 * i); b.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(r[i] * 32767))), 46 + 4 * i); }
  fs.writeFileSync(path, b);
}
if (out) fs.mkdirSync(out, { recursive: true });

// the kits: each row alone, then a beat
for (let k = 0; k < KITS.length; k++) {
  const ex = await device();
  ex.web_test_note(0, CKIT, KIT0 + k, 0, 0);
  const lv = ROWS.map(([, nt]) => { const a = play(ex, [[0, 0, nt, 100], [0.4, 0, nt, 0]], 0.9); return [peak(a), rms(a)]; });
  check(lv.every(([p]) => p > 0.02), `${KITS[k]}: every row sounds (${ROWS.map(([t], i) => `${t} ${lv[i][0].toFixed(2)}`).join(" ")})`);
  const s16 = 60 / 90 / 4, beat = [];
  const pat = ["BD CH", "CH", "CH", "BD CH", "SD CH", "CH", "BD OH", "", "CH", "BD CH", "CH", "CH RS", "SD CH CP", "CH", "TM", "CB"];
  for (let bar = 0; bar < 2; bar++) pat.forEach((st, i) => st.split(" ").filter(Boolean).forEach((r) => {
    const nt = ROWS.find(([t]) => t === r)[1], t0 = (bar * 16 + i) * s16;
    beat.push([t0, 0, nt, 100], [t0 + s16 * 0.9, 0, nt, 0]);
  }));
  const a = play(ex, beat, 32 * s16 + 1);
  check(peak(a) < 0.99, `${KITS[k]}: the beat does not clip (peak ${peak(a).toFixed(2)}, rms ${rms(a).toFixed(3)})`);
  if (out) wav(`${out}/kit-${String(k + 1).padStart(2, "0")}-${KITS[k].replace(/ /g, "-").toLowerCase()}.wav`, a);
}

// the SAMPLE presets: a phrase across the keys and a chord
for (let k = 0; k < PRESETS.length; k++) {
  const ex = await device();
  ex.web_test_note(1, SAMPLE, k, 0, 0);
  const ev = [], notes = [48, 55, 60, 63, 67, 72, 79];
  notes.forEach((nt, i) => ev.push([i * 0.3, 1, nt, 96], [i * 0.3 + 0.26, 1, nt, 0]));
  [51, 58, 62, 67].forEach((nt) => ev.push([2.4, 1, nt, 90], [4.4, 1, nt, 0]));
  const a = play(ex, ev, 6);
  check(peak(a) > 0.03 && peak(a) < 0.99, `${PRESETS[k]}: sounds, no clip (peak ${peak(a).toFixed(2)}, rms ${rms(a).toFixed(3)})`);
  if (out) wav(`${out}/sample-${String(k + 1).padStart(2, "0")}-${PRESETS[k].replace(/ /g, "-").toLowerCase()}.wav`, a);
}
// the GM engine (Nov 30): every program sounds, none clips, and a held A4 is at 440 Hz (the tuned ones)
const NOPITCH = new Set([9, 13, 90,   // (the bells and the polysynth fool the detector: their zones checked by spectrum)
  47, 55, 112, 113, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 14, 98, 102, 96, 99, 101, 103, 31, 45]);
function hz(x, sr) {                                  // autocorrelation's first strong peak, 60..2000 Hz
  let best = 0, bl = 0;
  const n = x.length, ac = (L) => { let s = 0; for (let i = 0; i + L < n; i++) s += x[i] * x[i + L]; return s; };
  const a0 = ac(0);
  for (let L = Math.floor(sr / 2000); L < sr / 60; L++) { const v = ac(L) / a0; if (v > best + 1e-9) { best = v; bl = L; } if (best > 0.85 && v < best - 0.2) break; }
  const y0 = ac(bl - 1), y1 = ac(bl), y2 = ac(bl + 1), d = (y0 - y2) / (2 * (y0 - 2 * y1 + y2) || 1);
  return sr / (bl + d);
}
let gmBad = 0;
const exg = await device();
const gmNames = [];
for (let k = 0; k < 128; k++) {
  exg.web_test_note(1, GM, k, 0, 0);
  for (let p = 0; p < 4; p++) play(exg, [], 0.01);
  const ev = [];
  [48, 55, 60, 64, 67, 72, 79].forEach((nt, i) => ev.push([i * 0.25, 1, nt, 100], [i * 0.25 + 0.22, 1, nt, 0]));
  [57, 60, 64, 67].forEach((nt) => ev.push([1.9, 1, nt, 90], [3.2, 1, nt, 0]));
  const a = play(exg, ev, 3.8);
  const pk = peak(a);
  let ok = pk > 0.03 && pk < 0.99 && a.l.every(Number.isFinite), what = `peak ${pk.toFixed(2)}`;
  if (!NOPITCH.has(k)) {
    const b = play(exg, [[0, 1, 69, 100], [0.7, 1, 69, 0]], 1.2);
    const f = hz(b.l.subarray(Math.round(0.25 * 44100), Math.round(0.6 * 44100)), 44100);
    const c = 1200 * Math.log2(f / 440), oct = Math.round(c / 1200);
    const off = c - 1200 * oct;
    what += `, A4 ${f.toFixed(1)} Hz (${off >= 0 ? "+" : ""}${off.toFixed(0)} c${oct ? `, ${oct > 0 ? "+" : ""}${oct} oct` : ""})`;
    ok &&= Math.abs(off) < 30;
  }
  if (!ok) { gmBad++; console.log(`FAIL GM ${k}: ${what}`); }
  else if (process.env.GM_VERBOSE) console.log(`ok   GM ${k}: ${what}`);
  if (out) wav(`${out}/gm-${String(k).padStart(3, "0")}.wav`, a);
  for (let p = 0; p < 40; p++) play(exg, [], 0.05);
}
check(!gmBad, `GM: 128 programs sound, none clip, the tuned ones in tune (${gmBad} not)`);
// (Dec 8) the FOSTEX's SPEED, 0..10: the pattern stretched by its speed (REAL SPEED 1, SLOW 0.8396, SLOWER 0.6817 and
// straight between), the deck playing and clean at each, the state saying the step, an old kind its own step
{
  const ex = await device();
  const base = ex.web_pattern_frames(), SP = [1, 0.839583, 0.681709];
  const sp = (st) => (st <= 5 ? 1 - (1 - SP[1]) * st / 5 : SP[1] - (SP[1] - SP[2]) * (st - 5) / 5);
  let bad = [];
  for (let st = 0; st <= 10; st++) {
    ex.web_vapor_speed(st);
    const f = ex.web_pattern_frames(), a = play(ex, [[0, 1, 60, 110], [0.5, 1, 64, 110]], 1.0);
    let pk = 0, fin = true; for (const x of a.l) { if (!Number.isFinite(x)) fin = false; pk = Math.max(pk, Math.abs(x)); }
    if (Math.abs(f / base - 1 / sp(st)) > 0.01 || ex.web_vapor_get(5) !== st || ex.web_vapor_get(4) === 0 || !fin || pk > 0.99 || pk < 0.01)
      bad.push(`${st}: x${(f / base).toFixed(3)} step ${ex.web_vapor_get(5)} peak ${pk.toFixed(2)}`);
  }
  ex.web_vapor_kind(2);
  const k2 = ex.web_vapor_get(5);
  ex.web_vapor_kind(4);
  const k4 = ex.web_vapor_get(5);
  check(!bad.length && k2 === 10 && k4 === 0, `the FOSTEX's SPEED: 11 steps, the pattern stretched by each, clean; SLOWER's kind 10, REAL SPEED's 0 ${bad.join("; ")}`);
}
// VAPOR on the master: SLOWED stretches the pattern, the four together stay clean numbers, a share link keeps them
{
  const ex = await device();
  const base = ex.web_pattern_frames();
  [127, 64, 90, 50].forEach((v, k) => ex.web_vapor(k, v));
  const slow = ex.web_pattern_frames();
  check(Math.abs(slow / base - 1 / 0.5) < 0.01, `SLOWED 127 (half speed, Nov 26): the pattern ${(base / 44100).toFixed(2)} s -> ${(slow / 44100).toFixed(2)} s`);
  ex.web_buttons(1 << 10); play(ex, [], 0.06); ex.web_buttons(0);
  const a = play(ex, [], 3);
  check(a.l.every(Number.isFinite) && peak(a) > 0.02 && peak(a) < 0.99, `the four at once: sounds, finite, no clip (peak ${peak(a).toFixed(2)})`);
  if (out) wav(`${out}/vapor-boot-song.wav`, a);
  ex.web_buttons(1 << 10); play(ex, [], 0.06); ex.web_buttons(0); play(ex, [], 0.5);
  ex.web_save_now();
  const link = await packSong(getSong(ex));
  const b2 = await (async () => { const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB); const e = instance.exports; e._initialize(); e.web_nor_erase(); putSong(e, await unpackSong(link)); e.web_seed(7); e.web_boot(); for (let i = 0; i < 520; i++) e.web_render(128); return e; })();
  const got = [0, 1, 2, 3].map((k) => b2.web_vapor_get(k));
  check(got.join() === "127,64,90,50", `a share link brings VAPOR: ${got.join(" ")}`);
}
console.log(fails ? `${fails} FAILED` : "all ok");
process.exit(fails ? 1 : 0);
