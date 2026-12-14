// SPDX-License-Identifier: GPL-3.0-only
// SAVE AND SHARE, both layouts' (Ed, Dec 13: "one main underlying Groovebox and then classic and studio reference the
// same underlying code"): the song codes, the share package (the song and the samples it plays), the device's memory in
// this browser, and the .spgb project file. Each page keeps only its own buttons and words around these. Before Dec 14
// index.html and studio.html each had a copy, and they had drifted (the Studio took any 7 letters as a code, wrote a
// shared sample's VOLUME through another path, and didn't check a tape's source when a project opened)
import * as SPK from "./spk_samples.js";
import { projSign, projVerify, projChecked, PROJ_FORMAT, PROJ_MAX } from "./project.js";

// ------------------------------------------------------------------ song codes (share-worker/: SPGB_ and 7 letters)
export const CODE_RE = /^SPGB_[2-9A-HJ-NP-Z]{7}$/;
export const gz = async (u8, how) => new Uint8Array(await new Response(new Blob([u8]).stream().pipeThrough(how)).arrayBuffer());
/** a code from a code, a link or a #hash, any case; "" when there's none (or it has a letter a code never has) */
export function codeOf(text) {
  const m = /SPGB_[A-Z0-9]{7}/i.exec(String(text || ""));
  const c = m ? m[0].toUpperCase() : "";
  return CODE_RE.test(c) ? c : "";
}
/** the long link's song (#song=…), or null */
export function songLinkOf(text) { const m = /#song=([A-Za-z0-9_-]+)/.exec(String(text || "")); return m ? m[1] : null; }

// ------------------------------------------------------------------ the device's memory, kept in this browser
export const b64 = (u8) => SPK.b64of(u8);
/** {load, save} for the sectors under key: load() {offset: bytes} ({} if none or unreadable); save(sectors) true if kept */
export function flashStore(storage, key) {
  return {
    load() {
      try {
        const raw = JSON.parse(storage.getItem(key) || "{}"), out = {};
        for (const [off, s] of Object.entries(raw)) out[off] = SPK.u8of(s);
        return out;
      } catch { return {}; }
    },
    save(sectors) {
      try {
        const raw = {};
        for (const [off, u8] of Object.entries(sectors)) raw[off] = b64(u8);
        storage.setItem(key, JSON.stringify(raw));
        return true;
      } catch { return false; }
    },
  };
}

// ------------------------------------------------------------------ the share package
/** the samples a song plays (mask: bit k = slot k), each cut to its trim; a tape's or a crate's: where it came from */
export function shareSamples(smp, mask, chopsOf) {
  const out = [];
  smp.forEach((s, k) => {
    if (!s || !((mask >>> k) & 1)) return;
    if (s.src) {
      out.push({ k, name: s.name, root: s.root, vol: SPK.volOf(s.vol), chops: chopsOf(s).map((c) => c.slice()), trim: s.trim.slice(), src: { ...s.src }, ...SPK.slotExtras(s) });
      return;
    }
    const [a, b] = s.trim, st = SPK.toStored({ name: s.name, root: s.root, vol: s.vol, chops: chopsOf(s).map(([x, y]) => [x - a, y - a]), pcm: s.pcm.subarray(a, b) });
    out.push({ k, name: st.name, root: st.root, vol: st.vol, chops: st.chops, starts: st.starts, trim: [0, b - a], pcm16: SPK.b64of(new Uint8Array(st.pcm16.buffer)), ...SPK.slotExtras(s) });
  });
  return out;
}
/** the package as the share service keeps it (gzipped JSON) */
export async function sharePackage({ song, samples, pads, polish, firmware }) {
  return gz(new TextEncoder().encode(JSON.stringify({ format: "spgb-share", v: 1, app: "spelunkr-groovebox", firmware, song, samples, pads: pads || null, polish: polish || null })),
            new CompressionStream("gzip"));
}
/** to the share service: {code, bytes, days}; throws with the reason */
export async function shareUpload(api, pkg, f = fetch) {
  const body = await sharePackage(pkg);
  const r = await f(`${api.replace(/\/+$/, "")}/s`, { method: "POST", headers: { "Content-Type": "application/gzip" }, body });
  const j = await r.json().catch(() => ({}));
  if (!r.ok || !CODE_RE.test(j.code || "")) throw new Error(j.error || `the song store said ${r.status}`);
  return { code: j.code, bytes: body.length, days: j.days | 0 };
}
/** a code's package: {song (unpacked), samples, pads, polish}; throws with words a visitor can act on */
export async function fetchCode(api, code, unpackSong, f = fetch) {
  if (!api) throw new Error("song codes aren't set up on this copy of the groovebox");
  const r = await f(`${api.replace(/\/+$/, "")}/s/${code}`);
  if (r.status === 404) {
    const j = await r.json().catch(() => ({}));
    throw new Error(j.expired ? `the code ${code} has expired: codes last a month from when they were shared (the person who shared it can SHARE it again)`
      : `no song with the code ${code}: it may have expired (codes last a month), or check the letters (no 0, O, 1 or I in a code)`);
  }
  if (!r.ok) throw new Error(`the song store said ${r.status}`);
  const j = JSON.parse(new TextDecoder().decode(await gz(new Uint8Array(await r.arrayBuffer()), new DecompressionStream("gzip"))));
  if (j.format !== "spgb-share" || typeof j.song !== "string") throw new Error("that code doesn't hold a groovebox song");
  return { song: await unpackSong(j.song), samples: Array.isArray(j.samples) ? j.samples : [], pads: j.pads || null, polish: j.polish || null };
}
/** a shared sample with its sound (pcm16 base64) as a slot; null for one that only says where it came from */
export function sharedSlot(o, unstored) {
  if (typeof o.pcm16 !== "string") return null;
  const u8 = SPK.u8of(o.pcm16);
  return unstored({ ...o, pcm16: new Int16Array(u8.buffer, 0, u8.length >> 1) });
}

// ------------------------------------------------------------------ the project file (.spgb: project.js signs it)
/** the signed file's text for these sectors, the samples whole: {text, fp} */
export async function projectText({ flash, smp, stored, pads, polish, firmware }) {
  const sectors = {};
  for (const [off, u8] of Object.entries(flash)) sectors[off] = b64(u8);
  const samples = smp.map((s, k) => s && { k, ...stored(s), pcm16: SPK.b64of(new Uint8Array(SPK.toInt16(s.pcm, 0).buffer)) }).filter(Boolean);
  return projSign({ format: PROJ_FORMAT, version: 2, app: "spelunkr-groovebox", firmware, saved: new Date().toISOString(), sectors, samples, pads: pads || null, polish: polish || null });
}
/** a .spgb (or older .phantom) file read and checked: {j, v, sectors, samples}; null when it isn't signed and
 *  askUnsigned(name) says no; throws with the reason */
export async function projectRead(file, askUnsigned) {
  if (file.size > PROJ_MAX) throw new Error("it's far bigger than a groovebox project file");
  let j;
  try { j = JSON.parse(await file.text()); } catch { throw new Error("not a groovebox project file"); }
  const v = await projVerify(j);
  if (v.state === "bad") throw new Error("it was changed after it was saved (its signature doesn't match), so it may not be what its maker saved");
  const { sectors, samples } = projChecked(j);
  if (v.state === "none" && !askUnsigned(file.name)) return null;
  return { j, v, sectors, samples };
}
/** the project's samples as the eight slots (a slot it has none for: empty); null if it carries no samples list */
export function projectSlots(samples, unstored) {
  if (!Array.isArray(samples)) return null;
  const out = Array(SPK.NSLOT).fill(null);
  for (const o of samples) if (o && o.k >= 0 && o.k < SPK.NSLOT) out[o.k] = sharedSlot(o, unstored);
  return out;
}
/** what an opened project says about who signed it */
export const signedBy = (v) => (v.state === "mine" ? " Signed by you (this browser)." : v.state === "theirs" ? ` Signed by another groovebox (key ${v.fp}): unchanged since it was saved there.` : "");
export const unsignedAsk = (name) => `${name} isn't signed: it was saved before files were signed, or made somewhere else. Open it anyway? It replaces what's here.`;
