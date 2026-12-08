/* SPDX-License-Identifier: GPL-3.0-only
 * ChipWave Tracker 0.4 (Dec 7 2026; Ed's "M-VAVE FM-1 Custom DSP & Synthesis Master Guide": "the first one would be built
 * upon our current glorp engine and the rest would be wholly new"; he chose all three at once, the three electric pianos
 * as one engine with a MODEL knob, the tape's wobble inside the tape engine, the cheap effects built in):
 *
 *   GLORP (28, back from retirement as a liquid bass; in the Spelunkr groovebox 35, the frog GLORP 28 retired into it with
 *     its sounds re-voiced here, and four voices for its keys and pads, Dec 8): FM (1:1 or 2:1) with a pluck on its index and a pitch snap ->
 *     a 24 dB low-pass (two trapezoidal SVFs) whose envelope swells in (velocity -> its attack) -> the fundamental mixed
 *     back (bass compensation, with the resonance) -> two dark formants (OO / OH, 300..870 Hz, nudged by a sample-and-hold
 *     taken at each note) -> a sub-octave flip-flop ducked for its first 30..50 ms -> an asymmetric tanh, a DC blocker ->
 *     an envelope-modulated slapback (1/32 of the tempo, 1..3 ms of warble) in the part's comb line (vlt_buf).
 *   E.PIANO (33): RHODES (1:1 carrier, a 1:14 tine on a 35 ms pluck, velocity -> a 1:2 bark and a DC-biased tanh),
 *     CP-80 (two carriers DETUNE apart, 2:1 and 3:1 on a 250 ms envelope, a felt hammer: band-passed noise, 15 ms),
 *     WURLI (1:2 reed, a 1:9 click, a 1 kHz body resonance, drive with the velocity); TONE a low-pass; TREM / RATE an
 *     auto-pan (each voice's pan moved once a block, all of a part's voices on one LFO).
 *   MELLO (34, TAPE KEYS in the code): FLUTE (triangle + gentle 1:2 FM, a 2.5 kHz breath), STRINGS (three saws DETUNE apart), CHOIR (three
 *     pulses, their widths drifting), PIANO (a dulled RHODES) -> the tape: WOW (0.7 Hz, to 15 cents) and FLUTTER (6 Hz
 *     smoothed random, to 5 cents) on the pitch, 150 Hz high-pass (12 dB), a low-pass at 5 kHz (AGE: down to 3.5 kHz)
 *     with a 2 kHz bump, tanh saturation (AGE), hiss while a voice sounds, and the key-off thump (15 ms of low noise).
 *
 * Fixed point throughout (no float, no 64-bit division). Per voice: voice_t's ph[3] and s[8], and a 52-byte record in the
 * part's engine memory (engines.c eng_mem) at GENESIS's stride, so an A and a B side on two of these engines or GENESIS
 * never share bytes (A's voices 0..3, B's 4..7). Per part: a few words in .bss (the LFOs, the slapback's place). */

#define CW_PARTS (NPART + 1u)                            /* (the last: a track outside trk[], JAM's: no record of its own) */
typedef char cw_stride_ok[sizeof(gen_note_t) == 52u ? 1 : -1];
static uint32_t cw_seed = 0x9E3779B9u;
static uint32_t cw_part(const track_t *t) { return t >= &trk[0] && t < &trk[NPART] ? (uint32_t)(t - trk) : NPART; }
static void *cw_vx(track_t *t, voice_t *v)               /* voice v's 52-byte record */
{
    static gen_note_t scratch;
    uint32_t i;
    if (t < &trk[0] || t >= &trk[NPART])
        return &scratch;
    i = (uint32_t)(v - t->v);
    return i < NVOICE ? (void *)((gen_note_t *)ENG_MEM(t - trk) + i) : (void *)&scratch;
}
static int32_t cw_k(uint32_t ms10)                       /* a one-pole's step a block (Q16) for a time constant of ms10 / 10 ms */
{
    uint32_t k = 475540u / (ms10 ? ms10 : 1u);
    return k > 65536u ? 65536 : (int32_t)k;
}
static int32_t cw_fall(int32_t e, int32_t k) { return e - (int32_t)(((int64_t)e * k) >> 16); }
static int32_t cw_rise(int32_t e, int32_t k, int32_t top) { return e + (int32_t)(((int64_t)(top - e) * k) >> 16); }
/* the phase increment inc moved by off (1/16 semitone, -192..192): pitch_inc's ratio at a high note (0.03 % steps) */
static uint32_t cw_bend(uint32_t inc, int32_t off)
{
    uint32_t r;
    if (!off)
        return inc;
    off = clamp(off, -384, 384);
    r = pitch_inc((uint32_t)(1600 + off)) / (pitch_inc(1600u) >> 16);   /* Q16 */
    return (uint32_t)(((uint64_t)inc * r) >> 16);
}
/* inc moved by c cents (a few: 1 cent = 37.9 / 65536) */
static uint32_t cw_cents(uint32_t inc, int32_t c) { return (uint32_t)(((uint64_t)inc * (uint32_t)(65536 + c * 38)) >> 16); }
/* ChipWave 0.5.1 (Ed, Dec 7: "I'm hearing feedback on the higher notes"): not a loop (nothing here feeds back) but
 * aliasing: a modulator at R x the note passes Nyquist on high notes and folds down as an off-pitch whistle (RHODES's
 * 1 : 14 tine -16 dB at C7). Each partial's share by its own frequency fm Hz, Q15: whole to 6 kHz, gone at 16 kHz */
