/* SPDX-License-Identifier: GPL-3.0-only
 * The Spelunkr Groovebox (the web build, SPK_NU && RONDO_LAYOUT): JAM, what the player does kept with the song (Ed, Nov
 * 29 2026: "the live played lead line isn't in the sequencer and if someone is jamming on the jam pads those aren't
 * saved ... they're the two that a song Code doesn't capture"; his pick: a lane for the performance AND capture).
 *
 * THE LANE. A list of moves in time order, each at its place in the song: the loop it came in since PLAY (a pattern's
 * loop, a section's repeat: the clock track's loops, song_chain.c chain.clk in a SONG, bank.clk else) and the place in
 * that loop (its step x JAM_SUB + the part). Every PLAY plays it from the top with the music, under the player's own
 * hands: notes on the tracks (the keys, the PADS, a MIDI keyboard: seq.c input_on / input_off, not those REC is putting
 * into the steps), LEAD's notes (those not recorded into its lanes: lead.c lead_rec_key), the FX keys (seq.c
 * keyboard_block's perf_key_press), the two FX pads (felucca_web.c web_xy: x, y, held, the track; played back gliding
 * between the points kept), MUTE / SOLO / LEVEL / PAN of the five tracks and LEAD (the page's mixer and rows). What the
 * lane changed on the mixer is put back when the music stops (a song is not left faded out by its jam).
 *
 * CAPTURE. Whatever the player does while the music plays goes into the TAKE (from the first move of a PLAY; the take
 * before stays until then, so listening back keeps it). KEEP THAT (web_jam_keep) puts the take into the lane; with JAM
 * REC armed (web_jam_rec) that happens by itself when the music stops. Layers: a take replaces, of what it touched, only
 * that, and only from its first move to its last on each (pads one pass, the FX sweeps over it the next): a note there
 * goes with its end; a value there (a fader, a pad) goes and, after the take's last move, the lane's own value comes
 * back. UNDO (web_undo) brings the lane back as it was before a KEEP or a CLEAR; a NEW / RANDOM song clears it.
 *
 * KEPT in the storage objects OBJ_JAM0.. (storage.c, JAM_NOBJ of them: the web build's flash 0xA2000..; the FM-1's user
 * sample slots, never written by the web): a header and 6 bytes a move, split over the objects in order. The page's
 * SAVE file (the flash), song codes (worklet.js ids 8..) and the bounce (a copy of the device) carry it. */
#ifndef SPK_JAM_C
#define SPK_JAM_C 1
#if SPK_NU && RONDO_LAYOUT

#define JAM_SUB 32u                                     /* a step's parts */
#define JAM_POSB 11u                                    /* (NSTEP 64 x 32 = 2048: the place's bits; the loop's above) */
#define JAM_TMAX (1u << 24)                             /* (3 bytes kept: 8192 loops) */
#define JAM_MAX 9000u                                   /* moves in the lane (and the take) */
#define JAM_MAGIC 0x314D414Au                           /* "JAM1" */
#define JAM_HDR 8u
#define JAM_EVB 6u
#define JAM_XY_GAP (JAM_SUB / 2u)                       /* a pad kept at most every half a step (played back gliding) */
#define JAM_CC_GAP (JAM_SUB / 4u)                       /* a fader / pan every quarter step */
_Static_assert(NSTEP * JAM_SUB <= (1u << JAM_POSB), "JAM: a loop's places");
_Static_assert(JAM_HDR + JAM_MAX * JAM_EVB <= JAM_NOBJ * ST_PAYLOAD_MAX, "JAM: the objects hold the lane");
enum { JK_NOTE, JK_LEAD, JK_FX, JK_XY, JK_MUTE, JK_SOLO, JK_LEVEL, JK_PAN, JK_N };
/* k: the kind << 4 | its channel. NOTE: the track; a note, b velocity (0 its end). LEAD: a note, b on. FX: a the key
 * (0..26), b down. XY: pad j | the track << 1; a x | held << 7, b y. MUTE / LEVEL / PAN: the track (NTRK LEAD); a the
 * value (PAN + 64). SOLO: a the tracks soloed (felucca_web.c web_solo) */
