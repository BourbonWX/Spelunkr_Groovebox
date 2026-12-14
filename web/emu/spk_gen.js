// SPDX-License-Identifier: GPL-3.0-only
// ACCOMPANIMENT (GENERATE), both layouts' (Ed, Dec 13: "one main underlying Groovebox and then classic and studio
// reference the same underlying code"): the genres, the keys, the dialog (the same ids on both pages: gendlg, gengenre,
// genkey, genparts, geninst, genfresh, genfreshrow, genwhat, gengo), the dice, the song's memory in this browser (GENKEY:
// so a re-roll keeps the groove and key) and what UNDO does to it. Each page passes in how it looks up the sounds' names,
// what else it does when a song is made, and its own words for the result. Before Dec 14 index.html and studio.html each
// had a copy; the Studio's said less in the dialog and called PERCUSSION "PERC"
export const GEN_GROUPS = [                           // [group, [[boot_song.c ST_*, name]]]
  ["LO-FI AND CHILL", [[4, "VAPORWAVE"], [1, "CHILLWAVE"], [3, "LO-FI"], [15, "TRIP-HOP"], [16, "BOOM BAP"]]],
  ["RETRO", [[5, "CITY POP"], [6, "FUTURE FUNK"], [13, "SYNTHWAVE"], [14, "EUROBEAT"], [0, "CHIPTUNE"]]],
  ["CLUB", [[9, "HOUSE"], [17, "TECHNO"], [10, "TRANCE"], [11, "UK GARAGE"], [2, "ELECTRO"]]],
  ["BREAKS", [[12, "BREAKBEAT"], [7, "JUNGLE"], [8, "DRUM & BASS"], [18, "FOOTWORK"]]],
  ["CLASSICS", [[19, "MARCH"], [20, "POLKA"], [21, "WALTZ"], [22, "SWING"], [23, "SLOW ROCK"], [24, "ROCK & ROLL"], [25, "COUNTRY"],
                [26, "SAMBA"], [27, "BOSSA NOVA"], [28, "TANGO"], [29, "CHA-CHA"], [30, "RUMBA"]]],   // (Nov 29: the home keyboard's rhythms)
];
export const GEN_NAME = Object.fromEntries(GEN_GROUPS.flatMap(([, gs]) => gs));
export const GEN_ANY = 255, KEY_ANY = 63;              // (web_gen: genre 255 any; key root 15 | kind 3 << 4 any)
export const GEN_PARTS = [[1, "drums"], [2, "percussion"], [4, "chords"], [8, "bass"]];
export const GEN_INST = [[0, "DRUMS", true], [4, "PERCUSSION", true], [1, "CHORDS · KEYS", false], [2, "BASS", false], [3, "YOUR TUNE · MELODY", false]];
export const GEN_ENG = [14, 4, 18, 17, 20, 35, 24, 30, 31, 32, 33, 34], GEN_KIT = new Set([10, 14]);   // (engines.c ENGINE_ORDER as shown; the kits)
export const GENKEY = "spelunkr-groovebox-gen", GENPICK = "spelunkr-groovebox-genpick";
const NOTES = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"];
export const keyName = (key) => key === KEY_ANY ? "any key" : `${NOTES[key & 15]} ${(key >> 4) & 1 ? "minor" : "major"}`;
export const listAnd = (a) => a.length < 2 ? a.join("") : a.slice(0, -1).join(", ") + " and " + a[a.length - 1];
export const dice = () => Array.from(crypto.getRandomValues(new Uint32Array(6)), (x) => x | 1);

