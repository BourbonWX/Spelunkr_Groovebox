// SPDX-License-Identifier: GPL-3.0-only
// spk_share.js, the save and share code both layouts use (Dec 14):  node web/emu/share_test.mjs
// The song codes (the Studio's old copy took letters a code never has), the long link, the browser's copy of the
// device's memory, the share package there and back through a stand-in share service, a shared sample's VOLUME (the
// Studio's old copy wrote it another way), and a project file there and back: signed, unsigned, changed
import * as SHARE from "./spk_share.js";
import * as SPK from "./spk_samples.js";

let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };

// codes
ok(SHARE.codeOf("https://spgb.app/#spgb_2pjp8ss") === "SPGB_2PJP8SS", "a code from a link, any case");
ok(SHARE.codeOf("SPGB_2PJP8S0") === "", "a code with a 0 (codes never have one) isn't a code");
ok(SHARE.codeOf("SPGB_1OI2345") === "", "nor with 1, O or I");
ok(SHARE.codeOf("nothing here") === "" && SHARE.codeOf(null) === "", "no code: empty");
ok(SHARE.songLinkOf("https://spgb.app/#song=AbC-_9") === "AbC-_9" && SHARE.songLinkOf("#SPGB_2PJP8SS") === null, "the long link's song");

// the device's memory in this browser
const mem = new Map(), storage = { getItem: (k) => mem.get(k) ?? null, setItem: (k, v) => mem.set(k, String(v)) };
const fs = SHARE.flashStore(storage, "flash"), sec = { 0: new Uint8Array([1, 2, 3, 250]), 4096: new Uint8Array(4096).fill(7) };
ok(JSON.stringify(fs.load()) === "{}", "nothing kept yet: {}");
ok(fs.save(sec), "kept");
const back = fs.load();
ok(Object.keys(back).join() === "0,4096" && back[0].join() === "1,2,3,250" && back[4096].every((x) => x === 7), "read back as it was kept");
mem.set("flash", "{not json"); ok(JSON.stringify(fs.load()) === "{}", "unreadable: {}");

// a sample: half a second of a tone, trimmed, chopped, VOLUME -6
const pcm = new Float32Array(SPK.RATE).map((_, i) => 0.5 * Math.sin(i * 2 * Math.PI * 220 / SPK.RATE));
const slot = { name: "TONE", root: 60, vol: -6, trim: [1000, 12000], chops: [[1000, 6000], [6000, 12000]], pcm };
const chopsOf = (s) => s.chops;
const pk = SHARE.shareSamples([null, slot, { ...slot, src: { k: "crate", id: "x" } }], 0b110, chopsOf);
ok(pk.length === 2 && pk[0].k === 1 && pk[1].k === 2, "the samples the song plays, by slot");
ok(pk[0].vol === -6 && pk[1].vol === -6, "VOLUME carried (both kinds)");
ok(pk[0].trim.join() === "0,11000" && pk[0].chops.map((c) => c.join("-")).join() === "0-5000,5000-11000", "cut to its trim, the chops moved with it");
ok(typeof pk[0].pcm16 === "string" && !pk[1].pcm16 && pk[1].src.k === "crate", "a sound as data; a crate's as where it came from");
const un = (o) => ({ ...SPK.fromStored(o), trim: o.trim.slice() });
const again = SHARE.sharedSlot(pk[0], un);
ok(again.pcm.length === 11000 && Math.abs(again.pcm[500] - pcm[1500]) < 1e-3, "a shared sample read back: the sound");
ok(SHARE.sharedSlot(pk[1], un) === null, "a crate's: nothing to read (dug up again instead)");

