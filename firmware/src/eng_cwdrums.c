/* SPDX-License-Identifier: GPL-3.0-only
 * ChipWave Tracker 0.5 (Dec 7 2026; Ed's "Pure Algorithmic Drum Synthesis for M-VAVE FM-1" and "DSP & Preset Cookbook";
 * he chose new kit MODELs, so any kit lane and PERC can use them): four models for the kit (eng_cycle.c), included
 * before ck_model_render. Each renders a lane's hit by the note (clap 39, rim 37, cowbell 56, clave 75 on the PERC
 * lane; the hats' and cymbals' lengths are the kit's, DECAY and OPEN).
 *   808 / 909  KICK a phase-locked sine, two pitch envelopes (the beater's snap, SWEEP how far, then the body's settle),
 *              a 1.5 ms click (COLOR), the parallel drive (SHAPE: x1.2 .. x3.5, 909 blends more); SNARE two sines at
 *              1 : 1.83 dipping in pitch (SWEEP), their own faster decays, the wires 4 ms late through a high-pass
 *              (COLOR its corner) and a band (909 more of it), SHAPE body <-> wires; HAT six squares at 205.3 .. 800 Hz
 *              (x the pitch; SHAPE spreads them) -> a 7 kHz band-pass -> an 8.5 kHz high-pass (COLOR: the band's ring
 *              <-> the high-pass's air); PERC toms (a sine falling, SWEEP), the clap (three 10 ms taps then the tail
 *              through a 1.25 kHz band-pass: COLOR moves it, SHAPE the tail), the cowbell (two squares 1 : 1.48 through a
 *              2.6 kHz band-pass), the rim and clave (a pinged resonator)
 *   LINN       the LinnDrum without its EPROM: a 1 : 1.414 FM stick on a shell (the kick sweeps 3.2x down in ~28 ms,
 *              SWEEP how far), the snare's room noise 5 ms late and gated, the hats the 808's bank; all of it held for
 *              N samples (COLOR: N 1 .. 6, the variable clock's alias), its bits dropped (SHAPE: the grit), then the
 *              CEM3320's low-pass (two one-poles, by lane)
 *   PING       the DR-55 / Dr. Beat: a 0.8 ms pulse into a band-pass of Q 18 .. 35 (COLOR) that rings at the pitch; the
 *              snare that ring under a burst of noise (SHAPE), the hat a ticking high-passed noise, the clap the 808's
 * State: the kit's five words (ph0 ph1 f2 flt nz) and ph2, the samples since the hit (65536 at most). The amplitude a
 * (the kit's DECAY envelope) shapes the whole hit; each voice's other envelopes come from ph2 or decay a sample at a
 * time in f2 / flt. 32-bit arithmetic throughout. */


static inline int32_t cwd_clip(int32_t x, int32_t drive_q12, int32_t bias)   /* softclip(x * drive + bias) - its rest */
{
    return softclip(clamp(((x >> 2) * drive_q12 >> 10) + bias, -(1 << 24), 1 << 24)) - softclip(bias);
}
/* a trapezoidal SVF at a fixed corner (Q15: k, a1, a2, a3): band (ret) and high (*hp); ic1 ic2 its state */
static inline int32_t cwd_svf(int32_t in, const int32_t *c, int32_t *ic1, int32_t *ic2, int32_t *hp)
{
    int32_t v3 = in - *ic2, v1 = (c[1] * (*ic1 >> 1) >> 14) + (c[2] * (v3 >> 1) >> 14),
            v2 = *ic2 + (c[2] * (*ic1 >> 1) >> 14) + (c[3] * (v3 >> 1) >> 14);
    *ic1 = clamp(2 * v1 - *ic1, -3000000, 3000000);   /* (not 1 << 22 or 4e6: build.py reads 0xFFC00000 .. 0xFFCFFFFF as ROM addresses) */
    *ic2 = clamp(2 * v2 - *ic2, -3000000, 3000000);
    *hp = in - (c[0] * (v1 >> 1) >> 14) - v2;
    return v1;
}
static const int32_t CWD_BP7K[4] = {23406, 19441, 10587, 5765};   /* 7 kHz, Q 1.4 */
static const int32_t CWD_HP8K5[4] = {43691, 13640, 9443, 6537};   /* 8.5 kHz, Q 0.75 */
static const int32_t CWD_BPCOW[4] = {16384, 29029, 5439, 1019};   /* 2.6 kHz, Q 2 */
/* the 808's six squares, relative to 800 Hz (x 1024) */
static const uint16_t CWD_HATR[6] = {263, 390, 473, 669, 691, 1024};
/* a Chamberlin band-pass at f Hz (fc Q12 = 2 sin(pi f / FS)), 1 / Q in d (Q12) */
static inline int32_t cwd_cbp(int32_t x, int32_t fc, int32_t d, int32_t *lo, int32_t *bd)
{
    int32_t h = x - *lo - ((d * *bd) >> 12);
    *bd = clamp(*bd + ((fc * h) >> 12), -400000, 400000);
    *lo = clamp(*lo + ((fc * *bd) >> 12), -400000, 400000);
    return *bd;
}
static int32_t cwd_fc(int32_t hz) { return sine_i((uint32_t)clamp(hz, 20, 7000) * 48696u) >> 2; }
/* hz of the increment inc (inc x FS / 2^32) */
static int32_t cwd_hz(uint32_t inc) { return (int32_t)(((uint64_t)inc * FS) >> 32); }
/* a falling curve (1 - k / len)^2, Q15, for k samples into a stage of len */
static inline int32_t cwd_fall(uint32_t k, uint32_t len) { int32_t r; if (k >= len) return 0; r = (int32_t)(((len - k) << 15) / len); return (r * r) >> 15; }

