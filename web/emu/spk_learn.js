// SPDX-License-Identifier: GPL-3.0-only
// MIDI LEARN, one engine for both layouts (Ed, Dec 13 2026: "one main underlying Groovebox and then classic and studio
// reference the same underlying code"; LEARN was Classic's alone). Ed, Nov 25: "click on something then move the knob
// you want to control that thing". LEARN on: click a control on the page, then move a knob or fader, or press a pad or
// key, on the controller: linked. Right-click a learned one (while learning) to forget it. The links are kept in this
// browser (not the song), so a controller stays set up from song to song; each layout keeps its own list (its controls).
//
// What's here: the learning, the stored links, telling an endless knob (it sends steps: 1 / 127, 63 / 65, again and
// again) from an ordinary one, and passing each linked message on. What a page brings (its adapter): which element is
// a control and its key (keyOf), where that control is now (host), its name, and how to move it (apply). apply(key, v,
// down, step, ctx): v 0..127 (a knob's place, or 127 / 0 for a pad pressed / let go), down (pressed, or a knob past
// half), step (an endless knob's turn, v unused), ctx.last(v) (the value it had before, v kept for next time),
// ctx.rising(down) (true once as it's pressed). pairNext(key): a control learned as two knobs (Classic's FX pads: left-
// right, then up-down) names the second. group(key): the key a badge shows on (both halves of such a pair on one).
const small = (v) => v <= 15 || v >= 113 || Math.abs(v - 64) <= 7;
export const learnSrc = (m) => `${m.s === 0xB0 ? "CC" : "NOTE"} ${m.n}` + (m.ch ? ` · CH ${m.ch + 1}` : "");

