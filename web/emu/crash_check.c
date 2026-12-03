/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* A stress run of the web build, natively, under the sanitizers (Ed, Dec 3 2026: the page froze after a session of
 * user-sample chops on SYNTH 1 and SYNTH 3, POLISH, an analog VAPOR, a JAM of the FX kept with JAM REC, a recording;
 * then it froze again at every start). In WebAssembly a division by zero, a float out of an integer's range, or a
 * read past memory stops the audio worklet for good: here they are reported with their line.
 *   cc -g -O1 -fsanitize=address,undefined -fsanitize=float-cast-overflow,integer-divide-by-zero -w -Ibuild/gen \
 *      -Ifirmware/src -o build/emu/crash_check web/emu/crash_check.c -lm
 *   build/emu/crash_check SEED [NOR_OUT | -NOR_IN] */
#include "felucca_web.c"

static uint32_t rs = 1;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static void render(double ms)
{
    uint32_t n = (uint32_t)(ms * 44.1 + 0.5), k;
    for (k = 0; k < n; k += 128u)
        web_render(n - k < 128u ? n - k : 128u);
}
static void tap(uint32_t b) { web_buttons(1u << b); render(80); web_buttons(0); render(120); }
static void sample(uint32_t k, uint32_t secs, uint32_t slices)   /* random ADPCM: a whole and its chops */
{
    uint32_t n = secs * 22050u, bytes = (n + 1u) / 2u, i, off = (bytes + 1u) & ~1u, per = n / slices;
    uint8_t *d = web_spk_data(k);
    uint32_t *m = web_spk_meta();
    for (i = 0; i < bytes + slices * ((per + 1u) / 2u + 2u) && i < SPK_CAP; i++)
        d[i] = (uint8_t)rnd();
    m[0] = n; m[1] = 60 * 16; m[2] = slices; m[3] = 0;
    for (i = 0; i < slices; i++) {
        m[4 + 2 * i] = off;
        m[5 + 2 * i] = per;
        off += ((per + 1u) / 2u + 1u) & ~1u;
    }
    strcpy(web_spk_name(), k ? "CRATE" : "KMART");
    if (web_spk_commit(k))
        printf("commit %u refused\n", k);
}

int main(int argc, char **argv)
{
    uint32_t i, j, seed = argc > 1 ? (uint32_t)atoi(argv[1]) : 1u;
    const char *nf = argc > 2 ? argv[2] : 0;
    rs = seed * 2654435761u + 1u;
    web_nor_erase();
    if (nf && nf[0] == '-') {                         /* a start from the flash a run left (the page's reload) */
        FILE *f = fopen(nf + 1, "rb");
        if (!f || fread(web_nor(), 1, web_nor_size(), f) != web_nor_size())
            return 2;
        fclose(f);
    }
    web_seed(seed);
    web_boot();
    render(800);
    sample(0, 8 + rnd() % 20, 8 + rnd() % 17);
    sample(1, 2 + rnd() % 6, 8 + rnd() % 17);
    if (!(nf && nf[0] == '-')) {
        web_new_song(1);
        render(300);
        web_track(2); web_spk_use(0, 1); render(50);   /* SYNTH 1 (index 2? the page's FEED order: see web_track) */
        web_track(1); web_spk_use(0, 1); render(50);
        web_track(3); web_spk_use(1, 1); render(50);
        for (i = 0; i < PO_N; i++)
            web_polish(i, (int32_t)(rnd() % (uint32_t)(POL_MAX[i] + 1)));
        web_polish(PO_CON, 1); web_polish(PO_EON, 1); web_polish(PO_XON, 1); web_polish(PO_SON, 1);
        web_vapor_kind(1u + rnd() % 4u);
        for (i = 0; i < 4u; i++)
            web_vapor(i, rnd() % 128u);
        web_vapor_md(rnd() % 4u, rnd() % 4u, rnd() % 4u, rnd() % 4u);
        web_vapor_opt(rnd() % 2u, rnd() % 2u);
        web_vapor_eq(rnd() % 25u, rnd() % 25u);
        web_jam_rec(1);
    }
    tap(B_PLAY);
    for (j = 0; j < 3u; j++) {                        /* three passes of jamming: FX keys, the pads, the mixer */
        web_fx_mode(1, 1);
        for (i = 0; i < 600u; i++) {
            uint32_t r = rnd();
            switch (r % 7u) {
            case 0: web_keys(1u << (rnd() % 12u) | (rnd() & 1u ? 1u << (rnd() % 12u) : 0u)); break;
            case 1: web_keys(0); break;
            case 2: web_xy(rnd() & 1u, rnd() % 128u, rnd() % 128u, 1, rnd() % NTRK); break;
            case 3: web_xy(rnd() & 1u, 64, 64, 0, rnd() % NTRK); break;
            case 4: web_level(rnd() % (NTRK + 1u), rnd() % 128u); break;
            case 5: web_chop_fx(rnd() % 2u, rnd() % 8u, (int32_t)(rnd() % 128u)); break;
            default: web_chop_pad(48u + rnd() % 24u, rnd() & 1u ? 100u : 0u); break;
            }
            render(20 + rnd() % 60u);
        }
        web_keys(0); web_xy(0, 64, 64, 0, 0); web_xy(1, 64, 64, 0, 0);
        web_fx_mode(0, 0);
        tap(B_PLAY);                                  /* stop: JAM REC keeps the take */
        render(500);
        printf("pass %u: jam %u moves\n", j, web_jam_n());
        tap(B_PLAY);
    }
    render(20000);                                    /* the lane played back */
    tap(B_PLAY);
    web_save_now();
    render(500);
    if (nf && nf[0] != '-') {
        FILE *f = fopen(nf, "wb");
        fwrite(web_nor(), 1, web_nor_size(), f);
        fclose(f);
    }
    printf("ok, seed %u\n", seed);
    return 0;
}
