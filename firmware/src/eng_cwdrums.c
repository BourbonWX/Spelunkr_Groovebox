/* SPDX-License-Identifier: GPL-3.0-only
 * ChipWave Tracker 0.5 (Dec 7 2026; Ed's "Pure Algorithmic Drum Synthesis for M-VAVE FM-1" and "DSP & Preset Cookbook";
 * he chose new kit MODELs, so any kit lane and PERC can use them): five models (8/9 Dec 9) for the kit (eng_cycle.c), included
 * before ck_model_render. Each renders a lane's hit by the note (clap 39, rim 37, cowbell 56, clave 75 on the PERC
 * lane; the hats' and cymbals' lengths are the kit's, DECAY and OPEN).
 *   808 / 909  KICK a phase-locked sine, two pitch envelopes (the beater's snap, SWEEP how far, then the body's settle),
 *              a 1.5 ms click (COLOR), the parallel drive (SHAPE: x1.2 .. x3.5, 909 blends more); SNARE two sines at
 *              1 : 1.83 dipping in pitch (SWEEP), their own faster decays, the wires 4 ms late through a high-pass
 *              (COLOR its corner) and a band (909 more of it), SHAPE body <-> wires; the HATS and CYMBALS (Dec 9:
 *              see the hat lane below, each machine its own); PERC toms (a sine falling, SWEEP), the clap (three 10 ms taps then the tail
 *              through a 1.25 kHz band-pass: COLOR moves it, SHAPE the tail), the cowbell (two squares 1 : 1.48 through a
 *              2.6 kHz band-pass), the rim and clave (a pinged resonator)
 *   LINN       the LinnDrum without its EPROM: a 1 : 1.414 FM stick on a shell (the kick sweeps 3.2x down in ~28 ms,
 *              SWEEP how far), the snare's room noise 5 ms late and gated (the hats: below); all of it held for
 *              N samples (COLOR: N 1 .. 6, the variable clock's alias), its bits dropped (SHAPE: the grit), then the
 *              CEM3320's low-pass (two one-poles, by lane)
 *   8/9        (Dec 9: SHIBUYA 84's) halfway between the 808 and the 909: every value the two differ in at its middle
 *              (CWD_MX), the hats the 808's circuit with the 909's noise in its source, held to 7 bits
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
static const int32_t CWD_BPCOW[4] = {16384, 29029, 5439, 1019};   /* 2.6 kHz, Q 2 */
/* Dec 9 (the hats and cymbals again): the 808's two bands (3.44 kHz, 7.1 kHz), the high-passes after them, and the
 * bands the 909's and the LinnDrum's sampled cymbals are drawn with (Q15 k a1 a2 a3, as above) */
static const int32_t CWD_BP3K4[4] = {20480, 26884, 6723, 1681};   /* 3.44 kHz, Q 1.6: the 808 cymbal's low band */
static const int32_t CWD_BP7K1[4] = {20480, 19825, 10980, 6081};  /* 7.1 kHz, Q 1.6: its high band, the hats' */
static const int32_t CWD_HP7K[4] = {46811, 15795, 8602, 4684};    /* 7 kHz high-pass, Q 0.7 */
static const int32_t CWD_HP9K[4] = {46811, 12492, 9323, 6958};    /* 9 kHz */
static const int32_t CWD_HP6K[4] = {46811, 17634, 8033, 3659};    /* 6 kHz */
static const int32_t CWD_BP5K[4] = {40960, 20435, 7603, 2829};    /* 5 kHz, Q 0.8: a crash's body */
static const int32_t CWD_BP8K[4] = {27307, 16850, 10798, 6920};   /* 8 kHz, Q 1.2: a hat's sheen */
static const int32_t CWD_BP6K5[4] = {6554, 24289, 12126, 6054};   /* 6.5 kHz, Q 5: the 909 ride's ping */
static const int32_t CWD_BP4K2[4] = {4681, 28764, 8872, 2737};    /* 4.2 kHz, Q 7: the Linn ride's bell */
/* white noise from the sample counter (no state: a sampled cymbal is the same every hit, as on the machines) */
static inline int32_t cwd_wn(uint32_t k)
{
    k *= 2654435761u;
    k ^= k >> 15;
    k *= 0x2C1B3C6Du;
    k ^= k >> 12;
    return (int32_t)k >> 16;
}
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
    int32_t mx = model == CKM_TR9 ? 32767 : model == CKM_TR89 ? 16384 : 0;   /* (808 0 .. 909 1, Q15; 8/9 halfway) */
