/* SPDX-License-Identifier: GPL-3.0-only
 * Spelunkr (Nov 29 2026): DCO (31), after the Juno-60 / 106's voice: one oscillator a voice with a saw, a pulse (its
 * width swept by PWM's slow LFO, the part's own; the track's SHAPE moves the width too) and a square an octave down
 * (SUB), mixed into a four-pole ladder (CUT, RES; half the keyboard's tracking), a one-pole high-pass after it (HPF:
 * the thin, airy strings), the track's ADSR on both the filter (FILTER ENV) and the level, as the Juno's one envelope.
 * CHORUS I / II / I+II: the Juno's BBD chorus done per voice: the oscillator heard again at a delay swept by a
 * triangle (3.5 ms +- 1.85 at 0.5 Hz / 0.8 Hz; I+II +- 0.3 ms at 8 Hz), added to the dry one; a filter is linear, so
 * the delayed copy of the oscillator is the delayed copy of the voice. The LFOs run per part (dco_block), the voices
 * on SPREAD's right side hear the chorus's sweep turned over (the Juno's stereo).
 *
 * State: s[0..3] the ladder, s[4] the high-pass's low (Q15), ph[0] the oscillator, ph[1] the sub's (half the rate) */
#define DCO_POLY 6u
static const char *const N_DCO_CHO[] = {"OFF", "I", "II", "I+II", 0};
static uint32_t dco_lfo[NPART][2];      /* per part: the chorus's triangle, PWM's (phases) */
static uint32_t dco_lfo0[NPART][2];     /* .. at the block's start */

static void dco_block(track_t *t)
{
    static const uint32_t RATE[4] = {0, 49970, 79950, 779900};   /* chorus I 0.513 Hz, II 0.83, I+II 8.1 (x 2^32 / FS: a sample's) */
    uint32_t p = (uint32_t)(t - trk) % NPART, c = (uint32_t)clamp(t->p[P_E7], 0, 3);
    dco_lfo0[p][0] = dco_lfo[p][0];
    dco_lfo0[p][1] = dco_lfo[p][1];
    dco_lfo[p][0] += RATE[c] * CTL;
    dco_lfo[p][1] += 68000u * CTL;                      /* PWM: 0.7 Hz */
}

static void dco_note_on(track_t *t, voice_t *v)
{
    (void)t;
    if (!v->env && !v->env_out) {                       /* from rest */
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[4] = 0;
        v->ph[1] = v->ph[0] >> 1;
    }
}

/* the saw, the pulse, the sub at phases ph (and ps the sub's), Q15 each x its level (Q15) */
static inline int32_t dco_osc(uint32_t ph, uint32_t ps, uint32_t inc, uint32_t pw, int32_t ls, int32_t lp, int32_t lb)
{
    int32_t s = 0;
    if (ls)
        s += mulq15(osc_saw(ph, inc), ls);
    if (lp)
        s += mulq15(osc_pulse(ph, inc, pw), lp);
    if (lb)
        s += mulq15(osc_pulse(ps, inc >> 1, 0x80000000u), lb);
    return s;
}

static void dco_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    static const int32_t D0 = 154 << 8, DEP[4] = {0, 82 << 8, 82 << 8, 13 << 8};   /* the delay, samples Q8 */
    const int16_t *p = t->p;
    uint32_t pi = (uint32_t)(t - trk) % NPART, cho = (uint32_t)clamp(p[P_E7], 0, 3), i;
    int32_t ls = clamp(p[P_E0], 0, 127) * 150, lp = clamp(p[P_E1], 0, 127) * 150, lb = clamp(p[P_E3], 0, 127) * 120;
    int32_t pwm = clamp(p[P_E2], 0, 127), hpf = clamp(p[P_E4], 0, 127), y[4], hl = v->s[4], fh = 0;
    int32_t cut16, f, k, comp, tw0, tw1, pw0, pw1, d0 = 0, d1 = 0, norm;
    uint32_t ph = v->ph[0], ps = v->ph[1], inc = m->inc, inv = v->side ? 0x80000000u : 0u;
    if (n > CTL)
        n = CTL;
    /* the cutoff (notes x 16): CUT 24 .. 120 (33 Hz .. 8.4 kHz), half the key's distance from C4, the track's FILTER
     * ENV / LFO (m->cutoff, in CUT's steps) */
    cut16 = 24 * 16 + (clamp(p[P_E5], 0, 127) * 96 * 16) / 127 + ((v->pitch16 - 60 * 16) >> 1) + (m->cutoff * 96 * 16 / 127 >> 8);
    f = lad_coef(clamp(cut16, 20 * 16, 124 * 16));
    k = (clamp(p[P_E6], 0, 127) * 16800) / 127;         /* RES: 0 .. 4.1 */
    k = k - (int32_t)(((int64_t)k * f) >> 17);
    comp = 4096 + k / 3;
    if (hpf)                                            /* HPF: 40 Hz .. 1.2 kHz */
        fh = lad_coef(28 * 16 + (hpf * 59 * 16) / 127);
    /* PWM: the width 50 % (+ the track's SHAPE) swept by the part's LFO, up to +- 44 % */
    {
        int32_t base = (m->shape - (64 << 8)) << 10;    /* SHAPE: +- 50 % at its ends (2^24 = half a cycle) */
        int32_t a = osc_tri(dco_lfo0[pi][1]), b = osc_tri(dco_lfo[pi][1]);
        pw0 = clamp(base + (int32_t)(((int64_t)a * pwm * 227) >> 7), -15700000, 15700000);   /* (at most 47 %) */
        pw1 = clamp(base + (int32_t)(((int64_t)b * pwm * 227) >> 7), -15700000, 15700000);
    }
    if (cho) {                                          /* the chorus's delays at the block's ends (Q8 samples) */
        tw0 = osc_tri(dco_lfo0[pi][0] + inv);
        tw1 = osc_tri(dco_lfo[pi][0] + inv);
        d0 = D0 + (int32_t)(((int64_t)tw0 * DEP[cho]) >> 15);
        d1 = D0 + (int32_t)(((int64_t)tw1 * DEP[cho]) >> 15);
    }
    norm = cho ? 25000 : 33000;                         /* (dry + wet: the sum a little lower) */
    for (i = 0; i < 4u; i++)
        y[i] = v->s[i];
    for (i = 0; i < n; i++) {
        uint32_t pw = 0x80000000u + (uint32_t)((pw0 + (((pw1 - pw0) * (int32_t)i) >> CTL_LOG2)) << 7);
        int32_t x = dco_osc(ph, ps, inc, pw, ls, lp, lb), o;
        if (cho) {
            int32_t d = d0 + (((d1 - d0) * (int32_t)i) >> CTL_LOG2);
            uint32_t off = (uint32_t)(((uint64_t)inc * (uint32_t)d) >> 8);
            x += dco_osc(ph - off, ps - (off >> 1), inc, pw, ls, lp, lb);
        }
        ph += inc;
        ps += inc >> 1;
        o = lad_tick(y, mulq15(x, norm), f, k);
        o = (o * comp) >> 12;
        if (fh) {
            hl += (fh * (o - hl)) >> 15;
            o -= hl;
        }
        o = soft_knee(o, 20000);
        out[i] += voice_amp(o, m, i) << 1;
    }
    for (i = 0; i < 4u; i++)
        v->s[i] = y[i];
    v->s[4] = hl;
    v->ph[0] = ph;
    v->ph[1] = ps;
}

