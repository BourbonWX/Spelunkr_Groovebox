/* SPDX-License-Identifier: GPL-3.0-only
 * Spelunkr Lofi Suite: the Web App's own POLISH and VAPOR (DIGITAL VAPOR, BOURBY'S FOSTEX X-28) on a WAV file, for the
 * Reaper script beside it (Ed, Nov 28 2026: "takes the selected audio clip and dumps a new audio file into a new track
 * ... let's add Polish to it as well! We're making a whole ass Lofi Mastering Suite"). The engine is felucca_web.c
 * itself, built for the desktop: the same code as the site, so the same sound, sample for sample. The file goes in
 * where the device's output would (web_feed), through POLISH, then the tape, as the site's chain is.
 *
 *   spelunkr-lofi IN.wav OUT.wav [options]
 *   --tape clean|real|slow|slower  clean: DIGITAL VAPOR's knobs (or none: POLISH alone); real: the X-28 at the
 *                                speed it recorded (its tone, no slowing); slow / slower: the X-28
 *   --lo N --hi N                X-28 EQ, 0..20 half-hour steps (10 = 12 o'clock)
 *   --trim DB                    0..18 dB into the tape        --nr 0|1   BOLBY NR (1)
 *   --slowed N --wow N --vinyl N --crush N                     DIGITAL VAPOR, 0..127 (tape clean)
 *   --eq-low DB --eq-mid DB --eq-high DB  -12..12              --eq-mid-at 250|700|1500|3500
 *   --excite air|shine|warm|bass  --excite-amt N 0..127
 *   --level auto|asis            auto (default): the clip brought to the site's level for the tape, then back
 *   --seed N                     the hiss's and crackle's dice (none: as the site after its boot)
 * Any rate in (16/24/32-bit PCM, 32-bit float, mono or stereo); out: 32-bit float stereo at 44.1 kHz, the engine's */
#include "../web/emu/felucca_web.c"

static int fail(const char *m, const char *a) { fprintf(stderr, "spelunkr-lofi: %s%s\n", m, a ? a : ""); return 1; }
static uint32_t rd16(const unsigned char *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* a WAV's samples as stereo float frames (a mono file twice) */
static float *wav_read(const char *path, uint32_t *frames, uint32_t *rate)
{
    FILE *f = fopen(path, "rb");
    unsigned char h[12], ch[8], fmt[40];
    uint32_t fmt_tag = 0, nch = 0, bits = 0, n, i, c, got_fmt = 0;
    float *out = NULL;
    if (!f)
        return NULL;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4))
        goto done;
    while (fread(ch, 1, 8, f) == 8) {
        uint32_t len = rd32(ch + 4);
        if (!memcmp(ch, "fmt ", 4)) {
            if (len < 16 || fread(fmt, 1, len < 40 ? len : 40, f) != (len < 40 ? len : 40))
                goto done;
            if (len > 40)
                fseek(f, (long)(len - 40), SEEK_CUR);
            fmt_tag = rd16(fmt);
            nch = rd16(fmt + 2);
            *rate = rd32(fmt + 4);
            bits = rd16(fmt + 14);
            if (fmt_tag == 0xFFFEu && len >= 26)       /* WAVE_FORMAT_EXTENSIBLE: the subformat's tag */
                fmt_tag = rd16(fmt + 24);
            got_fmt = 1;
        } else if (!memcmp(ch, "data", 4) && got_fmt) {
            uint32_t bps = bits / 8u, fs = bps * nch;
            unsigned char *raw;
            if (!nch || !fs || !(fmt_tag == 1u || (fmt_tag == 3u && bits == 32u)) || (fmt_tag == 1u && bits != 16u && bits != 24u && bits != 32u))
                goto done;
            n = len / fs;
            if (!(raw = malloc((size_t)n * fs)) || !(out = malloc((size_t)n * 2 * sizeof *out)))
                goto done;
            n = (uint32_t)(fread(raw, 1, (size_t)n * fs, f) / fs);
            for (i = 0; i < n; i++)
                for (c = 0; c < 2u; c++) {
                    const unsigned char *p = raw + (size_t)i * fs + (size_t)(c < nch ? c : 0) * bps;
                    float v;
                    if (fmt_tag == 3u) {
                        uint32_t u = rd32(p);
                        memcpy(&v, &u, 4);
                    } else if (bits == 16u)
                        v = (int16_t)rd16(p) / 32768.0f;
                    else if (bits == 24u)
                        v = (int32_t)((uint32_t)(p[0] << 8 | p[1] << 16 | (uint32_t)p[2] << 24)) / 2147483648.0f;
                    else
                        v = (int32_t)rd32(p) / 2147483648.0f;
                    out[2u * i + c] = v;
                }
            free(raw);
            *frames = n;
            break;
        } else
            fseek(f, (long)(len + (len & 1u)), SEEK_CUR);
    }
