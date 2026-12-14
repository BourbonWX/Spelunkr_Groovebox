// SPDX-License-Identifier: GPL-3.0-only
// The Studio as the landing page and its Dec 9 touches, in a real browser (Ed: "the Studio will be the new landing page
// ... on the Jam tab the keyboard should default to the jam track ... the X/Y pads need a way to choose what track
// they're being applied to ... B-Side sounds ... the same song shared across both Studio and Classic"):
//   node web/emu/studio_flow_checks.mjs [BASE]     BASE: the built emulator served over http (default http://127.0.0.1:8097/)
let pw;
try { pw = await import("playwright"); } catch { pw = await import(process.env.PLAYWRIGHT || "/opt/npm-tools/node_modules/playwright/index.mjs"); }
const { chromium } = pw;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const B = process.argv[2] || "http://127.0.0.1:8097/";
let fails = 0;
const b = await chromium.launch({ args: ["--autoplay-policy=no-user-gesture-required"] });
const p = await b.newPage({ viewport: { width: 1440, height: 900 } });
const errs = []; p.on("pageerror", (e) => errs.push(e.message));
const ok = (c, w) => { console.log((c ? "ok   " : "FAIL ") + w); if (!c) fails++; };
// landing: a plain visit goes to the Studio even after CLASSIC was picked before
await p.goto(B + "?classic"); await p.evaluate(() => { localStorage.clear(); localStorage.setItem("spelunkr-groovebox-view", "classic"); localStorage.setItem("spelunkr-groovebox-tour", "done"); localStorage.setItem("spelunkr-groovebox-studiotour", "done"); localStorage.setItem("spelunkr-groovebox-popups", "off"); });
const p2 = await b.newPage(); await p2.goto(B + "studio/"); await p2.evaluate(() => localStorage.setItem("spelunkr-groovebox-tour", "done"));   // (a returning visitor; a first one goes to welcome/: welcome_checks.mjs)
await p2.goto(B); await sleep(800); ok(p2.url().includes("/studio/"), "a plain visit lands on the Studio: " + p2.url()); await p2.close();
await p.reload(); await sleep(500); ok(!p.url().includes("studio"), "CLASSIC stays for the tab on a reload: " + p.url());
// classic: play, change tempo, switch while playing
await p.locator("#go").click(); await sleep(5000);
await p.keyboard.press("Space"); await sleep(1200);
for (let i = 0; i < 6; i++) { await p.click("#bpmup"); await sleep(100); }
const want = await p.textContent("#bpm");
await p.click("#studiobtn"); await sleep(1500); await p.locator("#go").click(); await sleep(5000);
ok((await p.textContent("#bpm")) === want, `switched while playing: the Studio has the same tempo (${want} / ${await p.textContent("#bpm")})`);
// JAM: LEAD by default
const leadF = () => p.evaluate(() => __studio.G && __studio.G.lead.f);
await p.click('.tab[data-v="rack"]'); await sleep(400);
const before = await p.evaluate(() => __studio.sel());
await p.click('.tab[data-v="jam"]'); await sleep(600);
ok((await leadF()) === 1 && (await p.inputValue("#jamkeys")) === "5", "JAM: the keys play LEAD (the jam track)");
ok((await p.textContent("#brfor")).includes("LEAD"), "JAM: the browser picks for LEAD: " + await p.textContent("#brfor"));
ok((await p.textContent("#jhead")).startsWith("LEAD"), "JAM: keyboard header " + await p.textContent("#jhead"));
await p.click('.tab[data-v="rack"]'); await sleep(500);
ok((await leadF()) === 0 && (await p.evaluate(() => __studio.sel())) === before, "leaving JAM: the channel picked before comes back");
// X/Y target
await p.click('.tab[data-v="jam"]'); await sleep(500);
await p.selectOption("#xyfor", "2"); await sleep(200);
const box = await p.locator("#xy0").boundingBox();
await p.mouse.move(box.x + box.width * 0.2, box.y + box.height * 0.3); await p.mouse.down(); await sleep(400);
const xyk = await p.evaluate(() => __studio.G.xyk); await p.mouse.up(); await sleep(300);
ok(xyk === 2, "X/Y ON BASS: the pad works on BASS (guide xyk " + xyk + ")");
// B SIDE: pick KEYS, channel view
await p.click('.tab[data-v="rack"]'); await sleep(300);
await p.locator(".rack .cname", { hasText: "KEYS" }).first().click(); await sleep(400); await p.click('.tab[data-v="chan"]'); await sleep(900);
ok(await p.locator(".mod.bside").count() === 1, "CHANNEL on KEYS: a B SIDE panel");
await p.locator(".mod.bside h3 .btn").click(); await sleep(700);
ok((await p.evaluate(() => __studio.G.tracks[1].bs[0])) === 1, "B SIDE ON");
await p.locator(".mod.bside .chips .btn").click(); await sleep(400);
ok((await p.textContent("#brfor")).includes("B SIDE"), "PICK B IN THE BROWSER: " + await p.textContent("#brfor"));
const bt = p.locator('#blist .eng[data-e="24"] li button').first(); await p.locator('#blist .eng[data-e="24"] > button').click(); await sleep(200);
const want2 = await bt.textContent(); await bt.click(); await sleep(900);
const bs = await p.evaluate(() => __studio.G.tracks[1].bs), a = await p.evaluate(() => __studio.G.tracks[1].sound);
ok(bs[4] === "FM" && bs[5] === want2 && a !== want2, `the browser's sound went on B (${bs[4]} ${bs[5]}), A stays ${a}`);
// (Dec 9) IMPORT MIDI: the file drawn, a section, parts onto channels; the song made; UNDO brings the song back
{
  const { smfWrite } = await import(new URL("./midifile.js", import.meta.url));
  const T = 480, bar = 4 * T, drums = [], bass = [];
  for (let b = 8; b < 16; b++) for (let q = 0; q < 4; q++) { drums.push({ tick: b * bar + q * T, len: 120, note: q % 2 ? 38 : 36, vel: 100 }); bass.push({ tick: b * bar + q * T, len: 400, note: 36 + (b % 4) * 2, vel: 90 }); }
  const mid = smfWrite({ bpm: 101, tracks: [{ name: "DRUMS", ch: 9, notes: drums }, { name: "BASS", ch: 1, notes: bass }] });
  const rows0 = await p.evaluate(() => JSON.stringify(__studio.G.song.rows));
  await p.setInputFiles("#midiin", { name: "test.mid", mimeType: "audio/midi", buffer: Buffer.from(mid) }); await sleep(600);
  const sec = [await p.inputValue("#mimpbar"), await p.inputValue("#mimplen")], picked = await p.locator("#mimpparts label.on").count();
  ok(sec[0] === "1" && picked === 2, `IMPORT MIDI: the section ${sec.join("+")} bars, both parts picked`);
  await p.fill("#mimpbar", "9"); await p.fill("#mimplen", "8"); await p.dispatchEvent("#mimplen", "input"); await sleep(150);
  // (Dec 9) PREVIEW: the section heard as it would import (a copy of the engine: the song untouched), the playhead moving;
  // a part's ▶ alone on its channel; the wheel zooms, SECTION / ALL; closing would end it, IMPORT ends it
  const rows1 = await p.evaluate(() => JSON.stringify(__studio.G.song.rows));
  await p.click("#mimpprev"); await sleep(1800);
  const pv = await p.evaluate(() => { const { mimp, prev } = __studio.mi(); return { on: !!prev, chunks: prev ? prev.ends.length : 0, bar: mimp.playBar || 0, info: document.getElementById("mimpprevinfo").textContent }; });
  ok(pv.on && pv.chunks === 2 && pv.bar >= 9 && pv.bar < 17, `PREVIEW: both patterns queued, the playhead at bar ${pv.bar.toFixed(2)} (${pv.info})`);
  await p.locator("#mimpparts .aud").first().click(); await sleep(900);
  const one = await p.evaluate(() => { const { prev } = __studio.mi(); return prev ? prev.only : null; });
  ok(one !== null && one !== undefined, "PREVIEW: a part's ▶ plays it alone, on channel " + one);
  await p.locator("#mimpparts .aud.on").click(); await sleep(200);
  ok(await p.evaluate(() => __studio.mi().prev === null), "PREVIEW: its ■ stops it");
  const cvb = await p.locator("#mimpcv").boundingBox();
  await p.mouse.move(cvb.x + cvb.width * 0.6, cvb.y + 25); for (let i = 0; i < 4; i++) { await p.mouse.wheel(0, -300); await sleep(50); }
  const zm = await p.evaluate(() => __studio.mi().mimp.vz);
  await p.click("#mimpzsec"); await sleep(100); const zs = await p.evaluate(() => { const m = __studio.mi().mimp; return [m.v0, m.v0 + m.bars / m.vz]; });
  await p.click("#mimpzfit"); await sleep(100); const za = await p.evaluate(() => __studio.mi().mimp.vz);
  ok(zm > 1.5 && zs[0] <= 9 && zs[1] >= 17 && za === 1, `ZOOM: the wheel (x${zm.toFixed(1)}), SECTION shows bars ${zs.map((v) => v.toFixed(1)).join("-")}, ALL`);
  ok((await p.evaluate(() => JSON.stringify(__studio.G.song.rows))) === rows1, "PREVIEW: the song untouched");
  await p.click("#mimpprev"); await sleep(300);
  await p.click("#mimpgo"); await sleep(2200);
  ok(await p.evaluate(() => __studio.mi().prev === null), "PREVIEW: IMPORT ends it");
  const after = await p.evaluate(() => ({ rows: __studio.G.song.rows, bpm: __studio.G.bpm, d: __studio.steps[0].filter((x) => x && x.hit).length }));
  ok(after.rows.length === 2 && after.rows[0].slice(1).join() === "0,0,-1,-1,-1" && after.bpm === 101 && after.d >= 16,
    `IMPORT MIDI: 8 bars into A-B, the song's 2 sections (${JSON.stringify(after.rows)}), ${after.bpm} BPM, ${after.d} drum steps`);
  await p.keyboard.press("Control+z"); await sleep(3500);
  ok((await p.evaluate(() => JSON.stringify(__studio.G.song.rows))) === rows0, "IMPORT MIDI: UNDO brings the song back");
  // (Dec 9) each pattern its own bars: typed, a tag dragged, the same bars twice; IN A ROW and the SECTION line them up
  await p.setInputFiles("#midiin", { name: "test2.mid", mimeType: "audio/midi", buffer: Buffer.from(mid) }); await sleep(600);
  await p.fill("#mimpbar", "9"); await p.fill("#mimplen", "8"); await p.dispatchEvent("#mimplen", "input"); await sleep(150);
  const seg = () => p.evaluate(() => { const m = __studio.mi().mimp; return { free: !!m.free, s: m.segs.map((g) => g.s + "x" + g.n).join(" ") }; });
  ok((await seg()).s === "9x4 13x4" && await p.locator("#mimppats .pbar").count() === 2, "PATTERNS: a row per pattern, A 9 and B 13 from the section");
  await p.locator("#mimppats .pbar").nth(1).fill("9"); await sleep(150);
  await p.locator("#mimppats .plen").nth(0).selectOption("2"); await sleep(150);
  const s1 = await seg();
  ok(s1.free && s1.s === "9x2 9x4", `PATTERNS: B typed onto A's bars, A 2 bars long (${s1.s})`);
  const cb = await p.locator("#mimpcv").boundingBox(), gg = await p.evaluate(() => { const m = __studio.mi().mimp; return { ...m.geo, tx: m.tagX }; });
  const bx = (bar) => cb.x + gg.LBL + (bar - gg.v0 + 0.5) * gg.px;
  await p.mouse.move(cb.x + gg.tx[1] + 5, cb.y + 8); await p.mouse.down(); await p.mouse.move(bx(13), cb.y + 8, { steps: 5 }); await p.mouse.up(); await sleep(150);
  ok((await seg()).s === "9x2 13x4", "PATTERNS: B's tag (beside A's) dragged on its own to bar 13");
  await p.locator("#mimppats .pbar").nth(1).fill("9"); await sleep(150);
  await p.click("#mimpgo"); await sleep(2200);
  const lenOf = async (q) => { await p.evaluate((q) => __studio.node.port.postMessage({ type: "cue", p: q }), q); await sleep(400); return p.evaluate(() => [__studio.G.cur, __studio.G.tracks[0].len, __studio.G.tracks[0].pats.slice(0, 2).join(",")]); };
  const la = await lenOf(0), lb = await lenOf(1);
  ok(la[0] === 0 && la[1] === 32 && lb[0] === 1 && lb[1] === 64 && la[2].split(",").every((v) => +v > 0) && await p.evaluate(() => __studio.G.song.rows.length) === 2,
    `PATTERNS: imported each from its own bars (DRUMS: A ${la[1]} steps, B ${lb[1]}, both with notes: ${la[2]})`);
  await p.keyboard.press("Control+z"); await sleep(3500);
  ok((await p.evaluate(() => JSON.stringify(__studio.G.song.rows))) === rows0, "PATTERNS: UNDO brings the song back");
  await p.setInputFiles("#midiin", { name: "test3.mid", mimeType: "audio/midi", buffer: Buffer.from(mid) }); await sleep(600);
  await p.locator("#mimppats .pbar").nth(0).fill("12"); await sleep(150);
  await p.locator("#mimppats button", { hasText: "IN A ROW" }).click(); await sleep(150);
  const s3 = await seg();
  ok(!s3.free && s3.s === "12x4 16x1", `PATTERNS: IN A ROW lines them up from A's bar, up to the file's end (${s3.s})`);
  await p.keyboard.press("Escape"); await sleep(200);
}
// (Dec 9) JAM: a MIDI keyboard plays LEAD, as the page's keys do
await p.click('.tab[data-v="jam"]'); await sleep(500);
const ld0 = await p.evaluate(() => __studio.G.lead.f);
await p.evaluate(() => { const port = __studio.node.port, post = port.postMessage.bind(port); window.__sent = []; port.postMessage = (m, ...r) => { window.__sent.push(m); return post(m, ...r); }; });
await p.evaluate(() => { __studio.midiIn([0x90, 64, 100]); __studio.midiIn([0x80, 64, 0]); });
const sent = await p.evaluate(() => window.__sent.map((m) => m.type + (m.note !== undefined ? ":" + m.note + "/" + m.vel : "")));
ok(ld0 === 1 && sent.includes("leadnote:64/100") && sent.includes("leadnote:64/0") && !sent.some((t) => t.startsWith("midi")),
  "JAM: a MIDI keyboard plays LEAD (" + sent.join(" ") + ")");
