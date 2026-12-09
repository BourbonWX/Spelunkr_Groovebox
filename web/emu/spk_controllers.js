// SPDX-License-Identifier: GPL-3.0-only
// CONTROLLERS (Ed, Dec 9: "I now own an Akai Mini Plus II, can you create a midi map preset for that, and then ... midi
// maps profiles for the most popular or common mini keyboards so people could select their controller from a drop down"):
// what a mini keyboard's knobs, pads, faders and buttons do here, whatever it is. Every profile does the same jobs:
//   KNOBS 1-8   the picked channel's sound, as the standard CC map's (midi_control.c MIDI_CC_MAP): CUTOFF RESONANCE
//               ATTACK DECAY RELEASE REVERB DELAY LEVEL (a ninth on: PAN CHORUS GLIDE ..)
//   PADS        DRUMS, whatever the keys play: bank A KICK SNARE HAT OPEN HAT CLAP TOM CRASH RIDE (the kits' GM notes),
//               bank B more of the kit (felucca_web.c web_trk_note: recorded under REC as any MIDI note)
//   FADERS      the levels of DRUMS PERC SYNTH 1 SYNTH 2 (web_trk_cc)
//   PLAY STOP REC  when the profile knows them (or TEACH them)
// The keys, the wheels, the pedal and anything else go on to the device as they came (its keyboard on the picked channel).
// A profile is the controller's factory settings, as its maker documents them where they do; "verified" says which.
// TEACH puts any control on what the controller really sends (move it: done), kept in this browser with the choice.
// Pure data and functions: the pages (studio.html, index.html) do the sending and the dialog.

export const KNOB_JOBS = [
  { cc: 74, name: "CUTOFF" }, { cc: 71, name: "RESONANCE" }, { cc: 73, name: "ATTACK" }, { cc: 75, name: "DECAY" },
  { cc: 72, name: "RELEASE" }, { cc: 91, name: "REVERB" }, { cc: 94, name: "DELAY" }, { cc: 7, name: "LEVEL" },
  { cc: 10, name: "PAN" }, { cc: 93, name: "CHORUS" }, { cc: 5, name: "GLIDE" },
];
export const PAD_JOBS = [
  { note: 36, name: "KICK" }, { note: 38, name: "SNARE" }, { note: 42, name: "HAT" }, { note: 46, name: "OPEN HAT" },
  { note: 39, name: "CLAP" }, { note: 45, name: "TOM" }, { note: 49, name: "CRASH" }, { note: 51, name: "RIDE" },
  { note: 35, name: "KICK 2" }, { note: 40, name: "SNARE 2" }, { note: 44, name: "PEDAL HAT" }, { note: 37, name: "RIM" },
  { note: 50, name: "HIGH TOM" }, { note: 56, name: "COWBELL" }, { note: 54, name: "TAMBOURINE" }, { note: 57, name: "CRASH 2" },
];
export const FADER_JOBS = [{ k: 0, name: "DRUMS LEVEL" }, { k: 4, name: "PERC LEVEL" }, { k: 1, name: "SYNTH 1 LEVEL" }, { k: 2, name: "SYNTH 2 LEVEL" }];
export const BUTTON_JOBS = ["PLAY", "STOP", "REC"];

