// SPDX-License-Identifier: GPL-3.0-only
// Every drop-down and pop-up on both pages, as a visitor uses them (Ed, Dec 1 2026: "I wasn't able to use the drops
// down or the confirmation on the new accompaniment pop up menu"): with real mouse clicks, in every skin, on the
// desktop and a phone, in Chromium and Firefox (headless Firefox has no audio device: an offline context stands in).
//  - each menu opens from its button, and each of its items is what a click there lands on
//  - each <select> on each panel takes a click (it gets the focus) and a new value
//  - ACCOMPANIMENT: its selects and part buttons, then MAKE IT really makes a song; NEW SONG, the Studio's pop-ups
//   node web/emu/menu_checks.mjs [BASE]     ENGINES=chromium,firefox (default both)  FULL=1: every skin on the phone too
const BASE = process.argv[2] || "http://127.0.0.1:8097/";
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const SKINS = ["", "primetime", "amp", "aero", "mt", "qy"];
const ENGINES = (process.env.ENGINES || "chromium,firefox").split(",");
const bad = [];
let checked = 0;
const fail = (w) => { bad.push(w); console.log("FAIL " + w); };

const fakeAudio = () => {                                  // (Firefox headless: no audio device)
  const Off = window.OfflineAudioContext;
  window.AudioContext = class extends Off {
    constructor(o) { super(2, 44100 * 1200, (o && o.sampleRate) || 44100); this._st = "suspended"; }
    get state() { return this._st; }
    get baseLatency() { return 0.01; } get outputLatency() { return 0.02; }
    resume() { if (this._st !== "running") { this._st = "running"; this.startRendering().catch(() => {}); } return Promise.resolve(); }
    suspend() { return Promise.resolve(); } close() { return Promise.resolve(); }
    createMediaStreamDestination() { return { stream: new MediaStream() }; }
  };
};
// a click there lands on the element (or inside it)?
const hitOf = (p, el) => p.evaluate((e) => {
  const r = e.getBoundingClientRect();
  if (!r.width || !r.height) return "hidden";
  if (r.bottom < 0 || r.top > innerHeight || r.right < 0 || r.left > innerWidth) return "off screen";
  const x = Math.min(Math.max(r.left + r.width / 2, 1), innerWidth - 2), y = Math.min(Math.max(r.top + r.height / 2, 1), innerHeight - 2);
  const at = document.elementFromPoint(x, y);
  return at && (at === e || e.contains(at) || (at.tagName === "LABEL" && at.control === e)) ? "ok"
    : "covered by " + (at ? at.tagName.toLowerCase() + (at.id ? "#" + at.id : "") + (typeof at.className === "string" && at.className ? "." + at.className.trim().split(/\s+/).join(".") : "") : "nothing");
}, el);
const desc = (p, el) => p.evaluate((e) => e.id ? "#" + e.id : (e.getAttribute("aria-label") || e.textContent || e.tagName).trim().replace(/\s+/g, " ").slice(0, 32), el);
async function clickReal(p, el) { await el.scrollIntoViewIfNeeded().catch(() => {}); const r = await el.boundingBox(); if (!r) return false; await p.mouse.click(r.x + r.width / 2, r.y + r.height / 2); await sleep(220); return true; }
async function selectsIn(p, tag, root) {               // every visible select under root: a click focuses it, a value sticks
  const n = (await p.$$(`${root} select`)).length;
  for (let i = 0; i < n; i++) {                          // (by index: a change may rebuild the others)
    const s = (await p.$$(`${root} select`))[i];
    if (!s || !(await s.isVisible()) || (await s.evaluate((e) => e.disabled))) continue;
    checked++;
    await s.scrollIntoViewIfNeeded().catch(() => {});
    const name = await desc(p, s), h = await hitOf(p, s);
    if (h !== "ok") { fail(`${tag}: select ${name} ${h}`); continue; }
    const r = await s.boundingBox();
    await p.mouse.click(r.x + r.width / 2, r.y + r.height / 2); await sleep(150);
    const focused = await p.evaluate((e) => document.activeElement === e, s);
    const dlg = await s.evaluate((e) => !!e.closest("dialog"));
    if (dlg) { const h = await p.$("dialog[open] h2"); if (h) { const hr = await h.boundingBox(); await p.mouse.click(hr.x + 4, hr.y + hr.height / 2); } }
    else await p.keyboard.press("Escape");
    await sleep(120);
    if (!focused) fail(`${tag}: select ${name}: a click didn't reach it (no focus)`);
    const no = await s.evaluate((e) => e.options.length);
    if (no > 1) {
      const id = await s.evaluate((e) => e.id), was = await s.evaluate((e) => e.selectedIndex), to = was === 0 ? 1 : 0;
      await s.selectOption({ index: to }); await sleep(150);
      const now = id ? await p.evaluate((id) => document.getElementById(id).selectedIndex, id) : await s.evaluate((e) => e.isConnected ? e.selectedIndex : -2);
      if (now !== to && now !== -2) fail(`${tag}: select ${name}: its value didn't change`);
      const again = id ? await p.$("#" + id) : s;
      if (again && (await again.evaluate((e) => e.isConnected))) await again.selectOption({ index: was }).catch(() => {});
      await sleep(150);
    }
  }
}
async function menus(p, tag, sel) {                     // each menu opens by a click, its items take clicks
  const btns = await p.$$(sel);
  for (const b of btns) {
    if (!(await b.isVisible())) continue;
    const name = (await b.textContent()).trim().replace(/\s+/g, " ").slice(0, 16);
    if (!(await clickReal(p, b))) continue;
    const m = await b.evaluateHandle((x) => x.parentElement.querySelector(".ddm"));
    const shown = await m.evaluate((x) => !!x && !x.hidden && x.getClientRects().length > 0);
    checked++;
    if (!shown) { fail(`${tag}: menu ${name} didn't open on a click`); continue; }
    for (const it of await m.$$("button, a, select")) {
      if (!(await it.isVisible())) continue;
      checked++;
      const h = await hitOf(p, it);
      if (h !== "ok") fail(`${tag}: menu ${name} › ${await desc(p, it)} ${h}`);
    }
    await selectsIn(p, `${tag} menu ${name}`, ".ddm:not([hidden])");
    await p.keyboard.press("Escape"); await sleep(150);
    if (await m.evaluate((x) => !x.hidden)) await clickReal(p, b);   // (closed by its own button)
  }
}
async function dialogControls(p, tag, id) {
  for (const el of await p.$$(`#${id} button, #${id} input, #${id} select`)) {
    if (!(await el.isVisible())) continue;
    checked++;
    await el.scrollIntoViewIfNeeded().catch(() => {});   // (a tall pop-up scrolls on a phone)
    const h = await hitOf(p, el);
    if (h !== "ok") fail(`${tag}: ${id} › ${await desc(p, el)} ${h}`);
  }
}
async function accompaniment(p, tag, open) {            // its selects, part buttons, then MAKE IT makes a song
  await open(); await sleep(700);
  if (!(await p.evaluate(() => document.getElementById("gendlg").open))) { fail(`${tag}: ACCOMPANIMENT didn't open`); return; }
  await dialogControls(p, tag, "gendlg");
  await selectsIn(p, `${tag} ACCOMPANIMENT`, "#gendlg");
  const g = await p.$("#gengenre");                       // a real pick: a genre by keyboard after a click
  const r = await g.boundingBox(); await p.mouse.click(r.x + r.width / 2, r.y + r.height / 2); await sleep(120);
  { const h = await p.$("#gendlg h2"), hr = await h.boundingBox(); await p.mouse.click(hr.x + 4, hr.y + hr.height / 2); await sleep(100); }
  await g.selectOption({ index: 4 }); await (await p.$("#genkey")).selectOption({ index: 3 });
  if (!(await p.evaluate(() => document.getElementById("gendlg").open))) { fail(`${tag}: ACCOMPANIMENT closed while picking`); return; }
  const part = (await p.$$("#genparts .btn"))[1], was = await part.getAttribute("aria-pressed");
  await clickReal(p, part);
  if ((await part.getAttribute("aria-pressed")) === was) fail(`${tag}: ACCOMPANIMENT: a part button didn't toggle`);
  await clickReal(p, part);
  const before = await p.evaluate(() => localStorage.getItem("spelunkr-groovebox-gen"));
  checked++;
  const go = await p.$("#gengo");
  await go.scrollIntoViewIfNeeded().catch(() => {});      // (a phone: the pop-up scrolls, and MAKE IT is at its foot, as a person scrolls to it)
  if ((await hitOf(p, go)) !== "ok") { fail(`${tag}: MAKE IT ${await hitOf(p, go)}`); return; }
  await clickReal(p, go); await sleep(2500);
  const after = await p.evaluate(() => [document.getElementById("gendlg").open, localStorage.getItem("spelunkr-groovebox-gen")]);
  if (after[0]) fail(`${tag}: MAKE IT didn't close the pop-up`);
  else if (!after[1] || after[1] === before) fail(`${tag}: MAKE IT closed it but no song was made`);
}

