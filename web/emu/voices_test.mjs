// Voices on the synth channels (Ed, Dec 9 2026: "I'm struggling to get 4 note polyphony out of any of them").
// The web build's budget is 24 (build_emu_clang.sh -DNBUDGET=24; the FM-1 keeps 12): the kits keep their 6, and every
// synth channel can sound 4 notes at once, all three together. AUTO gives 4 to every kind of sound but a bass (MONO).
//   node web/emu/voices_test.mjs [build/emu/felucca.wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";

const bytes = fs.readFileSync(process.argv[2] || "build/emu/felucca.wasm");
let fails = 0;
const ok = (c, what) => { console.log((c ? "ok   " : "FAIL ") + what); if (!c) fails++; };

const boot = async () => {
  const { instance } = await WebAssembly.instantiate(bytes, WASI_STUB);
  const ex = instance.exports; ex._initialize(); ex.web_nor_erase(); ex.web_seed(7); ex.web_boot();
  return ex;
};
const runFor = (ex, s) => { for (let i = 0; i < 44100 * s / 128; i++) ex.web_render(128); };
const guide = (ex) => { const p = ex.web_guide(), m = new Uint8Array(ex.memory.buffer); let e = p; while (m[e]) e++; return JSON.parse(new TextDecoder().decode(m.subarray(p, e))); };
const CHORD = [60, 64, 67, 71];
const hold = (ex, k, vel, o = 0) => CHORD.forEach((n) => ex.web_trk_note(k, n + o, vel));

// power-on: KEYS (an EP) and MELODY get 4 from AUTO, BASS stays mono
{
  const ex = await boot(); runFor(ex, 1);
  const vox = guide(ex).tracks.map((t) => t.vox);
  ok(vox[1] === 4 && vox[3] === 4, `AUTO gives KEYS and MELODY 4 voices (got ${vox[1]}, ${vox[3]})`);
  ok(vox[2] === 1, `AUTO keeps the power-on bass mono (got ${vox[2]})`);
  [1, 2, 3].forEach((k) => hold(ex, k, 100)); runFor(ex, 0.1);
  const act = [1, 2, 3].map((k) => ex.web_trk_active(k));
  ok(act[0] === 4 && act[2] === 4 && act[1] === 1, `a 4-note chord held on all three sounds 4 / 1 / 4 (got ${act.join(" / ")})`);
}

// every synth engine in the browser, on all three channels at VOICES 4 at once: 12 notes sound, none stolen
for (const e of [4, 17, 18, 20, 24, 30, 31, 32, 33, 34, 35]) {
  const ex = await boot(); runFor(ex, 0.5);
  [1, 2, 3].forEach((k) => ex.web_test_sound(k, e, 0)); runFor(ex, 0.3);
  ok(guide(ex).tracks.slice(1, 4).every((t) => t.vox === 4), `engine ${e}: VOICES 4 gives each synth channel 4`);
  [1, 2, 3].forEach((k) => hold(ex, k, 110, (k - 2) * 12)); runFor(ex, 0.05);
  const act = [1, 2, 3].map((k) => ex.web_trk_active(k));
  ok(act.every((n) => n === 4), `engine ${e}: 4 + 4 + 4 notes sound together (got ${act.join(" + ")})`);
}

console.log(fails ? `${fails} FAILED` : "voices: all ok");
process.exit(fails ? 1 : 0);
