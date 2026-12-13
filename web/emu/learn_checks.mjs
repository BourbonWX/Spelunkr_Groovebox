// MIDI LEARN in both layouts (spk_learn.js, Dec 13 2026: Classic's engine, the Studio's too). Studio: a rack knob, a
// mixer button and a SAMPLER pad learned, then moved, pressed and played from the controller; the badges; right-click
// forgets. Classic, on the same engine: a knob and an FX pad's two knobs. Each layout keeps its own links.
//   node web/emu/learn_checks.mjs [BASE]   (a server of build/emu)
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium } = pw;
const B = process.argv[2] || "http://127.0.0.1:8097/";
const sleep = (t) => new Promise((r) => setTimeout(r, t));
let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const p = await b.newPage({ viewport: { width: 1440, height: 900 } });
const errs = []; p.on("pageerror", (e) => errs.push(String(e)));
const quiet = () => p.evaluate(() => { for (const k of ["tour", "studiotour", "welcomed"]) localStorage.setItem("spelunkr-groovebox-" + k, k === "welcomed" ? "1" : "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); });
const midi = (d) => p.evaluate((d) => window.__learn.midi(d), d);
const stat = () => p.textContent("#mlstat");
// ---- the Studio
await p.goto(B + "studio/"); await quiet(); await p.goto(B + "studio/"); await sleep(1200);
await p.locator("#go").click(); await sleep(4500);
await p.evaluate(() => document.getElementById("midilearn").click()); await sleep(200);
ok(await p.locator("#mlbar").isVisible() && await p.evaluate(() => document.body.classList.contains("mlearn")), "Studio: LEARN (the MIDI menu) shows its bar");
const vol = p.locator('.rack .knob[aria-label="KEYS volume"]');
await vol.dispatchEvent("pointerdown", { button: 0 }); await sleep(150);
ok(await vol.evaluate((e) => e.classList.contains("mlpick")), "Studio: a rack knob clicked is the one being learned");
await midi([0xB0, 21, 100]); await sleep(150);
ok(/KEYS VOLUME ← CC 21/.test(await stat()), "Studio: CC 21 linked to it: " + await stat());
await p.click('.tab[data-v="mix"]'); await sleep(800);
const mb = p.locator('.mrow[data-k="1"] .ms button').first();
await mb.dispatchEvent("pointerdown", { button: 0 }); await sleep(100);
await midi([0x90, 40, 100]); await midi([0x80, 40, 0]); await sleep(150);
ok(/KEYS M ← NOTE 40/.test(await stat()), "Studio: a mixer button (its row's name kept): " + await stat());
await p.click('.tab[data-v="smp"]').catch(() => p.locator(".tab", { hasText: "SAMPLER" }).first().click()); await sleep(800);
const pad = p.locator("#cpgrid .cpad").first();
const havePad = await pad.count();
if (havePad) {
  await pad.dispatchEvent("pointerdown", { button: 0 }); await sleep(100);
  await midi([0x90, 36, 100]); await midi([0x80, 36, 0]); await sleep(150);
  const pn = +(await pad.getAttribute("data-p")) + 1;     // (the grid's first is the top row's: pad 9, as an MPC's)
  ok(new RegExp(`SAMPLE PAD ${pn} ← NOTE 36`).test(await stat()), "Studio: a SAMPLER pad: " + await stat());
}
await p.click("#mldone"); await sleep(150);
ok(await p.locator("#mlbar").isHidden(), "Studio: DONE");
const links = await p.evaluate(() => JSON.parse(localStorage.getItem("spelunkr-groovebox-midimap-studio") || "[]").map((m) => m.t));
ok(links.length === (havePad ? 3 : 2), "Studio: its links kept: " + links.join(", "));
// played from the controller
if (havePad) {
  await pad.evaluate((e) => { window.__padDown = 0; e.addEventListener("pointerdown", () => window.__padDown++); });
  await midi([0x90, 36, 110]); await sleep(120); await midi([0x80, 36, 0]); await sleep(100);
  ok(await p.evaluate(() => window.__padDown) === 1, "Studio: the controller's pad plays the SAMPLER pad (held, let go)");
}
await p.click('.tab[data-v="mix"]'); await sleep(600);
const mute0 = await p.evaluate(() => window.__studio.G.tracks[1].mute);
await midi([0x90, 40, 100]); await sleep(60); await midi([0x80, 40, 0]); await sleep(900);
ok((await p.evaluate(() => window.__studio.G.tracks[1].mute)) !== mute0, "Studio: the controller's key presses KEYS' M");
await midi([0x90, 40, 100]); await sleep(60); await midi([0x80, 40, 0]); await sleep(600);
await p.click('.tab[data-v="rack"]'); await sleep(600);
await midi([0xB0, 21, 0]); await sleep(1200);
ok((await p.evaluate(() => window.__studio.G.tracks[1].lv)) === 0, "Studio: the controller's knob turns KEYS' volume (to 0)");
await midi([0xB0, 21, 104]); await sleep(300);
ok((await p.locator(".rack .ch .mlb", { hasText: "CC 21" }).count()) === 1, "Studio: the learned knob wears its badge");
await p.evaluate(() => window.__learn.set(true)); await sleep(100);
await vol.dispatchEvent("contextmenu"); await sleep(100);
ok(/forgotten/.test(await stat()) && (await p.evaluate(() => window.__learn.links().length)) === links.length - 1, "Studio: right-click while learning forgets it");
await p.evaluate(() => window.__learn.set(false));
// ---- Classic, the same engine
await p.goto(B + "?classic"); await sleep(1200);
await p.locator("#go").click(); await sleep(4500);
await p.evaluate(() => document.getElementById("midilearn").click()); await sleep(200);
ok(await p.locator("#mlbar").isVisible(), "Classic: LEARN shows its bar");
const st = p.locator(".stepper").first();
await st.dispatchEvent("pointerdown", { button: 0 }); await sleep(100);
await midi([0xB0, 30, 90]); await sleep(150);
ok(/← CC 30/.test(await stat()), "Classic: a knob learned: " + await stat());
await p.locator("#pad0").dispatchEvent("pointerdown", { button: 0 }); await sleep(100);
await midi([0xB0, 31, 90]); await sleep(100);
ok(/Now the knob for FX PAD 1 UP-DOWN/.test(await stat()), "Classic: an FX pad asks for its second knob: " + await stat());
await midi([0xB0, 32, 90]); await sleep(150);
await p.click("#mldone"); await sleep(150);
const cl = await p.evaluate(() => JSON.parse(localStorage.getItem("spelunkr-groovebox-midimap") || "[]").map((m) => m.t));
ok(cl.length === 3 && cl.includes("pad0x") && cl.includes("pad0y"), "Classic: its links kept, apart from the Studio's: " + cl.join(", "));
ok((await p.locator(".stepper .mlb").count()) >= 1 && (await p.locator("#pad0 .mlb").count()) === 1, "Classic: badges on the knob and the FX pad (one for both knobs)");
ok(!errs.length, "no page errors" + (errs.length ? ": " + errs.join(" | ") : ""));
await b.close();
console.log(fails ? `learn: ${fails} FAILED` : "learn: all ok");
process.exit(fails ? 1 : 0);