/** the song GENERATE made last ({g, key, seeds, prev, before}), kept in storage; forget(): another song is open */
export function genMemory(storage = localStorage) {
  const get = (k, d) => { try { return JSON.parse(storage.getItem(k) || "null") || d; } catch { return d; } };
  const put = (k, v) => { try { if (v) storage.setItem(k, JSON.stringify(v)); else storage.removeItem(k); } catch {} };
  return {
    song: () => get(GENKEY, null), setSong: (v) => put(GENKEY, v), forget: () => put(GENKEY, null),
    pick: () => { const v = get(GENPICK, null); return v && typeof v.g === "number" ? v : { g: 9, key: KEY_ANY, parts: 15 }; },
    setPick: (v) => put(GENPICK, v),
  };
}
/** the reply's info word in words: {name, from (VAPORWAVE's source genre), root, kind, bpm} */
export function genInfo(m) {
  const gi = m.info & 255, src = (m.info >> 8) & 255, root = (m.info >> 16) & 255, mode = (m.info >>> 24) & 255;
  return { name: GEN_NAME[gi] || "A song", from: gi === 4 && GEN_NAME[src] ? GEN_NAME[src] : "", key: `${NOTES[root % 12]} ${mode === 0 || mode === 1 ? "minor" : "major"}`, bpm: m.bpm };   // (boot_song.c RM_MIN RM_DOR: minor)
}

/** the dialog, wired: {open(genre?), reply(m), undone(m), forget()}. o: {doc, storage, on() (the engine running),
 *  names(e) (a sound engine's sound names; "~" first: off the lists), engName(e), send(msg), made({keep, parts}) (the
 *  page's own steps once a song is asked for), said(text, info, q) (the page's words when it's made)} */