typedef struct { uint32_t t; uint8_t k, a, b, r; } jam_ev_t;
static jam_ev_t jam_ev[JAM_MAX], jam_tk[JAM_MAX], jam_uev[JAM_MAX], jam_tmp[JAM_MAX];
static uint32_t jam_n, jam_tn, jam_un;
static uint8_t jam_uok;                                 /* an undo copy (jam_ulast: felucca_web.c) */
static uint8_t jam_armed, jam_muted;                    /* JAM REC; the lane not played */
static uint8_t jam_dirty;                               /* the objects to save */
static uint32_t jam_dirty_ms, jam_kept_n;               /* (the page: the last KEEP's moves) */
/* the clock (ISR) */
static uint8_t jam_live, jam_fresh, jam_T_ok;           /* a PLAY on; nothing in the take from it yet; jam_T valid */
static int32_t jam_prev = -1;
static uint32_t jam_loop, jam_T, jam_rd, jam_fired;     /* .., the next move of the lane to play, the moves played */
/* the take's channels (jam_chan) */
static uint32_t jam_touch[8], jam_first[256], jam_last[256];
static int32_t jam_lastix[256];
static uint32_t jam_hold[7][4];                         /* the take's notes / keys held (jam_di) */
/* what the lane holds now (let go when it stops) */
static uint32_t jam_ph[7][4];
static uint8_t jam_pxy, jam_user_xy;                    /* pads the lane / the page holds */
static int32_t jam_xc[2] = {-1, -1}, jam_xn[2] = {-1, -1};   /* a pad gliding: from move xc to move xn */
static uint32_t jam_rs;                                 /* the mixer the lane changed: MUTE 0..5, LEVEL 8.., PAN 16.., SOLO 24 */
static int16_t jam_rs_v[3][NTRK + 1];
static uint8_t jam_rs_solo;
static uint32_t jam_stem;                               /* the bounce's stem: tracks kept muted (web_bounce_go) */

static uint32_t jam_chan(uint32_t k) { return k >> 4 == JK_XY ? k & 0xF1u : k; }   /* (a pad is one, whatever track) */
static uint32_t jam_di(uint32_t k) { return k >> 4 == JK_NOTE ? (k & 15u) % NTRK : k >> 4 == JK_LEAD ? 5u : 6u; }
static int jam_cont(uint32_t k) { return (k >> 4) >= JK_XY; }
static int b128(const uint32_t *s, uint32_t n) { return (int)((s[(n >> 5) & 3u] >> (n & 31u)) & 1u); }
static void b128s(uint32_t *s, uint32_t n, int v)
{
    if (v) s[(n >> 5) & 3u] |= 1u << (n & 31u);
    else s[(n >> 5) & 3u] &= ~(1u << (n & 31u));
}
static int jam_touched(uint32_t c) { return (int)((jam_touch[c >> 5] >> (c & 31u)) & 1u); }

/* ---- the clock */
static const track_t *jam_clk(void) { return &trk[(chain.running ? chain.clk : bank.clk) % NTRK]; }
static int32_t jam_pos(void)
{
    const track_t *t = jam_clk();
    uint32_t len, sub;
    if (t->seq_pos >= 0x7FFFFFFFu)
        return -1;
    len = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx);
    sub = len ? (uint32_t)((uint64_t)t->seq_pos * JAM_SUB / len) : 0u;
    return (int32_t)(t->seq_idx * JAM_SUB + (sub < JAM_SUB ? sub : JAM_SUB - 1u));
}

