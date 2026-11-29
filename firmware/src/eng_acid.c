/* SPDX-License-Identifier: GPL-3.0-only
 * Spelunkr (Nov 29 2026): ACID (30), after the TB-303 (Ed: "we need more synth engines to match our more modern
 * patterns, specifically a TB 303 and some Juno style synthesis"). One oscillator (a saw, or the 303's square, a
 * pulse a little under half), a four-pole ladder with its feedback through a tanh (the 303's is a diode ladder; this
 * one is the transistor kind, its input driven the same way: the squelch), and the 303's own envelope for it: every
 * note opens the filter by ENV and it falls back as DECAY says (200 ms .. 2.5 s). A note played hard (an accent:
 * velocity 112 and up, so a step's ACCENT, 127) opens it further by ACCENT, louder (the velocity), and falls in the
 * shortest DECAY; the accents pass through SWEEP's slow follower first, so accents in a row climb (the 303's accent
 * capacitor: "the wow"). A SLIDE step (or LEGATO's held keys) glides into the next note without opening the filter
 * again: the envelope runs on (voice.c's glide, GLIDE OFF: GLIDE_SLIDE_MS, the 303's 60 ms). DRIVE: a tanh after
 * the filter, the distortion box acid tracks put it through. The amplitude is the track's ADSR (the sounds: no
 * attack, a long fall, a short release).
 *
 * State: s[0..3] the ladder's four stages (Q15), s[4] the filter envelope (Q24), ph[0] the oscillator; the accent
 * follower is the part's (acid_sw: the 303's capacitor outlives a note, so accents a note apart still climb). A fresh
 * voice (env 0) starts the ladder from rest; a retrigger keeps the stages (no click) */
#define ACID_POLY 4u
static const char *const N_ACID_WAVE[] = {"SAW", "SQR", 0};
static int32_t acid_sw[NPART];          /* per part: the accent follower (Q24) */

/* the ladder's coefficient for a cutoff of c16 (1/16 semitone, MIDI notes x 16): 1 - e^-w, w = 2 pi fc / FS (Q15;
 * the series to w^4, within 2 % to w = 1.5, 10.5 kHz) */
static int32_t lad_coef(int32_t c16)
{
    uint32_t inc = pitch_inc(clamp(c16, 0, 2047));
    int32_t w = (int32_t)(((uint64_t)inc * 205887u) >> 32), w2, w3, w4;   /* 2 pi inc / 2^32, Q15 */
    w = w > 49152 ? 49152 : w;
    w2 = (w * w) >> 15;
    w3 = (w2 * w) >> 15;
    w4 = (w3 * w) >> 15;
    return clamp(w - w2 / 2 + w3 / 6 - w4 / 24, 1, 29000);
}
/* one sample through the four poles: x in (Q15, the input), k the feedback (Q12, 4.0 = 16384 self-oscillates), f
 * lad_coef's; the feedback and the input through the tanh (softclip), so it stays bounded (each stage a mix of the
 * one before and itself) */
static inline int32_t lad_tick(int32_t *y, int32_t x, int32_t f, int32_t k)
{
    int32_t u = softclip(x - ((k * y[3]) >> 12));
    y[0] += (f * (u - y[0])) >> 15;
    y[1] += (f * (y[0] - y[1])) >> 15;
    y[2] += (f * (y[1] - y[2])) >> 15;
    y[3] += (f * (y[2] - y[3])) >> 15;
    return y[3];
}

static void acid_note_on(track_t *t, voice_t *v)
{
    int fresh = !v->env && !v->env_out;
    if (fresh) {                                        /* from rest: the ladder, the follower */
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = 0;
    }
    if (fresh || !t->slide_glide)                       /* a slide keeps the envelope running */
        v->s[4] = 1 << 24;
}

/* the note's accent (Q15): none below velocity 112, full at 127 */
static int32_t acid_acc(const voice_t *v)
{
    int32_t vel = v->mvel ? v->mvel : v->vel;
    return vel < 112 ? 0 : clamp((vel - 111) * 2048, 0, 32767);
}