static int32_t cw_ag(int32_t fm)
{
    return fm <= 6000 ? 32767 : fm >= 16000 ? 0 : (int32_t)((16000 - fm) * 32767 / 10000);
}
static int32_t cw_hz(uint32_t inc) { return (int32_t)(((uint64_t)inc * FS) >> 32); }
static int32_t cw_vel(const voice_t *v) { return v->mvel ? v->mvel : v->vel; }
/* a Chamberlin band-pass's coefficients at f Hz: 2 sin(pi f / FS) and 1 / Q (Q12) */
static int32_t cw_fc(int32_t hz) { return sine_i((uint32_t)clamp(hz, 20, 7000) * 48696u) >> 2; }
static inline int32_t cw_bp(int32_t x, int32_t fc, int32_t d, int32_t *lo, int32_t *bd)
{
    int32_t h = x - *lo - ((d * *bd) >> 12);
    *bd = clamp(*bd + ((fc * h) >> 12), -250000, 250000);
    *lo = clamp(*lo + ((fc * *bd) >> 12), -250000, 250000);
    return *bd;
}

/* ================================================================== GLORP (28): the liquid bass ===== */
typedef struct { int32_t a1, a2, b1, b2, f1l, f1b, f2l, f2b, dc, sh, sub; } gl_x_t;
typedef char gl_fits[sizeof(gl_x_t) <= 52u ? 1 : -1];
static uint16_t gl_w[CW_PARTS];                          /* the slapback's write place (in pairs of samples) */
static int32_t gl_acc[CW_PARTS];                         /* the pair's first sample */
static uint8_t gl_par[CW_PARTS];                         /* which of the pair this sample is */
static uint8_t gl_line[CW_PARTS];                        /* 1: the part's line is ours (zeroed once) */
static uint8_t gl_own[CW_PARTS];                         /* (Spelunkr, poly: the voice that feeds the slapback, the newest) */
#define GL_LINE_N (VLT_POLY * VLT_N)                     /* 1536 pairs: 70 ms */

