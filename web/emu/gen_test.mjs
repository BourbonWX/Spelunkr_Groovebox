// SPDX-License-Identifier: GPL-3.0-only
// GENERATE (felucca_web.c web_gen, boot_song.c rs_plan / rs_reroll; Ed, Nov 29 2026): every genre makes a song in its tempo
// range and in the key asked, six patterns, SYNTH 3 empty, the keys in key; the parts not ticked of a fresh song empty; a
// re-roll of some parts leaves the other tracks (steps, LEN, sounds), the tempo and an edit of the player's as they were;
// UNDO puts the song before back exactly, UNDO again the re-roll.
//   node web/emu/gen_test.mjs [build/emu/felucca.wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";
const bytes = fs.readFileSync(process.argv[2] || "build/emu/felucca.wasm");
let fails = 0;
const check = (what, ok, extra = "") => { console.log(`gen: ${what.padEnd(74)} ${ok ? "ok" : "FAIL"} ${extra}`); if (!ok) fails++; };
const { instance } = await WebAssembly.instantiate(bytes, WASI_STUB);
const ex = instance.exports, mem = ex.memory, dec = new TextDecoder();
ex._initialize(); ex.web_nor_erase(); ex.web_boot(); ex.web_plain(1);
const render = (ms) => { for (let k = 0; k < ms * 44.1; k += 128) ex.web_render(128); };
const guide = () => JSON.parse(dec.decode(new Uint8Array(mem.buffer, ex.web_guide(), ex.web_guide_len())));
render(3000);
let rng = 12345;
const rnd = () => (rng = (rng * 1103515245 + 12345) >>> 0) | 1;
const dice = () => Array.from({ length: 6 }, rnd);
const gen = (g, key, parts, fresh, seeds) => {
  const sd = new Uint32Array(mem.buffer, ex.web_gen_seeds(), 6);
  for (let i = 0; i < 6; i++) sd[i] = seeds[i];
  ex.web_gen(g, key, parts, fresh ? 1 : 0);
  render(200);
};
const sigs = () => Array.from({ length: 6 }, (_, p) => Array.from({ length: 5 }, (_, k) => ex.web_pat_sig(p, k) >>> 0));
const sounds = () => Array.from({ length: 5 }, (_, k) => ex.web_trk_sound(k) >>> 0);
const info = () => { const i = ex.web_gen_info() >>> 0; return { g: i & 255, src: (i >> 8) & 255, root: (i >> 16) & 255, mode: i >>> 24 }; };
const minorMode = (m) => m === 0 || m === 1;
// the genres' tempo ranges (boot_song.c STYLE: bpm .. bpm + 2 (n - 1))
const BPM = { 0: [116, 150], 1: [70, 90], 2: [96, 124], 3: [72, 92], 4: [70, 128], 5: [96, 120], 6: [110, 128], 7: [160, 176], 8: [170, 176],
  9: [120, 128], 10: [134, 140], 11: [130, 136], 12: [125, 137], 13: [90, 118], 14: [150, 158], 15: [80, 94], 16: [86, 96], 17: [126, 136], 18: [158, 162],
  19: [112, 124], 20: [120, 140], 21: [120, 160], 22: [120, 160], 23: [62, 76], 24: [150, 174], 25: [104, 130], 26: [96, 110],
  27: [120, 140], 28: [110, 126], 29: [112, 126], 30: [96, 110] };

const notes = (p, k) => ex.web_pat_notes(p, k);

// 1. every genre, a few keys each, all four parts
{
  let badT = [], badKey = [], badPat = [], badLead = [], badQ = [];
  for (let g = 0; g < 31; g++) for (const key of [0 | 1 << 4, 9 | 0 << 4, 5 | 1 << 4, 63]) {
    gen(g, key, 15, true, dice());
    const bpm = guide().bpm, inf = info(), s = sigs(), gd = guide();
    if (bpm < BPM[g][0] || bpm > BPM[g][1]) badT.push(`${g}:${bpm}`);
    if (inf.g !== g) badKey.push(`${g} genre ${inf.g}`);
    if (key !== 63 && (inf.root !== (key & 15) || minorMode(inf.mode) !== !!(key >> 4 & 1))) badKey.push(`${g} key ${key} -> ${inf.root}/${inf.mode}`);
    for (let p = 0; p < 6; p++) for (const k of [0, 1, 2, 4]) if (!notes(p, k) && !(k === 4 && p === 0)) badPat.push(`${g} ${p}/${k}`);
    for (let p = 0; p < 6; p++) if (notes(p, 3)) badLead.push(`${g} ${p}`);
    if (!gd.key || gd.key[2] !== 1) badQ.push(`${g} ${JSON.stringify(gd.key)}`);
  }
  check("31 genres x 4 keys: the tempo in the genre's range", !badT.length, badT.slice(0, 6).join(" "));
  check("... the genre asked, and the key asked (root, major or minor)", !badKey.length, badKey.slice(0, 6).join(" "));
  check("... drums, chords, bass, PERC written in A..F (PERC may rest in the intro)", !badPat.length, badPat.slice(0, 8).join(" "));
  check("... SYNTH 3 empty in every pattern (the player's tune)", !badLead.length, badLead.slice(0, 6).join(" "));
  check("... keys stay in key (QUANT on)", !badQ.length, badQ.slice(0, 4).join(" "));
}