static void acid_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t pi = (uint32_t)(t - trk) % NPART;
    int32_t acc = acid_acc(v), env = v->s[4], sw = acid_sw[pi], y[4];
    int32_t dec = clamp(p[P_E4], 0, 127), ms, d, cut16, f, k, comp, drv = clamp(p[P_E6], 0, 127), dg;
    int32_t swt = clamp(p[P_E7], 0, 127), tau;
    uint32_t ph = v->ph[0], inc = m->inc, i, sq = p[P_E0] == 1;
    if (n > CTL)
        n = CTL;
    /* the envelope: 200 ms .. 2.5 s (DECAY, squared), an accent's the shortest; per block e -= e x CTL / (tau FS) */
    ms = acc ? 200 : 200 + (dec * dec * 2300) / (127 * 127);
    d = 12173000 / ms;                                  /* (2^24 x 32 / 44.1 / ms) */
    env -= (int32_t)(((int64_t)env * d) >> 24);
    /* the accent follower: towards the accented note's envelope, SWEEP's 3 .. 300 ms (the shorter, the less they
     * climb); unaccented notes let it fall */
    tau = 3 + (swt * swt * 297) / (127 * 127);
    {
        int32_t tg = acc ? (int32_t)(((int64_t)env * acc) >> 15) : 0;
        sw += (int32_t)(((int64_t)(tg - sw) * (12173000 / tau > (1 << 24) ? (1 << 24) : 12173000 / tau)) >> 24);
    }
    v->s[4] = env;
    acid_sw[pi] = sw;
    /* the cutoff (notes x 16): CUT 32 .. 108 (52 Hz .. 4.2 kHz), + ENV's 0 .. 4 octaves x the envelope, + ACCENT's
     * 0 .. 2.5 octaves x the follower (x 2 with a slow SWEEP: it climbs to it), + the track's FILTER ENV / LFO */
    cut16 = (32 * 16 + (clamp(p[P_E1], 0, 127) * 76 * 16) / 127)
            + (int32_t)(((int64_t)(clamp(p[P_E3], 0, 127) * 48 * 16 / 127) * env) >> 24)
            + (int32_t)(((int64_t)(clamp(p[P_E5], 0, 127) * (30 + swt / 4) * 16 / 127) * sw) >> 24)
            + (m->cutoff * 76 * 16 / 127 >> 8);
    cut16 = clamp(cut16, 24 * 16, 124 * 16);
    f = lad_coef(cut16);
    k = (clamp(p[P_E2], 0, 127) * 16384) / 127;         /* RES: 0 .. 4.0 */
    k = k - (int32_t)(((int64_t)k * f) >> 17);          /* (a little less up high: the unit delay's) */
    comp = 4096 + k / 2;                                /* half the low end the feedback takes, back */
    dg = 4096 + drv * 48;                               /* DRIVE: x 1 .. 2.5 into a tanh */
    for (i = 0; i < 4u; i++)
        y[i] = v->s[i];
    for (i = 0; i < n; i++) {
        int32_t x = sq ? osc_pulse(ph, inc, 0x73333333u) : osc_saw(ph, inc), o;
        ph += inc;
        o = lad_tick(y, (x * 15) >> 5, f, k);           /* (into it at 0.47: the tanh just colours it) */
        o = (o * comp) >> 12;
        if (drv)
            o = (softclip((o * dg) >> 11) * (4096 - drv * 14)) >> 12;   /* (x 2 into it: louder, then back) */
        o = soft_knee(o, 20000);
        out[i] += voice_amp(o, m, i) + mulq15(voice_amp(o, m, i), 13000);   /* (x 1.4: the resonance's peaks fit) */
    }
    for (i = 0; i < 4u; i++)
        v->s[i] = y[i];
    v->ph[0] = ph;
}

/* {WAVE CUT RES ENV DECAY ACCENT DRIVE SWEEP}, the ADSR (no attack, a long fall, a short release), FENV, MONO */
static const preset_t ACID_PRESETS[] = {
    {"303", {0, 36, 92, 72, 50, 80, 0, 60}, {0, 96, 100, 10}, 0, 1, FX(0, 0, 30, 10), PAT(1)},
    {"ACID SQUARE", {1, 42, 88, 66, 44, 80, 0, 50}, {0, 96, 100, 10}, 0, 1, FX(0, 0, 30, 10), PAT(1)},
    {"SQUELCH", {0, 28, 116, 92, 38, 100, 20, 90}, {0, 96, 100, 10}, 0, 1, FX(10, 0, 30, 10), PAT(1)},
    {"ACID DRIVE", {0, 34, 100, 80, 56, 90, 96, 64}, {0, 96, 100, 12}, 0, 1, FX(20, 0, 30, 10), PAT(1)},
    {"RUBBER 303", {1, 26, 70, 50, 72, 60, 10, 30}, {0, 90, 90, 12}, 0, 1, FX(0, 0, 20, 10), PAT(2)},
    {"DEEP ACID", {0, 20, 84, 42, 92, 70, 30, 76}, {0, 100, 100, 14}, 0, 1, FX(0, 0, 40, 20), PAT(1)},
    {"BUBBLE", {1, 50, 110, 40, 26, 50, 0, 40}, {0, 80, 60, 10}, 0, 1, FX(0, 0, 40, 20), PAT(13)},
    {"TB BASS", {0, 30, 34, 34, 50, 40, 0, 20}, {0, 90, 90, 12}, 0, 1, FX(0, 0, 0, 10), PAT(2)},
    {"ACID STAB", {0, 56, 64, 60, 22, 60, 50, 20}, {0, 70, 0, 20}, 0, 0, FX(10, 0, 40, 30), PAT(6)},
    {"SCREAM", {0, 60, 120, 100, 60, 120, 110, 100}, {0, 100, 110, 16}, 0, 1, FX(30, 0, 40, 20), PAT(4)},
};
static const engine_t ENG_ACID = {
    .name = "ACID",
    .page_title = {"ACID", "ACCENT"},
    .edit = {
        {"WAVE", F_ENUM, 0, 1, 0, N_ACID_WAVE, 0},
        {"CUT", F_CUTOFF, 0, 127, 36, 0, 0},
        {"RES", F_PCT, 0, 127, 92, 0, 0},
        {"ENV", F_PCT, 0, 127, 72, 0, 0},
        {"DECAY", F_PCT, 0, 127, 50, 0, 0},
        {"ACCENT", F_PCT, 0, 127, 80, 0, 0},
        {"DRIVE", F_PCT, 0, 127, 0, 0, 0},
        {"SWEEP", F_PCT, 0, 127, 60, 0, 0},
    },
    .presets = ACID_PRESETS,
    .npresets = NELEM(ACID_PRESETS),
    .note_on = acid_note_on,
    .render = acid_render,
    .knob = {P_E1, P_E2, P_E3, P_E4},                     /* HOME: CUT RES ENV DECAY */
    .poly = ACID_POLY,
    .keep = 0x0F,                                         /* (a retrigger keeps the ladder: no click) */
};
