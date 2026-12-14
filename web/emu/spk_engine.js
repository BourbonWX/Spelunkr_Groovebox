// SPDX-License-Identifier: GPL-3.0-only
// STARTING THE ENGINE, both layouts' (Ed, Dec 13: "one main underlying Groovebox and then classic and studio reference
// the same underlying code"): the device's wasm (the SIMD build where the browser runs WebAssembly SIMD, the plain one
// elsewhere or if it's missing), downloaded with the page so SWITCH ON doesn't wait for it; the engine's node in the
// AudioWorklet (worklet.js), ready or refused; an engine stopped and another started; and the watchdog that notices
// one that stopped answering (crash.js shows what to do). Each page keeps what it draws from the frames and its other
// replies. Before Dec 14 index.html and studio.html each had a copy
export const WASM_SIMD = (() => { try {
  return WebAssembly.validate(new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, 1, 5, 1, 96, 0, 1, 123, 3, 2, 1, 0, 10, 10, 1, 8, 0, 65, 0, 253, 15, 253, 98, 11]));
} catch { return false; } })();
const fetchWasm = (f, fx = fetch) => fx(f).then((r) => { if (!r.ok) throw new Error(`${f}: ${r.status}`); return r.arrayBuffer(); });

/** the wasm, asked for now: {bytes()} resolves to it (a failed download asked for again). base: where the page is
 *  relative to the wasm files ("" for the root, "../" for /studio/) */
export function wasmLoader(base = "", simd = WASM_SIMD, fx = fetch) {
  const get = () => (simd ? fetchWasm(base + "felucca-simd.wasm", fx).catch(() => fetchWasm(base + "felucca.wasm", fx)) : fetchWasm(base + "felucca.wasm", fx));
  let early = get();
  early.catch(() => {});
  return { build: simd ? "simd" : "plain", bytes: () => early.catch(() => (early = get())) };
}

/** a new engine on the running AudioContext: resolves to its node once the worklet says it's ready. o: {wasm, load
 *  (the rest of the "load" message: sectors, song, master, plain, chime), frame(m, n) (each frame), message(m, n) (any
 *  other reply), down(n, info) (it stopped: a trap, or the processor died), oops(m) (a recoverable error, logged)} */
export async function startEngine(ac, o) {
  const n = new AudioWorkletNode(ac, "felucca", { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2] });
  await new Promise((res, rej) => {
    n.port.onmessage = (e) => {
      const m = e.data;
      if (m.type === "ready") res();
      else if (m.type === "error") rej(new Error(m.message));
      else if (m.type === "crash") o.down(n, { where: m.where, message: m.message, stack: m.stack, frames: m.frames, moves: m.moves });
      else if (m.type === "oops") { console.warn("groovebox:", m.where, m.message); if (o.oops) o.oops(m); }
      else if (m.type === "frame") { n.lastFrame = performance.now(); n.lastAudio = ac.currentTime; o.frame(m, n); }
      else if (o.message) o.message(m, n);
    };
    n.onprocessorerror = () => o.down(n, { where: "the audio worklet", message: "processorerror" });
    const { song, ...rest } = o.load || {};
    n.port.postMessage({ type: "load", wasm: o.wasm, ...rest, ...(song ? { song } : {}) });
  });
  n.lastFrame = performance.now(); n.lastAudio = ac.currentTime;
  n.connect(ac.destination);
  return n;
}
/** an engine off: told, disconnected, no longer heard */
export function stopEngine(n) {
  if (!n) return;
  n.port.postMessage({ type: "off" });
  n.disconnect();
  n.port.onmessage = null;
}

/** the watchdog: no frames for 8 s while the audio clock ran on (a stalled output device, or an offline stand-in that
 *  finished, is not the engine) -> down(n, info); 8 s of frames -> ok() (crash.js bootOk: it got going). o: {node(),
 *  ac(), down(n, info), ok(), win, doc} */
export function watchEngine(o) {
  const win = o.win || window, doc = o.doc || document;
  win.setInterval(() => {
    const n = o.node(), ac = o.ac();
    if (!n || n.down || !ac || ac.state !== "running" || doc.hidden) return;
    if (performance.now() - (n.lastFrame || 0) > 8000 && ac.currentTime - (n.lastAudio ?? ac.currentTime) > 8) o.down(n, { what: "the sound stopped answering", where: "no frames from the audio worklet for 8 s" });
    else if (performance.now() - (n.bornAt ??= performance.now()) > 8000 && !n.okd) { n.okd = true; o.ok(); }
  }, 1000);
  win.addEventListener("pagehide", () => { const n = o.node(); if (n && !n.down && performance.now() - (n.lastFrame || 0) < 3000) o.ok(); });
  doc.addEventListener("visibilitychange", () => { const n = o.node(), ac = o.ac(); if (n && ac) { n.lastFrame = performance.now(); n.lastAudio = ac.currentTime; } });   // (back on screen: time to catch up)
}
