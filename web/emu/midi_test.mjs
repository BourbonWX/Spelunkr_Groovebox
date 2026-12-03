// SPDX-License-Identifier: GPL-3.0-only
// EXPORT / IMPORT MIDI (Dec 3 2026): midifile.js's writer and reader agree (notes, lengths, channels, the tempo, running
// status); a random song's pattern exported (bounce.js midiRun: what the device plays), each part imported back onto its
// own track (felucca_web.c web_midi_import) and exported again: the same notes at the same times; UNDO brings an imported
// pattern back; the song exports whole.   node web/emu/midi_test.mjs [wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";
import { midiRun, resampleRun } from "./bounce.js";
import { resampledSample, RATE } from "./spk_samples.js";
import { smfWrite, smfRead, stepsOf, notesOfCapture } from "./midifile.js";
const wasm = fs.readFileSync(process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url).pathname);
let fails = 0;
const check = (ok, what) => { console.log((ok ? "ok   " : "FAIL ") + what); if (!ok) fails++; };
const names = ["DRUMS", "SYNTH 1", "SYNTH 2", "SYNTH 3", "PERC", "LEAD"];

{ // the file itself
  const f = smfRead(smfWrite({ bpm: 94, tracks: [{ name: "DRUMS", ch: 9, notes: [{ tick: 0, len: 240, note: 36, vel: 100 }, { tick: 480, len: 240, note: 38, vel: 120 }] },
                                                  { name: "SYNTH 1", ch: 0, notes: [{ tick: 135, len: 960, note: 60, vel: 90 }] }] }));
  check(f.bpm === 94 && f.parts.length === 2 && f.parts[0].ch === 9 && f.parts[1].notes[0].len === 960 && f.parts[0].notes[1].vel === 120, "a file written reads back (tempo, channels, lengths, velocities)");
  const st = stepsOf(f.parts[1].notes, f.ppq);
  check(JSON.stringify(st.steps) === "[[1,60,90,8,10]]" && st.len === 16, "a note 1/8 of a 16th late: step 2, nudge +2, held 8 steps");
  check(JSON.stringify(stepsOf(f.parts[1].notes, f.ppq, { snap: true }).steps) === "[[1,60,90,8,8]]", "SNAP: no nudge");
  const hand = Uint8Array.from([0x4D, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, 0x4D, 0x54, 0x72, 0x6B, 0, 0, 0, 13, 0, 0x90, 60, 100, 24, 60, 0, 0, 62, 90, 0x30, 62, 0]);
  const h = smfRead(hand).parts[0].notes;
  check(h.length === 2 && h[1].note === 62 && h[1].len === 48, "running status and note-on velocity 0 as a note off");
  let bad = ""; try { smfRead(new Uint8Array([1, 2, 3])); } catch (e) { bad = e.message; }
  check(/not a MIDI file/.test(bad), "not a MIDI file: refused");
  const by = notesOfCapture(new Uint32Array([0, 36 << 8 | 100 << 16, 5512, 36 << 8, 1000, 5 | 60 << 8 | 100 << 16]), { bpm: 120, end: 88200 });
  check(by.get(0)[0].len === 120 && by.get(5)[0].len === 1898, "the device's catch: a note's length, one left held cut at the end");
}
for (const seed of [3, 11, 29]) {
  const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB); const ex = instance.exports;
  ex._initialize(); ex.web_nor_erase(); ex.web_seed(seed); ex.web_boot();
  for (let i = 0; i < 44100 * 1.5 / 128; i++) ex.web_render(128);
  for (let r = 0; r <= seed % 5; r++) { ex.web_test_random_song(); for (let i = 0; i < 200; i++) ex.web_render(128); }   // (a different song each pass)
  const a = smfRead(new Uint8Array((await midiRun({ wasm, mem: ex.memory.buffer.slice(0), song: false, loops: 1, names, base: "a" })).files[0].data));
  for (const part of a.parts) {
    const k = names.indexOf(part.name); if (k < 0 || k > 4) continue;
    const { steps, len } = stepsOf(part.notes, a.ppq, { max: 64 });
    new Uint8Array(ex.memory.buffer, ex.web_mimp_buf(), steps.length * 5).set(steps.flat());
    if (ex.web_midi_import(k, steps.length, len)) check(false, `seed ${seed}: ${part.name} imported`);
  }
  const b = smfRead(new Uint8Array((await midiRun({ wasm, mem: ex.memory.buffer.slice(0), song: false, loops: 1, names, base: "b" })).files[0].data));
  const key = (f) => f.parts.map((p) => p.name + ":" + p.notes.map((n) => `${n.note}@${Math.round(n.tick / 30)}`).sort().join(",")).join("|");
  check(key(a) === key(b) && a.parts.length >= 3, `seed ${seed}: exported, imported part by part, exported again: the same notes (${a.parts.map((p) => p.name + " " + p.notes.length).join(", ")})`);
  if (seed === 3) {
    const sigs = () => [0, 1, 2, 3, 4, 5].map((q) => ex.web_pat_sig(q, 1)).join(","), sig0 = sigs();   // (the pattern playing: any of A..F)
    const { steps, len } = stepsOf([{ tick: 0, len: 120, note: 72, vel: 100 }], 480);
    new Uint8Array(ex.memory.buffer, ex.web_mimp_buf(), 5).set(steps.flat());
    ex.web_midi_import(1, 1, len);
    const changed = sigs();
    ex.web_undo();
    check(changed !== sig0 && sigs() === sig0, "an import into SYNTH 1, then UNDO: the pattern as it was");
    // RESAMPLE: the pattern into a slot's sample, exactly its length (so it loops in time), chopped; one track alone
    const loop = ex.web_pattern_frames();
    const mix = await resampleRun({ wasm, mem: ex.memory.buffer.slice(0), only: -1, loops: 2 });
    const one = await resampleRun({ wasm, mem: ex.memory.buffer.slice(0), only: 0, loops: 1 });
    const rm = (x) => Math.sqrt(x.l.reduce((a, v) => a + v * v, 0) / x.n);
    check(mix.n === 2 * loop && one.n === loop && rm(one) > 0.001 && rm(one) < rm(mix), `RESAMPLE: the take is the pattern's length exactly (${loop} x 2 frames); DRUMS alone is quieter than the mix`);
    const { s: smp1 } = await resampledSample(mix.l, mix.r, mix.rate, "MIX A");
    check(Math.abs(smp1.pcm.length - mix.n * RATE / mix.rate) <= 1 && smp1.trim[0] === 0 && smp1.trim[1] === smp1.pcm.length && smp1.chops.length >= 2 && smp1.name === "MIX A",
      `RESAMPLE: a slot's sample, ${smp1.pcm.length} samples at 22.05 kHz, untrimmed, ${smp1.chops.length} chops`);
    const s = await midiRun({ wasm, mem: ex.memory.buffer.slice(0), song: true, names, base: "s" });
    const fs2 = smfRead(new Uint8Array(s.files[0].data));
    check(s.seconds > 20 && fs2.parts.reduce((n, p) => n + p.notes.length, 0) > 500, `the whole song: ${s.seconds.toFixed(0)} s, ${fs2.parts.length} tracks`);
  }
}
console.log(fails ? `${fails} FAILED` : "midi: all ok");
process.exit(fails ? 1 : 0);
