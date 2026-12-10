# B SIDE SPLIT: two lines on one channel (plan, not built)

**Pinned for the PATCH-8 CFW** (Ed, Dec 9 2026: "could be really cool feature for some weird modular tunes"). Not for
the web groovebox or the FM-1 for now.

Ed, Dec 9 2026: "could we possibly assign a-side and b-side to two separate midi tracks? like, bohemian rhapsody has a
split guitar line." Then: "Store that for later, could the same plan work for the actual FM-1?"

## Today

B SIDE (core.h `bside_t` / `bsr_t`, voice.c) is a **layer**: a second sound on the same notes. Every note of the
channel's steps plays on A and on B (B with its own transpose, level, pan). Nothing on a step says which side a note
belongs to, so two different lines can't be split across A and B.

## The plan: SPLIT, a third B SIDE mode beside ON and OFF

- **Each note picks its side.** A step's up-to-4 notes each get a side bit (A or B).
  - **Storage:** every bit of a stored step is already in use (project.c's pack: notes and nudge, n/time/flags,
    velocity and ratchet, the drum-lane `hit` byte that synth channels use too, `acc`, probability and ratchet).
    So this needs **a new per-step field** (4 bits: one per note slot) and **a project format bump**.
  - **Compatibility:** older songs load (the side bits come up as A). A song holding split notes is refused by older
    firmware, the way 1.5.5's conditions were. Check the extra ~64 bytes per synth track per pattern fits the fixed
    bank / project slots (song_bank.c, storage.c) before settling the layout.
- **Engine (voice.c):** in SPLIT, a note sounds only on its side (A's voices 0..3, B's 4..7 as now). Cheaper than the
  layer: each note sounds once, not twice.
- **Web, IMPORT MIDI:** the channel picker offers "KEYS · B side", "BASS · B side", "MELODY · B side". Two parts can share
  a channel, one on A, one on B. Probably raise the 4-part cap to 6. PREVIEW plays it as it would import. The 4 notes a
  step limit is shared by both sides: fine for two single-note lines, tight for two chordal parts.
- **Web, Studio:** the piano roll draws B notes in a second colour, with a way to flip a note's side. Classic marks them.
- **FM-1:**
  - **Voices:** same budget, each note once. Two single-note lines on one channel cost the same as one line with B
    SIDE layered today.
  - **CPU:** nothing new runs; B's engine already runs while B SIDE is on.
  - **Live:** give B its own MIDI channel beside the channel's `mch` (two keyboards, or two DAW tracks, record into A
    and B of one channel). Hold B SIDE while playing the keys to record onto B.
  - **Editing:** hold B SIDE + tap a step's note to flip its side. The tracker marks B notes (a small "b" in the note
    column).
  - **Import:** the FM-1 has no MIDI-file import. A song imported on the web and sent to the device keeps its sides.
- **Rejected:** a pitch split (notes above a set point go to B). It's simpler but breaks whenever the two lines cross,
  which harmony guitars often do.
- **Tests:**
  - **Storage:** save, load, share and UNDO keep the sides.
  - **Compatibility:** an old song loads as all-A.
  - **Voices:** SPLIT sounds each note once, on its side.
  - **Import:** IMPORT MIDI onto A and B of one channel.
  - **Web pages:** both pages show the sides.
  - **FM-1:** the firmware tests (tests/run_rondo.sh).