const VIEWS = { desk: { viewport: { width: 1440, height: 900 } }, phone: { viewport: { width: 390, height: 844 }, hasTouch: true } };
for (const engine of ENGINES) {
  const b = await pw[engine].launch(engine === "chromium" ? { args: ["--autoplay-policy=no-user-gesture-required"] } : {});
  for (const view of (process.env.VIEWS || "desk,phone").split(",")) for (const sk of SKINS) for (const page of ["classic", "studio"]) {
    if (view === "phone" && !process.env.FULL && sk && sk !== "aero") continue;
    const tag = `${engine} ${view} ${page} ${sk || "controlroom"}`, n0 = bad.length;
    const ctx = await b.newContext({ ...VIEWS[view], ...(engine === "chromium" && view === "phone" ? { isMobile: true, deviceScaleFactor: 3 } : {}) });
    if (engine === "firefox") await ctx.addInitScript(fakeAudio);   // (WebKit has a real one here)
    const p = await ctx.newPage();
    const errs = []; p.on("pageerror", (e) => errs.push(e.message));
    p.on("dialog", (d) => d.accept().catch(() => {}));
    await p.goto(BASE + (page === "studio" ? "studio/" : "?classic=once"));
    await p.evaluate((sk) => { localStorage.clear(); localStorage.setItem("spelunkr-groovebox-skin", sk); localStorage.setItem("spelunkr-groovebox-tour", "done"); localStorage.setItem("spelunkr-groovebox-studiotour", "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); if (location.pathname.indexOf("studio") < 0) localStorage.setItem("spelunkr-groovebox-view", "classic"); }, sk);
    await p.reload(); await sleep(500);
    await p.locator("#go").click(); await sleep(5000);
    if (page === "classic") {
      const sheet = async () => { if (view === "phone") { const m = await p.$("#phmenu"); if (m && !(await p.evaluate(() => document.body.classList.contains("phmenu")))) await clickReal(p, m); } };
      await sheet();
      await menus(p, tag, ".dd > button");
      for (const pane of ["tracks", "vapor", "samples", "polish", "jam"]) {
        await p.evaluate((pn) => { const t = document.querySelector(`.tab[data-pane="${pn}"]`); t && t.click(); }, pane); await sleep(300);
        if (view === "phone") await p.evaluate((pn) => { const t = document.querySelector(`.phdot[data-c="${pn === "jam" ? "pads" : pn}"]`); t && t.click(); }, pane);
        if (view === "phone" && (await p.evaluate(() => document.body.classList.contains("phmenu")))) await clickReal(p, await p.$("#phclose"));   // (the open sheet covers its ☰: a person taps CLOSE)
        await selectsIn(p, `${tag} ${pane}`, view === "phone" ? "main" : "body");
      }
      await sheet();
      await accompaniment(p, tag, async () => { await clickReal(p, await p.$("#ddsong")); await clickReal(p, await p.$("#generate")); });
      await sheet();
      await clickReal(p, await p.$("#ddsong")); await clickReal(p, await p.$("#newsong")); await sleep(500);
      const nd = await p.evaluate(() => { const d = document.getElementById("newdlg"); return d && d.open; });
      checked++;
      if (!nd) fail(`${tag}: NEW SONG's pop-up didn't open`);
      else { await dialogControls(p, tag, "newdlg"); await p.keyboard.press("Escape"); await sleep(200); }
    } else {
      await menus(p, tag, ".menus .dd > button");
      for (const v of ["F5", "F6", "F7", "F8", "F9", "F10"]) { await p.keyboard.press(v).catch(() => {}); await sleep(250);
        if (await p.evaluate(() => document.getElementById("app").classList.contains("drawer"))) await clickReal(p, await p.$("#brx"));   // (on a phone F8 slides the SOUNDS drawer over the page; a person closes it with its ✕)
        await selectsIn(p, `${tag} ${v}`, "main, #dock, body"); }
      const fileMenu = async (act) => { const fm = await p.$(".menus .dd > button"); await clickReal(p, fm); await clickReal(p, await p.$(`[data-act="${act}"]`)); };
      await accompaniment(p, tag, () => fileMenu("accomp"));
      await fileMenu("code"); await sleep(400); checked++;
      if (!(await p.evaluate(() => document.getElementById("codedlg").open))) fail(`${tag}: OPEN A SONG CODE didn't open`);
      else { await dialogControls(p, tag, "codedlg"); await p.keyboard.press("Escape"); await sleep(200); }
    }
    if (errs.length) fail(`${tag}: page errors: ${errs.join(" | ")}`);
    console.log(`${bad.length === n0 ? "ok  " : "FAIL"} ${tag}`);
    await ctx.close();
  }
  await b.close();
}
console.log(`\n${checked} controls checked; ${bad.length ? bad.length + " FAILED" : "menu checks: all ok"}`);
process.exit(bad.length ? 1 : 0);
