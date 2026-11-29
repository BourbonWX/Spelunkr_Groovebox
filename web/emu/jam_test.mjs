// SPDX-License-Identifier: GPL-3.0-only
// JAM (firmware/src/jam.c): what the player does kept with the song, in the web build.
//   node web/emu/jam_test.mjs [build/emu/felucca.wasm]
// Checks: notes played on a track while the music plays go into the take (not with REC armed: those are steps), KEEP
// puts them in the lane and every PLAY plays them back with no key held; the FX pad's moves come back (gliding), a
// fader's too, and what the lane changed on the mixer is put back at STOP; a second take layers (a fader pass keeps the
// notes); JAM REC keeps by itself at STOP; the take survives listening back; UNDO / redo, CLEAR, mute; the lane
// survives a power cycle and travels in a song (ids 8..), a song without one clears it; NEW clears it.
import fs from "fs";
import { WASI_STUB, storeSectors, restoreSectors, getSong, putSong } from "./worklet.js";

const bytes = fs.readFileSync(process.argv[2] || "build/emu/felucca.wasm");
let fails = 0;
const check = (what, ok, extra = "") => { console.log(`jam: ${what.padEnd(76)} ${ok ? "ok" : "FAIL"} ${extra}`); if (!ok) fails++; };
const B = { REC: 11, PLAY: 10 };
const dec = new TextDecoder();

async function device(saved, song) {
  const { instance } = await WebAssembly.instantiate(bytes, WASI_STUB);
  const ex = instance.exports, mem = ex.memory;
  ex._initialize();
  ex.web_nor_erase();
  if (saved) restoreSectors(new Uint8Array(mem.buffer, ex.web_nor(), ex.web_nor_size()), saved);
  if (song) putSong(ex, song);
  ex.web_boot();
  ex.web_plain(1);
  const d = { ex, mem, peak: 0 };
  d.render = (ms, each) => {
    d.peak = 0;
    for (let k = 0; k < ms * 44.1; k += 128) {
      ex.web_render(128);
      const l = new Float32Array(mem.buffer, ex.web_out_l(), 128);
      for (let i = 0; i < 128; i++) d.peak = Math.max(d.peak, Math.abs(l[i]));
      if (each) each(k / 44.1);
    }
    return d.peak;
  };
  d.tap = (b) => { ex.web_buttons(1 << b); d.render(80); ex.web_buttons(0); d.render(120); };
  d.guide = () => JSON.parse(dec.decode(new Uint8Array(mem.buffer, ex.web_guide(), ex.web_guide_len())));
  d.key = (k, ms = 250) => { ex.web_keys(1 << k); const p = d.render(ms); ex.web_keys(0); d.render(60); return p; };
  d.play = () => { if (!d.guide().play) d.tap(B.PLAY); };
  d.stop = () => { if (d.guide().play) d.tap(B.PLAY); d.render(200); };
  d.render(3000);
  return d;
}

// a quiet song: track 1 (SYNTH 1) with no steps, the others muted, so what sounds is what the lane plays
const a = await device(null);
const K = 1;
a.ex.web_track(K); a.render(100);
a.ex.web_tool(K, 3); a.render(100);
for (let k = 0; k < 5; k++) if (k !== K) a.ex.web_mute(k);
a.render(300);
a.play(); a.render(400);
check("playing, nothing on track 1: silence", a.render(600) < 0.002, a.peak.toFixed(4));
let g = a.guide();
check("the lane starts empty, nothing to keep", g.jam.n === 0 && g.jam.tk === 0, JSON.stringify(g.jam));
// a take: four notes while it plays
for (const k of [0, 4, 7, 12]) { a.key(k, 180); a.render(120); }
g = a.guide();
const TK = g.jam.tk;                                 // (a key is a chord on SYNTH 1: its notes each a move)
check("four keys played: the take holds their notes", TK >= 4 && TK % 4 === 0, JSON.stringify(g.jam));
a.stop();
check("STOP without JAM REC: still there to keep", a.guide().jam.tk === TK && a.guide().jam.n === 0);
// listening back (a PLAY with no moves) keeps the take
a.play(); a.render(1500); a.stop();
check("a PLAY with no moves: the take still there", a.guide().jam.tk === TK);
check("KEEP THAT keeps them", a.ex.web_jam_keep() === TK && a.guide().jam.n === TK && a.guide().jam.tk === 0, JSON.stringify(a.guide().jam));
// played back: sound with no key held
let heard = 0;
a.play();
a.render(3000, () => { if (a.peak > 0.01) heard = 1; });
check("PLAY: the lane's notes sound, no key held", heard === 1, a.peak.toFixed(4));
a.stop();
a.ex.web_jam_mute(1);
heard = 0; a.play(); a.render(3000, () => { if (a.peak > 0.01) heard = 1; }); a.stop();
check("the lane muted: silence", heard === 0);
a.ex.web_jam_mute(0);
check("its length in loops", a.guide().jam.loops >= 1, JSON.stringify(a.guide().jam));