static void gl_note_on(track_t *t, voice_t *v)
{
    gl_x_t *x = (gl_x_t *)cw_vx(t, v);
    if (!v->env && !v->env_out) {                       /* a fresh voice: the filters from rest */
        uint32_t s = cw_seed;
        memset(x, 0, sizeof *x);
        cw_seed = s;
        v->ph[0] = 0;
        v->s[3] = 0;
    }
    v->s[0] = 0;                                        /* the filter's swell, its stage */
    v->s[1] = 0;
    v->s[2] = 32767;                                    /* the snap and the FM's pluck */
    v->s[4] = 0;                                        /* samples since the note (the sub's duck) */
    x->sh = (int32_t)(noise32((int32_t *)&cw_seed) >> 17) - 16384;   /* the note's sample-and-hold */
    if (t >= &trk[0] && t < &trk[NPART])
        gl_own[cw_part(t)] = (uint8_t)(v - t->v);
}
static void gl_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    gl_x_t *x = (gl_x_t *)cw_vx(t, v);
    uint32_t pt = cw_part(t), i, ph = v->ph[0], bits = (uint32_t)v->s[3], inc, mp;
    int32_t cut0 = clamp(p[P_E0], 0, 127), reso = clamp(p[P_E1], 0, 127), bw = clamp(p[P_E2], 0, 127);
    int32_t vow = clamp(p[P_E3], 0, 127), snap = clamp(p[P_E4], 0, 127), fm = clamp(p[P_E5], -63, 63);
    int32_t sub = clamp(p[P_E6], 0, 127), slap = clamp(p[P_E7], 0, 127), vel = cw_vel(v);
    int32_t fe = v->s[0], pe = v->s[2], age = v->s[4], cut, idx, comp, duck, f1, f2, fc1, fc2, dd, vg, bias;
    int16_t *line = 0;
    uint32_t dlen = 0;
    tsvf_t c1, c2;
    if (n > CTL)
        n = CTL;
    /* the envelopes, a block at a time: the swell (attack 1..31 ms by the velocity: a hard note snaps, a soft one swells;
     * decay 150..350 ms with BWOOP), the snap / pluck (45 ms) */
    if (!v->s[1]) {
        fe = cw_rise(fe, cw_k(10u + (uint32_t)(127 - clamp(vel, 0, 127)) * 300u / 127u), 34000);
        if (fe >= 32767) { fe = 32767; v->s[1] = 1; }
    } else
        fe = cw_fall(fe, cw_k(1500u + (uint32_t)bw * 2000u / 127u));
    pe = cw_fall(pe, cw_k(450u));
    v->s[0] = fe;
    v->s[2] = pe;
    v->s[4] = age = age < (1 << 20) ? age + (int32_t)n : age;
    inc = cw_bend(m->inc, (((snap * 192) / 127) * pe) >> 15);   /* SNAP: up to +12 semitones, falling into the note */
    /* the cutoff (index Q8: 30 Hz .. 16 kHz over 0..127): CUTOFF, half the key, the swell x BWOOP, the note's S&H x VOWEL,
     * the track's ENV / LFO -> FILTER */
    cut = (cut0 << 8) + ((m->pitch16 - 576) * 19) / 2 + ((((fe >> 7) * bw) * 56) >> 7) + (((x->sh >> 6) * vow * 6) >> 7) +
          m->cutoff;
    tsvf_coef(&c1, cut, reso / 4);
    tsvf_coef(&c2, cut, (reso * 115) >> 7);
    comp = reso * reso;                                 /* the fundamental back in: up to 0.49 at full RESO */
    idx = ((fm < 0 ? -fm : fm) * 3329) >> 0;            /* FM: up to 0.4 cycles (2.5 rad) .. */
    idx = (int32_t)(((int64_t)idx * (32768 + 2 * pe)) >> 15);   /* .. tripled at the pluck */
    duck = age < 1323 ? 0 : age < 2205 ? (age - 1323) * 37 : 32767;   /* the sub: in after 30..50 ms */
    f1 = 300 + (vow * 150) / 127 + ((x->sh * 60) >> 15);   /* the dark formants: OO towards OH, the note's S&H */
    f2 = 870 - (vow * 70) / 127 + ((x->sh * 100) >> 15);
    fc1 = cw_fc(f1);
    fc2 = cw_fc(f2);
    dd = 410;                                           /* Q 10 */
    vg = vow * 2;                                       /* their mix: up to 2x the peak (x 1 / Q: the band's gain) */
    bias = softclip(4500);
    if (pt >= 1u && pt <= 3u && slap && (uint32_t)(v - t->v) == gl_own[pt]) {   /* the slapback: the part's comb line (synth
                                                         * parts only; the newest voice's) */
        line = &vlt_buf[pt][0][0];
        if (!gl_line[pt]) {
            memset(line, 0, sizeof(int16_t) * GL_LINE_N);
            gl_line[pt] = 1;
            gl_w[pt] = 0;
        }
        dlen = (uint32_t)clamp((int32_t)(((uint32_t)FS * 60u / (uint32_t)clamp(song.g[G_BPM], 40, 300)) >> 4), 200, 1450) +
               (uint32_t)((fe * 66) >> 15);           /* 1/32 of the tempo (to 66 ms), 1..3 ms more on the swell (in pairs) */
    }
    for (i = 0; i < n; i++) {
        int32_t off = 0, car, y, sq;
        uint32_t nph;
        if (fm) {
            mp = fm > 0 ? ph << 1 : ph;                 /* 2:1 (square-like) right, 1:1 (saw-like) left */
            off = (int32_t)((uint32_t)(sine_i(mp) * (idx >> 4)) << 2);   /* (32-bit: the product wraps as a phase) */
        }
        car = sine_i(ph + (uint32_t)off) >> 1;          /* Q14 */
        nph = ph + inc;
        if (nph < ph)
            bits ^= 1u;                                 /* the flip-flop: an octave down */
        ph = nph;
        y = tsvf_lp(&c1, car, &x->a1, &x->a2);
        y = tsvf_lp(&c2, y, &x->b1, &x->b2);
        y += ((sine_i(ph) >> 1) * comp) >> 15;
        y += (((cw_bp(y, fc1, dd, &x->f1l, &x->f1b) * dd) >> 12) + ((((cw_bp(y, fc2, dd, &x->f2l, &x->f2b) * dd) >> 12) * 5) >> 3)) * vg >> 7;
        sq = (bits & 1u) ? 9000 : -9000;
        x->sub += (sq - x->sub) >> 6;                   /* (~110 Hz: the square's corners off) */
        y += (((x->sub * sub) >> 7) * duck) >> 15;
        y = softclip(clamp(((y + 3000) * 3) >> 1, -(1 << 24), 1 << 24)) - bias;   /* asymmetric: even harmonics */
        x->dc += y - (x->dc >> 8);
        y -= x->dc >> 8;
        if (line) {                                     /* the slapback */
            uint32_t w = gl_w[pt], r, r1, par = gl_par[pt] ^= 1u;
            int32_t e;
            r = w >= dlen ? w - dlen : w + GL_LINE_N - dlen;
            r1 = r + 1u < GL_LINE_N ? r + 1u : 0u;
            e = par ? (line[r] + line[r1]) >> 1 : line[r];
            y += (e * slap * 5) >> 10;                  /* (wet to 0.6) */
            if (!par)
                gl_acc[pt] = y;
            else {
                line[w] = (int16_t)clamp((gl_acc[pt] + y) / 2 + ((e * slap * 3) >> 10), -32767, 32767);   /* (feedback to 0.37) */
                gl_w[pt] = (uint16_t)(w + 1u < GL_LINE_N ? w + 1u : 0u);
            }
        }
        out[i] += voice_amp((y * 5) >> 2, m, i);
    }
    v->ph[0] = ph;
    v->s[3] = (int32_t)bits;
}
/* {CUTOFF RESO BWOOP VOWEL SNAP FM SUB SLAP}, the ADSR, FENV, MONO, the sends, a pattern */
static const preset_t GL_PRESETS[] = {
    {"GLORP BASS", {40, 96, 80, 70, 70, -20, 60, 40}, {0, 80, 110, 24}, 0, 1, FX(0, 0, 0, 10), PAT(2)},
    {"LIQUID SUB", {30, 100, 60, 50, 50, 0, 100, 20}, {0, 90, 115, 20}, 0, 1, FX(0, 0, 0, 0), PAT(1)},
    {"BWOOP", {24, 110, 127, 90, 90, -30, 50, 60}, {0, 80, 100, 24}, 0, 1, FX(0, 0, 10, 10), PAT(2)},
    {"RUBBER", {50, 90, 90, 40, 110, 30, 70, 30}, {0, 70, 100, 18}, 0, 1, FX(0, 0, 0, 10), PAT(3)},
    {"FROG", {44, 100, 100, 127, 80, -40, 40, 50}, {0, 80, 100, 24}, 0, 1, FX(0, 0, 10, 20), PAT(2)},
    {"ZAP BASS", {70, 80, 20, 20, 127, 40, 60, 0}, {0, 70, 90, 16}, 0, 1, FX(10, 0, 0, 0), PAT(1)},
    {"WET TUBE", {34, 105, 70, 80, 60, 10, 80, 110}, {0, 90, 110, 30}, 0, 1, FX(0, 0, 0, 20), PAT(2)},
    {"GLOOP LEAD", {80, 90, 70, 100, 40, 20, 0, 70}, {0, 90, 110, 40}, 0, 1, FX(0, 20, 30, 30), PAT(4)},
    /* ChipWave 0.5: Ed's cookbook, patches 01..03 (FM index / 2.5 rad x 63, the cutoff's Hz as its index, the env's
     * amount and decay as BWOOP, its pitch drop as SNAP) */
    {"BUBBLE FUNK", {44, 99, 70, 44, 74, -11, 83, 30}, {0, 80, 110, 24}, 0, 1, FX(0, 0, 0, 10), PAT(2)},
    {"TATSURO SLAP", {63, 48, 40, 0, 127, 34, 57, 0}, {0, 72, 96, 20}, 0, 1, FX(0, 0, 0, 8), PAT(3)},
    {"SUBMARINE DUB", {35, 107, 110, 30, 20, -5, 108, 50}, {0, 90, 115, 30}, 0, 1, FX(0, 0, 20, 20), PAT(1)},
    /* Spelunkr (Dec 8, Ed: "merge the original frog presets into the newer version of its engine"): the frog GLORP's
     * sounds by name (its GLOOP LEAD is the one above); its WAH the swell (BWOOP), its velocity-opened mouth the swell's
     * velocity attack, DIP the SNAP (x 0.6); CUTOFF RESO BWOOP VOWEL FM fitted to the frog's spectrum over a riff
     * (/tmp/glorp/fit.py: half-octave bands, their movement, the level). Keys and pads poly */
    {"GLORP", {77, 127, 87, 127, 38, -63, 30, 0}, {0, 80, 100, 24}, 0, 1, FX(0, 0, 20, 20), PAT(2)},
    {"FROG BASS", {92, 127, 45, 127, 54, -63, 70, 20}, {0, 70, 90, 18}, 0, 1, FX(10, 0, 0, 10), PAT(2)},
    {"TOAD", {71, 127, 100, 127, 66, -63, 90, 10}, {0, 60, 70, 14}, 0, 1, FX(20, 0, 10, 10), PAT(1)},
    {"BUBBLE KEYS", {57, 127, 99, 127, 18, 50, 0, 0}, {0, 70, 60, 40}, 0, 0, FX(0, 30, 40, 50), PAT(6)},
    {"WAH CHORDS", {45, 127, 87, 5, 6, -63, 0, 0}, {0, 90, 100, 50}, 0, 0, FX(0, 40, 30, 60), PAT(6)},
    {"OOZE", {72, 127, 20, 69, 0, 36, 20, 0}, {60, 100, 110, 80}, 0, 0, FX(0, 60, 40, 90), PAT(5)},
    {"SWAMP TALK", {83, 127, 69, 127, 42, -63, 0, 30}, {0, 80, 100, 30}, 0, 1, FX(10, 10, 30, 30), PAT(3)},
};
static const engine_t ENG_LIQUID = {
    .name = "GLORP",                                     /* (Spelunkr: ChipWave's GLORP, 35; the frog GLORP, 28, retired into it) */
    .page_title = {"GLORP", "GUTS"},
    .edit = {
        {"CUTOFF", F_PCT, 0, 127, 40, 0, 0},
        {"RESO", F_PCT, 0, 127, 96, 0, 0},
        {"BWOOP", F_PCT, 0, 127, 80, 0, 0},
        {"VOWEL", F_PCT, 0, 127, 70, 0, 0},
        {"SNAP", F_PCT, 0, 127, 70, 0, 0},
        {"FM", F_BIPCT, -63, 63, -20, 0, 0},
        {"SUB", F_PCT, 0, 127, 60, 0, 0},
        {"SLAP", F_PCT, 0, 127, 40, 0, 0},
    },
    .presets = GL_PRESETS,
    .npresets = NELEM(GL_PRESETS),
    .note_on = gl_note_on,
    .render = gl_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},                     /* HOME: CUTOFF RESO BWOOP VOWEL */
    .poly = 4,                                            /* (Spelunkr: 4 for the frog's keys and pads; the basses MONO) */
    .keep = 0x08,                                         /* (the flip-flop's state over a retrigger) */
    .mem = NVOICE * 52u,
};