const range = (a, n) => Array.from({ length: n }, (_, i) => a + i);
const AKAI = { knobs: range(70, 8), knobCh: -1, pads: range(36, 16), padCh: 9, faders: [] };
// ch: 0-based MIDI channel (9 = channel 10); -1: any. rel: the knobs send turns (endless encoders in relative mode)
export const PROFILES = [
  { id: "auto", name: "Find it by itself" },
  { id: "mpkminiplus2", name: "Akai MPK mini Plus II", match: /mpk\s*mini\s*plus\s*(ii|2|gen\s*2)/i, ...AKAI,
    note: "Akai's factory layout for the MPK mini family (knobs CC 70-77, pads notes 36-51 on channel 10). Akai doesn't print the Plus II's: if a knob or pad does nothing, TEACH it" },
  { id: "mpkminiplus", name: "Akai MPK mini Plus", match: /mpk\s*mini\s*plus/i, ...AKAI },
  { id: "mpkmini4", name: "Akai MPK mini IV", match: /mpk\s*mini\s*(iv|4)/i, ...AKAI },
  { id: "mpkmini3", name: "Akai MPK mini mk3 / Play mk3", match: /mpk\s*mini\s*(mk\s*3|iii|3|play)/i, ...AKAI },
  { id: "mpkmini2", name: "Akai MPK mini mk2", match: /mpk\s*mini\s*(mk\s*2|ii|2)\b/i, ...AKAI, pads: range(36, 8).concat(range(44, 8)) },
  { id: "minilab3", name: "Arturia MiniLab 3 / MiniLab 37", match: /minilab\s*(3|37)/i,
    knobs: [74, 71, 76, 77, 93, 18, 19, 16], knobCh: -1, pads: range(36, 16), padCh: 9, faders: [82, 83, 85, 17],
    note: "Encoders 1-5 from Arturia's published chart (74 71 76 77 93); encoders 6-8 (18 19 16) and the faders (82 83 85 17) as usually reported: TEACH any that does nothing" },
  { id: "minilab2", name: "Arturia MiniLab mkII", match: /minilab\s*(mk\s*ii|mkii|mk2)/i,
    knobs: [74, 71, 76, 77, 93, 73, 75, 114, 18, 19, 16], knobCh: -1, pads: range(36, 16), padCh: 9, faders: [] },
  { id: "lkmini4", name: "Novation Launchkey Mini MK4", match: /launchkey\s*mini.*mk\s*4/i,
    knobs: range(21, 8), knobCh: -1, pads: range(36, 16), padCh: 9, faders: [],
    note: "Pads in DRUM mode (notes 36-51 on channel 10, Novation's documented default); the knobs assumed CC 21-28: TEACH them if not" },
  { id: "lkmini3", name: "Novation Launchkey Mini MK3", match: /launchkey\s*mini/i,
    knobs: range(21, 8), knobCh: -1, pads: range(36, 16), padCh: 9, faders: [],
    note: "Pads in DRUM mode (notes 36-51 on channel 10); the knobs as a CUSTOM mode's CC 21-28" },
  { id: "m32", name: "Native Instruments Komplete Kontrol M32", match: /komplete\s*kontrol\s*m32|kontrol\s*m32/i,
    knobs: range(14, 8), knobCh: -1, pads: [], padCh: -1, faders: [], note: "Its MIDI mode: knobs CC 14-21" },
  { id: "keysonly", name: "Keys only (Korg nanoKEY, microKEY, Keystation ...)", match: /nanokey|microkey|keystation|keystep|oxygen/i,
    knobs: [], knobCh: -1, pads: [], padCh: -1, faders: [] },
  { id: "custom", name: "Something else: TEACH each control", knobs: [], knobCh: -1, pads: [], padCh: -1, faders: [] },
];
export const profileById = (id) => PROFILES.find((p) => p.id === id) || null;
// the profile a port's name says (null: none known)
export function profileFor(portName) {
  for (const p of PROFILES) if (p.match && p.match.test(portName || "")) return p;
  return null;
}

// the setup kept in this browser: { id, taught: { "k3": {s, ch, n}, "p0": .., "f1": .., "b:PLAY": .. }, rel: {} }
export const CTL_KEY = "spelunkr-groovebox-controller";
export function loadSetup(storage) {
  try { const v = JSON.parse(storage.getItem(CTL_KEY) || "null"); if (v && typeof v.id === "string") return { taught: {}, ...v }; } catch {}
  return { id: "auto", taught: {} };
}
export function saveSetup(storage, setup) { try { storage.setItem(CTL_KEY, JSON.stringify(setup)); } catch {} }

