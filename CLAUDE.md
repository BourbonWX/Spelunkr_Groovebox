# Working on the Spelunkr Groovebox

Notes for whoever works on this repository (people or Claude sessions). Rebuilt Dec 11 2026; the earlier copy was
never committed. `tools/make_emu_site.sh` leaves this file out of the site's source tarball.

## What it is

The Spelunkr Groovebox (spgb.app): a browser groovebox for the spelunkr.tv channel. The engine is FM-1 groovebox
firmware in C (Felucca 1.6.1 -> Dungeon Tracker 1.5 -> Phantom Tracker 0.10.5 -> here), compiled to WebAssembly and
run in an AudioWorklet. GPL-3.0-only; new files carry the SPDX header. Version: `FELUCCA_VERSION` in
`firmware/src/felucca.c`.

## Where things are

- `firmware/src/`: the engine (sequencer, voices, engines, FX, projects). `firmware/hal`, `loader`, `ota*`, `usb.c`:
  FM-1 hardware only.
- `web/emu/felucca_web.c`: the firmware wrapped for the browser (the `web_*` exports).
- Three pages, all on the same wasm and the same shared scripts (`worklet.js`, `bounce.js`, `project.js`,
  `midifile.js`, `spk_samples.js`, `spk_controllers.js`, `crash.js`, and the `spk_*.js` modules below):
  - `web/emu/index.html`: Classic (the root; its first script sends visitors to welcome/ or studio/).
  - `web/emu/studio.html`: the Studio (/studio/), the default layout. Its themes and skins come from index.html's
    CSS through `tools/studio_css.py`.
  - `web/emu/welcome.html`: the first visit (/welcome/).
  Until Dec 14 much of the pages' own JavaScript (saving, sharing, samples, MIDI, the song generator, DIG A TAPE /
  CRATE) was copied in both index.html and studio.html. A change to what's still copied has to be made in both, and
  checked in both; a change to a shared module is checked in both too.
  Ed (Dec 13): "one main underlying Groovebox and then classic and studio reference the same underlying code". So that
  logic moves into shared modules one area at a time, each page keeping only its drawing and buttons: MIDI LEARN is
  the first (`spk_learn.js`: the engine; each page passes its own adapter), then SAVE and SHARE (`spk_share.js`: song
  codes, the share package, the browser's copy of the memory, the .spgb file; `share_checks.mjs` opens each layout's
  file in the other), then MY SAMPLES (`spk_sampler.js`: the slots, LOAD A FILE, DIG A TAPE / CRATE), ACCOMPANIMENT
  (`spk_gen.js`: the dialog, the dice and their memory; `gen_checks.mjs`), MIDI IN (`spk_midi.js`: access, inputs,
  where a message goes) and starting the engine (`spk_engine.js`: the wasm, the worklet node, the watchdog).
  What's left copied is mostly each page's own drawing; `docs/ODDITIES.md` lists what looked off on the way.
  POLISH and VAPOR stay separate in each page on purpose (Ed, Dec 14: "keep polish and vapor separated for future
  reference"): don't merge them into a shared module.
- `share-worker/`: the share-code service (Cloudflare Worker + R2). `app-worker/`: spgb.app's static hosting.
- `reaper/`: the Spelunkr Lofi Suite for Reaper.
- Docs: `docs/GROOVEBOX-GUIDE.md` (guide.html), `PHANTOM-COSMONAUT.md` (manual.html),
  `docs/TERMS-AND-PRIVACY.md` (terms.html). Keep the guide and terms in step with what the pages do.

## Build and test (Linux, as CI does)

Needs clang + lld, Python 3 with numpy scipy pillow markdown fonttools, Node 22, and wasi-sdk 25's sysroot and
builtins (`WASI_SYSROOT`, `WASI_RT`; see `.github/workflows/checks.yml` for the download).

```sh
python3 -c "import sys; sys.path.insert(0, 'tools'); import build; build.generate()"   # build/gen, first
NOCOST=1 sh tests/run_rondo.sh                       # host tests (engines, sequencer, songs)
sh tools/build_emu_clang.sh                          # build/emu: felucca.wasm, felucca-simd.wasm, the pages
for t in emu_test studio_test studio_page_test lead_test gen_test jam_test polish_test bank_undo_test spk_user_test \
         spk_audition midi_test crash_check controllers_test voices_test share_test sampler_test modules_test; do node web/emu/$t.mjs build/emu/felucca.wasm; done
node web/test_web.mjs
(cd build/emu && python3 -m http.server 8097 &)      # then, with Playwright's chromium:
node web/emu/page_checks.mjs http://127.0.0.1:8097/
node web/emu/studio_flow_checks.mjs http://127.0.0.1:8097/
node web/emu/welcome_checks.mjs http://127.0.0.1:8097/
node web/emu/classic_undo_checks.mjs http://127.0.0.1:8097/
node web/emu/learn_checks.mjs http://127.0.0.1:8097/
node web/emu/share_checks.mjs http://127.0.0.1:8097/
node web/emu/gen_checks.mjs http://127.0.0.1:8097/
sh tools/make_emu_site.sh                            # the whole site: build/spelunkr-groovebox-web
```

A new test goes into `checks.yml` too, or CI never runs it. `tests/run_tests.sh` is Felucca's full suite and needs
the JieLi SDK; the web work doesn't.

## Deploying

Work lands on `main`. The Checks workflow runs on every push; the Pages workflow (`pages.yml`) deploys to spgb.app and
to GitHub Pages (bourbonwx.github.io/Spelunkr_Groovebox) only once Checks has passed for that commit. Both copies
stay live on purpose: each keeps its own visitors' saves (browser storage is per site), so never redirect one to the
other.

## How Ed likes to work

- Ask before building something he hasn't asked for; plans he wants kept go in `docs/` (e.g. `BSIDE-SPLIT-PLAN.md`).
- Commit messages: a title `Area: what changed`, then short lines on what and why, quoting Ed where it helps, and the
  tests that check it.
- Classic stays long term, next to the Studio.
- Set aside for now: the Spelunkr Box hardware (the `?box` view; its Pi and Pico code isn't here) and the FM-1 /
  PATCH-8 firmware builds.