/* ========================================================================== E.PIANO (33) ===== */
static const char *const N_EP_MODEL[4] = {"RHODES", "CP-80", "WURLI", 0};
typedef struct { int32_t hl1, hl2, dc, wl, wb; int8_t pan0; uint8_t fix; } ep_x_t;
typedef char ep_fits[sizeof(ep_x_t) <= 52u ? 1 : -1];
static uint32_t ep_lfo[CW_PARTS];

static void ep_note_on(track_t *t, voice_t *v)
{
    ep_x_t *x = (ep_x_t *)cw_vx(t, v);
    if (!v->env && !v->env_out) {
        memset(x, 0, sizeof *x);
        v->ph[0] = v->ph[1] = 0;
        v->s[2] = 0;
    }
    x->pan0 = v->pan;                                   /* (the pan it started with, and whether a step fixed it) */
    x->fix = v->pfix & 1u;
    v->s[0] = 32767;                                    /* the tine / click */
    v->s[1] = 32767;                                    /* the body's modulation */
    v->s[3] = 32767;                                    /* the hammer */
    if (!v->s[4])
        v->s[4] = (int32_t)(cw_seed | 1u);
}
static void ep_block(track_t *t)                          /* the part's auto-pan LFO: 0.5 .. 8 Hz */
{
    uint32_t pt = cw_part(t);
    ep_lfo[pt] += (500u + (uint32_t)clamp(t->p[P_E4], 0, 127) * 7500u / 127u) * 3117u;
}
static void ep_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    ep_x_t *x = (ep_x_t *)cw_vx(t, v);
    uint32_t model = (uint32_t)clamp(p[P_E0], 0, 2), i, ph = v->ph[0], ph2 = v->ph[1], inc = m->inc, inc2;
    int32_t tine = clamp(p[P_E1], 0, 127), bark = clamp(p[P_E2], 0, 127), trem = clamp(p[P_E3], 0, 127);
    int32_t tone = clamp(p[P_E5], 0, 127), det = clamp(p[P_E6], 0, 127), ham = clamp(p[P_E7], 0, 127);
    int32_t vq = clamp(cw_vel(v), 0, 127) * 258, te = v->s[0], be = v->s[1], he = v->s[3], lp = v->s[2];
    int32_t a, ib, it, drive, bias, mix2, fcw = 0, hz;
    if (n > CTL)
        n = CTL;
    /* the envelopes: the tine (RHODES 35 ms, CP 250 ms, WURLI's click 15 ms), the body (600 / 250 / 500 ms), the hammer 12 ms */
    te = cw_fall(te, cw_k(model == 0u ? 350u : model == 1u ? 2500u : 150u));
    be = cw_fall(be, cw_k(model == 0u ? 6000u : model == 1u ? 2500u : 5000u));
    he = cw_fall(he, cw_k(120u));
    v->s[0] = te; v->s[1] = be; v->s[3] = he;
    /* the auto-pan: the voice's pan swung by the part's LFO (vpan_render reads it at the next block) */
    if (cw_part(t) < NPART) {
        int32_t base = x->fix ? x->pan0 : t->p[P_PAN];
        if (trem) {
            v->pan = (int8_t)clamp(base + ((((sine_i(ep_lfo[cw_part(t)]) >> 5) * trem) >> 10) * 56 >> 7), -64, 63);
            v->pfix |= 1u;
        } else {
            v->pan = (int8_t)base;
            v->pfix = (uint8_t)((v->pfix & ~1u) | x->fix);
        }
    }
    inc2 = cw_cents(inc, (det * 10) / 127 + (model == 1u ? 3 : 0));  /* DETUNE: up to 10 cents (CP: 3 more anyway) */
    mix2 = model == 1u ? 16384 : det ? 9000 : 0;        /* (CP: two strings a key; the others a little when detuned) */
    /* the indices (Q15 = 0.4 cycles: 2.5 rad; x 52429 >> 15 into the phase) */
    if (model == 0u) {                                  /* RHODES: the tine, and the bark with the velocity squared */
        it = (int32_t)(((int64_t)tine * te >> 7) * (19661 + ((vq * 13107) >> 15)) >> 15);
        ib = (int32_t)(((int64_t)bark * be >> 7) * ((vq >> 8) * (vq >> 8) * 2) >> 15);
    } else if (model == 1u) {                           /* CP-80: 2:1 and 3:1 on the strings' envelope */
        it = (int32_t)(((int64_t)tine * be >> 7) * (16384 + (vq >> 1)) >> 15);
        ib = (int32_t)(((int64_t)bark * be >> 7) * (vq >> 1) >> 15) >> 1;
    } else {                                            /* WURLI: the reed (1:2) held, the click (1:9) */
        it = (int32_t)(((int64_t)tine * te >> 7));
        ib = 9000 + (int32_t)(((int64_t)(20000 + (bark << 6)) * (be >> 1) >> 15) * (16384 + (vq >> 1)) >> 15);
        fcw = cw_fc(1000);
    }
    {                                                   /* (0.5.1: each partial out as it nears Nyquist; the drive's
                                                         * grit eased on the top notes, its overtones fold down too) */
        int32_t f0 = cw_hz(inc), gt = cw_ag(f0 * (model == 0u ? 14 : model == 1u ? 2 : 9)),
                gb = cw_ag(f0 * (model == 1u ? 3 : 2));
        it = (((clamp(it, 0, 32767) * 52429) >> 15) * (gt >> 3)) >> 12;   /* (into the phase: Q15 0.4 cycles -> x 52428) */
        ib = (((clamp(ib, 0, 32767) * 52429) >> 15) * (gb >> 3)) >> 12;
        drive = 4096 + ((((bark * (vq >> 3)) >> 6) * (cw_ag(f0 * 6) >> 3)) >> 12);   /* (Q12: x1 .. x ~3, hard notes) */
    }
    bias = model == 0u ? 2500 : model == 2u ? 1500 : 0;
    a = softclip(bias);
    hz = 1500 + tone * 82;                              /* TONE: 1.5 .. 12 kHz (a one-pole) */
    hz = clamp(hz * 5, 0, 32767);                       /* (2 pi f / FS, Q15) */
    for (i = 0; i < n; i++) {
        int32_t y, off, s2 = 0, hn;
        if (model == 0u)
            off = (int32_t)((uint32_t)(sine_i(ph * 14u) * it) + (uint32_t)(sine_i(ph << 1) * ib));
        else if (model == 1u)
            off = (int32_t)((uint32_t)(sine_i(ph << 1) * it) + (uint32_t)(sine_i(ph * 3u) * ib));
        else
            off = (int32_t)((uint32_t)(sine_i(ph << 1) * ib) + (uint32_t)(sine_i(ph * 9u) * it));
        y = sine_i(ph + (uint32_t)off) >> 1;            /* Q14 */
        if (mix2) {
            s2 = sine_i(ph2 + (uint32_t)off) >> 1;
            y = (y * (32768 - mix2 / 2) + s2 * mix2) >> 15;   /* (Q14 x Q15: 32-bit) */
            ph2 += inc2;
        }
        if (model == 2u)                                /* WURLI's body: a 1 kHz resonance added */
            y += (cw_bp(y, fcw, 1400, &x->wl, &x->wb) * 3) >> 2;
        y = softclip(clamp(((y * drive) >> 12) + bias, -(1 << 24), 1 << 24)) - a;
        if (he > 64 && ham) {                           /* the felt hammer: band-passed noise (two one-poles) */
            int32_t w = (int32_t)noise32(&v->s[4]) >> 18;
            x->hl1 += ((w - x->hl1) * 11000) >> 15;     /* (~2.5 kHz) */
            x->hl2 += ((x->hl1 - x->hl2) * 1400) >> 15;  /* (~300 Hz below) */
            hn = x->hl1 - x->hl2;
            y += (((hn * ham) >> 6) * ((he >> 5) * (vq >> 5) >> 10)) >> 10;
        }
        lp += ((y - lp) * hz) >> 15;
        x->dc += lp - (x->dc >> 8);
        out[i] += voice_amp(((lp - (x->dc >> 8)) * 21) >> 4, m, i);   /* (x 1.3: with the chips) */
        ph += inc;
    }
    v->ph[0] = ph;
    v->ph[1] = ph2;
    v->s[2] = lp;
}
/* {MODEL TINE BARK TREM RATE TONE DETUNE HAMMER} */
static const preset_t EP_PRESETS[] = {
    {"RHODES", {0, 80, 60, 40, 40, 70, 0, 20}, {0, 102, 20, 62}, 0, 0, FX(0, 10, 10, 30), PAT(6)},
    {"SUITCASE", {0, 70, 90, 100, 50, 60, 0, 10}, {0, 102, 20, 62}, 0, 0, FX(0, 0, 10, 30), PAT(6)},
    {"DYNO EP", {0, 127, 40, 30, 40, 110, 20, 10}, {0, 98, 20, 58}, 0, 0, FX(0, 40, 20, 30), PAT(6)},
    {"DREAM EP", {0, 50, 30, 70, 25, 50, 80, 0}, {10, 106, 40, 80}, 0, 0, FX(0, 40, 30, 70), PAT(5)},
    {"CP-80", {1, 70, 20, 0, 40, 100, 64, 60}, {0, 100, 20, 58}, 0, 0, FX(0, 50, 10, 30), PAT(6)},
    {"CP CHORUS", {1, 60, 20, 40, 30, 90, 110, 50}, {0, 100, 20, 60}, 0, 0, FX(0, 90, 20, 40), PAT(6)},
    {"WURLI", {2, 50, 80, 30, 60, 60, 0, 20}, {0, 96, 30, 56}, 0, 0, FX(0, 0, 10, 20), PAT(6)},
    {"WURLI GRIT", {2, 70, 127, 0, 40, 70, 0, 30}, {0, 94, 30, 54}, 0, 0, FX(10, 0, 10, 20), PAT(3)},
    /* ChipWave 0.5: the cookbook's 04..06 (its stereo chorus GLO's CHORUS send; 200A's mono vibrato not built) */
    {"SUITCASE 76", {0, 31, 43, 57, 56, 60, 0, 10}, {9, 109, 32, 68}, 0, 0, FX(0, 0, 10, 30), PAT(6)},
    {"PLASTIC LOVE", {1, 46, 60, 0, 40, 95, 38, 23}, {0, 104, 19, 72}, 0, 0, FX(0, 76, 10, 30), PAT(6)},
    {"200A BARK", {2, 20, 110, 0, 40, 70, 0, 20}, {0, 98, 40, 60}, 0, 0, FX(20, 0, 10, 20), PAT(3)},
};
static const engine_t ENG_EPIANO = {
    .name = "E.PIANO",
    .page_title = {"E.PIANO", "CABINET"},
    .edit = {
        {"MODEL", F_ENUM, 0, 2, 0, N_EP_MODEL, 0},
        {"TINE", F_PCT, 0, 127, 80, 0, 0},
        {"BARK", F_PCT, 0, 127, 60, 0, 0},
        {"TREM", F_PCT, 0, 127, 40, 0, 0},
        {"RATE", F_PCT, 0, 127, 40, 0, 0},
        {"TONE", F_PCT, 0, 127, 70, 0, 0},
        {"DETUNE", F_PCT, 0, 127, 0, 0, 0},
        {"HAMMER", F_PCT, 0, 127, 20, 0, 0},
    },
    .presets = EP_PRESETS,
    .npresets = NELEM(EP_PRESETS),
    .note_on = ep_note_on,
    .render = ep_render,
    .block = ep_block,
    .knob = {P_E1, P_E2, P_E3, P_E5},                     /* HOME: TINE BARK TREM TONE */
    .keep = 0x14,                                         /* (the tone's low-pass, the noise's seed) */
    .mem = NVOICE * 52u,
};