#define CWD_MX(a8, a9) ((a8) + (((a9) - (a8)) * mx >> 15))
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
    if (lane == CK_HAT) {
        /* Dec 9 (Ed: "another stab at the cymbal sounds for HARAJUKU, MACROSS CLUB, and SHIBUYA 84"): each machine its
         * own hats and cymbals, by the note (a ride 51 59, a crash 49 52 55 57, else a hat: closed, pedal, open, the
         * shakers), the filters' memories cleared at the hit (they took the random noise seed before: a thump under
         * every hat). OPEN's length is the hit's (a); each band below has its own fall inside it.
         *   808   the six squares (SHAPE spreads them) -> the 7.1 kHz band -> a 7 kHz high-pass (COLOR down: more of the
         *         band's ring); the cymbal the 808's way: the 3.44 kHz band short, the 7.1 kHz band longer, its
         *         high-pass the whole length (COLOR the TONE: low <-> high); the ride (none on the 808): the high
         *         band's ring, hardly any low
         *   909   its 6-bit samples: noise over the squares, a 9 kHz high-pass and the 8 kHz sheen (COLOR); a crash
         *         noise through a wide 5 kHz body under a 7 kHz high-pass, swelling 4 ms; a ride the squares ringing
         *         a Q-5 band at 6.5 kHz over a hiss; then held to 6 bits (32 steps a side) before the level, as its DAC
         *   LINN  its 8-bit companded samples: noise and the squares, a 7 kHz high-pass, the crash a 5 kHz body, the
         *         ride a 4.2 kHz bell over a hiss; the source held N samples (COLOR: N 1 .. 6, its clock), then
         *         companded (a step that grows with the level; SHAPE drops more bits) */
        int ride = note == 51u || note == 59u, crash = note == 49u || note == 52u || note == 55u || note == 57u;
        uint32_t meta[6], j, sd = model == CKM_TR8 || model == CKM_TR89 ? 820u + (uint32_t)shp * 3u : 1024u, sn = note * 7919u;
        uint32_t hold = model == CKM_LINN ? 1u + (uint32_t)col * 5u / 127u : 1u;
        int32_t s1 = f2, s2 = flt, s3 = (int32_t)ph1, s4 = (int32_t)nz, tone = model == CKM_LINN ? 64 : col;
        int32_t og = model == CKM_TR8 ? (crash ? 160 : ride ? 72 : 128) : model == CKM_TR9 ? (crash ? 51 : ride ? 64 : 42) :
                     model == CKM_TR89 ? (crash ? 46 : ride ? 25 : 43) :
                     (crash ? 45 : ride ? 64 : 72);       /* (x64: measured, the first 50 ms of each alike) */
        if (!ph2) {                                       /* (a new hit: the filters from rest) */
            s1 = s2 = s3 = s4 = 0;
            ph0 = 0;
        }
        for (j = 0; j < 6u; j++)
            meta[j] = ((inc >> 10) * CWD_HATR[j] >> 10) * sd;
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, m6, w, o, x, b1, b2, h1, h2;
            uint32_t k = ph2 + i, kk = ph0 + i, kh = kk - kk % hold;
            m6 = cwd_metal(kh + 997u, meta) >> 1;        /* (+-16383; from 997 samples in: the six out of step, as
                                                           * free-running oscillators are, not one edge all together) */
            w = cwd_wn(kh + sn) >> 1;
            if (model == CKM_TR89)                        /* 8/9: the 808's circuit, the 909's noise in its source */
                m6 = (m6 >> 1) + (w >> 1) + (w >> 3);
            if (model == CKM_TR8 || model == CKM_TR89) {
                if (crash || ride) {
                    int32_t el = cwd_fall(k, ride ? 2600u : 5500u), em = cwd_fall(k, ride ? 40000u : 22000u);
                    b1 = cwd_svf(m6, CWD_BP3K4, &s1, &s2, &h1);
                    b2 = cwd_svf(m6, CWD_BP7K1, &s3, &s4, &h2);
                    o = (((b1 * el) >> 15) * ((ride ? 30 : 100) - tone / 2) >> 6) + (((b2 * em) >> 15) * (ride ? 150 : 90) >> 6) +
                        (h2 * (40 + tone) >> 6);
                } else {
                    b1 = cwd_svf(m6, CWD_BP7K1, &s1, &s2, &h1);
                    (void)cwd_svf(b1, CWD_HP7K, &s3, &s4, &h2);
                    o = h2 * 5 + ((b1 * (127 - tone)) >> 6);
                }
                o = cwd_clip(o, 4096, 0);                 /* (the 808's VCA and its mixer: a little round) */
                if (model == CKM_TR89)                    /* (half the 909's 6 bits: 7) */
                    o = (clamp(o, -32767, 32767) >> 9) << 9;
            } else {
                if (ride) {                               /* the squares ringing a narrow band, over a hiss */
                    int32_t ep = 12000 + (cwd_fall(k, 1500u) >> 1);
                    b1 = cwd_svf(m6 >> 1, model == CKM_TR9 ? CWD_BP6K5 : CWD_BP4K2, &s1, &s2, &h1);
                    b2 = cwd_svf(w, CWD_HP9K, &s3, &s4, &h2);
                    o = ((b1 * ep) >> 13) + (((b2 + (h2 >> 2)) * (model == CKM_TR9 ? 13 : 12)) >> 5);
                } else if (crash) {                       /* noise and a little metal: a wide body under the air */
                    x = w + (m6 >> 2);
                    b1 = cwd_svf(x, CWD_BP5K, &s1, &s2, &h1);
                    b2 = cwd_svf(x, model == CKM_TR9 ? CWD_HP7K : CWD_HP6K, &s3, &s4, &h2);
                    b1 = (b1 * (k < 176u ? (int32_t)k * 186 : 32767)) >> 15;   /* (the body swells 4 ms) */
                    o = model == CKM_TR9 ? b1 + b2 + (h2 >> 1) : b1 * 2 + b2 + (h2 >> 2);   /* (the Linn's a real crash: more body) */
                } else {                                  /* a hat: noise over the squares, high-passed, a sheen */
                    x = model == CKM_TR9 ? w + (m6 >> 1) : (w * 3 >> 2) + (m6 >> 1);
                    b1 = cwd_svf(x, model == CKM_TR9 ? CWD_HP9K : CWD_HP7K, &s1, &s2, &h1);
                    b2 = cwd_svf(x, CWD_BP8K, &s3, &s4, &h2);
                    o = b1 + (h1 >> 1) + ((b2 * (model == CKM_TR9 ? tone : 64)) >> 6);   /* (the corner's band: the top rolled off) */
                }
                o = clamp(o, -32767, 32767);
                if (model == CKM_TR9)                     /* 6 bits, the level after */
                    o = (o >> 10) << 10;
                else {                                    /* 8 bits companded: the step grows with the level */
                    int32_t mg = o < 0 ? -o : o, sh = (mg > 16384 ? 9 : mg > 4096 ? 7 : mg > 1024 ? 5 : 3) + shp * 3 / 127;
                    mg = (mg >> sh) << sh;
                    o = o < 0 ? -mg : mg;
                }
            }
            o = (o * og) >> 6;                            /* (the three machines' hats and cymbals: one loudness) */
            if (k < (crash || ride ? 132u : 31u))       /* (the onset: 0.7 ms a hat, 3 a cymbal; a stick on metal is no step) */
                o = o * (int32_t)k / (crash || ride ? 132 : 31);
            y[i] = (clamp(o, -32767, 32767) * a) >> 15;
        }
        ph0 += n;
        f2 = s1;
        flt = s2;
        ph1 = (uint32_t)s3;
        nz = (uint32_t)s4;
        goto done;
    }
    if (model == CKM_LINN) {
        uint32_t hold = 1u + (uint32_t)col * 5u / 127u, q = 2u + (uint32_t)shp * 7u / 127u, minc = (inc >> 10) * 1448u;   /* (1.414) */
        int32_t lpc = lane == CK_KICK ? 12000 : lane == CK_SNARE ? 22000 : 18000;   /* the CEM's two one-poles: kick
                                                           * ~3 kHz, snare ~6, toms ~4.5 (the hats: above) */
        for (i = 0; i < n; i++) {
            int32_t a = (a0 + da * (int32_t)i) >> 15, s;
            uint32_t k = ph2 + i;
            if (k % hold == 0u) {                         /* the variable clock: a new sample every N */
                int32_t st = cwd_fall(k, 265u), raw;     /* (the stick: 6 ms) */
                {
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
            {                                             /* the CEM3320: two one-poles */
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
    /* 808 / 909 (and 8/9 between them: CWD_MX) */
    switch (lane) {
    case CK_KICK: {
        int32_t cf = CWD_MX(32644, 32582), cs = CWD_MX(32738, 32726), snap = swp * 145, drive = 4096 + shp * 80;
        int32_t dm = CWD_MX(4915, 11469), cl = CWD_MX(11469, 19661);   /* (the driven blend 0.22 / 0.35; the click's level) */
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
        int32_t pm = (cwd_fall(k0, 661u) * swp * 90) >> 15, c = 4670 + col * 145, bm = CWD_MX(6554, 22938), hm = CWD_MX(26214, 13107);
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
