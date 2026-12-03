// SPDX-License-Identifier: GPL-3.0-only
// The user samples in the built emulator (node): a made-up sample of four tones (220 440 880 1760 Hz, a quarter
// second each) into slot 0, then played as a synth (pitched), as chops (a slice a key from C3), as a kit (slices on
// the rows); cleared; one too long refused; a bounce's copy of the device has it.
//   node web/emu/spk_user_test.mjs [build/emu/felucca.wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";
import { RATE, volGain, volOf, toStored, fromStored, buildSlot, putSlot, matchTempo, fitOf, attackAt, sliceEqual, sliceTransients, rootFromName, chopHits, chopEqual, chopsOfStarts } from "./spk_samples.js";

const wasm = fs.readFileSync(process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url).pathname);
let fails = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fails++; };

async function device() {
  const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB);
  const ex = instance.exports;
  ex._initialize(); ex.web_nor_erase(); ex.web_seed(7); ex.web_boot();
  for (let i = 0; i < 44100 * 1.5 / 128; i++) ex.web_render(128);
  return ex;
}
// note n on part p for dur s -> the left channel
function hear(ex, p, n, dur = 0.2) {
  const out = new Float32Array(Math.round(dur * 44100));
  ex.web_test_note(p, 255, 0, n, 100);
  for (let o = 0; o < out.length; o += 128) {
    ex.web_render(128);
    out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o);
  }
  ex.web_test_note(p, 255, 0, n, 0);
  for (let i = 0; i < 2.5 * 44100 / 128; i++) ex.web_render(128);   // (let it and the reverb ring out)
  return out;
}
// the pitch (Hz) by the zero crossings of the middle of x
function hz(x) {
  const a = Math.floor(x.length * 0.2), b = Math.floor(x.length * 0.9);
  let z = 0, pk = 0;
  for (let i = a + 1; i < b; i++) { if ((x[i - 1] < 0) !== (x[i] < 0)) z++; pk = Math.max(pk, Math.abs(x[i])); }
  return pk < 0.005 ? 0 : z / 2 / ((b - a) / 44100);
}
const near = (f, want) => Math.abs(f / want - 1) < 0.08;

// the sample: four tones, a decay each (a hit)
const TONES = [220, 440, 880, 1760], seg = Math.round(RATE / 4), pcm = new Float32Array(seg * 4);
TONES.forEach((f, k) => { for (let i = 0; i < seg; i++) pcm[k * seg + i] = 0.8 * Math.sin(2 * Math.PI * f * i / RATE) * Math.exp(-i / (RATE * 0.4)); });
const built = buildSlot(pcm, sliceEqual(pcm.length, 4), 57);   // root A3 (220 Hz)

const ex = await device();
check(putSlot(ex, 0, built, "tones") === 0 && ex.web_spk_used(0) === 1, "slot 0 takes the sample (4 slices)");
ex.web_track(1); for (let i = 0; i < 20; i++) ex.web_render(128);

ex.web_spk_use(0, 0);
for (let i = 0; i < 200; i++) ex.web_render(128);
let a = hz(hear(ex, 1, 57, 0.1)), b = hz(hear(ex, 1, 69, 0.1));   // (the first tone: an eighth of a second at A4)
check(near(a, 220) && near(b, 440), `as a synth: A3 plays it at its root (${a.toFixed(0)} Hz), A4 an octave up (${b.toFixed(0)} Hz)`);

ex.web_spk_use(0, 1);
for (let i = 0; i < 200; i++) ex.web_render(128);
const chops = [48, 49, 50, 51].map((n) => hz(hear(ex, 1, n)));
check(chops.every((f, k) => near(f, TONES[k])) && hz(hear(ex, 1, 52)) === 0,
  `as chops: C3 C#3 D3 D#3 the four slices (${chops.map((f) => f.toFixed(0)).join(" ")} Hz), E3 none`);