/* ---- the take */
static void jam_take_reset(void)
{
    jam_tn = 0;
    memset(jam_touch, 0, sizeof jam_touch);
    memset(jam_hold, 0, sizeof jam_hold);
    memset(jam_lastix, 0xFF, sizeof jam_lastix);
}
static int jam_can(void) { return jam_T_ok && !web_headless; }
static jam_ev_t *jam_add(uint32_t k, uint32_t a, uint32_t b)
{
    jam_ev_t *e;
    uint32_t c = jam_chan(k);
    if (jam_fresh) {                                    /* (the first move of this PLAY: a new take) */
        jam_take_reset();
        jam_fresh = 0;
    }
    if (jam_tn >= JAM_MAX)
        return 0;
    e = &jam_tk[jam_tn];
    e->t = jam_T;
    e->k = (uint8_t)k;
    e->a = (uint8_t)a;
    e->b = (uint8_t)b;
    e->r = 0;
    if (!jam_touched(c)) {
        jam_touch[c >> 5] |= 1u << (c & 31u);
        jam_first[c] = jam_T;
    }
    jam_last[c] = jam_T;
    jam_lastix[c] = (int32_t)jam_tn++;
    return e;
}
/* a note / key of a player: on (b != 0) or off (only one the take holds) */
static void jam_key(uint32_t k, uint32_t a, uint32_t b)
{
    uint32_t *h = jam_hold[jam_di(k)];
    a &= 127u;
    if (!jam_can())
        return;
    if (jam_fresh && !b)
        return;
    if (b) {
        if (jam_add(k, a, b))
            b128s(jam_hold[jam_di(k)], a, 1);
    } else if (b128(h, a)) {
        b128s(h, a, 0);
        (void)jam_add(k, a, 0);
    }
}
static void jam_note(uint32_t k, uint32_t note, uint32_t vel)   /* seq.c input_on / input_off: a player's note on track k */
{
    if (k < NTRK)
        jam_key(JK_NOTE << 4 | k, note, vel ? (vel > 127u ? 127u : vel) : 0u);
}
static void jam_lead(uint32_t note, uint32_t on) { jam_key(JK_LEAD << 4, note, on ? 1u : 0u); }   /* lead.c lead_rec_key */
static void jam_fx(uint32_t key, uint32_t down) { if (key < 27u) jam_key(JK_FX << 4, key, down ? 1u : 0u); }   /* seq.c */
/* a value the player set (was: oa ob): the value before goes in first, at the take's first move of it; moves closer
 * than gap move the last one kept instead (a pad: only while held) */
static void jam_set(uint32_t k, uint32_t oa, uint32_t ob, uint32_t a, uint32_t b, uint32_t gap)
{
    uint32_t c = jam_chan(k);
    jam_ev_t *e;
    if (!jam_can())
        return;
    if (jam_fresh) {
        jam_take_reset();
        jam_fresh = 0;
    }
    if (!jam_touched(c))
        (void)jam_add(k, oa, ob);
    else if (gap && jam_lastix[c] >= 0 && (e = &jam_tk[jam_lastix[c]])->t + gap > jam_T &&
             (k >> 4 != JK_XY || ((e->a & 0x80u) && (a & 0x80u) && e->k == k)) && (uint32_t)jam_lastix[c] + 1u == jam_tn &&
             jam_tn >= 2u && jam_tk[jam_tn - 2u].t != e->t) {
        e->a = (uint8_t)a;                              /* (not the value-before, not a move at the same time as it) */
        e->b = (uint8_t)b;
        jam_last[c] = jam_T;
        return;
    }
    (void)jam_add(k, a, b);
}
static void jam_rs_forget(uint32_t bit) { jam_rs &= ~(1u << bit); }   /* (the player set it: theirs stays) */
static void jam_mute_set(uint32_t k, uint32_t was, uint32_t now)
{
    jam_set(JK_MUTE << 4 | k, was, 0, now, 0, 0);
    jam_rs_forget(k);
}
static void jam_level_set(uint32_t k, uint32_t was, uint32_t now)
{
    jam_set(JK_LEVEL << 4 | k, was, 0, now, 0, JAM_CC_GAP);
    jam_rs_forget(8u + k);
}
static void jam_pan_set(uint32_t k, int32_t was, int32_t now)
{
    jam_set(JK_PAN << 4 | k, (uint32_t)(was + 64), 0, (uint32_t)(now + 64), 0, JAM_CC_GAP);
    jam_rs_forget(16u + k);
}
static void jam_solo_set(uint32_t was, uint32_t now)
{
    jam_set(JK_SOLO << 4, was, 0, now, 0, 0);
    jam_rs_forget(24u);
}
static void jam_xy_set(uint32_t j, uint32_t ox, uint32_t oy, uint32_t oon, uint32_t ok, uint32_t x, uint32_t y, uint32_t on, uint32_t k)
{
    jam_user_xy = (uint8_t)(on ? jam_user_xy | 1u << j : jam_user_xy & ~(1u << j));
    jam_xn[j] = -1;
    if (on)
        jam_pxy &= (uint8_t)~(1u << j);
    jam_set(JK_XY << 4 | j | (ok % NTRK) << 1, ox | (oon ? 0x80u : 0u), oy, x | (on ? 0x80u : 0u), y, on ? JAM_XY_GAP : 0u);
    if (jam_lastix[JK_XY << 4 | j] >= 0)                /* (the track it is on now) */
        jam_tk[jam_lastix[JK_XY << 4 | j]].k = (uint8_t)(JK_XY << 4 | j | (k % NTRK) << 1);
}
/* the take's notes and keys still held, ended at t (and a pad still held let go) */
static void jam_take_close(uint32_t t)
{
    uint32_t d, i, j, T = jam_T;
    static const uint8_t K[7] = {JK_NOTE << 4 | 0, JK_NOTE << 4 | 1, JK_NOTE << 4 | 2, JK_NOTE << 4 | 3, JK_NOTE << 4 | 4,
                                 JK_LEAD << 4, JK_FX << 4};
    if (jam_fresh || !jam_tn)
        return;
    jam_T = t;
    for (d = 0; d < 7u; d++)
        for (i = 0; i < 128u; i++)
            if (b128(jam_hold[d], i)) {
                b128s(jam_hold[d], i, 0);
                (void)jam_add(K[d], i, 0);
            }
    for (j = 0; j < 2u; j++) {
        int32_t q = jam_lastix[JK_XY << 4 | j];
        if (q >= 0 && (jam_tk[q].a & 0x80u))
            (void)jam_add(jam_tk[q].k, jam_tk[q].a & 0x7Fu, jam_tk[q].b);
    }
    jam_T = T;
}