export function makeLearn({ storage, key = "spelunkr-groovebox-midimap", adapter, stat = () => {}, onToggle = () => {} }) {
  let map = [];
  try { map = JSON.parse(storage.getItem(key) || "[]").filter((m) => m && typeof m.t === "string"); } catch { map = []; }
  const save = () => { try { storage.setItem(key, JSON.stringify(map)); } catch {} };
  const last = new Map(), downs = new Map();
  const group = (k) => (adapter.group ? adapter.group(k) : k);
  const L = { on: false, pick: null, forgot: ["", 0] };
  L.links = () => map.slice();
  L.badges = () => {
    const doc = adapter.doc;
    doc.querySelectorAll(".mlb").forEach((b) => b.remove());
    const by = new Map();
    for (const m of map) { const g = group(m.t); by.set(g, (by.has(g) ? by.get(g) + " " : "") + learnSrc(m).replace(" · ", " ")); }
    for (const [g, t] of by) { const h = (adapter.badgeHost || adapter.host)(g); if (h) { const b = doc.createElement("span"); b.className = "mlb"; b.textContent = t; h.append(b); } }
  };
  const unpick = () => adapter.doc.querySelectorAll(".mlpick").forEach((e) => e.classList.remove("mlpick"));
  L.set = (on) => {
    L.on = on; L.pick = null; unpick();
    onToggle(on);
    if (on) { stat(map.length ? "Click a control, then move a knob or press a pad. Right-click a learned one to forget it." : "Click a control, then move a knob or press a pad."); L.badges(); }
  };
  L.choose = (k) => {
    unpick();
    L.pick = adapter.pairNext && adapter.pairFirst ? adapter.pairFirst(k) : k;
    const h = adapter.host(k); if (h) h.classList.add("mlpick");
    stat(`${adapter.name(L.pick)}: now move a knob or press a pad on your controller.`);
  };
  L.clear = () => { map = []; save(); L.badges(); stat("Every link cleared. Click a control, then move a knob."); };
  L.forget = (k) => {
    const was = map.length;
    map = map.filter((m) => group(m.t) !== k && m.t !== k);
    if (was > map.length) { save(); L.badges(); stat(`${adapter.name(k)}: forgotten.`); L.forgot = [k, performance.now()]; }
    else if (!(L.forgot[0] === k && performance.now() - L.forgot[1] < 500)) stat(`${adapter.name(k)} has no link.`);   // (a
    // right-click can bring two contextmenu events: the second leaves the first's word)
  };
  // the page's clicks while learning pick a control (they don't press it); right-click forgets; Escape stops
  L.install = (win, { ignore = "" } = {}) => {
    for (const t of ["pointerdown", "click"]) win.addEventListener(t, (e) => {
      if (!L.on || (ignore && e.target.closest(ignore))) return;
      const k = adapter.keyOf(e.target);
      if (!k) return;
      e.preventDefault(); e.stopImmediatePropagation();
      if (t === "pointerdown" && e.button === 0) L.choose(k);
    }, true);
    win.addEventListener("contextmenu", (e) => {
      if (!L.on) return;
      const k = adapter.keyOf(e.target);
      if (!k) return;
      e.preventDefault(); e.stopImmediatePropagation();
      L.forget(k);
    }, true);
    win.addEventListener("keydown", (e) => { if (L.on && e.key === "Escape") L.set(false); }, true);
  };
  // a MIDI message: learned (while one is picked), a learned control's (done here, not passed on), or neither (false)
  L.midi = (d) => {
    const st = d[0] & 0xF0, ch = d[0] & 15, on = st === 0x90 && d[2] > 0, off = st === 0x80 || (st === 0x90 && !d[2]);
    const s = st === 0xB0 ? 0xB0 : on || off ? 0x90 : 0;
    if (!s) return false;
    if (L.on && L.pick && (st === 0xB0 || on)) {
      const t = L.pick;
      map = map.filter((m) => !(m.s === s && m.ch === ch && m.n === d[1]) && m.t !== t);
      map.push(s === 0xB0 && small(d[2]) ? { s, ch, n: d[1], t, lastv: d[2], probe: 1 } : { s, ch, n: d[1], t });   // (probe: maybe an endless knob)
      save(); L.badges();
      last.delete(t);
      const nx = adapter.pairNext && adapter.pairNext(t);
      if (nx) { L.pick = nx; stat(`${adapter.name(t)} ← ${learnSrc({ s, ch, n: d[1] })}. Now the knob for ${adapter.name(nx)}.`); return true; }
      L.pick = null; unpick();
      stat(`${adapter.name(t)} ← ${learnSrc({ s, ch, n: d[1] })}. Click the next one, or DONE.`);
      return true;
    }
    if (L.on && L.pick) return true;                       // (a note-off while learning: swallowed)
    const m = map.find((m) => m.s === s && m.ch === ch && m.n === d[1]);
    if (!m) return false;
    const v = st === 0xB0 ? d[2] : on ? 127 : 0, down = st === 0xB0 ? d[2] >= 64 : on;
    // an endless knob (Nov 25) sends steps, not a place: the same small value again and again (1 / 127, or 65 / 63 around
    // 64). An ordinary knob never sends the same value twice in a row, so a repeat of such a value marks it, kept with the link
    if (st === 0xB0 && !m.rel && small(v) && (v === m.lastv || (m.lastv !== undefined && small(m.lastv) && Math.abs(v - m.lastv) > 40))) {
      m.rel = Math.abs(v - 64) <= 7 ? "off" : "2c";        // (a repeat, or a jump across the ends: only an endless knob does that)
      delete m.probe; save();
    }
    if (st === 0xB0 && m.probe && !m.rel) {                // (learned on a small value: wait a few messages before moving anything)
      m.lastv = v;
      if (++m.probe <= 3) return true;
      delete m.probe; save();
    }
    m.lastv = v;
    const ctx = {
      last: (x) => { const w = last.get(m.t); last.set(m.t, x); return w; },
      rising: (dn) => { const p = downs.get(m.t); downs.set(m.t, dn); return dn && !p; },
    };
    if (st === 0xB0 && m.rel) {
      const dv = m.rel === "off" ? v - 64 : v < 64 ? v : v - 128;
      if (dv) adapter.apply(m.t, 0, dv > 0, dv, ctx);
      return true;
    }
    adapter.apply(m.t, v, down, undefined, ctx);
    return true;
  };
  return L;
}