// every control of a profile with the message it listens for: [{ key, kind, i, label, job, src: {s, ch, n} | null }]
export function controlsOf(p, setup) {
  const out = [], t = (setup && setup.taught) || {};
  const pick = (key, dflt) => t[key] || dflt;
  const nk = Math.max(8, (p.knobs || []).length);
  for (let i = 0; i < Math.min(nk, KNOB_JOBS.length); i++) {
    const cc = (p.knobs || [])[i];
    out.push({ key: "k" + i, kind: "knob", i, label: "KNOB " + (i + 1), job: KNOB_JOBS[i].name, src: pick("k" + i, cc !== undefined ? { s: 0xB0, ch: p.knobCh ?? -1, n: cc } : null) });
  }
  const np = Math.max(8, (p.pads || []).length);
  for (let i = 0; i < Math.min(np, PAD_JOBS.length); i++) {
    const n = (p.pads || [])[i];
    out.push({ key: "p" + i, kind: "pad", i, label: (i < 8 ? "PAD " + (i + 1) : "PAD " + (i - 7) + " (B)"), job: PAD_JOBS[i].name, src: pick("p" + i, n !== undefined ? { s: 0x90, ch: p.padCh ?? -1, n } : null) });
  }
  const nf = Math.max((p.faders || []).length, Object.keys(t).some((k) => k[0] === "f") ? 4 : 0);
  for (let i = 0; i < Math.min(nf, FADER_JOBS.length); i++) {
    const cc = (p.faders || [])[i];
    out.push({ key: "f" + i, kind: "fader", i, label: "FADER " + (i + 1), job: FADER_JOBS[i].name, src: pick("f" + i, cc !== undefined ? { s: 0xB0, ch: p.knobCh ?? -1, n: cc } : null) });
  }
  for (const b of BUTTON_JOBS) out.push({ key: "b:" + b, kind: "button", i: b, label: b, job: b === "REC" ? "RECORD" : b, src: pick("b:" + b, (p.buttons || {})[b] || null) });
  return out;
}

const chOk = (want, ch) => want === -1 || want === undefined || want === ch;
// the message a control sends that a MIDI message is (null: not one of them)
export function controlOf(controls, d) {
  const st = d[0] & 0xF0, ch = d[0] & 15;
  const s = st === 0xB0 ? 0xB0 : st === 0x90 || st === 0x80 ? 0x90 : 0;
  if (!s) return null;
  for (const c of controls) if (c.src && c.src.s === s && c.src.n === d[1] && chOk(c.src.ch, ch)) return c;
  // (a pad taught or known as a note can also come as a CC with the pad CC mode on; a knob never as a note)
  return null;
}
// what a message does: { do: "cc", cc, v } (the picked channel's sound), { do: "pad", note, vel }, { do: "level", k, v },
// { do: "button", which, down }, or { do: "pass" } (on to the device as it came: the keys, wheels, pedal)
export function translate(controls, d, relState) {
  const c = controlOf(controls, d);
  if (!c) return { do: "pass" };
  const st = d[0] & 0xF0, v = d[2] | 0, on = st === 0x90 && v > 0;
  if (c.kind === "knob" || c.kind === "fader") {
    if (st !== 0xB0) return { do: "pass" };
    let val = v;
    if (c.src.rel) {                                      // (an endless encoder sending turns: 1..63 up, 65..127 down)
      const key = c.key, was = relState && relState[key] !== undefined ? relState[key] : 64, d1 = v < 64 ? v : v - 128;
      val = Math.max(0, Math.min(127, was + d1));
      if (relState) relState[key] = val;
    }
    return c.kind === "knob" ? { do: "cc", cc: KNOB_JOBS[c.i].cc, v: val, c } : { do: "level", k: FADER_JOBS[c.i].k, v: val, c };
  }
  if (c.kind === "pad") {
    if (st === 0xB0) return v > 0 ? { do: "pad", note: PAD_JOBS[c.i].note, vel: v, c } : { do: "pad", note: PAD_JOBS[c.i].note, vel: 0, c };
    return { do: "pad", note: PAD_JOBS[c.i].note, vel: on ? v : 0, c };
  }
  if (c.kind === "button") return { do: "button", which: c.i, down: st === 0xB0 ? v >= 64 : on, c };
  return { do: "pass" };
}
// a message taught to control key: what it sends (a knob: any CC; a pad: a note or a CC; a button: either)
export function teachOf(d) {
  const st = d[0] & 0xF0, ch = d[0] & 15;
  if (st === 0xB0) return { s: 0xB0, ch, n: d[1] };
  if (st === 0x90 && d[2] > 0) return { s: 0x90, ch, n: d[1] };
  return null;
}
export const srcText = (src) => !src ? "—" : `${src.s === 0xB0 ? "CC" : "NOTE"} ${src.n}` + (src.ch >= 0 ? ` · CH ${src.ch + 1}` : "");
export const msgText = (d) => {
  const st = d[0] & 0xF0, ch = (d[0] & 15) + 1;
  if (st === 0xB0) return `CC ${d[1]} = ${d[2]} · CH ${ch}`;
  if (st === 0x90 && d[2]) return `NOTE ${d[1]} (vel ${d[2]}) · CH ${ch}`;
  if (st === 0x80 || st === 0x90) return `NOTE OFF ${d[1]} · CH ${ch}`;
  if (st === 0xE0) return `PITCH BEND · CH ${ch}`;
  if (st === 0xD0 || st === 0xA0) return `PRESSURE · CH ${ch}`;
  return "MIDI " + [...d].map((x) => x.toString(16).padStart(2, "0")).join(" ");
};