/* ---- playing the lane */
static void jam_xy_put(uint32_t j, uint32_t x, uint32_t y, uint32_t on, uint32_t k)   /* as web_xy, for the lane */
{
    web_pad = 1;
    web_pad_k = (unsigned char)(k < NTRK ? k : song.sel % NTRK);
    xy_open(web_pad_k);
    xy_live[j].x = (uint8_t)(on ? x : 64u);
    xy_live[j].y = (uint8_t)(on ? y : 64u);
    xy_live[j].on = (uint8_t)(on != 0);
    if (!xy_live[0].on && !xy_live[1].on)
        web_pad = 0;
    jam_pxy = (uint8_t)(on ? jam_pxy | 1u << j : jam_pxy & ~(1u << j));
}
static void jam_rs_keep(uint32_t bit, uint32_t k)       /* the mixer before the lane changes it */
{
    if ((jam_rs >> bit) & 1u)
        return;
    jam_rs |= 1u << bit;
    if (bit == 24u)
        jam_rs_solo = web_solo;
    else {
        const track_t *t = k < NTRK ? &trk[k] : &ph_trk;
        jam_rs_v[bit >> 3][k] = t->p[bit < 8u ? P_MUTE : bit < 16u ? P_LEVEL : P_PAN];
    }
}
static void jam_rs_back(void)                           /* .. put back when the music stops */
{
    uint32_t bit;
    for (bit = 0; bit < 25u; bit++) {
        uint32_t k = bit & 7u;
        if (!((jam_rs >> bit) & 1u))
            continue;
        if (bit == 24u)
            web_solo = jam_rs_solo;
        else if (k <= NTRK)
            (k < NTRK ? &trk[k] : &ph_trk)->p[bit < 8u ? P_MUTE : bit < 16u ? P_LEVEL : P_PAN] = jam_rs_v[bit >> 3][k];
    }
    jam_rs = 0;
    ui.force = 1;
}
static void jam_note_play(uint32_t k, uint32_t note, uint32_t vel)
{
    track_t *t = &trk[k % NTRK];
    if (vel) {
        if (t->p[P_AMODE]) arp_add(t, note);
        else trk_note_on(t, note, vel);
    } else {
        arp_remove(t, note);
        trk_note_off(t, note);
    }
}
static void jam_release(void)                           /* what the lane holds, let go */
{
    uint32_t d, i, j;
    for (d = 0; d < 7u; d++)
        for (i = 0; i < 128u; i++)
            if (b128(jam_ph[d], i)) {
                b128s(jam_ph[d], i, 0);
                if (d < NTRK) jam_note_play(d, i, 0);
                else if (d == 5u) lead_play(i, 0);
                else perf_key_press(i, 0);
            }
    for (j = 0; j < 2u; j++) {
        if (((jam_pxy >> j) & 1u) && !((jam_user_xy >> j) & 1u))
            jam_xy_put(j, 64, 64, 0, web_pad_k);
        jam_xn[j] = -1;
    }
    jam_pxy = 0;
}
static void jam_fire(uint32_t i)
{
    const jam_ev_t *e = &jam_ev[i];
    uint32_t kind = e->k >> 4, ch = e->k & 15u, d;
    switch (kind) {
    case JK_NOTE: case JK_LEAD: case JK_FX:
        d = jam_di(e->k);
        if (e->b) {
            if (b128(jam_ph[d], e->a))                  /* (again without its end: the end first) */
                kind == JK_NOTE ? jam_note_play(ch, e->a, 0) : kind == JK_LEAD ? lead_play(e->a, 0) : perf_key_press(e->a, 0);
            b128s(jam_ph[d], e->a, 1);
            kind == JK_NOTE ? jam_note_play(ch, e->a, e->b) : kind == JK_LEAD ? lead_play(e->a, 1) : perf_key_press(e->a, 1);
        } else if (b128(jam_ph[d], e->a)) {
            b128s(jam_ph[d], e->a, 0);
            kind == JK_NOTE ? jam_note_play(ch, e->a, 0) : kind == JK_LEAD ? lead_play(e->a, 0) : perf_key_press(e->a, 0);
        }
        break;
    case JK_XY: {
        uint32_t j = ch & 1u, q, on = e->a >> 7;
        if (jam_user_xy)                                /* (the player has the pads) */
            break;
        jam_xy_put(j, e->a & 0x7Fu, e->b & 0x7Fu, on, ch >> 1);
        jam_xn[j] = -1;
        for (q = i + 1u; on && q < jam_n && q < i + 400u; q++)   /* (the next point of this pad: glide to it) */
            if (jam_ev[q].k >> 4 == JK_XY && (jam_ev[q].k & 1u) == j) {
                if ((jam_ev[q].a & 0x80u) && jam_ev[q].k == e->k && jam_ev[q].t > e->t) {
                    jam_xc[j] = (int32_t)i;
                    jam_xn[j] = (int32_t)q;
                }
                break;
            }
        break;
    }
    case JK_MUTE:
        if (ch > NTRK) break;
        jam_rs_keep(ch, ch);
        if (ch < NTRK) trk[ch].p[P_MUTE] = (int16_t)((e->a ? 1u : 0u) | ((jam_stem >> ch) & 1u));
        else ph_trk.p[P_MUTE] = (int16_t)(e->a != 0);
        ui.force = 1;
        break;
    case JK_LEVEL:
        if (ch > NTRK) break;
        jam_rs_keep(8u + ch, ch);
        (ch < NTRK ? &trk[ch] : &ph_trk)->p[P_LEVEL] = (int16_t)(e->a & 127u);
        break;
    case JK_PAN:
        if (ch > NTRK) break;
        jam_rs_keep(16u + ch, ch);
        (ch < NTRK ? &trk[ch] : &ph_trk)->p[P_PAN] = (int16_t)clamp((int32_t)e->a - 64, -64, 63);
        break;
    case JK_SOLO:
        jam_rs_keep(24u, 0);
        web_solo = (unsigned char)(e->a & ((1u << (NTRK + 1u)) - 1u));
        ui.force = 1;
        break;
    default:
        break;
    }
    jam_fired++;
}
static void jam_glide(void)                             /* (ISR) the pads between the points kept */
{
    uint32_t j;
    for (j = 0; j < 2u; j++) {
        const jam_ev_t *a, *b;
        uint32_t span, f;
        if (jam_xn[j] < 0 || jam_user_xy || (uint32_t)jam_xn[j] >= jam_n)
            continue;
        a = &jam_ev[jam_xc[j]];
        b = &jam_ev[jam_xn[j]];
        if (jam_T >= b->t || jam_T < a->t)
            continue;
        span = b->t - a->t;
        f = (jam_T - a->t) * 256u / span;
        xy_live[j].x = (uint8_t)(((a->a & 0x7Fu) * (256u - f) + (b->a & 0x7Fu) * f) >> 8);
        xy_live[j].y = (uint8_t)(((a->b & 0x7Fu) * (256u - f) + (b->b & 0x7Fu) * f) >> 8);
    }
}
static uint32_t jam_seek(uint32_t t)                    /* the first move of the lane after t */
{
    uint32_t i = 0;
    while (i < jam_n && jam_ev[i].t <= t)
        i++;
    return i;
}
static void jam_begin(void)
{
    jam_live = 1;
    jam_loop = 0;
    jam_prev = -1;
    jam_rd = 0;
    jam_T = 0;
    jam_T_ok = 0;
    jam_fresh = 1;
    jam_rs = 0;
    jam_xn[0] = jam_xn[1] = -1;
}
static uint32_t jam_keep(void);
static uint32_t jam_moves(const jam_ev_t *L, uint32_t n);
static void jam_end(void)
{
    jam_release();
    jam_rs_back();
    jam_take_close(jam_T);
    if (jam_armed && !jam_fresh && jam_tn && !web_headless)
        (void)jam_keep();
    jam_live = 0;
    jam_T_ok = 0;
    jam_user_xy = 0;
}
static void jam_tick(void)                              /* ISR (seq.c, every block, after LEAD's) */
{
    int32_t pos;
    if (!song.playing) {
        if (jam_live)
            jam_end();
        return;
    }
    if (!jam_live)
        jam_begin();
    if (seq_counting() || (pos = jam_pos()) < 0)
        return;
    if (jam_prev >= 0 && pos < jam_prev)
        jam_loop++;
    jam_prev = pos;
    if ((jam_loop << JAM_POSB) >= JAM_TMAX) {           /* (past 8192 loops: neither kept nor played) */
        jam_T_ok = 0;
        return;
    }
    jam_T = jam_loop << JAM_POSB | (uint32_t)pos;
    jam_T_ok = 1;
    while (jam_rd < jam_n && jam_ev[jam_rd].t <= jam_T) {
        if (!jam_muted)
            jam_fire(jam_rd);
        jam_rd++;
    }
    if (!jam_muted)
        jam_glide();
}

