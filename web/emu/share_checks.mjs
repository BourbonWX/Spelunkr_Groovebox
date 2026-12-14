// SPDX-License-Identifier: GPL-3.0-only
// SAVE and SHARE, one code for both layouts (Dec 14, spk_share.js), in a real browser: a project saved in the Studio
// opens in Classic and the other way round, and SHARE sends the same package from both for the same file (the share
// service stood in for, as the pages' build has none set):
//   node web/emu/share_checks.mjs [BASE]     BASE: the built emulator served over http (default http://127.0.0.1:8097/)
import fs from "node:fs";
import zlib from "node:zlib";
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium } = pw;
const B = process.argv[2] || "http://127.0.0.1:8097/";
const sleep = (t) => new Promise((r) => setTimeout(r, t));
let fails = 0;
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const ctx = await b.newContext({ viewport: { width: 1440, height: 900 }, acceptDownloads: true });
const p = await ctx.newPage();
const errs = []; p.on("pageerror", (e) => errs.push(String(e)));
p.on("dialog", (d) => d.accept());
// the share service, stood in for: the pages' @SHARE_API@ pointed at it; what each page sends, kept
const sent = [];
await p.route(/:\d+\/(studio\/)?(\?[^#]*)?(#.*)?$/, async (r) => {
  const res = await r.fetch(); const t = (await res.text()).split("@SHARE_API@").join("https://share.test");
  r.fulfill({ response: res, body: t, headers: { ...res.headers(), "content-type": "text/html" } });
});
await p.route("https://share.test/**", async (r) => {
  if (r.request().method() === "POST") { sent.push(JSON.parse(zlib.gunzipSync(r.request().postDataBuffer()).toString())); return r.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify({ code: "SPGB_2PJP8SS", days: 30 }), headers: { "access-control-allow-origin": "*" } }); }
  r.fulfill({ status: 404, contentType: "application/json", body: "{}", headers: { "access-control-allow-origin": "*" } });
});
const quiet = () => p.evaluate(() => { for (const k of ["tour", "studiotour", "welcomed"]) localStorage.setItem("spelunkr-groovebox-" + k, k === "welcomed" ? "1" : "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); });
const on = async (url) => { await p.goto(url); await sleep(1200); await p.locator("#go").click(); await sleep(4500); };
const grab = async (fn) => { const [dl] = await Promise.all([p.waitForEvent("download", { timeout: 15000 }).catch(() => null), fn()]); return dl ? fs.readFileSync(await dl.path(), "utf8") : null; };
const sectorsOf = (t) => JSON.parse(t).sectors;

// ---- the Studio: a random song, saved
await p.goto(B + "studio/"); await quiet();
await on(B + "studio/");
await p.evaluate(() => __studio.menu("random")); await sleep(1500);
const tS = await grab(() => p.evaluate(() => __studio.menu("psave")));
ok(!!tS && JSON.parse(tS).sig && Object.keys(sectorsOf(tS)).length > 0, "Studio: SAVE PROJECT made a signed .spgb");
await p.evaluate(() => __studio.menu("share")); await sleep(2500);
ok(sent.length === 1 && (await p.inputValue("#sharelink")).endsWith("#SPGB_2PJP8SS"), "Studio: SHARE sent the song, and the link has its code");
await p.keyboard.press("Escape");

// ---- Classic: the Studio's file opened, then saved again
await on(B + "?classic");
fs.writeFileSync("/tmp/share_checks_studio.spgb", tS || "");
await p.setInputFiles("#openproj", "/tmp/share_checks_studio.spgb"); await sleep(3500);
const said = await p.textContent("#studiomsg");
ok(/^Opened share_checks_studio\.spgb\. Signed by you \(this browser\)/.test(said), "Classic opens the Studio's file: " + said);
const tC = await grab(() => p.evaluate(() => document.getElementById("saveproj").click()));
const sa = sectorsOf(tS || "{}"), sc = sectorsOf(tC || "{}"), same = Object.keys(sa).filter((k) => sa[k] === sc[k]).length;
ok(!!tC && same === Object.keys(sa).length, `Classic saves it back as the Studio had it (${same} of ${Object.keys(sa).length} sectors the same)`);
await p.evaluate(() => document.getElementById("share").click()); await sleep(2500);
ok(sent.length === 2, "Classic: SHARE sent it too");
if (sent.length === 2) {
  const [a, c] = sent;
  ok(JSON.stringify(a.samples) === JSON.stringify(c.samples) && a.format === c.format && a.v === c.v && a.firmware === c.firmware, "both layouts' packages: the same samples, format and version");
}

// ---- the Studio opens Classic's file
await on(B + "studio/");
fs.writeFileSync("/tmp/share_checks_classic.spgb", tC || "");
await p.setInputFiles("#projin", "/tmp/share_checks_classic.spgb"); await sleep(3500);
const t2 = await p.textContent("#toast");
ok(/^Opened share_checks_classic\.spgb\. Signed by you \(this browser\)/.test(t2), "the Studio opens Classic's file: " + t2);
await p.evaluate(() => { if (__studio.G.play || __studio.G.song.running) document.getElementById("playb").click(); }); await sleep(500);
await p.evaluate(() => __studio.menu("share")); await sleep(2500); await p.keyboard.press("Escape");
ok(sent.length === 3 && sent[2].song === sent[1].song, "the same file shared from the Studio: the same song as Classic shared");

// ---- a code: the Studio's FILE ▸ Open a link takes only what a code can be
await p.evaluate(() => __studio.menu("code")); await sleep(200);
await p.fill("#codein", "SPGB_2PJP8S0"); await p.click("#codego"); await sleep(300);
ok(/isn't a share link or a song code/.test(await p.textContent("#codeinfo")), "Studio: a code with a 0 in it isn't taken for one");
ok(errs.length === 0, "no page errors " + errs.join(" | "));
await b.close();
console.log(fails ? `share checks: ${fails} FAILED` : "share checks: all ok");
process.exit(fails ? 1 : 0);