done:
    fclose(f);
    return out;
}

static int wav_write(const char *path, const float *s, uint32_t frames, uint32_t rate)
{
    FILE *f = fopen(path, "wb");
    unsigned char h[44];
    uint32_t data = frames * 8u, i;
    if (!f)
        return 0;
#define W32(o, v) (h[o] = (unsigned char)(v), h[o + 1] = (unsigned char)((v) >> 8), h[o + 2] = (unsigned char)((v) >> 16), h[o + 3] = (unsigned char)((v) >> 24))
    memcpy(h, "RIFF", 4); W32(4, 36u + data); memcpy(h + 8, "WAVEfmt ", 8); W32(16, 16u);
    h[20] = 3; h[21] = 0; h[22] = 2; h[23] = 0;                     /* IEEE float, stereo */
    W32(24, rate); W32(28, rate * 8u); h[32] = 8; h[33] = 0; h[34] = 32; h[35] = 0;
    memcpy(h + 36, "data", 4); W32(40, data);
    fwrite(h, 1, 44, f);
    for (i = 0; i < frames * 2u; i++) {
        uint32_t u;
        memcpy(&u, &s[i], 4);
        unsigned char b[4] = {(unsigned char)u, (unsigned char)(u >> 8), (unsigned char)(u >> 16), (unsigned char)(u >> 24)};
        fwrite(b, 1, 4, f);
    }
    return fclose(f) == 0;
}

/* to 44.1 kHz: a windowed sinc (32 taps a side, Blackman), its cutoff at the lower Nyquist */
static float *resample(const float *in, uint32_t n, uint32_t from, uint32_t to, uint32_t *out_n)
{
    double ratio = (double)to / from, fc = ratio < 1.0 ? ratio : 1.0;
    uint32_t m = (uint32_t)((double)n * ratio), i;
    float *out = malloc((size_t)m * 2 * sizeof *out);
    const int T = 32;
    if (!out)
        return NULL;
    for (i = 0; i < m; i++) {
        double t = i / ratio, acc[2] = {0, 0}, wsum = 0;
        long c0 = (long)floor(t), k;
        for (k = c0 - T + 1; k <= c0 + T; k++) {
            double x = t - (double)k, w, s;
            if (k < 0 || k >= (long)n)
                continue;
            w = 0.42 + 0.5 * cos(M_PI * x / T) + 0.08 * cos(2 * M_PI * x / T);
            s = fabs(x) < 1e-9 ? fc : sin(M_PI * fc * x) / (M_PI * x);
            acc[0] += in[2 * k] * s * w;
            acc[1] += in[2 * k + 1] * s * w;
            wsum += s * w;
        }
        out[2u * i] = (float)(wsum ? acc[0] / wsum * fc / fc : 0);
        out[2u * i + 1] = (float)(wsum ? acc[1] / wsum : 0);
    }
    *out_n = m;
    return out;
}

