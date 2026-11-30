// SPDX-License-Identifier: GPL-3.0-only
// The STUDIO page's engine calls (web/emu/studio.html): the editor protocol through felucca_web.c web_sysex, the
// preview notes (web_m_note) and the transport (web_m_transport), on the built emulator in node:
//   node web/emu/studio_page_test.mjs [build/emu/felucca.wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";

const wasmPath = process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url).pathname;
const wasm = fs.readFileSync(wasmPath);
let fails = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fails++; };
const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB);
const ex = instance.exports;
ex._initialize(); ex.web_nor_erase(); ex.web_seed(4242); ex.web_boot();
const run = (s) => { for (let i = 0; i < Math.round(44100 * s / 128); i++) ex.web_render(128); };
const peak = (s) => { let p = 0; for (let i = 0; i < Math.round(44100 * s / 128); i++) { ex.web_render(128); const l = new Float32Array(ex.memory.buffer, ex.web_out_l(), 128); for (const x of l) p = Math.max(p, Math.abs(x)); } return p; };
run(1.0);
// one frame in, its reply's arguments (after the cmd byte) out
const sx = (cmd, args = []) => {
  const f = [0x7D, 0x46, 0x4C, cmd, ...args];
  new Uint8Array(ex.memory.buffer, ex.web_sx_in(), f.length).set(f);
  const n = ex.web_sysex(f.length), u = Array.from(new Uint8Array(ex.memory.buffer, ex.web_sx_out(), n));
  return u.length ? u.slice(5, u.indexOf(0xF7)) : null;
};
const v14 = (v) => { v += 8192; return [v & 127, v >> 7 & 127]; };
const rv14 = (a, i) => (a[i] | a[i + 1] << 7) - 8192;

