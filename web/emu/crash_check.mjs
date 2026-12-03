// SPDX-License-Identifier: GPL-3.0-only
// A stress run of the built emulator (Ed, Dec 3 2026: the page froze after user-sample chops on SYNTH 1 and SYNTH 3,
// POLISH, an analog VAPOR, a JAM of the FX kept with JAM REC; then froze again at every start). The session as the
// page drives it, in the real WebAssembly, then a fresh copy started from the flash it left (the page's reload). A
// trap (a division by zero, a float out of an int's range, a read past memory) is what stops the page's audio for good.
//   node web/emu/crash_check.mjs [wasm] [seeds]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";

const wasm = fs.readFileSync(process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url).pathname);
const seeds = +(process.argv[3] || 2);
let rs = 1;
const rnd = () => { rs ^= rs << 13; rs >>>= 0; rs ^= rs >>> 17; rs ^= rs << 5; rs >>>= 0; return rs; };

async function dev(nor) {
  const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB);
  const ex = Object.assign({}, instance.exports);   // (the exports object is frozen)
  ex._initialize(); ex.web_nor_erase();
  if (nor) new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()).set(nor);
  ex.web_seed(rnd()); ex.web_boot();
  ex.r = (ms) => { const n = Math.round(ms * 44.1); for (let k = 0; k < n; k += 128) ex.web_render(Math.min(128, n - k)); };
  ex.tap = (b) => { ex.web_buttons(1 << b); ex.r(80); ex.web_buttons(0); ex.r(120); };
  return ex;
}
function sample(ex, k, secs, slices) {                   // random ADPCM: a whole and its chops (as buildSlot lays them out)
  const n = secs * 22050, bytes = (n + 1) >> 1, per = Math.floor(n / slices), cap = ex.web_spk_cap();
  const d = new Uint8Array(ex.memory.buffer, ex.web_spk_data(k), cap), m = new Uint32Array(ex.memory.buffer, ex.web_spk_meta(), 4 + 4 * 24);
  for (let i = 0; i < cap; i++) d[i] = rnd() & 255;
  m[0] = n; m[1] = 60 * 16; m[2] = slices; m[3] = 0;
  let off = (bytes + 1) & ~1;
  for (let i = 0; i < slices; i++) { m[4 + 2 * i] = off; m[5 + 2 * i] = per; off += (((per + 1) >> 1) + 1) & ~1; }
  const nm = new Uint8Array(ex.memory.buffer, ex.web_spk_name(), 16); nm.fill(0); nm.set([75, 77, 65, 82, 84]);
  return ex.web_spk_commit(k);
}
let bad = 0;
for (let s = 1; s <= seeds; s++) {
  rs = s * 2654435761 >>> 0 || 1;
  let step = "boot", ex;
  try {
    ex = await dev(null); ex.r(800);
    step = "samples"; sample(ex, 0, 8 + rnd() % 22, 8 + rnd() % 5); sample(ex, 1, 2 + rnd() % 6, 8 + rnd() % 5);
    step = "song"; ex.web_new_song(1); ex.r(300);
    ex.web_track(1); ex.web_spk_use(0, 1); ex.web_track(3); ex.web_spk_use(1, 1); ex.r(50);
    step = "polish"; for (let i = 0; i < 18; i++) ex.web_polish(i, rnd() % 128);
    ex.web_polish(0, 1); ex.web_polish(5, 1); ex.web_polish(10, 1); ex.web_polish(14, 1);
    step = "vapor"; ex.web_vapor_kind(1 + rnd() % 4); for (let i = 0; i < 4; i++) ex.web_vapor(i, rnd() % 128);
    ex.web_vapor_trim(rnd() % 32); ex.web_vapor_eq(rnd() % 25, rnd() % 25); ex.web_vapor_nr(rnd() % 2);
    ex.web_jam_rec(1);
    ex.tap(10);                                         // (B_PLAY)
    for (let j = 0; j < 3; j++) {
      step = "jam " + j; ex.web_fx_mode(1, 1);
      for (let i = 0; i < 600; i++) {
        switch (rnd() % 7) {
          case 0: ex.web_keys((1 << rnd() % 20) | (rnd() & 1 ? 1 << rnd() % 20 : 0)); break;
          case 1: ex.web_keys(0); break;
          case 2: ex.web_xy(rnd() & 1, rnd() % 128, rnd() % 128, 1, rnd() % 5); break;
          case 3: ex.web_xy(rnd() & 1, 64, 64, 0, rnd() % 5); break;
          case 4: ex.web_level(rnd() % 6, rnd() % 128); break;
          case 5: ex.web_chop_fx(rnd() % 2, rnd() % 8, rnd() % 128); break;
          default: ex.web_chop_pad(48 + rnd() % 24, rnd() & 1 ? 100 : 0);
        }
        ex.r(20 + rnd() % 60);
      }
      ex.web_keys(0); ex.web_xy(0, 64, 64, 0, 0); ex.web_xy(1, 64, 64, 0, 0); ex.web_fx_mode(0, 0);
      ex.tap(10); ex.r(500); ex.tap(10);
    }
    step = "playback"; ex.r(20000); ex.tap(10); ex.web_save_now(); ex.r(300);
    const nor = new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()).slice();
    step = "reload"; ex = await dev(nor); ex.r(1500);
    sample(ex, 0, 10, 8); sample(ex, 1, 4, 8);
    ex.tap(10); step = "reload playing"; ex.r(30000);
    console.log(`ok   seed ${s}: jam ${ex.web_jam_n()} moves after the reload`);
  } catch (e) {
    bad++;
    console.log(`FAIL seed ${s} at ${step}: ${e && e.message}\n${(e && e.stack || "").split("\n").slice(1, 8).join("\n")}`);
  }
}
process.exit(bad ? 1 : 0);