/* the 808's six squares from the sample counter (each one's phase = counter x its increment: no state) */
static inline int32_t cwd_metal(uint32_t k, const uint32_t *inc6)
{
    int32_t s = 0;
    uint32_t j;
    for (j = 0; j < 6u; j++)
        s += ((k * inc6[j]) & 0x80000000u) ? -5461 : 5461;
    return s;
}

static void cwd_render(uint32_t model, uint32_t lane, uint32_t note, track_t *t, int32_t *y, uint32_t n, uint32_t inc, int32_t a0,
                       int32_t da, int32_t col, int32_t shp, int32_t swp, uint32_t ph2, uint32_t *pph0, uint32_t *pph1, int32_t *pf2,
                       int32_t *pflt, uint32_t *pnz)
{
    uint32_t i, ph0 = *pph0, ph1 = *pph1, nz = *pnz;
    int32_t f2 = *pf2, flt = *pflt;
    int x9 = model == CKM_TR9;
    if (lane == CK_PERC && note == 39u)                   /* every model's clap: three taps, then the tail */
        goto clap;
    if (lane == CK_PERC && note == 56u)
        goto cowbell;
    if (model == CKM_PING || (lane == CK_PERC && (note == 37u || note == 75u))) {
        /* the pinged resonator: a 0.8 ms pulse into a band-pass of Q 18 .. 35 at the pitch (a rim, a clave, the DR-55);
         * PING's snare adds a burst of noise (SHAPE), its hat ticks */
        int32_t hz = cwd_hz(inc), fc = cwd_fc(hz), d = 4096 * 10 / (180 + col * 170 / 127), nmix = lane == CK_SNARE ? shp * 200 : 0;
        int32_t xp = clamp(4000000 / (hz > 20 ? hz : 20), 1500, 160000);   /* (the pulse's height: a low ring needs more) */
        if (model == CKM_PING && lane == CK_HAT) {         /* a tick: noise through a one-pole high-pass */
            for (i = 0; i < n; i++) {
                int32_t a = (a0 + da * (int32_t)i) >> 15, w = nk_noise(&nz);
                flt += ((w - flt) * 6000) >> 15;
                y[i] = (clamp((w - flt) * 3 / 2, -32767, 32767) * a) >> 15;
            }
            goto done;
        }
        if (!ph2) {
            f2 = 0;
            flt = 0;
        }
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, x = ph2 + i < 35u ? xp : 0, b, s;
            b = cwd_cbp(x, fc, d, &f2, &flt);
            s = cwd_clip(clamp(b * 5 / 2, -(1 << 20), 1 << 20), 4915, 0);
            if (nmix) {                                   /* DR-55's snare: noise, a one-pole low (an RC) */
                int32_t w = nk_noise(&nz);
                ph1 = (uint32_t)((int32_t)ph1 + ((w - (int32_t)ph1) >> 2));
                s = ((s * (32767 - nmix)) >> 15) + (((int32_t)ph1 * nmix) >> 15);
            }
            y[i] = (clamp(s, -32767, 32767) * a) >> 15;
        }
        goto done;
    }
    if (model == CKM_LINN) {
        uint32_t hold = 1u + (uint32_t)col * 5u / 127u, q = 2u + (uint32_t)shp * 7u / 127u, minc = (inc >> 10) * 1448u;   /* (1.414) */
        int32_t lpc = lane == CK_KICK ? 12000 : lane == CK_SNARE ? 22000 : lane == CK_HAT ? 32767 : 18000;   /* the CEM's two
                                                           * one-poles: kick ~3 kHz, snare ~6, toms ~4.5, hats open */
        uint32_t meta[6], j;
        if (lane == CK_HAT)
            for (j = 0; j < 6u; j++)
                meta[j] = (inc >> 10) * CWD_HATR[j];
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, s;
            uint32_t k = ph2 + i;
            if (k % hold == 0u) {                         /* the variable clock: a new sample every N */
                int32_t st = cwd_fall(k, 265u), raw;     /* (the stick: 6 ms) */
                if (lane == CK_HAT) {
                    int32_t m6 = cwd_metal(k, meta), hp, ic1 = (int32_t)ph1, ic2 = (int32_t)nz;
                    (void)cwd_svf(m6, CWD_HP8K5, &ic1, &ic2, &hp);
                    ph1 = (uint32_t)ic1;
                    nz = (uint32_t)ic2;
                    raw = clamp(hp, -32767, 32767);
                } else {
                    uint32_t ci = inc;
                    if (lane == CK_KICK)                  /* 165 -> 52 Hz in ~28 ms (SWEEP how far) */
                        ci = inc + ((((inc >> 12) * (uint32_t)(swp * 70)) >> 15) * (uint32_t)cwd_fall(k, 1235u));
                    raw = sine_i(ph0 + (uint32_t)(sine_i(k * minc) * ((st * 180) >> 7)));   /* (the stick: to ~2.2 rad) */
                    ph0 += ci * hold;
                    raw = lane == CK_KICK ? raw : (raw * a) >> 15;   /* (the shell: twice the hit's speed) */
                    if (lane == CK_SNARE && k >= 220u && k < 9702u) {   /* the room: 5 ms late, gated at 220 ms */
                        uint32_t r = (uint32_t)f2 * 1664525u + 1013904223u;
                        raw += ((int32_t)r >> 16) * 3 / 4;
                        f2 = (int32_t)r;
                    }
                }
                flt = (clamp(raw, -32767, 32767) >> q) << q;   /* (the grit: the bits dropped) */
            }
            if (lane == CK_HAT)
                s = flt;
            else {                                        /* the CEM3320: two one-poles */
                ph1 = (uint32_t)((int32_t)ph1 + (((flt - (int32_t)ph1) * lpc) >> 15));
                nz = (uint32_t)((int32_t)nz + ((((int32_t)ph1 - (int32_t)nz) * lpc) >> 15));
                s = (int32_t)nz;
            }
            y[i] = (cwd_clip(s, 5324, 1638) * a) >> 15;
        }
        if (lane != CK_SNARE)
            f2 = 0;
        goto done;
    }
    /* 808 / 909 */
    switch (lane) {
    case CK_KICK: {
        int32_t cf = x9 ? 32582 : 32644, cs = x9 ? 32726 : 32738, snap = swp * 145, drive = 4096 + shp * 80;
        int32_t dm = x9 ? 11469 : 4915, cl = x9 ? 19661 : 11469;   /* (the driven blend 0.35 / 0.22; the click's level) */
        if (!ph2) {
            f2 = 32767;                                   /* the snap's envelope (6 ms; the 909's 4) */
            flt = 32767;                                  /* the body's settle (25 ms; 18) */
        }
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, body, click = 0, drv;
            uint32_t k = ph2 + i;
            body = sine_i(ph0);
            ph0 += inc + (inc >> 12) * (uint32_t)(((snap * f2) >> 15) + ((2458 * flt) >> 15));
            f2 = (f2 * cf) >> 15;
            flt = (flt * cs) >> 15;
            if (k < 66u)                                  /* the beater: 1.5 ms of noise (COLOR) */
                click = ((nk_noise(&nz) * col >> 7) * (int32_t)(66u - k) / 66 * cl) >> 15;
            drv = cwd_clip(body + click, drive, 4915);
            y[i] = (clamp(((body * 26214) >> 15) + ((drv * dm) >> 13) + (click >> 2), -32767, 32767) * a) >> 15;
        }
        break;
    }
    case CK_SNARE: {
        uint32_t k0 = ph2, inc2;
        int32_t pm = (cwd_fall(k0, 661u) * swp * 90) >> 15, c = 4670 + col * 145, bm = x9 ? 22938 : 6554, hm = x9 ? 13107 : 26214;
        int32_t gb = 32767 - shp * 129, gw = shp * 300;
        inc = inc + (inc >> 15) * (uint32_t)pm;
        inc2 = (inc >> 10) * 1874u;                       /* (1 : 1.83) */
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, a2 = (a * a) >> 15, a4 = (a2 * a2) >> 15, body, wires = 0;
            uint32_t k = ph2 + i;
            body = ((sine_i(ph0) * 21299) >> 15) * a2 / 32768 * 1 + (((sine_i(ph1) * 14746) >> 15) * a4 >> 15);
            ph0 += inc;
            ph1 += inc2;
            if (k >= 176u) {                              /* the wires: 4 ms after the head */
                int32_t w = nk_noise(&nz), hp;
                flt += ((w - flt) * c) >> 15;
                hp = w - flt;
                f2 += ((hp - f2) * 20000) >> 15;
                wires = (((hp * hm) >> 15) + ((f2 * bm) >> 15)) * a >> 15;
            }
            y[i] = cwd_clip(((body * gb) >> 15) + ((wires * gw) >> 15), 5734, 2621);
        }
        break;
    }
    case CK_HAT: {
        uint32_t meta[6], j, sd = 820u + (uint32_t)shp * 3u;   /* (SHAPE spreads the bank: x0.8 .. x1.2) */
        int32_t ic1 = f2, ic2 = flt, h1 = (int32_t)ph1, h2 = (int32_t)nz, gr = col * 258;
        for (j = 0; j < 6u; j++)
            meta[j] = ((inc >> 10) * CWD_HATR[j] >> 10) * sd;
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, m6 = cwd_metal(ph0 + i, meta), hp0, bp, hp, o;
            bp = cwd_svf(m6, CWD_BP7K, &ic1, &ic2, &hp0);
            (void)cwd_svf(bp, CWD_HP8K5, &h1, &h2, &hp);
            o = ((bp * (32767 - gr)) >> 15) + ((hp * gr) >> 15);
            y[i] = (clamp(o >> 1, -32767, 32767) * a) >> 15;   /* (the bank peaks near full scale: halved, not clipped) */
        }
        ph0 += n;
        f2 = ic1; flt = ic2; ph1 = (uint32_t)h1; nz = (uint32_t)h2 | 1u;
        break;
    }
    default: {                                            /* the toms and congas: a sine falling (SWEEP), a little noise */
        if (!ph2)
            f2 = 32767;
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, s;
            uint32_t k = ph2 + i;
            s = sine_i(ph0);
            ph0 += inc + (inc >> 13) * (uint32_t)((swp * f2) >> 9);   /* (SWEEP 127: from an octave up) */
            f2 = (f2 * 32700) >> 15;
            if (k < 220u)
                s += (nk_noise(&nz) * col >> 8) * (int32_t)(220u - k) / 220;
            y[i] = (cwd_clip(s, 4915, 1311) * a) >> 15;
        }
        break;
    }
    }
    goto done;