// (Nov 27: from the keys, a chop plays its own slice whatever the KEY: "keys stay in key" in C minor moved C#3 down
// onto C3's slice before, so slice 2 never played from the keys)
{
  const hearKey = (k, dur = 0.2) => {
    const out = new Float32Array(Math.round(dur * 44100));
    ex.web_keys(1 << k);
    for (let o = 0; o < out.length; o += 128) {
      ex.web_render(128);
      out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o);
    }
    ex.web_keys(0);
    for (let i = 0; i < 2.5 * 44100 / 128; i++) ex.web_render(128);
    return out;
  };
  ex.web_key(0, 2, 1);                                   // (C minor, every key snapped onto it)
  for (let i = 0; i < 50; i++) ex.web_render(128);
  const keys = [0, 1, 2, 3].map((k) => hz(hearKey(k)));
  check(keys.every((f, k) => near(f, TONES[k])), `as chops from the keys with KEY C minor snapped: C3 C#3 D3 D#3 still the four slices (${keys.map((f) => f.toFixed(0)).join(" ")} Hz)`);
  ex.web_key(0, 0, 0);
  for (let i = 0; i < 50; i++) ex.web_render(128);
}
// (Nov 27: ONE-SHOT, END MARKS, BANK B) a tap of 20 ms plays the chop to its end; a chop's own end mark (a gap after
// it) stops it there; a second sample on BANK B plays on C4.. at its own pitch, BANK A stays on C3..
{
  const keyFor = (k, holdS, totalS) => {
    const out = new Float32Array(Math.round(totalS * 44100));
    ex.web_keys(1 << k);
    for (let o = 0; o < out.length; o += 128) {
      if (o >= holdS * 44100) ex.web_keys(0);
      ex.web_render(128);
      out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o);
    }
    ex.web_keys(0);
    for (let i = 0; i < 2.5 * 44100 / 128; i++) ex.web_render(128);
    return out;
  };
  const rms = (x, a, b) => { let e = 0; for (let i = Math.round(a * 44100); i < Math.round(b * 44100); i++) e += x[i] * x[i]; return Math.sqrt(e / ((b - a) * 44100)); };
  ex.web_spk_use(0, 1);
  for (let i = 0; i < 100; i++) ex.web_render(128);
  const tap = keyFor(0, 0.02, 0.3);
  check(rms(tap, 0.12, 0.2) > 0.02, `ONE-SHOT: a 20 ms tap on C3 still sounds at 0.12-0.2 s (${rms(tap, 0.12, 0.2).toFixed(3)})`);
  // end marks: chop 1 the first tone's first 60 ms only, chop 2 the second tone whole (a gap between)
  const ends = SPK_buildEnds();
  check(putSlot(ex, 0, ends, "ends") === 0, "a sample with end marks (a gap between two chops) takes slot 0");
  for (let i = 0; i < 100; i++) ex.web_render(128);
  const short = keyFor(0, 0.3, 0.3);
  check(rms(short, 0.01, 0.05) > 0.02 && rms(short, 0.09, 0.2) < rms(short, 0.01, 0.05) / 6,   // (what is left: the reverb's tail)
    `END MARK: chop 1 sounds to 60 ms, then only the reverb (${rms(short, 0.01, 0.05).toFixed(3)} then ${rms(short, 0.09, 0.2).toFixed(4)})`);
  check(near(hz(keyFor(1, 0.2, 0.2)), 440), "chop 2 after the gap: the second tone");
  // BANK B: slot 1, two tones of its own (330, 660), on the same track
  const T2 = [330, 660], seg2 = Math.round(RATE / 4), p2 = new Float32Array(seg2 * 2);
  T2.forEach((f, k) => { for (let i = 0; i < seg2; i++) p2[k * seg2 + i] = 0.8 * Math.sin(2 * Math.PI * f * i / RATE) * Math.exp(-i / (RATE * 0.4)); });
  check(putSlot(ex, 1, buildSlot(p2, [[0, seg2], [seg2, 2 * seg2]], 60), "two") === 0, "slot 1 takes a second sample");
  ex.web_spk_use(1, 3);
  for (let i = 0; i < 100; i++) ex.web_render(128);
  const banks = ex.web_spk_banks();
  check((banks & 255) === 1 && banks >> 8 === 2, `the track's banks: A slot 1, B slot 2 (${banks & 255}, ${banks >> 8})`);
  const bA = hz(keyFor(1, 0.2, 0.2)), bB = [12, 13].map((k) => hz(keyFor(k, 0.2, 0.2)));
  check(near(bA, 440) && near(bB[0], 330) && near(bB[1], 660),
    `BANK A on C#3 (${bA.toFixed(0)} Hz), BANK B on C4 C#4 at their own pitch (${bB.map((f) => f.toFixed(0)).join(" ")} Hz)`);
  check((ex.web_spk_in_use() & 3) === 3, `SHARE takes both banks' samples (mask ${ex.web_spk_in_use()})`);
  {                                                      // (Nov 27) the banks' effects: PITCH (the rate: the time with it),
    const pad = (note, dur = 0.3) => {                   // REV, CRUSH, SAT; each bank its own
      const out = new Float32Array(Math.round(dur * 44100));
      ex.web_chop_pad(note, 110);
      for (let o = 0; o < out.length; o += 128) { ex.web_render(128); out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o); }
      ex.web_chop_pad(note, 0);
      for (let i = 0; i < 2.5 * 44100 / 128; i++) ex.web_render(128);
      return out;
    };
    const fx = (b, id, v) => { ex.web_chop_fx(b, id, v); for (let i = 0; i < 20; i++) ex.web_render(128); };
    const len = (x) => { let last = 0; for (let i = 0; i < x.length; i++) if (Math.abs(x[i]) > 0.02) last = i; return last / 44100; };
    const clean = pad(49), cleanLen = len(clean);
    fx(0, 0, 12);
    const up = pad(49), f = hz(up.subarray(0, Math.round(0.1 * 44100)));
    check(near(f, 880) && len(up) < cleanLen * 0.62, `PITCH +12 on BANK A: an octave up (${f.toFixed(0)} Hz) and half as long (${len(up).toFixed(3)} s vs ${cleanLen.toFixed(3)} s)`);
    const bb = hz(pad(61).subarray(0, 0.1 * 44100 | 0));
    check(near(bb, 660), `BANK B keeps its own pitch (${bb.toFixed(0)} Hz)`);
    fx(0, 0, 0);
    fx(0, 1, 1);
    const rv = pad(49), head = rv.subarray(0, 0.03 * 44100 | 0), tailAt = Math.round((cleanLen - 0.04) * 44100), tail = rv.subarray(tailAt, tailAt + (0.03 * 44100 | 0));
    const pk = (x) => x.reduce((m, v) => Math.max(m, Math.abs(v)), 0);
    check(pk(tail) > 1.5 * pk(head), `REV on BANK A: the chop (a fading tone) swells to its end instead (start ${pk(head).toFixed(3)}, end ${pk(tail).toFixed(3)})`);
    fx(0, 1, 0);
    fx(1, 2, 120);
    const cr = pad(61), cl = (() => { fx(1, 2, 0); return pad(61); })();
    let d = 0, e = 0;
    for (let i = 0; i < 0.15 * 44100; i++) { d += (cr[i] - cl[i]) ** 2; e += cl[i] ** 2; }
    check(d / e > 0.02, `CRUSH on BANK B: fewer bits, a held rate (${(10 * Math.log10(d / e)).toFixed(1)} dB of difference)`);
    fx(1, 3, 120);
    const sat = pad(61), crest = (x) => pk(x.subarray(0, 0.1 * 44100 | 0)) / Math.sqrt(x.subarray(0, 0.1 * 44100 | 0).reduce((m, v) => m + v * v, 0) / (0.1 * 44100));
    check(crest(sat) < crest(cl) * 0.95, `SAT on BANK B: squarer, the peaks pressed (crest ${crest(sat).toFixed(2)} vs ${crest(cl).toFixed(2)})`);
    fx(1, 3, 0);
  }
  {                                                      // PADS: a pad plays its chop on the picked track, whatever the octave
    const padHear = (note) => {
      const out = new Float32Array(Math.round(0.2 * 44100));
      ex.web_chop_pad(note, 110);
      for (let o = 0; o < out.length; o += 128) { ex.web_render(128); out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o); }
      ex.web_chop_pad(note, 0);
      for (let i = 0; i < 2.5 * 44100 / 128; i++) ex.web_render(128);
      return out;
    };
    const pa = hz(padHear(49)), pb = hz(padHear(61));
    check(near(pa, 440) && near(pb, 660), `PADS: A's pad 2 (${pa.toFixed(0)} Hz), B's pad 2 (${pb.toFixed(0)} Hz)`);
  }
  ex.web_spk_use(0, 1);
  for (let i = 0; i < 100; i++) ex.web_render(128);
  check(ex.web_spk_banks() >> 8 === 2, "BANK A again over a chop track: its BANK B stays");
  check(putSlot(ex, 0, built, "tones") === 0, "slot 0 back to the four tones");
  ex.web_spk_clear(1);
  ex.web_spk_use(0, 1);
}
function SPK_buildEnds() {
  return buildSlot(pcm, [[0, Math.round(0.06 * RATE)], [seg, 2 * seg]], 57);
}

