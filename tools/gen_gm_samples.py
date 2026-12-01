#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Spelunkr Groovebox: the GM engine's sounds, from FluidR3 GM (Frank Wen, MIT: LICENSES/MIT-FLUIDR3.txt).

Ed, Nov 30 2026: "Can we make an engine of just fluid R3 sounds?" (the cheesy General MIDI sounds, free to use).

  gen_gm_samples.py --prepare FluidR3_GM.sf2
      makes assets/samples-gm/ once: a folder a GM program (000 .. 127) of mono WAVs and gm.json (names, zones, roots,
      loops, each zone's rate, the envelope), and the GM KIT's eight hits into assets/samples-spk/kits/GM KIT (the KIT
      engine's sampled sets: spk.json gets the kit appended). The SoundFont is Debian / Ubuntu's fluid-soundfont-gm.

Each program keeps what velocity 100 plays, at most MAXZ zones (MAXZ_KEYS for the pianos) (spread over its samples' roots), 22.05 kHz:
  - a loop of Fluid's own that ends early enough: kept exactly (the whole is resampled by N / L so the loop is N whole
    samples long; that zone's rate is the source's x N / L, so the pitch stays exact),
  - a loop that ends late: a loop of our own, whole periods of the root, crossfaded (gen_spk_samples.find_loop's way),
  - no loop: kept for ONE seconds, faded out.
tools/gen_spk_samples.py puts them in felucca_samples.h after SAMPLE's sets (SMP_GM0, SMP_NGM: eng_gm.c)."""
import json
import math
import sys
import wave
from fractions import Fraction
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sf2read import SF2  # noqa: E402

SRC = Path(__file__).resolve().parents[1]
PREP = SRC / "assets" / "samples-gm"
SPK = SRC / "assets" / "samples-spk"
TR = 22050
MAXZ = 4
MAXZ_KEYS = 6                    # .. the pianos and EPs (0..7): a piano stretched an octave and more sounds it
LOOP_CAP = 0.8                   # s: a loop of Fluid's ending later than this gets one of our own
ONE = 1.1                        # s: a one-shot's length
ONE_LONG = 1.5                   # .. pianos, mallets, guitars, harps, bells (their decay is the sound)

# name (a preset: 12 at most), short (the SET's value: 7 at most), category letter (category.c), mono
GM = [
    ("GRAND PIANO", "GRAND", "K"), ("BRIGHT PIANO", "BRIGHT", "K"), ("ELEC GRAND", "E.GRAND", "K"),
    ("HONKY-TONK", "HONKY", "K"), ("TINE EP", "TINE EP", "K"), ("FM EP", "FM EP", "K"), ("HARPSICHORD", "HARPSI", "K"),
    ("CLAVINET", "CLAV", "K"),
    ("CELESTA", "CELESTA", "U"), ("GLOCKENSPIEL", "GLOCK", "U"), ("MUSIC BOX", "MUSICBX", "U"), ("VIBRAPHONE", "VIBES", "U"),
    ("MARIMBA", "MARIMBA", "U"), ("XYLOPHONE", "XYLO", "U"), ("TUBULAR BELL", "TUBULAR", "U"), ("DULCIMER", "DULCIMR", "U"),
    ("DRAWBAR ORG", "DRAWBAR", "K"), ("PERC ORGAN", "PRC ORG", "K"), ("ROCK ORGAN", "ROCKORG", "K"),
    ("CHURCH ORGAN", "CHURCH", "P"), ("REED ORGAN", "REEDORG", "K"), ("ACCORDION", "ACCORD", "K"),
    ("HARMONICA", "HARMNCA", "L"), ("BANDONEON", "BANDNEO", "K"),
    ("NYLON GUITAR", "NYLON", "U"), ("STEEL GUITAR", "STEEL", "U"), ("JAZZ GUITAR", "JAZZ GT", "U"),
    ("CLEAN GUITAR", "CLEAN", "U"), ("MUTED GUITAR", "MUTED", "U"), ("OVERDRIVE GT", "OVERDRV", "L"),
    ("DIST GUITAR", "DIST GT", "L"), ("GT HARMONICS", "GT HARM", "U"),
    ("ACOUSTIC BAS", "AC BASS", "B"), ("FINGER BASS", "FINGER", "B"), ("PICK BASS", "PICK BS", "B"),
    ("FRETLESS", "FRETLES", "B"), ("SLAP BASS 1", "SLAP 1", "B"), ("SLAP BASS 2", "SLAP 2", "B"),
    ("SYNTH BASS 1", "SYNBS 1", "B"), ("SYNTH BASS 2", "SYNBS 2", "B"),
    ("VIOLIN", "VIOLIN", "L"), ("VIOLA", "VIOLA", "L"), ("CELLO", "CELLO", "L"), ("CONTRABASS", "CONTRA", "B"),
    ("TREM STRINGS", "TREMOLO", "P"), ("PIZZICATO", "PIZZ", "U"), ("HARP", "HARP", "U"), ("TIMPANI", "TIMPANI", "O"),
    ("STRINGS", "STRINGS", "P"), ("SLOW STRINGS", "SLOWSTR", "P"), ("SYN STRINGS1", "SYNSTR1", "P"),
    ("SYN STRINGS2", "SYNSTR2", "P"), ("CHOIR AAHS", "AAHS", "P"), ("VOICE OOHS", "OOHS", "P"),
    ("SYNTH VOICE", "SYNVOX", "P"), ("ORCH HIT", "ORCHHIT", "U"),
    ("TRUMPET", "TRUMPET", "L"), ("TROMBONE", "TROMBNE", "L"), ("TUBA", "TUBA", "B"), ("MUTED TRUMPT", "MUTE TP", "L"),
    ("FRENCH HORN", "HORN", "L"), ("BRASS SECT", "BRASS", "K"), ("SYN BRASS 1", "SYNBR 1", "K"),
    ("SYN BRASS 2", "SYNBR 2", "K"),
    ("SOPRANO SAX", "SOP SAX", "L"), ("ALTO SAX", "ALT SAX", "L"), ("TENOR SAX", "TEN SAX", "L"),
    ("BARI SAX", "BAR SAX", "L"), ("OBOE", "OBOE", "L"), ("ENGLISH HORN", "ENG HRN", "L"), ("BASSOON", "BASSOON", "L"),
    ("CLARINET", "CLARNET", "L"),
    ("PICCOLO", "PICCOLO", "L"), ("FLUTE", "FLUTE", "L"), ("RECORDER", "RECORDR", "L"), ("PAN FLUTE", "PANFLUT", "L"),
    ("BOTTLE BLOW", "BOTTLE", "L"), ("SHAKUHACHI", "SHAKU", "L"), ("WHISTLE", "WHISTLE", "L"), ("OCARINA", "OCARINA", "L"),
    ("SQUARE LEAD", "SQUARE", "L"), ("SAW LEAD", "SAW", "L"), ("CALLIOPE", "CALIOPE", "L"), ("CHIFF LEAD", "CHIFF", "L"),
    ("CHARANG", "CHARANG", "L"), ("VOICE LEAD", "VOX LD", "L"), ("FIFTHS LEAD", "FIFTHS", "L"),
    ("BASS + LEAD", "BAS+LD", "L"),
    ("NEW AGE PAD", "NEW AGE", "P"), ("WARM PAD", "WARM", "P"), ("POLYSYNTH", "POLYSYN", "P"), ("CHOIR PAD", "CHOIR", "P"),
    ("BOWED PAD", "BOWED", "P"), ("METAL PAD", "METAL", "P"), ("HALO PAD", "HALO", "P"), ("SWEEP PAD", "SWEEP", "P"),
    ("ICE RAIN", "ICERAIN", "F"), ("SOUNDTRACK", "SNDTRCK", "P"), ("CRYSTAL", "CRYSTAL", "U"),
    ("ATMOSPHERE", "ATMOS", "P"), ("BRIGHTNESS", "BRT PAD", "P"), ("GOBLINS", "GOBLINS", "F"), ("ECHO DROPS", "ECHODRP", "F"),
    ("STAR THEME", "STARTHM", "P"),
    ("SITAR", "SITAR", "U"), ("BANJO", "BANJO", "U"), ("SHAMISEN", "SHAMISN", "U"), ("KOTO", "KOTO", "U"),
    ("KALIMBA", "KALIMBA", "U"), ("BAGPIPE", "BAGPIPE", "L"), ("FIDDLE", "FIDDLE", "L"), ("SHANAI", "SHANAI", "L"),
    ("TINKLE BELL", "TINKLE", "U"), ("AGOGO", "AGOGO", "O"), ("STEEL DRUMS", "STEELDR", "U"), ("WOODBLOCK", "WOODBLK", "O"),
    ("TAIKO DRUM", "TAIKO", "O"), ("MELODIC TOM", "MEL TOM", "O"), ("SYNTH DRUM", "SYNDRUM", "O"),
    ("REVERSE CYM", "REV CYM", "F"),
    ("FRET NOISE", "FRETNSE", "F"), ("BREATH", "BREATH", "F"), ("SEASHORE", "SEASHOR", "F"), ("BIRD TWEET", "BIRDS", "F"),
    ("TELEPHONE", "PHONE", "F"), ("HELICOPTER", "HELICOP", "F"), ("APPLAUSE", "APPLAUS", "F"), ("GUNSHOT", "GUNSHOT", "F"),
]
assert len(GM) == 128 and all(len(n) <= 12 and len(s) <= 7 for n, s, _ in GM)
assert len({s for _, s, _ in GM}) == 128
TRIM = {50: 0.85, 51: 0.85, 98: 0.85}   # (in phase across a chord: tests/engines_test.c gm()'s chord went over)
LONG = set(range(0, 16)) | set(range(24, 32)) | {45, 46, 47, 104, 105, 106, 107, 108, 112, 114}

# the GM KIT's rows (BD SD CP CH OH TM RS CB): the GM drum map's notes
KIT_ROWS = [36, 38, 39, 42, 46, 45, 37, 56]
KIT_CAP = [0.9, 0.55, 0.6, 0.2, 0.8, 0.8, 0.3, 0.5]
KIT_GAIN = [1.0, 0.92, 0.8, 0.6, 0.6, 0.86, 0.72, 0.7]   # (gen_spk_samples.py ROW_GAIN: the kits' balance)

TIME_MS_X10 = None


def time_table():
    import re
    t = (SRC / "build" / "gen" / "felucca_tables.h").read_text()
    m = re.search(r"TIME_MS_X10\[128\] = \{([^}]*)\}", t)
    return [int(v) for v in m.group(1).replace("\n", " ").split(",") if v.strip()]


def t_val(sec):
    """the ATK / DEC / REL value nearest sec (params.c F_TIME's table)"""
    ms10 = sec * 10000
    return min(range(128), key=lambda v: abs(math.log((TIME_MS_X10[v] + 1) / (ms10 + 1))))


def lowpass(x, fc_cents, sr):
    hz = 8.176 * 2 ** (fc_cents / 1200)
    if hz >= min(10000, sr * 0.45):
        return x
    b, a = signal.butter(2, hz / (sr / 2))
    return signal.lfilter(b, a, x)


def resample(x, ratio):
    fr = Fraction(ratio).limit_denominator(4000)
    return signal.resample_poly(x, fr.numerator, fr.denominator, window=("kaiser", 8.0)), float(fr)


def periods_loop(y, f0, a, b, sr):
    """a loop of our own in y (at sr) from about a to b s, whole periods of f0, crossfaded -> (y, ls, le)"""
    P = sr / f0
    ls = int(a * sr)
    m = max(1, round((b - a) * sr / P))
    W = int(max(3 * P, 128))
    ref = y[ls - W:ls]
    best, le = -2.0, ls + int(m * P)
    for c in range(ls + int(m * P) - int(P), ls + int(m * P) + int(P) + 1):
        if c + 1 > len(y):
            break
        seg = y[c - W + 1:c + 1]
        r = float(np.dot(seg, ref) / (np.linalg.norm(seg) * np.linalg.norm(ref) + 1e-12))
        if r > best:
            best, le = r, c
    X = min(int(0.06 * sr), le - ls - 1, ls)
    out = y[:le + 1].copy()
    w = np.linspace(0, 1, X)
    out[le - X + 1:le + 1] = out[le - X + 1:le + 1] * (1 - w) + y[ls - X:ls] * w
    return out, ls, le


def zone_audio(sf, z, one):
    """one zone -> (float samples, rate Hz, ls, le, looped)"""
    sr = z["rate"]
    d = sf.smpl[z["start"]:z["end"]].astype(float) / 32768.0
    d = lowpass(d, z["fc"], sr)
    ls, le = z["ls"] - z["start"], z["le"] - z["start"]
    if z["loop"] and 0 < ls < le <= len(d):
        L = le - ls
        if le <= LOOP_CAP * sr:                       # Fluid's own loop: exact
            N = max(8, round(L * TR / sr))
            reps = max(4, math.ceil((max(64, 2 * N) + 64) / N) + 4)
            x = np.concatenate([d[:ls], np.tile(d[ls:le], reps)])
            fr = Fraction(N, L)
            y = signal.resample_poly(x, fr.numerator, fr.denominator, window=("kaiser", 8.0))
            nls = math.ceil(ls * N / L) + max(2 * N, 64)
            nls = nls + (-(nls - math.ceil(ls * N / L))) % N        # a whole number of periods into the loop
            nle = nls + N - 1
            assert nle + 1 <= len(y), (nle, len(y))
            return y[:nle + 1], sr * N / L, nls, nle, True
        y, r = resample(d[:int((LOOP_CAP + 0.4) * sr)], TR / sr)  # a loop of our own
        rate = sr * r
        f0 = 440 * 2 ** ((z["root"] - 69) / 12)
        a, b = LOOP_CAP * 0.45, LOOP_CAP
        if len(y) < b * rate + 2 * rate / f0:
            b = len(y) / rate - 2 / f0
            a = b * 0.55
        y, nls, nle = periods_loop(y, f0, a, b, rate)
        return y, rate, nls, nle, True
    y, r = resample(d[:int(one * sr)], TR / sr)
    rate = sr * r
    n = len(y)
    f = min(int(0.3 * n), int(0.35 * rate))
    if n >= int(one * rate) - 2 and f > 0:
        y[n - f:] *= np.cos(np.linspace(0, np.pi / 2, f)) ** 2
    return y, rate, n, n, False


def write_wav(path, x, rate):
    q = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(int(round(rate)))
        w.writeframes(q.tobytes())


def pick_zones(keymap, maxz=MAXZ):
    u = {}
    for k, z in enumerate(keymap):
        if z:
            u.setdefault(z["sample"], (k, z))
    zs = sorted(u.values(), key=lambda kz: kz[1]["root"])
    if len(zs) > maxz:
        zs = [zs[round(j * (len(zs) - 1) / (maxz - 1))] for j in range(maxz)]
    return [z for _, z in zs]


def env_of(z, cat):
    atk, hold, dec, sus_db, rel = z["env"]
    sus = 0 if sus_db >= 96 else min(127, round(127 * 10 ** (-max(sus_db, 0.0) / 20)))
    d = t_val(min(dec * 0.35 + hold, 8.0)) if sus < 127 else 127
    return [t_val(min(atk, 3.0)), d, sus, t_val(min(max(rel * 0.5, 0.03), 1.2))]


def prepare(sf2):
    global TIME_MS_X10
    TIME_MS_X10 = time_table()
    sf = SF2(sf2)
    sets = []
    total = 0
    for prog in range(128):
        name, short, cat = GM[prog]
        zs = pick_zones(sf.notes(0, prog), MAXZ_KEYS if prog < 8 else MAXZ)
        one = ONE_LONG if prog in LONG else ONE
        auds = []
        for z in zs:
            y, rate, ls, le, looped = zone_audio(sf, z, one)
            y = y * 10 ** (-z["atten"] / 20)
            auds.append((z, y, rate, ls, le, looped))
        g = max(np.abs(a[1]).max() for a in auds) or 1
        zones = []
        for i, (z, y, rate, ls, le, looped) in enumerate(auds):
            f = f"{prog:03d}/{i:02d}.wav"
            write_wav(PREP / f, y / g * 0.89 * TRIM.get(prog, 1.0), rate)
            zones.append(dict(file=f, root16=int(round(z["root"] * 16)), rate=rate, ls=int(ls), le=int(le),
                              looped=bool(looped)))
            total += len(y)
        env = env_of(zs[0], cat)
        sets.append(dict(prog=prog, name=name, short=short, cat=cat, env=env, src=zs[0]["inst"], zones=zones))
        print(f"  {prog:3d} {name:12s} {len(zones)} zones, {sum(1 for z in zones if z['looped'])} looped, env {env}, "
              f"from {zs[0]['inst']}")
    (PREP / "gm.json").write_text(json.dumps({"sets": sets}, indent=1) + "\n")
    (PREP / "SOURCES.txt").write_text(
        "Spelunkr Groovebox GM sounds (tools/gen_gm_samples.py --prepare FluidR3_GM.sf2).\n"
        "Fluid (R3) General MIDI SoundFont, Copyright (c) 2000-2002, 2008 Frank Wen, MIT license\n"
        "(LICENSES/MIT-FLUIDR3.txt): velocity 100 of each program, at most four zones, 22.05 kHz, loops shortened.\n")
    print(f"gm: {total} samples ({total * 0.5 / 1024:.0f} KiB of ADPCM)")
    kit(sf)


def kit(sf):
    km = sf.notes(128, 0)
    rows = []
    for r, (note, cap) in enumerate(zip(KIT_ROWS, KIT_CAP)):
        z = km[note]
        sr = z["rate"]
        d = sf.smpl[z["start"]:z["end"]].astype(float) / 32768.0
        d = lowpass(d, z["fc"], sr)
        # the note's own pitch: a drum zone's root against the key it is played on
        semis = note - z["root"]
        y, rr = resample(d, TR / sr / 2 ** (semis / 12))
        y = y[:int(cap * TR)]
        f = min(len(y) // 3, int(0.08 * TR))
        if f:
            y[-f:] *= np.linspace(1, 0, f) ** 2
        y = y * 10 ** (-z["atten"] / 20)
        y = y / (np.abs(y).max() or 1) * 0.89 * KIT_GAIN[r]
        fn = f"kits/GM KIT/{r}-{['BD', 'SD', 'CP', 'CH', 'OH', 'TM', 'RS', 'CB'][r]}.wav"
        write_wav(SPK / fn, y, TR)
        rows.append(fn)
    man = json.loads((SPK / "spk.json").read_text())
    ent = {"name": "GM KIT", "rows": rows}
    names = [k["name"] for k in man["kits"]]
    if "GM KIT" in names:
        man["kits"][names.index("GM KIT")] = ent
    else:
        man["kits"].append(ent)
    (SPK / "spk.json").write_text(json.dumps(man, indent=1) + "\n")
    print("  GM KIT: " + ", ".join(rows))


if __name__ == "__main__":
    if sys.argv[1:2] == ["--prepare"] and len(sys.argv) == 3:
        prepare(sys.argv[2])
    else:
        raise SystemExit(__doc__)