/* a clip's loudness: the rms (dBFS) of its loud parts, 50 ms windows within 20 dB of the loudest's median, so quiet
 * intros and gaps don't count. The site's own mixes go onto the tape at about -27 dBFS (Mare Seis, the bounce: -27.0),
 * and TRIM's dB were measured from there: a mastered file is 10..15 dB hotter, so it's brought down to that first and
 * back up after (Ed, Nov 28: an already loud take at +12 TRIM hit the tape ~+26 dB, "almost impossible to listen to") */
#define LOFI_REF_DB (-27.0)
static double loud_db(const float *s, uint32_t frames)
{
    uint32_t w = FS / 20u, nw = frames / w, i, j, k = 0;
    double *r, med, sum = 0;
    if (!nw)
        nw = 1, w = frames;
    if (!(r = malloc(nw * sizeof *r)))
        return LOFI_REF_DB;
    for (i = 0; i < nw; i++) {
        double e = 0;
        for (j = 0; j < w && (i * w + j) < frames; j++) {
            double m = 0.5 * (s[2u * (i * w + j)] + s[2u * (i * w + j) + 1]);
            e += m * m;
        }
        r[i] = 10.0 * log10(e / w + 1e-20);
    }
    {   /* the loud windows: within 20 dB of the 90th percentile */
        double *c = malloc(nw * sizeof *c), p90;
        if (!c) { free(r); return LOFI_REF_DB; }
        memcpy(c, r, nw * sizeof *c);
        for (i = 1; i < nw; i++)                          /* (insertion sort: a few thousand windows) */
            for (j = i; j > 0 && c[j - 1] > c[j]; j--) { double t = c[j]; c[j] = c[j - 1]; c[j - 1] = t; }
        p90 = c[(uint32_t)(nw * 0.9)];
        med = p90 - 20.0;
        free(c);
    }
    for (i = 0; i < nw; i++)
        if (r[i] >= med) { sum += pow(10.0, r[i] / 10.0); k++; }
    free(r);
    return k ? 10.0 * log10(sum / k) : LOFI_REF_DB;
}

static const char *arg(int argc, char **argv, const char *name)
{
    int i;
    for (i = 3; i + 1 < argc; i++)
        if (!strcmp(argv[i], name))
            return argv[i + 1];
    return NULL;
}
static long num(int argc, char **argv, const char *name, long def)
{
    const char *a = arg(argc, argv, name);
    return a ? strtol(a, NULL, 10) : def;
}