// The Studio's adapter (Dec 13): its controls keyed by what they're called (their aria-label, else their words), so a
// link survives the page drawing them again (the rack, the mixer, the sampler are redrawn as you work). Knobs
// (knobEl: role=slider, its mlGet / mlSet / mlRange), faders and sliders (input[type=range]), menus (select), buttons
// and the sampler's chop pads (.cpad: held while the pad is held). A control that isn't on the page just now (another
// tab's) is left alone.
export function studioAdapter(doc) {
  const esc = (s) => s.replace(/["\\]/g, "\\$&");
  const labelOf = (e) => (e.getAttribute("aria-label") || e.textContent || "").trim().replace(/\s+/g, " ");
  const ctl = (e) => e.closest(".knob[role=slider], input[type=range], select, .cpad, button");
  const skip = (e) => e.closest(".ddm, dialog, #mlbar, #midilearn, .dd, .tab");   // (the view tabs still switch views while
                                                          // learning: the SAMPLER's pads are learned from its own tab)
  // a control's name: its label without a badge's words; a button in a channel's row (the mixer's M, S) with the row's
  // name before it, as several rows have one of the same
  const fullLabel = (e) => {
    let l = labelOf(e).replace(/\s*(CC|NOTE) \d+( CH \d+)?\s*$/g, "");
    if (e.tagName === "BUTTON") {
      const row = e.closest(".mrow, .ch"), nm = row && row.querySelector(".mname, .cname");
      const rn = nm && nm !== e ? (nm.childNodes[0] ? nm.childNodes[0].textContent : nm.textContent).trim() : "";
      if (rn && !l.includes(rn)) l = rn + " " + l;
    }
    return l;
  };
  const keyOf = (t) => {
    const e = ctl(t);
    if (!e || skip(e)) return null;
    if (e.classList.contains("cpad")) return "cpad:" + e.dataset.p;
    const l = fullLabel(e);
    return l ? (e.tagName === "BUTTON" ? "btn:" : "ctl:") + l : null;
  };
  const host = (k) => {
    if (k.startsWith("cpad:")) return doc.querySelector(`#cpgrid .cpad[data-p="${esc(k.slice(5))}"]`);
    const l = k.slice(4), all = [...doc.querySelectorAll(k.startsWith("btn:") ? "button" : ".knob[role=slider], input[type=range], select")];
    return all.find((e) => !skip(e) && fullLabel(e) === l) || null;
  };
  const badgeHost = (k) => { const h = host(k); return h && (h.tagName === "svg" || h.tagName === "SELECT" || h.tagName === "INPUT") ? h.parentElement : h; };   // (a knob's svg, a menu: their box)
  const name = (k) => (k.startsWith("cpad:") ? `SAMPLE PAD ${+k.slice(5) + 1}` : k.slice(4)).toUpperCase().slice(0, 28);
  const apply = (k, v, down, step, ctx) => {
    const h = host(k);
    if (!h) return;
    if (h.classList.contains("cpad")) {                    // (held while the controller's pad is held)
      const r = ctx.rising(down);
      if (r) h.dispatchEvent(new PointerEvent("pointerdown", { bubbles: true, button: 0 }));
      else if (!down) h.dispatchEvent(new PointerEvent("pointerup", { bubbles: true }));
      return;
    }
    if (h.tagName === "BUTTON") { if (ctx.rising(down)) h.click(); return; }
    if (h.tagName === "SELECT") {
      const n = h.options.length; if (!n) return;
      let i = step !== undefined ? h.selectedIndex + Math.sign(step) : Math.min(n - 1, Math.floor(v / 128 * n));
      i = Math.max(0, Math.min(n - 1, i));
      if (i !== h.selectedIndex) { h.selectedIndex = i; h.dispatchEvent(new Event("change", { bubbles: true })); }
      return;
    }
    let lo, hi, cur;
    if (h.tagName === "INPUT") { lo = +h.min || 0; hi = h.max === "" ? 100 : +h.max; cur = +h.value; }
    else { [lo, hi] = h.mlRange || [0, 127]; cur = h.mlGet ? h.mlGet() : lo; }
    let x = step !== undefined ? cur + step * Math.max(1, Math.round((hi - lo) / 64)) : lo + v / 127 * (hi - lo);
    x = Math.round(Math.max(lo, Math.min(hi, x)));
    ctx.last(v);
    if (h.tagName === "INPUT") { h.value = x; h.dispatchEvent(new Event("input", { bubbles: true })); }
    else if (h.mlSet) h.mlSet(x);
  };
  return { doc, keyOf, host, badgeHost, name, apply };
}