ex.web_spk_use(0, 2);
for (let i = 0; i < 200; i++) ex.web_render(128);
const rows = [36, 38, 39, 42].map((n) => hz(hear(ex, 1, n)));
check(rows.every((f, k) => near(f, TONES[k])) && hz(hear(ex, 1, 46)) === 0,
  `as a kit: BD SD CP CH the four slices (${rows.map((f) => f.toFixed(0)).join(" ")} Hz), OH (slice 5) none`);

check(ex.web_spk_in_use() === 1, `SHARE takes slot 0 only: the song plays it (mask ${ex.web_spk_in_use()})`);
ex.web_track(2); for (let i = 0; i < 20; i++) ex.web_render(128);
ex.web_spk_use(3, 1); for (let i = 0; i < 20; i++) ex.web_render(128);
check(ex.web_spk_in_use() === (1 | 8), `a chop of slot 3 on another track: slots 0 and 3 (mask ${ex.web_spk_in_use()})`);
ex.web_new_song(0); for (let i = 0; i < 200; i++) ex.web_render(128);
check(ex.web_spk_in_use() === 0, "NEW SONG: no samples played");
ex.web_track(1); for (let i = 0; i < 20; i++) ex.web_render(128);
ex.web_spk_use(0, 2); for (let i = 0; i < 200; i++) ex.web_render(128);
const mem = ex.memory.buffer.slice(0);                        // a bounce's copy of the device has the slot
const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB);
new Uint8Array(instance.exports.memory.buffer).set(new Uint8Array(mem));
check(instance.exports.web_spk_used(0) === 1 && near(hz(hear(instance.exports, 1, 36)), 220), "a copy of the device (the bounce's) plays it too");