// ------------------------------------------------------------------ the pages' part: a CONTROLLER dropdown and its MAP
// dialog (what each control does, what it listens for, TEACH, the last message heard). mountControllerUI({ doc, after,
// storage, toast, act }) puts both after the element `after`; act(r) does translate()'s result on the page. It returns
// { handle(data): true when the message was the controller's (done here: not for the device), ports(names) }
const CSS = `
.ctlsel { font: 13px var(--mono, monospace); max-width: 12em; }
dialog.ctldlg { max-width: min(720px, 94vw); width: 720px; padding: 18px 20px; color: inherit; background: var(--panel, #1b1922); border: 1px solid var(--line, #444); border-radius: 10px; }
dialog.ctldlg::backdrop { background: #0008; }
.ctldlg h2 { font: 22px var(--head, sans-serif); margin: 0 0 8px; color: var(--yellow, #fd5); }
.ctldlg .ctlrow { display: flex; gap: 10px; align-items: center; flex-wrap: wrap; margin: 6px 0; }
.ctldlg .ctlheard { font: 14px var(--mono, monospace); color: var(--yellow, #fd5); min-height: 1.3em; }
.ctldlg .ctlnote { font-size: 13px; color: var(--dim, #aaa); margin: 6px 0; }
.ctldlg table { width: 100%; border-collapse: collapse; font: 13px var(--mono, monospace); }
.ctldlg th { text-align: left; color: var(--dim, #aaa); font-weight: normal; padding: 3px 6px; }
.ctldlg td { padding: 3px 6px; border-top: 1px solid #ffffff14; }
.ctldlg tr.hit td { background: #ffd54f33; }
.ctldlg tr.teach td { background: #4fc3f733; }
.ctldlg td.ctlsrc.none { color: var(--dim, #888); }
.ctldlg .ctlscroll { max-height: 52vh; overflow: auto; margin: 8px 0; }
.ctldlg button { font: 12px var(--mono, monospace); }
.ctldlg td button { padding: 2px 10px; min-height: 0; }
`;
export function mountControllerUI({ doc, after, storage, toast, act }) {
  if (!doc.getElementById("ctlcss")) { const st = doc.createElement("style"); st.id = "ctlcss"; st.textContent = CSS; doc.head.append(st); }
  let setup = loadSetup(storage), portNames = [], prof = null, controls = [], teachKey = null, hitT = 0;
  const rel = {};
  const el = (t, cls, txt) => { const e = doc.createElement(t); if (cls) e.className = cls; if (txt !== undefined) e.textContent = txt; return e; };
  const sel = el("select", "ctlsel");
  sel.setAttribute("aria-label", "Your MIDI controller");
  sel.title = "Your MIDI controller: what its knobs, pads and faders do here (MAP shows each and lets you TEACH them)";
  for (const p of PROFILES) sel.append(new Option(p.id === "auto" ? "CONTROLLER: FIND IT" : p.name, p.id));
  const mapb = el("button", "btn", "MAP");
  mapb.type = "button";
  mapb.title = "What your controller's knobs, pads, faders and buttons do here; TEACH any that does nothing";
  after.after(sel, mapb);
  const dlg = el("dialog", "ctldlg");
  dlg.innerHTML = `<h2>YOUR CONTROLLER</h2>
    <div class="ctlrow"><select class="ctlsel ctldsel" aria-label="Controller"></select><span class="ctlports ctlnote"></span></div>
    <p class="ctlnote">Knobs play the picked channel's sound; pads play DRUMS (whatever the keys play); faders the levels.
    A control that does nothing: TEACH, then move it. Kept in this browser.</p>
    <p class="ctlnote ctlpnote"></p>
    <div class="ctlrow"><b>HEARD</b> <span class="ctlheard">move something on your controller</span></div>
    <div class="ctlscroll"><table><thead><tr><th>CONTROL</th><th>DOES</th><th>LISTENS FOR</th><th></th></tr></thead><tbody></tbody></table></div>
    <div class="ctlrow"><button type="button" class="btn ctlreset">FORGET WHAT I TAUGHT</button><span style="flex:1"></span><button type="button" class="btn ctldone">DONE</button></div>`;
  doc.body.append(dlg);
  const dsel = dlg.querySelector(".ctldsel");
  for (const p of PROFILES) dsel.append(new Option(p.name, p.id));
  const resolve = () => {
    let p = setup.id === "auto" ? null : profileById(setup.id);
    if (!p) for (const n of portNames) if ((p = profileFor(n))) break;
    prof = p || profileById("keysonly");
    controls = controlsOf(prof, setup);
  };
  const label = () => {
    sel.value = setup.id;
    const o = sel.querySelector('option[value="auto"]');
    o.textContent = setup.id === "auto" ? (portNames.length ? "CONTROLLER: " + (profileFor(portNames.join(" ")) ? prof.name.toUpperCase() : "KEYS ONLY") : "CONTROLLER: FIND IT") : "CONTROLLER: FIND IT";
  };
  function draw() {
    dsel.value = setup.id === "auto" ? (prof ? prof.id : "keysonly") : setup.id;
    dlg.querySelector(".ctlports").textContent = portNames.length ? "Plugged in: " + portNames.join(", ") : "Nothing plugged in yet";
    dlg.querySelector(".ctlpnote").textContent = (prof && prof.note) || (prof && prof.verified ? "Its maker's published layout." : "");
    const tb = dlg.querySelector("tbody");
    tb.innerHTML = "";
    for (const c of controls) {
      const tr = el("tr"); tr.dataset.key = c.key;
      if (teachKey === c.key) tr.className = "teach";
      const src = el("td", "ctlsrc" + (c.src ? "" : " none"), teachKey === c.key ? "move it now…" : srcText(c.src));
      const tbtn = el("button", "btn", teachKey === c.key ? "CANCEL" : "TEACH"); tbtn.type = "button";
      tbtn.onclick = () => { teachKey = teachKey === c.key ? null : c.key; draw(); };
      const td = el("td"); td.append(tbtn);
      tr.append(el("td", "", c.label), el("td", "", c.job), src, td);
      tb.append(tr);
    }
  }
  function choose(id) {
    if (id !== setup.id) setup = { id, taught: id === setup.id ? setup.taught : {} };
    saveSetup(storage, setup); resolve(); label(); draw();
    if (toast) toast("CONTROLLER: " + (setup.id === "auto" ? "FOUND BY ITSELF (" + prof.name.toUpperCase() + ")" : prof.name.toUpperCase()), 2500);
  }
  sel.onchange = () => { choose(sel.value); if (setup.id === "custom") open(); };
  dsel.onchange = () => choose(dsel.value);
  function open() { resolve(); draw(); if (!dlg.open) dlg.showModal(); }
  mapb.onclick = open;
  dlg.querySelector(".ctldone").onclick = () => { teachKey = null; dlg.close(); };
  dlg.addEventListener("close", () => { teachKey = null; });
  dlg.querySelector(".ctlreset").onclick = () => { setup.taught = {}; saveSetup(storage, setup); resolve(); draw(); };
  resolve(); label();
  return {
    ports(names) { portNames = names.slice(); resolve(); label(); if (dlg.open) draw(); },
    get profile() { return prof; },
    get controls() { return controls; },
    handle(d) {
      if (dlg.open) {
        const h = dlg.querySelector(".ctlheard"); if ((d[0] & 0xF0) !== 0x80 && !((d[0] & 0xF0) === 0x90 && !d[2])) h.textContent = msgText(d);
        if (teachKey) {
          const src = teachOf(d);
          if (!src) return true;
          if (teachKey[0] === "p" && src.s === 0xB0 && d[2] === 0) return true;   // (a pad in CC mode letting go)
          setup.taught = { ...setup.taught, [teachKey]: src };
          // (that message off every other control: one control, one message)
          for (const c of controls) if (c.key !== teachKey && c.src && c.src.s === src.s && c.src.n === src.n && chOk(c.src.ch, src.ch)) setup.taught[c.key] = null;
          saveSetup(storage, setup); resolve();
          const c = controls.find((x) => x.key === teachKey);
          teachKey = null; draw();
          const row = dlg.querySelector(`tr[data-key="${c.key}"]`); if (row) { row.classList.add("hit"); setTimeout(() => row.classList.remove("hit"), 600); }
          return true;
        }
      }
      const r = translate(controls, d, rel);
      if (r.do === "pass") return false;
      if (dlg.open) { const row = dlg.querySelector(`tr[data-key="${r.c.key}"]`); if (row) { row.classList.add("hit"); clearTimeout(hitT); hitT = setTimeout(() => row.classList.remove("hit"), 250); } }
      act(r);
      return true;
    },
  };
}