int main(int argc, char **argv)
{
    uint32_t frames = 0, rate = 0, fed = 0, start, n_out = 0, cap, tail = 0, kind = 0, k;
    double in_db, pre;
    float *src, *out;
    const char *tape, *ex;
    long mid;
    if (argc < 3)
        return fail("usage: spelunkr-lofi IN.wav OUT.wav [options] (see the source's head)", NULL);
    if (!(src = wav_read(argv[1], &frames, &rate)) || !frames)
        return fail("can't read a WAV (16/24/32-bit PCM or 32-bit float) from ", argv[1]);
    if (rate != (uint32_t)FS) {
        uint32_t m;
        float *r = resample(src, frames, rate, FS, &m);
        if (!r)
            return fail("out of memory", NULL);
        free(src);
        src = r;
        frames = m;
    }
    in_db = loud_db(src, frames);
    pre = strcmp(arg(argc, argv, "--level") ? arg(argc, argv, "--level") : "auto", "asis") ? pow(10.0, (LOFI_REF_DB - in_db) / 20.0) : 1.0;
    for (k = 0; k < frames * 2u; k++)
        src[k] = (float)(src[k] * pre);
    web_nor_erase();
    web_seed(1);
    web_boot();
    for (k = 0; k < 200u; k++)                                  /* (the boot settled, as the page's start) */
        web_render(128);
    if (arg(argc, argv, "--seed"))                              /* (none: the site's own dice, as after its boot) */
        vap_rng = (uint32_t)num(argc, argv, "--seed", 1) * 0x9E3779B1u + 0x5EED1u;
    tape = arg(argc, argv, "--tape");
    kind = !tape || !strcmp(tape, "clean") ? 0u : !strcmp(tape, "slower") ? 2u : !strcmp(tape, "real") ? 4u : 1u;
    if (kind) {
        web_vapor_kind(kind);
        web_vapor_eq((uint32_t)num(argc, argv, "--lo", 10), (uint32_t)num(argc, argv, "--hi", 10));
        web_vapor_trim((uint32_t)num(argc, argv, "--trim", 12));
        web_vapor_nr((uint32_t)num(argc, argv, "--nr", 1));
    } else {
        web_vapor(0, (uint32_t)num(argc, argv, "--slowed", 0));
        web_vapor(1, (uint32_t)num(argc, argv, "--wow", 0));
        web_vapor(2, (uint32_t)num(argc, argv, "--vinyl", 0));
        web_vapor(3, (uint32_t)num(argc, argv, "--crush", 0));
    }
    if (arg(argc, argv, "--eq-low") || arg(argc, argv, "--eq-mid") || arg(argc, argv, "--eq-high")) {
        web_polish(PO_EON, 1);
        web_polish(PO_ELO, (int32_t)num(argc, argv, "--eq-low", 0));
        web_polish(PO_EMID, (int32_t)num(argc, argv, "--eq-mid", 0));
        web_polish(PO_EHI, (int32_t)num(argc, argv, "--eq-high", 0));
        mid = num(argc, argv, "--eq-mid-at", 700);
        web_polish(PO_EMF, mid <= 250 ? 0 : mid <= 700 ? 1 : mid <= 1500 ? 2 : 3);
    }
    if ((ex = arg(argc, argv, "--excite"))) {
        web_polish(PO_XON, 1);
        web_polish(PO_XMODE, !strcmp(ex, "shine") ? 1 : !strcmp(ex, "warm") ? 2 : !strcmp(ex, "bass") ? 3 : 0);
        web_polish(PO_XAMT, (int32_t)num(argc, argv, "--excite-amt", 48));
    }
    ring_r = ring_w;                                            /* (the boot's frames gone: the file starts the ring) */
    start = ring_r;
    cap = (uint32_t)(frames / 0.5) + FS * 2u;                   /* (half speed at the slowest, and a tail) */
    if (!(out = malloc((size_t)cap * 2 * sizeof *out)))
        return fail("out of memory", NULL);
    while (n_out + 128u <= cap) {
        while (fed < frames && ring_w - ring_r < RING - 1100u) {
            uint32_t m = frames - fed < 1024u ? frames - fed : 1024u;
            memcpy(web_feed_buf(), src + 2u * fed, (size_t)m * 2 * sizeof(float));
            fed += web_feed(m);
        }
        web_render(128);
        for (k = 0; k < 128u; k++) {
            out[2u * (n_out + k)] = out_l[k];
            out[2u * (n_out + k) + 1] = out_r[k];
        }
        n_out += 128u;
        if (fed == frames && ring_r - start >= frames && (tail += 128u) >= FS / 4u)   /* (all of it played, a breath after) */
            break;
    }
    if (pre != 1.0) {                                           /* (back as loud as it came in, its peaks under -0.3 dB) */
        double post = pow(10.0, (in_db - loud_db(out, n_out)) / 20.0), pk = 0;
        for (k = 0; k < n_out * 2u; k++)
            pk = fabs(out[k]) > pk ? fabs(out[k]) : pk;
        if (pk * post > 0.966)
            post = 0.966 / pk;
        for (k = 0; k < n_out * 2u; k++)
            out[k] = (float)(out[k] * post);
    }
    if (!wav_write(argv[2], out, n_out, FS))
        return fail("can't write ", argv[2]);
    printf("spelunkr-lofi: %s -> %s (%.2f s)\n", argv[1], argv[2], n_out / (double)FS);
    return 0;
}
