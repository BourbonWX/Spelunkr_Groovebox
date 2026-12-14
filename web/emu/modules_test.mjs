// SPDX-License-Identifier: GPL-3.0-only
// The shared modules both layouts start and play through (Dec 14):  node web/emu/modules_test.mjs
// spk_midi.js: where a MIDI message goes (LEARN, then YOUR CONTROLLER, then LEAD, then the engine) and what the MIDI
// button says (no MIDI, not allowed, Firefox's add-on, no keyboard, a keyboard); spk_engine.js: the wasm asked for with
// the page, the SIMD build falling back to the plain one, a failed download asked for again; spk_gen.js: the genre and
// key in words, and the song's memory (a re-roll keeps the groove, UNDO swaps it back)
import { routeMidi, channelMsg, makeMidiIn } from "./spk_midi.js";
import { wasmLoader } from "./spk_engine.js";
import { genInfo, genMemory, keyName, listAnd, KEY_ANY, GENKEY } from "./spk_gen.js";

let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
const sleep = (t) => new Promise((r) => setTimeout(r, t));

// ---- MIDI: where a message goes
const sent = [];
let hits = 0, learnTakes = false, ctlTakes = false, lead = false;
const r = { learn: { midi: () => learnTakes }, ctl: { handle: () => ctlTakes }, lead: () => lead, send: (m) => sent.push(m), hit: () => hits++ };
ok(channelMsg([0xF8]) === null && channelMsg([0xF0, 1, 2]) === null && channelMsg([0x90, 60]).join() === "144,60,0", "only channel messages, a short one padded");
ok(routeMidi([0x90, 60, 100], r) === "device" && sent.pop().data.join() === "144,60,100" && hits === 1, "a note: to the engine, and the button lights");
ok(routeMidi([0xB0, 7, 64], r) === "device" && hits === 1, "a knob: to the engine, no light");
lead = true;
ok(routeMidi([0x90, 64, 90], r) === "lead" && JSON.stringify(sent.pop()) === '{"type":"leadnote","note":64,"vel":90}', "LEAD picked: a note plays LEAD");
ok(routeMidi([0x80, 64, 0], r) === "lead" && sent.pop().vel === 0, "and its note off lets go");
ok(routeMidi([0xB0, 1, 3], r) === "device", "LEAD picked: a knob still goes to the engine");
ctlTakes = true; ok(routeMidi([0x90, 36, 100], r) === "ctl", "YOUR CONTROLLER's pad: before LEAD");
learnTakes = true; ok(routeMidi([0x90, 36, 100], r) === "learn", "MIDI LEARN: before everything");
ok(routeMidi([0xFE], r) === null, "active sensing: nowhere");