// (Dec 9, Ed's Linux laptop: "4 KEYBOARDS" for one MPK mini Plus II) what's plugged in, by device: a controller's ports
// (MIDI, DAW, Plugin, DIN ..) are one, Linux's "Midi Through" none. { names: the devices, text: what the button says }
export function midiDevices(portNames) {
  const devs = [];
  for (const n of portNames) {
    if (/^midi\s*through/i.test(n || "")) continue;
    let base = (n || "a keyboard").replace(/\s+\d+:\d+\s*$/, "");   // (ALSA's "client:port name 24:0")
    if (base.includes(":")) base = base.split(":")[0];
    base = base.replace(/\s+(midi|daw|plugin|din|mcu(\/hui)?|alv|ext|ctrl|control)(\s+(port|in|out|thru))?(\s+\d+)?\s*$/i, "").trim() || n;
    const key = (x) => x.toLowerCase().replace(/[^a-z0-9]/g, "");   // (one device's ports, named a little differently)
    if (!devs.some((d) => key(d).includes(key(base)) || key(base).includes(key(d)))) devs.push(base);
  }
  return { names: devs, text: devs.length === 0 ? "NO KEYBOARD" : devs.length === 1 ? devs[0].toUpperCase() : `${devs.length} KEYBOARDS` };
}
// what to say when the browser has MIDI but no keyboard (Linux: Chromium only sees ALSA's sequencer)
export const NO_KEYBOARD_TIP = "No keyboard found (Linux's \"Midi Through\" isn't one). Plug it in: it's found by itself. Still nothing? "
  + "Restart the browser with it plugged in. On Linux: check it's listed by `aconnect -i` (if not: sudo modprobe snd-seq-midi); "
  + "a Flatpak browser needs: flatpak override --user --device=all --filesystem=/run/udev:ro <its id>.";
