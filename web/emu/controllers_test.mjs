// SPDX-License-Identifier: GPL-3.0-only
// YOUR CONTROLLER (Dec 9, spk_controllers.js): the profiles find their controllers by name, a knob is the picked channel's
// sound, a pad DRUMS (the picked channel left as it is), a fader a level, TEACH moves a control; and on the device
// (felucca_web.c web_trk_note / web_trk_cc): a pad sounds on DRUMS with SYNTH 1 picked, a fader sets DRUMS's level.
//   node web/emu/controllers_test.mjs [build/emu/felucca.wasm]
import fs from "fs";
import { WASI_STUB } from "./worklet.js";
import * as C from "./spk_controllers.js";
let bad = 0;
const check = (w, ok) => { console.log((ok ? "ok   " : "FAIL ") + w); if (!ok) bad++; };

// ---- the profiles
const names = { "MPK mini Plus II MIDI 1": "mpkminiplus2", "MPK mini Plus": "mpkminiplus", "MPK mini IV": "mpkmini4", "MPK mini 3": "mpkmini3",
  MPKmini2: "mpkmini2", "Arturia MiniLab 3 MIDI": "minilab3", "Minilab37 MIDI": "minilab3", "Launchkey Mini MK4 25 MIDI": "lkmini4",
  "Launchkey Mini MK3 MIDI 1": "lkmini3", "nanoKEY2 KEYBOARD": "keysonly", "Komplete Kontrol M32": "m32" };
check("each controller found by its port's name", Object.entries(names).every(([n, id]) => (C.profileFor(n) || {}).id === id));
check("an unknown keyboard: none (the keys still play)", C.profileFor("USB Keyboard") === null);
const plus2 = C.controlsOf(C.profileById("mpkminiplus2"), { taught: {} });
let r = C.translate(plus2, [0xB0, 70, 33]);
check(`MPK mini Plus II: knob 1 (CC 70) is CUTOFF (CC 74) = 33: ${r.do} ${r.cc} ${r.v}`, r.do === "cc" && r.cc === 74 && r.v === 33);
r = C.translate(plus2, [0xB3, 77, 90]);
check("knob 8 on any channel: LEVEL (CC 7)", r.do === "cc" && r.cc === 7 && r.v === 90);
r = C.translate(plus2, [0x99, 37, 100]);
check(`pad 2 (note 37, channel 10): SNARE on DRUMS: ${r.do} ${r.note}`, r.do === "pad" && r.note === 38 && r.vel === 100);
check("its note-off: a pad let go", C.translate(plus2, [0x89, 37, 0]).vel === 0);
check("a key (note 37 on channel 1): on to the device", C.translate(plus2, [0x90, 37, 100]).do === "pass");
check("the mod wheel, pitch bend: on to the device", C.translate(plus2, [0xB0, 1, 64]).do === "pass" && C.translate(plus2, [0xE0, 0, 64]).do === "pass");
const ml3 = C.controlsOf(C.profileById("minilab3"), { taught: {} });
r = C.translate(ml3, [0xB0, 85, 50]);
check("MiniLab 3: fader 3 (CC 85) is SYNTH 1's level", r.do === "level" && r.k === 1 && r.v === 50);
const taught = { taught: { k1: { s: 0xB0, ch: 0, n: 30 } } };
const t2 = C.controlsOf(C.profileById("mpkminiplus2"), taught);
check("TEACH: knob 2 on CC 30 (RESONANCE)", C.translate(t2, [0xB0, 30, 9]).cc === 71 && C.translate(t2, [0xB0, 71, 9]).do === "pass");
const rel = C.controlsOf(C.profileById("custom"), { taught: { k0: { s: 0xB0, ch: -1, n: 20, rel: 1 } } }), st = {};
C.translate(rel, [0xB0, 20, 3], st);
r = C.translate(rel, [0xB0, 20, 126], st);
check(`an endless encoder (turns): 64 +3 -2 = ${r.v}`, r.v === 65);
check("custom: teachable knobs, pads, PLAY STOP REC", C.controlsOf(C.profileById("custom"), {}).filter((c) => c.kind === "button").length === 3);

// ---- what the MIDI button says (Dec 9, Ed's Linux laptop: "4 KEYBOARDS" for one MPK mini Plus II)
const lab = (n) => C.midiDevices(n).text;
check(`one controller's ports and Linux's Midi Through: "${lab(["Midi Through Port-0", "MPK mini Plus II MIDI Port", "MPK mini Plus II DAW Port", "MPK mini Plus II Plugin Port"])}"`,
  lab(["Midi Through Port-0", "MPK mini Plus II MIDI Port", "MPK mini Plus II DAW Port", "MPK mini Plus II Plugin Port"]) === "MPK MINI PLUS II");
check("Midi Through alone: NO KEYBOARD", lab(["Midi Through Port-0"]) === "NO KEYBOARD");
check("ALSA's names (client:port 24:0)", lab(["MPK mini Plus II:MPK mini Plus II MIDI Port 24:0", "MPK mini Plus II:MPK mini Plus II DAW Port 24:1"]) === "MPK MINI PLUS II");
check("a MiniLab 3's four ports: one, its number kept", lab(["Arturia MiniLab 3 MIDI", "Arturia MiniLab 3 DIN THRU", "Arturia MiniLab 3 MCU/HUI", "Minilab3 ALV"]) === "ARTURIA MINILAB 3");
check("two keyboards: 2 KEYBOARDS", lab(["nanoKEY2 KEYBOARD", "MPK mini 3"]) === "2 KEYBOARDS");

// ---- the device
const wasm = fs.readFileSync(process.argv[2] || new URL("../../build/emu/felucca.wasm", import.meta.url));
const { instance } = await WebAssembly.instantiate(wasm, WASI_STUB); const ex = instance.exports;
ex._initialize(); ex.web_nor_erase(); ex.web_seed(7); ex.web_boot();
const run = (s) => { let pk = 0; for (let i = 0; i < 44100 * s / 128; i++) { ex.web_render(128); const o = new Float32Array(ex.memory.buffer, ex.web_out_l(), 128); for (const v of o) pk = Math.max(pk, Math.abs(v)); } return pk; };
const guide = () => { const p = ex.web_guide(), m = new Uint8Array(ex.memory.buffer); let e = p; while (m[e]) e++; return JSON.parse(new TextDecoder().decode(m.subarray(p, e))); };
run(1.5);
ex.web_m_note(1, 0, 0);                                   // (SYNTH 1 picked)
run(0.3);
const quiet = run(0.3);
ex.web_trk_note(0, 36, 110); const kick = run(0.25); ex.web_trk_note(0, 36, 0); run(0.2);
const g = guide();
check(`a pad on DRUMS sounds (${quiet.toFixed(3)} -> ${kick.toFixed(3)}), SYNTH 1 still picked (sel ${g.sel})`, kick > quiet + 0.05 && g.sel === 1);
const lv0 = g.tracks[0].lv;
ex.web_trk_cc(0, 7, 20); run(0.05);
const lv1 = guide().tracks[0].lv;
check(`a fader: DRUMS's level ${lv0} -> ${lv1}`, lv1 !== lv0 && lv1 < lv0);
console.log(bad ? `controllers: ${bad} FAILED` : "controllers: all ok");
process.exit(bad ? 1 : 0);