/* ---- KEEP THAT: the take into the lane */
static void jam_snap(void)
{
    memcpy(jam_uev, jam_ev, jam_n * sizeof jam_ev[0]);
    jam_un = jam_n;
    jam_uok = jam_ulast = 1;
    lead_ulast = 0;
    bank_ulast = 0;
    gen_ok = 0;
}
static void jam_lane_changed(void)                      /* (the lane is new under a PLAY: from here on) */
{
    if (jam_live) {
        jam_release();
        jam_rd = jam_T_ok ? jam_seek(jam_T) : 0u;
    }
    jam_dirty = 1;
}
static uint32_t jam_keep(void)
{
    static uint32_t drop[7][4];
    static jam_ev_t rsv[64];
    uint32_t i, o = 0, a = 0, b = 0, nr = 0, c, n, moves = 0;
    if (jam_live && jam_T_ok)
        jam_take_close(jam_T);
    else if (jam_tn)
        jam_take_close(jam_tk[jam_tn - 1u].t);
    if (!jam_tn)
        return 0;
    jam_snap();
    memset(drop, 0, sizeof drop);
    for (c = 0; c < 256u && nr < 64u; c++) {            /* a value the take set: the lane's own after its last move */
        int32_t q = -1;
        if (!jam_touched(c) || !jam_cont(c))
            continue;
        for (i = 0; i < jam_n && jam_ev[i].t <= jam_last[c]; i++)
            if (jam_chan(jam_ev[i].k) == c)
                q = (int32_t)i;
        if (q >= 0 && jam_last[c] + 1u < JAM_TMAX) {
            rsv[nr] = jam_ev[q];
            rsv[nr].t = jam_last[c] + 1u;
            nr++;
        }
    }
    for (i = 0; i < jam_n; i++) {                       /* the lane, less what the take replaces */
        const jam_ev_t *e = &jam_ev[i];
        c = jam_chan(e->k);
        if (jam_touched(c)) {
            int in = e->t >= jam_first[c] && e->t <= jam_last[c];
            if (jam_cont(c)) {
                if (in)
                    continue;
            } else {
                uint32_t d = jam_di(e->k);
                if (e->b && in) {
                    b128s(drop[d], e->a, 1);
                    continue;
                }
                if (!e->b && b128(drop[d], e->a)) {
                    b128s(drop[d], e->a, 0);
                    continue;
                }
            }
        }
        jam_tmp[o++] = *e;
    }
    moves = jam_moves(jam_tk, jam_tn);
    n = 0;                                              /* the two in time order (the lane's first at a time) */
    while ((a < o || b < jam_tn) && n < JAM_MAX) {
        if (b >= jam_tn || (a < o && jam_tmp[a].t <= jam_tk[b].t))
            jam_ev[n++] = jam_tmp[a++];
        else
            jam_ev[n++] = jam_tk[b++];
    }
    for (i = 0; i < nr && n < JAM_MAX; i++) {           /* and the values back, each after what is at its time */
        uint32_t at;
        jam_n = n;
        at = jam_seek(rsv[i].t);
        memmove(&jam_ev[at + 1u], &jam_ev[at], (n - at) * sizeof jam_ev[0]);
        jam_ev[at] = rsv[i];
        n++;
    }
    jam_n = n;
    jam_take_reset();
    jam_fresh = 1;
    jam_kept_n = moves;
    jam_lane_changed();
    return moves ? moves : 1u;
}
static void jam_clear(void)                             /* main: CLEAR (undoable) */
{
    jam_snap();
    jam_n = 0;
    jam_lane_changed();
}
static void jam_clear_all(void)                         /* main: a new song */
{
    jam_release();
    jam_rs = 0;
    jam_n = 0;
    jam_take_reset();
    jam_fresh = 1;
    jam_uok = jam_ulast = 0;
    jam_rd = 0;
    jam_dirty = 1;
}
static int jam_undo(void)                               /* main: UNDO when the last undoable thing was a KEEP / CLEAR; again: redo */
{
    uint32_t n = jam_n;
    if (!jam_uok || !jam_ulast)
        return 0;
    memcpy(jam_tmp, jam_ev, n * sizeof jam_ev[0]);
    memcpy(jam_ev, jam_uev, jam_un * sizeof jam_ev[0]);
    jam_n = jam_un;
    memcpy(jam_uev, jam_tmp, n * sizeof jam_ev[0]);
    jam_un = n;
    jam_lane_changed();
    return 1;
}
static uint32_t jam_moves(const jam_ev_t *L, uint32_t n)   /* moves in a list (notes and keys by their starts) */
{
    uint32_t i, m = 0, lt = ~0u, lk = 0;
    for (i = 0; i < n; i++) {
        if ((L[i].k >> 4) > JK_FX)
            m++;
        else if (L[i].b && (L[i].t != lt || L[i].k != lk)) {   /* (a chord's notes together: one move) */
            m++;
            lt = L[i].t;
            lk = L[i].k;
        }
    }
    return m;
}
static uint32_t jam_loops(void) { return jam_n ? (jam_ev[jam_n - 1u].t >> JAM_POSB) + 1u : 0u; }   /* the lane's length */