clap: {                                                   /* three 10 ms taps (SHAPE spaces them 8 .. 12 ms), then the tail,
                                                           * noise through a 1.25 kHz band-pass (COLOR moves it), Q 2.4 */
        uint32_t sp = 353u + (uint32_t)shp * 176u / 127u;
        int32_t fc = cwd_fc(700 + col * 9), d = 1707, tail = model == CKM_LINN ? 26000 : 22000;
        uint32_t tlen = 4000u + (uint32_t)clamp(t->p[P_E1] + 64, 0, 127) * 70u;   /* (the kit's DECAY: 90 .. 290 ms) */
        if (!ph2) {
            f2 = 0;
            flt = 0;
        }
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, e, b;
            uint32_t k = ph2 + i;
            e = k < 3u * sp ? cwd_fall(k % sp, sp) : (cwd_fall(k - 3u * sp, tlen) * tail) >> 15;   /* (the tail its own ~180 ms) */
            (void)a;
            b = cwd_cbp(nk_noise(&nz), fc, d, &f2, &flt);
            y[i] = cwd_clip((((b * d) >> 12) * e) >> 14, 6144, 0);
        }
        goto done;
    }
cowbell: {                                                /* two squares 1 : 1.48, a 2.6 kHz band-pass, a quick drop
                                                           * then the ring */
        uint32_t i2 = (inc >> 10) * 1516u;
        int32_t ic1 = f2, ic2 = flt;
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, sq, bp, hp, e;
            uint32_t k = ph2 + i;
            sq = ((ph0 & 0x80000000u) ? -9000 : 9000) + ((ph1 & 0x80000000u) ? -9000 : 9000);
            ph0 += inc;
            ph1 += i2;
            bp = cwd_svf(sq, CWD_BPCOW, &ic1, &ic2, &hp);
            e = ((a * a) >> 15) + (cwd_fall(k, 600u) >> 1);
            y[i] = (cwd_clip(bp * 2, 4915, 0) * clamp(e, 0, 32767)) >> 15;
        }
        f2 = ic1;
        flt = ic2;
    }
done:
    *pph0 = ph0;
    *pph1 = ph1;
    *pf2 = f2;
    *pflt = flt;
    *pnz = nz;
}