// REC armed on the track: notes go into the steps, not the take
a.ex.web_track(K); a.render(100);
a.play(); a.render(200);
a.tap(B.REC); a.render(100);
for (const k of [2, 5]) { a.key(k, 150); a.render(100); }
g = a.guide();
check("REC armed: notes into the steps, not the take", g.jam.tk === 0, JSON.stringify(g.jam));
a.tap(B.REC); a.stop();
a.ex.web_tool(K, 3); a.render(100);                 // (those steps gone again)

// the FX pad and a fader: a second take layers over the notes
const lv0 = a.guide().tracks[K].lv;
a.play(); a.render(300);
const xs = [];
for (let i = 0; i <= 64; i++) { a.ex.web_xy(0, 2 * i, 100, 1, K); a.render(15); }
a.ex.web_xy(0, 64, 64, 0, K); a.render(100);
for (let v = lv0; v >= 40; v -= 8) { a.ex.web_level(K, v); a.render(40); }
a.render(300);
a.stop();
g = a.guide();
check("STOP: the fader the player moved stays where they left it", g.tracks[K].lv <= 47, `${g.tracks[K].lv}`);
a.ex.web_level(K, lv0); a.render(100);              // (back where it was, stopped: not a move)
check("moves while stopped are not kept", a.guide().jam.tk > 0 && a.ex.web_jam_keep() > 10);
g = a.guide();
const ks = new Set();
for (let i = 0; i < a.ex.web_jam_n(); i++) ks.add(a.ex.web_jam_ev(i) >> 4 & 15);
check("the lane holds notes, pad and fader moves (layered)", ks.has(0) && ks.has(3) && ks.has(6), [...ks].join(","));
let nxy = 0; for (let i = 0; i < a.ex.web_jam_n(); i++) if ((a.ex.web_jam_ev(i) >> 4 & 15) === 3) nxy++;
check("the pad's 65 moves kept thinner (half a step apart at most)", nxy > 6 && nxy < 30, `${nxy} kept`);
// played back: the pad moves by itself, gliding; the fader moves; both put back at STOP
let xsSeen = new Set(), lvMin = 999;
a.play();
a.render(4000, () => { const gg = a.guide(); if (gg.xy[2]) xsSeen.add(gg.xy[0]); lvMin = Math.min(lvMin, gg.tracks[K].lv); });
check("PLAY: the pad moves by itself, between the points kept too", xsSeen.size > nxy, `${xsSeen.size} places`);
check("PLAY: the fader comes down by itself", lvMin <= 47, `${lvMin}`);
a.stop();
g = a.guide();
check("STOP: the lane's fader move put back", g.tracks[K].lv === lv0, `${g.tracks[K].lv} vs ${lv0}`);
check("STOP: the lane's pad let go", g.xy[2] === 0);

// UNDO / redo of a KEEP, CLEAR
const nKept = a.ex.web_jam_n();
a.ex.web_undo();
check("UNDO: the lane as before the last KEEP (the notes only)", a.ex.web_undo_last() === 6 && a.guide().jam.n === TK, JSON.stringify(a.guide().jam));
a.ex.web_undo();
check("UNDO again: redo", a.ex.web_jam_n() === nKept);
a.ex.web_jam_clear();
check("CLEAR: empty", a.guide().jam.n === 0);
a.ex.web_undo();
check("UNDO: back", a.ex.web_jam_n() === nKept);

