/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Dungeon Tracker contributors. Built on Felucca (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* MENU > SYSTEM > RANDOM SONG (from Dungeon Tracker 1.0; 0.10 rewritten for the five FEEDs), a song to start from. From
 * one seed: a style, a key, a mode (minor, dorian, major) and two chords of a progression, then for each FEED's fixed
 * role (core.h trk_cls) a sound and a part. Spelunkr (Nov 26 2026): seven genres (the four below and VAPORWAVE (another genre's song, VAPOR on),
 * CITY POP 96..120, FUTURE FUNK 110..128; the web page's GENRE picks one: rs_genre), chords with their own qualities
 * (PROGS: 7ths, 9ths, borrowed chords, slash bass) voiced to move as little as they can, written grooves, bass lines with
 * approach notes and chord rhythms beside the generated ones; patterns A..F INTRO, A SECTION, B SECTION, BRIDGE, OUTRO,
 * BUILD. Nov 22: the style is a grammar, not only a tempo and kits:
 *   CHIPTUNE 116..150, straight: 16th hats, rolls, four on the floor or a driving generated kick; octave-jumping bass;
 *            chords as a fast arpeggio; a busy lead an octave up; SID / GENESIS sounds
 *   CHILLWAVE 70..90, a little swing: mostly half-time (the snare on 3), off-beat or soft hats, open hats; long or
 *            pushed 7th / 9th chords; a bass on the kicks or held (808); sax, glass, vibes; often slowed and warped
 *   ELECTRO / 808 96..124: syncopated kicks, clap backbeat, hat rolls (ratchets); 808 bass held to the next kick and
 *            gliding; stabs or off-beat chords; a short riff lead; ANALOG / GLORP / MORPH / FM sounds
 *   LO-FI 72..92, swung hard: boom-bap kicks, ghost snares; walking or kick-following bass; pushed 7ths and 9ths on
 *            piano and EPs; sax, flute, mallets; often dusty (VINYL)
 * The kicks are drawn from the style's weights per step, PERC's two lanes are euclidean rhythms; within a style the
 * hats, the open hat, the voicing, the chord rhythm, the bass's job and the lead's rhythms are rolled too. Before it:
 *   DRUMS a beat on one of the style's kits (kick, backbeat snare, hats 8ths or 16ths, an open hat or a tom), the
 *         hats alone on the off-beats panned left and right, each its own (the per-step pan: PAN locks);
 *   PERC  two sounds from two other kits of the style (a clap, rim, clave or conga; a shaker, hat or cowbell): a
 *         syncopation and a shaker line ping-ponging (PAN locks), a fill swept across in the break;
 *   CHORDS the chords, held or stabbed, with a B side always: bells or keys an octave up, the two panned apart;
 *   BASS  a bass line on the roots from a few grooves; half the time a B side, a sub an octave down or a pluck up;
 *   LEAD  a phrase on the scale, chord tones on the beats; sometimes a B side, another lead an octave up, panned.
 * random_song (the menu's row) does it as NEW + DEFAULT SOUNDS would (the arrangement, the other patterns and the name
 * cleared), so SAVE held undoes it. Nothing here runs in the audio ISR; the sounds are switched as any load */

#ifndef BOOT_SONG_C
#define BOOT_SONG_C 1
static uint32_t bs_rng;
static uint32_t bs_rand(void)
{
    uint32_t s = bs_rng ? bs_rng : 0x2545F491u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return bs_rng = s;
}
static uint32_t bs_in(uint32_t n) { return n ? bs_rand() % n : 0u; }   /* 0..n-1 */
static int bs_chance(uint32_t pct) { return bs_in(100) < pct; }
static int32_t bs_abs(int32_t v) { return v < 0 ? -v : v; }   /* (no abs() in the firmware's libc) */

static void bs_note(step_t *s, const uint8_t *n, uint32_t k, uint32_t vel, uint32_t acc)
{
    uint32_t i;
    step_clear(s);
    s->time = ST_NOTE;
    s->n = (uint8_t)k;
    for (i = 0; i < k && i < 4u; i++)
        s->note[i] = n[i];
    s->vel = (uint8_t)vel;
    if (acc)
        s->flags |= SF_ACCENT;
}
static void bs_tie(step_t *s) { step_clear(s); s->time = ST_TIE; }

/* the scale's degree d (any, wrapping by octaves) above the tonic t */
static int32_t bs_deg(const int8_t *sc, int32_t t, int32_t d)
{
    int32_t o = d >= 0 ? d / 7 : -((-d + 6) / 7);
    return t + 12 * o + sc[d - 7 * o];
}


/* Phantom Cosmonaut's default "transmission" (spec 1): what the FEEDs carry at power-on, under FEED 1's beat (TRK_DEF:
 * the kit's BEAT): two bars in D minor at HBT 120, LEN 32 each.
 *   FEED 2 GRAIN PAD  the carrier: Dm held a bar, Bb, then C (the third voice leading down)
 *   FEED 3 FOLD BASS  the pulse: D on the offbeats of bar 1, an octave jump on 7; Bb and C under bar 2
 *   FEED 4 CRYSTAL BELL  telemetry: a few high blips, A C D, F E D, far apart
 *   PERC (0.10)  GLITCH HOP's SHAKER on the off-beats, panned left and right in turn; its CLAP closing bar 2
 * PHANTOM is free over it. NEW clears it as ever (a blank song); RANDOM SONG rolls another. The music's, not the user's
 * (pat_sig: autosave_boot's, main.c) until it is edited */
static void transmission(void)
{
    static const uint8_t PAD[3][3] = {{50, 53, 57}, {46, 50, 53}, {48, 52, 55}};   /* Dm, Bb, C */
    static const uint8_t PAD_AT[3] = {0, 16, 24}, PAD_LEN[3] = {16, 8, 8};
    static const uint8_t BASS[][3] = {{0, 38, 1}, {3, 38, 0}, {6, 50, 1}, {8, 38, 0}, {10, 38, 0}, {12, 41, 0}, {14, 45, 0},
                                      {16, 34, 1}, {19, 34, 0}, {22, 46, 1}, {24, 36, 1}, {27, 36, 0}, {30, 48, 0}};
    static const uint8_t BELL[][2] = {{4, 69}, {10, 72}, {14, 74}, {20, 77}, {22, 76}, {28, 74}};
    uint32_t i, k;
    for (k = 1; k < NTRK; k++) {
        track_defaults_steps(&trk[k]);
        trk[k].p[P_SLEN] = 32;
    }
    for (i = 0; i < 3u; i++) {
        bs_note(&trk[1].step[PAD_AT[i]], PAD[i], 3, 84, 0);
        for (k = 1; k < PAD_LEN[i]; k++)
            bs_tie(&trk[1].step[PAD_AT[i] + k]);
    }
    for (i = 0; i < NELEM(BASS); i++)
        bs_note(&trk[2].step[BASS[i][0]], &BASS[i][1], 1, BASS[i][2] ? 112 : 92, BASS[i][2]);
    for (i = 0; i < NELEM(BELL); i++)
        bs_note(&trk[3].step[BELL[i][0]], &BELL[i][1], 1, 88, 0);
    for (i = 2; i < 32u; i += 4u) {                   /* 0.10: PERC's SHAKER on the off-beats, left and right in turn (each
                                                       * hit keeps its pan: PAN locks); its CLAP once, closing bar 2 */
        step_t *st = &trk[PERC_TRK].step[i];
        step_clear(st);
        st->time = ST_NOTE;
        st->hit = 2u;
        motion_set_lock(&trk[PERC_TRK], i, P_PAN, (int16_t)(i & 4u ? 40 : -40));
    }
    trk[PERC_TRK].step[28].time = ST_NOTE;
    trk[PERC_TRK].step[28].hit = 1u;
    motion_set_enabled(&trk[PERC_TRK], 1);
    for (k = 1; k < NTRK; k++)
        pat_sig[k] = steps_sig(&trk[k]);              /* (a default pattern, not the user's) */
}

/* (tests, the screens: a rolled song as the power-on state, nothing to write until it is edited: the autosave and the
 * PATTERN BANK take it as theirs) */
static void boot_song_settle(void)
{
#if RONDO_LAYOUT
    fm1_irq_off();
    (void)bank_keep();                                    /* (pattern A's copy: the song) */
    fm1_irq_on();
    bank.dirty = 0;
#endif
    as.saved = as.seen = autosave_sig();
    as.t = fm1_ms;
}
/* (Dec 9) a kit off the lists (engines.c PRESET_OFF): the nearest kept one of its family, so the random songs keep to
 * the browser's kits (measured: each lane's 16 bands and decay, rendered) */
static const uint8_t RS_KIT_NEAR[72] = {0, 0, 0, 0, 13, 5, 0, 0, 5, 0, 5, 13, 0, 13, 5, 0, 0, 5, 0, 13, 20, 20, 23, 23, 23, 23, 23, 23, 28, 28, 30, 31, 32, 32, 32, 38, 36, 37, 38, 37, 49, 41, 41, 41, 49, 41, 41, 41, 41, 49, 50, 51, 52, 53, 54, 55, 56, 61, 67, 59, 63, 61, 62, 63, 67, 65, 66, 67, 59, 59, 70, 71};
static uint32_t rs_kit(uint32_t k) { return k < NELEM(RS_KIT_NEAR) ? RS_KIT_NEAR[k] : k; }
/* a random factory sound of category cat, any engine (CAT_DRUM: a kit, GEN KIT's) */
static void rs_sound(track_t *t, uint32_t cat)
{
    uint32_t e, k, n = 0, pick, kit = cat == CAT_DRUM ? ENGI_CKIT : 0u;
    for (pick = 0; pick < 2u; pick++) {                   /* (count them, then take the one picked) */
        uint32_t want = pick ? bs_in(n) : 0u, i = 0;
        for (e = 0; e < NENGINES; e++) {
            const engine_t *en = ENGINES[e];
            if (!en->npresets || e == ENGI_SLICE || !eng_ok(e) || (kit && e != kit))   /* (Spelunkr: not the hidden DEBRIS, VULT; a kit: MOD KIT's 3 in 10, the LOFI
                                                                         * and the DUNGEON among them; else GEN KIT's) */
                continue;
            for (k = 0; k < en->npresets; k++) {
                if (preset_orig(en, k) != k || preset_cat(e, k) != cat || preset_off(e, k) ||
                    (eng_rank(e) == 0u && e != ENGINE_ORDER[0]))   /* (Dec 9: the lists' sounds only) */
                    continue;
                if (pick && i == want) {
                    set_engine_of(t, e);
                    apply_preset_to(t, k);
                    return;
                }
                i++;
            }
        }
        n = i;
    }
}
/* drum hits: lanes (1 kick, 2 snare, 4 clap, 8 closed hat, 16 open hat, 32 tom, 64 rim, 128 bell) as FMKIT's lanes or
 * as a SAMPLE kit's General MIDI notes */
static void rs_hit(track_t *t, step_t *s, uint32_t hit, uint32_t acc)
{
    static const uint8_t GM[8] = {36, 38, 39, 42, 46, 45, 37, 70};
    uint32_t l, n = 0;
    if (!hit)
        return;
    step_clear(s);
    s->time = ST_NOTE;
    if (t->eng_req % NENGINES != ENGI_SAMPLE) {
        s->hit = (uint8_t)hit;
        s->acc = (uint8_t)(acc ? hit & 3u : 0u);
        return;
    }
    for (l = 0; l < 8u && n < 4u; l++)
        if ((hit >> l) & 1u)
            s->note[n++] = GM[l];
    s->n = (uint8_t)n;
    s->vel = (uint8_t)(acc ? 110 : 92);
}
/* the six sections, PATTERN BANK A..F (Ed, Nov 26 2026: "Pattern 1 = Intro / Pattern 2 = A Section / Pattern 3 = B
 * Section / .. Bridge / .. Outro", and a build): A INTRO, B the A SECTION (the verse), C the B SECTION (the chorus),
 * D the BRIDGE (its own chords, the drums lighter, a fill out), E the OUTRO (the verse thinning out, home on the
 * tonic), F the BUILD (the drums rising into the chorus). The sections 2 or 4 bars (the chords every half bar or every
 * bar); the arrangement from a few templates with tracks left out of some passes (the lead coming in late, the drums
 * dropping out) */
enum { RS_INTRO, RS_VERSE, RS_CHORUS, RS_BRIDGE, RS_OUTRO, RS_BUILD, RS_N };
/* the genres (Ed, Nov 22 2026: "they all sound like the same pattern just with different instruments"; Nov 26: the
 * RANDOM SONG pop-up's GENRE): each its own grammar (the drums' feel, the bass's job, the chords' voicing and rhythm,
 * the lead's). The progressions, the written grooves, bass lines and chord rhythms after JAMTRACK FM-1's (Philip Bos,
 * MIT, Copyright (c) 2026 Philip Bos: app/dsp/gen.h, styles.h; LICENSES/MIT-JAMTRACK.txt, CREDITS.md) */
enum { ST_CHIP, ST_CHILL, ST_ELECTRO, ST_LOFI, ST_VAPOR, ST_CITY, ST_FUNK,
       /* (Ed, Nov 29 2026: "jungle, drum and bass, house, trance ... and maybe some more": appended, the ids kept) */
       ST_JUNGLE, ST_DNB, ST_HOUSE, ST_TRANCE, ST_UKG, ST_BREAKS, ST_SYNTH, ST_EURO, ST_TRIP, ST_BOOM, ST_TECHNO,
       ST_FOOT,
       /* (Ed, Nov 29 2026: "a Classics to the genre drop down ... from commercial toy synths like Samba Waltz March":
        * the home keyboards' rhythm buttons; WALTZ in 3/4, SLOW ROCK in 12/8: rsg.meter) */
       ST_MARCH, ST_POLKA, ST_WALTZ, ST_SWING, ST_SLOWROCK, ST_ROCKROLL, ST_COUNTRY, ST_SAMBA, ST_BOSSA, ST_TANGO,
       ST_CHACHA, ST_RUMBA, ST_N };
#define RS_ANY 0xFFu
static uint8_t rs_genre = RS_ANY;                         /* the next roll's genre (ST_*), RS_ANY: any (felucca_web.c) */
#ifndef ENGI_ANALOG
#define ENGI_ANALOG 0u                                    /* (ANALOG: engine 0, engines.c ENG_TO_ANALOG) */
#endif
enum { BM_GROOVE, BM_KICK, BM_OCTAVE, BM_WALK, BM_808, BM_PAT = 16 };   /* the bass's job (BM_PAT + k: BPAT[k]) */
enum { CR_HELD, CR_STAB, CR_OFF, CR_ARP, CR_PUSH, CR_PAT = 16 };        /* the chords' rhythm (CR_PAT + k: CPAT[k]) */
/* the chord qualities: up to four notes over the root (semitones); the 9ths rootless (the bass has the root) */
enum { Q_DIA, Q_MAJ, Q_MIN, Q_7, Q_MAJ7, Q_M7, Q_MAJ9, Q_M9, Q_9, Q_13, Q_SUS4, Q_7SUS4, Q_SUS2, Q_M6, Q_6, Q_M7B5,
       Q_ADD9, Q_M11, Q_DIM, Q_N };
static const struct { const char *s; uint8_t n; int8_t iv[4]; } QUAL[Q_N] = {
    {"", 0, {0}}, {"", 3, {0, 4, 7}}, {"m", 3, {0, 3, 7}}, {"7", 4, {0, 4, 7, 10}}, {"maj7", 4, {0, 4, 7, 11}},
    {"m7", 4, {0, 3, 7, 10}}, {"maj9", 4, {4, 7, 11, 14}}, {"m9", 4, {3, 7, 10, 14}}, {"9", 4, {4, 7, 10, 14}},
    {"13", 4, {4, 10, 14, 21}}, {"sus4", 3, {0, 5, 7}}, {"7sus4", 4, {0, 5, 7, 10}}, {"sus2", 3, {0, 2, 7}},
    {"m6", 4, {0, 3, 7, 9}}, {"6", 4, {0, 4, 7, 9}}, {"m7b5", 4, {0, 3, 6, 10}}, {"add9", 4, {0, 4, 7, 14}},
    {"m11", 4, {3, 7, 10, 17}}, {"dim", 3, {0, 3, 6}},
};
typedef struct { int8_t deg, acc; uint8_t q, inv; } rs_ch_t;   /* a scale degree (0..6), a flat / sharp, Q_*, the bass:
                                                                 * 0 the root, 1 the third, 2 the fifth */
enum { RM_MIN, RM_DOR, RM_MAJ, RM_MIX, RM_LYD, RM_N };
static const int8_t MODE[RM_N][7] = {{0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 4, 5, 7, 9, 11},
                                     {0, 2, 4, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}};
static const uint8_t MODE_SCL[RM_N] = {2, 3, 1, 4, 9};    /* (params.c N_SCALE: MIN DOR MAJ MIX LYD) */
typedef struct { uint8_t r[16]; int8_t c[16]; } rs_motif_t;  /* a bar of lead: 1 a note, 2 held, 0 rest; its degrees */
static struct {
    const int8_t *sc;
    int32_t tonic;
    rs_ch_t prog[3][4];                                   /* the verse's four chords, the chorus's, the bridge's */
    uint8_t floor, perc, extra, groove[2], rhythm[2], stab[NTRK], sixteen, rich;
    uint8_t bpm, swing;                                   /* (the frame's: the song's tempo and swing) */
    uint16_t vap[2];                                      /* (VAPORWAVE's VAPOR: G_DRLVL, G_DRREV) */
    uint8_t sh, ppan, hpan;                               /* 0.10: PERC 2's density, its pan; the hats' pan */
    uint8_t genre, sty, mode, minor, half,   /* (genre: the one asked for; sty: the one whose song it is; minor: the key's kind) */
            snare, hat, oh, crhy, bmode, lead_up, appr;
    uint8_t grv;                                          /* a written groove (GROOVES), 0xFF: the beats generated */
    uint16_t kick[2][2];                                  /* [verse, chorus][odd bar, even bar]: bit i a kick on step i */
    uint16_t ghost, roll[2], p1[2], p2;                   /* ghost snares; hat rolls [verse, chorus]; PERC's lanes */
    uint8_t gl[2][2][16], gv[2][2][16], gp[2][2];         /* a written groove resolved: lanes, levels; PERC 2 from it */
    uint16_t gpm[2][2];                                   /* (its P row: PERC 2's hits) */
    uint8_t hr, len;                                      /* steps a chord (8 / 16), a section (4 chords) */
    uint8_t fill[RS_N], build;                            /* (Nov 29) each section's fill (FILLS / FILL12, 0xFF none); the
                                                           * build's kind (0 snare, 1 toms, 2 claps, 3 hats, 4 kicks) */
    uint8_t bs, bt, meter, div;                           /* (Nov 29) a bar's steps (16; 3/4, 12/8: 12), a beat's (4; 12/8:
                                                           * 3), STYLE's meter, the tracks' DIV (1/16; 12/8: 8T) */
    rs_motif_t mot[2];                                    /* the hooks: [verse, chorus] */
} rsg;
#define BS ((uint32_t)rsg.bs)
#define BT ((uint32_t)rsg.bt)
/* the backbeat: 2 and 4 (half time: 3); 3/4 the waltz's "pah pah" on 2 and 3; 12/8 2 and 4 of its four beats */
static int rs_back(uint32_t b)
{
    if (rsg.meter == 1u) return b == 4u || b == 8u;
    if (rsg.meter == 2u) return b == 3u || b == 9u;
    return rsg.half ? b == 8u : b == 4u || b == 12u;
}
static int rs_hat8(uint32_t b) { return rsg.meter == 2u || !(b & 1u); }   /* 8ths (12/8: its triplets) */

/* ---------------------------------------------------------------- the genres' material */
/* the progressions: a mode (M major, m minor, d dorian, x mixolydian, l lydian), then four chords as numbers of the
 * mode's scale (b / # a semitone off), a quality, and /3 or /5 for the bass on the chord's third or fifth; two chords
 * play twice. A plain number is a major triad; "~" a chord of the scale (a triad, or a 7th when the genre is rich) */
#define PROG_MAX 24u                                       /* (Nov 29: was 16, CITY POP's 17 cut short) */
static const char *const PROGS[ST_N][PROG_MAX] = {
    /* CHIPTUNE: triads, minor first */
    {"m:1m 6 3 7", "m:1m 7 6 7", "M:1 5 6m 4", "M:6m 4 1 5", "m:1m 4m 6 7", "M:1 4 5 4", "m:1m 6 4m 5", "M:4 5 3m 6m",
     "x:1 7 4 1", "m:1m 3 7 6", 0},
    /* CHILLWAVE: long 7ths and 9ths, the minor iv, lydian */
    {"M:1maj7 4maj7", "M:1maj7 3m7 4maj7 4m6", "m:1m9 6maj7 3maj7 7", "d:1m7 47", "M:4maj7 3m7 2m7 1maj7",
     "M:1maj7 1m7 4maj7 4m7", "l:1maj7 2", "M:6m9 4maj7 1maj7 5sus4", "m:1m9 7 6maj7 5m7", "M:1maj9 4maj9", 0},
    /* ELECTRO / 808: minor, dark */
    {"m:1m 6 3 7", "m:1m 7 6 7", "m:1m7 4m7", "d:1m7 47", "m:1m 6 7 7", "M:6m 4 1 5", "m:1m 3 7 6", /* (Nov 29: three more) */ "M:1 b6 b7 1", "M:6m 4 5 5", "x:1 7 1 7",
     "m:1m9 6maj7 7 5m7", "m:1m 6 4m 5", 0},
    /* LO-FI: jazz 7ths, ii-V */
    {"M:2m7 57 1maj7 6m7", "M:1maj7 2m7 3m7 4maj7", "M:4maj7 3m7 6m7 2m7", "M:1maj7 6m7 2m9 513", "m:1m7 4m7 7 3maj7",
     "M:1maj7 b7 4maj7 4m6", "M:6m7 2m7 5sus4 1maj7", "M:1maj9 4maj9", "m:2m7b5 57 1m7 1m7", "M:4maj7 57 3m7 6m7", /* (Nov 29: three more) */ "m:1m7 6maj7 2m7b5 57", "d:1m9 47", "m:4m7 57 1m9 1m9", 0},
    /* VAPORWAVE: none of its own (Nov 26, Ed: "pull from the other genres and just apply the Vapor effect": rs_vapor) */
    {0},
    /* CITY POP: the IV-V-iii-vi and its cousins, secondary dominants */
    {"M:4maj7 57 3m7 6m7", "M:4maj7 3m7 2m7 1maj7", "M:2m7 57 3m7 6m7", "M:1maj7 6m7 2m7 57", "M:4maj7 57 3m7 67",
     "M:2m9 57 1maj9 1maj9", "M:4maj9 3m7 2m9 1maj9", "M:4maj7 57sus4 3m7 6m7", "M:1maj7 37 6m7 5m7",
     /* (Nov 26: six more: "Just the Two of Us" (IV III7 vi, the borrowed v), I VI7 ii V, vi ii V I, ii V iii VI7,
      * the backdoor bVII9, IV's borrowed iv) */
     "M:4maj7 37 6m7 5m7", "M:1maj7 67 2m7 57", "M:6m7 2m7 57 1maj7", "M:2m7 57 3m7 67", "M:4maj9 b79 1maj9 1maj9",
     "M:4maj7 4m7 3m7 6m7",
     /* (Nov 29: two minor ones, for the GENERATE pop-up's minor keys: VI V i, iv V III VI) */
     "m:6maj7 57 1m7 1m7", "m:4m7 57 3maj7 6maj7", /* (Nov 29: three more) */ "m:1m7 4m7 7 3maj7", "m:6maj7 7 1m7 4m7", "d:1m7 47", 0},
    /* FUTURE FUNK: dorian vamps, disco 7ths */
    {"d:1m7 47", "M:1maj7 6m7 2m7 57", "m:1m7 4m7 7 3maj7", "M:2m7 3m7 4maj7 57", "d:1m7 2m7 3maj7 47",
     "M:4maj7 3m7 2m7 1maj7", "m:1m7 7 6maj7 57", "d:1m9 49", "M:4maj7 57 3m7 6m7",
     /* (Nov 26: five more: a ii-V-I-vi, the city-pop III7 into vi, VI VII i, a disco walk up, a dorian vamp with ii) */
     "M:2m7 57 1maj7 6m7", "M:4maj9 37 6m9 59", "m:6maj7 7 1m9 1m9", "M:1maj7 2m7 3m7 2m7", "d:1m9 2m7 1m9 47", 0},
    /* (Nov 29: the new genres; each has major and minor ones, so any key of the GENERATE pop-up's has its own) */
    /* JUNGLE: rolling jazzy pads over the breaks, minor 9ths, dorian */
    {"m:1m9 6maj7", "m:1m7 4m7", "d:1m9 2m7 1m9 47", "m:1m7 7 6maj7 57", "m:1m9 3maj7 6maj7 5m7", "m:6maj7 7 1m9 1m9",
     "M:4maj7 3m7 2m7 1maj7", "M:1maj7 4maj7", "M:2m9 57 1maj9 6m7", 0},
    /* DRUM & BASS: dark minor, and the liquid kind's lifts */
    {"m:1m 6 3 7", "m:1m9 6maj7 7 5m7", "m:1m7 4m7", "m:1m 7 6 7", "m:1m 6 4m 5", "m:1m9 4m9", "m:1m 3 7 6",
     "M:6m7 4maj7 1maj7 5", "M:1 5 6m 4", "M:4maj7 3m7 6m7 5", 0},
    /* HOUSE: deep house's minor 7ths, the classic piano lifts */
    {"m:1m7 4m7", "d:1m7 47", "m:1m9 7 6maj7 57", "m:1m 6 7 1m", "M:1maj7 6m7", "M:4maj7 57 3m7 6m7", "M:1 4 6m 5",
     "M:6m7 2m7 57 1maj7", "M:2m7 57 1maj7 1maj7", 0},
    /* TRANCE: the epic minor runs */
    {"m:1m 6 3 7", "m:1m 6 7 5", "m:1m 4m 6 7", "m:1m 7 6 7", "m:1m 3 6 7", "m:6 7 1m 1m", "M:6m 4 1 5", "M:1 5 6m 4",
     "M:4 5 6m 6m", 0},
    /* UK GARAGE: soulful 9ths */
    {"m:1m9 4m9", "m:1m7 6maj7 4m7 57", "d:1m9 47", "m:1m9 7 6maj7 57", "M:2m9 57 1maj9 6m7", "M:4maj9 3m7 2m9 57sus4",
     "M:1maj7 3m7 4maj7 57", 0},
    /* BREAKBEAT: bluesy minor and mixolydian riffs */
    {"m:1m 7 6 7", "m:1m7 4m7", "m:1m 6 7 1m", "d:1m7 47", "m:1m 3 7 6", "x:1 7 4 1", "M:1 4 5 4", "x:1 7 1 4", 0},
    /* SYNTHWAVE: 80s minor drama, the big major turns */
    {"m:1m 6 3 7", "m:1m 6 7 5", "m:1m 6 4m 5", "m:1m 3 7 6", "m:6 7 1m 1m", "M:1 5 6m 4", "M:6m 4 1 5", "M:4 5 3m 6m",
     "M:1maj7 4maj7", 0},
    /* EUROBEAT: fast minor, the royal road */
    {"m:1m 6 7 1m", "m:6 7 5 1m", "m:1m 4m 7 3", "m:1m 6 7 5", "M:4 5 3m 6m", "M:4maj7 5 3m 6m", "M:6m 4 1 5", 0},
    /* TRIP-HOP: dark, slow minor 7ths */
    {"m:1m7 4m7", "m:1m9 6maj7", "m:1m 6 4m 5", "m:1m7 6maj7 4m7 5m7", "d:1m7 47", "m:1m9 7 6maj7 5m7",
     "M:1maj7 4maj7", "M:6m7 2m7 5sus4 1maj7", /* (Nov 29: three more) */ "M:1maj7 3m7 6m7 4maj7", "M:4maj7 4m6 1maj7 1maj7", "l:1maj7 2", 0},
    /* BOOM BAP: jazz loops, ii-V */
    {"M:2m7 57 1maj7 6m7", "m:1m7 4m7", "m:1m9 6maj7", "M:1maj7 4maj7", "m:2m7b5 57 1m7 1m7", "d:1m7 47",
     "M:6m7 2m7 5sus4 1maj7", "M:4maj7 3m7 6m7 2m7", 0},
    /* TECHNO: one or two chords, dark */
    {"m:1m7 4m7", "m:1m 6", "d:1m7 47", "m:1m 7", "m:1m9 6maj7", "m:1m 3", "M:1 4", "x:1 7", /* (Nov 29: three more) */ "M:1 b7", "l:1 2", "M:4 1", 0},
    /* FOOTWORK: chopped soul */
    {"m:1m9 4m9", "m:1m7 6maj7 4m7 57", "d:1m9 2m7 1m9 47", "m:1m 6 3 7", "M:2m9 57 1maj9 6m7", "M:4maj7 3m7 2m7 1maj7",
     "M:1maj7 6m7 2m7 57", 0},
    /* (Nov 29: the CLASSICS, the home keyboard's rhythm buttons) MARCH: tonic and dominant, a band's */
    {"M:1 4 5 1", "M:1 1 5 5", "M:1 4 1 5", "M:1 6m 2m 5", "M:4 1 5 1", "m:1m 4m 5 1m", "m:1m 5 1m 5", "m:1m 6 4m 5", 0},
    /* POLKA: oom-pah, I and V */
    {"M:1 5 5 1", "M:1 1 5 1", "M:1 4 5 1", "M:4 1 5 1", "m:1m 5 5 1m", "m:1m 4m 5 1m", /* (Nov 29: three more) */ "m:1m 1m 57 57", "m:1m 6 5 1m", "m:4m 1m 5 1m", 0},
    /* WALTZ */
    {"M:1 4 5 1", "M:1 2m 5 1", "M:1 6m 2m 5", "M:1 1 4 5", "M:4 5 1 6m", "m:1m 4m 57 1m", "m:1m 6 4m 5", "m:1m 4m 1m 5", 0},
    /* SWING: the standards' turnarounds */
    {"M:1maj7 6m7 2m7 57", "M:2m7 57 1maj7 1maj7", "M:1 67 2m7 57", "M:1maj7 47 3m7 67", "M:3m7 67 2m7 57",
     "m:1m7 4m7 57 1m7", "m:2m7b5 57 1m7 1m7", "m:1m6 4m7 2m7b5 57", 0},
    /* SLOW ROCK: the fifties' doo-wop changes */
    {"M:1 6m 4 5", "M:1 3m 4 5", "M:1 4 1 5", "M:1 6m 2m 5", "m:1m 6 7 5", "m:1m 4m 1m 5", /* (Nov 29: three more) */ "m:1m 6 4m 5", "m:1m 7 6 7", "m:1m 3 4m 5", 0},
    /* ROCK & ROLL: the twelve bar's chords, dominant 7ths */
    {"M:17 47 17 57", "M:17 17 47 17", "M:57 47 17 17", "M:1 6m 4 5", "M:1 4 1 5", "m:1m7 4m7 1m7 57", /* (Nov 29: three more) */ "m:1m 4m 1m 5", "m:1m7 1m7 4m7 1m7", "m:1m 7 6 5", 0},
    /* COUNTRY */
    {"M:1 4 5 1", "M:1 1 4 1", "M:1 5 5 1", "M:1 4 1 5", "M:4 1 5 1", "m:1m 7 6 7", "m:1m 4m 7 1m", /* (Nov 29: three more) */ "m:1m 6 7 1m", "m:1m 3 7 1m", "m:6 7 1m 1m", 0},
    /* SAMBA */
    {"M:1 6m 2m 5", "M:2m7 57 1maj7 1maj7", "M:1maj7 67 2m7 57", "M:1 4 5 1", "m:1m7 4m7 57 1m7", "m:2m7b5 57 1m7 1m7", /* (Nov 29: three more) */ "m:1m7 6maj7 2m7b5 57", "m:1m6 4m7 57 1m6", "d:1m7 47", 0},
    /* BOSSA NOVA */
    {"M:1maj7 6m7 2m7 57", "M:2m7 57 1maj7 1maj7", "M:1maj7 47 4m6 3m7", "M:4maj7 3m7 2m7 1maj7", "m:1m7 4m7 2m7b5 57",
     "m:1m6 2m7b5 57 1m6", /* (Nov 29: three more) */ "m:1m7 4m7 7 3maj7", "m:1m6 1m7 4m7 57", "d:1m7 2m7 1m7 47", 0},
    /* TANGO: minor, the dominant leaning in */
    {"m:1m 5 5 1m", "m:1m 4m 5 1m", "m:1m 6 5 5", "m:4m 1m 5 1m", "m:1m 7 6 5", "M:1 5 5 1", "M:1 4 5 1", /* (Nov 29: three more) */ "M:1 37 6m 5", "M:1 2m 5 1", "M:4 1 5 1", 0},
    /* CHA-CHA */
    {"M:1 4 5 4", "M:2m7 57 1maj7 1maj7", "M:1 5 5 1", "M:1 6m 2m 5", "m:1m 4m 5 1m", "m:1m7 4m7 1m7 57", /* (Nov 29: three more) */ "m:1m 5 5 1m", "m:1m 4m 7 3", "m:6 57 1m 1m", 0},
    /* RUMBA: the bolero's */
    {"M:1 4 5 4", "M:1 6m 2m 5", "M:1maj7 2m7 3m7 2m7", "m:1m 4m 5 1m", "m:1m 7 6 5", "m:1m7 4m7 57 1m7", 0},
};
/* the written grooves (JAMTRACK's, 4/4): rows K kick, S snare, R clap / rim, H closed hat, O open hat, P percussion
 * (PERC's second lane); X accent, x a hit, o soft, g a ghost, ? a hit some of the time (more in the chorus), , a ghost
 * some of the time. The first bar the verse's, the second the chorus's (busier) */
enum { GR_K, GR_S, GR_R, GR_H, GR_O, GR_P, GR_N };
typedef struct { const char *name; const char *v[GR_N], *c[GR_N]; } rs_groove_t;
#define G6(k, s, r, h, o, p) {k, s, r, h, o, p}
static const rs_groove_t GROOVES[] = {
    {"STRAIGHT 8", G6("x.....x.x.....?.", "....x.......x...", 0, "X.x.x.x.X.x.x.x.", 0, 0),
                   G6("x.....x.x.x...x.", "....x.......x.g.", 0, "X.x.x.x.X.x.x...", "..............x.", 0)},
    {"DREAMY", G6("x.........x.....", 0, "........x.......", "..o...o...o...o.", 0, "ogogogogogogogog"),
               G6("x.....?...x.....", 0, "........x.....,.", "o.o.o.o.o.o.o.o.", 0, "xgogxgogxgogxgog")},
    {"DISCO", G6("x...x...x...x...", "....x.......x...", 0, "xg.gxg.gxg.gxg.g", "..x...x...x...x.", "....o.......o..."),
              G6("x...x...x...x...", "....x.......x.g.", "....x.......x...", "xgxgxgxgxgxgxgxg", "..x...x...x...x.", "o.o.o.o.o.o.o.o.")},
    {"HALF TIME", G6("x......x..x.....", "........x.......", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                  G6("x.....x...x..x..", "........x.....g.", 0, "x.x.x.x.x.x.x...", "..............x.", 0)},
    {"BOSSA", G6("o..oo..oo..oo..o", 0, "x..x..x...x..x..", "o.o.o.o.o.o.o.o.", 0, "gogogogogogogogo"),
              G6("o..oo..oo..oo..o", 0, "x..x...x..x.x...", "o.o.o.o.o.o.o.o.", 0, "gogogogogogogogo")},
    {"FUNK 16", G6("x..x..x...x..x..", "....x..g.g..x..g", 0, "Xgxgxgxgxgxgxgxg", 0, 0),
                G6("x..x..x...x?.x..", "....x..g.g..x.gg", 0, "Xgxgxgx.Xgxgxgx.", ".......x.......x", 0)},
    {"MOTORIK", G6("x.x.....x.x.....", "....x.......x...", 0, "xgxgxgxgxgxgxgxg", 0, 0),
                G6("x.x.....x.x.....", "....x.......x...", 0, "xgxgxgxgxgxgxgxg", "......x.......x.", "o.o.o.o.o.o.o.o.")},
    {"BOOM BAP", G6("x......x..x.....", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x......x..x..?..", "....x.......x..,", 0, "x.x.x.x.x.x.x.x.", "......x.........", 0)},
    {"LO-FI", G6("x.....x...x.....", "....o.......o...", 0, "o.o.o.o.o.o.o.o.", 0, "....g.......g..."),
              G6("x.....x...x..?..", "....o..,....o...", 0, "o.ogo.o.o.ogo.o.", 0, "....g.......g...")},
    {"MACHINE", G6("x.....x.x.......", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", 0, "..x.......x....."),
                G6("x.....x.x.x.....", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", "..............x.", "..x...x...x.....")},
    {"SHAKER", G6("x.......x.x.....", "....x.......x...", 0, 0, 0, "xgogxgogxgogxgog"),
               G6("x.......x.x...?.", "....x.......x..,", 0, "..o...o...o...o.", 0, "xgogxgogxgogxgox")},
    {"BREAKBEAT", G6("x.x.......x.....", "....x..g.g..x..g", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                  G6("x.x.......xx....", "....x..g.g..x.g.", 0, "x.x.x.x.x.x.x...", "............o...", 0)},
    {"TRAP", G6("x......x..x.....", 0, "........x.......", "xgxgxgxgxgxgxgxg", 0, 0),
             G6("x......x..x...x.", 0, "........x.......", "xgxgxgxgxgxxxgxx", 0, 0)},
    {"NEW WAVE", G6("x.......x.x.....", "....x.......x...", 0, "XgxgXgxgXgxgXgxg", 0, 0),
                 G6("x.......x.x.x...", "....x.......x.x.", 0, "XgxgXgxgXgxgXgx.", "..............x.", 0)},
    {"AFROBEAT", G6("x.....x...x.....", "....x..g..x.,...", 0, "x.x.x.x.x.x.x.x.", 0, "x.x.xx.x.x.xx.x."),
                 G6("x.....x.x.x.....", "....x..g..x.,..g", 0, "x.x.x.x.x.x.x...", "......x.......x.", "x.x.xx.x.x.xx.x.")},
    {"MOTOWN", G6("x.....x.x.....x.", "o...X...o...X...", 0, "x.x.x.x.x.x.x.x.", 0, "....x.......x..."),
               G6("x.....x.x.x...x.", "o...X...o...X.g.", 0, "x.x.x.x.x.x.x.x.", 0, "..x.x...x.x.x...")},
    /* (Nov 29: the new genres' own; at 160-176 BPM a bar of 16ths is the breaks' bar) */
    {"AMEN", G6("x.x.......xx....", "....x..x.x..x..x", 0, "x.x.x.x.x.x.x.x.", 0, 0),
             G6("x.x.......xx....", "....x.gx.xg.x.gx", 0, "x.x.x.x.x.x.x.x.", "..............x.", 0)},
    {"TWO STEP", G6("x.........x.....", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x.........x..x..", "....x..g....x.g.", 0, "xgxgxgxgxgxgxgxg", 0, 0)},
    {"HOUSE", G6("x...x...x...x...", 0, "....x.......x...", "..x...x...x...x.", 0, 0),
              G6("x...x...x...x...", 0, "....x.......x...", "xg.gxg.gxg.gxg.g", "..x...x...x...x.", 0)},
    {"TRANCE", G6("x...x...x...x...", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", 0, 0),
               G6("x...x...x...x...", "............x...", "....x.......x...", "xg.gxg.gxg.gxg.g", "..x...x...x...x.", 0)},
    {"2-STEP", G6("x.........x.....", "....x.......x...", 0, "x.xgx.xgx.xgx.xg", 0, 0),
               G6("x......x..x.....", "....x.......x.g.", 0, "x.xgx.xgx.xgx.xg", "......x.......x.", 0)},
    {"BIG BEAT", G6("x.....x.x.x.....", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x.....x.x.x...x.", "....x..g....x.g.", 0, "xgxgxgxgxgxgxgxg", "..............x.", 0)},
    {"TRIP-HOP", G6("x.....x...x..x..", "........x.......", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x.....x...x..x..", "........x.....g.", 0, "x.xgx.x.x.xgx.x.", 0, 0)},
    {"TECHNO", G6("x...x...x...x...", 0, "....o.......o...", "..x...x...x...x.", 0, "x..x..x..x..x..x"),
               G6("x...x...x...x...", 0, "....x.......x...", "xg.gxg.gxg.gxg.g", "..x...x...x...x.", "x..x..x..x..x..x")},
    {"FOOTWORK", G6("x..x..x...x..x..", 0, "........x.......", "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x..x..x.x..x..x.", 0, "........x.....x.", "xgxgxgxgxgxgxgxg", 0, 0)},
    /* (Nov 29: the CLASSICS'; WALTZ's and SLOW ROCK's bars are 12 steps: 3/4 in 16ths, 12/8 in triplet 8ths) */
    {"MARCH", G6("x.......x.......", "....x..x....x...", 0, 0, "....x.......x...", 0),
              G6("x.......x.......", "....x.xx....xxxx", 0, 0, "....x.......x...", 0)},
    {"POLKA", G6("x.......x.......", "..o...o...o...o.", 0, 0, 0, 0),
              G6("x.......x.......", "..x...x...x...x.", 0, "x.x.x.x.x.x.x.x.", 0, 0)},
    {"WALTZ", G6("x...........", "....o...o...", 0, "....x...x...", 0, 0),
              G6("x...........", "....x...x...", 0, "x...x...x...", "........x...", 0)},
    {"SWING", G6("x...............", "....g.......g...", 0, "x...x.x.x...x.x.", 0, 0),
              G6("x.......x.......", "....x.......x..g", 0, "x...x.x.x...x.x.", 0, 0)},
    {"SLOW ROCK", G6("x.....x.x...", "...x.....x..", 0, "xooxooxooxoo", 0, 0),
                  G6("x.....x.x..x", "...x.....x..", 0, "xooxooxooxoo", "...........x", 0)},
    {"ROCK & ROLL", G6("x.......x.......", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                    G6("x.....x.x.......", "....x.......x.x.", 0, "x.x.x.x.x.x.x.x.", 0, 0)},
    {"COUNTRY", G6("x.......x.......", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                G6("x.......x.......", "..g.x.g...g.x.g.", 0, "x.x.x.x.x.x.x.x.", 0, 0)},
    {"SAMBA", G6("x..xx..xx..xx..x", "o.oo.o.oo.o.o.o.", 0, "xgxgxgxgxgxgxgxg", 0, "x.x..x.x.x.x..x."),
              G6("x..xx..xx..xx..x", "x.xx.x.xx.x.x.x.", 0, "xgxgxgxgxgxgxgxg", 0, "x.x..x.x.x.x..x.")},
    {"TANGO", G6("x..x..x.x.......", "............x.x.", 0, 0, 0, 0),
              G6("x..x..x.x...x...", "............xxx.", 0, "x...x...x...x...", 0, 0)},
    {"CHA-CHA", G6("x.......x.......", "............x.x.", 0, "x.x.x.x.x.x.x.x.", 0, "x...x...x...x..."),
                G6("x.......x.......", "....x.......x.x.", 0, "x.x.x.x.x.x.x.x.", 0, "x...x...x...x...")},
    {"RUMBA", G6("x..x....x..x....", 0, "x..x..x...x.x...", 0, 0, "....x.x.....x.x."),
              G6("x..x....x..x....", 0, "x..x..x...x.x...", "x.x.x.x.x.x.x.x.", 0, "....x.x.....x.x.")},
    /* (Nov 29, the variety pass: three or four more for each of the CLASSICS, two each for HOUSE, TRANCE, FOOTWORK and
     * DRUM & BASS) */
    {"PARADE", G6("x...x...x...x...", "....x.......x.x.", 0, 0, "....x.......x...", 0),
                G6("x...x...x...x...", "..x.x.x...x.x.xx", 0, 0, "....x.......x...", 0)},
    {"CADENCE", G6("x.......x.......", "x..x..x.x.x.x...", 0, 0, "x...............", 0),
                 G6("x.......x.......", "x.xxx.x.x.xxx.xx", 0, 0, "x.......x.......", 0)},
    {"SOUSA", G6("x.......x.......", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, "x...x...x...x..."),
               G6("x.......x.......", "....x..g....x.xx", 0, "x.x.x.x.x.x.x.x.", "....x.......x...", "x...x...x...x...")},
    {"BACKBEAT POLKA", G6("x.......x.......", "....x.......x...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                        G6("x.......x.......", "....x.......x.xx", 0, "x.x.x.x.x.x.x.x.", "..............x.", 0)},
    {"HOP", G6("x..x....x..x....", "..x...x...x...x.", 0, 0, 0, 0),
             G6("x..x....x..x....", "..x...x...x.xxx.", 0, "x...x...x...x...", "..............x.", 0)},
    {"BEER HALL", G6("x...x...x...x...", "....x.......x...", "....x.......x...", 0, 0, 0),
                   G6("x...x...x...x...", "..o.x...o.x.x...", "....x.......x...", "x.x.x.x.x.x.x.x.", 0, 0)},
    {"BRUSH WALTZ", G6("x...........", "....g...g...", 0, "x.x.x.x.x.x.", 0, 0),
                     G6("x...........", "....x...x..g", 0, "x.x.x.x.x.x.", 0, 0)},
    {"VIENNESE", G6("x...........", 0, "....x...x...", 0, 0, "x...x...x..."),
                  G6("x.......x...", 0, "....x...x...", "x...x...x...", "x...........", "x...x...x...")},
    {"JAZZ WALTZ", G6("x.....x.....", "....g.....g.", 0, "x...x.x.x.x.", 0, 0),
                    G6("x.....x.....", "....x..g..x.", 0, "x...x.x.x.x.", "........x...", 0)},
    {"MUSETTE", G6("x...........", "....x...x...", 0, 0, 0, "..x...x...x."),
                 G6("x...........", "....x...x...", 0, "x.x.x.x.x.x.", 0, "..x...x...x.")},
    {"BRUSHES", G6("x.......x.......", "o.o.o.o.o.o.o.o.", 0, "....x.......x...", 0, 0),
                 G6("x.......x.......", "o.o.x.o.o.o.x.o.", 0, "....x.......x...", 0, 0)},
    {"SHUFFLE", G6("x...x...x...x...", "....x.......x...", 0, "x.xxx.xxx.xxx.xx", 0, 0),
                 G6("x...x...x...x...", "....x..g....x.gg", 0, "x.xxx.xxx.xxx.xx", "..............x.", 0)},
    {"BIG BAND", G6("x...x...x...x...", "....g.......g..g", 0, "x...x.x.x...x.x.", 0, 0),
                  G6("x...x...x...x...", "....x..g.g..x..x", 0, "x...x.x.x...x.x.", "..............x.", 0)},
    {"TWO-BEAT", G6("x.......x.......", "....x.......x...", 0, "x...x.x.x...x.x.", 0, 0),
                  G6("x.......x.......", "....x.......x...", "....x.......x...", "x...x.x.x...x.x.", 0, 0)},
    {"DOO-WOP", G6("x.....x.....", "...x.....x..", 0, "x..x..x..x..", 0, "...x.....x.."),
                 G6("x.....x.....", "...x.....xgg", 0, "x..x..x..x..", 0, "...x.....x..")},
    {"BLUES 12/8", G6("x..x..x..x..", "...x.....x..", 0, "xgxxgxxgxxgx", 0, 0),
                    G6("x..x..x..x..", "...x.....x.g", 0, "xgxxgxxgxxgx", "...........x", 0)},
    {"PROM", G6("x.....x..x..", 0, "...x.....x..", "o.oo.oo.oo.o", 0, 0),
              G6("x.....x..x..", "...x.....x.g", 0, "xooxooxooxoo", 0, 0)},
    {"TRAIN BEAT", G6("x.......x.......", "g.g.X.g.g.g.X.g.", 0, 0, 0, 0),
                    G6("x...x...x...x...", "g.g.X.g.g.g.X.gg", 0, 0, "..............x.", 0)},
    {"JIVE", G6("x..x....x..x....", "....x.......x...", 0, "x.xxx.xxx.xxx.xx", 0, 0),
              G6("x..x....x..x....", "....x.......x.xx", 0, "x.xxx.xxx.xxx.xx", "..............x.", 0)},
    {"STOMP", G6("x...x...x...x...", "....x.......x...", "....x.......x...", "x.x.x.x.x.x.x.x.", 0, 0),
               G6("x...x...x...x...", "....x.......x...", "....x.......x...", "XgxgXgxgXgxgXgxg", 0, 0)},
    {"BACKBEAT", G6("x.x.....x.x.....", "....X.......X...", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                  G6("x.x...x.x.x.....", "....X.......X..g", 0, "x.x.x.x.x.x.x.x.", "..............x.", 0)},
    {"COUNTRY TRAIN", G6("x.......x.......", "g.ggx.ggg.ggx.gg", 0, 0, 0, 0),
                       G6("x.......x.......", "gxggXgggxgggXggg", 0, 0, "x...............", 0)},
    {"COUNTRY SHUFFLE", G6("x.......x.......", "....x.......x...", 0, "x.xxx.xxx.xxx.xx", 0, 0),
                         G6("x.......x.......", "....x.......x...", "....x.......x...", "x.xxx.xxx.xxx.xx", 0, 0)},
    {"BRUSH", G6("x.......x.......", "o.o.x.o.o.o.x.o.", 0, 0, 0, 0),
               G6("x.......x.......", "o.o.x.o.o.o.x.og", 0, 0, "x...............", 0)},
    {"BOOM-CHICKA", G6("x.......x.......", 0, "..x...x...x...x.", "x...x...x...x...", 0, 0),
                     G6("x.......x.......", "....x.......x...", "..x...x...x...x.", "x...x...x...x...", 0, 0)},
    {"BATUCADA", G6("o.......X.......", "x.xxx.xxx.xxx.xx", 0, 0, 0, "x.x..x.x..x.x.x."),
                  G6("o.......X.......", "xgxxxgxxxgxxxgxx", 0, 0, "..............x.", "x.x..x.x..x.x.x.")},
    {"PAGODE", G6("x......xx......x", 0, "..x...x...x...x.", "xgxgxgxgxgxgxgxg", 0, "x..x..x...x..x.."),
                G6("x......xx......x", "....x.......x...", "..x...x...x...x.", "xgxgxgxgxgxgxgxg", 0, "x..x..x...x..x..")},
    {"SAMBA-REGGAE", G6("x.......x...x...", "....x..x....x...", 0, "x.xxx.xxx.xxx.xx", 0, "x..x..x...x..x.."),
                      G6("x.......x...x...", "....x..x....x.xx", 0, "x.xxx.xxx.xxx.xx", 0, "x..x..x...x..x..")},
    {"PARTIDO ALTO", G6("x.......x.......", 0, "x.x..x.x.x.x..x.", "xgxgxgxgxgxgxgxg", 0, 0),
                      G6("x..xx..xx..xx..x", 0, "x.x..x.x.x.x..x.", "xgxgxgxgxgxgxgxg", 0, 0)},
    {"BOSSA 2", G6("x..x....x..x....", 0, "x..x...x..x..x..", "x.x.x.x.x.x.x.x.", 0, 0),
                 G6("x..x....x..x....", 0, "..x..x...x..x...", "x.x.x.x.x.x.x.x.", 0, 0)},
    {"BRUSH BOSSA", G6("o..oo..oo..oo..o", "o.o.o.o.o.o.o.o.", "x..x...x..x.x...", 0, 0, 0),
                     G6("o..oo..oo..oo..o", "o.o.o.o.o.o.o.o.", "x..x...x..x.x...", "..o...o...o...o.", 0, 0)},
    {"BAIÃO", G6("x..x....x..x....", 0, "....x.......x...", "x.xxx.xxx.xxx.xx", 0, "x.x.x.x.x.x.x.x."),
               G6("x..x..x.x..x..x.", 0, "....x.......x...", "x.xxx.xxx.xxx.xx", 0, "x.x.x.x.x.x.x.x.")},
    {"MARCATO", G6("x...x...x...x...", "............x...", 0, 0, 0, 0),
                 G6("x...x...x...x.x.", "............x...", 0, 0, "............x...", 0)},
    {"MILONGA", G6("x..xx...x..xx...", 0, 0, 0, 0, 0),
                 G6("x..xx...x..xx...", "...x.......x....", 0, "x.x.x.x.x.x.x.x.", 0, 0)},
    {"SÍNCOPA", G6("x.......x..x..x.", "............x...", 0, 0, 0, 0),
                 G6("x.......x..x..x.", "..........x.x.x.", 0, "x...x...x...x...", 0, 0)},
    {"CHA-CHA 2", G6("x.......x.......", "....x.......x.x.", "x..x..x...x.x...", 0, 0, "x.x.x.x.x.x.x.x."),
                   G6("x.......x.......", "....x.......x.x.", "x..x..x...x.x...", "x...x...x...x...", 0, "x.x.x.x.x.x.x.x.")},
    {"GÜIRO", G6("x...x...x...x...", "............x.x.", 0, "xgxxxgxxxgxxxgxx", 0, "x...x...x...x..."),
               G6("x...x...x...x...", "....x.......x.x.", 0, "xgxxxgxxxgxxxgxx", 0, "x...x...x...x...")},
    {"MAMBO", G6("...x.......x....", "............x...", "..x.x...x..x..x.", "x.x.x.x.x.x.x.x.", 0, "x.xxx.xxx.xxx.xx"),
               G6("...x.......x....", "............xxx.", "..x.x...x..x..x.", "x.x.x.x.x.x.x.x.", 0, "x.xxx.xxx.xxx.xx")},
    {"BOLERO", G6("x.......x.......", "....o.....o.o...", "x..x...x..x.x...", 0, 0, "..x...x...x...x."),
                G6("x.......x.......", "....x.....x.x...", "x..x...x..x.x...", "x.x.x.x.x.x.x.x.", 0, "..x...x...x...x.")},
    {"SON", G6("...x.......x....", 0, "..x.x...x..x..x.", "x.x.x.x.x.x.x.x.", 0, "x..x..x...x..x.."),
             G6("...x.......x....", "............x...", "..x.x...x..x..x.", "x.x.x.x.x.x.x.x.", 0, "x..x..x...x..x..")},
    {"GUAGUANCÓ", G6("x.......x.......", 0, "x..x...x...x.x..", 0, 0, "..x..x.x..x..x.x"),
                   G6("x.......x.......", 0, "x..x...x...x.x..", "x.x.x.x.x.x.x.x.", 0, "..x..x.x..x..x.x")},
    {"DEEP HOUSE", G6("x...x...x...x...", 0, "....x.......x...", "..x...x...x...x.", 0, "...x..x....x..x."),
                    G6("x...x...x...x...", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", "..x...x...x...x.", "...x..x....x..x.")},
    {"JACKIN'", G6("x...x...x...x...", "....x.......x..g", "....x.......x...", "x.xxx.xxx.xxx.xx", 0, 0),
                 G6("x...x...x...x.x.", "....x.......x..g", "....x.......x...", "x.xxx.xxx.xxx.xx", "..x...x...x...x.", 0)},
    {"ROLLING", G6("x...x...x...x...", 0, "....x.......x...", "x.xxx.xxx.xxx.xx", 0, 0),
                 G6("x...x...x...x...", "............x...", "....x.......x...", "x.xxx.xxx.xxx.xx", "..x...x...x...x.", 0)},
    {"PSY", G6("x...x...x...x...", 0, "....x.......x...", "..xx..xx..xx..xx", 0, "..x...x...x...x."),
             G6("x...x...x...x...", "..............xx", "....x.......x...", "..xx..xx..xx..xx", "..x...x...x...x.", "..x...x...x...x.")},
    {"JUKE", G6("x..x..x.x..x..x.", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", 0, 0),
              G6("x..x..x.x..x.xx.", 0, "....x.......x...", "xgxgxgxgxgxgxgxg", 0, 0)},
    {"FOOTWORK 2", G6("x...x..x..x.x...", 0, "........x.......", "x.x.x.x.x.x.x.x.", 0, "..x..x...x..x..."),
                    G6("x...x..x..x.x...", 0, "........x.....xx", "xgxgxgxgxgxgxgxg", 0, "..x..x...x..x...")},
    {"HALF-STEP", G6("x...............", "........x.......", 0, "x.x.x.x.x.x.x.x.", 0, 0),
                   G6("x.........x.....", "........x.....g.", 0, "x.x.x.x.x.x.x.x.", 0, 0)},
    {"ROLLER", G6("x.........x..x..", "....x..g....x...", 0, "xgxgxgxgxgxgxgxg", 0, 0),
                G6("x.........x..x..", "....x..g.g..x..g", 0, "xgxgxgxgxgxgxgxg", "..............x.", 0)},
};
enum { GV_STR8, GV_DREAMY, GV_DISCO, GV_HALF, GV_BOSSA, GV_FUNK, GV_MOTORIK, GV_BOOMBAP, GV_LOFI, GV_MACHINE, GV_SHAKER,
       GV_BREAK, GV_TRAP, GV_NEWWAVE, GV_AFRO, GV_MOTOWN,
       GV_AMEN, GV_2STEP_DNB, GV_HOUSE, GV_TRANCE, GV_UKG, GV_BIGBEAT, GV_TRIP, GV_TECHNO, GV_FOOT,
       GV_MARCH, GV_POLKA, GV_WALTZ, GV_SWING, GV_SLOWROCK, GV_ROCKROLL, GV_COUNTRY, GV_SAMBA, GV_TANGO, GV_CHACHA, GV_RUMBA,
       GV_PARADE, GV_CADENCE, GV_SOUSA, GV_POLKA2, GV_HOP, GV_BEERHALL, GV_BRUSHWALTZ, GV_VIENNESE,
       GV_JAZZWALTZ, GV_MUSETTE, GV_BRUSHES, GV_SHUFFLE, GV_BIGBAND, GV_TWOBEAT, GV_DOOWOP, GV_BLUES128,
       GV_PROM, GV_TRAINBEAT, GV_JIVE, GV_STOMP, GV_RRBACKBEAT, GV_CTRAIN, GV_CSHUFFLE, GV_CBRUSH,
       GV_BOOMCHICKA, GV_BATUCADA, GV_PAGODE, GV_SAMBAREGGAE, GV_PARTIDOALTO, GV_BOSSA2, GV_BRUSHBOSSA, GV_BAIAO,
       GV_MARCATO, GV_MILONGA, GV_SINCOPA, GV_CHACHA2, GV_GUIRO, GV_MAMBO, GV_BOLERO, GV_SON,
       GV_GUAGUANCO, GV_DEEPHOUSE, GV_JACKIN, GV_ROLLING, GV_PSY, GV_JUKE, GV_FOOT2, GV_HALFSTEP,
       GV_ROLLER };
/* the written bass lines: R the root (the chord's bass note), 5 its fifth, 8 the octave up, 3 the chord's third, 7 its
 * seventh, L the root an octave down, A an approach to the next chord, P a passing note towards it, d a dead note,
 * - hold, . rest (a bar; the chord under each step) */
static const char *const BPAT[] = {
    "R-----5-8---3-A-",   /* 0 MELODIC */
    "R-----R-----5-A-",   /* 1 TRESILLO */
    "R.dR..8dR..R.5A.",   /* 2 FUNK 16 */
    "R-.8.5R-.R.8..A.",   /* 3 MOTOWN */
    "R.8.R.8.5.8.A.P.",   /* 4 DISCO RUN */
    "R..R..R...5..8A.",   /* 5 SYNCOPATED */
    "R..R..R.d.R..8A.",   /* 6 LOCKED */
    "R-----5-5-----A-",   /* 7 BOSSA */
    "R------.R-R-----",   /* 8 HIP HOP */
    "R.3.5.8.5.3.R.A.",   /* 9 ARPEGGIO */
    "..R...R...R...R.",   /* 10 OFFBEAT */
    "R-----------.-5-",   /* 11 SPARSE */
    "R.8.R.8.R.8.R.8.",   /* 12 OCTAVES */
    ".RRR.RRR.RRR.RRR",   /* 13 ROLLING (trance, techno) */
    "R---------------",   /* 14 REESE (held the bar) */
    "R-------R--5-A-.",   /* 15 DNB */
    "R..R.....R..5.A.",   /* 16 2-STEP */
    "R.R.R.R.R.R.R.R.",   /* 17 DRIVE (synthwave 8ths) */
    "R..R..R...R..R..",   /* 18 FOOTWORK (the kicks') */
    "R.......5.......",   /* 19 MARCH (oom ... oom) */
    "R...5...R...5...",   /* 20 BOOM-CHICK (polka, country: root, fifth) */
    "R-------....",       /* 21 WALTZ (3/4: the oom) */
    "R.......5...",       /* 22 WALTZ 2 */
    "R..5..8..5..",       /* 23 SLOW ROCK (12/8: up the chord on the beats) */
    "R.3.5.6.8.6.5.3.",   /* 24 BOOGIE */
    "R-.5R-.5R-.5R-.A",   /* 25 SAMBA */
    "R..R5...R..R5...",   /* 26 HABANERA (tango) */
    "R.....5.5.....A.",   /* 27 TUMBAO (cha-cha) */
    /* (Nov 29, the variety pass: two more for each of the CLASSICS) */
    "R...3...5...A...", /* 28 TUBA RUN (march) */
    "R.......5...3.P.", /* 29 SOUSA (march) */
    "R...5...8...5...", /* 30 OOM-PAH UP (polka) */
    "R...5...R...3.A.", /* 31 OOM-PAH WALK (polka) */
    "R...3...5...",     /* 32 UP THE CHORD (waltz, 3/4) */
    "R.......5.A.",     /* 33 WALTZ LEAD-IN (3/4) */
    "R-------5-------", /* 34 TWO-FEEL (swing) */
    "R...3...5...A...", /* 35 WALK UP (swing) */
    "R.....5..A..",     /* 36 DOO-WOP (12/8) */
    "R..R..5..5..",     /* 37 DOUBLED (12/8) */
    "R.3.5.6.7.6.5.3.", /* 38 WALKING BOOGIE (with the 7th) */
    "R...R.5.6...5.A.", /* 39 JUMP (rock & roll) */
    "R.......5...P.A.", /* 40 ALTERNATING WALK (country) */
    "R...5...R.3.5.A.", /* 41 BOOM-CHICK WALK (country) */
    "R..R5..5R..R5..A", /* 42 SURDO (samba) */
    "R-.8R-.5R-.8R-.A", /* 43 SAMBA OCTAVES */
    "R-----R-5-----5-", /* 44 BOSSA 2 */
    "R-.5--R-5-.R--A-", /* 45 BOSSA PUSH */
    "R...R...5...R...", /* 46 MARCATO (tango) */
    "R..R..R.5...A...", /* 47 3-3-2 (tango) */
    "R...5...R...5.5.", /* 48 CHA-CHA-CHÁ */
    "R.....5.5...5.5.", /* 49 TUMBAO 2 */
    "R.......5...5...", /* 50 BOLERO */
    "R..5....R..5..A.", /* 51 SON (rumba) */
};
/* the written chord rhythms: X x a chord (accented), u a soft upstroke, s a short stab, # a gated hit, 1..5 one voice
 * (an arpeggio), - hold, . rest (a bar) */
static const char *const CPAT[] = {
    "x..x..x...x..x..",   /* 0 BOSSA */
    "x-----x-----x---",   /* 1 TRESILLO */
    "x-....x-........",   /* 2 CHARLESTON */
    "x-------..x-x---",   /* 3 PIANO POP */
    "..ss..s...ss..s.",   /* 4 SKANK */
    "X.uux.u.x.uux.u.",   /* 5 16TH STRUM */
    "#.##.##.#.##.##.",   /* 6 GATED */
    "##.#.##.##.#.##.",   /* 7 GATED 2 */
    "#.#.##.#.#.###.#",   /* 8 GATED 3 */
    ".s.ss.s..s.ss.s.",   /* 9 AFRO */
    "1234543212345432",   /* 10 RIPPLE */
    "4.3.2.1.2.3.4.3.",   /* 11 ARP DOWN */
    "1.3.2.4.1.3.2.4.",   /* 12 FINGERPICK */
    "s..s..s...s..s..",   /* 13 STABS */
    "..s...s...s...s.",   /* 14 OFFBEAT STAB (house, techno) */
    "X.ssx.ssx.ssx.ss",   /* 15 TRANCE GATE */
    "x..x....x..x..x.",   /* 16 2-STEP */
    "x.x.x.x.x.x.x.x.",   /* 17 EIGHTS (eurobeat) */
    "....x.......x...",   /* 18 PAH (march, country: on 2 and 4) */
    "....x...x...",       /* 19 PAH PAH (waltz) */
    "1...3...2...",       /* 20 MUSIC BOX (waltz, up the chord) */
    "x..x..x..x..",       /* 21 TRIPLETS (slow rock: the beats) */
    "123123123123",       /* 22 TRIPLET ARP (slow rock) */
    "x...x...x...x...",   /* 23 FOUR (swing's comping) */
    "x.x..x.x.x.x..x.",   /* 24 PARTIDO (samba) */
    "x..xx...x..xx...",   /* 25 HABANERA (tango) */
    "x.x.x..x.x.x..x.",   /* 26 MONTUNO (cha-cha, rumba) */
    /* (Nov 29, the variety pass) */
    "..x...x...x...x.", /* 27 AFTERBEATS (march, rock & roll) */
    "X-..x...X-..x...", /* 28 FANFARE (march) */
    "..s...s...s...ss", /* 29 PAH PAH-PAH (polka) */
    "..x.u.x...x.u.x.", /* 30 BELLOWS (polka) */
    "1.2.3.4.3.2.",     /* 31 RIPPLE (3/4) */
    "....x.u.x.u.",     /* 32 LILT (3/4) */
    "x.....x.......x.", /* 33 PUSHES (swing) */
    "...x.......x....", /* 34 ANTICIPATIONS (swing) */
    "xxxxxxxxxxxx",     /* 35 TRIPLET PIANO (12/8) */
    "123432123432",     /* 36 ARPEGGIO (12/8) */
    "x.xx.xx.x.xx.xx.", /* 37 BOOGIE PIANO */
    "s...s.s.s...s.s.", /* 38 STOMP */
    "x.u.x.u.x.u.x.u.", /* 39 BOOM-CHICKA STRUM (country) */
    "x.x..x.x..x.x.x.", /* 40 TAMBORIM (samba) */
    "X.ux.u.xX.ux.u.x", /* 41 CAVAQUINHO (samba) */
    "..x..x...x..x...", /* 42 BOSSA 2 */
    "x..x...x..x.x...", /* 43 CLAVE (bossa, rumba) */
    "X...X...X...X...", /* 44 MARCATO (tango) */
    "x..x..x.x.......", /* 45 3-3-2 (tango) */
    "x...x...x...x.x.", /* 46 CHA-CHA-CHÁ */
    ".x.x.x.x.x.x.x.x", /* 47 GUAJEO (cha-cha) */
    "1..2..3.4..3..2.", /* 48 REQUINTO (bolero) */
};
#define CP(k) (CR_PAT + (k))
#define BP(k) (BM_PAT + (k))
/* each genre: a tempo (lo + 2 x 0..n-1), a swing (lo + 0..sw-1), DRUMS' kits and PERC's (CK_PRESETS' numbers), how
 * often half time, slow chords (a bar each), a written groove, the bass leaning into the next chord; its grooves,
 * hats, chord rhythms, bass jobs and lead rhythms to roll from; rich: the scale's chords as 7ths */
static const struct {
    uint8_t bpm, n, swing, sw, kit[8], pkit[8];   /* (Nov 29: 8 each, was 4) */
    uint8_t half, slow, written, appr, rich;
    uint8_t grooves[8], hat[4], crhy[8], bmode[8], rhy[4];   /* (Nov 29: 8 slots, was 6) */
    uint8_t kn[2], pk[2], sk[2], w[16];
    uint8_t floor, ghost, clap, rl[2];                    /* (Nov 29: what was by name before) the chance of four on the
                                                           * floor (the beats generated), of ghost snares; the backbeat (0
                                                           * the snare, 1 half the time a snare + clap, 2 a clap mostly);
                                                           * hat rolls: lo + 0..n-1 (+1 in the chorus), none if both 0 */
    uint8_t meter;                                        /* (Nov 29, the CLASSICS) 0 4/4, 1 3/4 (bars of 12 16ths), 2 12/8
                                                           * (bars of 12 triplet 8ths: the tracks' DIV 8T); its written
                                                           * grooves, bass lines and chord rhythms 12 steps */
} STYLE[ST_N] = {
    /* (Spelunkr: the drums the sampled kits, CK_PRESETS 40.. CRATE BEDROOM VAPOR 808 LINN GATED NES GAMEBOY SNES; Dec 8: the
     * scrapped ones' places taken by the synthesized: 54 HARAJUKU 51 SHIBUYA 84 57 NES KIT 58 GB KIT 59 SNES KIT 52 MACROSS CLUB,
     * FM EIGHT / NINE's too) */
    {116, 18, 0, 1, {57, 58, 59, 16, 13, 26, 20, 36}, {32, 26, 13, 27, 20, 36, 57, 58}, 0, 30, 25, 20, 0,       /* CHIPTUNE 116..150 */
     {GV_STR8, GV_MOTORIK, GV_DISCO, GV_STR8, GV_MOTORIK, GV_DISCO, GV_DISCO, GV_MOTORIK}, {1, 1, 3, 0},
     {CR_ARP, CR_ARP, CR_STAB, CR_HELD, CP(10), CP(11), CP(11), CP(10)}, {BM_OCTAVE, BM_OCTAVE, BM_GROOVE, BM_KICK, BP(12), BP(4), BP(4), BP(12)}, {4, 5, 4, 2},
     {2, 3}, {3, 3}, {8, 9}, {0, 0, 2, 2, 0, 0, 3, 2, 4, 0, 4, 2, 0, 1, 3, 1}, 25, 0, 0, {0, 2}},
    {70, 11, 8, 18, {54, 41, 54, 17, 25, 40, 18, 5}, {31, 22, 5, 1, 17, 23, 25, 41}, 75, 75, 40, 30, 1,        /* CHILLWAVE 70..90 */
     {GV_HALF, GV_DREAMY, GV_SHAKER, GV_MACHINE, GV_HALF, GV_DREAMY, GV_MACHINE, GV_SHAKER}, {0, 2, 3, 0},
     {CR_HELD, CR_HELD, CR_PUSH, CP(6), CP(10), CP(3), CP(3), CP(10)}, {BM_KICK, BM_808, BM_OCTAVE, BM_GROOVE, BP(11), BP(0), BP(0), BP(11)}, {0, 1, 2, 3},
     {1, 2}, {2, 3}, {4, 5}, {0, 0, 1, 2, 0, 1, 2, 3, 0, 1, 4, 3, 1, 0, 2, 1}, 0, 40, 1, {0, 0}},
    {96, 15, 0, 14, {51, 44, 54, 8, 7, 54, 1, 52}, {26, 15, 52, 7, 8, 54, 11, 52}, 30, 50, 35, 15, 0,        /* ELECTRO / 808 96..124 */
     {GV_MACHINE, GV_TRAP, GV_BREAK, GV_NEWWAVE, GV_MACHINE, GV_TRAP, GV_NEWWAVE, GV_BREAK}, {1, 3, 1, 0},
     {CR_STAB, CR_OFF, CR_OFF, CR_HELD, CP(6), CP(13), CP(13), CP(6)}, {BM_808, BM_808, BM_KICK, BM_GROOVE, BP(5), BP(8), BP(8), BP(5)}, {6, 7, 6, 3},
     {3, 3}, {3, 3}, {6, 7}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 0, 2, {1, 2}},
    {72, 11, 28, 30, {40, 41, 40, 6, 9, 18, 38, 31}, {38, 10, 29, 21, 9, 18, 31, 40}, 10, 60, 40, 55, 1,      /* LO-FI 72..92, swung */
     {GV_BOOMBAP, GV_LOFI, GV_BOSSA, GV_BOOMBAP, GV_LOFI, GV_BOOMBAP, GV_BOSSA, GV_LOFI}, {0, 0, 3, 2},
     {CR_PUSH, CR_HELD, CR_PUSH, CR_STAB, CP(2), CP(3), CP(3), CP(2)}, {BM_KICK, BM_WALK, BM_WALK, BM_GROOVE, BP(8), BP(0), BP(0), BP(8)}, {0, 1, 2, 3},
     {2, 3}, {3, 2}, {5, 4}, {0, 0, 1, 3, 0, 1, 2, 4, 2, 3, 6, 3, 0, 1, 3, 2}, 0, 100, 0, {0, 0}},
    {62, 12, 4, 12, {54, 41, 51, 54, 25, 17, 44, 24}, {25, 17, 24, 18, 22, 23, 54, 41}, 70, 80, 65, 35, 1,      /* VAPORWAVE: (never its own song now:
                                                                                  * another genre's, VAPOR on; kept for the
                                                                                  * ids) */
     {GV_HALF, GV_DREAMY, GV_LOFI, GV_BOOMBAP, GV_BOSSA, GV_MACHINE, GV_MACHINE, GV_BOSSA}, {0, 2, 0, 3},
     {CR_HELD, CR_HELD, CP(6), CP(7), CP(3), CP(10), CP(10), CP(3)}, {BM_808, BM_KICK, BP(11), BP(0), BP(7), BP(8), BP(8), BP(7)}, {0, 1, 2, 3},
     {1, 2}, {2, 3}, {4, 5}, {0, 0, 1, 2, 0, 1, 2, 3, 0, 1, 4, 3, 1, 0, 2, 1}, 0, 40, 1, {0, 0}},
    {96, 13, 0, 8, {51, 44, 15, 40, 31, 32, 30, 41}, {15, 32, 31, 30, 51, 10, 44, 54}, 5, 40, 85, 65, 1,        /* CITY POP 96..120 */
     {GV_DISCO, GV_MOTOWN, GV_FUNK, GV_STR8, GV_BOSSA, GV_NEWWAVE, GV_NEWWAVE, GV_BOSSA}, {1, 0, 3, 1},
     {CP(13), CP(3), CP(5), CR_PUSH, CP(0), CP(9), CP(9), CP(0)}, {BP(3), BP(12), BP(5), BP(0), BP(6), BP(4), BP(4), BP(6)}, {6, 0, 7, 2},
     {2, 3}, {3, 3}, {6, 7}, {0, 0, 2, 2, 0, 0, 3, 2, 2, 0, 3, 2, 0, 1, 2, 1}, 0, 0, 1, {0, 0}},
    {110, 10, 0, 6, {15, 51, 44, 15, 32, 52, 8, 40}, {15, 32, 8, 26, 52, 52, 51, 10}, 0, 20, 85, 60, 1,        /* FUTURE FUNK 110..128 */
     {GV_DISCO, GV_DISCO, GV_FUNK, GV_MOTORIK, GV_BREAK, GV_AFRO, GV_AFRO, GV_BREAK}, {1, 1, 3, 0},
     {CP(6), CP(7), CP(8), CP(13), CP(5), CR_OFF, CR_OFF, CP(5)}, {BP(4), BP(12), BP(2), BP(6), BP(3), BM_OCTAVE, BM_OCTAVE, BP(3)}, {4, 6, 7, 5},
     {3, 2}, {3, 3}, {8, 7}, {0, 0, 1, 1, 2, 0, 1, 2, 3, 0, 1, 2, 2, 0, 1, 2}, 75, 0, 2, {0, 0}},
    /* (Nov 29: the new genres; CK_PRESETS 48 CLUB 909 49 BREAKS (sampled, Nov 29); 2 HARD DOCK 3 GRIT 4 HULL METAL 6 BOOM BAP 7 TELEMETRY 8 ELECTRO 9 DUST 10 TRIBAL
     * 11 MINIMAL 12 FORGE 15 DISCO 16 GLITCH HOP 18 TAPE DECK 28 FOUNDRY 30 FM ROCK 32 FM FUNK 33 FM EIGHT 35 SID ROCK
     * 38 SID JAZZ 39 SID BREAKS, the sampled 40..47) */
    {160, 9, 0, 6, {49, 40, 49, 39, 6, 9, 18, 3}, {10, 49, 9, 18, 39, 6, 40, 22}, 0, 85, 90, 40, 1,         /* JUNGLE 160..176: the breaks, rolling pads */
     {GV_AMEN, GV_AMEN, GV_BREAK, GV_AMEN, GV_BIGBEAT, GV_2STEP_DNB, GV_2STEP_DNB, GV_BIGBEAT}, {1, 3, 1, 0},
     {CR_HELD, CR_HELD, CP(10), CR_PUSH, CP(3), CP(1), CP(1), CP(3)}, {BP(14), BP(14), BP(11), BM_808, BP(15), BP(0), BP(0), BP(15)}, {0, 1, 6, 3},
     {2, 2}, {3, 3}, {6, 5}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 30, 0, {1, 2}},
    {170, 4, 0, 1, {49, 52, 8, 49, 39, 2, 7, 11}, {11, 7, 49, 16, 8, 39, 2, 52}, 0, 90, 90, 30, 0,            /* DRUM & BASS 170..176 */
     {GV_2STEP_DNB, GV_2STEP_DNB, GV_AMEN, GV_ROLLER, GV_BREAK, GV_HALFSTEP, GV_2STEP_DNB, GV_ROLLER}, {1, 1, 3, 0},
     {CR_HELD, CP(6), CR_STAB, CR_HELD, CP(13), CP(11), CP(11), CP(13)}, {BP(15), BP(14), BP(15), BM_808, BP(11), BP(14), BP(11), BM_808}, {6, 7, 0, 3},
     {1, 2}, {3, 3}, {6, 5}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 0, 0, {1, 2}},
    {120, 5, 0, 12, {52, 52, 15, 51, 8, 11, 0, 44}, {52, 15, 10, 32, 11, 51, 0, 22}, 0, 50, 95, 40, 1,       /* HOUSE 120..128 */
     {GV_HOUSE, GV_HOUSE, GV_DISCO, GV_DEEPHOUSE, GV_HOUSE, GV_JACKIN, GV_DEEPHOUSE, GV_JACKIN}, {2, 2, 3, 1},
     {CP(14), CP(14), CP(4), CR_HELD, CP(13), CP(3), CP(3), CP(13)}, {BP(10), BP(10), BP(6), BP(5), BP(12), BP(4), BP(4), BP(12)}, {6, 7, 4, 0},
     {3, 2}, {3, 3}, {8, 7}, {0, 0, 1, 1, 2, 0, 1, 2, 3, 0, 1, 2, 2, 0, 1, 2}, 100, 0, 2, {0, 0}},
    {134, 4, 0, 1, {52, 52, 54, 44, 8, 0, 2, 54}, {52, 11, 8, 7, 0, 54, 22, 44}, 0, 80, 95, 20, 0,             /* TRANCE 134..140 */
     {GV_TRANCE, GV_TRANCE, GV_HOUSE, GV_ROLLING, GV_TRANCE, GV_PSY, GV_ROLLING, GV_PSY}, {1, 2, 1, 1},
     {CP(15), CP(15), CR_HELD, CP(6), CP(11), CP(10), CP(10), CP(11)}, {BP(13), BP(13), BP(10), BP(13), BP(12), BP(10), BP(12), BP(10)}, {4, 5, 6, 7},
     {3, 2}, {3, 3}, {8, 7}, {0, 0, 1, 1, 2, 0, 1, 2, 3, 0, 1, 2, 2, 0, 1, 2}, 100, 0, 2, {1, 2}},
    {130, 4, 30, 20, {52, 51, 52, 16, 11, 7, 54, 32}, {11, 52, 10, 32, 7, 16, 51, 31}, 0, 60, 90, 50, 1,      /* UK GARAGE 130..136, shuffled */
     {GV_UKG, GV_UKG, GV_UKG, GV_2STEP_DNB, GV_UKG, GV_FUNK, GV_FUNK, GV_2STEP_DNB}, {3, 1, 3, 0},
     {CP(16), CP(16), CP(13), CR_PUSH, CP(4), CR_HELD, CR_HELD, CP(4)}, {BP(16), BP(16), BP(14), BM_808, BP(5), BP(16), BP(5), BM_808}, {6, 7, 2, 3},
     {1, 2}, {3, 3}, {6, 7}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 30, 1, {0, 2}},
    {125, 7, 0, 10, {49, 49, 40, 6, 39, 3, 12, 52}, {49, 10, 9, 6, 39, 18, 40, 3}, 0, 50, 90, 40, 0,            /* BREAKBEAT 125..137 */
     {GV_BIGBEAT, GV_BREAK, GV_BIGBEAT, GV_AMEN, GV_FUNK, GV_BREAK, GV_FUNK, GV_AMEN}, {1, 0, 3, 1},
     {CP(13), CR_STAB, CR_OFF, CP(4), CP(6), CR_HELD, CR_HELD, CP(6)}, {BP(2), BP(5), BM_808, BP(6), BP(13), BP(12), BP(12), BP(13)}, {6, 7, 6, 2},
     {2, 3}, {3, 3}, {6, 7}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 30, 0, {1, 1}},
    {90, 15, 0, 1, {44, 51, 30, 35, 8, 54, 54, 1}, {44, 51, 54, 18, 8, 30, 52, 54}, 20, 70, 85, 20, 0,        /* SYNTHWAVE 90..118, gated */
     {GV_NEWWAVE, GV_STR8, GV_MOTORIK, GV_NEWWAVE, GV_HALF, GV_STR8, GV_HALF, GV_MOTORIK}, {0, 1, 0, 3},
     {CR_HELD, CP(6), CP(17), CP(11), CR_ARP, CP(3), CP(3), CR_ARP}, {BP(17), BP(17), BP(12), BM_OCTAVE, BP(0), BP(17), BP(0), BM_OCTAVE}, {2, 6, 0, 4},
     {2, 2}, {2, 3}, {4, 5}, {0, 0, 2, 2, 0, 0, 3, 2, 4, 0, 4, 2, 0, 1, 3, 1}, 20, 0, 0, {0, 1}},
    {150, 5, 0, 1, {52, 44, 52, 15, 51, 8, 30, 52}, {15, 52, 32, 51, 8, 52, 44, 10}, 0, 40, 95, 30, 0,         /* EUROBEAT 150..158 */
     {GV_DISCO, GV_HOUSE, GV_DISCO, GV_TRANCE, GV_DISCO, GV_HOUSE, GV_TRANCE, GV_HOUSE}, {1, 2, 1, 1},
     {CP(17), CP(14), CR_STAB, CP(6), CR_ARP, CP(17), CR_ARP, CP(6)}, {BP(12), BP(12), BM_OCTAVE, BP(17), BP(12), BP(4), BP(4), BP(17)}, {4, 5, 6, 7},
     {3, 2}, {3, 3}, {8, 7}, {0, 0, 1, 1, 2, 0, 1, 2, 3, 0, 1, 2, 2, 0, 1, 2}, 100, 0, 2, {0, 2}},
    {80, 8, 10, 20, {49, 40, 41, 49, 9, 18, 6, 14}, {9, 18, 49, 10, 14, 5, 40, 22}, 40, 80, 75, 30, 1,         /* TRIP-HOP 80..94 */
     {GV_TRIP, GV_TRIP, GV_HALF, GV_BOOMBAP, GV_LOFI, GV_TRIP, GV_LOFI, GV_BOOMBAP}, {0, 0, 3, 2},
     {CR_HELD, CR_HELD, CP(10), CR_PUSH, CP(12), CP(11), CP(11), CP(12)}, {BM_808, BP(11), BP(14), BM_KICK, BP(8), BP(0), BP(0), BP(8)}, {0, 1, 2, 3},
     {2, 2}, {2, 3}, {4, 5}, {0, 0, 1, 3, 0, 1, 2, 4, 2, 3, 6, 3, 0, 1, 3, 2}, 0, 70, 0, {0, 0}},
    {86, 6, 30, 25, {40, 6, 41, 38, 9, 49, 18, 31}, {9, 40, 6, 18, 38, 49, 31, 10}, 10, 60, 80, 50, 1,          /* BOOM BAP 86..96, swung */
     {GV_BOOMBAP, GV_BOOMBAP, GV_LOFI, GV_HALF, GV_BOOMBAP, GV_FUNK, GV_FUNK, GV_HALF}, {0, 0, 3, 1},
     {CR_PUSH, CP(2), CR_STAB, CR_HELD, CP(3), CP(13), CP(13), CP(3)}, {BP(8), BM_KICK, BM_WALK, BP(8), BP(11), BP(1), BP(1), BP(11)}, {0, 1, 2, 3},
     {2, 3}, {3, 2}, {5, 4}, {0, 0, 1, 3, 0, 1, 2, 4, 2, 3, 6, 3, 0, 1, 3, 2}, 0, 100, 0, {0, 0}},
    {126, 6, 0, 4, {52, 52, 11, 12, 2, 4, 28, 7}, {11, 52, 4, 12, 2, 28, 7, 22}, 0, 70, 95, 10, 0,           /* TECHNO 126..136 */
     {GV_TECHNO, GV_TECHNO, GV_HOUSE, GV_TECHNO, GV_MOTORIK, GV_TECHNO, GV_MOTORIK, GV_HOUSE}, {2, 1, 3, 2},
     {CP(14), CR_HELD, CP(6), CP(14), CP(13), CR_STAB, CR_STAB, CP(13)}, {BP(13), BP(10), BP(13), BM_808, BP(12), BP(14), BP(14), BP(12)}, {6, 7, 6, 7},
     {3, 2}, {3, 3}, {8, 7}, {0, 0, 1, 1, 2, 0, 1, 2, 3, 0, 1, 2, 2, 0, 1, 2}, 100, 0, 2, {1, 2}},
    {158, 3, 0, 8, {54, 54, 16, 52, 8, 11, 19, 3}, {11, 16, 54, 7, 52, 8, 19, 10}, 0, 80, 95, 30, 1,           /* FOOTWORK 158..162 */
     {GV_FOOT, GV_FOOT, GV_JUKE, GV_TRAP, GV_FOOT2, GV_FOOT, GV_JUKE, GV_FOOT2}, {1, 3, 1, 1},
     {CR_HELD, CP(13), CP(4), CR_STAB, CP(16), CR_HELD, CP(16), CR_STAB}, {BP(18), BM_808, BM_KICK, BP(18), BP(14), BM_808, BP(14), BM_KICK}, {6, 7, 1, 2},
     {3, 3}, {3, 3}, {6, 7}, {0, 0, 2, 4, 0, 0, 4, 3, 0, 2, 5, 4, 0, 2, 3, 1}, 0, 0, 2, {1, 2}},
    /* (Nov 29: the CLASSICS; kits 43 LINN 41 BEDROOM 40 CRATE 47 SNES 45 NES 15 DISCO 30 FM ROCK 35 SID ROCK 38 SID JAZZ,
     * PERC 10 TRIBAL 9 DUST; every one played from its written groove) */
    {112, 7, 0, 1, {51, 59, 41, 57, 30, 18, 40, 35}, {15, 10, 51, 40, 59, 41, 9, 31}, 0, 80, 100, 30, 0,          /* MARCH 112..124 */
     {GV_MARCH, GV_PARADE, GV_CADENCE, GV_SOUSA, GV_MARCH, GV_PARADE, GV_CADENCE, GV_SOUSA}, {0, 0, 0, 0},
     {CP(18), CP(14), CP(27), CP(28), CP(18), CR_HELD, CP(27), CP(28)}, {BP(19), BP(19), BP(20), BP(28), BP(29), BP(19), BP(28), BP(29)}, {8, 8, 9, 6},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {120, 11, 0, 1, {51, 41, 59, 40, 18, 30, 57, 29}, {15, 51, 40, 10, 29, 41, 9, 59}, 0, 70, 100, 20, 0,         /* POLKA 120..140 */
     {GV_POLKA, GV_POLKA2, GV_HOP, GV_BEERHALL, GV_POLKA, GV_POLKA2, GV_HOP, GV_BEERHALL}, {0, 0, 0, 0},
     {CP(14), CP(14), CP(4), CP(18), CP(29), CP(30), CP(13), CP(29)}, {BP(20), BP(20), BP(19), BP(30), BP(31), BP(20), BP(30), BP(31)}, {9, 9, 8, 4},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {120, 21, 0, 1, {51, 41, 59, 40, 31, 38, 18, 21}, {15, 51, 40, 10, 31, 41, 38, 9}, 0, 0, 100, 20, 0,          /* WALTZ 120..160, 3/4 */
     {GV_WALTZ, GV_BRUSHWALTZ, GV_VIENNESE, GV_JAZZWALTZ, GV_MUSETTE, GV_WALTZ, GV_BRUSHWALTZ, GV_VIENNESE}, {0, 0, 0, 0},
     {CP(19), CP(19), CP(20), CP(31), CR_HELD, CP(32), CP(20), CP(32)}, {BP(21), BP(22), BP(32), BP(33), BP(21), BP(22), BP(32), BP(33)}, {0, 1, 2, 3},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 1},
    {120, 21, 50, 10, {38, 41, 40, 51, 31, 9, 18, 59}, {9, 40, 41, 10, 31, 38, 51, 18}, 0, 60, 100, 60, 1,         /* SWING 120..160, swung */
     {GV_SWING, GV_BRUSHES, GV_SHUFFLE, GV_BIGBAND, GV_TWOBEAT, GV_SWING, GV_SHUFFLE, GV_BIGBAND}, {0, 0, 0, 0},
     {CP(23), CP(2), CP(23), CR_PUSH, CP(33), CP(34), CP(2), CP(33)}, {BM_WALK, BM_WALK, BM_WALK, BP(0), BP(34), BP(35), BM_WALK, BP(34)}, {10, 10, 1, 0},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {62, 8, 0, 1, {51, 41, 40, 59, 30, 18, 35, 31}, {15, 51, 40, 10, 41, 9, 31, 18}, 0, 0, 100, 30, 0,            /* SLOW ROCK 62..76, 12/8 */
     {GV_SLOWROCK, GV_DOOWOP, GV_BLUES128, GV_PROM, GV_SLOWROCK, GV_DOOWOP, GV_BLUES128, GV_PROM}, {0, 0, 0, 0},
     {CP(21), CP(22), CP(35), CP(36), CP(21), CR_HELD, CP(35), CP(36)}, {BP(23), BP(23), BP(21), BP(22), BP(36), BP(37), BP(36), BP(37)}, {2, 3, 0, 1},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 2},
    {150, 13, 50, 10, {40, 51, 30, 35, 18, 41, 9, 15}, {15, 40, 51, 10, 41, 9, 30, 18}, 0, 60, 100, 40, 0,       /* ROCK & ROLL 150..174, shuffled */
     {GV_ROCKROLL, GV_TRAINBEAT, GV_JIVE, GV_STOMP, GV_RRBACKBEAT, GV_ROCKROLL, GV_JIVE, GV_STOMP}, {0, 0, 0, 0},
     {CP(17), CP(18), CP(37), CP(38), CP(3), CP(27), CP(17), CP(37)}, {BP(24), BP(24), BP(12), BP(38), BP(39), BP(24), BP(38), BP(39)}, {10, 11, 6, 7},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {104, 14, 10, 10, {41, 51, 40, 59, 30, 18, 35, 9}, {15, 51, 40, 10, 41, 9, 29, 18}, 0, 70, 100, 40, 0,       /* COUNTRY 104..130 */
     {GV_COUNTRY, GV_CTRAIN, GV_CSHUFFLE, GV_CBRUSH, GV_BOOMCHICKA, GV_COUNTRY, GV_CTRAIN, GV_BOOMCHICKA}, {0, 0, 0, 0},
     {CP(18), CP(14), CP(39), CP(12), CP(5), CR_HELD, CP(39), CP(18)}, {BP(20), BP(20), BP(19), BP(40), BP(41), BP(20), BP(40), BP(41)}, {9, 8, 0, 1},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {96, 8, 0, 6, {40, 51, 41, 15, 10, 31, 18, 59}, {10, 15, 9, 40, 51, 41, 31, 32}, 0, 50, 100, 40, 1,             /* SAMBA 96..110 */
     {GV_SAMBA, GV_BATUCADA, GV_PAGODE, GV_SAMBAREGGAE, GV_PARTIDOALTO, GV_SAMBA, GV_BATUCADA, GV_PARTIDOALTO}, {0, 0, 0, 0},
     {CP(24), CP(24), CP(40), CP(41), CP(0), CP(5), CP(41), CP(40)}, {BP(25), BP(25), BP(1), BP(42), BP(43), BP(25), BP(42), BP(43)}, {11, 4, 6, 11},
     {2, 2}, {3, 3}, {4, 4}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {120, 11, 0, 6, {40, 41, 51, 38, 31, 9, 18, 59}, {10, 9, 40, 15, 31, 41, 51, 38}, 0, 60, 100, 40, 1,           /* BOSSA NOVA 120..140 */
     {GV_BOSSA, GV_BOSSA2, GV_BRUSHBOSSA, GV_BAIAO, GV_BOSSA, GV_BOSSA2, GV_BRUSHBOSSA, GV_BAIAO}, {0, 0, 0, 0},
     {CP(0), CP(0), CP(42), CP(43), CP(12), CR_HELD, CP(42), CP(43)}, {BP(7), BP(7), BP(1), BP(44), BP(45), BP(7), BP(44), BP(45)}, {0, 1, 11, 2},
     {1, 2}, {2, 3}, {4, 4}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {110, 9, 0, 1, {51, 41, 59, 40, 31, 18, 30, 21}, {15, 51, 40, 10, 41, 31, 9, 18}, 0, 70, 100, 50, 0,          /* TANGO 110..126 */
     {GV_TANGO, GV_MARCATO, GV_MILONGA, GV_SINCOPA, GV_TANGO, GV_MARCATO, GV_MILONGA, GV_SINCOPA}, {0, 0, 0, 0},
     {CP(25), CP(25), CP(44), CP(45), CP(23), CP(1), CP(44), CP(45)}, {BP(26), BP(26), BP(1), BP(46), BP(47), BP(26), BP(46), BP(47)}, {8, 11, 6, 7},
     {1, 1}, {1, 2}, {2, 2}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {112, 8, 0, 6, {40, 51, 41, 15, 10, 31, 32, 59}, {10, 15, 9, 40, 51, 41, 31, 32}, 0, 60, 100, 40, 0,           /* CHA-CHA 112..126 */
     {GV_CHACHA, GV_CHACHA2, GV_GUIRO, GV_MAMBO, GV_CHACHA, GV_CHACHA2, GV_GUIRO, GV_MAMBO}, {0, 0, 0, 0},
     {CP(26), CP(26), CP(46), CP(47), CP(13), CP(0), CP(46), CP(47)}, {BP(27), BP(27), BP(1), BP(48), BP(49), BP(27), BP(48), BP(49)}, {11, 6, 7, 8},
     {2, 2}, {3, 3}, {4, 4}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
    {96, 8, 0, 6, {40, 41, 51, 15, 10, 31, 9, 18}, {10, 9, 15, 40, 51, 41, 31, 38}, 0, 70, 100, 40, 1,             /* RUMBA 96..110 */
     {GV_RUMBA, GV_BOLERO, GV_SON, GV_GUAGUANCO, GV_RUMBA, GV_BOLERO, GV_SON, GV_GUAGUANCO}, {0, 0, 0, 0},
     {CP(26), CP(1), CP(48), CP(43), CP(0), CR_HELD, CP(48), CP(43)}, {BP(1), BP(27), BP(7), BP(50), BP(51), BP(1), BP(50), BP(51)}, {0, 11, 2, 1},
     {2, 2}, {3, 3}, {4, 4}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, {0, 0}, 0},
};
const char *const RS_GENRE_NAME[ST_N] = {"CHIPTUNE", "CHILLWAVE", "ELECTRO", "LO-FI", "VAPORWAVE", "CITY POP", "FUTURE FUNK",
                                         "JUNGLE", "DRUM & BASS", "HOUSE", "TRANCE", "UK GARAGE", "BREAKBEAT", "SYNTHWAVE",
                                         "EUROBEAT", "TRIP-HOP", "BOOM BAP", "TECHNO", "FOOTWORK",
                                         "MARCH", "POLKA", "WALTZ", "SWING", "SLOW ROCK", "ROCK & ROLL", "COUNTRY", "SAMBA",
                                         "BOSSA NOVA", "TANGO", "CHA-CHA", "RUMBA"};

/* ---------------------------------------------------------------- the chords */
static int32_t rs_root(const rs_ch_t *c) { return rsg.sc[c->deg % 7] + c->acc; }   /* semitones over the tonic */
/* the chord's notes as semitones over its root (n of them) */
static uint32_t rs_iv(const rs_ch_t *c, int8_t *iv)
{
    uint32_t k, n;
    if (c->q != Q_DIA) {
        n = QUAL[c->q].n;
        for (k = 0; k < n; k++)
            iv[k] = QUAL[c->q].iv[k];
        return n;
    }
    n = rsg.rich ? 4u : 3u;                               /* (the scale's own: stacked thirds) */
    for (k = 0; k < n; k++) {
        int32_t d = c->deg + 2 * (int32_t)k, s = rsg.sc[d % 7] + 12 * (d / 7);
        iv[k] = (int8_t)(s - rsg.sc[c->deg % 7]);
    }
    return n;
}
static int32_t rs_third(const rs_ch_t *c)                 /* the chord's third (or its sus), 7th: over its root */
{
    int8_t iv[4];
    uint32_t n = rs_iv(c, iv), k;
    for (k = 0; k < n; k++)
        if (iv[k] % 12 >= 2 && iv[k] % 12 <= 5) return iv[k] % 12;
    return 4;
}
static int32_t rs_fifth(const rs_ch_t *c)                 /* (its own: a diminished chord's, the scale's own) */
{
    int8_t iv[4];
    uint32_t n = rs_iv(c, iv), k;
    for (k = 0; k < n; k++)
        if (iv[k] % 12 >= 6 && iv[k] % 12 <= 8) return iv[k] % 12;
    return 7;
}
static int32_t rs_seventh(const rs_ch_t *c)
{
    int8_t iv[4];
    uint32_t n = rs_iv(c, iv), k;
    for (k = 0; k < n; k++)
        if (iv[k] % 12 >= 9) return iv[k] % 12;
    return 10;
}
static int32_t rs_bassnote(const rs_ch_t *c)              /* the chord's bass (a slash chord: its third or fifth) */
{
    return rs_root(c) + (c->inv == 1u ? rs_third(c) : c->inv == 2u ? rs_fifth(c) : 0);
}
/* a progression from its text (PROGS): its mode, four chords; 0 if it doesn't read */
static int rs_parse(const char *s, rs_ch_t *out, uint32_t *mode)
{
    static const char MC[RM_N] = {'m', 'd', 'M', 'x', 'l'};
    uint32_t n = 0, m, k;
    if (!s || !s[0] || s[1] != ':')
        return 0;
    for (m = 0; m < RM_N && MC[m] != s[0]; m++)
        ;
    if (m == RM_N)
        return 0;
    *mode = m;
    s += 2;
    while (*s && n < 4u) {
        rs_ch_t c = {0, 0, Q_MAJ, 0};
        uint32_t best = 0, bl = 0;
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '~') { c.q = Q_DIA; s++; }
        if (*s == 'b') { c.acc = -1; s++; } else if (*s == '#') { c.acc = 1; s++; }
        if (*s < '1' || *s > '7') return 0;
        c.deg = (int8_t)(*s++ - '1');
        for (k = 1; k < Q_N && c.q != Q_DIA; k++) {        /* (the longest quality that matches) */
            uint32_t l = (uint32_t)strlen(QUAL[k].s);
            if (l > bl && !strncmp(s, QUAL[k].s, l)) { best = k; bl = l; }
        }
        if (bl) { c.q = (uint8_t)best; s += bl; }
        else if (c.q != Q_DIA && *s == 'm') { c.q = Q_MIN; s++; }
        if (*s == '/') { c.inv = (uint8_t)(s[1] == '3' ? 1 : s[1] == '5' ? 2 : 0); s += 2; }
        if (*s && *s != ' ') return 0;
        out[n++] = c;
    }
    if (!n) return 0;
    for (k = n; k < 4u; k++)                              /* (two chords: twice; three: the last held on) */
        out[k] = n == 2u ? out[k - 2u] : out[n - 1u];
    return 1;
}
static const rs_ch_t *rs_chd(uint32_t sec, uint32_t i)   /* the chord under step i of section sec */
{
    static rs_ch_t home;
    uint32_t n = (i % rsg.len) / rsg.hr % 4u;
    if (sec == RS_BRIDGE) return &rsg.prog[2][n];
    if (sec == RS_BUILD) return &rsg.prog[0][2u + n / 2u];      /* (the verse's last two, leaning into the chorus) */
    if (sec == RS_OUTRO && n == 3u) {                            /* (the outro: home on the tonic) */
        home = rsg.prog[0][0];
        home.deg = 0; home.acc = 0; home.inv = 0;
        if (home.q == Q_7 || home.q == Q_9 || home.q == Q_13 || home.q == Q_SUS4 || home.q == Q_7SUS4) home.q = Q_DIA;
        return &home;
    }
    return &rsg.prog[sec == RS_CHORUS][n];
}
static int32_t rs_chord(uint32_t sec, uint32_t i) { return rs_chd(sec, i)->deg; }   /* (its scale degree: the lead's) */
static int rs_in_scale(int32_t n)
{
    int32_t pc = ((n - rsg.tonic) % 12 + 12) % 12, k;
    for (k = 0; k < 7; k++)
        if (rsg.sc[k] == pc) return 1;
    return 0;
}
/* the lead's note over a chord: on the beat onto the chord's nearest tone; off it, a note a semitone from a tone of the
 * chord that isn't the scale's (a borrowed chord) moved onto it */
static int32_t rs_fit(int32_t n, const rs_ch_t *c, int onbeat)
{
    int8_t iv[4];
    uint32_t k, nv = rs_iv(c, iv);
    int32_t r = rsg.tonic + rs_root(c), best = n, bd = 99;
    for (k = 0; k < nv; k++) {
        int32_t pc = ((r + iv[k]) % 12 + 12) % 12, d = ((pc - n) % 12 + 12) % 12;
        int32_t dd = d > 6 ? d - 12 : d;                  /* (-5..6: up or down to it) */
        if (!onbeat && (rs_in_scale(n) || (dd != 1 && dd != -1)) && !(!rs_in_scale(n) && bs_abs(dd) <= 2))
            continue;
        if (bs_abs(dd) < bs_abs(bd) || (bs_abs(dd) == bs_abs(bd) && dd < bd)) { bd = dd; best = n + dd; }
    }
    if (!onbeat && rs_in_scale(n)) {                      /* (a scale note clashing with a borrowed tone: onto it) */
        for (k = 0; k < nv; k++) {
            int32_t t = r + iv[k], d = ((t - n) % 12 + 12) % 12;
            if (!rs_in_scale(t) && (d == 1 || d == 11)) return n + (d == 1 ? 1 : -1);
        }
        return n;
    }
    return bd == 99 ? n : best;
}
/* the voicing (after JAMTRACK: the chords move as little as they can): the chord's notes stacked from each of its
 * tones as the lowest, in 50..80, the one nearest the last; v (n notes) in, the new out */
static uint32_t rs_voice(const rs_ch_t *c, uint8_t *v, uint32_t pn)
{
    int8_t iv[4];
    uint32_t nv = rs_iv(c, iv), r, k, best = 0x7FFFFFFFu;
    int32_t root = rsg.tonic + rs_root(c), lo;
    uint8_t out[4], cand[4];
    for (r = 0; r < nv; r++)
        for (lo = 50; lo < 62; lo++) {
            int32_t p0 = root + iv[r], cost = 0;
            if (((p0 - lo) % 12 + 12) % 12) continue;     /* (the lowest note: tone r at lo) */
            cand[0] = (uint8_t)lo;
            for (k = 1; k < nv; k++) {
                int32_t p = root + iv[(r + k) % nv];
                while (p <= cand[k - 1u]) p += 12;
                while (p - 12 > cand[k - 1u]) p -= 12;
                cand[k] = (uint8_t)p;
            }
            if (cand[nv - 1u] > 84) continue;
            for (k = 0; k < nv; k++) {                     /* (each note to the last voicing's nearest, and back) */
                uint32_t j, m = 99;
                for (j = 0; j < pn; j++) m = (uint32_t)bs_abs((int32_t)cand[k] - v[j]) < m ? (uint32_t)bs_abs((int32_t)cand[k] - v[j]) : m;
                cost += (int32_t)m;
            }
            for (k = 0; k < pn; k++) {
                uint32_t j, m = 99;
                for (j = 0; j < nv; j++) m = (uint32_t)bs_abs((int32_t)cand[j] - v[k]) < m ? (uint32_t)bs_abs((int32_t)cand[j] - v[k]) : m;
                cost += (int32_t)m;
            }
            if ((uint32_t)cost < best) { best = (uint32_t)cost; memcpy(out, cand, nv); }
        }
    if (best == 0x7FFFFFFFu) {                            /* (nothing fit: root position, moved into range) */
        for (k = 0; k < nv; k++) {
            int32_t p = root + iv[k];
            while (p > 80) p -= 12;
            while (p < 50) p += 12;
            out[k] = (uint8_t)p;
        }
    }
    memcpy(v, out, nv);
    return nv;
}
/* scale and chord tones of the song (tests: every melodic note is one of them) */
static uint16_t rs_song_pcs(void)
{
    uint16_t m = 0;
    uint32_t p, c, k;
    for (k = 0; k < 7u; k++)
        m |= (uint16_t)(1u << ((rsg.tonic + rsg.sc[k]) % 12));
    for (p = 0; p < 3u; p++)
        for (c = 0; c < 4u; c++) {
            int8_t iv[4];
            uint32_t n = rs_iv(&rsg.prog[p][c], iv);
            const rs_ch_t *ch = &rsg.prog[p][c];
            for (k = 0; k < n; k++)
                m |= (uint16_t)(1u << (((rsg.tonic + rs_root(ch) + iv[k]) % 12 + 12) % 12));
            m |= (uint16_t)(1u << (((rsg.tonic + rs_bassnote(ch)) % 12 + 12) % 12));
        }
    {                                                     /* (the outro's home chord) */
        int8_t iv[4];
        const rs_ch_t *h = rs_chd(RS_OUTRO, 3u * rsg.hr);
        uint32_t n = rs_iv(h, iv);
        for (k = 0; k < n; k++)
            m |= (uint16_t)(1u << (((rsg.tonic + rs_root(h) + iv[k]) % 12 + 12) % 12));
    }
    return m;
}

/* ---------------------------------------------------------------- the lead's hooks */
/* item 4, a hook: a bar's rhythm (the style's) and a contour (small steps, a repeat, one leap; the chorus's tighter
 * and more repetitive), sung as is, then answered */
static void rs_motif_make(rs_motif_t *m, uint32_t row, uint32_t chorus)
{
    static const uint8_t LEAD_RHYTHM[8][16] = {           /* 1 a note, 2 held on (a tie); 0 rest */
        {1, 0, 0, 0, 1, 2, 0, 0, 1, 0, 0, 1, 1, 2, 2, 0},   /* 0..3: sparse, a singer's (lo-fi, chillwave) */
        {1, 2, 2, 0, 0, 0, 1, 0, 1, 2, 0, 0, 0, 0, 0, 0},
        {1, 0, 0, 1, 0, 0, 1, 2, 2, 0, 0, 0, 1, 2, 2, 2},
        {0, 0, 1, 0, 1, 0, 0, 0, 1, 2, 2, 0, 0, 0, 1, 0},
        {1, 1, 1, 0, 1, 1, 0, 1, 1, 2, 1, 1, 1, 1, 2, 0},   /* 4, 5: busy 16ths, a game's (chip) */
        {1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 2, 2, 2},
        {1, 0, 1, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0},   /* 6, 7: a short riff, repeated (electro, funk) */
        {1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0},
    };
    static const uint8_t LEAD12[4][12] = {                /* (Nov 29) the 12-step bars': 3/4 (a beat 4), 12/8 (a beat 3) */
        {1, 2, 2, 2, 2, 2, 2, 2, 1, 2, 2, 0},             /* 0, 1: a waltz's (a long note, a short one) */
        {1, 2, 2, 0, 1, 2, 0, 0, 1, 2, 0, 0},
        {1, 2, 0, 1, 2, 0, 1, 2, 2, 2, 2, 0},             /* 2, 3: a slow rock's (on the triplets' beats) */
        {1, 2, 2, 2, 2, 0, 1, 0, 1, 1, 2, 0},
    };
    static const uint8_t LEAD_MORE[4][16] = {             /* (Nov 29) 8..11, the CLASSICS' 4/4 */
        {1, 0, 0, 1, 1, 2, 0, 0, 1, 0, 0, 1, 1, 2, 2, 0},   /* 8 MARCH (dotted) */
        {1, 0, 1, 0, 1, 0, 1, 0, 1, 2, 2, 0, 1, 2, 2, 0},   /* 9 POLKA (8ths) */
        {1, 2, 2, 1, 0, 0, 1, 2, 1, 2, 2, 0, 0, 0, 0, 0},   /* 10 SWING (a riff, the 8ths swung) */
        {1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 2, 1, 0, 0, 0},   /* 11 LATIN (the tresillo) */
    };
    int32_t d = 0, leap = 1;
    uint32_t i;
    memset(m->r, 0, sizeof m->r);
    if (BS == 12u)
        memcpy(m->r, LEAD12[row % 4u], 12);
    else
        memcpy(m->r, row >= 8u ? LEAD_MORE[(row - 8u) % 4u] : LEAD_RHYTHM[row % 8u], 16);
    if (bs_chance(35)) {                                  /* (now and then a note moved a 16th: its own rhythm) */
        uint32_t a = bs_in(BS - 1u);
        if (m->r[a] == 1u && !m->r[a + 1u]) { m->r[a] = 0; m->r[a + 1u] = 1; }
    }
    for (i = 0; i < BS; i++) {
        if (m->r[i] != 1u) { m->c[i] = (int8_t)d; continue; }
        if (i) {
            uint32_t r = bs_in(100);
            if (chorus && r < 30) ;                       /* (a repeated note: hooks repeat) */
            else if (leap && r > 82) { d += bs_chance(70) ? 3 + (int32_t)bs_in(2) : -3; leap = 0; }
            else d += r % 2u ? 1 : -1;
            d = clamp(d, -3, 6);
        }
        m->c[i] = (int8_t)d;
    }
}


/* ---------------------------------------------------------------- the fills (Ed, Nov 29 2026: "every single fill is
 * the exact same ... a wide variety of fills that can be called into any genre. Utilizing more of each drum type"):
 * written, a row a lane (K kick, S snare, C clap, H closed hat, O open hat, T tom, R rim, B cowbell) over the section's
 * last len steps; X accent, x a hit, o soft, g a ghost, r a roll (a ratchet), R a loud roll, . nothing (the groove's
 * hits there go: a fill replaces them). tags: the kinds of genre it suits; any genre may borrow any (rs_fill_pick) */
enum { FT_ROCK = 1, FT_CLUB = 2, FT_BRK = 4, FT_SOFT = 8, FT_LAT = 16, FT_JAZZ = 32, FT_ANY = 63 };
typedef struct { const char *name; uint8_t len, tags; const char *r[8]; } rs_fill_t;
#define F8(k, s, c, h, o, t, r, b) {k, s, c, h, o, t, r, b}
static const rs_fill_t FILLS[] = {
    /* a beat (4 steps) */
    {"SNARE 16THS", 4, FT_ROCK | FT_BRK, F8(0, "oxxX", 0, 0, 0, 0, 0, 0)},
    {"FLAM", 4, FT_ROCK | FT_BRK | FT_SOFT, F8(0, "x.rX", 0, 0, 0, 0, 0, 0)},
    {"TOM 16THS", 4, FT_ROCK | FT_LAT, F8(0, 0, 0, 0, 0, "xxxX", 0, 0)},
    {"SNARE TOM", 4, FT_ROCK | FT_BRK, F8(0, "xx..", 0, 0, 0, "..xX", 0, 0)},
    {"HAT LIFT", 4, FT_CLUB | FT_SOFT, F8(0, 0, 0, "gox.", "...X", 0, 0, 0)},
    {"KICK PUSH", 4, FT_CLUB | FT_ROCK, F8("x.xx", 0, 0, 0, "...X", 0, 0, 0)},
    {"CLAP 16THS", 4, FT_CLUB | FT_BRK, F8(0, 0, "oxxX", 0, 0, 0, 0, 0)},
    {"RIM CLICKS", 4, FT_SOFT | FT_LAT | FT_JAZZ, F8(0, 0, 0, 0, 0, 0, "x.xx", 0)},
    {"KICK STOP", 4, FT_ANY, F8("X...", 0, 0, 0, 0, 0, 0, 0)},
    {"HAT ROLL", 4, FT_CLUB | FT_BRK, F8(0, 0, 0, "rrrR", 0, 0, 0, 0)},
    {"COWBELL", 4, FT_LAT | FT_CLUB, F8("x...", 0, 0, 0, 0, 0, 0, "x.xX")},
    {"KICK SNARE", 4, FT_ROCK | FT_BRK, F8("x.x.", ".x.X", 0, 0, 0, 0, 0, 0)},
    {"GHOSTS", 4, FT_SOFT | FT_JAZZ, F8(0, "ggox", 0, 0, 0, 0, 0, 0)},
    {"OPEN CHOKE", 4, FT_CLUB | FT_ROCK, F8("x...", 0, 0, 0, "x.X.", 0, 0, 0)},
    /* half a bar (8 steps) */
    {"SNARE RUN", 8, FT_ROCK | FT_BRK, F8(0, "o.o.oxxX", 0, 0, 0, 0, 0, 0)},
    {"TOM RUN", 8, FT_ROCK | FT_LAT, F8(0, "xxxx....", 0, 0, 0, "....xxxX", 0, 0)},
    {"SPLIT", 8, FT_ROCK | FT_BRK, F8(0, "x.x.x.x.", 0, 0, 0, ".x.x.x.X", 0, 0)},
    {"3-3-2", 8, FT_ANY, F8("x..x..x.", "x..x..x.", 0, 0, ".......X", 0, 0, 0)},
    {"KICK RUN", 8, FT_CLUB | FT_ROCK, F8("x.x.xxxx", "....x..X", 0, 0, 0, 0, 0, 0)},
    {"CLAP STUTTER", 8, FT_CLUB | FT_BRK, F8("x.......", 0, "x.x.xxxX", 0, 0, 0, 0, 0)},
    {"HAT SWELL", 8, FT_CLUB | FT_SOFT, F8(0, 0, 0, "ggooxxx.", ".......X", 0, 0, 0)},
    {"OPEN HATS", 8, FT_CLUB, F8("x...x...", 0, 0, 0, "x.x.x.xX", 0, 0, 0)},
    {"DROP", 8, FT_ANY, F8("X.......", 0, 0, 0, "X.......", 0, 0, 0)},
    {"ROLL UP", 8, FT_ROCK | FT_BRK | FT_CLUB, F8(0, "o.o.rrRR", 0, 0, 0, 0, 0, 0)},
    {"RIM TOM", 8, FT_SOFT | FT_LAT, F8(0, 0, 0, 0, 0, "......xX", "x.x.x...", 0)},
    {"TIMBALES", 8, FT_LAT, F8(0, ".......X", 0, 0, 0, "....xx..", "x.x..x.x", "x...x...")},
    {"KICK SNARE ALT", 8, FT_ROCK | FT_BRK, F8("x.x.x.x.", ".x.x.x.X", 0, 0, 0, 0, 0, 0)},
    {"STABS", 8, FT_ANY, F8("X..X..X.", 0, 0, 0, "X..X..X.", 0, 0, 0)},
    {"DOUBLE HATS", 8, FT_CLUB | FT_BRK, F8("x...x...", "....x.x.", 0, "xxxxxxxx", 0, 0, 0, 0)},
    {"TOM CLAP", 8, FT_CLUB | FT_ROCK, F8(0, 0, "....xxxX", 0, 0, "xxxx....", 0, 0)},
    {"GHOST TRAIL", 8, FT_SOFT | FT_JAZZ | FT_BRK, F8("x...x..x", "ggg.ggx.", 0, 0, 0, 0, 0, 0)},
    {"BRUSHES", 8, FT_JAZZ | FT_SOFT, F8(0, "gggoooox", 0, "x.x.x.x.", 0, 0, 0, 0)},
    {"CONGA SLAP", 8, FT_LAT | FT_SOFT, F8("x.......", 0, 0, 0, 0, "x.xx.x.x", "...x...x", 0)},
    {"AMEN TAIL", 8, FT_BRK, F8("x.x.....", "....x.gx", 0, "x.x.x.x.", "......x.", 0, 0, 0)},
    {"CLAP CHAIN", 8, FT_CLUB | FT_SOFT, F8(0, 0, "x..x..xX", "x.x.x.x.", 0, 0, 0, 0)},
    {"BELL TREE", 8, FT_LAT | FT_JAZZ, F8(0, 0, 0, 0, 0, 0, "x.x.....", "....x.xX")},
    /* a bar (16 steps: the bridge's end, a long chorus's) */
    {"BIG ROLL", 16, FT_ROCK | FT_BRK | FT_CLUB, F8("x...x...x...x...", "....o.o.ooxxxxXX", 0, 0, 0, 0, 0, 0)},
    {"TOM CASCADE", 16, FT_ROCK | FT_LAT, F8("x.......x.......", "x.x.x.x.........", 0, 0, 0, "........xxxxxxxX", 0, 0)},
    {"BREAKDOWN", 16, FT_ANY, F8("x.......x.......", "............xxxX", 0, "....x...x...x...", "x...............", 0, 0, 0)},
    {"SYNCOPATED", 16, FT_BRK | FT_ROCK | FT_LAT, F8("x..x..x...x..x..", "....x......x.xxX", 0, 0, 0, 0, 0, 0)},
    {"CLUB RISER", 16, FT_CLUB, F8("x...x...x.x.xxxx", 0, "....x...x.x.xxxX", "xxxxxxxxxxxxxxxx", 0, 0, 0, 0)},
    {"CALL AND ANSWER", 16, FT_ANY, F8("x.......x.......", "....x.x.........", 0, 0, 0, "............x.xX", "........x.x.....", 0)},
    {"LATIN BREAK", 16, FT_LAT, F8("x..x....x..x....", 0, 0, 0, 0, "....x.x.....xxxX", "x.x..x.x.x.x....", "x...x...x...x...")},
    {"JAZZ TRADE", 16, FT_JAZZ, F8("x.......x.....x.", "..g.g.x..g.g.x.X", 0, "x...x.x.x...x.x.", 0, 0, 0, 0)},
};
/* the 12-step bars' (meter 1 3/4 in 16ths, a beat 4; meter 2 12/8 in triplets, a beat 3) */
typedef struct { const char *name; uint8_t len, meter; const char *r[8]; } rs_fill12_t;
static const rs_fill12_t FILL12[] = {
    {"SNARE 16THS", 4, 1, F8(0, "oxxX", 0, 0, 0, 0, 0, 0)},
    {"TOM 16THS", 4, 1, F8(0, 0, 0, 0, 0, "xxxX", 0, 0)},
    {"FLAM", 4, 1, F8(0, "x.rX", 0, 0, 0, 0, 0, 0)},
    {"HAT LIFT", 4, 1, F8(0, 0, 0, "gox.", "...X", 0, 0, 0)},
    {"SNARE RUN", 8, 1, F8(0, "o.o.oxxX", 0, 0, 0, 0, 0, 0)},
    {"TOM RUN", 8, 1, F8(0, "xxxx....", 0, 0, 0, "....xxxX", 0, 0)},
    {"STABS", 8, 1, F8("X...X...", 0, 0, 0, "X...X...", 0, 0, 0)},
    {"BELLS", 8, 1, F8(0, 0, 0, 0, 0, 0, "x.x.x...", "....x.xX")},
    {"TRIPLET SNARE", 3, 2, F8(0, "oxX", 0, 0, 0, 0, 0, 0)},
    {"TRIPLET TOM", 3, 2, F8(0, 0, 0, 0, 0, "xxX", 0, 0)},
    {"TRIPLET KICK", 3, 2, F8("xx.", "..X", 0, 0, 0, 0, 0, 0)},
    {"SNARE TO TOM", 6, 2, F8(0, "xxx...", 0, 0, 0, "...xxX", 0, 0)},
    {"ROLL", 6, 2, F8(0, "ooxxxX", 0, 0, 0, 0, 0, 0)},
    {"CYMBALS", 6, 2, F8("x..x..", 0, 0, 0, "X..X..", 0, 0, 0)},
    {"RIM AND TOM", 6, 2, F8(0, 0, 0, 0, 0, "...xxX", "xxx...", 0)},
};
#undef F8
/* the kinds of fill a genre leans on (by ST_*) */
static const uint8_t FILL_TAGS[] = {FT_ROCK | FT_CLUB | FT_BRK, FT_SOFT, FT_CLUB | FT_BRK, FT_SOFT | FT_JAZZ, FT_SOFT,
    FT_ROCK | FT_LAT | FT_JAZZ, FT_ROCK | FT_CLUB | FT_BRK, FT_BRK, FT_BRK, FT_CLUB, FT_CLUB, FT_CLUB | FT_BRK, FT_BRK,
    FT_ROCK | FT_CLUB, FT_CLUB, FT_SOFT | FT_BRK, FT_SOFT | FT_BRK, FT_CLUB, FT_BRK,
    FT_ROCK, FT_ROCK, FT_ROCK, FT_JAZZ, FT_ROCK, FT_ROCK, FT_ROCK, FT_LAT, FT_LAT | FT_JAZZ, FT_LAT, FT_LAT, FT_LAT};
_Static_assert(sizeof FILL_TAGS == ST_N, "FILL_TAGS: a genre each");
/* a fill for section sec, at most maxl steps long (the genre's kind three times in four, else any; not one the song
 * already has); 0xFF none fits */
static uint8_t rs_fill_pick(uint32_t maxl, uint32_t used_mask_lo, uint32_t used_mask_hi)
{
    uint32_t n = 0, i, k, want = bs_chance(75) ? FILL_TAGS[rsg.sty % ST_N] : FT_ANY;
    uint8_t c[64];
    if (rsg.meter) {
        for (i = 0; i < NELEM(FILL12); i++)
            if (FILL12[i].meter == rsg.meter && FILL12[i].len <= maxl)
                c[n++] = (uint8_t)i;
        return n ? c[bs_in(n)] : 0xFFu;
    }
    for (k = 0; k < 2u && !n; k++, want = FT_ANY)
        for (i = 0; i < NELEM(FILLS) && n < 64u; i++)
            if (FILLS[i].len <= maxl && (FILLS[i].tags & want) &&
                !((i < 32u ? used_mask_lo >> i : used_mask_hi >> (i - 32u)) & 1u))
                c[n++] = (uint8_t)i;
    return n ? c[bs_in(n)] : 0xFFu;
}
static uint32_t rs_fill_len(uint32_t sec)
{
    uint32_t f = rsg.fill[sec % RS_N];
    return f == 0xFFu ? 0u : rsg.meter ? FILL12[f % NELEM(FILL12)].len : FILLS[f % NELEM(FILLS)].len;
}
/* step j of section sec's fill: its lanes (hit), a level (vel, 0: the plain accent), a roll (ratch) */
static void rs_fill_step(uint32_t sec, uint32_t j, uint32_t *hit, uint32_t *vel, uint32_t *ratch)
{
    uint32_t f = rsg.fill[sec % RS_N], l, v = 0, h = 0, rl = 0;
    const char *const *r = rsg.meter ? FILL12[f % NELEM(FILL12)].r : FILLS[f % NELEM(FILLS)].r;
    for (l = 0; l < 8u; l++) {
        char ch = r[l] ? r[l][j] : '.';
        uint32_t x = ch == 'X' || ch == 'R' ? 112u : ch == 'x' || ch == 'r' ? 92u : ch == 'o' ? 70u : ch == 'g' ? 44u : 0u;
        if (!x) continue;
        h |= 1u << l;
        if (x > v) v = x;
        if (ch == 'r' || ch == 'R') rl = 2u + bs_in(3);
    }
    *hit = h;
    *vel = v == 92u ? 0u : v;
    *ratch = rl;
}

/* ---------------------------------------------------------------- the drums */
/* k hits spread over 16 steps (a euclidean rhythm), turned by rot */
static uint16_t rs_euclid(uint32_t k, uint32_t rot)
{
    uint32_t i, m = 0;
    for (i = 0; i < BS; i++)
        if ((i * k) % BS < k)
            m |= 1u << ((i + rot) % BS);
    return (uint16_t)m;
}
/* a bar's kicks: step 1 always, then n more where the style's weights put them (never on its snare) */
static uint16_t rs_kick_bar(uint32_t n)
{
    uint16_t m = 1u, snare = rsg.half ? (uint16_t)(1u << 8) : (uint16_t)(1u << 4 | 1u << 12);
    uint32_t tries;
    for (tries = 0; n && tries < 64u; tries++) {
        uint32_t i, tot = 0, r;
        for (i = 0; i < 16u; i++)
            if (!((m | snare) >> i & 1u)) tot += STYLE[rsg.sty].w[i];
        if (!tot) break;
        r = bs_in(tot);
        for (i = 0; i < 16u; i++) {
            uint32_t w = (m | snare) >> i & 1u ? 0u : STYLE[rsg.sty].w[i];
            if (r < w) { m |= (uint16_t)(1u << i); n--; break; }
            r -= w;
        }
    }
    return m;
}
/* a written groove resolved for [verse, chorus][odd, even bar]: its ? and , rolled once, so the bass on the kicks and the
 * drums agree */
static void rs_groove_make(void)
{
    static const uint8_t LANE[GR_N] = {1, 2, 4, 8, 16, 0};
    const rs_groove_t *g = &GROOVES[rsg.grv];
    uint32_t c, bar, r, i;
    for (c = 0; c < 2u; c++)
        for (bar = 0; bar < 2u; bar++) {
            uint16_t km = 0, pm = 0;
            memset(rsg.gl[c][bar], 0, 16);
            memset(rsg.gv[c][bar], 0, 16);
            for (r = 0; r < GR_N; r++) {
                const char *row = c ? g->c[r] : g->v[r];
                if (!row) continue;
                for (i = 0; i < BS && row[i]; i++) {
                    char ch = row[i];
                    uint32_t v = ch == 'X' ? 112u : ch == 'x' ? 96u : ch == 'o' ? 70u : ch == 'g' ? 42u : 0u;
                    if (ch == '?' && bs_chance(c ? 70 : 45)) v = 88u;
                    if (ch == ',' && bs_chance(40)) v = 40u;
                    if (!v) continue;
                    if (r == GR_P) { pm |= (uint16_t)(1u << i); continue; }
                    if (r == GR_K) km |= (uint16_t)(1u << i);
                    rsg.gl[c][bar][i] |= LANE[r];
                    if (v > rsg.gv[c][bar][i]) rsg.gv[c][bar][i] = (uint8_t)v;
                }
            }
            if (bar == 1u && BS == 16u && bs_chance(55)) {   /* (Nov 29: the groove's own variations, the drums' dice: the
                                                           * second bar a kick more where the style puts them ..) */
                uint16_t x = (uint16_t)(rs_kick_bar(1) & ~(uint16_t)1u & ~km);
                for (i = 0; i < 16u; i++)
                    if ((x >> i) & 1u) { km |= (uint16_t)(1u << i); rsg.gl[c][bar][i] |= 1u; if (rsg.gv[c][bar][i] < 88u) rsg.gv[c][bar][i] = 88u; }
            }
            if (BS == 16u && rsg.meter == 0u && bs_chance(c ? 40 : 25)) {   /* (.. an open hat on an off-beat 8th) */
                i = bs_chance(50) ? 14u : 10u;
                if (!(rsg.gl[c][bar][i] & 1u)) { rsg.gl[c][bar][i] = (uint8_t)((rsg.gl[c][bar][i] & ~8u) | 16u); if (rsg.gv[c][bar][i] < 80u) rsg.gv[c][bar][i] = 80u; }
            }
            rsg.kick[c][bar] = km ? km : 1u;
            rsg.gpm[c][bar] = pm;
        }
}
static void rs_drums_make(void)
{
    uint32_t c, n;
    if (rsg.grv != 0xFFu) {
        rs_groove_make();
    } else {
        for (c = 0; c < 2u; c++) {                        /* [verse, chorus] */
            if (rsg.floor) {                              /* (four on the floor: STYLE's floor, rolled once) */
                rsg.kick[c][0] = rsg.kick[c][1] = (uint16_t)(0x1111u | (c ? 1u << 14 : 0u));
                continue;
            }
            n = STYLE[rsg.sty].kn[0] + bs_in(STYLE[rsg.sty].kn[1]) + c;
            rsg.kick[c][0] = rs_kick_bar(n);
            rsg.kick[c][1] = rsg.kick[c][0];              /* bar 2: bar 1 with its second half moved */
            if (bs_chance(70)) {
                uint16_t late = (uint16_t)(rsg.kick[c][0] & 0xFF00u), mv = rs_kick_bar(1 + bs_in(2)) & 0xFF00u;
                rsg.kick[c][1] = (uint16_t)((rsg.kick[c][0] & 0x00FFu) | (bs_chance(50) ? mv : (uint16_t)(late | mv)));
            }
        }
    }
    rsg.ghost = 0;                                        /* ghost snares: lo-fi always, chillwave sometimes */
    if (rsg.grv == 0xFFu && bs_chance(STYLE[rsg.sty].ghost)) {   /* (STYLE's ghost: lo-fi 100, chillwave 40 ..) */
        static const uint8_t GP[6] = {3, 7, 9, 10, 13, 15};
        for (n = 1 + bs_in(3); n; n--)
            rsg.ghost |= (uint16_t)(1u << GP[bs_in(6)]);
        rsg.ghost &= (uint16_t)~(rsg.kick[0][0] | rsg.kick[0][1]);
    }
    for (c = 0; c < 2u; c++) {                            /* hat rolls (a ratchet): electro and chip, the chorus more */
        uint32_t k = BS == 16u && (STYLE[rsg.sty].rl[0] || STYLE[rsg.sty].rl[1]) ? STYLE[rsg.sty].rl[0] + bs_in(STYLE[rsg.sty].rl[1]) + c : 0u;
        rsg.roll[c] = 0;
        for (; k; k--)
            rsg.roll[c] |= (uint16_t)(1u << (bs_chance(60) ? 13u + bs_in(3) : 5u + 2u * bs_in(4)));
    }
}
/* the next chord's bass after step i (its change: n steps on) */
static int32_t rs_next_bass(uint32_t sec, uint32_t i, uint32_t *n)
{
    uint32_t len = rsg.hr, at = i % len;
    *n = len - at;
    return rs_bassnote(rs_chd(sec, i + len - at));
}
static void rs_part(track_t *t, uint32_t c, uint32_t nth, uint32_t sec)
{
    static const uint8_t BASS_GROOVE[4][8] = {            /* 1 the root, 2 its octave, 3 the fifth; 0 rest (a chord's 8) */
        {1, 0, 0, 1, 0, 0, 1, 0}, {1, 0, 0, 0, 1, 0, 2, 0}, {1, 0, 0, 0, 0, 0, 3, 0}, {1, 0, 1, 0, 0, 2, 0, 0},
    };
    static const uint16_t PERC[4] = {0x4848, 0x2492, 0x0A0A, 0x8888};   /* (a second ROGUE's: bit i step i of 16) */
    const uint32_t L = rsg.len;                           /* the section's steps (32 / 64; 12-step bars 48), its last bar's first */
    uint32_t i;
    track_defaults_steps(t);
    t->p[P_SLEN] = (int16_t)L;
    switch (c) {
    case CLS_ROGUE:
        for (i = 0; i < L; i++) {
            uint32_t b = i % BS, bar = i / BS, hit = 0, vel = 0, ratch = 0, grv = rsg.grv != 0xFFu;
            uint32_t ch = sec == RS_CHORUS, kick = (rsg.kick[ch][bar & 1u] >> b) & 1u, snare = (uint32_t)rs_back(b);
            if (nth) {                                    /* (a second ROGUE: percussion around the beat) */
                if ((sec == RS_VERSE || sec == RS_CHORUS) && ((PERC[rsg.perc] >> b) & 1u))
                    hit = b % 4u == 3u ? 32u : (i & 4u) ? 64u : rsg.extra;
                rs_hit(t, &t->step[i], hit, b % 4u == 0u);
                continue;
            }
            if (sec == RS_INTRO) {                        /* the kick from bar 2 (chillwave, vaporwave: none), the hats */
                if (kick && i >= BS && rsg.sty != ST_CHILL && rsg.sty != ST_VAPOR) hit |= 1u;
                if (rsg.hat == 2u ? b % BT == BT / 2u : rs_hat8(b)) hit |= 8u;
                if (i < 8u && rsg.sty != ST_CHIP) hit &= ~8u;
            } else if (sec == RS_BRIDGE) {                /* the bridge: lighter (the kick on 1 and 3's and, a soft
                                                           * backbeat, 8th hats), the last bar's end a fill (the style's) */
                if (b == 0u || (rsg.meter == 0u ? b == 10u && !rsg.half : rsg.meter == 2u && b == 6u)) hit |= 1u;
                if (rs_back(b)) { hit |= 2u; vel = 72u; }
                if (rs_hat8(b)) { hit |= 8u; if (!vel) vel = b % BT ? 52u : 66u; }
                /* (its end: the fill, below) */
            } else if (sec == RS_OUTRO) {                 /* the outro: the verse's beat, then the kick alone on the
                                                           * bars and soft quarter hats, a last hit */
                if (i == L - BS) hit = 1u | 16u;
                else if (i > L - BS) hit = 0;
                else if (i >= L / 2u) {
                    if (b == 0u) hit |= 1u;
                    if (!(b % BT)) { hit |= 8u; vel = 58u; }
                } else {
                    if (kick) hit |= 1u;
                    if (snare) hit |= rsg.snare;
                    if (rs_hat8(b)) hit |= 8u;
                }
            } else if (sec == RS_BUILD) {                 /* item 5: the kick on the beats, the snare in 8ths then
                                                           * 16ths, louder and louder, the last 16th left empty */
                uint32_t q = i * 4u / L, roll = q >= 1u && (q == 3u || rs_hat8(b)) && (q >= 2u || !(b % BT));   /* (the quarter
                                                           * of the section; the roll: beats, 8ths, 16ths) */
                switch (rsg.build) {                      /* (Nov 29: five kinds) */
                case 1:                                   /* toms rolling up, the kick on the beats */
                    if (!(b % BT) && q < 3u) hit |= 1u;
                    if (roll) hit |= q == 3u ? 2u | 32u : 32u;
                    break;
                case 2:                                   /* claps over 16th hats */
                    if (!(b % BT) && q < 3u) hit |= 1u;
                    if (roll) hit |= 4u;
                    if (q >= 2u) hit |= 8u;
                    break;
                case 3:                                   /* open hats on the beats, then 16th hats, a snare roll at the end */
                    if (!(b % BT)) hit |= q < 2u ? 16u | 1u : 1u;
                    if (q >= 2u) hit |= 8u;
                    if (q == 3u && i >= L - BS / 2u) hit |= 2u;
                    break;
                case 4:                                   /* the kick doubling up: beats, 8ths, 16ths; the snare on 2 and 4 */
                    if (q == 0u ? !(b % BT) : q == 1u ? rs_hat8(b) : 1) hit |= 1u;
                    if (rs_back(b)) hit |= 2u;
                    break;
                default:                                  /* the snare rolling up, the kick on the beats */
                    if (!(b % BT) && q < 3u) hit |= 1u;
                    if (roll) hit |= 2u;
                    break;
                }
                if (hit) vel = 56u + i * 70u / L;
                if (i == L - 1u) hit = 0;
                if (i == L - 2u && rsg.sty != ST_CHILL && rsg.sty != ST_VAPOR) hit |= 16u;
            } else if (grv) {                             /* a written groove */
                hit = rsg.gl[ch][bar & 1u][b];
                if (hit & 4u) hit = (hit & ~4u) | (rsg.snare & 6u ? rsg.snare & 6u : 4u);   /* (its R: the kit's clap) */
                vel = rsg.gv[ch][bar & 1u][b];
                if (vel >= 96u) vel = 0;                  /* (a plain hit: the accent below) */
                if ((rsg.roll[ch] >> b) & 1u && (bar & 1u) && (hit & 8u)) ratch = 2u + bs_in(3);
            } else {
                if (kick) hit |= 1u;
                if (snare) hit |= rsg.snare;
                else if ((rsg.ghost >> b) & 1u) { hit |= 2u; vel = 38u + bs_in(14); }
                switch (rsg.hat) {                        /* the hats: 8ths, 16ths, off-beats, 16ths with gaps */
                case 0: if (!(b & 1u)) hit |= 8u; break;
                case 1: hit |= 8u; if (b & 1u && !vel) vel = 70u; break;
                case 2: if (b % 4u == 2u) hit |= 8u; break;
                default: if (b % 4u != 3u) hit |= 8u; if (b & 1u && !vel) vel = 74u; break;
                }
                if (ch && rsg.sixteen && !(hit & 8u)) { hit |= 8u; if (!vel) vel = 64u; }
                if ((rsg.roll[ch] >> b) & 1u && (bar & 1u)) { hit |= 8u; ratch = 2u + bs_in(3); }
                if (rsg.oh && b == (rsg.oh == 1u ? 14u : 10u) && ((bar & 1u) || rsg.oh == 2u)) hit = (hit & ~8u) | 16u;
            }
            if (sec != RS_OUTRO && sec != RS_BUILD && rs_fill_len(sec) && i >= L - rs_fill_len(sec))   /* the section's fill */
                rs_fill_step(sec, i - (L - rs_fill_len(sec)), &hit, &vel, &ratch);
            rs_hit(t, &t->step[i], hit, b % BT == 0u && !vel);
            if (hit && vel && !(hit & 1u && b % BT == 0u && sec != RS_BUILD)) t->step[i].vel = (uint8_t)vel;
            if (ratch) t->step[i].flags |= (uint8_t)((ratch - 1u) << SF_RATCH_SH);
            if (hit == 8u && (b & 2u) && sec != RS_BRIDGE && bar < 2u)   /* 0.10: a hat alone off the beat: panned, kept */
                motion_set_lock(t, i, P_PAN, (int16_t)(b & 4u ? (int32_t)rsg.hpan : -(int32_t)rsg.hpan));
        }
        break;
    case CLS_CLERIC: {
        uint8_t v[4] = {57, 60, 64, 67}, pn = 3;          /* (the voicing before: around middle C) */
        const rs_ch_t *cur = 0;
        uint32_t nv = 3;
        if (sec == RS_INTRO && nth)
            break;
        for (i = 0; i < L; i++) {
            uint32_t len = sec == RS_BUILD ? 2u * rsg.hr : rsg.hr;
            uint32_t push = rsg.crhy == CR_PUSH && (sec == RS_VERSE || sec == RS_CHORUS);
            uint32_t at = (i + push) % len, b = i % BS;
            uint32_t rhy = sec == RS_BRIDGE || sec == RS_INTRO || sec == RS_BUILD || sec == RS_OUTRO ? CR_HELD : rsg.crhy;
            const rs_ch_t *cd = rs_chd(sec, i + push);
            uint8_t chd[4];
            uint32_t k, change = cd != cur;
            if (change) {                                 /* (a new chord: voiced near the last) */
                nv = rs_voice(cd, v, pn);
                pn = (uint8_t)nv;
                cur = cd;
            }
            for (k = 0; k < nv; k++)
                chd[k] = (uint8_t)(v[k] + (nth ? 12 : 0));
            if (sec == RS_OUTRO && i >= L - rsg.hr) rhy = CR_HELD;
            if (nth) {                                    /* the arpeggio: 8ths up the chord */
                if (sec != RS_BRIDGE && sec != RS_OUTRO && !(i & 1u))
                    bs_note(&t->step[i], &chd[(at / 2u) % nv], 1, at ? 84 : 96, 0);
                continue;
            }
            if (rhy >= CR_PAT) {                          /* a written rhythm: its bar, a new chord struck where it falls */
                char pc = CPAT[(rhy - CR_PAT) % NELEM(CPAT)][b];
                if (pc >= '1' && pc <= '5') {
                    uint32_t x = (uint32_t)(pc - '1');
                    uint8_t n1 = (uint8_t)(chd[x % nv] + (x >= nv ? 12 : 0));
                    bs_note(&t->step[i], &n1, 1, x ? 80 : 96, 0);
                } else if (pc == 'x' || pc == 'X' || pc == '#' || pc == 's') {
                    bs_note(&t->step[i], chd, nv, pc == 'X' ? 104 : pc == 's' ? 86 : pc == '#' ? 90 : 92, pc == 'X');
                } else if (pc == 'u') {
                    bs_note(&t->step[i], chd + (nv > 2u ? 1 : 0), nv > 2u ? nv - 1u : nv, 74, 0);
                } else if (pc == '-' && i) {
                    if (change || t->step[i - 1u].time == ST_REST) bs_note(&t->step[i], chd, nv, 88, 0);
                    else bs_tie(&t->step[i]);
                } else if (change && pc == '.' && b % BT == 0u && rhy != CP(4) && rhy != CP(9)) {
                    bs_note(&t->step[i], chd, nv, 86, 0);   /* (a chord change on the beat: always heard) */
                }
                continue;
            }
            if (rhy == CR_ARP) {                          /* chip: the chord as a fast arpeggio, up and over */
                static const uint8_t UP[8] = {0, 1, 2, 3, 2, 1, 0, 1};
                uint8_t n1 = chd[UP[at % 8u] % nv];
                if (UP[at % 8u] >= nv) n1 = (uint8_t)(chd[0] + 12);
                bs_note(&t->step[i], &n1, 1, at % 4u ? 80 : 100, 0);
            } else if (rhy == CR_STAB ? (at % 8u == 0u || at % 8u == 3u || at % 8u == 6u) : rhy == CR_OFF ? (at % 4u == 2u) : at == 0u) {
                bs_note(&t->step[i], chd, nv, rhy == CR_OFF ? 84 : 92, 0);
            } else if ((rhy == CR_HELD || rhy == CR_PUSH) && (at < len - 1u || (sec == RS_OUTRO && i >= L - rsg.hr))) {
                if (i) bs_tie(&t->step[i]);
                else bs_note(&t->step[i], chd, nv, 92, 0);   /* (pushed: the first chord still from the top) */
            }
            if (sec == RS_BUILD && !(i % 4u))             /* item 5: the build swells (LEVEL, step by step) */
                motion_set_lock(t, i, P_LEVEL, (int16_t)(64 + i * 52u / L));
            if (sec == RS_OUTRO && !(i % 4u) && i >= L / 2u)   /* (the outro fades) */
                motion_set_lock(t, i, P_LEVEL, (int16_t)(100 - (i - L / 2u) * 50u / (L / 2u)));
        }
        break;
    }
    case CLS_FIGHTER:
        for (i = 0; i < L; i++) {
            uint32_t len = sec == RS_BUILD ? 2u * rsg.hr : rsg.hr, at = i % len, b = i % BS, g, ch = sec == RS_CHORUS, nx;
            const rs_ch_t *cd = rs_chd(sec, i);
            int32_t root = rsg.tonic - 12 + rs_bassnote(cd), next;
            uint8_t n;
            while (root > 50) root -= 12;                 /* (the bass's register: E1..D3) */
            while (root < 28) root += 12;
            if (nth && root >= 36) root -= 12;
            next = rsg.tonic - 12 + rs_next_bass(sec, i, &nx);
            while (next > root + 6) next -= 12;           /* (the next root: the nearest) */
            while (next < root - 6) next += 12;
            if (sec == RS_BUILD) {                        /* the build: the root in 8ths, then 16ths */
                n = (uint8_t)root;
                if (!(b & 1u) || i >= L / 2u) bs_note(&t->step[i], &n, 1, 80 + i * 40u / L, 0);
                continue;
            }
            if (nth || sec == RS_BRIDGE || sec == RS_INTRO || sec == RS_OUTRO) {   /* the roots held (the intro: two beats) */
                n = (uint8_t)root;
                if (!at) bs_note(&t->step[i], &n, 1, 100, 1);
                else if (at < (sec == RS_INTRO && !nth ? 4u : len - 1u) || (sec == RS_OUTRO && i >= L - rsg.hr)) bs_tie(&t->step[i]);
                if (sec == RS_BRIDGE && !nth && at == len - 2u && next != root && rsg.appr) {   /* (into the next chord) */
                    n = (uint8_t)(next + (next > root ? -1 : 1));
                    bs_note(&t->step[i], &n, 1, 88, 0);
                }
                continue;
            }
            if (rsg.bmode >= BM_PAT) {                    /* a written line: its bar, the chord under each step */
                char pc = BPAT[(rsg.bmode - BM_PAT) % NELEM(BPAT)][b];
                int32_t x = root, vel = b % BT == 0u ? 104 : 92;
                switch (pc) {
                case 'R': break;
                case '6': x = root + 9; break;            /* (the boogie's sixth) */
                case '5': x = root + rs_fifth(cd); break;
                case '8': x = root + 12; break;
                case '3': x = root + rs_third(cd); break;
                case '7': x = root + rs_seventh(cd); break;
                case 'L': x = root - 12; if (x < 24) x += 12; break;
                case 'A': x = nx <= 4u && next != root ? next + (bs_chance(65) ? (next > root ? -1 : 1) : (next > root ? 2 : -2)) : root + 7; break;
                case 'P': x = root + (next >= root ? 2 : -2); break;
                case 'd': vel = 40; break;
                case '-':
                    if (i && t->step[i - 1u].time != ST_REST && at) bs_tie(&t->step[i]);
                    else if (!at) { n = (uint8_t)root; bs_note(&t->step[i], &n, 1, 100, 1); }
                    continue;
                default:
                    if (!at && i) { n = (uint8_t)root; bs_note(&t->step[i], &n, 1, 100, 1); }   /* (a change: heard) */
                    continue;
                }
                n = (uint8_t)clamp(x, 24, 64);
                bs_note(&t->step[i], &n, 1, (uint32_t)vel, b % BT == 0u && pc != 'd');
                continue;
            }
            switch (rsg.bmode) {
            case BM_KICK:                                 /* on the kicks, short; the fifth now and then */
            case BM_808: {                                /* .. or held to the next one, gliding to a new root */
                uint32_t on = (rsg.kick[ch][(i / BS) & 1u] >> b) & 1u || at == 0u;
                if (on) {
                    n = (uint8_t)(b > 8u && bs_chance(20) ? root + 7 : root);
                    bs_note(&t->step[i], &n, 1, 104, b % 4u == 0u);
                    if (rsg.bmode == BM_808 && i && t->step[i - 1u].time == ST_TIE && bs_chance(45))
                        t->step[i - 1u].flags |= SF_SLIDE;
                } else if (i && (rsg.bmode == BM_808 || (t->step[i - 1u].time == ST_NOTE && bs_chance(50))) &&
                           t->step[i - 1u].time != ST_REST) {
                    bs_tie(&t->step[i]);
                }
                if (rsg.bmode == BM_KICK && rsg.appr && at == len - 2u && next != root && t->step[i].time != ST_NOTE) {
                    n = (uint8_t)(next + (next > root ? -1 : 1));   /* (a 16th into the next chord) */
                    bs_note(&t->step[i], &n, 1, 86, 0);
                }
                break;
            }
            case BM_OCTAVE:                               /* 8ths jumping the octave (the chorus: 16ths) */
                if (ch || !(b & 1u)) {
                    n = (uint8_t)(root + ((i / (ch ? 1u : 2u)) & 1u ? 12 : 0));
                    bs_note(&t->step[i], &n, 1, (i / (ch ? 1u : 2u)) & 1u ? 86 : 104, 0);
                }
                break;
            case BM_WALK:                                 /* quarters: root, a chord tone, the fifth, a step into the next */
                if (!(b % BT)) {
                    int32_t nn = at == 0u ? root : at + BT >= len ? next + (next > root ? -1 : 1) :
                                 bs_chance(50) ? root + rs_fifth(cd) : root + rs_third(cd);
                    if (nn > 64) nn -= 12;
                    if (nn < 24) nn += 12;
                    n = (uint8_t)nn;
                    bs_note(&t->step[i], &n, 1, at == 0u ? 100 : 86, 0);
                    if (b + 1u < BS) bs_tie(&t->step[i + 1u]), i++;
                }
                break;
            default:
                g = BASS_GROOVE[rsg.groove[ch]][at % 8u];
                n = (uint8_t)(g == 2u ? root + 12 : g == 3u ? root + rs_fifth(cd) : root);
                if (g) bs_note(&t->step[i], &n, 1, 100, at == 0u);
                if (rsg.appr && at == len - 2u && next != root) {   /* (into the next chord) */
                    n = (uint8_t)(next + (next > root ? -1 : 1));
                    bs_note(&t->step[i], &n, 1, 86, 0);
                }
                break;
            }
        }
        break;
    case CLS_PERC: {                                      /* PERC 1 (lane 1) a euclidean syncopation, PERC 2 (lane 2) a
                                                           * shaker line ping-ponging (or the groove's own); the bridge's end
                                                           * a PERC 1 fill swept across */
        int32_t side = -1;
        for (i = 0; i < L; i++) {
            uint32_t b = i % BS, hit = 0, ch = sec == RS_CHORUS, bar = (i / BS) & 1u;
            if (sec == RS_BRIDGE) {
                if (i >= L - 8u && !(i & 1u))
                    hit = 1u;
                else if (i < L - 8u && !(b % BT) && b) hit = 2u;
            } else if (sec == RS_BUILD) {                 /* the shaker in 16ths over the build's second half */
                if (i >= L / 2u) hit = 2u;
            } else if (sec == RS_OUTRO) {
                if (i < L / 2u && ((rsg.p2 >> b) & 1u)) hit = 2u;
            } else {
                uint16_t p2 = rsg.grv != 0xFFu && rsg.gpm[ch][bar] ? rsg.gpm[ch][bar] : rsg.p2;
                if (sec != RS_INTRO && ((rsg.p1[ch] >> b) & 1u))
                    hit |= 1u;
                if (sec != RS_INTRO || i >= BS) {
                    if ((p2 >> b) & 1u || (ch && rsg.sh && rs_hat8(b)))
                        hit |= 2u;
                }
            }
            rs_hit(t, &t->step[i], hit, b % BT == BT / 2u);
            if (sec == RS_BUILD && hit) t->step[i].vel = (uint8_t)(50 + (i - L / 2u) * 140u / L);
            if (hit == 2u && (b & 1u) && sec != RS_BUILD && i < 32u) {   /* (the shaker's off 16ths: left, right) */
                t->step[i].vel = 72;
                motion_set_lock(t, i, P_PAN, (int16_t)(side * (int32_t)rsg.ppan));
                side = -side;
            } else if (hit == 1u && sec == RS_BRIDGE) {   /* (the fill: left to right) */
                motion_set_lock(t, i, P_PAN, (int16_t)(-48 + (int32_t)(i - (L - 8u)) * 16));
            }
        }
        break;
    }
    default: {                                            /* item 4, the lead: its hook (rs_motif_make) sung over each bar,
                                                           * moved to the bar's chord, and the phrase's last bar answering;
                                                           * the bridge: the verse's hook higher, half of each bar; the
                                                           * outro: the verse's, then gone */
        const rs_motif_t *m = &rsg.mot[sec == RS_CHORUS];
        uint32_t bars = L / BS, bar, H = BS / 2u, E = BS * 3u / 4u;   /* (half the bar, its last beat) */
        int32_t anchor = 7 + (sec == RS_CHORUS ? 2 : sec == RS_BRIDGE ? 3 : 0), hi = rsg.lead_up ? 12 : 0;
        if (sec == RS_INTRO || sec == RS_BUILD || (nth && sec != RS_CHORUS))
            break;
        for (bar = 0; bar < bars; bar++) {
            uint32_t answer = bar == bars - 1u, b;
            int32_t ch0 = rs_chord(sec, bar * BS), j, best = anchor;
            if (sec == RS_OUTRO && bar >= (bars + 1u) / 2u)
                break;
            if (sec != RS_CHORUS || bar == 0u) {           /* (the chorus keeps its anchor: a hook repeats) */
                for (j = ch0 - 7; j <= ch0 + 14; j += 2)   /* (the chord tone nearest the last anchor) */
                    if (j >= 5 && j <= 12 && bs_abs(j - anchor) < bs_abs(best - anchor) + (best == anchor ? 0 : 1))
                        best = j;
                anchor = best;
            }
            for (b = 0; b < BS; b++) {
                step_t *s = &t->step[bar * BS + b];
                uint32_t r = m->r[b];
                int32_t d = anchor + m->c[b], chd = rs_chord(sec, bar * BS + b), k;
                if (nth && b < H) r = 0;                  /* (a second lead: the bar's second half) */
                if (sec == RS_BRIDGE && b >= H && !answer) r = 0;
                if (answer && b >= H) {                   /* the answer: the bar's end comes home, held */
                    if (r == 1u && b >= E) { r = b == E ? 1u : 2u; }
                    if (b == E) { r = 1u; d = ch0 % 7 + 7 + (sec == RS_CHORUS ? 0 : 2); while (d > 14) d -= 7; }
                    if (b > E) r = 2u;
                }
                if (r == 1u && b % BT == 0u) {            /* on the beat: onto a chord tone (the nearest) */
                    for (k = 0; k < 7; k++) {
                        int32_t rel = ((d - chd) % 7 + 7) % 7;
                        if (rel == 0 || rel == 2 || rel == 4) break;
                        d += k & 1 ? -(k + 1) : k + 1;
                    }
                }
                d = clamp(d, 4, 18);
                if (r == 1u) {
                    int32_t n = bs_deg(rsg.sc, rsg.tonic + 12 + hi, d);
                    uint8_t u;
                    n = rs_fit(n, rs_chd(sec, bar * BS + b), b % BT == 0u);   /* (a borrowed chord's tones) */
                    while (n > 98) n -= 12;               /* (chip's lead an octave up: kept under D7) */
                    while (n < 60) n += 12;
                    u = (uint8_t)n;
                    bs_note(s, &u, 1, b % BT == 0u ? 104 : 88, 0);
                } else if (r == 2u && b && t->step[bar * BS + b - 1u].time != ST_REST) {
                    bs_tie(s);
                }
            }
        }
        break;
    }
    }
}
/* a factory sound by its engine and name (the style's choice); 0: not offered here */
static int rs_named(track_t *t, uint32_t e, const char *name)
{
    const engine_t *en = e < NENGINES ? ENGINES[e] : 0;
    uint32_t k;
    if (!en || !en->npresets || !eng_ok(e))
        return 0;
    if (eng_rank(e) == 0u && e != ENGINE_ORDER[0])       /* (Dec 9: an engine off the browser, ANALOG) */
        return 0;
    for (k = 0; k < en->npresets; k++)
        if (preset_orig(en, k) == k && !preset_off(e, k) && str_eq(en->presets[k].name, name)) {
            set_engine_of(t, e);
            apply_preset_to(t, k);
            return 1;
        }
    return 0;
}
/* the style's sounds for a role: one of its list, else any factory sound of the category */
typedef struct { uint8_t e; const char *name; } rs_snd_t;
enum { RR_CHORDS, RR_BASS, RR_LEAD, RR_BELL, RR_N };
static void rs_style_sound(track_t *t, uint32_t role, uint32_t cat)
{
#define S_(e, n) {ENGI_##e, n}
    static const rs_snd_t CHIP[RR_N][10] = {
        {S_(SID, "SID ORGAN"), S_(SID, "SID KEYS"), S_(SID, "HARPSI"), S_(SID, "C64 ARP"), S_(GENESIS, "CLAV"),
         S_(GENESIS, "GEN PIANO"), S_(GENESIS, "ORGAN"), S_(GENESIS, "HARP"), S_(SID, "SID KEYS"), S_(SID, "SID PLUCK")},
        {S_(SID, "MONTY BASS"), S_(SID, "SID PULSE"), S_(SID, "SID TRI BASS"), S_(SID, "BUZZ BASS"), S_(SID, "DEEP PULSE"),
         S_(GENESIS, "GEN BASS"), S_(GENESIS, "SLAP BASS"), S_(GENESIS, "ROCK BASS"), S_(ANALOG, "SQR BASS"), S_(SID, "FUNK BASS")},
        {S_(SID, "ARCADE LEAD"), S_(SID, "TITLE SCREEN"), S_(SID, "PWM LEAD"), S_(SID, "SID SOLO"), S_(SID, "TRI FLUTE"),
         S_(GENESIS, "SQUARE LEAD"), S_(GENESIS, "HERO LEAD"), S_(GENESIS, "FLUTE"), S_(ANALOG, "SOLO SQUARE"), S_(SID, "SYNC LEAD")},
        {S_(SID, "RING BELL"), S_(SID, "C64 ARP"), S_(GENESIS, "MUSIC BOX"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "GLOCK"),
         S_(SID, "SID PLUCK"), S_(GENESIS, "HARP"), S_(SID, "SID KEYS"), S_(SID, "HARPSI"), S_(GENESIS, "BELL PAD")},
    };
    static const rs_snd_t CHILL[RR_N][10] = {
        {S_(PFM, "GLASS PAD"), S_(SAMPLE, "VHS VIBES"), S_(EPIANO, "DYNO EP"), S_(SAMPLE, "WORN TAPE"), S_(ANALOG, "SOFT PAD"),
         S_(DCO, "WARM PAD"), S_(DCO, "PWM PAD"), S_(PFM, "GLASS PAD"), S_(EPIANO, "DREAM EP"), S_(SID, "DREAM PAD")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "MOOG BASS"), S_(ANALOG, "PWM BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SUB THUMP"),
         S_(GLORP, "LIQUID SUB"), S_(ANALOG, "SQR BASS"), S_(GLORP, "TOAD"), S_(SID, "DEEP PULSE"), S_(MORPH, "PULSAR")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "NIGHT SAX"), S_(ANALOG, "WIND"), S_(PFM, "SATELLITE"), S_(MORPH, "CARRIER"),
         S_(SAMPLE, "VIBES"), S_(ANALOG, "SAW LEAD"), S_(GENESIS, "FLUTE"), S_(SID, "TRI FLUTE"), S_(TAPEKEYS, "TAPE FLUTE")},
        {S_(SAMPLE, "GLOCK"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "VIBES"), S_(PFM, "ICE TINE"), S_(SAMPLE, "DREAM VIBES"), S_(GENESIS, "BELL PAD"), S_(GENESIS, "MARIMBA")},
    };
    static const rs_snd_t ELECTRO[RR_N][10] = {
        {S_(ANALOG, "POLY KEYS"), S_(ANALOG, "PLUCK"), S_(ANALOG, "BLIP"), S_(DCO, "POLY KEYS"), S_(PFM, "DIGITAL EP"),
         S_(PFM, "ICE TINE"), S_(GLORP, "WAH CHORDS"), S_(GLORP, "BUBBLE KEYS"), S_(MORPH, "COLD START"), S_(ANALOG, "DARK PAD")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "REESE"), S_(ACID, "303"), S_(ACID, "RUBBER 303"), S_(GLORP, "FROG BASS"),
         S_(GLORP, "GLORP BASS"), S_(MORPH, "PULSAR"), S_(MORPH, "DARK SIDE"), S_(PFM, "FM BASS"), S_(ANALOG, "MOOG BASS")},
        {S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "RAVE"), S_(ANALOG, "SAW LEAD"), S_(ANALOG, "SUPERSAW"), S_(GLORP, "GLOOP LEAD"),
         S_(PFM, "SATELLITE"), S_(MORPH, "TELEMETRY"), S_(SID, "SYNC SCREAM"), S_(ANALOG, "SOLO SQUARE"), S_(GLORP, "SWAMP TALK")},
        {S_(PFM, "CHIME ARRAY"), S_(ANALOG, "BLIP"), S_(PFM, "PULSE CLOCK"), S_(PFM, "CRYSTAL BELL"), S_(MORPH, "SPUTNIK"),
         S_(ANALOG, "PLUCK"), S_(MORPH, "DEAD STAR"), S_(PFM, "ICE TINE"), S_(SID, "RING BELL"), S_(MORPH, "NUMBERS")},
    };
    static const rs_snd_t LOFI[RR_N][10] = {
        {S_(SAMPLE, "LOFI PIANO"), S_(EPIANO, "DYNO EP"), S_(SAMPLE, "UPRIGHT"), S_(SAMPLE, "WORN TAPE"), S_(EPIANO, "RHODES"),
         S_(SAMPLE, "DREAM VIBES"), S_(PFM, "DIGITAL EP"), S_(GENESIS, "GEN PIANO"), S_(EPIANO, "SUITCASE 76"), S_(GLORP, "WAH CHORDS")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "MOOG BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SUB THUMP"), S_(GENESIS, "SLAP BASS"),
         S_(SID, "FUNK BASS"), S_(GLORP, "TOAD"), S_(ANALOG, "PWM BASS"), S_(SID, "SID TRI BASS"), S_(GLORP, "SUBMARINE DUB")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "NIGHT SAX"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MARIMBA"),
         S_(SAMPLE, "VIBES"), S_(GENESIS, "FLUTE"), S_(GENESIS, "HARMONICA"), S_(TAPEKEYS, "STRAWBERRY 67"), S_(SID, "TRI FLUTE")},
        {S_(SAMPLE, "VIBES"), S_(SAMPLE, "GLOCK"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MARIMBA"),
         S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "DREAM VIBES"), S_(GENESIS, "MUSIC BOX"), S_(PFM, "ICE TINE"), S_(TAPEKEYS, "LOFI KEYS")},
    };
    static const rs_snd_t CITY[RR_N][10] = {    /* (EPs, clav and poly keys; slap and funk basses; brass and sax) */
        {S_(EPIANO, "DYNO EP"), S_(PFM, "DIGITAL EP"), S_(EPIANO, "RHODES"), S_(GENESIS, "CLAV"), S_(ANALOG, "POLY KEYS"),
         S_(EPIANO, "PLASTIC LOVE"), S_(PFM, "ICE TINE"), S_(DCO, "CITY STAB"), S_(GLORP, "WAH CHORDS"), S_(DCO, "DCO STRINGS")},
        {S_(GENESIS, "SLAP BASS"), S_(SID, "FUNK BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "GEN BASS"), S_(ANALOG, "MOOG BASS"),
         S_(GLORP, "TATSURO SLAP"), S_(ANALOG, "PWM BASS"), S_(ANALOG, "SQR BASS"), S_(SID, "SYNC BASS"), S_(GLORP, "BUBBLE FUNK")},
        {S_(ANALOG, "BRASS"), S_(GENESIS, "BRASS"), S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "NIGHT SAX"), S_(ANALOG, "SAW LEAD"),
         S_(PFM, "SATELLITE"), S_(ANALOG, "SOLO SQUARE"), S_(GENESIS, "FLUTE"), S_(ANALOG, "SYNC LEAD"), S_(DCO, "DCO LEAD")},
        {S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "GLOCK"),
         S_(PFM, "CHIME ARRAY"), S_(ANALOG, "PLUCK"), S_(SAMPLE, "DREAM VIBES"), S_(SAMPLE, "KALIMBA"), S_(PFM, "ICE TINE")},
    };
    static const rs_snd_t FUNK[RR_N][10] = {    /* (bright keys and chops, slap, brass and saws) */
        {S_(ANALOG, "POLY KEYS"), S_(GLORP, "WAH CHORDS"), S_(GENESIS, "CLAV"), S_(PFM, "DIGITAL EP"), S_(DCO, "CITY STAB"),
         S_(ANALOG, "PLUCK"), S_(EPIANO, "DYNO EP"), S_(GLORP, "BUBBLE KEYS"), S_(DCO, "DCO BRASS"), S_(EPIANO, "WURLI GRIT")},
        {S_(GENESIS, "SLAP BASS"), S_(SID, "FUNK BASS"), S_(SID, "SYNC BASS"), S_(PFM, "FM BASS"), S_(ANALOG, "MOOG BASS"),
         S_(GENESIS, "GEN BASS"), S_(ANALOG, "SQR BASS"), S_(GLORP, "RUBBER"), S_(ANALOG, "PWM BASS"), S_(GLORP, "BUBBLE FUNK")},
        {S_(ANALOG, "BRASS"), S_(GENESIS, "BRASS"), S_(ANALOG, "SUPERSAW"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "SAW LEAD"),
         S_(ANALOG, "RAVE"), S_(ANALOG, "SOLO SQUARE"), S_(GENESIS, "HERO LEAD"), S_(SAMPLE, "SMOOTH SAX"), S_(PFM, "SATELLITE")},
        {S_(ANALOG, "BLIP"), S_(ANALOG, "PLUCK"), S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "GLOCK"), S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(PFM, "PULSE CLOCK"), S_(SID, "C64 ARP")},
    };
    /* (Nov 29: the new genres' sounds; BOOM BAP takes LO-FI's; the stabs: SAMPLE ORCH HIT .. HOOVER) */
    static const rs_snd_t JUNGLE[RR_N][10] = {
        {S_(ANALOG, "SOFT PAD"), S_(ANALOG, "STRINGS"), S_(PFM, "GLASS PAD"), S_(SID, "DREAM PAD"), S_(ANALOG, "SWEEP PAD"),
         S_(DCO, "DCO STRINGS"), S_(GENESIS, "WARM PAD"), S_(EPIANO, "DYNO EP"), S_(PFM, "DIGITAL EP"), S_(SAMPLE, "ORCH HIT")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "REESE"), S_(GENESIS, "SUB THUMP"), S_(SID, "DEEP PULSE"), S_(ANALOG, "SUB BASS"),
         S_(ANALOG, "REESE"), S_(ANALOG, "MOOG BASS"), S_(PFM, "FM BASS"), S_(ANALOG, "PWM BASS"), S_(ANALOG, "SUB BASS")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "NIGHT SAX"), S_(GENESIS, "FLUTE"), S_(PFM, "SATELLITE"), S_(ANALOG, "SAW LEAD"),
         S_(SAMPLE, "VIBES"), S_(ANALOG, "WIND"), S_(MORPH, "CARRIER"), S_(SID, "TRI FLUTE"), S_(DCO, "HOOVER 6")},
        {S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "VIBES"), S_(SAMPLE, "GLOCK"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "KALIMBA"), S_(SAMPLE, "DREAM VIBES"), S_(ANALOG, "BLIP"), S_(GENESIS, "MARIMBA"), S_(PFM, "CRYSTAL BELL")},
    };
    static const rs_snd_t DNB[RR_N][10] = {
        {S_(ANALOG, "DARK PAD"), S_(ANALOG, "STRINGS"), S_(DCO, "PWM PAD"), S_(ANALOG, "SWEEP PAD"), S_(ANALOG, "POLY KEYS"),
         S_(ANALOG, "PLUCK"), S_(MORPH, "COLD START"), S_(ANALOG, "SOFT PAD"), S_(PFM, "DIGITAL EP"), S_(PFM, "GLASS PAD")},
        {S_(ANALOG, "REESE"), S_(ANALOG, "REESE"), S_(ANALOG, "SUB BASS"), S_(ACID, "SQUELCH"), S_(GLORP, "FROG BASS"),
         S_(MORPH, "DARK SIDE"), S_(MORPH, "PULSAR"), S_(PFM, "FM BASS"), S_(GLORP, "GLORP"), S_(ANALOG, "REESE")},
        {S_(DCO, "HOOVER 6"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "RAVE"), S_(ANALOG, "SUPERSAW"), S_(MORPH, "TELEMETRY"),
         S_(PFM, "SATELLITE"), S_(SID, "SYNC SCREAM"), S_(ANALOG, "SOLO SQUARE"), S_(GLORP, "GLOOP LEAD"), S_(ANALOG, "SAW LEAD")},
        {S_(PFM, "CHIME ARRAY"), S_(ANALOG, "BLIP"), S_(PFM, "PULSE CLOCK"), S_(PFM, "CRYSTAL BELL"), S_(MORPH, "SPUTNIK"),
         S_(ANALOG, "PLUCK"), S_(MORPH, "DEAD STAR"), S_(PFM, "ICE TINE"), S_(SID, "RING BELL"), S_(MORPH, "NUMBERS")},
    };
    static const rs_snd_t HOUSE[RR_N][10] = {
        {S_(GENESIS, "ORGAN"), S_(ANALOG, "POLY KEYS"), S_(PFM, "DIGITAL EP"), S_(EPIANO, "DYNO EP"), S_(EPIANO, "RHODES"),
         S_(DCO, "DCO STRINGS"), S_(SAMPLE, "HOUSE PIANO"), S_(GLORP, "WAH CHORDS"), S_(ANALOG, "PLUCK"), S_(DCO, "POLY KEYS")},
        {S_(ANALOG, "MOOG BASS"), S_(ANALOG, "SUB BASS"), S_(PFM, "FM BASS"), S_(ANALOG, "PWM BASS"), S_(ANALOG, "SQR BASS"),
         S_(ACID, "303"), S_(GENESIS, "GEN BASS"), S_(GENESIS, "SUB THUMP"), S_(SID, "FUNK BASS"), S_(DCO, "DCO BASS")},
        {S_(ANALOG, "SAW LEAD"), S_(ANALOG, "BRASS"), S_(ANALOG, "SOLO SQUARE"), S_(SAMPLE, "SMOOTH SAX"), S_(GENESIS, "FLUTE"),
         S_(PFM, "SATELLITE"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "RAVE"), S_(SAMPLE, "VIBES"), S_(GENESIS, "HERO LEAD")},
        {S_(ANALOG, "BLIP"), S_(ANALOG, "PLUCK"), S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "GLOCK"), S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(PFM, "PULSE CLOCK"), S_(SID, "C64 ARP")},
    };
    static const rs_snd_t TRANCE[RR_N][10] = {
        {S_(ANALOG, "SWEEP PAD"), S_(ANALOG, "STRINGS"), S_(DCO, "PWM PAD"), S_(ANALOG, "PWM STR"), S_(ANALOG, "POLY KEYS"),
         S_(ANALOG, "PLUCK"), S_(DCO, "WARM PAD"), S_(ANALOG, "SOFT PAD"), S_(GENESIS, "WARM PAD"), S_(SAMPLE, "HOUSE PIANO")},
        {S_(ANALOG, "SUB BASS"), S_(ACID, "SQUELCH"), S_(ANALOG, "MOOG BASS"), S_(ANALOG, "PWM BASS"), S_(ANALOG, "REESE"),
         S_(ANALOG, "SQR BASS"), S_(PFM, "FM BASS"), S_(ACID, "SQUELCH"), S_(ACID, "ACID SQUARE"), S_(SID, "DEEP PULSE")},
        {S_(ANALOG, "SUPERSAW"), S_(ANALOG, "RAVE"), S_(ANALOG, "SAW LEAD"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "SOLO SQUARE"),
         S_(SID, "PWM LEAD"), S_(PFM, "SATELLITE"), S_(GENESIS, "HERO LEAD"), S_(ANALOG, "SUPERSAW"), S_(SID, "TITLE SCREEN")},
        {S_(ANALOG, "PLUCK"), S_(ANALOG, "BLIP"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "ICE TINE"), S_(PFM, "CHIME ARRAY"),
         S_(PFM, "PULSE CLOCK"), S_(SAMPLE, "GLOCK"), S_(SID, "C64 ARP"), S_(SID, "RING BELL"), S_(MORPH, "SPUTNIK")},
    };
    static const rs_snd_t UKG[RR_N][10] = {
        {S_(PFM, "DIGITAL EP"), S_(EPIANO, "DYNO EP"), S_(GENESIS, "ORGAN"), S_(ANALOG, "POLY KEYS"), S_(EPIANO, "RHODES"),
         S_(GLORP, "WAH CHORDS"), S_(DCO, "SOFT KEYS"), S_(ANALOG, "PLUCK"), S_(GENESIS, "CLAV"), S_(SAMPLE, "HOUSE PIANO")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "REESE"), S_(ANALOG, "MOOG BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SUB THUMP"),
         S_(ANALOG, "PWM BASS"), S_(GENESIS, "GEN BASS"), S_(ANALOG, "SQR BASS"), S_(SID, "FUNK BASS"), S_(DCO, "SUB SQUARE")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(ANALOG, "SAW LEAD"), S_(GENESIS, "FLUTE"), S_(ANALOG, "BRASS"), S_(SAMPLE, "VIBES"),
         S_(PFM, "SATELLITE"), S_(SAMPLE, "NIGHT SAX"), S_(ANALOG, "SOLO SQUARE"), S_(GLORP, "GLOOP LEAD"), S_(SAMPLE, "KALIMBA")},
        {S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "GLOCK"),
         S_(PFM, "CHIME ARRAY"), S_(ANALOG, "PLUCK"), S_(SAMPLE, "DREAM VIBES"), S_(SAMPLE, "KALIMBA"), S_(PFM, "ICE TINE")},
    };
    static const rs_snd_t BREAKS[RR_N][10] = {
        {S_(ANALOG, "POLY KEYS"), S_(ANALOG, "DARK PAD"), S_(ANALOG, "STRINGS"), S_(SAMPLE, "ORCH HIT"), S_(GLORP, "WAH CHORDS"),
         S_(GENESIS, "ORGAN"), S_(ANALOG, "PLUCK"), S_(PFM, "DIGITAL EP"), S_(ANALOG, "SWEEP PAD"), S_(SAMPLE, "RAVE PIANO")},
        {S_(ACID, "303"), S_(ACID, "ACID DRIVE"), S_(ANALOG, "REESE"), S_(ANALOG, "MOOG BASS"), S_(ANALOG, "SUB BASS"),
         S_(GLORP, "FROG BASS"), S_(GENESIS, "ROCK BASS"), S_(GENESIS, "SLAP BASS"), S_(PFM, "FM BASS"), S_(SID, "BUZZ BASS")},
        {S_(ANALOG, "RAVE"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "SAW LEAD"), S_(SID, "SYNC SCREAM"), S_(GLORP, "SWAMP TALK"),
         S_(GLORP, "GLOOP LEAD"), S_(ANALOG, "SOLO SQUARE"), S_(ACID, "SCREAM"), S_(ANALOG, "SUPERSAW"), S_(DCO, "HOOVER 6")},
        {S_(PFM, "CHIME ARRAY"), S_(ANALOG, "BLIP"), S_(PFM, "PULSE CLOCK"), S_(PFM, "CRYSTAL BELL"), S_(MORPH, "SPUTNIK"),
         S_(ANALOG, "PLUCK"), S_(MORPH, "DEAD STAR"), S_(PFM, "ICE TINE"), S_(SID, "RING BELL"), S_(MORPH, "NUMBERS")},
    };
    static const rs_snd_t SYNTH[RR_N][10] = {
        {S_(ANALOG, "POLY KEYS"), S_(DCO, "DCO STRINGS"), S_(DCO, "PWM PAD"), S_(ANALOG, "SWEEP PAD"), S_(PFM, "DIGITAL EP"),
         S_(ANALOG, "SOFT PAD"), S_(ANALOG, "DARK PAD"), S_(DCO, "DCO BRASS"), S_(DCO, "DCO BRASS"), S_(SID, "DREAM PAD")},
        {S_(ANALOG, "PWM BASS"), S_(ANALOG, "MOOG BASS"), S_(ANALOG, "SQR BASS"), S_(ANALOG, "SUB BASS"), S_(PFM, "FM BASS"),
         S_(GENESIS, "GEN BASS"), S_(SID, "DEEP PULSE"), S_(DCO, "SUB SQUARE"), S_(GENESIS, "ROCK BASS"), S_(DCO, "DCO BASS")},
        {S_(ANALOG, "SAW LEAD"), S_(ANALOG, "SOLO SQUARE"), S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "BRASS"), S_(ANALOG, "SUPERSAW"),
         S_(GENESIS, "HERO LEAD"), S_(SID, "PWM LEAD"), S_(PFM, "SATELLITE"), S_(SAMPLE, "SMOOTH SAX"), S_(DCO, "DCO LEAD")},
        {S_(PFM, "ICE TINE"), S_(PFM, "CRYSTAL BELL"), S_(DCO, "ARP PLUCK"), S_(ANALOG, "BLIP"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "GLOCK"), S_(PFM, "PULSE CLOCK"), S_(SAMPLE, "VIBES"), S_(GENESIS, "BELL PAD"), S_(PFM, "CRYSTAL BELL")},
    };
    static const rs_snd_t EURO[RR_N][10] = {
        {S_(ANALOG, "POLY KEYS"), S_(SAMPLE, "HOUSE PIANO"), S_(GENESIS, "STRINGS"), S_(DCO, "DCO STRINGS"), S_(SID, "HARPSI"),
         S_(GENESIS, "ORGAN"), S_(PFM, "DIGITAL EP"), S_(ANALOG, "PLUCK"), S_(DCO, "DCO BRASS"), S_(SAMPLE, "ORCH HIT")},
        {S_(ANALOG, "SQR BASS"), S_(ANALOG, "PWM BASS"), S_(GENESIS, "GEN BASS"), S_(GENESIS, "ROCK BASS"), S_(SID, "SID PULSE"),
         S_(ANALOG, "MOOG BASS"), S_(PFM, "FM BASS"), S_(SID, "BUZZ BASS"), S_(SID, "SYNC BASS"), S_(DCO, "DCO BASS")},
        {S_(ANALOG, "SUPERSAW"), S_(ANALOG, "SAW LEAD"), S_(GENESIS, "HERO LEAD"), S_(ANALOG, "BRASS"), S_(ANALOG, "SYNC LEAD"),
         S_(ANALOG, "SOLO SQUARE"), S_(SID, "TITLE SCREEN"), S_(SID, "ARCADE LEAD"), S_(ANALOG, "RAVE"), S_(SID, "PWM LEAD")},
        {S_(SID, "C64 ARP"), S_(ANALOG, "PLUCK"), S_(ANALOG, "BLIP"), S_(PFM, "ICE TINE"), S_(SAMPLE, "GLOCK"),
         S_(PFM, "CRYSTAL BELL"), S_(PFM, "CHIME ARRAY"), S_(SID, "RING BELL"), S_(PFM, "PULSE CLOCK"), S_(PFM, "CRYSTAL BELL")},
    };
    static const rs_snd_t TRIP[RR_N][10] = {
        {S_(SAMPLE, "LOFI PIANO"), S_(SAMPLE, "WORN TAPE"), S_(PFM, "GLASS PAD"), S_(ANALOG, "DARK PAD"), S_(DCO, "WARM PAD"),
         S_(SAMPLE, "UPRIGHT"), S_(SAMPLE, "VHS VIBES"), S_(GENESIS, "ORGAN"), S_(ANALOG, "SOFT PAD"), S_(EPIANO, "RHODES")},
        {S_(ANALOG, "SUB BASS"), S_(ANALOG, "MOOG BASS"), S_(GENESIS, "SUB THUMP"), S_(SID, "DEEP PULSE"), S_(PFM, "FM BASS"),
         S_(ANALOG, "PWM BASS"), S_(SID, "SID TRI BASS"), S_(ANALOG, "SUB BASS"), S_(GLORP, "TOAD"), S_(GENESIS, "GEN BASS")},
        {S_(SAMPLE, "NIGHT SAX"), S_(SAMPLE, "SMOOTH SAX"), S_(ANALOG, "WIND"), S_(SAMPLE, "VIBES"), S_(GENESIS, "FLUTE"),
         S_(MORPH, "CARRIER"), S_(GENESIS, "HARMONICA"), S_(SID, "TRI FLUTE"), S_(PFM, "SATELLITE"), S_(PFM, "CRYSTAL BELL")},
        {S_(SAMPLE, "VIBES"), S_(SAMPLE, "GLOCK"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MARIMBA"),
         S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "DREAM VIBES"), S_(GENESIS, "MUSIC BOX"), S_(PFM, "ICE TINE"), S_(SAMPLE, "VIBES")},
    };
    static const rs_snd_t TECHNO[RR_N][10] = {
        {S_(ANALOG, "DARK PAD"), S_(ANALOG, "PLUCK"), S_(ANALOG, "BLIP"), S_(ANALOG, "POLY KEYS"), S_(MORPH, "COLD START"),
         S_(DCO, "GLASS CHORDS"), S_(ANALOG, "SWEEP PAD"), S_(PFM, "ICE TINE"), S_(SAMPLE, "RAVE PIANO"), S_(GENESIS, "ORGAN")},
        {S_(ACID, "303"), S_(ACID, "ACID DRIVE"), S_(ANALOG, "SUB BASS"), S_(ANALOG, "REESE"), S_(MORPH, "PULSAR"),
         S_(MORPH, "DARK SIDE"), S_(PFM, "FM BASS"), S_(ANALOG, "MOOG BASS"), S_(ACID, "DEEP ACID"), S_(SID, "DEEP PULSE")},
        {S_(ANALOG, "SYNC LEAD"), S_(ANALOG, "RAVE"), S_(ANALOG, "SAW LEAD"), S_(ANALOG, "SUPERSAW"), S_(GLORP, "GLOOP LEAD"),
         S_(PFM, "SATELLITE"), S_(MORPH, "TELEMETRY"), S_(SID, "SYNC SCREAM"), S_(ANALOG, "SOLO SQUARE"), S_(DCO, "HOOVER 6")},
        {S_(PFM, "CHIME ARRAY"), S_(ANALOG, "BLIP"), S_(PFM, "PULSE CLOCK"), S_(PFM, "CRYSTAL BELL"), S_(MORPH, "SPUTNIK"),
         S_(ANALOG, "PLUCK"), S_(MORPH, "DEAD STAR"), S_(PFM, "ICE TINE"), S_(SID, "RING BELL"), S_(MORPH, "NUMBERS")},
    };
    static const rs_snd_t FOOT[RR_N][10] = {
        {S_(EPIANO, "DYNO EP"), S_(PFM, "DIGITAL EP"), S_(EPIANO, "RHODES"), S_(SAMPLE, "VHS VIBES"), S_(ANALOG, "POLY KEYS"),
         S_(DCO, "SOFT KEYS"), S_(PFM, "GLASS PAD"), S_(SAMPLE, "LOFI PIANO"), S_(ANALOG, "PLUCK"), S_(SAMPLE, "HOUSE PIANO")},
        {S_(ANALOG, "SUB BASS"), S_(GENESIS, "SUB THUMP"), S_(ANALOG, "SUB BASS"), S_(ANALOG, "REESE"), S_(SID, "DEEP PULSE"),
         S_(PFM, "FM BASS"), S_(ANALOG, "MOOG BASS"), S_(ANALOG, "PWM BASS"), S_(ANALOG, "SUB BASS"), S_(GENESIS, "GEN BASS")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "VIBES"), S_(ANALOG, "SAW LEAD"), S_(SAMPLE, "KALIMBA"), S_(GENESIS, "FLUTE"),
         S_(PFM, "SATELLITE"), S_(SAMPLE, "NIGHT SAX"), S_(ANALOG, "SOLO SQUARE"), S_(GENESIS, "MARIMBA"), S_(ANALOG, "BRASS")},
        {S_(SAMPLE, "GLOCK"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CRYSTAL BELL"), S_(PFM, "CHIME ARRAY"),
         S_(SAMPLE, "VIBES"), S_(PFM, "ICE TINE"), S_(SAMPLE, "DREAM VIBES"), S_(GENESIS, "BELL PAD"), S_(GENESIS, "MARIMBA")},
    };
    /* (Nov 29: the CLASSICS: a home keyboard's voices: organ, accordion (HARMONICA), brass, piano, strings, flute, bells) */
    static const rs_snd_t BAND[RR_N][10] = {                     /* MARCH, POLKA */
        {S_(DCO, "DCO BRASS"), S_(GENESIS, "ORGAN"), S_(SID, "SID ORGAN"), S_(GENESIS, "GEN PIANO"), S_(DCO, "DCO BRASS"),
         S_(GENESIS, "ORGAN"), S_(GENESIS, "GEN PIANO"), S_(SID, "SID KEYS"), S_(GENESIS, "STRINGS"), S_(SAMPLE, "UPRIGHT")},
        {S_(GENESIS, "GEN BASS"), S_(GENESIS, "ROCK BASS"), S_(PFM, "FM BASS"), S_(SID, "SID TRI BASS"), S_(ANALOG, "MOOG BASS"),
         S_(GENESIS, "GEN BASS"), S_(SID, "MONTY BASS"), S_(GENESIS, "SUB THUMP"), S_(PFM, "FM BASS"), S_(GENESIS, "GEN BASS")},
        {S_(GENESIS, "FLUTE"), S_(GENESIS, "BRASS"), S_(SID, "TRI FLUTE"), S_(GENESIS, "HARMONICA"), S_(GENESIS, "BRASS"),
         S_(ANALOG, "BRASS"), S_(SID, "SID SOLO"), S_(GENESIS, "SQUARE LEAD"), S_(GENESIS, "HARMONICA"), S_(GENESIS, "FLUTE")},
        {S_(SAMPLE, "GLOCK"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MUSIC BOX"), S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "GLOCK"),
         S_(SID, "RING BELL"), S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(GENESIS, "MARIMBA"), S_(PFM, "CHIME ARRAY")},
    };
    static const rs_snd_t BALLROOM[RR_N][10] = {                 /* WALTZ, TANGO */
        {S_(GENESIS, "STRINGS"), S_(ANALOG, "STRINGS"), S_(GENESIS, "GEN PIANO"), S_(SAMPLE, "UPRIGHT"), S_(GENESIS, "HARP"),
         S_(GENESIS, "GEN PIANO"), S_(GENESIS, "ORGAN"), S_(ANALOG, "PWM STR"), S_(SID, "HARPSI"), S_(SAMPLE, "LOFI PIANO")},
        {S_(GENESIS, "GEN BASS"), S_(SID, "SID TRI BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "GEN BASS"), S_(ANALOG, "MOOG BASS"),
         S_(GENESIS, "SUB THUMP"), S_(SID, "MONTY BASS"), S_(GENESIS, "ROCK BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "GEN BASS")},
        {S_(GENESIS, "HARMONICA"), S_(GENESIS, "FLUTE"), S_(SAMPLE, "VIBES"), S_(GENESIS, "HARMONICA"), S_(SID, "TRI FLUTE"),
         S_(SAMPLE, "SMOOTH SAX"), S_(GENESIS, "BRASS"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "FLUTE"), S_(GENESIS, "HARP")},
        {S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MUSIC BOX"), S_(SAMPLE, "GLOCK"), S_(GENESIS, "HARP"), S_(PFM, "CRYSTAL BELL"),
         S_(SAMPLE, "VIBES"), S_(SAMPLE, "KALIMBA"), S_(GENESIS, "BELL PAD"), S_(PFM, "ICE TINE"), S_(SAMPLE, "DREAM VIBES")},
    };
    static const rs_snd_t JAZZ[RR_N][10] = {                     /* SWING, BOSSA NOVA, SAMBA */
        {S_(SAMPLE, "UPRIGHT"), S_(GENESIS, "GEN PIANO"), S_(SAMPLE, "LOFI PIANO"), S_(SAMPLE, "VIBES"), S_(GENESIS, "ORGAN"),
         S_(EPIANO, "DYNO EP"), S_(EPIANO, "RHODES"), S_(PFM, "DIGITAL EP"), S_(SID, "SID ORGAN"), S_(SAMPLE, "UPRIGHT")},
        {S_(SID, "SID TRI BASS"), S_(GENESIS, "GEN BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SUB THUMP"), S_(SID, "SID TRI BASS"),
         S_(GENESIS, "GEN BASS"), S_(ANALOG, "SUB BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SLAP BASS"), S_(GENESIS, "GEN BASS")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(SAMPLE, "NIGHT SAX"), S_(GENESIS, "FLUTE"), S_(SAMPLE, "VIBES"), S_(GENESIS, "BRASS"),
         S_(SID, "TRI FLUTE"), S_(GENESIS, "HARMONICA"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "SMOOTH SAX"), S_(GENESIS, "FLUTE")},
        {S_(SAMPLE, "VIBES"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "GLOCK"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "KALIMBA"),
         S_(PFM, "CRYSTAL BELL"), S_(SAMPLE, "DREAM VIBES"), S_(GENESIS, "HARP"), S_(SAMPLE, "VHS VIBES"), S_(PFM, "CRYSTAL BELL")},
    };
    static const rs_snd_t OLDIES[RR_N][10] = {                   /* SLOW ROCK, ROCK & ROLL, COUNTRY */
        {S_(GENESIS, "GEN PIANO"), S_(SAMPLE, "UPRIGHT"), S_(GENESIS, "ORGAN"), S_(GENESIS, "CLAV"), S_(SID, "SID ORGAN"),
         S_(SID, "HARPSI"), S_(ANALOG, "PLUCK"), S_(SAMPLE, "LOFI PIANO"), S_(GENESIS, "STRINGS"), S_(SID, "SID KEYS")},
        {S_(GENESIS, "ROCK BASS"), S_(GENESIS, "GEN BASS"), S_(SID, "SID TRI BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SLAP BASS"),
         S_(ANALOG, "MOOG BASS"), S_(SID, "MONTY BASS"), S_(GENESIS, "GEN BASS"), S_(GENESIS, "ROCK BASS"), S_(PFM, "FM BASS")},
        {S_(SAMPLE, "SMOOTH SAX"), S_(GENESIS, "HARMONICA"), S_(SAMPLE, "NIGHT SAX"), S_(SID, "SYNC LEAD"), S_(GENESIS, "BRASS"),
         S_(GENESIS, "SQUARE LEAD"), S_(SID, "SID SOLO"), S_(ANALOG, "SAW LEAD"), S_(GENESIS, "FLUTE"), S_(GENESIS, "HERO LEAD")},
        {S_(SAMPLE, "VIBES"), S_(SAMPLE, "GLOCK"), S_(GENESIS, "MUSIC BOX"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "MARIMBA"),
         S_(SID, "RING BELL"), S_(GENESIS, "HARP"), S_(SAMPLE, "VHS VIBES"), S_(SAMPLE, "KALIMBA"), S_(PFM, "CHIME ARRAY")},
    };
    static const rs_snd_t LATIN[RR_N][10] = {                    /* CHA-CHA, RUMBA */
        {S_(GENESIS, "GEN PIANO"), S_(SAMPLE, "UPRIGHT"), S_(GENESIS, "ORGAN"), S_(EPIANO, "DYNO EP"), S_(SAMPLE, "LOFI PIANO"),
         S_(GENESIS, "CLAV"), S_(SID, "SID ORGAN"), S_(EPIANO, "RHODES"), S_(GENESIS, "HARP"), S_(SAMPLE, "UPRIGHT")},
        {S_(GENESIS, "GEN BASS"), S_(SID, "SID TRI BASS"), S_(PFM, "FM BASS"), S_(GENESIS, "SLAP BASS"), S_(GENESIS, "SUB THUMP"),
         S_(ANALOG, "SUB BASS"), S_(GENESIS, "GEN BASS"), S_(PFM, "FM BASS"), S_(SID, "SID TRI BASS"), S_(GENESIS, "ROCK BASS")},
        {S_(GENESIS, "BRASS"), S_(GENESIS, "FLUTE"), S_(SAMPLE, "SMOOTH SAX"), S_(GENESIS, "MARIMBA"), S_(SID, "TRI FLUTE"),
         S_(SAMPLE, "VIBES"), S_(ANALOG, "BRASS"), S_(GENESIS, "BRASS"), S_(GENESIS, "HARMONICA"), S_(GENESIS, "FLUTE")},
        {S_(GENESIS, "MARIMBA"), S_(GENESIS, "MARIMBA"), S_(SAMPLE, "VIBES"), S_(SAMPLE, "KALIMBA"), S_(SAMPLE, "GLOCK"),
         S_(PFM, "CRYSTAL BELL"), S_(PFM, "CRYSTAL BELL"), S_(GENESIS, "HARP"), S_(SAMPLE, "DREAM VIBES"), S_(PFM, "ICE TINE")},
    };
#undef S_
    static const rs_snd_t (*const BY[ST_N])[10] = {CHIP, CHILL, ELECTRO, LOFI, CITY, CITY, FUNK, JUNGLE, DNB, HOUSE, TRANCE, UKG,
                                                   BREAKS, SYNTH, EURO, TRIP, LOFI, TECHNO, FOOT,
                                                   BAND, BAND, BALLROOM, JAZZ, OLDIES, OLDIES, OLDIES, JAZZ, JAZZ, BALLROOM,
                                                   LATIN, LATIN};
    uint32_t tries;
    for (tries = 0; tries < 4u; tries++) {
        const rs_snd_t *s = &BY[rsg.sty % ST_N][role % RR_N][bs_in(10)];
        if (rs_named(t, s->e, s->name))
            return;
    }
    rs_sound(t, cat);
}
/* the generator's dice (Nov 29 2026, the GENERATE pop-up: "buttons for Drums Perc Chords Bass and then users can select
 * what they want generated", the others kept): one seed for the song's frame (genre, key, tempo, swing, the chords, the
 * sections' pace, the arrangement, VAPORWAVE's VAPOR), one for each part, so a part rolled again leaves the others' dice
 * (and so their state: the bass on the kept drums' kicks) as they were. RANDOM SONG: all six from its one seed */
enum { RP_DRUMS, RP_PERC, RP_CHORDS, RP_BASS, RP_LEAD, RP_N };
#define RP_ALL ((1u << RP_N) - 1u)
static const uint8_t CLS_PART[NCLS] = {RP_DRUMS, RP_CHORDS, RP_BASS, RP_LEAD, RP_PERC};   /* (by CLS_ROGUE ..) */
static uint32_t rs_seeds[1 + RP_N];                       /* [0] the frame, [1 + RP_*] the parts' */
static uint8_t rs_given;                                  /* the next roll's seeds set (felucca_web.c web_gen), not from its one */
static uint8_t rs_mask = RP_ALL;                          /* the parts written (bit RP_*); the rest of a fresh song empty */
static uint8_t rs_key_root = RS_ANY, rs_key_minor = RS_ANY;   /* the key asked for: C 0 .. B 11; 0 major, 1 minor */
static uint32_t rs_mix(uint32_t a, uint32_t b)
{
    uint32_t x = a * 2654435761u ^ (b + 0x9E3779B9u) * 0x85EBCA6Bu;
    x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
    return x | 1u;
}
static int rs_mode_minor(uint32_t mode) { return mode == RM_MIN || mode == RM_DOR; }
/* the song's plan from the seeds: everything rs_part and the sounds read (rsg), nothing written to the song */
static void rs_plan(void)
{
    rs_ch_t tmp[4];
    uint32_t sty, np, a, b, c, mode = RM_MAJ, m2, k, tries;
    const char *ok[PROG_MAX];
    uint32_t nok = 0;
    bs_rng = rs_seeds[0];                                 /* ---- the frame */
    sty = bs_in(ST_N);
    if (rs_genre < ST_N)
        sty = rs_genre;
    rsg.genre = (uint8_t)sty;
    if (sty == ST_VAPOR) {                                /* VAPORWAVE (Ed, Nov 26: "just resampled audio slowed down"):
                                                           * another genre's song, then VAPOR on it */
        static const uint8_t SRC[5] = {ST_CITY, ST_CITY, ST_LOFI, ST_CHILL, ST_FUNK};
        sty = SRC[bs_in(5)];
    }
    rsg.sty = (uint8_t)sty;
    rsg.bpm = (uint8_t)(STYLE[sty].bpm + 2 * bs_in(STYLE[sty].n));
    rsg.swing = (uint8_t)(STYLE[sty].swing + bs_in(STYLE[sty].sw));
    rsg.meter = STYLE[sty].meter;                         /* (Nov 29: 3/4 and 12/8, the CLASSICS' WALTZ and SLOW ROCK) */
    rsg.bs = (uint8_t)(rsg.meter ? 12u : 16u);
    rsg.bt = (uint8_t)(rsg.meter == 2u ? 3u : 4u);
    rsg.div = (uint8_t)(rsg.meter == 2u ? 4u : 2u);      /* (params.c N_DIV: 2 1/16, 4 8T) */
    if (rsg.meter == 2u)
        rsg.swing = 0;
    rsg.rich = STYLE[sty].rich;
    {                                                     /* the key's kind (major: M x l; minor: m d): asked, else as one
                                                           * of the genre's progressions is (the frame's: CHORDS rolled
                                                           * again keep it, so the kept bass stays in key) */
        uint32_t n = 0;
        while (n < PROG_MAX && PROGS[sty][n]) n++;
        rsg.minor = (uint8_t)(rs_key_minor <= 1u ? rs_key_minor : n && rs_parse(PROGS[sty][bs_in(n)], tmp, &m2) ? rs_mode_minor(m2) : 0);
    }
    rsg.tonic = 45 + (int32_t)bs_in(12);                   /* the chords' tonic: A2..G#3 (+12: their register); the key asked */
    if (rs_key_root < 12u)
        rsg.tonic = 45 + (int32_t)((rs_key_root + 3u) % 12u);
    rsg.hr = (uint8_t)(rsg.meter ? 12u : bs_chance(STYLE[sty].slow) ? 16u : 8u);   /* item 3: the chords' pace (the section 2
                                                           * or 4 bars; 12-step bars: a chord a bar, the section 48) */
    rsg.len = (uint8_t)(rsg.hr * 4u);
    rsg.vap[0] = rsg.vap[1] = 0;
    if (rsg.genre == ST_VAPOR) {                          /* (VAPORWAVE: slowed and warbly always, dusty mostly, crushed now and
                                                           * then: felucca_web.c G_DRLVL = SLOWED << 8 | WOW, G_DRREV = VINYL
                                                           * << 8 | CRUSH, 0..127) */
        uint32_t slow = 30 + bs_in(41), wow = 26 + bs_in(30), vinyl = bs_chance(80) ? 20 + bs_in(40) : 0,
                 crush = bs_chance(20) ? 8 + bs_in(24) : 0;
        rsg.vap[0] = (uint16_t)(slow << 8 | wow);
        rsg.vap[1] = (uint16_t)(vinyl << 8 | crush);
    }
    bs_rng = rs_seeds[1 + RP_DRUMS];                      /* ---- the drums: the beat, written or generated */
    rsg.half = (uint8_t)bs_chance(STYLE[sty].half);
    rsg.floor = (uint8_t)bs_chance(STYLE[sty].floor);
    rsg.sixteen = (uint8_t)bs_chance(40);
    rsg.snare = (uint8_t)(STYLE[sty].clap == 2u ? (bs_chance(60) ? 4u : 6u) : STYLE[sty].clap == 1u && bs_chance(50) ? 6u : 2u);
    rsg.hat = STYLE[sty].hat[bs_in(4)];
    rsg.oh = (uint8_t)(sty == ST_CHIP ? 0u : bs_in(3));
    rsg.hpan = (uint8_t)(14 + bs_in(19));
    rsg.grv = (uint8_t)(bs_chance(STYLE[sty].written) ? STYLE[sty].grooves[bs_in(8)] : 0xFFu);
    if (rsg.grv != 0xFFu && GROOVES[rsg.grv].v[GR_S] == 0) {   /* (a groove with its backbeat on the clap row: half time if
                                                                 * that's on 3, not on 2 and 4) */
        const char *r = GROOVES[rsg.grv].v[GR_R];
        rsg.half = (uint8_t)(r && r[8] != '.' && r[4] == '.');
    }
    rs_drums_make();
    {                                                     /* (Nov 29) the fills: the intro's and the A section's now and then
                                                           * (short in a 2-bar one), the B section's mostly, the bridge's always;
                                                           * a song's all different */
        static const uint8_t CH[RS_N] = {45, 50, 90, 100, 0, 0};
        uint32_t lo = 0, hi = 0, sec;
        for (sec = 0; sec < RS_N; sec++) {
            uint32_t maxl = sec == RS_BRIDGE || (sec == RS_CHORUS && rsg.len >= 64u) ? (rsg.meter ? 8u : 16u) :
                            rsg.len <= 32u && sec != RS_CHORUS ? 4u : 8u, f;
            rsg.fill[sec] = 0xFFu;
            if (!CH[sec] || !bs_chance(CH[sec]))
                continue;
            f = rs_fill_pick(maxl, lo, hi);
            rsg.fill[sec] = (uint8_t)f;
            if (f != 0xFFu && !rsg.meter) {
                if (f < 32u) lo |= 1u << f;
                else hi |= 1u << (f - 32u);
            }
        }
        rsg.build = (uint8_t)bs_in(5);
    }
    bs_rng = rs_seeds[1 + RP_PERC];                       /* ---- PERC: euclidean, its own density by the style */
    rsg.perc = (uint8_t)bs_in(4);
    rsg.extra = (uint8_t)(bs_chance(50) ? 128u : 4u);
    rsg.sh = (uint8_t)bs_in(2);
    rsg.ppan = (uint8_t)(32 + bs_in(25));
    {
        uint32_t k1 = STYLE[sty].pk[0] + bs_in(STYLE[sty].pk[1]);
        rsg.p1[0] = rs_euclid(k1, 2u + bs_in(5));
        rsg.p1[1] = rs_euclid(k1 + 1u, 1u + bs_in(5));
        rsg.p2 = rs_euclid(STYLE[sty].sk[0] + bs_in(STYLE[sty].sk[1]), bs_in(2));
    }
    bs_rng = rs_seeds[1 + RP_CHORDS];                     /* ---- the chords: the progressions (of the key's kind), their rhythm */
    for (np = 0; np < PROG_MAX && PROGS[sty][np]; np++)        /* the progressions of the key's kind (major: M x l; minor: m d) */
        if (rs_parse(PROGS[sty][np], tmp, &m2) && rs_mode_minor(m2) == (int)rsg.minor)
            ok[nok++] = PROGS[sty][np];
    if (!nok)
        for (np = 0; np < PROG_MAX && PROGS[sty][np]; np++)
            ok[nok++] = PROGS[sty][np];
    a = bs_in(nok);                                       /* the A section's, the B section's (another of the same mode), the
                                                           * bridge's (a third, else the scale's IV V iii vi) */
    if (!nok || !rs_parse(ok[a], rsg.prog[0], &mode)) { mode = RM_MAJ; rs_parse("M:1 5 6m 4", rsg.prog[0], &mode); }
    b = a;
    for (tries = 0; tries < 16u && nok; tries++) {
        c = bs_in(nok);
        if (c != a && rs_parse(ok[c], tmp, &m2) && m2 == mode) { b = c; break; }
    }
    if (b == a) {                                         /* (no other in its mode: from its IV) */
        static const int8_t D4[4] = {3, 4, 2, 5};
        for (k = 0; k < 4u; k++) { rsg.prog[1][k] = rsg.prog[0][0]; rsg.prog[1][k].deg = D4[k]; rsg.prog[1][k].q = Q_DIA; rsg.prog[1][k].acc = 0; rsg.prog[1][k].inv = 0; }
    } else
        rs_parse(ok[b], rsg.prog[1], &m2);
    c = a;
    for (tries = 0; tries < 16u && nok; tries++) {
        uint32_t x = bs_in(nok);
        if (x != a && x != b && rs_parse(ok[x], tmp, &m2) && m2 == mode) { c = x; break; }
    }
    if (c == a || bs_chance(30)) {                        /* (the bridge somewhere new: the scale's own IV V iii vi, or vi
                                                           * IV V V; not the B section's) */
        static const int8_t DB[2][4] = {{3, 4, 2, 5}, {5, 3, 4, 4}};
        const int8_t *d = DB[b == a ? 1u : bs_in(2)];
        for (k = 0; k < 4u; k++) { rs_ch_t z = {d[k], 0, Q_DIA, 0}; rsg.prog[2][k] = z; }
    } else
        rs_parse(ok[c], rsg.prog[2], &m2);
    rsg.mode = (uint8_t)mode;
    rsg.sc = MODE[mode];
    rsg.crhy = STYLE[sty].crhy[bs_in(8)];
    bs_rng = rs_seeds[1 + RP_BASS];                       /* ---- the bass's job */
    rsg.bmode = STYLE[sty].bmode[bs_in(8)];
    rsg.appr = (uint8_t)bs_chance(STYLE[sty].appr);
    rsg.groove[0] = (uint8_t)bs_in(4);
    rsg.groove[1] = (uint8_t)((rsg.groove[0] + 1u + bs_in(3)) % 4u);
    bs_rng = rs_seeds[1 + RP_LEAD];                       /* ---- the lead: its rhythms, the hooks (item 4) */
    rsg.lead_up = (uint8_t)(sty == ST_CHIP);
    rsg.rhythm[0] = rsg.rhythm[1] = STYLE[sty].rhy[bs_in(4)];
    for (k = 0; k < 4u && rsg.rhythm[1] == rsg.rhythm[0]; k++)
        rsg.rhythm[1] = STYLE[sty].rhy[bs_in(4)];
    if (rsg.rhythm[1] == rsg.rhythm[0]) rsg.rhythm[1] = (uint8_t)(sty == ST_CHIP ? 5u : sty == ST_ELECTRO ? 7u : (rsg.rhythm[0] + 1u) % 4u);
    rs_motif_make(&rsg.mot[0], rsg.rhythm[0], 0);
    rs_motif_make(&rsg.mot[1], rsg.rhythm[1], 1);
}
/* a track's sound, its part's (the genre's kits and lists; CHORDS / BASS / LEAD a B side some of the time) */
static void rs_sound_of(uint32_t k)
{
    static const uint8_t P1[4] = {3, 2, 13, 14}, P2[4] = {15, 5, 12, 4};   /* PERC's: CLAP RIM CLAVE CONGA; SHAKER PD HAT
                                                                             * COWBELL CL HAT (eng_cycle.c PC_GM) */
    track_t *t = &trk[k];
    uint32_t c = trk_cls(k), sty = rsg.sty;
    bs_rng = rs_mix(rs_seeds[1 + CLS_PART[c]], 7u);
    if (k >= 1u && k <= B_N) {                            /* (no B side from the song before) */
        b_set(t, 0);
        memset(&bsr[k - 1u], 0, sizeof bsr[k - 1u]);
    }
    if (c == CLS_ROGUE || c == CLS_PERC) {                /* 0.10: the style's kits */
        set_engine_of(t, ENGI_CKIT);
        apply_preset_to(t, rs_kit(c == CLS_ROGUE ? STYLE[sty].kit[bs_in(8)] : STYLE[sty].pkit[bs_in(8)]));
        if (c == CLS_PERC) {                              /* (the second sound from another kit of the style's) */
            t->p[PC_SND(0)] = (int16_t)(P1[bs_in(4)] + 1u);
            t->p[PC_SND(1)] = (int16_t)(P2[bs_in(4)] + 1u);
            t->p[PC_KIT(1)] = (int16_t)rs_kit(STYLE[sty].pkit[bs_in(8)]);
            pc_source(t, 0);
            pc_source(t, 1);
        }
        return;
    }
    if (CLS_ROLE[c] == ROLE_BASS) rs_style_sound(t, RR_BASS, CAT_BASS);
    else if (c == CLS_MAGE) rs_style_sound(t, RR_LEAD, CAT_LEAD);
    else rs_style_sound(t, RR_CHORDS, bs_chance(50) ? CAT_KEYS : CAT_PAD);
    if (c == CLS_CLERIC)
        rsg.stab[0] = (uint8_t)(preset_cat(t->eng_req % NENGINES, t->preset) != CAT_PAD);
    if (c == CLS_CLERIC || (c == CLS_FIGHTER && bs_chance(50)) || (c == CLS_MAGE && bs_chance(40))) {
        bsr_t *b = bs_of(t);                              /* 0.10: a B side: its own sound, an octave off, panned apart */
        int32_t w = 18 + (int32_t)bs_in(17);
        if (!b || !b_set(t, 1))
            return;
        b_flip(t);
        if (c == CLS_CLERIC) rs_style_sound(t, RR_BELL, CAT_PLUCK);      /* (the style's bells over its chords) */
        else if (c == CLS_FIGHTER) rs_style_sound(t, bs_chance(50) ? RR_BASS : RR_BELL, CAT_BASS);
        else rs_style_sound(t, RR_LEAD, CAT_LEAD);
        b_flip(t);
        b->s.tr = c == CLS_FIGHTER ? (preset_cat(b->s.engine, b->s.preset) == CAT_BASS ? -12 : 12) : 12;
        b->s.lv = (int16_t)(c == CLS_FIGHTER ? 84 : 80 + bs_in(17));
        t->p[P_PAN] = (int16_t)(c == CLS_FIGHTER ? 0 : -w);
        b->s.pn = (int16_t)(c == CLS_FIGHTER ? 0 : w);
    }
}
/* track k's steps in section sec: its part's (a part not written: empty, the section's length) */
static void rs_write(uint32_t k, uint32_t sec, uint32_t on)
{
    uint32_t c = trk_cls(k);
    motion_clear(&trk[k]);
    trk[k].p[P_SDIV] = (int16_t)(rsg.div ? rsg.div : 2u);   /* (12/8: triplet 8ths; else 16ths, whatever it was before) */
    if (!on) {
        track_defaults_steps(&trk[k]);
        trk[k].p[P_SLEN] = (int16_t)rsg.len;
        return;
    }
    bs_rng = rs_mix(rs_seeds[1 + CLS_PART[c]], 100u + sec);
    rs_part(&trk[k], c, 0, sec);
}
/* the song's key on the melodic tracks (ROOT, SCALE: the page's KEY shows it, RANDOM's notes keep to it) */
static void rs_key_on(uint32_t k)
{
    if (CLS_ROLE[trk_cls(k)] == ROLE_DRUMS)
        return;
    trk[k].p[P_ROOT] = (int16_t)(rsg.tonic % 12);
    trk[k].p[P_SCALE] = (int16_t)MODE_SCL[rsg.mode % RM_N];
}
/* a whole song from one seed (the genre rs_genre's, else any; or from the seeds web_gen set): THE PARTY and its sounds,
 * PATTERN BANK A..F (intro, A section, B section, bridge, outro, build) and SONG's arrangement; the tracks left on the A
 * section (B). Called over NEW + DEFAULT SOUNDS (random_song) */
static void random_song_make(uint32_t seed)
{
    /* the arrangements: {pattern, 4-bar blocks, the tracks left out (bit k: T1 drums, chords, bass, lead, PERC)} */
    enum { I_ = RS_INTRO, V_ = RS_VERSE, C_ = RS_CHORUS, D_ = RS_BRIDGE, O_ = RS_OUTRO, B_ = RS_BUILD };
    static const uint8_t ARRS[5][13][3] = {
        {{I_, 1, 0}, {V_, 1, 8}, {V_, 1, 0}, {B_, 1, 0}, {C_, 2, 0}, {V_, 1, 0}, {B_, 1, 0}, {C_, 2, 0}, {D_, 1, 0},
         {C_, 2, 0}, {O_, 1, 0}},
        {{I_, 1, 0}, {V_, 2, 0}, {C_, 2, 0}, {V_, 1, 0}, {B_, 1, 0}, {C_, 2, 0}, {D_, 2, 0}, {C_, 2, 0}, {O_, 1, 0}},
        {{I_, 2, 8}, {V_, 1, 17}, {V_, 1, 0}, {C_, 1, 0}, {C_, 1, 8}, {V_, 1, 0}, {B_, 1, 0}, {C_, 2, 0}, {D_, 1, 0},
         {B_, 1, 0}, {C_, 2, 0}, {O_, 1, 0}},
        {{I_, 1, 0}, {V_, 2, 0}, {B_, 1, 0}, {C_, 2, 0}, {D_, 1, 0}, {C_, 2, 0}, {O_, 2, 0}},
        {{I_, 1, 0}, {B_, 1, 0}, {C_, 2, 0}, {V_, 2, 0}, {B_, 1, 0}, {C_, 2, 0}, {D_, 1, 0}, {C_, 2, 0}, {O_, 1, 0}},
    };
    uint32_t k, sec, f;
    if (!rs_given)
        for (k = 0; k <= RP_N; k++)
            rs_seeds[k] = rs_mix(seed, k);
    rs_given = 0;
    undo_depth++;                                         /* (random_song keeps one undo copy: NEW's) */
    rs_plan();
    song.g[G_BPM] = (int16_t)rsg.bpm;
    song.g[G_SWING] = (int16_t)rsg.swing;
#if SPK_NU                                                /* Spelunkr's web build: VAPOR off (Ed: "leave the effects off the
                                                           * random songs"), but VAPORWAVE's (felucca_web.c vap_get) */
    song.g[G_DRLVL] = (int16_t)rsg.vap[0];
    song.g[G_DRREV] = (int16_t)rsg.vap[1];
#endif
    for (k = 0; k < NTRK; k++)                            /* the sounds, the genre's (every track's: one not written gets its
                                                           * part's sound, ready for the player's own) */
        rs_sound_of(k);
#if RONDO_LAYOUT
    for (sec = 0; sec < RS_N; sec++) {                    /* the six patterns, A..F */
        f = motion_guard();
        memset(&motion, 0, sizeof motion);                 /* (each pattern its own locks: the pans) */
        motion_unguard(f);
        for (k = 0; k < NTRK; k++)
            rs_write(k, sec, (rs_mask >> CLS_PART[trk_cls(k)]) & 1u);
        motion_set_enabled(&trk[0], 1);
        motion_set_enabled(&trk[1], 1);                   /* (the build's swell, the outro's fade: LEVEL locks) */
        motion_set_enabled(&trk[PERC_TRK], 1);
        f = motion_guard();
        bank_take(sec);
        bank.dirty |= (uint8_t)(1u << sec);
        motion_unguard(f);
    }
    f = motion_guard();
    bank.cur = RS_VERSE;                                  /* (the A section to play, to jam on) */
    bank.queue = CHAIN_OFF;
    bank_give(RS_VERSE);
    motion_unguard(f);
    chain_defaults(&chain_config);
    {                                                     /* the arrangement: a template, its lengths and drops varied (the
                                                           * frame's: its own dice) */
        const uint8_t (*arr)[3];
        uint32_t n = 0, r, per = 64u / rsg.len;
        bs_rng = rs_mix(rs_seeds[0], 99u);
        arr = ARRS[bs_in(5)];
        for (r = 0; r < 13u && arr[r][1] && n < CHAIN_ROWS; r++, n++) {
            chain_row_t *row = &chain_config.row[n];
            uint32_t p = arr[r][0], blocks = arr[r][1], drop = arr[r][2];
            if ((p == RS_VERSE || p == RS_CHORUS) && r && arr[r + 1u][1]) {   /* (a little of its own: lengths, drops) */
                if (blocks == 2u && bs_chance(30)) blocks = 1;
                else if (blocks == 1u && p == RS_CHORUS && bs_chance(25)) blocks = 2;
                if (p == RS_VERSE && !drop && bs_chance(20)) drop = 16u;   /* (an A section without PERC) */
            }
            for (k = 0; k < NTRK; k++)
                row->slot[k] = (uint8_t)((drop >> k) & 1u ? CHAIN_SILENT : chain_val(p));
            row->repeat = (uint8_t)(blocks * per);
        }
        chain_config.count = (uint8_t)n;
    }
#else
    for (k = 0; k < NTRK; k++)
        rs_write(k, 1u, (rs_mask >> CLS_PART[trk_cls(k)]) & 1u);
    (void)sec; (void)f;
#endif
    for (k = 0; k < NTRK; k++)                            /* Spelunkr: the song's key on the melodic tracks (the keys stay
                                                           * free: QNT as it was) */
        rs_key_on(k);
    for (k = 0; k < NTRK; k++) {
        pat_sig[k] = steps_sig(&trk[k]);
        pat_last[k] = 0;
    }
    undo_depth--;
    song.sel = 0;
    ui.force = 1;
}
#if SPK_NU && RONDO_LAYOUT
/* the GENERATE pop-up's re-roll (Ed, Nov 29: the parts not ticked kept): the same frame (the song's seeds), the parts in
 * rs_mask written again in every pattern of A..F with their sounds; the other tracks, the tempo, the arrangement and
 * whatever the player changed in them left as they are. The caller keeps the undo copy (felucca_web.c gen_snap) */
static void rs_reroll(void)
{
    uint32_t k, sec, f, cur = bank.cur;
    rs_given = 0;
    rs_plan();
    f = motion_guard();
    bank_take(cur);                                       /* (the current pattern's edits into its copy first) */
    motion_unguard(f);
    for (k = 0; k < NTRK; k++)
        if ((rs_mask >> CLS_PART[trk_cls(k)]) & 1u) {
            seq_release(&trk[k]);
            rs_sound_of(k);
            rs_key_on(k);
        }
    for (sec = 0; sec < RS_N; sec++) {
        if (!((bank.used >> sec) & 1u))
            continue;
        f = motion_guard();
        bank_give(sec);
        motion_unguard(f);
        for (k = 0; k < NTRK; k++)
            if ((rs_mask >> CLS_PART[trk_cls(k)]) & 1u)
                rs_write(k, sec, 1);
        motion_set_enabled(&trk[0], 1);
        motion_set_enabled(&trk[1], 1);
        motion_set_enabled(&trk[PERC_TRK], 1);
        f = motion_guard();
        bank_take(sec);
        bank.dirty |= (uint8_t)(1u << sec);
        motion_unguard(f);
    }
    f = motion_guard();
    bank.queue = CHAIN_OFF;
    bank_give(cur);
    motion_unguard(f);
    for (k = 0; k < NTRK; k++) {
        pat_sig[k] = steps_sig(&trk[k]);
        pat_last[k] = 0;
    }
    ui.force = 1;
}
#endif
#if RONDO_LAYOUT && !defined(BS_NO_MENU)
/* MENU > GAME > RANDOM SONG (OCT+): NEW + DEFAULT SOUNDS, then a roll of the four patterns and the arrangement; SAVE held
 * undoes it (as NEW: the song before, its current pattern back in its key). Patterns of the user's in the bank besides
 * the current one would be written over (no room to keep a copy of them): then the first OCT+ says so and a second
 * within RS_ARM_MS rolls; a roll nothing has changed since rolls again at once */
#define RS_ARM_MS 4000u
static uint32_t rs_count, rs_arm_t;
static uint32_t rs_salt;                                  /* (the web page's: Math.random's 32 bits each roll, felucca_web.c
                                                           * web_rs_salt; without it the seed is the time since power-on
                                                           * alone, so two visitors rolling at the same moment of theirs
                                                           * got the same song, Nov 26 2026) */
static uint8_t rs_old_cur, rs_fresh;
static void random_undo(void)                             /* (project.c new_undo, after the song before is back) */
{
    uint32_t p, f = motion_guard();
    for (p = 0; p < RS_N; p++)                            /* the rolled patterns: gone (what they wrote over: lost, as said) */
        if (p != rs_old_cur) {
            memset(&bank_pat[p], 0, sizeof bank_pat[p]);
            bank.used &= (uint8_t)~(1u << p);
            bank.dirty |= (uint8_t)(1u << p);
            nw.used &= (uint8_t)~(1u << p);
        }
    bank.cur = rs_old_cur;                                /* the song before's pattern, in its own key again */
    bank.queue = CHAIN_OFF;
    bank_take(rs_old_cur);
    bank.dirty |= (uint8_t)(1u << rs_old_cur);
    motion_unguard(f);
    rs_fresh = 0;
}
static void random_song(void)
{
    uint8_t others = (uint8_t)(bank.used & ~(1u << bank.cur));
    if (chain_busy()) {
        ui_message("STOP TO EDIT");
        return;
    }
    if (others && !(rs_fresh && autosave_sig() == nw.after) && !(rs_arm_t && fm1_ms - rs_arm_t < RS_ARM_MS)) {
        rs_arm_t = fm1_ms | 1u;                           /* (the bank holds the user's patterns: OCT+ again) */
        ui_message("REPLACES PATTERNS A-F");
        str_cpy(ui.msg2, "[OCT+] AGAIN TO ROLL", sizeof ui.msg2);
        return;
    }
    rs_arm_t = 0;
    if (!(rs_fresh && autosave_sig() == nw.after))       /* (a roll again: the undo keeps the song before the first) */
        rs_old_cur = bank.cur;
    if (rs_fresh && autosave_sig() == nw.after) {         /* (re-roll: NEW's copy stays the user's song) */
        uint32_t f = motion_guard();
        bank.cur = rs_old_cur;
        motion_unguard(f);
        undo_depth++;
        for (uint32_t k = 0; k < NTRK; k++) {
            seq_release(&trk[k]);
            drum_mute[k] = 0;
            track_defaults(&trk[k]);
        }
        undo_depth--;
    } else {
        new_song(1);
    }
    random_song_make(((fm1_ms ^ (fm1_ticks() << 8)) * 2654435761u + ++rs_count * 40503u) ^ rs_salt);
    rs_salt = 0;
    morph_reset();
    nw.after = autosave_sig();                            /* (SAVE held: this roll back to what was) */
    new_undo_hook = random_undo;
    rs_fresh = 1;
    ui_message("RANDOM SONG");
    str_cpy(ui.msg2, "[SAVE] HOLD TO UNDO", sizeof ui.msg2);
}
#endif
#endif
