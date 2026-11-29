# Spelunkr Lofi Suite for Reaper

The Spelunkr Groovebox's mastering chain as a Reaper action: select audio items, run **Spelunkr Lofi Suite**, and each
one comes back on a new track under its own, through:

1. **POLISH**: the 3-band EQ and the exciter (AIR, SHINE, WARM, BASS), with a peak limiter after them;
2. then the tape: either the **FOSTEX X-28** at REAL SPEED, SLOW or SLOWER (measured from a real X-28: its tone, flutter, tape
   squeeze, hiss and hum, BOLBY NR, TRIM and the deck's EQ LO / HI knobs), or **DIGITAL VAPOR** (SLOWED, WOW, VINYL,
   CRUSH).

It's the same engine as the Web App, so it sounds the same as the site. On `slow` and `slower` the tape plays slower, like the
real deck, so the new item comes out longer and lower (`real` keeps its length and pitch). Your original items aren't touched, so you can A/B them or undo the whole
thing with Ctrl+Z.

## Install

1. In Reaper: **Options > Show REAPER resource path in explorer/finder**. Open the **Scripts** folder there.
2. Put the whole **Spelunkr Lofi Suite** folder from this zip inside Scripts, so the `.lua` file and `spelunkr-lofi`
   (Windows: `spelunkr-lofi.exe`) sit next to each other.
   - Windows: before unzipping, right-click the zip > Properties > tick **Unblock** if it's there, so Windows doesn't
     hold the program back.
   - Linux: the script makes the program executable itself; if not, run `chmod +x spelunkr-lofi` in that folder.
3. **Actions > Show action list > New action > Load ReaScript...** and pick `Spelunkr Lofi Suite.lua`.
4. Optional: right-click a toolbar > **Customize toolbar > Add**, find "Spelunkr Lofi Suite", give it a button.

## Use

Select one or more audio items and run the action. A window asks for the settings (it remembers your last ones):

| Setting | Values |
|---|---|
| Tape | `slow`, `slower` (the X-28 slowed down), `real` (the X-28 at the speed it recorded: its tone and flutter, the length and pitch kept), or `clean` (DIGITAL VAPOR's amounts, or POLISH alone if they're all 0) |
| X-28 EQ LO / HI | the knob's o'clock position, 7 to 5 (`12` = flat, `2`, `2:30`, `9` ...) |
| X-28 TRIM | 0 to 18 dB into the tape (12 is the level the measured tape was recorded at). Any clip is first brought to the level the Groovebox's own mixes hit the tape at, so TRIM means the same on a quiet demo and a loud master; the result comes back as loud as the clip went in |
| X-28 BOLBY NR | `on` (half the hiss) or `off` |
| DIGITAL SLOWED / WOW / VINYL / CRUSH | 0 to 127 each, used when Tape is `clean` |
| POLISH EQ LOW / MID / HIGH | -12 to 12 dB (all 0: the EQ is off). MID AT 250, 700, 1500 or 3500 Hz |
| POLISH EXCITE | `off`, `air`, `shine`, `warm`, `bass`, and its AMOUNT 0 to 127 |

The new files go in the project's media folder, named after the item and the settings ("Mare Seis - X-28 SLOW ...").
The item is read as it plays from its take (source, offset, rate, take FX) at 44.1 kHz; the result is 32-bit float.

## From the command line

`spelunkr-lofi IN.wav OUT.wav [options]` runs the same chain on any WAV (16/24/32-bit, float, mono or stereo, any rate).
The options are listed at the top of `lofi_cli.c` in the source.

Source and license (GPL-3.0): https://github.com/BourbonWX/Spelunkr_Groovebox (the `reaper` folder).