// JAM REC: kept by itself at STOP, and a take replaces only what it touched, where it touched it
a.ex.web_jam_rec(1);
a.play(); a.render(200);
for (const k of [9, 11]) { a.key(k, 150); a.render(100); }
a.stop();
g = a.guide();
check("JAM REC: kept at STOP (nothing left to keep)", g.jam.tk === 0 && g.jam.n > 4, JSON.stringify(g.jam));
{
  const on = []; for (let i = 0; i < a.ex.web_jam_n(); i++) { const e = a.ex.web_jam_ev(i); if ((e >> 4 & 15) === 0 && (e >> 16)) on.push([a.ex.web_jam_t(i), e >> 8 & 255]); }
  const nw = on.filter(([, n]) => n === 57 || n === 65), t0 = Math.min(...nw.map(([t]) => t)), t1 = Math.max(...nw.map(([t]) => t));
  const inside = on.filter(([t, n]) => t >= t0 && t <= t1 && n !== 57 && n !== 59 && n !== 60 && n !== 62 && n !== 64 && n !== 65);
  check("the new notes replaced the old ones only where they were played", nw.length === 2 && !inside.length && on.length > nw.length * 3,
        `${on.length} notes, ${inside.length} old inside the new take`);
}
a.ex.web_jam_rec(0);

// kept: a power cycle, a song
a.ex.web_save_now(); a.render(1200);
const n0 = a.ex.web_jam_n();
const saved = storeSectors(new Uint8Array(a.mem.buffer, a.ex.web_nor(), a.ex.web_nor_size()));
const b = await device(saved);
check("a power cycle: the lane back", b.ex.web_jam_n() === n0, `${b.ex.web_jam_n()} vs ${n0}`);
const song = getSong(a.ex);
check("a song carries it (ids 8..)", song.some(([id]) => id === 8), song.map(([id, x]) => `${id}:${x.length}`).join(" "));
const c = await device(null, song);
check("opened elsewhere: the same lane", c.ex.web_jam_n() === n0);
const d = await device(saved, song.filter(([id]) => id < 8));
check("a song without a jam: the visitor's lane cleared", d.ex.web_jam_n() === 0);
// a big lane: many objects, still one song
a.play(); a.render(100);
for (let i = 0; i < 1000; i++) { a.ex.web_xy(1, (i * 7) % 128, (i * 13) % 128, 1, K); a.ex.web_level(K, (i * 5) % 128); a.render(66); }
a.ex.web_xy(1, 64, 64, 0, K); a.stop(); a.ex.web_jam_keep();
const big = a.ex.web_jam_n(), song2 = getSong(a.ex), e = await device(null, song2);
check("a long pad take: several objects, all carried", a.ex.web_jam_objs() > 1 && e.ex.web_jam_n() === big, `${big} moves in ${a.ex.web_jam_objs()} objects`);

// LEAD's notes (not recorded into its lanes) and the FX keys go in too
const kinds = () => { const ks = new Set(); for (let i = 0; i < a.ex.web_jam_n(); i++) ks.add(a.ex.web_jam_ev(i) >> 4 & 15); return ks; };
a.ex.web_jam_clear();
a.ex.web_lead_focus(1); a.render(100);
a.play(); a.render(200); a.key(4, 200); a.key(7, 200); a.stop();
a.ex.web_jam_keep();
check("LEAD played (not recording): its notes in the lane", kinds().has(1) && a.guide().lead.n.every((n) => n === 0), [...kinds()].join(","));
a.ex.web_lead_focus(0); a.ex.web_track(K); a.render(100);
a.ex.web_fx_mode(1, 1); a.render(200);
a.play(); a.render(200); a.key(0, 300); a.stop();
a.ex.web_jam_keep();
check("FX keys held: in the lane", kinds().has(2), [...kinds()].join(","));
a.ex.web_fx_mode(0, 0); a.render(100);
// NEW clears it
a.ex.web_new_song(0); a.render(300);
check("NEW: the lane cleared", a.guide().jam.n === 0);

console.log(fails ? `jam: ${fails} FAILED` : "jam: all ok");
process.exit(fails ? 1 : 0);
