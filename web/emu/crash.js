// SPDX-License-Identifier: GPL-3.0-only
// When the sound engine stops (Ed, Dec 3 2026: the page froze after a long session of samples, POLISH, ANALOG VAPOR
// and a JAM, then froze at every start until he wiped the browser's data). Both pages (index.html, studio.html):
//   - crashLog(what): the last 80 things the page asked the engine to do, with their times (in the report)
//   - crashShow(info, state): the dialog: what happened, COPY / DOWNLOAD THE REPORT, RESTART THE SOUND, RESET THE APP
//   - bootMark / bootOk / bootFailed: a start that never got going is noticed at the next visit (SAFE START)
//   - resetApp(): this app's storage in this browser wiped (the songs, samples, settings), then a reload
// Nothing is sent anywhere: the report is for the player to copy and pass on.
export const APP_KEYS = "spelunkr-groovebox";            // (every localStorage key of the app starts with it)
const BOOT_KEY = "spelunkr-groovebox-booting";
const DBS = ["spelunkr-groovebox", "spelunkr-groovebox-keys"];

const log = [];
const t0 = performance.now();
export function crashLog(m) {
  if (!m || !m.type || m.type === "visible") return;
  const s = (performance.now() - t0) / 1000;
  let d = "";
  for (const k of ["k", "v", "id", "on", "value", "mask", "p", "role", "n", "kind", "mode", "j", "x", "y"])
    if (k in m && typeof m[k] !== "object") d += ` ${k}=${m[k]}`;
  log.push(`${s.toFixed(2).padStart(9)}s ${m.type}${d}`);
  if (log.length > 80) log.shift();
}

// a start that didn't get going: marked at SWITCH ON, cleared once the sound has run a while
export function bootMark() { try { localStorage.setItem(BOOT_KEY, String(Date.now())); } catch {} }
export function bootOk() { try { localStorage.removeItem(BOOT_KEY); localStorage.removeItem(BOOT_KEY + "-step"); } catch {} }
// the start's steps (Ed, Dec 10: Firefox on Linux froze the Studio at SWITCH ON, Classic fine): each kept as it's
// reached, so the next visit's SAFE START says where the last start stopped (and console.info shows it as it goes)
export function bootStep(name) {
  try { localStorage.setItem(BOOT_KEY + "-step", JSON.stringify({ name, at: Math.round(performance.now()), ua: navigator.userAgent })); } catch {}
  try { console.info("[startup] " + name + " at " + Math.round(performance.now()) + " ms"); } catch {}
}
export function bootStepLast() { try { return JSON.parse(localStorage.getItem(BOOT_KEY + "-step") || "null"); } catch { return null; } }
const uaShort = (ua) => (/(Firefox|Chrome|Chromium|Edg|Safari)\/[\d.]+/.exec(ua || "") || [""])[0] + (/Linux/.test(ua || "") ? " on Linux" : /Windows/.test(ua || "") ? " on Windows" : /Mac OS/.test(ua || "") ? " on a Mac" : "");
export function bootFailed() {
  try { const t = +localStorage.getItem(BOOT_KEY); return t > 0 && Date.now() - t < 7 * 864e5; } catch { return false; }
}

function storageBytes() {
  let n = 0, big = [];
  try {
    for (let i = 0; i < localStorage.length; i++) {
      const k = localStorage.key(i);
      if (!k.startsWith(APP_KEYS)) continue;
      const b = (localStorage.getItem(k) || "").length * 2;
      n += b;
      if (b > 20000) big.push(`${k.slice(APP_KEYS.length + 1) || "(main)"} ${(b / 1024).toFixed(0)} KB`);
    }
  } catch {}
  return `${(n / 1024).toFixed(0)} KB${big.length ? " (" + big.join(", ") + ")" : ""}`;
}

export function crashReport(info, state) {
  const L = [];
  const nav = globalThis.navigator || {};
  L.push(`SPELUNKR GROOVEBOX CRASH REPORT`);
  L.push(`when:      ${new Date().toISOString()}`);
  L.push(`page:      ${location.pathname}${location.search}`);
  L.push(`what:      ${info.what || "the sound engine stopped"}`);
  if (info.where) L.push(`where:     ${info.where}`);
  if (info.message) L.push(`error:     ${info.message}`);
  if (info.stack) L.push(`stack:\n  ${String(info.stack).split("\n").slice(0, 12).join("\n  ")}`);
  if (info.frames != null) L.push(`ran for:   ${(info.frames / 44100).toFixed(1)} s of audio`);
  L.push(`browser:   ${nav.userAgent || "?"}`);
  try {
    const m = performance.memory;
    if (m) L.push(`memory:    ${(m.usedJSHeapSize / 1048576).toFixed(0)} MB used of ${(m.jsHeapSizeLimit / 1048576).toFixed(0)} MB`);
  } catch {}
  if (nav.deviceMemory) L.push(`device:    ${nav.deviceMemory} GB, ${nav.hardwareConcurrency || "?"} cores`);
  L.push(`storage:   ${storageBytes()}`);
  try {
    const s = typeof state === "function" ? state() : state;
    if (s) for (const [k, v] of Object.entries(s)) L.push(`${(k + ":").padEnd(11)}${typeof v === "string" ? v : JSON.stringify(v)}`);
  } catch (e) { L.push(`state:     (couldn't read: ${e && e.message})`); }
  L.push(`last moves (oldest first):`);
  for (const x of log) L.push("  " + x);
  if (info.moves && info.moves.length) {
    L.push(`the engine's last messages:`);
    for (const x of info.moves) L.push("  " + x);
  }
  return L.join("\n");
}

