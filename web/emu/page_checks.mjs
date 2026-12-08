// SPDX-License-Identifier: GPL-3.0-only
// The pages as a visitor meets them, in a real browser (Playwright's Chromium), for CI (.github/workflows/checks.yml):
//  - every tour card and pop-up tip in every skin (all themes on the desktop; two on a narrow window and a phone): the
//    card on screen, its buttons what a click lands on, NEXT / DONE / GOT IT moving on or closing it (Dec 1 2026: the
//    tips' class clashed with the hover help's pointer-events: none, and no tip could be closed)
//  - the share box's expiry line and the last card's "lives in this browser" line are there
//  - the Studio: switches on, its browser lists the engines (GM's 128), a sound goes on a channel and is heard
//  - no page errors anywhere
//   node web/emu/page_checks.mjs [BASE]        BASE: the built emulator served over http (default http://127.0.0.1:8097/)
//   FULL=1: every theme on every view too
const BASE = process.argv[2] || "http://127.0.0.1:8097/";
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium, devices } = pw;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const SKINS = ["", "primetime", "amp", "aero", "mt", "qy"], THEMES = ["", "mallneon", "gamecart", "publicaccess", "snowday", "latelate"];
const PANE = { vapor: "vapor", samples: "samples", polish: "polish", jam: "jam", lead: "tracks", pads: "samples", patterns: "tracks",
  song: "tracks", steps: "tracks", effects: "tracks", jamkeep: "tracks", midi: "tracks" };
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const bad = [];
let cards = 0;
const fail = (what) => { bad.push(what); console.log("FAIL " + what); };

async function switchOn(p, skin, theme) {
  await p.goto(BASE + "?classic");   // (a plain visit goes on to the Studio now: this browser picks CLASSIC)
  await p.evaluate(([sk, th]) => { localStorage.clear(); localStorage.setItem("spelunkr-groovebox-skin", sk); localStorage.setItem("spelunkr-groovebox-theme", th); localStorage.setItem("spelunkr-groovebox-tour", "done"); localStorage.setItem("spelunkr-groovebox-studiotour", "done"); localStorage.setItem("spelunkr-groovebox-view", "classic"); }, [skin, theme]);
  await p.reload(); await sleep(400);
  await p.locator("#go").click(); await sleep(4200);
}
const hit = (p, sel) => p.evaluate((sel) => {
  const e = document.querySelector(sel);
  if (!e || e.hidden || !e.getClientRects().length) return "absent";
  const r = e.getBoundingClientRect();
  if (r.top < 0 || r.left < 0 || r.bottom > innerHeight || r.right > innerWidth) return "off screen";
  const at = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
  if (!at || !(at === e || e.contains(at))) return "covered by " + (at ? at.tagName.toLowerCase() + (at.id ? "#" + at.id : "") + (typeof at.className === "string" && at.className ? "." + at.className.split(" ").join(".") : "") : "nothing");
  return "ok";
}, sel);
async function clickAt(p, sel) { const r = await p.locator(sel).boundingBox(); await p.mouse.click(r.x + r.width / 2, r.y + r.height / 2); await sleep(300); }