/* {SAW PULSE PWM SUB HPF CUT RES CHORUS}, the ADSR, FILTER ENV, MONO */
static const preset_t DCO_PRESETS[] = {
    {"DCO STRINGS", {100, 0, 0, 0, 40, 72, 10, 2}, {72, 90, 112, 82}, 8, 0, FX(0, 10, 20, 60), PAT(5)},
    {"DCO BRASS", {110, 0, 0, 34, 10, 40, 16, 1}, {24, 72, 92, 40}, 40, 0, FX(0, 10, 20, 40), PAT(6)},
    {"PWM PAD", {0, 110, 90, 40, 0, 74, 10, 2}, {80, 90, 112, 96}, 6, 0, FX(0, 10, 30, 70), PAT(5)},
    {"WARM PAD", {90, 50, 60, 50, 0, 50, 12, 2}, {90, 100, 116, 100}, 10, 0, FX(0, 10, 30, 80), PAT(5)},
    {"HOOVER 6", {100, 80, 110, 64, 0, 92, 20, 3}, {10, 80, 112, 60}, 10, 1, FX(20, 20, 20, 40), PAT(4)},
    {"POLY KEYS", {90, 40, 20, 30, 10, 54, 20, 1}, {0, 72, 50, 50}, 36, 0, FX(0, 10, 30, 40), PAT(6)},
    {"CITY STAB", {110, 0, 0, 40, 20, 48, 26, 1}, {0, 56, 0, 30}, 46, 0, FX(0, 10, 30, 30), PAT(6)},
    {"SOFT KEYS", {60, 60, 30, 0, 24, 60, 6, 2}, {0, 82, 30, 60}, 26, 0, FX(0, 10, 30, 40), PAT(6)},
    {"GLASS CHORDS", {0, 100, 60, 0, 64, 90, 40, 3}, {0, 80, 60, 70}, 16, 0, FX(0, 20, 40, 60), PAT(6)},
    {"ARP PLUCK", {100, 0, 0, 40, 30, 40, 42, 1}, {0, 50, 0, 40}, 56, 0, FX(0, 10, 50, 30), PAT(3)},
    {"DCO BASS", {100, 0, 0, 90, 0, 52, 30, 0}, {0, 60, 60, 20}, 36, 1, FX(10, 0, 0, 0), PAT(2)},
    {"SUB SQUARE", {0, 100, 0, 110, 0, 48, 10, 0}, {0, 60, 100, 20}, 20, 1, FX(0, 0, 0, 10), PAT(8)},
    {"DCO LEAD", {110, 40, 30, 40, 0, 84, 30, 1}, {0, 70, 110, 30}, 20, 1, FX(0, 10, 40, 30), PAT(4)},
};
static const engine_t ENG_DCO = {
    .name = "DCO",
    .page_title = {"DCO", "FILTER"},
    .edit = {
        {"SAW", F_PCT, 0, 127, 100, 0, 0},
        {"PULSE", F_PCT, 0, 127, 0, 0, 0},
        {"PWM", F_PCT, 0, 127, 0, 0, 0},
        {"SUB", F_PCT, 0, 127, 0, 0, 0},
        {"HPF", F_PCT, 0, 127, 0, 0, 0},
        {"CUT", F_CUTOFF, 0, 127, 72, 0, 0},
        {"RES", F_PCT, 0, 127, 10, 0, 0},
        {"CHORUS", F_ENUM, 0, 3, 1, N_DCO_CHO, 0},
    },
    .presets = DCO_PRESETS,
    .npresets = NELEM(DCO_PRESETS),
    .note_on = dco_note_on,
    .render = dco_render,
    .block = dco_block,
    .knob = {P_E5, P_E6, P_E2, P_E7},                     /* HOME: CUT RES PWM CHORUS */
    .poly = DCO_POLY,
    .keep = 0x1F,                                         /* (a retrigger keeps the filters) */
};