/* ---- kept: the objects */
static uint8_t jam_buf[JAM_NOBJ * ST_PAYLOAD_MAX];
static uint32_t jam_pack(void)
{
    uint32_t i, o = JAM_HDR;
    uint8_t *b = jam_buf;
    b[0] = (uint8_t)JAM_MAGIC; b[1] = (uint8_t)(JAM_MAGIC >> 8); b[2] = (uint8_t)(JAM_MAGIC >> 16); b[3] = (uint8_t)(JAM_MAGIC >> 24);
    b[4] = 1;                                           /* the version */
    b[5] = jam_muted;
    b[6] = (uint8_t)jam_n;
    b[7] = (uint8_t)(jam_n >> 8);
    for (i = 0; i < jam_n; i++, o += JAM_EVB) {
        b[o] = (uint8_t)jam_ev[i].t;
        b[o + 1u] = (uint8_t)(jam_ev[i].t >> 8);
        b[o + 2u] = (uint8_t)(jam_ev[i].t >> 16);
        b[o + 3u] = jam_ev[i].k;
        b[o + 4u] = jam_ev[i].a;
        b[o + 5u] = jam_ev[i].b;
    }
    return o;
}
static uint32_t jam_objs(void) { return (JAM_HDR + jam_n * JAM_EVB + ST_PAYLOAD_MAX - 1u) / ST_PAYLOAD_MAX; }   /* in use */
static void jam_save(void)
{
    uint32_t len = jam_pack(), i;
    for (i = 0; i * ST_PAYLOAD_MAX < len; i++) {
        uint32_t m = len - i * ST_PAYLOAD_MAX;
        (void)st_save(OBJ_JAM0 + i, jam_buf + i * ST_PAYLOAD_MAX, m < ST_PAYLOAD_MAX ? m : ST_PAYLOAD_MAX);
    }
}
static int jam_unpack(uint32_t len)
{
    const uint8_t *b = jam_buf;
    uint32_t i, n, o = JAM_HDR;
    if (len < JAM_HDR || (b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24) != JAM_MAGIC || b[4] != 1u)
        return 0;
    n = b[6] | (uint32_t)b[7] << 8;
    if (n > JAM_MAX || JAM_HDR + n * JAM_EVB > len)
        return 0;
    for (i = 0; i < n; i++, o += JAM_EVB) {
        jam_ev[i].t = b[o] | (uint32_t)b[o + 1u] << 8 | (uint32_t)b[o + 2u] << 16;
        jam_ev[i].k = b[o + 3u];
        jam_ev[i].a = b[o + 4u];
        jam_ev[i].b = b[o + 5u];
        jam_ev[i].r = 0;
        if ((jam_ev[i].k >> 4) >= JK_N || (i && jam_ev[i].t < jam_ev[i - 1u].t))
            return 0;
    }
    jam_n = n;
    jam_muted = b[5] & 1u;
    return 1;
}
static void jam_boot(void)                              /* main, at power-on: the lane the flash holds */
{
    uint32_t len = 0, need = 1, i;
    jam_n = 0;
    jam_muted = 0;
    for (i = 0; i < need && i < JAM_NOBJ; i++) {
        int32_t m = st_load(OBJ_JAM0 + i, jam_buf + i * ST_PAYLOAD_MAX, ST_PAYLOAD_MAX);
        if (m <= 0)
            break;
        len = i * ST_PAYLOAD_MAX + (uint32_t)m;
        if (!i) {
            uint32_t n = m >= (int32_t)JAM_HDR ? (jam_buf[6] | (uint32_t)jam_buf[7] << 8) : 0u;
            need = (JAM_HDR + n * JAM_EVB + ST_PAYLOAD_MAX - 1u) / ST_PAYLOAD_MAX;
        }
        if ((uint32_t)m < ST_PAYLOAD_MAX)
            break;
    }
    if (!jam_unpack(len))
        jam_n = 0;
    jam_take_reset();
    jam_fresh = 1;
    jam_uok = jam_ulast = 0;
    jam_dirty = 0;
}
static void jam_poll(void)                              /* main, a frame: saved 0.8 s after it changed */
{
    if (!jam_dirty) {
        jam_dirty_ms = fm1_ms;
        return;
    }
    if (fm1_ms - jam_dirty_ms < 800u)
        return;
    jam_dirty = 0;
    jam_save();
}
#endif
#endif