// ---- MIDI: what the button says
const shown = [];
const show = (t, c, tip) => shown.push([t, c, tip]);
const port = (name) => ({ name, state: "connected", onmidimessage: null });
await makeMidiIn({ show, message: () => {}, connected: () => "", nav: {} }).on(false);
ok(shown.pop()[0] === "NO MIDI HERE", "no Web MIDI: NO MIDI HERE");
await makeMidiIn({ show, message: () => {}, connected: () => "", nav: { userAgent: "Firefox/140", requestMIDIAccess: async () => { throw new Error("no"); } } }).on(true);
let s = shown.pop();
ok(s[0] === "ALLOW MIDI" && /^MIDI wasn't allowed\. Firefox asks/.test(s[2]), "turned down in Firefox: ALLOW MIDI, and the add-on explained");
const ins = new Map([["a", port("Midi Through Port-0")]]);
const acc = { inputs: ins, onstatechange: null };
const got = [];
const mi = makeMidiIn({ show, ports: (n) => got.push(n), message: (d) => got.push(["msg", d]), connected: (dv) => "tip " + dv.names.join(), nav: { requestMIDIAccess: async () => acc } });
ok(await mi.on(false) && mi.access() === acc, "allowed: the access kept");
s = shown.pop(); ok(s[0] === "NO KEYBOARD" && s[1] === "warn", "only Linux's Midi Through: NO KEYBOARD");
ins.set("b", port("Akai MPK Mini Plus MIDI 1")); acc.onstatechange();
s = shown.pop(); ok(s[1] === "ok" && /Akai/i.test(s[0]) && s[2].startsWith("tip "), "a keyboard plugged in: its name, and the page's tip: " + s[0]);
ins.get("b").onmidimessage({ data: [0x90, 1, 2] });
ok(JSON.stringify(got.pop()) === '["msg",[144,1,2]]' && got.pop().length === 2, "its messages heard, YOUR CONTROLLER told the ports");
const slow = makeMidiIn({ show, message: () => {}, connected: () => "", nav: { requestMIDIAccess: () => new Promise((res) => setTimeout(() => res(acc), 1100)) } });
const pr = slow.on(false); await sleep(1000);
ok(shown[shown.length - 1][0] === "WAITING: ALLOW MIDI", "the browser still asking: WAITING");
await pr;

// ---- the engine's wasm
const asked = [];
const fx = (fail) => async (f) => { asked.push(f); return fail.has(f) ? { ok: false, status: 404 } : { ok: true, arrayBuffer: async () => new TextEncoder().encode(f).buffer }; };
const txt = (b) => new TextDecoder().decode(b);
ok(txt(await wasmLoader("../", true, fx(new Set())).bytes()) === "../felucca-simd.wasm", "SIMD: the SIMD build");
ok(txt(await wasmLoader("", true, fx(new Set(["felucca-simd.wasm"]))).bytes()) === "felucca.wasm", "the SIMD build missing: the plain one");
ok(txt(await wasmLoader("", false, fx(new Set())).bytes()) === "felucca.wasm" && wasmLoader("", false, fx(new Set())).build === "plain", "no SIMD: the plain one");
let down = new Set(["felucca.wasm"]);
const wl = wasmLoader("", false, (f) => fx(down)(f));
let err = ""; try { await wl.bytes(); } catch (e) { err = e.message; }
down = new Set();
ok(err === "felucca.wasm: 404" && txt(await wl.bytes()) === "felucca.wasm", "a failed download: asked for again at SWITCH ON");

// ---- the generator's words and memory
ok(keyName(KEY_ANY) === "any key" && keyName(2 | 1 << 4) === "D minor" && keyName(9) === "A major", "keys in words");
ok(listAnd(["a"]) === "a" && listAnd(["a", "b", "c"]) === "a, b and c", "lists in words");
const i = genInfo({ info: 4 | 13 << 8 | 7 << 16 | 1 << 24, bpm: 84 });
ok(i.name === "VAPORWAVE" && i.from === "SYNTHWAVE" && i.key === "G minor" && i.bpm === 84, `the reply in words: ${i.name} from ${i.from}, ${i.key}`);
ok(genInfo({ info: 9 | 2 << 16 | 3 << 24, bpm: 124 }).key === "D major", "a major mode");
const mem = new Map(), st = { getItem: (k) => mem.get(k) ?? null, setItem: (k, v) => mem.set(k, v), removeItem: (k) => mem.delete(k) };
const gm = genMemory(st);
ok(gm.song() === null && gm.pick().g === 9 && gm.pick().parts === 15, "nothing yet: HOUSE, every part, as the dialog starts");
gm.setSong({ g: 9, key: 2, seeds: [1, 2, 3, 4, 5, 6], prev: null, before: null });
ok(JSON.parse(mem.get(GENKEY)).seeds.length === 6 && gm.song().g === 9, "the song kept in this browser (both layouts read it)");
gm.forget(); ok(gm.song() === null && !mem.has(GENKEY), "another song opened: forgotten");
mem.set(GENKEY, "{bad"); ok(gm.song() === null, "an unreadable memory: none");

console.log(fails ? `modules: ${fails} FAILED` : "modules: all ok");
process.exit(fails ? 1 : 0);