/* ====================================================================== TAPE KEYS (34) ===== */
static const char *const N_TK_VOICE[5] = {"FLUTE", "STRINGS", "CHOIR", "PIANO", 0};
typedef struct { int32_t bl, bb, hs, tl, pe, rel; } tk_x_t;
typedef char tk_fits[sizeof(tk_x_t) <= 52u ? 1 : -1];
static uint32_t tk_wph[CW_PARTS];                        /* the wow's phase (0.7 Hz) */
static int32_t tk_fl[CW_PARTS], tk_ft[CW_PARTS];          /* the flutter now, and where it is going (Q15) */
static uint16_t tk_fn[CW_PARTS];                          /* blocks to its next target */
static int32_t tk_dev[CW_PARTS];                          /* the speed's deviation, Q16 (65536 + dev) */
static uint32_t tk_seed[CW_PARTS];                        /* the flutter's own noise a part (the second core renders
                                                           * parts in any order: no shared state between them) */

static void tk_note_on(track_t *t, voice_t *v)
{
    tk_x_t *x = (tk_x_t *)cw_vx(t, v);
    if (!v->env && !v->env_out) {
        memset(x, 0, sizeof *x);
        v->ph[0] = 0;
        v->ph[1] = 0x55555555u;                         /* (the strings and the choir out of phase) */
        v->ph[2] = 0xAAAAAAAAu;
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[4] = v->s[5] = 0;
    }
    x->rel = 0;
    x->pe = 32767;                                      /* (PIANO's tine) */
    v->s[7] = 0;                                        /* the thump: none until the key goes up */
    if (!v->s[6])
        v->s[6] = (int32_t)(cw_seed | 1u);
}
static void tk_block(track_t *t)                          /* the part's capstan: the wow and the flutter */
{
    uint32_t pt = cw_part(t);
    int32_t wow = clamp(t->p[P_E1], 0, 127), flu = clamp(t->p[P_E2], 0, 127);
    tk_wph[pt] += 507680u;                              /* (0.7 Hz) */
    if (!tk_fn[pt]--) {                                 /* a new flutter target ~6 times a second */
        if (!tk_seed[pt])
            tk_seed[pt] = 0x2545F491u * (pt + 1u);
        tk_ft[pt] = (int32_t)(noise32((int32_t *)&tk_seed[pt]) >> 16) - 32768;
        tk_fn[pt] = 230u;
    }
    tk_fl[pt] += ((tk_ft[pt] - tk_fl[pt]) * 2200) >> 15;   /* (smoothed: ~6 Hz) */
    tk_dev[pt] = ((sine_i(tk_wph[pt]) >> 3) * wow * 570 / 127 + (tk_fl[pt] >> 3) * flu * 330 / 127) >> 12;
}
static void tk_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    tk_x_t *x = (tk_x_t *)cw_vx(t, v);
    uint32_t vc = (uint32_t)clamp(p[P_E0], 0, 3), i, ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2], inc, inc1, inc2;
    int32_t age = clamp(p[P_E3], 0, 127), br = clamp(p[P_E4], 0, 127), hiss = clamp(p[P_E5], 0, 127);
    int32_t thump = clamp(p[P_E6], 0, 127), det = clamp(p[P_E7], 0, 127), hp1 = v->s[0], hp2 = v->s[1];
    int32_t l1 = v->s[2], l2 = v->s[3], bl = v->s[4], bb = v->s[5], th = v->s[7], pe = x->pe, drive, bump, fcb, fcbr, ptine, bq;
    uint32_t pw = 0;
    tsvf_t c;
    if (n > CTL)
        n = CTL;
    inc = (uint32_t)(((uint64_t)m->inc * (uint32_t)(65536 + tk_dev[cw_part(t)])) >> 16);
    inc1 = cw_cents(inc, 3 + (det * 12) / 127);         /* DETUNE: the ensemble's spread, 3 .. 15 cents */
    inc2 = cw_cents(inc, -(3 + (det * 12) / 127));
    if (v->stage == 3u && !x->rel) {                    /* the key went up: the thump */
        x->rel = 1;
        th = 32767;
    }
    th = cw_fall(th, cw_k(150u));
    pe = cw_fall(pe, cw_k(400u));
    x->pe = pe;
    ptine = (((pe * 70) >> 7) * (cw_ag(cw_hz(inc) * 14) >> 3)) >> 12;   /* (0.5.1: PIANO's tine out before Nyquist) */
    tsvf_coef(&c, (103 << 8) - age * 14, 30);           /* the tape's top: 5 kHz, AGE to 3.5 kHz; a little peak */
    fcb = cw_fc(2000);
    fcbr = cw_fc(vc == 0u ? 2400 : 3000);
    bq = 5850;                                          /* (0.5.2, Ed: "I still hear the high pitch ring": a resonant band on
                                                         * noise is a whistle at one pitch under every note; Q 0.7 now, broad
                                                         * air, no pitch of its own. 0.5.1's Q 3 made it worse) */
    bump = 2925;                                        /* (the 2 kHz bump: Q 1.4; 0.5.2: Q 3 rang on the breath and hiss) */
    drive = 5000 + age * 58;                            /* Q12: x1.2 .. x3 */
    if (vc == 2u)
        pw = (uint32_t)(sine_i(tk_wph[cw_part(t)] * 3u) * 32768);   /* (the choir's widths drift: +-25 %) */
    for (i = 0; i < n; i++) {
        int32_t y, w, nz;
        if (vc == 0u)                                   /* FLUTE: a triangle, a gentle 1:2 FM */
            y = ((osc_tri(ph0) * 3) >> 3) + (sine_i(ph0 + (uint32_t)(sine_i(ph0 << 1) * 4000)) >> 2);
        else if (vc == 1u)                              /* STRINGS: three saws */
            y = (osc_saw(ph0, inc) + osc_saw(ph1, inc1) + osc_saw(ph2, inc2)) / 6;
        else if (vc == 2u)                              /* CHOIR: three pulses, their widths drifting apart */
            y = (osc_pulse(ph0, inc, 0x80000000u + pw) + osc_pulse(ph1, inc1, 0x80000000u - pw) +
                 osc_pulse(ph2, inc2, 0x80000000u + (uint32_t)((int32_t)pw >> 1))) / 4;   /* (0.5.1: signed, as the others) */
        else                                            /* PIANO: a dulled RHODES (its tine at half) */
            y = sine_i(ph0 + (uint32_t)((sine_i(ph0 * 14u) * ptine + sine_i(ph0 << 1) * 4000) >> 2)) >> 1;   /* (0.5.1: the
                                                         * shift signed: unsigned, a negative swing jumped a quarter cycle) */
        nz = (int32_t)noise32(&v->s[6]) >> 17;          /* (Q14 white) */
        if (br && vc < 3u)                              /* the breath (FLUTE), the bow and the air (the others) */
            y += (((cw_bp(nz, fcbr, bq, &bl, &bb) * bq) >> 12) * br) >> (vc == 0u ? 9 : 10);   /* (0.5.1, Ed: "take some of the
                                                         * hiss out": the flute -12 dB and its band narrower (breath, not hiss), the others -6) */
        ph0 += inc;
        ph1 += inc1;
        ph2 += inc2;
        /* the tape: 150 Hz high-pass (two one-poles, 12 dB), the top, the bump, the saturation */
        hp1 += (((y << 8) - hp1) * 44) >> 11;          /* (150 Hz: 2 pi f / FS = 44 / 2048; states Q8) */
        y -= hp1 >> 8;
        hp2 += (((y << 8) - hp2) * 44) >> 11;
        y -= hp2 >> 8;
        y = tsvf_lp(&c, y, &l1, &l2);
        y += ((cw_bp(y, fcb, bump, &x->bl, &x->bb) * bump) >> 12) >> 1;
        y = softclip(clamp((y * drive) >> 12, -(1 << 24), 1 << 24)) << 1;   /* (x 2: with the chips) */
        if (hiss) {                                     /* the hiss, while the voice sounds (its envelope) */
            x->hs += (nz - x->hs) >> 2;                 /* (darker than white) */
            y += (x->hs * hiss) >> 13;                  /* (0.5.1, Ed: less hiss: -12 dB) */
        }
        w = voice_amp(y, m, i);
        if (th > 64 && thump) {                         /* the thump: low noise (~130 Hz), past the envelope (the key's
                                                         * spring-back) */
            x->tl += ((nz - x->tl) * 600) >> 15;
            w += (((x->tl * thump) >> 5) * (th >> 7)) >> 8;
        }
        out[i] += w;
    }
    v->ph[0] = ph0; v->ph[1] = ph1; v->ph[2] = ph2;
    v->s[0] = hp1; v->s[1] = hp2; v->s[2] = l1; v->s[3] = l2; v->s[4] = bl; v->s[5] = bb; v->s[7] = th;
}
/* {VOICE WOW FLUTTER AGE BREATH HISS THUMP DETUNE} */
static const preset_t TK_PRESETS[] = {
    {"TAPE FLUTE", {0, 60, 50, 60, 50, 30, 50, 0}, {58, 80, 110, 62}, 0, 0, FX(0, 0, 20, 40), PAT(5)},
    {"STRAWBERRY", {0, 90, 60, 80, 70, 40, 70, 0}, {58, 80, 110, 62}, 0, 0, FX(0, 20, 20, 50), PAT(5)},
    {"GHOST FLUTE", {0, 127, 100, 120, 100, 80, 40, 0}, {66, 90, 110, 70}, 0, 0, FX(0, 20, 40, 80), PAT(5)},
    {"TAPE STRINGS", {1, 60, 40, 60, 20, 30, 50, 60}, {56, 90, 110, 70}, 0, 0, FX(0, 30, 10, 50), PAT(5)},
    {"OLD STRINGS", {1, 110, 80, 100, 30, 60, 60, 80}, {60, 90, 110, 72}, 0, 0, FX(0, 30, 20, 60), PAT(5)},
    {"TAPE CHOIR", {2, 60, 40, 60, 30, 30, 40, 50}, {62, 90, 110, 72}, 0, 0, FX(0, 40, 10, 70), PAT(5)},
    {"TAPE PIANO", {3, 50, 40, 70, 0, 30, 60, 0}, {0, 100, 20, 60}, 0, 0, FX(0, 0, 10, 40), PAT(6)},
    {"LOFI KEYS", {3, 100, 80, 110, 0, 60, 80, 0}, {0, 98, 20, 58}, 0, 0, FX(0, 20, 20, 40), PAT(6)},
    /* ChipWave 0.5: the cookbook's 07, 08 (wow 6 / 15 cents, flutter 3 / 5, the strings -11 / +12 cents) */
    {"STRAWBERRY 67", {0, 51, 76, 60, 40, 20, 60, 0}, {55, 80, 127, 62}, 0, 0, FX(0, 0, 20, 40), PAT(5)},
    {"TOKYO STRINGS", {1, 40, 30, 70, 10, 20, 30, 90}, {65, 90, 120, 77}, 0, 0, FX(0, 30, 10, 60), PAT(5)},
};
static const engine_t ENG_TAPEKEYS = {
    .name = "MELLO",                                     /* (TAPE KEYS in the code: "MELLO" fits every card) */
    .page_title = {"MELLO", "TRANSPORT"},
    .edit = {
        {"VOICE", F_ENUM, 0, 3, 0, N_TK_VOICE, 0},
        {"WOW", F_PCT, 0, 127, 60, 0, 0},
        {"FLUTTER", F_PCT, 0, 127, 50, 0, 0},
        {"AGE", F_PCT, 0, 127, 60, 0, 0},
        {"BREATH", F_PCT, 0, 127, 50, 0, 0},
        {"HISS", F_PCT, 0, 127, 30, 0, 0},
        {"THUMP", F_PCT, 0, 127, 50, 0, 0},
        {"DETUNE", F_PCT, 0, 127, 0, 0, 0},
    },
    .presets = TK_PRESETS,
    .npresets = NELEM(TK_PRESETS),
    .note_on = tk_note_on,
    .render = tk_render,
    .block = tk_block,
    .knob = {P_E0, P_E1, P_E3, P_E5},                     /* HOME: VOICE WOW AGE HISS */
    .keep = 0x4F,                                         /* (the tape's filters and the noise's seed over a retrigger) */
    .mem = NVOICE * 52u,
};