export async function resetApp() {
  try {
    const ks = [];
    for (let i = 0; i < localStorage.length; i++) { const k = localStorage.key(i); if (k && k.startsWith(APP_KEYS)) ks.push(k); }
    for (const k of ks) localStorage.removeItem(k);
  } catch {}
  try { sessionStorage.clear(); } catch {}
  await Promise.all(DBS.map((n) => new Promise((res) => {
    try { const r = indexedDB.deleteDatabase(n); r.onsuccess = r.onerror = r.onblocked = () => res(); } catch { res(); }
  })));
  try { if (globalThis.caches) for (const k of await caches.keys()) await caches.delete(k); } catch {}
  try { if (navigator.serviceWorker) for (const r of await navigator.serviceWorker.getRegistrations()) await r.unregister(); } catch {}
}

let dlg = null, shown = false;
function el(tag, props, ...kids) { const e = document.createElement(tag); Object.assign(e, props || {}); e.append(...kids); return e; }
// the dialog. opts: {state () -> {..}, restart () (RESTART THE SOUND), save () (a project file of what's stored), home}
export function crashShow(info, opts = {}) {
  if (shown) return;
  shown = true;
  const text = crashReport(info, opts.state);
  console.error(text);
  if (!dlg) {
    dlg = el("dialog", { id: "crashdlg", className: "crashdlg" });
    document.body.append(dlg);
  }
  dlg.replaceChildren();
  const msg = el("p", { textContent: info.what === "the sound stopped answering"
    ? "The sound engine stopped answering. Your saved song, samples and settings are still in this browser."
    : "Something in the sound engine broke and it stopped. Your saved song, samples and settings are still in this browser." });
  const pre = el("textarea", { readOnly: true, value: text, rows: 8, className: "crashtext" });
  const say = el("p", { className: "crashsay" });
  const b = (t, cls, fn, tip) => { const x = el("button", { type: "button", className: "btn " + (cls || ""), textContent: t, title: tip || "" }); x.addEventListener("click", fn); return x; };
  const copy = b("COPY THE REPORT", "", async () => {
    try { await navigator.clipboard.writeText(text); say.textContent = "Copied. Paste it to the Spelunkr team with what you were doing."; }
    catch { pre.select(); say.textContent = "Select all of it above and copy it (the browser wouldn't let the page)."; }
  }, "The report: what broke, your browser, and the last things you did. Nothing is sent: you pass it on.");
  const dl = b("DOWNLOAD IT", "", () => {
    const a = el("a", { href: URL.createObjectURL(new Blob([text], { type: "text/plain" })), download: `spelunkr-crash-${new Date().toISOString().slice(0, 16).replace(/[:T]/g, "")}.txt` });
    document.body.append(a); a.click(); a.remove();
  }, "The same report as a text file.");
  const row = el("div", { className: "buttons crashbtns" }, copy, dl);
  if (opts.save) row.append(b("SAVE MY PROJECT", "", () => opts.save(), "A project file of what this browser has saved, before you try anything else."));
  if (opts.restart) row.append(b("RESTART THE SOUND", "orange", () => { shown = false; dlg.close(); opts.restart(); }, "Start the sound engine again with your saved song. If it breaks again at once, try SAFE START or RESET THE APP."));
  const reset = b("RESET THE APP…", "", () => resetAsk(say), "Wipe this app's storage in this browser (songs, samples, settings) and start fresh, the same as clearing the site's data.");
  row.append(reset);
  dlg.append(el("h2", { textContent: "THE SOUND STOPPED" }), msg, pre, say, row);
  try { dlg.showModal(); } catch { dlg.setAttribute("open", ""); }
  pre.scrollTop = 0;
}
async function resetAsk(say) {
  if (!confirm("RESET THE APP: this browser's copy of your song, your samples, JAM, POLISH and every setting are wiped. "
    + "Songs you saved as files or shared as codes are safe.\n\nReset now?")) return;
  if (say) say.textContent = "Resetting…";
  await resetApp();
  location.reload();
}
export function resetAppAsk() { return resetAsk(null); }

// SAFE START, offered at the start screen when the last start never got going: start without this browser's song,
// samples and effects (they stay stored: nothing is written while it runs), or reset
export function safeStartOffer(box, { start, onSafe, normal }) {
  if (!bootFailed() || !box) return false;
  const p = el("div", { className: "safestart" });
  box.classList.add("offering");                         // (the page's own SWITCH ON hidden meanwhile: TRY AGAIN NORMALLY is it)
  const done = () => { p.remove(); box.classList.remove("offering"); };
  const b = (t, cls, fn) => { const x = el("button", { type: "button", className: "btn " + (cls || ""), textContent: t }); x.addEventListener("click", fn); return x; };
  p.append(
    el("p", { textContent: "The last time, the groovebox didn't finish starting. Something stored in this browser may be tripping it up." }),
    ...(() => { const st = bootStepLast(); return st ? [el("p", { className: "bootstep", textContent: `It got as far as: ${st.name} (${(st.at / 1000).toFixed(1)} s in${uaShort(st.ua) ? ", " + uaShort(st.ua) : ""}).` })] : []; })(),
    b("SAFE START", "orange", () => { done(); onSafe(); start(); }),
    b("RESET THE APP…", "", () => resetAsk(null)),
    b("TRY AGAIN NORMALLY", "", () => { bootOk(); done(); if (normal) normal(); }));
  box.prepend(p);
  return true;
}
