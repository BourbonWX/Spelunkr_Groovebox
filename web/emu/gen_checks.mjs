// SPDX-License-Identifier: GPL-3.0-only
// ACCOMPANIMENT, one generator for both layouts (Dec 14, spk_gen.js), in a real browser: a song made in the Studio is
// the one Classic's dialog offers to re-roll part by part (the same memory), both dialogs say the same, and Classic's
// re-roll keeps the groove:
//   node web/emu/gen_checks.mjs [BASE]     BASE: the built emulator served over http (default http://127.0.0.1:8097/)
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
p.on("dialog", (d) => d.accept());
const on = async (url) => { await p.goto(url); await sleep(1200); await p.locator("#go").click(); await sleep(4500); };
const dlg = () => p.evaluate(() => ({ labels: [...document.querySelectorAll("#geninst label")].map((l) => l.textContent), genres: document.getElementById("gengenre").options.length,
  keep: !document.getElementById("genfreshrow").hidden, what: document.getElementById("genwhat").textContent }));
const pickIn = (g, key) => p.evaluate(([g, key]) => {
  const gs = document.getElementById("gengenre"), ks = document.getElementById("genkey");
  gs.value = g; ks.value = key; gs.dispatchEvent(new Event("change")); ks.dispatchEvent(new Event("change"));
}, [g, key]);
const mem = () => p.evaluate(() => JSON.parse(localStorage.getItem("spelunkr-groovebox-gen") || "null"));

await p.goto(B + "studio/");
await p.evaluate(() => { for (const k of ["tour", "studiotour", "welcomed"]) localStorage.setItem("spelunkr-groovebox-" + k, k === "welcomed" ? "1" : "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); localStorage.removeItem("spelunkr-groovebox-gen"); });
// ---- the Studio: HOUSE in D minor, every part
await on(B + "studio/");
await p.evaluate(() => __studio.menu("accomp")); await sleep(1500);
const ds = await dlg();
ok(ds.labels.join() === "DRUMS,PERCUSSION,CHORDS · KEYS,BASS,YOUR TUNE · MELODY" && ds.genres > 30, "Studio's dialog: the five parts' sounds and every genre");
await pickIn(9, 2 | 1 << 4); await sleep(200);
ok(/^A new HOUSE song, in D minor, with drums, percussion, chords and bass\./.test((await dlg()).what), "it says what it will do: " + (await dlg()).what.slice(0, 70));
await p.click("#gengo"); await sleep(2500);
const m1 = await mem();
ok(m1 && m1.g === 9 && m1.key === 18 && m1.seeds.length === 6, "made, and remembered: HOUSE in D minor");
ok(/^HOUSE in D minor, \d+ BPM: drums, percussion, chords and bass\./.test(await p.textContent("#toast")), "the Studio says so: " + await p.textContent("#toast"));
// ---- Classic: the same song offered for a re-roll
await on(B + "?classic");
await p.evaluate(() => document.getElementById("generate").click()); await sleep(1500);
const dc = await dlg();
ok(dc.labels.join() === ds.labels.join() && dc.genres === ds.genres, "Classic's dialog: the same parts and genres");
await pickIn(9, 2 | 1 << 4); await sleep(200);
const dk = await dlg();
ok(dk.keep && /^New drums, percussion, chords and bass for the song you have, in the same groove and key/.test(dk.what), "Classic offers the Studio's song for a re-roll: " + dk.what.slice(0, 60));
await p.evaluate(() => { for (const x of document.querySelectorAll("#genparts .btn")) x.setAttribute("aria-pressed", String(x.dataset.part === "8")); });
await pickIn(9, 2 | 1 << 4); await sleep(200);
await p.click("#gengo"); await sleep(2500);
const m2 = await mem();
ok(m2 && m2.seeds[0] === m1.seeds[0] && m2.seeds[4] !== m1.seeds[4] && m2.seeds[1] === m1.seeds[1] && m2.prev && m2.prev[4] === m1.seeds[4], "Classic re-rolled the bass only: the groove kept, the bass's dice new");
ok(/^New bass, the rest kept/.test(await p.textContent("#studiomsg")), "Classic says so: " + await p.textContent("#studiomsg"));
ok(errs.length === 0, "no page errors " + errs.join(" | "));
await b.close();
console.log(fails ? `gen checks: ${fails} FAILED` : "gen checks: all ok");
process.exit(fails ? 1 : 0);