ex.web_spk_clear(0);
check(ex.web_spk_used(0) === 0 && hz(hear(ex, 1, 36)) === 0, "cleared: the kit's rows silent");
ex.web_spk_use(0, 0); for (let i = 0; i < 200; i++) ex.web_render(128);
check(hz(hear(ex, 1, 57)) === 0, "cleared: the synth silent too (a shared song without the sample: no placeholder tone)");
const big = buildSlot(new Float32Array(RATE * 70).fill(0.1), [0], 60);
check(putSlot(ex, 1, big, "big") === 1 && ex.web_spk_used(1) === 0, "70 s: refused, the slot stays empty");

// CUT (Ed, Dec 1: "when I hit a pad while another pad is playing, the first sample stops") and VOLUME
{
  const L = RATE, two = new Float32Array(2 * L);                 // two chops, a second each, steady: 330 Hz, then 1320 Hz
  for (let i = 0; i < L; i++) { two[i] = 0.6 * Math.sin(2 * Math.PI * 330 * i / RATE); two[L + i] = 0.6 * Math.sin(2 * Math.PI * 1320 * i / RATE); }
  const goertzel = (x, f) => { const w = 2 * Math.PI * f / 44100, c = 2 * Math.cos(w); let a = 0, b = 0; for (const v of x) { const t = v + c * a - b; b = a; a = t; } return Math.sqrt(a * a + b * b - c * a * b) / x.length; };
  const take = (ex, secs) => { const out = new Float32Array(Math.round(secs * 44100)); for (let o = 0; o < out.length; o += 128) { ex.web_render(128); out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), Math.min(128, out.length - o)), o); } return out; };
  const pads = (ex) => {                                          // chop 1, then chop 2 0.15 s later: how much 330 Hz is left
    ex.web_test_note(1, 255, 0, 48, 110); take(ex, 0.15);
    ex.web_test_note(1, 255, 0, 49, 110); const after = take(ex, 0.3);
    ex.web_test_note(1, 255, 0, 48, 0); ex.web_test_note(1, 255, 0, 49, 0); take(ex, 2.5);
    return goertzel(after.subarray(Math.round(0.02 * 44100)), 330) / (goertzel(after.subarray(Math.round(0.02 * 44100)), 1320) || 1e-9);
  };
  const e2 = await device();
  check(putSlot(e2, 2, buildSlot(two, [[0, L], [L, 2 * L]], 60), "two") === 0, "slot 3 takes two chops");
  e2.web_track(1); e2.web_spk_use(2, 1); take(e2, 0.3);
  const cut = pads(e2);
  e2.web_chop_fx(0, 4, 0); take(e2, 0.1);
  const ring = pads(e2);
  check(cut < 0.1 * ring && ring > 0.3, `CUT on (the default): the second pad stops the first (330 Hz left ${cut.toFixed(3)} of the 1320: the reverb's tail); off: both ring (${ring.toFixed(2)})`);
  e2.web_chop_fx(0, 4, 1);
  const loud = goertzel(((e) => { e.web_test_note(1, 255, 0, 48, 110); const x = take(e, 0.2); e.web_test_note(1, 255, 0, 48, 0); take(e, 2.5); return x; })(e2), 330);
  check(putSlot(e2, 2, buildSlot(two, [[0, L], [L, 2 * L]], 60, undefined, volGain(-12)), "two") === 0, "VOLUME -12 dB: built again");
  e2.web_spk_use(2, 1); take(e2, 0.3);
  const soft = goertzel(((e) => { e.web_test_note(1, 255, 0, 48, 110); const x = take(e, 0.2); e.web_test_note(1, 255, 0, 48, 0); take(e, 2.5); return x; })(e2), 330);
  const db = 20 * Math.log10(soft / loud);
  check(Math.abs(db + 12) < 1, `VOLUME -12 dB plays 12 dB quieter (${db.toFixed(1)} dB)`);
  const st = toStored({ name: "X", root: 60, vol: -7, chops: [[0, 10]], pcm: new Float32Array(10) });
  check(fromStored(st).vol === -7 && volOf(99) === 12 && volOf("x") === 0 && fromStored({ pcm16: new Int16Array(4) }).vol === 0, "VOLUME kept by toStored / fromStored, clamped, 0 when missing");
}

