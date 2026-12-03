// SPDX-License-Identifier: GPL-3.0-only
// Project files (.spgb), shared by the main page and /studio (Ed, Dec 3 2026: "the Studio lacks things the classic page
// has": SAVE / OPEN PROJECT there too): signing, checking, and the download. The pages do the rest (what goes in, how
// it's opened), each with its own engine.
import { STORE_AREAS } from "./worklet.js";
import { zip } from "./bounce.js";
import * as SPK from "./spk_samples.js";

// SAVE / OPEN: the saves as a .spgb file (older saves were .phantom: OPEN still takes them)
export const PROJ_FORMAT = "phantom-tracker-flash";
// SIGNED FILES (Ed, Nov 29 2026: "sign the file on creation and then verify a signed file on upload"): this browser
// has its own key (ECDSA P-256, made on its first SAVE; the private half can't be read out of the browser, kept in
// IndexedDB "spelunkr-groovebox-keys"); SAVE signs the file's contents (JSON.stringify of everything but "sig", as
// UTF-8) and puts the signature and the public key in it ("sig": {alg, key, sig}). OPEN checks it: intact and signed
// here ("signed by you"), intact and signed elsewhere (its key's short fingerprint, so you can tell whose it is), or
// changed after it was signed (refused); an unsigned file (older saves, .phantom) asks first. What it proves: the
// file is exactly as its signer's browser saved it. What it doesn't: that the signer is someone you can trust (anyone
// can make a key), so OPEN still checks everything a file holds, signed or not (projChecked)
const KEYDB = "spelunkr-groovebox-keys", SIG_ALG = { name: "ECDSA", namedCurve: "P-256" }, SIG_HASH = { name: "ECDSA", hash: "SHA-256" };
const b64u = (u8) => btoa(String.fromCharCode(...u8)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
const unb64u = (t) => Uint8Array.from(atob(String(t).replace(/-/g, "+").replace(/_/g, "/")), (c) => c.charCodeAt(0));
function keyDb(fn) {
  return new Promise((res, rej) => {
    const rq = indexedDB.open(KEYDB, 1);
    rq.onupgradeneeded = () => rq.result.createObjectStore("keys");
    rq.onerror = () => rej(rq.error);
    rq.onsuccess = () => {
      const tx = rq.result.transaction("keys", "readwrite"), st = tx.objectStore("keys");
      fn(st, res, rej);
      tx.onerror = () => rej(tx.error);
    };
  });
}
let myKey = null;
async function signKey() {                                // {priv, jwk, fp}: this browser's, made once
  if (myKey) return myKey;
  let k = await keyDb((st, res) => { const g = st.get("sign"); g.onsuccess = () => res(g.result || null); g.onerror = () => res(null); }).catch(() => null);
  if (!k) {
    const pair = await crypto.subtle.generateKey(SIG_ALG, false, ["sign", "verify"]);
    const jwk = await crypto.subtle.exportKey("jwk", pair.publicKey);
    k = { priv: pair.privateKey, jwk: { kty: jwk.kty, crv: jwk.crv, x: jwk.x, y: jwk.y } };
    await keyDb((st, res) => { const p = st.put(k, "sign"); p.onsuccess = () => res(); p.onerror = () => res(); }).catch(() => {});
  }
  k.fp = await keyFp(k.jwk);
  return (myKey = k);
}
async function keyFp(jwk) {                               // a key's short name: ABCD-1234 (the first 4 bytes of SHA-256 of x and y)
  const h = new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(`${jwk.x}.${jwk.y}`)));
  const x = [...h.subarray(0, 4)].map((b) => b.toString(16).padStart(2, "0")).join("").toUpperCase();
  return `${x.slice(0, 4)}-${x.slice(4)}`;
}
export async function projSign(body) {                           // the file's text: body + its signature
  const text = JSON.stringify(body);
  try {
    const k = await signKey();
    const sig = new Uint8Array(await crypto.subtle.sign(SIG_HASH, k.priv, new TextEncoder().encode(text)));
    return { text: JSON.stringify({ ...body, sig: { alg: "ES256", key: k.jwk, sig: b64u(sig) } }), fp: k.fp };
  } catch { return { text, fp: "" }; }                     // (no WebCrypto / IndexedDB here: saved unsigned)
}
// a file's signature: {state: "mine" | "theirs" | "none" | "bad", fp}
export async function projVerify(j) {
  if (!j.sig) return { state: "none" };
  const g = j.sig, body = { ...j };
  delete body.sig;
  try {
    if (g.alg !== "ES256" || !g.key || g.key.kty !== "EC" || g.key.crv !== "P-256" || typeof g.sig !== "string") return { state: "bad" };
    const pub = await crypto.subtle.importKey("jwk", { kty: "EC", crv: "P-256", x: g.key.x, y: g.key.y, ext: true }, SIG_ALG, false, ["verify"]);
    const ok = await crypto.subtle.verify(SIG_HASH, pub, unb64u(g.sig), new TextEncoder().encode(JSON.stringify(body)));
    if (!ok) return { state: "bad" };
    const fp = await keyFp(g.key), mine = await signKey().catch(() => null);
    return { state: mine && mine.fp === fp && mine.jwk.x === g.key.x && mine.jwk.y === g.key.y ? "mine" : "theirs", fp };
  } catch { return { state: "bad" }; }
}
// everything a project file holds, checked before any of it goes in (signed or not): sectors only where the device
// keeps them, 4 KB each; samples in the slots, at most 30 s, names and chops in range; the rest by their own readers
export const PROJ_MAX = 96 << 20;
export function projChecked(j) {
  if (!j || typeof j !== "object" || j.format !== PROJ_FORMAT || !j.sectors || typeof j.sectors !== "object") throw new Error("not a groovebox project file");
  const sectors = {};
  for (const [off, t] of Object.entries(j.sectors)) {
    const o = Number(off);
    if (!/^\d+$/.test(off) || !STORE_AREAS.some(([a, e]) => o >= a && o + 4096 <= e && o % 4096 === 0) || typeof t !== "string" || t.length > 5464)
      throw new Error("its memory isn't laid out like a groovebox's");
    const u8 = Uint8Array.from(atob(t), (c) => c.charCodeAt(0));
    if (u8.length !== 4096) throw new Error("its memory isn't laid out like a groovebox's");
    sectors[off] = u8;
  }
  const samples = [];
  if (Array.isArray(j.samples)) for (const o of j.samples) {
    if (!o || !(Number.isInteger(o.k) && o.k >= 0 && o.k < SPK.NSLOT) || typeof o.pcm16 !== "string") continue;
    if (o.pcm16.length > Math.ceil(SPK.RATE * SPK.MAX_SECONDS * 2 / 3) * 4 + 8) throw new Error(`its sample ${o.k + 1} is longer than ${SPK.MAX_SECONDS} seconds`);
    samples.push({ ...o, name: String(o.name || "").slice(0, 8),
                   chops: Array.isArray(o.chops) ? o.chops.slice(0, 64) : o.chops, starts: Array.isArray(o.starts) ? o.starts.slice(0, 64) : o.starts });
  }
  return { sectors, samples: Array.isArray(j.samples) ? samples : null };
}

export const stamp = () => { const d = new Date(), z = (n) => String(n).padStart(2, "0"); return `${d.getFullYear()}${z(d.getMonth() + 1)}${z(d.getDate())}-${z(d.getHours())}${z(d.getMinutes())}`; };
let dlCapP = null;
const dlCap = () => (dlCapP ||= globalThis.window?.claude?.use ? window.claude.use("downloads").catch(() => null) : Promise.resolve(null));
export async function download(blob, name, say = () => {}) {
  const cap = await dlCap();
  if (cap) {                                         // (published as a claude.ai artifact: its downloads take zip and json)
    if (/\.wav$/.test(name)) { blob = zip([{ name, data: await blob.arrayBuffer() }]); name = name.replace(/\.wav$/, ".zip"); }
    else if (/\.(spgb|phantom)$/.test(name)) name += ".json";
    try { await cap.save({ filename: name, data: blob }); } catch (e) { if (e && e.code !== "declined") say("Couldn't save the file here (" + (e.code || e) + ")."); }
    return;
  }
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob);
  a.download = name;
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}
