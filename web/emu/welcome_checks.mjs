// FIRST RUN (welcome/, Dec 10 2026): a first visit goes there; PLAY starts a real song (the groovebox's engine: its
// spectrum moves, its genre and tempo shown); the picks (layout, palette, skin) land in the keys both layouts read;
// KEEP puts that song into the groovebox's storage, so the Studio opens on it; CLASSIC picked stays for the next
// visit; someone who has been here before never sees it.
//   node web/emu/welcome_checks.mjs [BASE]   (BASE: a server of build/emu, default http://127.0.0.1:8097/)
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium } = pw;
const BASE = process.argv[2] || "http://127.0.0.1:8097/";
const sleep = (t) => new Promise((r) => setTimeout(r, t));
let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const fresh = async () => { const ctx = await b.newContext({ viewport: { width: 1280, height: 860 } }); const p = await ctx.newPage(); const errs = []; p.on("pageerror", (e) => errs.push(String(e))); return { ctx, p, errs }; };

// 1. a first visit: welcome/, the song, the picks, KEEP, the Studio
{
  const { ctx, p, errs } = await fresh();
  await p.goto(BASE); await sleep(800);
  ok(/\/welcome\/$/.test(new URL(p.url()).pathname), "a first visit goes to welcome/ (" + new URL(p.url()).pathname + ")");
  await p.click("#go"); await sleep(3500);
  const s = await p.evaluate(() => { const e = window.__welcome.eng, a = new Uint8Array(128); if (e.an) e.an.getByteFrequencyData(a); return { node: !!e.node, genre: e.genre, bpm: e.bpm, peak: Math.max(...a), now: document.getElementById("now").textContent }; });
  ok(s.node && s.peak > 20, `PLAY: the groovebox plays a song (its spectrum peaks at ${s.peak})`);
  ok(/Now playing: a [A-Z &-]+ song/.test(s.now) && s.bpm > 0, `the song's genre and tempo shown: "${s.now}"`);
  await p.click("#another"); await sleep(2500);
  const s2 = await p.evaluate(() => ({ g: window.__welcome.eng.genre, now: document.getElementById("now").textContent }));
  ok(s2.g !== s.genre, `ANOTHER SONG: a new genre (${s.genre} -> ${s2.g})`);
  ok(await p.locator("[data-step='1']").isVisible(), "PLAY goes on to the layout");
  await p.click("[data-lay='studio']"); await p.click("#next"); await sleep(200);
  await p.click("[data-pal='4']"); await sleep(600);   // (the page's colours fade over 0.3 s)
  const bg = await p.evaluate(() => getComputedStyle(document.body).backgroundColor);
  ok(bg === "rgb(7, 28, 46)", "a palette picked recolours the page (SNOW DAY: " + bg + ")");
  await p.click("#next"); await p.click("[data-skin='3']"); await p.click("#next"); await sleep(200);
  ok((await p.textContent("#cLay")) === "MODERN STUDIO" && (await p.textContent("#cPal")) === "SNOW DAY" && (await p.textContent("#cSkin")) === "AERO GLASS", "READY shows the three picks");
  ok(await p.isChecked("#keep") && await p.locator("#keepRow").isVisible(), "READY: KEEP THE SONG offered, ticked");
  await p.click("#on"); await p.waitForURL(/\/studio\/$/, { timeout: 15000 }).catch(() => {});
  const keys = await p.evaluate(() => ({ t: localStorage.getItem("spelunkr-groovebox-theme"), s: localStorage.getItem("spelunkr-groovebox-skin"), l: localStorage.getItem("spelunkr-groovebox-layout"), w: localStorage.getItem("spelunkr-groovebox-welcomed"), f: (localStorage.getItem("spelunkr-groovebox-flash") || "").length }));
  ok(/\/studio\/$/.test(p.url()), "SWITCH ON opens the Studio");
  ok(keys.t === "snowday" && keys.s === "aero" && keys.l === "studio" && keys.w === "1", `the picks kept (${JSON.stringify(keys).slice(0, 90)})`);
  ok(keys.f > 1000, `KEEP: the song in the groovebox's storage (${keys.f} chars)`);
  await sleep(1200);
  ok((await p.evaluate(() => [document.documentElement.dataset.theme, document.documentElement.dataset.skin].join(","))) === "snowday,aero", "the Studio wears SNOW DAY in AERO GLASS");
  await p.locator("#go").click(); await sleep(4500);
  const st = await p.evaluate(() => { const G = window.__studio.G; return G ? { bpm: G.bpm, used: G.tracks.filter((t) => t.pats.some((v) => v > 0)).length } : null; });
  ok(st && st.bpm === s2.now.match(/(\d+) BPM/)?.[1] * 1 , `the Studio starts on the song that played (${st && st.bpm} BPM, ${st && st.used} channels with notes)`);
  await p.goto(BASE); await sleep(800);
  ok(/\/studio\/$/.test(p.url()), "the next visit: straight to the Studio, no welcome");
  ok(!errs.length, "no page errors" + (errs.length ? ": " + errs.join(" | ") : ""));
  await ctx.close();
}
// 2. CLASSIC picked, no song kept (never played): Classic, now and on the next visit; its Studio button undoes it
{
  const { ctx, p, errs } = await fresh();
  await p.goto(BASE); await sleep(800);
  await p.click("#skip"); await sleep(200);
  ok(await p.locator("#keepRow").isHidden(), "no song played: nothing to keep offered");
  await p.click("#back"); await p.click("#back"); await p.click("#back"); await sleep(200);
  await p.click("[data-lay='classic']"); await p.click("#skip"); await p.click("#on");
  await p.waitForURL((u) => !u.pathname.includes("welcome"), { timeout: 15000 }).catch(() => {});
  ok(new URL(p.url()).pathname === "/" , "CLASSIC: SWITCH ON opens Classic (" + new URL(p.url()).pathname + ")");
  ok(!(await p.evaluate(() => localStorage.getItem("spelunkr-groovebox-flash"))), "nothing kept: the groovebox makes its own song");
  const p2 = await ctx.newPage(); await p2.goto(BASE); await sleep(1200);
  ok(new URL(p2.url()).pathname === "/", "the next visit (a new tab): Classic again");
  await p2.evaluate(() => document.getElementById("studiobtn").click()); await sleep(1500);
  const p3 = await ctx.newPage(); await p3.goto(BASE); await sleep(1200);
  ok(/\/studio\/$/.test(p3.url()), "Classic's STUDIO button: the next visit is the Studio");
  ok(!errs.length, "no page errors" + (errs.length ? ": " + errs.join(" | ") : ""));
  await ctx.close();
}
// 3. someone who's been here (a tour taken, before this page existed): never sent to welcome/
{
  const { ctx, p } = await fresh();
  await p.goto(BASE + "studio/"); await p.evaluate(() => localStorage.setItem("spelunkr-groovebox-studiotour", "done"));
  await p.goto(BASE); await sleep(1000);
  ok(/\/studio\/$/.test(p.url()), "a returning visitor (tour taken) goes straight to the Studio");
  await ctx.close();
}
await b.close();
console.log(fails ? `welcome: ${fails} FAILED` : "welcome: all ok");
process.exit(fails ? 1 : 0);
