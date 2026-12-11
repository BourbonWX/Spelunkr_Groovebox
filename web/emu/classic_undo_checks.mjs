// SPDX-License-Identifier: GPL-3.0-only
// Classic's UNDO with many steps, in a real browser (Ed, Dec 11: "Many steps on both", as the Studio's Ctrl+Z list):
// edits to the steps go back one at a time and come again with REDO; the groovebox's own UNDO stays one entry.
//   node web/emu/classic_undo_checks.mjs [BASE]     BASE: the built emulator served over http (default http://127.0.0.1:8097/)
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium } = pw;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const B = process.argv[2] || "http://127.0.0.1:8097/";
let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const p = await b.newPage({ viewport: { width: 1440, height: 900 } });
const errs = []; p.on("pageerror", (e) => errs.push(e.message));
await p.goto(B + "?classic");
await p.evaluate(() => { localStorage.clear(); localStorage.setItem("spelunkr-groovebox-view", "classic"); localStorage.setItem("spelunkr-groovebox-tour", "done"); });
await p.reload(); await sleep(500);
await p.locator("#go").click(); await sleep(6000);
// a step of BASS (track 2) as the groovebox has it, and one written as if it were edited there
const stepOf = (i) => p.evaluate(async (i) => (await __ul.sx([[30, 2, i]]))[0].slice(0, 17).join(), i);
const put = (i, n) => p.evaluate(async ([i, n]) => {
  const a = (await __ul.sx([[30, 2, i]]))[0].slice(0, 17);
  a[2] = 1; a[3] = n; a[7] = 0; a[8] &= 3; a[9] = 100;
  await __ul.sx([[30, ...a]]);
  await __ul.check();
}, [i, n]);
await p.evaluate(() => __ul.check()); await sleep(300);
const n0 = await p.evaluate(() => __ul.UL.undo.length);
const s0 = await stepOf(0), s4 = await stepOf(4);
await put(0, 40); const e0 = await stepOf(0);
await put(4, 47); const e4 = await stepOf(4);
ok(e0 !== s0 && e4 !== s4, "two steps of BASS edited");
ok((await p.evaluate(() => __ul.UL.undo.length)) === n0 + 2, "each edit is its own UNDO step: " + await p.evaluate(() => __ul.UL.undo.length));
await p.keyboard.press("Control+z"); await sleep(600);
ok((await stepOf(4)) === s4 && (await stepOf(0)) === e0, "Ctrl+Z: the last edit back as it was, the first kept");
await p.keyboard.press("Control+z"); await sleep(600);
ok((await stepOf(0)) === s0, "Ctrl+Z again: the edit before it back too (many steps, not a toggle)");
ok((await p.evaluate(() => __ul.UL.redo.length)) === 2, "both on the REDO list");
await p.keyboard.press("Control+y"); await sleep(600);
ok((await stepOf(0)) === e0 && (await stepOf(4)) === s4, "Ctrl+Y: the first edit again");
await p.click("#redobtn"); await sleep(600);
ok((await stepOf(4)) === e4, "REDO: the second edit again");
await p.click("#undobtn"); await sleep(600);
ok((await stepOf(4)) === s4, "UNDO (the button): the second edit back as it was");
// a new edit after an UNDO: the REDO list goes
await put(8, 52);
ok((await p.evaluate(() => __ul.UL.redo.length)) === 0, "a new edit empties the REDO list");
// the groovebox's own steps (a track tool): one entry, the newest only
await p.evaluate(() => { const t = document.querySelectorAll(".tools .tl"); t[5].click(); t[6].click(); }); await sleep(1200);
const dev = await p.evaluate(() => __ul.UL.undo.filter((u) => u.dev).length);
ok(dev === 1, "two track tools: one entry for the groovebox's own UNDO (" + dev + ")");
ok((await p.evaluate(() => __ul.UL.undo[__ul.UL.undo.length - 1].dev)) === true, "the tool is the newest entry");
const mid = await p.evaluate(() => __ul.UL.undo.length);
await p.keyboard.press("Control+z"); await sleep(1200);
ok((await p.evaluate(() => __ul.UL.undo.length)) === mid - 1, "Ctrl+Z after the tool: the groovebox's UNDO, one entry gone");
ok((await p.textContent("#redobtn")).includes("REDO"), "a REDO button beside UNDO");
// (Ed, Dec 11: "Stop and save") SAVE while the music plays: it stops and the project file downloads, as the Studio
await p.evaluate(() => document.activeElement && document.activeElement.blur());
await p.keyboard.press("Space"); await sleep(1500);
ok((await p.textContent("#tstate")) === "PLAYING", "the music plays");
const dl = p.waitForEvent("download", { timeout: 10000 }).catch(() => null);
await p.evaluate(() => document.getElementById("saveproj").click());
const f = await dl;
ok(!!f && /\.spgb$/.test(f.suggestedFilename()), "SAVE while playing: the project file downloads (" + (f ? f.suggestedFilename() : "none") + ")");
await sleep(500);
ok((await p.textContent("#tstate")) === "STOPPED", "and the music stopped for it");
ok(errs.length === 0, "no page errors" + (errs.length ? ": " + errs.join(" | ") : ""));
await b.close();
console.log(fails ? `classic undo: ${fails} failed` : "classic undo: all ok");
process.exit(fails ? 1 : 0);