// the share service, stood in for
const kept = new Map();
const svc = async (url, opt = {}) => {
  if (opt.method === "POST") { kept.set("SPGB_2PJP8SS", new Uint8Array(await new Response(opt.body).arrayBuffer())); return new Response(JSON.stringify({ code: "SPGB_2PJP8SS", days: 30 }), { status: 200 }); }
  const code = url.split("/").pop();
  return kept.has(code) ? new Response(kept.get(code), { status: 200 }) : new Response(JSON.stringify({ expired: code === "SPGB_EXP2345" }), { status: 404 });
};
const up = await SHARE.shareUpload("https://share.test/", { song: "SONG", samples: pk, pads: { a: 1 }, polish: null, firmware: "9.9" }, svc);
ok(up.code === "SPGB_2PJP8SS" && up.days === 30 && up.bytes > 100, `shared: ${up.code}, ${up.bytes} bytes, ${up.days} days`);
const got = await SHARE.fetchCode("https://share.test", "SPGB_2PJP8SS", async (t) => "unpacked " + t, svc);
ok(got.song === "unpacked SONG" && got.samples.length === 2 && got.pads.a === 1 && got.polish === null, "opened by its code: the song, its samples, the pads");
for (const [code, want] of [["SPGB_NNNNNNN", /no song with the code/], ["SPGB_EXP2345", /has expired/]]) {
  let msg = ""; try { await SHARE.fetchCode("https://share.test", code, async (t) => t, svc); } catch (e) { msg = e.message; }
  ok(want.test(msg), `${code}: "${msg.slice(0, 60)}…"`);
}
let none = ""; try { await SHARE.fetchCode("", "SPGB_2PJP8SS", async (t) => t, svc); } catch (e) { none = e.message; }
ok(/aren't set up/.test(none), "no share service: says so");

// the project file
const stored = (s) => s && { ...SPK.toStored(s), trim: s.trim.slice() };
const proj = { [0x97000]: new Uint8Array(4096).fill(3), [0xFC000]: new Uint8Array(4096).fill(9) };   // (two sectors where the device keeps them)
const { text } = await SHARE.projectText({ flash: proj, smp: [slot, null, null, null, null, null, null, null], stored, pads: null, polish: { c: { on: 1 } }, firmware: "9.9" });
const file = { name: "song.spgb", size: text.length, text: async () => text };
let asked = "";
const rd = await SHARE.projectRead(file, (n) => { asked = n; return true; });
ok(rd && rd.v.state === "mine" && asked === "", "signed by this one, opened without asking");
const plain = JSON.parse(text); delete plain.sig;
const pfile = { name: "old.spgb", size: 9, text: async () => JSON.stringify(plain) };
const rd2 = await SHARE.projectRead(pfile, (n) => { asked = n; return true; });
ok(asked === "old.spgb" && rd2 && rd2.v.state === "none", "an unsigned one: it asks first");
const forged = JSON.parse(text); forged.polish = { c: { on: 0 } };
let changed = ""; try { await SHARE.projectRead({ name: "f", size: 9, text: async () => JSON.stringify(forged) }, () => true); } catch (e) { changed = e.message; }
ok(/changed after it was saved/.test(changed), "one changed after it was signed: refused");
ok(Object.keys(rd.sectors).join() === `${0x97000},${0xFC000}` && rd.sectors[0xFC000][100] === 9 && rd.j.polish.c.on === 1, "the project's memory and POLISH back");
const slots = SHARE.projectSlots(rd.samples, un);
ok(slots.length === 8 && slots[0] && slots[0].vol === -6 && slots[0].pcm.length === pcm.length && slots.slice(1).every((x) => x === null), "its samples back in their slots, the rest empty");
ok((await SHARE.projectRead(pfile, () => false)) === null, "an unsigned one declined: nothing opened");
let bad = ""; try { await SHARE.projectRead({ name: "x", size: 3, text: async () => "{{{" }, () => true); } catch (e) { bad = e.message; }
ok(bad === "not a groovebox project file", "not a project: says so");
ok(SHARE.signedBy({ state: "mine" }).includes("Signed by you") && SHARE.signedBy({ state: "theirs", fp: "AB12-CD34" }).includes("AB12-CD34") && SHARE.signedBy({ state: "none" }) === "", "who signed it, in words");

console.log(fails ? `share: ${fails} FAILED` : "share: all ok");
process.exit(fails ? 1 : 0);