// INFO: the engines by name, ACID and DCO among them
{
  const a = sx(1);
  const txt = String.fromCharCode(...a.map((c) => c || 124));
  check(a && txt.includes("|ACID|DCO|"), "INFO names the engines (ACID, DCO)");
  check(sx(99) === null, "an unknown command: no reply");
  check(sx(1).length > 0 && (() => { new Uint8Array(ex.memory.buffer, ex.web_sx_in(), 4).set([0x7D, 0x46, 0x00, 1]); return ex.web_sysex(4) === 0; })(), "another header: ignored");
}
// TRACK: five tracks; select one
{
  const a = sx(27);
  check(a[1] === 5, "TRACK: five tracks");
  const b = sx(27, [2]);
  check(b[0] === 2, "TRACK 2 picks SYNTH 2");
}
// TRACK_STEP: write a step anywhere, read it back; the device plays it
{
  const st = [2, 5, 2, 60, 64, 0, 0, 0, 0, 110, 0, 0, 0, 100, 1, 8, 0];   // track 2, step 6: C4 + E4
  const r = sx(30, st);
  check(r[2] === 2 && r[3] === 60 && r[4] === 64 && r[7] === 0 && r[9] === 110, "TRACK_STEP writes a chord");
  const back = sx(30, [2, 5]);
  check(JSON.stringify(back.slice(0, 10)) === JSON.stringify(r.slice(0, 10)), "and reads it back");
  const kit = sx(30, [0, 2, 0, 0, 0, 0, 0, 0, 0, 100, 1 | 8, 1, 0, 100, 1, 8, 0]);   // DRUMS step 3: KICK (accented) + HAT
  check(kit[10] === 9 && kit[11] === 1, "a drum step's hits and accents");
  const tie = sx(30, [2, 6, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 100, 1, 8, 0]);
  check(tie[7] === 1, "a TIE step");
}
// TRACK_PARAM: a send set and clamped
{
  const r = sx(31, [1, 36, ...v14(90)]);
  check(rv14(r, 2) === 90, "TRACK_PARAM sets SYNTH 1's REVERB");
  const c = sx(31, [1, 36, ...v14(500)]);
  check(rv14(c, 2) === 127, "and clamps it");
}
// PRESET: ACID's third sound on SYNTH 2; PERC refuses a synth
{
  sx(27, [2]);
  const r = sx(8, [30, 2]);
  check(r[0] === 30 && r[1] === 2, "PRESET puts ACID 3 on SYNTH 2");
  const t = sx(27);
  check(t[2 + 2 * 6] === 30, "TRACK reports it");
  const percEng = t[2 + 4 * 6];
  sx(27, [4]);
  sx(8, [30, 0]);
  check(sx(27)[2 + 4 * 6] === percEng, "PERC keeps its kit (no synths there)");
}
// NAMES and DESC
{
  const a = sx(10, [31]);
  check(a[0] === 31 && a[1] >= 10, `NAMES: DCO's ${a[1]} sounds`);
  sx(27, [1]);
  const d = sx(5, [0, 26]);   // SCL
  const txt = String.fromCharCode(...d.slice(9).map((c) => c || 124));
  check(d[2] === 8 && txt.includes("MIN"), "DESC: SCALE is an enum with MIN");
}
// SONG sections: a slot per track (5), set and read
{
  const r = sx(33, [5, 2, 0, 1, 4, 5, 6, 2, 1, 1, 1, 1, 1, 1]);   // section 1: A B - E F x2; section 2: all B x1
  check(r && r[1] !== 1, "SONG op 5 takes two sections of five lanes (rc " + (r && r[1]) + ")");
  const q = sx(33, [4]);
  check(q[2] === 2 && JSON.stringify(q.slice(6, 12)) === JSON.stringify([0, 1, 4, 5, 6, 2]), "and reads them back");
}
// the preview note and the transport
{
  run(0.5);
  ex.web_m_note(1, 60, 110);
  const p = peak(0.3);
  ex.web_m_note(1, 60, 0);
  check(p > 0.01, "web_m_note plays SYNTH 1 (" + p.toFixed(3) + ")");
  check(sx(27)[0] === 1, "and picks it");
  ex.web_m_transport(1); run(0.3);
  check(ex.web_playing() === 1, "web_m_transport(1) plays");
  ex.web_m_transport(2); run(0.3);
  check(ex.web_playing() === 0, "web_m_transport(2) stops");
}
// ACCOMPANIMENT with picked instruments (web_gen_force): on in the song made, undone with it
{
  const sd = new Uint32Array(ex.memory.buffer, ex.web_gen_seeds(), 6);
  for (let i = 0; i < 6; i++) sd[i] = (0x1234567 * (i + 3)) | 1;
  ex.web_gen_force(0, (14 << 8 | 48) + 1);   // DRUMS: CLUB 909
  ex.web_gen_force(1, (30 << 8 | 2) + 1);    // CHORDS: ACID's third
  ex.web_gen_force(2, (31 << 8 | 3) + 1);    // BASS: DCO's fourth
  ex.web_gen_force(4, (30 << 8 | 0) + 1);    // PERC: a synth, refused
  ex.web_gen(9, 63, 15, 1); run(0.3);
  const snd = (k) => [ex.web_trk_sound(k) >>> 16, ex.web_trk_sound(k) & 0xFFFF];
  check(snd(0).join() === "14,48" && snd(1).join() === "30,2" && snd(2).join() === "31,3", "the picked instruments: " + [0, 1, 2].map((k) => snd(k).join("/")).join(" "));
  check(snd(4)[0] === 14, "PERC keeps a kit");
  check(ex.web_song_sections() > 0, "and the song is made");
  for (let i = 0; i < 6; i++) sd[i] = (0x7654321 * (i + 5)) | 1;
  ex.web_gen(9, 63, 15, 1); run(0.3);
  check(snd(1).join() !== "30,2" || snd(2).join() !== "31,3", "forgotten after: the next one picks its own");
  for (let i = 0; i < 6; i++) sd[i] = (0x1111111 * (i + 1)) | 1;
  ex.web_gen_force(1, (31 << 8 | 0) + 1);
  const before = snd(1).join();
  ex.web_gen(9, 63, 4, 0); run(0.3);                   // a re-roll of the chords with a pick
  check(snd(1).join() === "31,0", "a re-roll takes a pick too");
  ex.web_undo(); run(0.3);
  check(snd(1).join() === before, "UNDO takes the pick back with it (" + snd(1).join() + ")");
}
console.log(fails ? `${fails} FAILED` : "all ok");
process.exit(fails ? 1 : 0);