check(sliceTransients(pcm, 8).length === 4, `transients: the four hits found (${sliceTransients(pcm, 8).join(" ")})`);
check(rootFromName("piano_C4.wav") === 60 && rootFromName("Bass F#2") === 42 && rootFromName("loop") === 60, "a root from a file name");
// MATCH TEMPO (Dec 2): a loop's whole bars at a whole BPM, and the slot played that hair off so it lasts them exactly
{
  const L = Math.round(2 * 240 / 93.6 * RATE), m = matchTempo(L, 120);
  check(m && m.bars === 2 && m.bpm === 94 && Math.abs(m.fit - 94 / 93.6) < 1e-4, `MATCH TEMPO: 2 bars at 93.6 BPM -> 94 (${m && m.bpm}), ${m && ((m.fit - 1) * 100).toFixed(2)} % faster`);
  check(matchTempo(Math.round(240 / 128 * RATE), 120).bpm === 128 && matchTempo(Math.round(4 * 240 / 86 * RATE), 90).bars === 4, "MATCH TEMPO: a bar at 128, 4 bars at 86");
  check(matchTempo(100) === null && fitOf(1.5) === 1 && fitOf("x") === 1, "MATCH TEMPO: too short none; a fit out of range plays as recorded");
  check(fromStored(toStored({ name: "L", root: 60, chops: [], pcm: new Float32Array(400), fit: m.fit })).fit === m.fit, "MATCH TEMPO: the fit kept with the sample");
  // in the engine: a click at the loop's start and its last sample, as one chop; the second click where 2 bars at 94 end
  const e3 = await device(), pcm = new Float32Array(L);
  for (let i = 0; i < 40; i++) { pcm[i] = 0.9 * (i & 1 ? -1 : 1); pcm[L - 40 + i] = 0.9 * (i & 1 ? -1 : 1); }
  const endAt = (built) => {
    putSlot(e3, 0, built, "loop"); e3.web_track(1); for (let i = 0; i < 20; i++) e3.web_render(128);
    e3.web_spk_use(0, 1); for (let i = 0; i < 200; i++) e3.web_render(128);
    const x = hear(e3, 1, 48, L / RATE + 0.5);
    let first = -1, last = -1;
    for (let i = 0; i < x.length; i++) if (Math.abs(x[i]) > 0.05) { if (first < 0) first = i; if (i > first + 44100) { last = i; break; } }
    return last - first;
  };
  const plain = endAt(buildSlot(pcm, [[0, L]], 60)), fitted = endAt(buildSlot(pcm, [[0, L]], 60, undefined, 1, m.fit));
  const want = 2 * 240 / 94 * 44100, asRec = (L - 40) / RATE * 44100;
  check(Math.abs(plain - asRec) < 20 && Math.abs(fitted - plain / m.fit) < 12,
    `MATCH TEMPO in the engine: the loop's end ${fitted} samples in (2 bars at 94: ${Math.round(want * (L - 40) / L)}), as recorded ${plain} (${Math.round(asRec)})`);
}
// the chops' starts: a millisecond before each hit, not anywhere in a 12 ms window (Dec 2: "don't stay locked in time")
{
  const x = new Float32Array(RATE); for (let i = 3000; i < 6000; i++) x[i] = Math.exp(-(i - 3000) / 500) * 0.8 * Math.sin(i * 0.4);
  const a = attackAt(x, 3072);
  check(a >= 3000 - 30 && a <= 3000, `a chop starts at the attack (${a}, the hit at 3000)`);
}
console.log(fails ? `${fails} FAILED` : "all ok");
process.exit(fails ? 1 : 0);
