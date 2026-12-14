# Oddities found while testing (Dec 14)

Things that looked off while moving the pages' copied code into shared modules ("we'll scoop those up after this
batch"). Each says what came of it.

1. **Random song leaves part of the song at zero until it's reloaded.** Both layouts. Right after FILE ▸ Random song,
   SHARE packs about 17 bytes of the song's first block (around byte 1380-1395, plus byte 8) as zeros; save the song
   and open it again and the same bytes come back set (65, 65, 133, 64, 3, ...). The saved memory itself is the same,
   so something the engine fills in when it loads a song isn't filled in by the random song. (Found by share_checks.mjs,
   comparing the two layouts' share packages.)
   **Looked into: harmless, left as it is.** Those bytes are the B SIDE slots of KEYS, BASS and MELODY. RANDOM (and NEW
   with its sounds) clears them to zeros (boot_song.c rs_sound_of, project.c); loading a song fits every value into its
   range (project.c, the B sides' param_fit), so zeros come back as each value's lowest. Either way the slot is "never
   set" (on = 0), and turning B SIDE on copies the channel's own sound into it first (ui.c b_set), so it sounds the same
   whichever way the song came. Only the bytes a share packs differ, until the song is saved and opened again.

2. **A sample's name can end in a space.** LOAD A FILE takes the file's name, capitals only, 8 letters: "my loop C3.wav"
   becomes `MY LOOP ` (the space is kept because the name is cut to 8 after it's trimmed). Both layouts. Harmless, but
   it shows as a gap in the slot list. (sampler_test.mjs)
   **Fixed:** the name is trimmed again after the cut (spk_sampler.js take, and RESAMPLE's name in spk_samples.js);
   sampler_test checks it. A name typed into the SAMPLER's name box is left as typed.

## Fixed along the way (the two copies had drifted; the shared one keeps the better)

- The Studio accepted song codes with letters a code never has (0, O, 1, I); Classic didn't. (spk_share.js)
- The Studio didn't check a tape's or crate's source when it opened a project; Classic did. (spk_share.js)
- The Studio read a sound file of any size whole (Classic refuses one past 256 MB, with a message). (spk_sampler.js)
- The Studio's DIG A TAPE built the tape's source without checking it; Classic checked it. It also didn't say where
  in the tape the clip came from; now it does, as Classic. (spk_sampler.js)

## Also noticed

3. **`menu_checks.mjs` isn't run by CI, and fails in Firefox.** It checks every drop-down and pop-up on both pages with
   real clicks, in every skin, in Chromium and Firefox. Chromium passes all of it (with this batch's changes). In
   Firefox it stops at the first menu: a drop-down (`<select>`) inside one of the header's menus never becomes
   clickable ("element is not visible"). The version live now (`6d9a02e`) does the same, so it's older than this
   batch. Worth a look alongside the Firefox start-up freeze on the Linux laptop. `web/test_backup.mjs` isn't in CI
   either, but it's for the FM-1 backup (set aside).
   **Found and fixed:** it was Classic's MIDI menu. In Firefox, the Escape that shuts a drop-down's open list (PLAYS:
   the picked track / by channel) also reached the menu, which closed on any Escape; Chromium's list keeps that Escape
   to itself. Classic's menus now let an Escape from a drop-down be, as the Studio's do. Then, on a phone in Firefox,
   the test looked for ACCOMPANIMENT's MAKE IT without scrolling to it (Firefox draws that pop-up about 130 px taller,
   so the button is below its fold); the test now scrolls to it first, as a person does. menu_checks.mjs now passes in
   Firefox and Chromium, desktop and phone. Still not in CI: it takes about 15 minutes for both browsers, and CI
   installs only Chromium. Ed's call whether to add the Chromium half (about 8 minutes).