export function makeGen(o) {
  const doc = o.doc || document, $ = (id) => doc.getElementById(id), mem = genMemory(o.storage || localStorage);
  let pending = null, filled = false;
  function fill() {
    if (filled || $("gengenre").childElementCount) { filled = true; return; }
    filled = true;
    const gs = $("gengenre"), ks = $("genkey");
    gs.append(new Option("ANY (the dice pick)", GEN_ANY));
    for (const [grp, list] of GEN_GROUPS) { const og = doc.createElement("optgroup"); og.label = grp; for (const [g, n] of list) og.append(new Option(n, g)); gs.append(og); }
    ks.append(new Option("ANY (the dice pick)", KEY_ANY));
    for (let r = 0; r < 12; r++) for (const m of [0, 1]) ks.append(new Option(keyName(r | m << 4), r | m << 4));
    [gs, ks, $("genfresh")].forEach((x) => x.addEventListener("change", what));
    $("genparts").querySelectorAll(".btn").forEach((b) => b.addEventListener("click", () => { b.setAttribute("aria-pressed", String(b.getAttribute("aria-pressed") !== "true")); what(); }));
  }
  // each part's sound, or the genre's pick (Ed, Nov 30: "pre-define instrumentation of their choice before it renders
  // the song"): sent with "gen" (felucca_web.c web_gen_force) and kept with the dialog's other picks
  async function inst(pick) {
    const box = $("geninst"); box.replaceChildren();
    for (const [k, lab, kit] of GEN_INST) {
      const sl = doc.createElement("select"); sl.id = "geninst" + k; sl.setAttribute("aria-label", lab + "'s sound");
      sl.append(new Option("the genre's pick", "0"));
      for (const e of GEN_ENG) {
        if (kit !== GEN_KIT.has(e)) continue;
        const nm = await o.names(e); if (!nm || !nm.length) continue;
        const og = doc.createElement("optgroup"); og.label = kit ? "KIT" : await o.engName(e);
        nm.forEach((n, i) => { if (n[0] !== "~") og.append(new Option(n, String((e << 8 | i) + 1))); });
        sl.append(og);
      }
      sl.value = String((pick.snd && pick.snd[k]) || 0); if (sl.value === "") sl.value = "0";
      sl.addEventListener("change", what);
      const l = doc.createElement("label"); l.htmlFor = sl.id; l.textContent = lab;
      box.append(l, sl);
    }
  }
  function read() {
    let parts = 0;
    for (const b of $("genparts").querySelectorAll(".btn")) if (b.getAttribute("aria-pressed") === "true") parts |= +b.dataset.part;
    return { g: +$("gengenre").value, key: +$("genkey").value, parts, snd: Object.fromEntries(GEN_INST.map(([k]) => [k, +(($("geninst" + k) || {}).value || 0)])) };
  }
  const canKeep = (p) => { const s = mem.song(); return !!(s && s.g === p.g && s.key === p.key); };
  function what() {                                    // (what GENERATE will do, as the picks stand)
    const p = read(), ck = canKeep(p), keep = ck && !$("genfresh").checked;
    const on = GEN_PARTS.filter(([b]) => p.parts & b).map(([, n]) => n), off = GEN_PARTS.filter(([b]) => !(p.parts & b)).map(([, n]) => n);
    $("genfreshrow").hidden = !ck;
    $("gengo").disabled = !p.parts;
    let t;
    if (!p.parts) t = "Tick at least one part.";
    else if (keep) {
      t = `New ${listAnd(on)} for the song you have, in the same groove and key`
        + (off.length ? `; its ${listAnd(off)} ${off.length === 1 && off[0] !== "drums" ? "stays as it is" : "stay as they are"}, your changes too.` : "; its tempo and arrangement stay.")
        + ((p.parts & 4) && !(p.parts & 8) ? " Tip: tick BASS too, so the bass follows the new chords." : "");
    } else {
      const kn = keyName(p.key);
      t = `${p.g === GEN_ANY ? "A new song in a genre the dice pick" : `A new ${GEN_NAME[p.g]} song`}, ${kn === "any key" ? "in a key the dice pick" : "in " + kn}, with ${listAnd(on)}`
        + (off.length ? `; its ${listAnd(off)} left empty for you.` : ".")
        + " It replaces the song you have now (UNDO brings it back).";
    }
    const picked = GEN_INST.filter(([k]) => p.snd[k]).map(([, lab]) => lab.split(" · ")[0].toLowerCase());
    if (p.parts) t += picked.length ? ` Your sounds for the ${listAnd(picked)}; the genre picks the rest.` : keep ? "" : " The genre picks the sounds.";
    $("genwhat").textContent = t;
  }
  async function open(g) {
    if (!o.on()) return false;
    fill();
    const pick = mem.pick();
    await inst(pick);
    $("gengenre").value = g ?? pick.g; $("genkey").value = pick.key;
    if ($("gengenre").value === "") $("gengenre").value = GEN_ANY;
    if ($("genkey").value === "") $("genkey").value = KEY_ANY;
    for (const b of $("genparts").querySelectorAll(".btn")) b.setAttribute("aria-pressed", String(!!(pick.parts & +b.dataset.part)));
    $("genfresh").checked = false;
    what();
    const d = $("gendlg");
    d.returnValue = "";
    d.onclose = () => {
      if (d.returnValue !== "go") return;
      const p = read();
      if (!p.parts) return;
      const prev = mem.song(), keep = canKeep(p) && !$("genfresh").checked;
      mem.setPick(p);
      const fresh = dice(), seeds = keep ? prev.seeds.slice() : fresh;
      if (keep) GEN_PARTS.forEach(([b], i) => { if (p.parts & b) seeds[1 + i] = fresh[1 + i]; });
      pending = { g: p.g, key: p.key, seeds, keep, parts: p.parts, before: prev };
      o.send({ type: "gen", g: p.g, key: p.key, parts: p.parts, fresh: !keep, seeds, force: [0, 1, 2, 3, 4].map((k) => p.snd[k] || 0) });
      o.made({ keep, parts: p.parts });
    };
    d.showModal();
    return true;
  }
  function reply(m) {                                  // (the worklet: the song made; its genre, key and tempo for the line)
    const q = pending; pending = null;
    if (!q) return;
    mem.setSong({ g: q.g, key: q.key, seeds: q.seeds, prev: q.keep ? q.before && q.before.seeds : null, before: q.keep ? null : q.before || null });
    o.said(genInfo(m), { keep: q.keep, parts: listAnd(GEN_PARTS.filter(([b]) => q.parts & b).map(([, n]) => n)) });
  }
  function undone(m) {                                 // (UNDO: GENERATE's re-roll swapped back, or a fresh one undone)
    const s = mem.song(); if (!s) return;
    if (m.kind === 1 && s.prev) mem.setSong({ ...s, seeds: s.prev, prev: s.seeds });
    else if (m.kind === 2 && s.before !== undefined) mem.setSong(s.before);
  }
  return { open, reply, undone, forget: mem.forget, what, read };
}
