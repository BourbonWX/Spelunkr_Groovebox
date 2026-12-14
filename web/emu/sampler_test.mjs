// SPDX-License-Identifier: GPL-3.0-only
// spk_sampler.js, MY SAMPLES both layouts use (Dec 14):  node web/emu/sampler_test.mjs
// A slot made from a sound, its chops as played, stored and read back, a tape's source checked (the Studio's old copy
// didn't check a dug tape's), a pick from the tape list, MP3 frames found, the names a tape gets
import * as SL from "./spk_sampler.js";
import * as SPK from "./spk_samples.js";

let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };

// a slot from a sound: four hits in two seconds
const n = SPK.RATE * 2, pcm = new Float32Array(n);
for (let h = 0; h < 4; h++) for (let i = 0; i < 3000; i++) pcm[2000 + h * 10000 + i] = 0.3 * Math.sin(i * 0.2) * Math.exp(-i / 600);
const s = SL.take(pcm, "my loop C3.wav", 2);
ok(s.name === "MY LOOP", "its name, 8 letters at most, no space at the end: " + JSON.stringify(s.name));
ok(Math.abs(Math.max(...pcm.map(Math.abs)) - 0.9) < 1e-6, "as loud as the rest: its peak at 0.9");
ok(s.trim[0] <= 2000 && s.trim[1] >= 32000, "trimmed to the sound " + s.trim.join("-"));
ok(SL.chopsOf(s).length === 4, `chopped at the hits: ${SL.chopsOf(s).length}`);
ok(SL.take(new Float32Array(100), "", 5).name === "USER 6", "no name: USER and its slot");
// chops as played
const t = { trim: [100, 1000], chops: [[0, 500], [600, 2000], [980, 1010]] };
ok(JSON.stringify(SL.chopsOf(t)) === "[[100,500],[600,1000]]", "chops inside the trim, a too-short one left out");
ok(JSON.stringify(SL.chopsOf({ trim: [5, 50], chops: [] })) === "[[5,50]]", "no chops: the whole trimmed sample");
// stored and read back
const back = SL.unstored(JSON.parse(JSON.stringify({ ...SL.stored(s), pcm16: Array.from(SL.stored(s).pcm16) })));
ok(back.name === s.name && back.trim.join() === s.trim.join() && back.chops.length === s.chops.length, "stored and read back: name, trim, chops");
// sources checked
const good = { id: "attention_kmart_1989", f: "KMart 89/side A.mp3", at: 1000, n: 500000, t: "K-Mart '89", d: "1989-07-01", s: 1800, sec: 600 };
ok(SL.tapeSrcOk(good) && SL.tapeSrcOk(good).id === good.id, "a tape's source: kept");
for (const [bad, why] of [[{ ...good, id: "../etc" }, "an id with a slash"], [{ ...good, f: "../../x.mp3" }, "a path out"], [{ ...good, f: "a.wav" }, "not an MP3"], [{ ...good, n: 9 << 20 }, "too many bytes"]])
  ok(SL.tapeSrcOk(bad) === null, "refused: " + why);
const read = SL.unstored({ ...SL.stored(s), src: { ...good, id: "bad id!" } });
ok(read.src === null, "a stored slot with a bad source: the source dropped");
// a pick from the tape list
const ix = { tapes: [{ id: "tape_a", t: "Tape A 1988", d: "1988-03-02", files: [{ f: "a.mp3", s: 1200, b: 19200000 }] }, { id: "tape_b", t: "Tape 12", files: [{ f: "b.mp3", s: 30, b: 1 }] }] };
const pk = SL.tapePick(ix, () => 0.5);
ok(pk.src.id === "tape_a" && pk.name === "KM 88-03" && pk.src.at > 0 && pk.src.n <= 4 << 20, `a pick: ${pk.name}, ${pk.src.sec} s in, ${pk.src.n} bytes`);
let none = ""; try { SL.tapePick({ tapes: [{ id: "x", files: [{ f: "x.mp3", s: 10, b: 5 }] }] }); } catch (e) { none = e.message; }
ok(none === "no tapes in the list", "a list with no tape long enough: says so");
ok(SL.tapeName({ t: "Attention K-Mart Shoppers 12" }) === "TAPE 12" && SL.tapeName({ t: "summer mix" }) === "SUMMER M", "tape names without a date");
ok(SL.tapeAt(65) === "1:05" && SL.tapeAt(3725) === "1:02:05", "where in a tape");
// MP3 frames
const fr = (len) => { const u = new Uint8Array(len); u.set([0xff, 0xfb, 0x90, 0x00]); return u; };   // (MPEG 1 layer III, 128 kb/s, 44.1 kHz: 417 bytes)
const f0 = SL.mp3Frame(fr(417), 0);
ok(f0 && f0.len === 417 && f0.sr === 44100 && f0.spf === 1152, "an MP3 frame read: " + JSON.stringify(f0));
const junk = new Uint8Array(37).fill(7), u8 = new Uint8Array(37 + 417 * 3);
u8.set(junk); for (let i = 0; i < 3; i++) u8.set(fr(417), 37 + i * 417);
ok(SL.mp3Sync(u8).at === 37, "the first of three frames in a row found after junk");
ok(SL.mp3Sync(fr(417)) === null, "one frame alone: not taken for audio");

console.log(fails ? `sampler: ${fails} FAILED` : "sampler: all ok");
process.exit(fails ? 1 : 0);
