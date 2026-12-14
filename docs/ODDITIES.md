# Oddities found while testing (Dec 14)

Things that looked off while moving the pages' copied code into shared modules. Not fixed yet: Ed's call, before the
next push ("we'll scoop those up after this batch").

1. **Random song leaves part of the song at zero until it's reloaded.** Both layouts. Right after FILE ▸ Random song,
   SHARE packs about 17 bytes of the song's first block (around byte 1380-1395, plus byte 8) as zeros; save the song
   and open it again and the same bytes come back set (65, 65, 133, 64, 3, ...). The saved memory itself is the same,
   so something the engine fills in when it loads a song isn't filled in by the random song. Not yet known what those
   bytes are or whether you'd hear it. (Found by share_checks.mjs, comparing the two layouts' share packages.)

2. **A sample's name can end in a space.** LOAD A FILE takes the file's name, capitals only, 8 letters: "my loop C3.wav"
   becomes `MY LOOP ` (the space is kept because the name is cut to 8 after it's trimmed). Both layouts. Harmless, but
   it shows as a gap in the slot list. (sampler_test.mjs)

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
