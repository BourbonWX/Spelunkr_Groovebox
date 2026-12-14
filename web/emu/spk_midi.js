// SPDX-License-Identifier: GPL-3.0-only
// MIDI IN, both layouts' (Ed, Dec 13: "one main underlying Groovebox and then classic and studio reference the same
// underlying code"): asking the browser for MIDI and saying what's going on (no MIDI here, waiting, not allowed, no
// keyboard), binding every input as they come and go, and where a message goes: MIDI LEARN first (being learned, or a
// learned control's), then YOUR CONTROLLER (spk_controllers.js), then LEAD when it's picked, then the engine. Each page
// keeps its MIDI button and menu (show) and its own sends. Before Dec 14 index.html and studio.html each had a copy
import { midiDevices, NO_KEYBOARD_TIP } from "./spk_controllers.js";

/** a channel message ([status, data1, data2]), or null for anything else (system messages, clock, sysex) */
export function channelMsg(d) { return d && d.length >= 2 && d[0] >= 0x80 && d[0] < 0xF0 ? [d[0], d[1], d[2] || 0] : null; }

/** where a channel message goes; r: {learn (spk_learn), ctl (spk_controllers), lead() (LEAD picked and the keys play
 *  it), send(msg), hit() (a note: the button lights)}. Returns what took it: "learn" "ctl" "lead" "device" or null */
export function routeMidi(d, r) {
  const m = channelMsg(d);
  if (!m) return null;
  if (r.learn && r.learn.midi(m)) return "learn";
  if (r.ctl && r.ctl.handle(m)) return "ctl";
  const st = m[0] & 0xF0, note = st === 0x90 || st === 0x80;
  if (note && r.lead && r.lead()) {                   // (Dec 9, Ed: "on the jam track I can't play the lead with the midi")
    r.send({ type: "leadnote", note: m[1], vel: st === 0x90 ? m[2] : 0 });
    if (st === 0x90 && m[2] && r.hit) r.hit();
    return "lead";
  }
  r.send({ type: "midi", data: m });
  if (st === 0x90 && m[2] && r.hit) r.hit();
  return "device";
}

export const MIDI_WORDS = {
  none: ["NO MIDI HERE", "This browser has no MIDI for web pages (Safari, and every browser on an iPhone or iPad). Chrome, Edge, Firefox or Brave on a computer have it."],
  wait: ["WAITING: ALLOW MIDI", "The browser is asking whether this page may use MIDI: a pop-up, or a small icon at the right of the address bar. Allow it (MIDI devices), then reload."],
  firefox: "Firefox asks to add a small 'site permission' add-on for MIDI: click ALLOW MIDI and accept it (it's from Firefox itself). Turned it down before? Click the icon left of the address, clear the MIDI permission, reload.",
  other: "Click ALLOW MIDI and say yes when the browser asks. Said no before? Click the icon left of the address, allow MIDI, reload.",
  nokbd: ["NO KEYBOARD", "MIDI is allowed, but " + NO_KEYBOARD_TIP],
};

/** {on(asked), bind(), access()}. o: {show(text, cls ("ok" | "warn"), tip), ports(names) (YOUR CONTROLLER's), message(d)
 *  (each input's), connected(dv) (the tip once a device is there: midiDevices' {names, text}), nav (navigator)} */
export function makeMidiIn(o) {
  const nav = o.nav || navigator;
  let acc = null;
  function bind() {
    if (!acc) return;
    const ins = [...acc.inputs.values()].filter((i) => i.state !== "disconnected"), names = ins.map((i) => i.name || "");
    if (o.ports) o.ports(names);
    for (const input of ins) input.onmidimessage = (e) => o.message(e.data);
    const dv = midiDevices(names);                    // (one device's ports one; Linux's Midi Through none)
    if (dv.names.length) o.show(dv.text, "ok", o.connected(dv));
    else o.show(MIDI_WORDS.nokbd[0], "warn", MIDI_WORDS.nokbd[1]);
    return dv;
  }
  async function on(asked) {
    if (!nav.requestMIDIAccess) { o.show(MIDI_WORDS.none[0], "warn", MIDI_WORDS.none[1]); return false; }
    const waitT = setTimeout(() => { if (!acc) o.show(MIDI_WORDS.wait[0], "warn", MIDI_WORDS.wait[1]); }, 900);
    try {
      acc = await nav.requestMIDIAccess();
      clearTimeout(waitT);
      acc.onstatechange = bind;
      bind();
      return true;
    } catch {
      clearTimeout(waitT);
      acc = null;
      o.show("ALLOW MIDI", "warn", (asked ? "MIDI wasn't allowed. " : "") + (/Firefox\//.test(nav.userAgent || "") ? MIDI_WORDS.firefox : MIDI_WORDS.other));
      return false;
    }
  }
  return { on, bind, access: () => acc };
}