await p.click('.tab[data-v="rack"]'); await sleep(300);
// YOUR CONTROLLER (Dec 9): the dropdown, a pad on DRUMS with KEYS picked, MAP's HEARD and TEACH
await p.click("#ddmidi"); await sleep(200);                    // (everything MIDI under its menu)
ok(await p.locator("#midibtn").isVisible() && await p.locator(".ctlsel").first().isVisible(), "MIDI menu: the keyboard's state, CONTROLLER, MAP");
await p.selectOption(".ctlsel >> nth=0", "mpkminiplus2"); await sleep(300);
const selC = await p.evaluate(() => __studio.sel());
await p.evaluate(() => __studio.midiIn([0x99, 36, 110])); await sleep(80); await p.evaluate(() => __studio.midiIn([0x89, 36, 0])); await sleep(200);
ok((await p.evaluate(() => __studio.sel())) === selC, "a controller's pad plays DRUMS, the picked channel stays " + selC);
await p.click("#ctlrow >> text=MAP"); await sleep(300);
await p.evaluate(() => __studio.midiIn([0xB0, 70, 40])); await sleep(150);
ok((await p.textContent(".ctlheard")).startsWith("CC 70 = 40"), "MAP: HEARD " + await p.textContent(".ctlheard"));
await p.locator('.ctldlg tr[data-key="k1"] button').click(); await p.evaluate(() => __studio.midiIn([0xB0, 30, 64])); await sleep(150);
ok((await p.textContent('.ctldlg tr[data-key="k1"] .ctlsrc')).startsWith("CC 30"), "MAP: TEACH knob 2 -> CC 30");
await p.locator(".ctldlg .ctlreset").click(); await p.locator(".ctldlg .ctldone").click(); await sleep(150);
// (Dec 11) the Studio's safety fixes (Ed: "make sure that the two are as similar as possible")
await p.keyboard.press("Escape"); await p.click('.tab[data-v="rack"]'); await sleep(300);
{
  const keys = () => p.evaluate(() => ["spelunkr-groovebox-pads", "spelunkr-groovebox-gen"].map((k) => localStorage.getItem(k)));
  await p.evaluate(() => { localStorage.setItem("spelunkr-groovebox-pads", JSON.stringify([{ x: 10, y: 20 }])); localStorage.setItem("spelunkr-groovebox-gen", JSON.stringify({ g: 1, key: 0, seeds: [1, 3, 5, 7, 9, 11] })); });
  await p.evaluate(() => __studio.menu("random")); await sleep(1500);
  const kk = await keys();
  ok(kk[0] === null && kk[1] === null, "RANDOM SONG: the last song's locked FX pads and ACCOMPANIMENT's memory go (as Classic's): " + kk.join(" / "));
  // the groovebox keeps one UNDO (again = redo): two tools leave one in the list, and UNDO twice doesn't redo the first
  await p.evaluate(() => __studio.menu("rnd")); await sleep(400); await p.evaluate(() => __studio.menu("clear")); await sleep(500);
  const dl = await p.evaluate(() => __studio.undo.filter((u) => u.dev).map((u) => u.label));
  ok(dl.length === 1 && /pattern cleared$/.test(dl[0]), "two tools: only the newest (clear) can be undone by the groovebox: " + dl.join(", "));
  await p.evaluate(() => { const port = __studio.node.port, post = port.postMessage.bind(port); window.__sent2 = []; port.postMessage = (m, ...r) => { window.__sent2.push(m); return post(m, ...r); }; });   // (its own list: JAM's hook above is on this port too)
  await p.keyboard.press("Control+z"); await sleep(600);
  await p.evaluate(() => { __studio.undo.length = 0; }); await p.keyboard.press("Control+z"); await sleep(600);
  const undos = await p.evaluate(() => window.__sent2.filter((m) => m.type === "undo").length);
  ok(undos === 1, `UNDO, then UNDO with nothing left: one groovebox UNDO, not a redo (${undos})`);
  // (Dec 13) pattern COPY: COPY, then a pattern: the current one copied there, still on it; UNDO takes it back; Esc
  // cancels; Shift+click copies at once
  {
    if (await p.evaluate(() => !!(__studio.G.play || __studio.G.song.running))) { await p.click("#playb"); await sleep(400); }
    const go = async (q) => { await p.click(`.pats .btn[data-p="${q}"]`); await sleep(600); };
    const notes = () => p.evaluate(() => JSON.stringify(__studio.steps)), D = "ABCDEF";
    await go(0); const aNotes = await notes(); await go(5); const fNotes = await notes(); await go(0);
    ok(aNotes !== fNotes, "COPY: A and F differ to start with");
    await p.click("#patcopy"); await sleep(150);
    ok(await p.evaluate(() => document.body.classList.contains("pcopy")), "COPY: waits for the pattern to copy into");
    await p.keyboard.press("Escape"); await sleep(400);
    ok(await p.evaluate(() => !document.body.classList.contains("pcopy")), "COPY: Esc cancels");
    await p.click("#patcopy"); await p.click('.pats .btn[data-p="5"]'); await sleep(700);
    ok((await p.evaluate(() => __studio.G.cur)) === 0 && (await notes()) === aNotes, "COPY A to F: A is still the current one, unchanged");
    ok((await p.textContent("#toast")).startsWith("Copied pattern A to F"), "COPY: says so: " + await p.textContent("#toast"));
    await go(5); ok((await notes()) === aNotes, "COPY: F has A's steps now");
    await go(0); await p.keyboard.press("Control+z"); await sleep(700);
    await go(5); ok((await notes()) === fNotes, "COPY: UNDO brings F's own steps back");
    await go(0); await p.click('.pats .btn[data-p="5"]', { modifiers: ["Shift"] }); await sleep(700);
    ok((await p.evaluate(() => __studio.G.cur)) === 0, "COPY: Shift+click stays on A");
    await go(5); ok((await notes()) === aNotes, "COPY: Shift+click on F copied A there at once");
    await go(0); await p.keyboard.press("Control+z"); await sleep(700);
  }
  // (Dec 14, the review) the pattern tools on each rack row; the playlist a line when there's no song; the piano roll on a
  // kit points the way out
  {
    if (await p.evaluate(() => !!(__studio.G.play || __studio.G.song.running))) { await p.click("#playb"); await sleep(400); }
    await p.click('.tab[data-v="rack"]'); await sleep(400);
    const bass = () => p.evaluate(() => JSON.stringify(__studio.steps[2]));
    const b0 = await bass();
    await p.click('.rtools[aria-label="BASS pattern tools"]'); await sleep(200);
    const items = await p.locator(".pick.tools .btn").allTextContents();
    ok(items.join() === "Random pattern,Vary it,Clear it", "BASS's ⋯: its pattern tools (no beat: it isn't a kit): " + items.join(", "));
    await p.click('.pick.tools .btn[data-tool="clear"]'); await sleep(600);
    ok(await p.evaluate(() => __studio.steps[2].every((x) => !x || x.time !== 1 && !x.note)) || (await bass()) !== b0, "BASS ⋯ Clear it: its pattern changed");
    ok((await p.textContent("#toast")).startsWith("BASS's pattern cleared"), "it says so: " + await p.textContent("#toast"));
    await p.keyboard.press("Control+z"); await sleep(700);
    ok((await bass()) === b0, "UNDO brings BASS's pattern back");
    await p.click('.rtools[aria-label="DRUMS pattern tools"]'); await sleep(200);
    ok((await p.locator(".pick.tools .btn").first().textContent()) === "Make a beat", "DRUMS's ⋯ starts with Make a beat");
    await p.keyboard.press("Escape"); await p.mouse.click(5, 895); await sleep(200);
    const rows = await p.evaluate(() => __studio.G.song.rows.length);
    ok(await p.evaluate(() => document.getElementById("work").classList.contains("plnone")) === (rows === 0), `the playlist a line only with no song (${rows} sections)`);
    await p.evaluate(() => document.querySelector('.rack .cname').click()); await sleep(200);
    await p.click('.tab[data-v="roll"]'); await sleep(500);
    const go = await p.locator(".rollgo .btn").allTextContents();
    ok(go[0] === "DRUMS IN THE CHANNEL RACK" && go.includes("BASS'S PIANO ROLL"), "the piano roll on DRUMS: buttons out (" + go.join(", ") + ")");
    await p.click(".rollgo .btn >> text=BASS'S PIANO ROLL"); await sleep(500);
    ok(await p.evaluate(() => __studio.sel()) === 2 && await p.locator("#rgrid .row").count() > 0, "BASS'S PIANO ROLL opens BASS's notes");
    await p.click('.tab[data-v="rack"]'); await sleep(300);
  }
  // a double-click on the sample's wave: one chop there, not a second one on top of it
  const n = 44100, wav = Buffer.alloc(44 + n * 2), w = (o, t) => wav.write(t, o, "ascii");
  w(0, "RIFF"); wav.writeUInt32LE(36 + n * 2, 4); w(8, "WAVEfmt "); wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
  wav.writeUInt32LE(44100, 24); wav.writeUInt32LE(88200, 28); wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34); w(36, "data"); wav.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) wav.writeInt16LE(Math.round(12000 * Math.sin(i * 2 * Math.PI * 220 / 44100)), 44 + i * 2);
  await p.setInputFiles("#smpfile", { name: "tone.wav", mimeType: "audio/wav", buffer: wav }); await sleep(1500);
  const chops = () => p.evaluate(() => { const s = __studio.smp[__studio.smpSel()]; return s ? s.chops.map((c) => c.join("-")) : null; });
  const c0 = await chops(), wb = await p.locator("#wave").boundingBox();
  await p.mouse.dblclick(wb.x + wb.width * 0.37, wb.y + wb.height / 2); await sleep(400);
  const c1 = await chops();
  ok(c0 && c1 && c1.length === c0.length + 1 && new Set(c1).size === c1.length, `a double-click on the wave: one new chop, no duplicate (${c0 && c0.length} -> ${c1 && c1.length})`);
  // the sound engine stopped: the crash dialog has SAVE MY PROJECT, and it makes a project file
  await p.evaluate(() => __crash.test("studio_flow_checks")); await sleep(1500);
  const sv = p.locator("dialog[open] button", { hasText: "SAVE MY PROJECT" });
  ok(await sv.count() === 1, "the engine stopped: the crash dialog offers SAVE MY PROJECT");
  if (await sv.count()) {
    const [dl] = await Promise.all([p.waitForEvent("download", { timeout: 8000 }).catch(() => null), sv.click()]);
    ok(!!dl && /\.spgb$/.test(dl.suggestedFilename()), "SAVE MY PROJECT: a project file " + (dl ? dl.suggestedFilename() : "(none)"));
  }
}
ok(errs.length === 0, "no page errors " + errs.join(" | "));
await b.close();
console.log(fails ? `studio flow: ${fails} FAILED` : "studio flow: all ok");
process.exit(fails ? 1 : 0);