for (const view of ["desk", "narrow", "phone"]) for (const sk of SKINS) for (const th of THEMES) {
  if (view !== "desk" && !process.env.FULL && th !== "" && th !== "latelate") continue;
  if (!process.env.FULL && view === "desk" && sk !== "" && th !== "" && th !== "latelate") continue;   // (CI: each skin twice, every theme on CONTROL ROOM)
  const tag = `${view} ${sk || "controlroom"}/${th || "spelunkr"}`;
  const ctx = await b.newContext(view === "phone" ? { ...devices["iPhone 13"] } : { viewport: view === "desk" ? { width: 1440, height: 900 } : { width: 1100, height: 760 } });
  const p = await ctx.newPage();
  const errs = []; p.on("pageerror", (e) => errs.push(e.message));
  const n0 = bad.length;
  await switchOn(p, sk, th);
  await p.evaluate(() => __tour.show(0)); await sleep(500);
  const N = await p.evaluate(() => __tour.n);
  for (let i = 0; i < N; i++) {
    cards++;
    const h = await hit(p, "#tournext");
    if (h !== "ok") { fail(`${tag} tour ${i + 1}: NEXT ${h}`); await p.evaluate((i) => __tour.show(i + 1), i); await sleep(400); continue; }
    if (i === N - 1 && !/lives in this browser/.test(await p.locator("#tourtext").textContent())) fail(`${tag} tour ${N}: no "lives in this browser" line`);
    await clickAt(p, "#tournext");
    const [at, hid] = await p.evaluate(() => [__tour.at(), document.getElementById("tour").hidden]);
    if (i < N - 1 ? at !== i + 1 : !hid) fail(`${tag} tour ${i + 1}: NEXT didn't ${i < N - 1 ? "move on" : "close it"}`);
  }
  for (const id of await p.evaluate(() => __tour.ids())) {
    cards++;
    await p.evaluate((pn) => __tour.pane(pn), PANE[id]); await sleep(250);
    if (id === "pads") { await p.evaluate(() => __tour.pads()); await sleep(250); }
    await p.evaluate((id) => __tour.show(-2, id), id); await sleep(400);
    if (await p.evaluate(() => document.getElementById("tour").hidden)) { fail(`${tag} tip ${id}: never showed`); continue; }
    const h = await hit(p, "#tournext"), hs = await hit(p, "#tourskip");
    if (h !== "ok") fail(`${tag} tip ${id}: GOT IT ${h}`);
    if (hs !== "ok") fail(`${tag} tip ${id}: No more tips ${hs}`);
    if (h === "ok") await clickAt(p, "#tournext"); else await p.evaluate(() => document.getElementById("tournext").click());
    if (!(await p.evaluate(() => document.getElementById("tour").hidden))) fail(`${tag} tip ${id}: still open after GOT IT`);
  }
  if (view === "desk" && !sk && !th) {                  // the share box: the expiry line's place is in the page
    const ok = await p.evaluate(() => !!document.getElementById("shareexp") && /terms\.html/.test(document.querySelector(".shareterms")?.innerHTML || ""));
    if (!ok) fail(`${tag}: the share box has no expiry line or terms link`);
  }
  if (errs.length) fail(`${tag}: page errors: ${errs.join(" | ")}`);
  console.log(`${bad.length === n0 ? "ok  " : "FAIL"} ${tag}`);
  await ctx.close();
}

// the Studio
{
  const ctx = await b.newContext({ viewport: { width: 1440, height: 900 } });
  const p = await ctx.newPage();
  const errs = []; p.on("pageerror", (e) => errs.push(e.message));
  await p.goto(BASE + "studio/"); await p.evaluate(() => { localStorage.clear(); localStorage.setItem("spelunkr-groovebox-studiotour", "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); }); await p.reload(); await sleep(400);
  await p.locator("#go").click(); await sleep(4500);
  const gm = p.locator('#blist .eng[data-e="32"]');
  const n = await gm.count() ? await gm.locator("> button small").textContent() : "0";
  if (n !== "82") fail(`studio: GM in the browser with 82 sounds (${n}; Dec 8: 46 of the 128 off the lists)`);
  await p.locator("#rack .cname:not(.lane)").nth(2).click(); await sleep(500);
  await gm.locator("> button").click(); await sleep(200);
  await gm.locator('li button[data-p="104"]').click(); await sleep(1200);   // (SITAR: 80, SQUARE LEAD, off the lists since Dec 8)
  const t = await p.evaluate(() => __studio.trk()[__studio.sel()]);
  if (!t || t.eng !== 32 || t.preset !== 104) fail(`studio: a GM sound on SYNTH 1 (${t && t.eng}, ${t && t.preset})`);
  await p.evaluate(() => { window.__pk = 0; __studio.node.port.addEventListener("message", (e) => { if (e.data && e.data.pk) window.__pk = Math.max(window.__pk, ...e.data.pk); }); });
  await p.keyboard.down("q"); await sleep(600); await p.keyboard.up("q"); await sleep(300);
  const pk = await p.evaluate(() => window.__pk);
  if (!(pk > 0.01)) fail(`studio: a key is heard (peak ${pk})`);
  if (errs.length) fail(`studio: page errors: ${errs.join(" | ")}`);
  console.log(`${errs.length || !(pk > 0.01) ? "FAIL" : "ok  "} studio`);
  await ctx.close();
}
await b.close();
console.log(`\n${cards} cards checked; ${bad.length ? bad.length + " FAILED" : "page checks: all ok"}`);
process.exit(bad.length ? 1 : 0);