// 2. a fresh song with DRUMS and BASS only: the others empty
gen(9, 0 | 1 << 4, 1 | 8, true, dice());
{
  const empty = (k) => [0, 1, 2, 3, 4, 5].every((p) => !notes(p, k));
  check("fresh, DRUMS + BASS: drums and bass written, PERC and CHORDS empty", !empty(0) && !empty(2) && empty(1) && empty(4) && empty(3));
}

// 3. re-roll DRUMS over a fresh song: the other tracks, their sounds and the tempo as they were
const base = dice();
gen(17, 7 | 1 << 4, 15, true, base);
const s0 = sigs(), snd0 = sounds(), bpm0 = guide().bpm;
const seeds1 = base.slice(); seeds1[1] = rnd();
gen(17, 7 | 1 << 4, 1, false, seeds1);
{
  const s1 = sigs(), snd1 = sounds();
  const same = (k) => s0.every((r, p) => r[k] === s1[p][k]);
  const changed = s0.filter((r, p) => r[0] !== s1[p][0]).length;
  check("re-roll DRUMS: new drums in main A and main B (the intro, bridge, build: the genre's)", s0[1][0] !== s1[1][0] && s0[2][0] !== s1[2][0], `${changed} of 6`);
  check("... chords, bass, SYNTH 3, PERC: every pattern's steps as they were", same(1) && same(2) && same(3) && same(4));
  check("... their sounds as they were; the tempo too", snd0.slice(1).every((v, k) => v === snd1[k + 1]) && guide().bpm === bpm0, `${bpm0} ${guide().bpm}`);
  // 4. UNDO, UNDO again
  ex.web_undo(); render(200);
  const u = sigs();
  check("UNDO: every pattern as before the re-roll (kind 1)", JSON.stringify(u) === JSON.stringify(s0) && ex.web_undo_last() === 1);
  ex.web_undo(); render(200);
  check("UNDO again: the re-roll back", JSON.stringify(sigs()) === JSON.stringify(s1) && ex.web_undo_last() === 1);
}

// 5. the same dice: the same song (so the page's kept dice rebuild the kept parts' plan)
gen(10, 2 | 1 << 4, 15, true, base);
const a1 = sigs();
gen(10, 2 | 1 << 4, 15, true, base);
check("the same dice, genre and key: the same song", JSON.stringify(a1) === JSON.stringify(sigs()));

// 6. CHORDS + BASS re-rolled: new chords, the key's kind kept, drums and PERC as they were
{
  const b2 = dice();
  gen(9, 4 | 0 << 4, 15, true, b2);
  const before = sigs(), m0 = info().mode;
  const s2 = b2.slice(); s2[3] = rnd(); s2[4] = rnd();
  gen(9, 4 | 0 << 4, 4 | 8, false, s2);
  const after = sigs(), m1 = info().mode;
  const same = (k) => before.every((r, p) => r[k] === after[p][k]);
  check("re-roll CHORDS + BASS: drums and PERC as they were, chords new", same(0) && same(4) && !same(1));
  check("... still major (E major asked), the root kept", !minorMode(m0) && !minorMode(m1) && info().root === 4, `${m0} ${m1}`);
}

// 7. a fresh GENERATE undone: the song before (kind 2): NEW's, one empty pattern in use
ex.web_new_song(0); render(300);
const g0 = guide();
gen(8, 63, 15, true, dice());
const g1 = guide();
ex.web_undo(); render(300);
const g2 = guide(), cur = g2.cur;
check("a fresh GENERATE undone: the song before back (kind 2)", ex.web_undo_last() === 2 && g1.used === 63 && g2.used === g0.used
  && g2.bpm === g0.bpm && [0, 1, 2, 3, 4].every((k) => !notes(cur, k)), `used ${g0.used} -> ${g1.used} -> ${g2.used}`);

// 8. heard: a few genres play without clipping or silence
{
  let over = 0, quiet = 0;
  for (const g of [7, 8, 9, 10, 17, 18]) {
    gen(g, 63, 15, true, dice());
    ex.web_buttons(1 << 10); render(80); ex.web_buttons(0);   // PLAY (panel.c B_PLAY)
    let pk = 0, e = 0, n = 0;
    for (let t = 0; t < 4000 * 44.1; t += 128) {
      ex.web_render(128);
      const L = new Float32Array(mem.buffer, ex.web_out_l(), 128);
      for (const v of L) { pk = Math.max(pk, Math.abs(v)); e += v * v; n++; }
    }
    ex.web_buttons(1 << 10); render(80); ex.web_buttons(0); render(300);
    over += pk >= 1; quiet += Math.sqrt(e / n) < 0.003;
  }
  check("JUNGLE, DRUM & BASS, HOUSE, TRANCE, TECHNO, FOOTWORK play: no clip, not silent", !over && !quiet, `${over} ${quiet}`);
}
console.log(fails ? `gen: ${fails} FAILED` : "gen: all ok");
process.exit(fails ? 1 : 0);
