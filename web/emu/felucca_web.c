/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * The design (the device clock driven by the audio the worklet asks for, the exports below, the saved
 * flash handed back before boot) follows X0X's browser build, web/emu/x0x_web.c of charlesvestal/fm1-x0x
 * (GPL-3.0), a Felucca fork. */
/* Felucca in the browser: the firmware's sources, as the host tests build them (tests/hostsim.c: libc,
 * engines, voices, FX, sequencer; then the UI, main.c, storage and projects, in src/felucca.c's order),
 * compiled to WebAssembly and run in an AudioWorklet against a simulated FM-1:
 *   - the device clock: TIMER4 ticks (24 MHz) and fm1_ms advance with the audio the worklet asks for; the
 *     audio ISR (audio.c fm1_alnk0_irq, the real one) renders each I2S half (HALF_FRAMES) as the DMA would
 *     ask for it, and the main loop (main.c's, below in web_frame) runs every 15 ms, with ui_input on every
 *     millisecond in between as main.c's wait loop calls it;
 *   - the panel: buttons and encoders by their printed labels (panel.c's table maps them to the matrix),
 *     the keys as fm1_in.notes, the LEDs read back from fm1_led / fm1_led_dim through the key matrix;
 *   - the screen: lcd_fill / lcd_blit into a 240 x 240 RGB565 frame (the panel's byte order);
 *   - the flash: a 1 MiB NOR image behind storage.c's hooks (settings, projects, user presets, the user
 *     sample slots read through it as XIP); the page keeps its storage sectors and gives them back at boot.
 * Not here: USB (MIDI, audio, the editor, updates), TRS MIDI, the serial console, the battery (full), the
 * crash / UBOOT paths. Nothing of the firmware changes for this file.
 *   web/emu/build.sh  ->  build/emu/{felucca.wasm, worklet.js, index.html} */
#include <stdint.h>

#define FELUCCA_WEB 1
#define SPK_USER 8                       /* the user samples (core.h): the page's SAMPLES panel */
#include <stdarg.h>
#include <stdio.h>
static unsigned char web_solo;           /* the page's SOLO buttons (ui_layer.c WEB_SOLO): FEEDs by index */
static unsigned char web_pad;            /* the page's FX PAD held (ui_input.c WEB_PAD) */
#define WEB_SOLO web_solo
#define WEB_PAD web_pad
static unsigned char web_pad_k;          /* the track the page's pads are on (Ed, Nov 22: a locked pad stays on its track) */
#define WEB_PAD_TRK web_pad_k
static uint32_t web_fx_keys;           /* (Nov 25) 1: FX tapped locks the FX keys open (JAM PADS, the box: ui_layer.c layer_tap);
                                         * 0: FX opens the effects pages, as on the FM-1 (web_fx_mode) */
#define WEB_FX_LOCK web_fx_keys
#define WEB_FX_NODTAP (!web_fx_keys)          /* (EFFECTS: two quick taps are two pages, not the FX keys locked) */
static unsigned char web_rec_ask;        /* REC tapped while stopped: the page asks about the metronome (web_rec_go) */
#define WEB_REC_ASK web_rec_ask
static int16_t web_route_was = -1;     /* the song's ROUT before a keyboard's note set it to SEL (web_midi) */
static unsigned char web_midi_sel = 1;   /* a MIDI keyboard plays the picked track (ROUT SEL), whatever its channel; 0:
                                         * the song's own ROUT (by channel: CH1-4 ..), the page's MIDI choice */
static unsigned char web_click_held, web_click_mode, web_cin_bars, web_rec_ran;   /* (ui.c rp_apply: over the settings) */
#define WEB_CLICK_HELD web_click_held
#define WEB_CLICK_MODE web_click_mode
#define WEB_CIN_BARS web_cin_bars
/* the knobs' cards as the screen drew them this frame (ui_draw.c draw_column: WEB_CARD), kept per frame */
static struct { char label[16], val[16], unit[8]; int ratio; } web_card[4], web_card_now[4];
static unsigned web_cards_seen, web_cards_shown;
static void web_card_put(unsigned c, const char *l, const char *v, const char *u, int r)
{
    if (c >= 4u)
        return;
    snprintf(web_card[c].label, sizeof web_card[c].label, "%s", l);
    snprintf(web_card[c].val, sizeof web_card[c].val, "%s", v);
    snprintf(web_card[c].unit, sizeof web_card[c].unit, "%s", u);
    web_card[c].ratio = r;
    web_cards_seen |= 1u << c;
}
#define WEB_CARD(c, label, val, unit, ratio) web_card_put((c), (label), (val), (unit), (ratio))
static void web_pol_comp(uint32_t k, uint32_t part, int32_t *b, int32_t *d, uint32_t n);   /* POLISH's compressor (below) */
static uint32_t web_pol_part(uint32_t k, uint32_t s0, uint32_t kit);
static void web_pol_track(uint32_t k, int32_t *b, int32_t *d, uint32_t n);
#define POLISH_TRACK(k, b, d, n) web_pol_track((k), (b), (d), (n))
static uint8_t jam_ulast;                             /* JAM (jam.c): the last undoable thing was a KEEP / CLEAR of the lane */
static void jam_note(uint32_t k, uint32_t note, uint32_t vel);
static void jam_fx(uint32_t key, uint32_t down);
static void jam_lead(uint32_t note, uint32_t on);
static void jam_tick(void);
static void jam_boot(void);
static void jam_poll(void);
#define JAM_NOTE(k, n, v) jam_note((k), (n), (v))
#define JAM_FX(k, d) jam_fx((k), (d))
#define JAM_TICK() jam_tick()
#define JAM_UNDO_GONE() (jam_ulast = 0)
#define POLISH_VOICE_ON(t, v) web_pol_part((uint32_t)((t) - trk), (uint32_t)(v)->s[0], (uint32_t)ENG_KIT((t)->engine % NENGINES))
#define POLISH_VOICE(t, v, b, n) web_pol_comp((uint32_t)((t) - trk), web_pol_part((uint32_t)((t) - trk), (uint32_t)(v)->s[0], 1u), (b), 0, (n))
#ifndef FELUCCA_CDC
#define FELUCCA_CDC 1                    /* as src/felucca.c: MENU > USB SERIAL is there (nothing behind it) */
#endif
#define FELUCCA_FLASH 1
#define FELUCCA_OTA 0
#define FELUCCA_UAC 0
#define FELUCCA_UART 0
#ifndef FELUCCA_VERSION
#define FELUCCA_VERSION "WEB"
#endif

static uint8_t nor[0x100000];            /* the SPI NOR (erased: 0xFF) */
#define SMP_USER_XIP(k) ((const uint8_t *)nor + SMP_USER_BASE + (k) * SMP_USER_SIZE)   /* eng_sample.c */
/* EXPORT MIDI (Ed, Dec 3 2026: "tackle 2, then 1"): the notes the music plays, caught where every one goes (voice.c
 * trk_note_on / trk_note_off: the tracks, sequenced, JAM's, a ratchet's; phantom.c ph_key_on / ph_key_off: LEAD), each
 * at the device's own sample (audio.c: + CTL a block, VAPOR's slowing not in it), from the sequencer's start (seq.c
 * seq_start: ncap_t0). The page's worker (midifile.js) renders a copy of the device and makes the file from them.
 * ncap[i]: {time, track (NTRK: LEAD) | note << 8 | velocity << 16 (0: off)} */
#define NCAP 65536u
static uint32_t ncap[NCAP][2], ncap_n, ncap_t, ncap_t0;
static uint8_t ncap_on, ncap_go;
static void ncap_note(uint32_t k, uint32_t note, uint32_t vel)
{
    if (!ncap_on || !ncap_go || ncap_n >= NCAP)
        return;
    ncap[ncap_n][0] = ncap_t - ncap_t0;
    ncap[ncap_n][1] = k | (note & 127u) << 8 | (vel > 127u ? 127u : vel) << 16;
    ncap_n++;
}
static void ncap_start_seq(void) { if (ncap_on && !ncap_go) { ncap_go = 1; ncap_t0 = ncap_t; } }
#define main hostsim_main
#include "../../tests/hostsim.c"
#undef main

/* ------------------------------------------------------------ the clock --- */
#define FM1_TICKS_PER_US 24u             /* TIMER4: 24 MHz */
static uint32_t web_ticks;
static uint32_t fm1_ticks(void) { return web_ticks; }

/* ------------------------------------------------------ audio (ALNK0) --- */
static uint32_t web_half;                /* the half the next render fills */
#define FM1_AUDIO_HALF 1u
static uint8_t fm1_audio_pending(void) { return FM1_AUDIO_HALF; }
static void fm1_audio_ack_aux(uint8_t p) { (void)p; }
static uint32_t fm1_audio_free_half(void) { return web_half; }
static void fm1_audio_ack_half(void) {}
static void fm1_audio_init(int32_t *buf, uint32_t words, void (*isr)(void), uint32_t prio)
{ (void)buf; (void)words; (void)isr; (void)prio; }
static void fm1_audio_stop(void) {}
void isr_alnk0(void) {}
#include "../../firmware/src/audio.c"

/* ------------------------------------------------------------ the panel --- */
#define FM1_NCOL 11u
static const int8_t FM1_KEYMAP[6][FM1_NCOL] = {      /* as hal/fm1_input.h: key id at (column, row bit) */
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
static uint8_t fm1_led[FM1_NCOL], fm1_led_dim[FM1_NCOL], fm1_led_breath[FM1_NCOL], fm1_led_mid[FM1_NCOL];
static uint32_t web_dim_lo;
static void fm1_led_dim_level(uint32_t lo) { web_dim_lo = lo; }
/* the power-on LED sweep (hal/fm1_input.h fm1_led_anim_start, the picture hal/fm1_led_anim.h): its frame from the
 * clock (a scan frame 1.1 ms), the page draws each LED's level (web_anim_levels); at its end, or on a key or a button
 * down, the last picture (the glow everywhere, or dark) and the UI's LEDs from the next frame, as the scan does */
#include "../../firmware/hal/fm1_led_anim.h"
static uint32_t web_anim_t0, web_anim_glow, web_anim_run, web_anim_idle;   /* (idle: 1.2's idle animation, MENU >
                                                                              * ANIM IDLE: fm1_idle_level, endless) */
static uint32_t web_anim_frame(void) { return (web_ticks - web_anim_t0) / (1100u * FM1_TICKS_PER_US); }
static void fm1_led_anim_start(uint32_t glow)
{
    web_anim_idle = 0;
    memset(fm1_led, 0, sizeof fm1_led);
    memset(fm1_led_dim, 0, sizeof fm1_led_dim);
    memset(fm1_led_breath, 0, sizeof fm1_led_breath);
    memset(fm1_led_mid, 0, sizeof fm1_led_mid);
    web_anim_t0 = web_ticks;
    web_anim_glow = glow != 0u;
    web_anim_run = 1;
}
static int fm1_led_anim_on(void)
{
    if (web_anim_run && web_anim_idle && (fm1_in.notes || fm1_in.buttons))
        web_anim_run = 0;                       /* (the idle animation: ended, the UI's LEDs from now) */
    if (web_anim_run && !web_anim_idle && (web_anim_frame() >= FM1_ANIM_FRAMES || fm1_in.notes || fm1_in.buttons)) {
        uint32_t c, r;
        web_anim_run = 0;
        for (c = 0; c < FM1_NCOL; c++)
            for (r = 1; r < 5u; r++)
                if (web_anim_glow && FM1_KEYMAP[r][c] >= 0)
                    fm1_led_dim[c] |= (uint8_t)(1u << r);
    }
    return (int)web_anim_run;
}
static void fm1_led_idle_start(uint32_t glow)
{
    fm1_led_anim_start(glow);
    web_anim_idle = 1;
}
static int fm1_led_idle_on(void) { return fm1_led_anim_on() && web_anim_idle; }
static void fm1_led_anim_stop(void) { web_anim_run = 0; }
static uint32_t web_pressed, web_released, web_notes_pressed;
static int32_t web_enc_steps[7];
static uint32_t fm1_input_edges(uint32_t *released)
{
    uint32_t p = web_pressed;
    if (released)
        *released = web_released;
    web_pressed = web_released = 0;
    return p;
}
static uint32_t fm1_input_note_edges(void) { uint32_t n = web_notes_pressed; web_notes_pressed = 0; return n; }
static int32_t fm1_enc_take(uint32_t e) { int32_t s = web_enc_steps[e % 7u]; web_enc_steps[e % 7u] = 0; return s; }
static void fm1_input_init(void) {}
static void fm1_input_tick(void) {}
static void fm1_wdt_feed(void) {}
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}

/* ----------------------------------------------------------- the screen --- */
#define LCD_SCALE 2                      /* the Spelunkr groovebox: 480 x 480 drawn for the layout's 240 x 240 (gfx.c GFX_SCALE) */
#define LCD_PX (240u * LCD_SCALE)
static uint16_t web_fb[LCD_PX * LCD_PX];   /* RGB565 as the panel gets it (high byte first) */
static uint32_t web_draws;
/* the rows that changed since the worklet last took the frame (web_screen_rows): a write that leaves a pixel as it was
 * changes nothing, so the page copies and converts only what moved (the screen redraws whole regions every frame) */
static uint32_t web_dy0 = LCD_PX, web_dy1;
static void lcd_rows(uint32_t y0, uint32_t y1)
{
    if (y0 < web_dy0) web_dy0 = y0;
    if (y1 > web_dy1) web_dy1 = y1;
    web_draws++;
}
/* x y w h in layout pixels; lcd_blit's p holds the drawn pixels: (w * LCD_SCALE) x (h * LCD_SCALE) */
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j, lo = LCD_PX, hi = 0;
    uint16_t sw = (uint16_t)((c >> 8) | (c << 8));
    x *= LCD_SCALE; y *= LCD_SCALE; w *= LCD_SCALE; h *= LCD_SCALE;
    if (x >= LCD_PX) return;
    if (x + w > LCD_PX) w = LCD_PX - x;
    for (j = 0; j < h && y + j < LCD_PX; j++) {
        uint16_t *row = web_fb + (y + j) * LCD_PX + x;
        uint32_t diff = 0;
        for (i = 0; i < w; i++) {
            diff |= row[i] ^ sw;
            row[i] = sw;
        }
        if (diff) { if (lo == LCD_PX) lo = y + j; hi = y + j + 1; }
    }
    if (hi) lcd_rows(lo, hi);
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j, lo = LCD_PX, hi = 0, cw;
    x *= LCD_SCALE; y *= LCD_SCALE; w *= LCD_SCALE; h *= LCD_SCALE;
    if (x >= LCD_PX) return;
    cw = x + w > LCD_PX ? LCD_PX - x : w;
    for (j = 0; j < h && y + j < LCD_PX; j++) {
        uint16_t *row = web_fb + (y + j) * LCD_PX + x;
        const uint16_t *src = p + j * w;
        uint32_t diff = 0;
        for (i = 0; i < cw; i++) {
            diff |= row[i] ^ src[i];
            row[i] = src[i];
        }
        if (diff) { if (lo == LCD_PX) lo = y + j; hi = y + j + 1; }
    }
    if (hi) lcd_rows(lo, hi);
}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s)              /* MENU > SCREEN OFF (lcd.c): off, the page dark; on: redrawn before */
{
    if (!s) {
        memset(web_fb, 0, sizeof web_fb);
        lcd_rows(0, LCD_PX);
    }
}
static void lcd_wake_now(void) {}
static void lcd_init(void) {}

#include "../../firmware/src/gfx.c"
#include "../../firmware/src/panel.c"
#include "../../firmware/src/ui.c"
#include "../../firmware/src/menu_items.c"
#include "../../firmware/src/icons.c"
#include "../../firmware/src/ui_graph.c"
#include "../../firmware/src/ui_draw.c"
#include "../../firmware/src/ui_menu.c"
#include "../../firmware/src/ui_input.c"
#include "../../firmware/src/ui_layer.c"
static void web_touch_btn(uint32_t b, int on);
#define TOUCH_BTN(b, on) web_touch_btn((b), (on))
static void web_touch_key(uint32_t k, int on);
#define TOUCH_KEY(k, on) web_touch_key((k), (on))
#include "../../firmware/src/ui_touch.c"            /* the screen as a touch surface (web_touch) */

/* ------------------------------------------------------------ the flash --- */
static uint32_t web_flash_writes;
static uint8_t flash_ok;
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (off >= sizeof nor || n > sizeof nor - off)
        return -1;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (off >= sizeof nor || 4096u > sizeof nor - off)
        return -8;
    memset(nor + (off & ~4095u), 0xFF, 4096);
    web_flash_writes++;
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)       /* NOR: a write only clears bits */
{
    const uint8_t *s = src;
    uint32_t i;
    if (off >= sizeof nor || n > sizeof nor - off)
        return -8;
    for (i = 0; i < n; i++)
        nor[off + i] &= s[i];
    web_flash_writes++;
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static uint32_t fl_jedec_ram(void) { return 0x856014u; }             /* the FM-1's part (project.c) */
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)
#include "../../firmware/src/storage.c"
#include "../../firmware/src/upreset.c"
#include "../../firmware/src/project.c"
#include "../../firmware/src/boot_song.c"      /* Dungeon Tracker: the power-on song (main.c) */
#include "../../firmware/src/lead.c"           /* the Spelunkr Groovebox: LEAD, PHANTOM recorded and with more sounds */

/* the editor protocol (editor.c, web/EDITOR_PROTOCOL.md) for the page's own views (/studio): a frame in through
 * web_sysex, its replies out of web_sx_out (no USB here: ota_wire_send collects them) */
static uint8_t web_sx_o[16384];
static uint32_t web_sx_on;
static int ota_wire_send(const uint8_t *p, uint32_t n)
{
    if (n > sizeof web_sx_o - web_sx_on)
        return -1;
    memcpy(web_sx_o + web_sx_on, p, n);
    web_sx_on += n;
    return 0;
}
#define SXQ 64u
static uint32_t so_w, so_r;                        /* (usb.c's reply queue: none here, always room) */
static void audio_silence(void) {}
static int fl_erase4k(uint32_t off, uint32_t *took_us) { if (took_us) *took_us = 0; return st_erase(off); }
static int fl_write(uint32_t off, const uint8_t *src, uint32_t n) { return st_prog(off, src, n); }
static void fl_inval(uint32_t off, uint32_t n) { (void)off; (void)n; }
static int ota_frame_get(const uint8_t **p, uint32_t *n) { (void)p; (void)n; return 0; }   /* (frames: web_sysex) */
static void ota_frame_done(void) {}
#include "../../firmware/src/editor.c"

/* ------------------------------------------------- main.c and its HAL --- */
#if FELUCCA_CPU2
typedef struct { uint32_t magic, count, vec, pc, emu, dbg, rets, core; } fm1_crash_t;
#else
typedef struct { uint32_t magic, count, vec, pc, emu, dbg, rets; } fm1_crash_t;
#endif
#define FM1_CRASH_MAGIC 0x43525348u
static fm1_crash_t fm1_crash;                     /* (none: main.c boot_leds runs the sweep) */
static struct { uint8_t p3_rst, wdt_con; uint32_t rst_src; } fm1_boot;
uint32_t _data_start[1], _data_end[1], _data_load[1], _bss_start[1], _bss_end[1];
uint32_t _pool_start[1], _pool_end[1], _rt_start[1], _rt_end[1], _rt_load[1];
static uint32_t web_master_adc = 700;   /* MASTER, 0..1023 as the ADC reads it */
enum { FM1_ADC_BATT = 3, FM1_ADC_MASTER = 4 };
static int32_t web_batt_adc = 620;     /* the battery as the ADC reads it: full (the page), the box's cells (web_batt) */
static int32_t fm1_adc_read(uint32_t ch) { return ch == FM1_ADC_MASTER ? (int32_t)web_master_adc : web_batt_adc; }
/* the Spelunkr Box's cells (its Pico, CC 22): 1..127 the charge, 0 on DC (shown full). The screen's bars are at 531 /
 * 561 / 591 (ui_draw.c): 1..127 spread over 516..620, so a third of the charge a bar (web_batt, below) */
static void fm1_adc_init(void) {}
static void fm1_timer5_ack(void) {}
static void fm1_timer5_start(void (*isr)(void), uint32_t prio) { (void)isr; (void)prio; }
void isr_timer5(void) {}
static void fm1_reboot(void) {}
static void fm1_enter_uboot(void) {}
static void fm1_guard_lock_top(void) {}
static void fm1_irq_enable_all(void) {}
static void fm1_irq_init(void) {}
static void fm1_time_init(void) {}
static void fm1_reset_reason(void) {}
static void fm1_wdt_arm(uint32_t v) { (void)v; }
static void fm1_mailbox_clear(void) {}
static void fm1_guard_enable(uint32_t m) { (void)m; }
enum { FM1_GUARD_STACK = 1, FM1_GUARD_WRITE = 2, FM1_GUARD_BUS = 4, FM1_GUARD_PC = 8 };
#if FELUCCA_CPU2
/* the second core (hal/fm1_cpu1.h): none here, one core whatever MENU > 2ND CORE says (fx.c mix_block's C1_ON() is 0
 * without felucca.c's macros) */
uint32_t _c1_start[1], _c1_end[1], _c1_load[1];
static uint8_t fm1_c1_on, fm1_c1_gave_up;
static void fm1_cpu1_halt(void) {}
static int fm1_cpu1_start(void) { return -1; }
static void fm1_guard_pc_open(void) {}
#endif
#if FELUCCA_CDC
static void cdc_task(void) {}
#endif
/* main.c's calls into the USB driver (registers): nothing here (usb.c's own functions stay as they are) */
#define usb_poll() ((void)0)
#define usb_start() ((void)0)
#define usb_retry(ms) ((void)(ms))
#define usb_detach() ((void)0)
#include "../../firmware/src/master.c"
#include "../../firmware/src/main.c"
#undef usb_poll
#undef usb_start
#undef usb_retry
#undef usb_detach

/* --------------------------------------------------------- the device --- */
static uint32_t web_booted, web_boot_ms, web_last_frame;
static uint32_t web_shared;                        /* the studio's shared link: the music put in before boot */
static uint32_t web_seed_v;                               /* Dungeon Tracker: the power-on song's seed (the page's) */

/* main.c fm1_main's boot, up to the main loop (no USB, no UART, no panel setup) */
static void spk_boot(void);
static void web_power_on(void)
{
    spk_boot();                                   /* (the user samples' names, before anything shows them) */
    persist_boot();
    settings_init();
    usb_serial_apply();
    lcd_init();
    draw_splash();                        /* main.c: the splash (ui_draw.c) */
    memset(&felucca_dbg, 0, sizeof felucca_dbg);
    felucca_dbg.magic = DBG_MAGIC;
    fm1_input_init();
    fm1_adc_init();
    panel_init();
    felucca_init();
    master_boot();                        /* main.c (#137): the pot's level from the first block */
    kb_boot_hold = 1;                     /* main.c (#137): the keys silent under the splash */
    audio_init();
    boot_leds();                          /* main.c: the power-on LED sweep, from the scan's start */
    {
        __typeof__(ui_prefs) prefs = ui_prefs;
        int restored;
        if (web_shared)                   /* a shared song (web_obj_put before boot): restored whatever RESTORE LAST says */
            ui_prefs &= (__typeof__(ui_prefs))~PREF_RESTORE_OFF;
        restored = autosave_boot(boot_clean || web_shared);   /* main.c: the last session's music (1.2, project.c) */
        ui_prefs = prefs;
#if RONDO_LAYOUT
        bank_boot();                      /* main.c: RONDO's PATTERN BANK */
        lead_boot();                      /* LEAD's sound and lanes (lead.c) */
        jam_boot();                       /* the JAM lane (jam.c) */
#endif
        (void)restored;                   /* main.c: none of the user's: the default song (1.0: no roll) */
    }
    web_boot_ms = fm1_ms + 430u;         /* main.c: 30 + 400 ms before the first frame */
    web_booted = 1;
}

static uint32_t web_headless;                      /* the studio's bounce (web_bounce_start): a clone that only plays */
/* one pass of main.c fm1_main's loop (what the browser has: no USB, editor, UBOOT, console) */
static void web_frame(void)
{
    int32_t b = fm1_adc_read(FM1_ADC_BATT);
    if (b > 0)
        song.batt_raw = song.batt_raw ? song.batt_raw + (b - song.batt_raw) / 32 : b;
    master_poll();
    felucca_dbg.ui_frames++;
    ui_input();
    settings_poll();
    if (!web_headless)
        autosave_poll();
#if RONDO_LAYOUT
    bank_poll();
    morph_poll();
    if (!web_headless) {
        lead_poll();
        jam_poll();
    }
#endif
    if (web_headless)                                     /* (a bounce: no screen, no lights) */
        return;
    ui_leds();
    web_cards_seen = 0;
    ui_draw();
    if (web_cards_seen) {                                 /* the cards drawn this frame */
        memcpy(web_card_now, web_card, sizeof web_card);
        web_cards_shown = web_cards_seen;
    } else if (ui.menu || name_on() || ui.layer) {        /* a menu, a name, a layer's map: no cards */
        web_cards_shown = 0;
    }
}

/* output ring, stereo float, filled by web_ms, drained by web_render */
#define RING 4096u
static float ring[RING * 2];
static uint32_t ring_w, ring_r, web_samples_due;

/* one millisecond of the device: the clock, the audio halves due by now, the main loop */
static void web_touch_tick(void);
static void web_ms(void)
{
    fm1_ms++;
    web_touch_tick();
    web_ticks += 1000u * FM1_TICKS_PER_US;
    web_samples_due += FS;
    while (web_samples_due >= 1000u * HALF_FRAMES) {      /* an I2S half: the audio ISR renders it */
        uint32_t k;
        const int32_t *o = &abuf[web_half * HALF_WORDS];
        web_samples_due -= 1000u * HALF_FRAMES;
        fm1_alnk0_irq();
        for (k = 0; k < HALF_FRAMES; k++) {
            uint32_t i = (ring_w++ % RING) * 2u;
            ring[i] = (float)o[2u * k] / 8388608.0f;
            ring[i + 1] = (float)o[2u * k + 1u] / 8388608.0f;
        }
        web_half ^= 1u;
    }
    if (!web_booted || (int32_t)(fm1_ms - web_boot_ms) < 0)
        return;
    if (web_boot_ms) {                                    /* main.c: the splash goes, the loop starts */
        web_boot_ms = 0;
        kb_boot_hold = 0;
        lcd_fill(0, 0, 240, 240, T_BG);
        web_last_frame = fm1_ms - 15u;
    }
    if (web_rec_ask && (song.playing || seq_counting() || !song.rec))
        web_rec_ask = 0;                                  /* (started or disarmed some other way: no question) */
    if (web_click_held) {                                 /* web_rec_go's metronome: the settings' again once the take is
                                                           * over (stopped, or REC let go) */
        if (song.playing || seq_counting())
            web_rec_ran = 1;
        if ((web_rec_ran && !song.playing && !seq_counting()) || (web_rec_ran && !song.rec) || (!web_rec_ran && !song.rec))
            web_click_held = 0;
    }
    if (fm1_ms - web_last_frame >= 15u) {                /* main.c: a frame, then ui_input until 15 ms are over */
        web_last_frame = fm1_ms;
        web_frame();
    } else {
        ui_input();                                       /* main.c's wait loop */
    }
}

#define EXPORT __attribute__((used, visibility("default")))
#undef __attribute__

static float out_l[1024], out_r[1024];
EXPORT float *web_out_l(void) { return out_l; }
EXPORT void web_batt(uint32_t level) { web_batt_adc = level ? 515 + (int32_t)(level > 127u ? 127u : level) * 105 / 127 : 620; }
EXPORT float *web_out_r(void) { return out_r; }
/* ---- Spelunkr: VAPOR, on the master (Ed, Nov 18 2026), after the device's own output, so the page's recorder, the
 * bounce and the stems all have it. Four amounts 0..127, kept in the song (song.g's two inert globals, two a slot:
 * G_DRLVL = SLOWED << 8 | WOW, G_DRREV = VINYL << 8 | CRUSH; params.c lets them hold that), so a project file and a
 * share link bring them:
 *   SLOWED  the record played slower, the pitch and the tempo down together (to 0.7: about -6 semitones)
 *   WOW     the tape's warble: a slow wow and a faster flutter on the speed
 *   VINYL   the crackle and the hiss of an old record
 *   CRUSH   the bits (16 down to 6) and the rate (held down to a sixth)
 * All four 0: the device's samples as they are (the path below untouched) */
static uint32_t vap_get(uint32_t k) { return ((uint32_t)(uint16_t)song.g[k < 2u ? G_DRLVL : G_DRREV] >> (k & 1u ? 0 : 8)) & 127u; }
static void vap_set(uint32_t k, uint32_t v)
{
    uint32_t g = k < 2u ? G_DRLVL : G_DRREV, w = (uint16_t)song.g[g], sh = k & 1u ? 0u : 8u;
    w = (w & ~(127u << sh)) | ((v > 127u ? 127u : v) << sh);
    song.g[g] = (int16_t)w;
}
static double sin_d(double cycles) { return sin(6.283185307179586 * cycles); }
static double vap_pos, vap_ph1, vap_ph2;               /* the read position past ring_r (0..1); WOW's phases */
static float vap_hold_l, vap_hold_r, vap_crk, vap_crk_y, vap_hiss_y;
static uint32_t vap_hc, vap_rng = 0x5EED1u;
static float vap_rand(void) { vap_rng = vap_rng * 1664525u + 1013904223u; return (float)(int32_t)vap_rng / 2147483648.0f; }
/* BOURBY'S FOSTEX (Ed, Nov 27 2026: "a VAPOR drop down ... CLEAN and Bourby's Fostex and the fostex just has 2
 * settings SLOW and SLOWER"): Ed's own cassette multitracker, a song recorded at its fastest speed and played back at
 * the pitch knob's middle (SLOW) or all the way down (SLOWER), Dolby on, measured from his captures of a test tape
 * (2026-11-27): the speed (0.8396, 0.6817), the record's tone (a bump near 100 Hz, the highs gone from 2 kHz: 5
 * biquads fitted to the sweep, within half a dB), its squeeze (odd harmonics, fitted to 100 Hz at four levels), the
 * capstan's flutter (4.65 Hz x the speed, its octave, a jitter of 6..40 Hz: within 0.02 %), the hiss (dark: Dolby's)
 * and a breath of 60 Hz hum. Bit 7 of G_DRLVL: on; bit 7 of G_DRREV: SLOWER (the CLEAN amounts stay as they were) */
static const double FOS_EQ[2][5][5] = {{{0.996549, -1.993098, 0.996549, -1.99309418, 0.993101819}, {1.00153853, -1.98118779, 0.97982228, -1.98118779, 0.981360805}, {0.209731891, 0.419463782, 0.209731891, -0.528424282, 0.367351847}, {0.0792506121, 0.158501224, 0.0792506121, -0.986508902, 0.30351135}, {0.919440348, -1.29434899, 0.528883645, -1.29434899, 0.448323994}},
    {{0.994829072, -1.98965814, 0.994829072, -1.98964956, 0.989666731}, {1.00176101, -1.97955827, 0.977960411, -1.97955827, 0.979721422}, {0.0613849693, 0.122769939, 0.0613849693, -1.07845938, 0.323999254}, {0.207871943, 0.415743885, 0.207871943, -0.574368493, 0.405856264}, {0.923260516, -1.33824655, 0.551224151, -1.33824655, 0.474484666}}};   /* b0 b1 b2 a1 a2: SLOW, SLOWER */
static const double FOS_JIT[2][5] = {{5.84648026e-06, 1.16929605e-05, 5.84648026e-06, -1.99421844, 0.994244436}, {1.0, -2.0, 1.0, -1.99892116, 0.998922068}};   /* the jitter's band: 6..40 Hz; white in, std 0.0411884 out */
#define FOS_JIT_NORM 24.2787
static const double FOS_LO[5] = {0.0105731108, 0.0105731108, 0.0, -0.978853778, 0.0};   /* the hiss's dark part: 150 Hz */
#define FOS_SP_SLOW 0.839583
#define FOS_SP_SLOWER 0.681709
/* ANALOG VAPOR's two switches (Ed, Nov 27 2026: "a couple of on / off button toggles ... Boulby NR ... to control the
 * hiss by like 50% ... a button to Boost the input to get it up to that +12db"), both on unless a bit says off: bit 15
 * of G_DRLVL, BOULBY NR off (the hiss twice as loud: the deck's NR measured on, about half the hiss of it off); bit 15
 * of G_DRREV, BOOST off (recorded at the test tape's level, not +12 dB) */
static uint32_t vap_nr(void) { return !((uint32_t)(uint16_t)song.g[G_DRLVL] & 0x8000u); }
static uint32_t vap_boost(void) { return !((uint32_t)(uint16_t)song.g[G_DRREV] & 0x8000u); }
EXPORT void web_vapor_opt(uint32_t nr, uint32_t boost)
{
    uint16_t a = (uint16_t)song.g[G_DRLVL], b = (uint16_t)song.g[G_DRREV];
    a = (uint16_t)(nr ? a & ~0x8000u : a | 0x8000u);
    b = (uint16_t)(boost ? b & ~0x8000u : b | 0x8000u);
    song.g[G_DRLVL] = (int16_t)a;
    song.g[G_DRREV] = (int16_t)b;
}
/* ANALOG VAPOR's TRIM (Ed, Nov 28 2026: "what we should have added was a trim pot that feeds from all the sounds in the
 * front of the signal chain (up to and including the Exciter) then the output of that trim pot feeds into the slowed
 * effect. That how my Fostex works"): 0..+18 dB over the test tape's level, into the tape after POLISH; played back as
 * loud as it went in (the song's loudness steady, the tape's squeeze and harmonics growing). G_SYNC (on no page since
 * 1.2), bits 0..4: 0 = not set (a song from before: BOOST's bit, +12 or 0), else dB + 1 */
EXPORT void web_vapor_nr(uint32_t nr)                   /* BOLBY NR alone (BOOST's bit kept: TRIM's fallback) */
{
    uint16_t a = (uint16_t)song.g[G_DRLVL];
    song.g[G_DRLVL] = (int16_t)(nr ? a & ~0x8000u : a | 0x8000u);
}
static uint32_t vap_trim_db(void)
{
    uint32_t t = (uint32_t)(uint16_t)song.g[G_SYNC] & 31u;
    return t ? (t - 1u > 18u ? 18u : t - 1u) : (vap_boost() ? 12u : 0u);
}
/* ANALOG VAPOR's EQ LO and EQ HI: the X-28's stereo-mix EQ (Ed, Nov 28 2026: measured, his test tape played back
 * through it at each knob setting; owner's manual p.9: "two-band equalization (high and low) for the stereo mix ... after
 * the input faders and before the stereo master fader"): after the tape, so its hiss is EQ'd too. Each a first-order
 * shelf (fits within 0.2 to 0.7 dB rms): LO turning over near 650 Hz, HI from 1 to 2 kHz (wider the further it's
 * turned); the gain against the knob from the measurements (7 o'clock, 9, 12, 2, 3, 5: LO -11.8, (-9.9: mirrored from
 * 3), 0, +5.9, +9.9, +12.0 dB; HI -12.0, -6.3, 0, +5.0, +7.0, +12.1). The knob in 20 steps (a half hour each), 10 at
 * 12 o'clock. G_SYNC bits 5..9 LO, 10..14 HI: 0 = not set (12 o'clock), else step + 1 */
static uint32_t vap_eq_step(uint32_t hi)
{
    uint32_t v = ((uint32_t)(uint16_t)song.g[G_SYNC] >> (hi ? 10 : 5)) & 31u;
    return v ? (v - 1u > 20u ? 20u : v - 1u) : 10u;
}
EXPORT void web_vapor_eq(uint32_t lo, uint32_t hi)
{
    uint32_t g = (uint32_t)(uint16_t)song.g[G_SYNC] & ~(31u << 5) & ~(31u << 10);
    g |= ((lo > 20u ? 20u : lo) + 1u) << 5;
    g |= ((hi > 20u ? 20u : hi) + 1u) << 10;
    song.g[G_SYNC] = (int16_t)g;
}
static double vap_eq_gain(uint32_t hi, uint32_t step)  /* (the measured points, between them straight) */
{
    static const double PX[6] = {0.0, 0.2, 0.5, 0.7, 0.8, 1.0}, LO[6] = {-11.8, -9.9, 0.0, 5.9, 9.9, 12.0},
                        HI[6] = {-12.0, -6.3, 0.0, 5.0, 7.0, 12.1};
    const double *g = hi ? HI : LO;
    double x = step / 20.0;
    uint32_t i;
    for (i = 0; i < 4u && x > PX[i + 1]; i++)
        ;
    return g[i] + (g[i + 1] - g[i]) * (x - PX[i]) / (PX[i + 1] - PX[i]);
}
static double fos_peq[2][3], fos_pz[2][2];             /* (the two shelves: b0 b1 a1; a channel's state each) */
static uint32_t fos_peq_was = 9999u;
static void fos_peq_set(void)
{
    uint32_t b;
    for (b = 0; b < 2u; b++) {
        double gd = vap_eq_gain(b, vap_eq_step(b)), ag = gd < 0 ? -gd : gd,
               fc = b ? (ag < 6.6 ? 1075.0 : 1075.0 + (ag - 6.6) / 5.4 * 1081.0) : 650.0,
               s0 = pow(10.0, gd / 40.0), K = tan(3.14159265358979 * fc / FS), b1, b0, a1, a0;
        if (b) { b1 = s0; b0 = 1.0; a1 = 1.0 / s0; a0 = 1.0; }   /* HI: (1 + s s0) / (1 + s / s0) */
        else { b1 = 1.0; b0 = s0; a1 = 1.0; a0 = 1.0 / s0; }     /* LO: (s0 + s) / (1 / s0 + s) */
        {
            double B0 = b1 / K + b0, B1 = -b1 / K + b0, A0 = a1 / K + a0, A1 = -a1 / K + a0;
            fos_peq[b][0] = B0 / A0;
            fos_peq[b][1] = B1 / A0;
            fos_peq[b][2] = A1 / A0;
        }
    }
}
static double fos_peq_run(uint32_t c, double x)        /* (both shelves, one channel's sample) */
{
    uint32_t b;
    for (b = 0; b < 2u; b++) {
        double y = fos_peq[b][0] * x + fos_pz[b][c];
        fos_pz[b][c] = fos_peq[b][1] * x - fos_peq[b][2] * y;
        x = y;
    }
    return x;
}
EXPORT void web_vapor_trim(uint32_t db)
{
    song.g[G_SYNC] = (int16_t)(((uint32_t)(uint16_t)song.g[G_SYNC] & ~31u) | ((db > 18u ? 18u : db) + 1u));
}
/* MD-VE, SHELVED (Ed, Nov 28: "sound nothing like my actual minidisc ... until ... test tones off the real hardware"):
 * not on the page; kind 3 only by web_vapor_kind(3). (Ed, Nov 28 2026: "replicate the Sony MZ-B100 ... a Polaroid held
 * under fluorescent office lights"), from its
 * specs (no unit measured): G_INFO (on no page since 1.2), bits 0..1 MODE (0 LP4, 1 LP2, 2 SP, 3 MONO: the REC MODE
 * button's four), 2..4 SPEED (0..6: 80 85 90 95 100 105 110 %, the jog dial's seven steps, the pitch kept), 5..6 SOUND
 * (0 off, 1 SOUND 1, 2 SOUND 2: MEGA BASS; 3 V-UP, Nov 29), 7 OUTPUT (0 PHONES, 1 the 28 mm SPEAKER, Nov 29). All zero: LP4 at
 * 80 %, SOUND off, PHONES. (Nov 29, Ed: "I think I cracked the code on the minidisc", his notes on the MZ-B100's DSP:
 * the SOUND button's four states, V-UP, the 28 ms speed grains, the PHONES / SPEAKER outputs; their biquads computed
 * here from the frequencies / gains / Qs his notes give, RBJ's cookbook: the notes' own coefficients don't match them) */
static uint32_t vap_md(void) { return !((uint32_t)(uint16_t)song.g[G_DRLVL] & 0x80u) && ((uint32_t)(uint16_t)song.g[G_DRREV] & 0x80u); }
static uint32_t vap_md_mode(void) { return (uint32_t)(uint16_t)song.g[G_INFO] & 3u; }
static uint32_t vap_md_speed(void) { uint32_t v = ((uint32_t)(uint16_t)song.g[G_INFO] >> 2) & 7u; return v > 6u ? 6u : v; }
static uint32_t vap_md_sound(void) { return ((uint32_t)(uint16_t)song.g[G_INFO] >> 5) & 3u; }   /* (Nov 29: 3 = V-UP) */
static uint32_t vap_md_out(void) { return ((uint32_t)(uint16_t)song.g[G_INFO] >> 7) & 1u; }      /* 0 PHONES, 1 the 28 mm SPEAKER */
EXPORT void web_vapor_md(uint32_t mode, uint32_t speed, uint32_t sound, uint32_t out)
{
    song.g[G_INFO] = (int16_t)(((uint32_t)(uint16_t)song.g[G_INFO] & 0xFF00u) | (mode & 3u) | ((speed > 6u ? 6u : speed) << 2) |
                               ((sound & 3u) << 5) | ((out & 1u) << 7));   /* (Dec 8: bits 8.. the FOSTEX's SPEED, kept) */
}
/* (Ed, Nov 29 2026: "an option within analog vapor to provide the fostex's profile without required the tempo to be
 * lowered"): REAL SPEED, G_SYNC bit 15 with the FOSTEX on and not SLOWER: played back at the speed it was recorded
 * (1:1), the tape's tone the SLOW one's stretched back up by the speed (fos_eq_real), its flutter at the capstan's own
 * 4.65 Hz. vap_fostex: 0 off, 1 SLOW, 2 SLOWER, 3 REAL SPEED (the page's kind 4) */
static uint32_t vap_fostex(void)
{
    uint32_t f = ((uint32_t)(uint16_t)song.g[G_DRLVL] & 0x80u) ? 1u + (((uint32_t)(uint16_t)song.g[G_DRREV] >> 7) & 1u) : 0u;
    return f == 1u && ((uint32_t)(uint16_t)song.g[G_SYNC] & 0x8000u) ? 3u : f;
}
static uint32_t vap_kind_now(void) { uint32_t f = vap_fostex(); return vap_md() ? 3u : f == 3u ? 4u : f; }   /* (the page's) */
/* the FOSTEX's SPEED (Ed, Dec 8 2026: "a slider for the speed, so instead of having slow and slower ... from normal (0%)
 * all the way to slower (100%) maybe by increments of 10%"): steps 0..10, 0 REAL SPEED, 5 SLOW, 10 SLOWER (the measured
 * three exactly), G_INFO bits 8..11 (step + 1; 0: a song from before, its kind's step) */
static uint32_t vap_fos_step(void)
{
    uint32_t v = ((uint32_t)(uint16_t)song.g[G_INFO] >> 8) & 15u, f;
    if (v)
        return v - 1u > 10u ? 10u : v - 1u;
    f = vap_fostex();
    return f == 3u ? 0u : f == 2u ? 10u : 5u;
}
static double fos_sp(uint32_t st)                       /* the playback speed at step st: straight between the measured */
{
    return st <= 5u ? 1.0 - (1.0 - FOS_SP_SLOW) * st / 5.0 : FOS_SP_SLOW - (FOS_SP_SLOW - FOS_SP_SLOWER) * (st - 5u) / 5.0;
}
EXPORT void web_vapor_speed(uint32_t st)                /* (the FOSTEX on at that speed) */
{
    uint16_t a = (uint16_t)song.g[G_DRLVL], b = (uint16_t)song.g[G_DRREV], y = (uint16_t)song.g[G_SYNC], i = (uint16_t)song.g[G_INFO];
    st = st > 10u ? 10u : st;
    song.g[G_DRLVL] = (int16_t)(a | 0x80u);             /* (as kind 1, SLOW, the step saying how slow: a page from before
                                                         * reads the deck on) */
    song.g[G_DRREV] = (int16_t)(st >= 8u ? b | 0x80u : b & ~0x80u);   /* (.. and its old SLOWER / REAL SPEED bits the nearest) */
    song.g[G_SYNC] = (int16_t)(st <= 2u ? y | 0x8000u : y & ~0x8000u);
    song.g[G_INFO] = (int16_t)((i & ~0x0F00u) | ((st + 1u) << 8));
}
static double vap_speed(void)
{
    uint32_t f = vap_fostex();
    return f ? fos_sp(vap_fos_step()) : 1.0 - vap_get(0) * 0.5 / 127.0;   /* (Nov 26: CLEAN down to half speed) */
}
/* a measured tone at another speed: each biquad back to its analog prototype (the bilinear's own K), its frequencies
 * x 1 / sp, and back (SLOW's at 1:1: sp = FOS_SP_SLOW). Dec 8: the SPEED's steps: between REAL SPEED and SLOW, SLOW's
 * tone moved; between SLOW and SLOWER, SLOW's and SLOWER's each moved to the speed, crossfaded (fos_w) */
static double fos_eq_real[5][5], fos_eq_b[5][5], fos_w;
static uint32_t fos_step_was = 99u;
static void fos_eq_move(const double src[5][5], double sp, double dst[5][5])
{
    const double K = 2.0 * FS;
    uint32_t i, j;
    for (i = 0; i < 5u; i++) {
        const double *q = src[i];
        double nd[2][3], o[2][3];
        double bb[2][3] = {{q[0], q[1], q[2]}, {1.0, q[3], q[4]}};
        for (j = 0; j < 2u; j++) {                       /* (z -> s: s^2, s, 1 coefficients; then s -> s x sp) */
            nd[j][0] = (bb[j][0] - bb[j][1] + bb[j][2]) * sp * sp;
            nd[j][1] = 2.0 * K * (bb[j][0] - bb[j][2]) * sp;
            nd[j][2] = K * K * (bb[j][0] + bb[j][1] + bb[j][2]);
            o[j][0] = nd[j][0] * K * K + nd[j][1] * K + nd[j][2];   /* (s -> z) */
            o[j][1] = 2.0 * nd[j][2] - 2.0 * nd[j][0] * K * K;
            o[j][2] = nd[j][0] * K * K - nd[j][1] * K + nd[j][2];
        }
        dst[i][0] = o[0][0] / o[1][0];
        dst[i][1] = o[0][1] / o[1][0];
        dst[i][2] = o[0][2] / o[1][0];
        dst[i][3] = o[1][1] / o[1][0];
        dst[i][4] = o[1][2] / o[1][0];
    }
}
static void fos_eq_step(uint32_t st)                    /* the tone(s) for SPEED step st */
{
    double sp = fos_sp(st);
    fos_eq_move(FOS_EQ[0], FOS_SP_SLOW / sp, fos_eq_real);
    fos_w = st > 5u ? (st - 5u) / 5.0 : 0.0;
    if (st > 5u)
        fos_eq_move(FOS_EQ[1], FOS_SP_SLOWER / sp, fos_eq_b);
    fos_step_was = st;
}
/* the tape path's state: the record (its tone's biquads, per channel), the last four frames as recorded (the cubic
 * reads between them), the capstan, the jitter, the hiss */
static double fos_eq[5][2][2], fos_eq2[5][2][2], fos_jz[2][2], fos_lz[2][2], fos_ph, fos_hum, fos_pos;
static float fos_h[4][2];
static uint32_t fos_fill, fos_was;
static float fos_rand(void) { return vap_rand() * 1.7320508f; }   /* (uniform, variance 1) */
static double fos_bq(const double *c, double *z, double x)
{
    double y = c[0] * x + z[0];
    z[0] = c[1] * x - c[3] * y + z[1];
    z[1] = c[2] * x - c[4] * y;
    return y;
}
static float fos_squeeze(float x)                       /* (fitted: held past full scale) */
{
    float a = x < 0 ? -x : x, a2, y;
    if (a > 1.0f)
        a = 1.0f;
    a2 = a * a;
    y = a * (1.0f + a2 * (-0.4124f + a2 * (-0.2172f + a2 * 0.1949f)));
    return x < 0 ? -y : y;
}
static void pol_master_on(float *out_l, float *out_r, uint32_t n);
/* the record level: +12 dB over the test tape's (Ed, Nov 27 2026, his Mare Seis on tape against the model at +0, +9 and
 * +12: "plus 12 is easily the closest"; his song sat ~9 dB further over the hiss than the test tones did). Played back
 * as loud as it went in: the song as loud as before, the tape's squeeze and hiss where his were */
#define FOS_DRIVE 3.981072
static double fos_trim = 1.0;                             /* (TRIM's gain: web_render, a block at a time) */
static void fos_record(uint32_t set, uint32_t frame, float *out)   /* one device frame onto the tape */
{
    uint32_t c, i, j = (frame % RING) * 2u;
    float in[2] = {ring[j], ring[j + 1u]};
    pol_master_on(&in[0], &in[1], 1u);                  /* POLISH first: the finished mix goes onto the tape, as Ed's did */
    (void)set;
    for (c = 0; c < 2u; c++) {
        double dr = fos_trim, x = fos_squeeze((float)(in[c] * dr)), v = x, u = x;
        for (i = 0; i < 5u; i++)
            v = fos_bq(fos_eq_real[i], fos_eq[i][c], v);   /* (Dec 8: the SPEED's tone, fos_eq_step) */
        if (fos_w > 0.0) {
            for (i = 0; i < 5u; i++)
                u = fos_bq(fos_eq_b[i], fos_eq2[i][c], u);
            v += (u - v) * fos_w;
        }
        out[c] = (float)(v / dr);
    }
}
EXPORT uint32_t web_vapor_get(uint32_t k) { return k == 5u ? vap_fos_step() : k == 4u ? vap_kind_now() : vap_get(k & 3u); }

/* ---- MD-VE: the MZ-B100's sound from its specs. The finished mix (after POLISH) through:
 *   ATRAC, an approximation: 512-point frames (11.6 ms, half overlapped), ~25 critical-band-ish bands, a masking
 *     estimate, the bits a frame has (SP 292 kbit/s, LP2 132, LP4 66 joint stereo, MONO 146) handed to the bands that
 *     most need them; a band that gets none is silent that frame. That is the codec's sound: quiet overtones and
 *     reverb tails come and go (the shimmer, the "birdies"), the top cut (LP2 16.5 kHz, LP4 13.5 kHz), LP4's side
 *     (the stereo width) thin
 *   SPEED (Digital Speed Control, 80..110 %): grains of 23 ms read at the song's pitch, laid at the slower (or faster)
 *     pace, half overlapped: time stretched, the pitch kept, the grain's stutter heard. 100 %: straight through
 *   SOUND 1 / 2 (MEGA BASS): a low shelf at 90 Hz, +8 / +14 dB (2 / 5 dB of it given back), into the headphone amp of
 *     a 1.5 V cell: its rails (soft from 0.8 of full scale, flat at 0.98) where the bass pushes */
#define MD_N 512u
#define MD_H 256u
#define MD_NB 25u
#define MD_BUF 16384u
#define MD_AMP 2.0
#define MD_GH 618u                                       /* SPEED's grains: 28 ms (1236 samples), half overlapped (Ed's notes) */
static const uint16_t MD_EDGE[MD_NB + 1] = {0, 2, 3, 4, 5, 6, 7, 9, 11, 13, 15, 17, 20, 23, 27, 31, 37, 43, 51, 62, 74, 89, 110,
                                            139, 180, 257};
static float md_cos[MD_N / 2], md_sin[MD_N / 2], md_win[MD_N];
static float md_in[MD_N][2], md_ola[MD_H][2], md_buf[MD_BUF][2];
static double md_bz[2][2], md_bass[5], md_rp;
/* (Nov 29) the codec's edge (two Butterworth low-passes: 24 dB/oct), LP4's side above 3.5 kHz, SOUND's and the outputs'
 * filters, each [b0 b1 b2 a1 a2] (fos_bq's); z per filter and channel */
enum { MDF_LP1, MDF_LP2, MDF_JS, MDF_S60, MDF_S35, MDF_SHS, MDF_VHP, MDF_VPK, MDF_VSB, MDF_KHP, MDF_KH1, MDF_KPK, MDF_KLP, MDF_KL1, MDF_N };
static double md_f[MDF_N][5], md_fz[MDF_N][2][2], md_lim;
static uint32_t md_fkey = ~0u;
static void md_rbj(double *c, uint32_t t, double f, double db, double q)   /* t: 0 LP 1 HP 2 peak 3 high shelf (S = q) 4 band 5 LP1 6 HP1 */
{
    double A = pow(10.0, db / 40.0), w = f / FS, cs = sin_d(0.25 + w), sn = sin_d(w), al = sn / (2.0 * q), b0, b1, b2, a0, a1, a2;
    if (t == 5u || t == 6u) {                           /* (first order, bilinear) */
        double k = tan(3.141592653589793 * w), n = 1.0 / (1.0 + k);
        c[0] = (t == 5u ? k : 1.0) * n; c[1] = (t == 5u ? k : -1.0) * n; c[2] = 0; c[3] = (k - 1.0) * n; c[4] = 0;
        return;
    }
    if (t == 0u) { b0 = (1 - cs) / 2; b1 = 1 - cs; b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
    else if (t == 1u) { b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
    else if (t == 2u) { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; }
    else if (t == 4u) { b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
    else {                                              /* (high shelf, slope q) */
        double sa;
        al = sn / 2.0 * sqrt((A + 1.0 / A) * (1.0 / q - 1.0) + 2.0);
        sa = 2.0 * sqrt(A) * al;
        b0 = A * ((A + 1) + (A - 1) * cs + sa); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - sa);
        a0 = (A + 1) - (A - 1) * cs + sa; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - sa;
    }
    c[0] = b0 / a0; c[1] = b1 / a0; c[2] = b2 / a0; c[3] = a1 / a0; c[4] = a2 / a0;
}
static void md_filters(uint32_t mode, uint32_t snd)
{
    static const double EDGE[4] = {13500.0, 16500.0, 20000.0, 16500.0};   /* LP4, LP2, SP, MONO */
    uint32_t key = mode | snd << 2;
    if (key == md_fkey)
        return;
    md_rbj(md_f[MDF_LP1], 0u, EDGE[mode], 0, 0.5412);  /* (fourth-order Butterworth: Qs 0.54 and 1.31) */
    md_rbj(md_f[MDF_LP2], 0u, EDGE[mode], 0, 1.3066);
    md_rbj(md_f[MDF_JS], 1u, 3500.0, 0, 0.7071);       /* LP4: the side's highs, taken out (joint stereo) */
    md_rbj(md_f[MDF_S60], 2u, 60.0, snd == 2u ? 13.0 : 7.0, snd == 2u ? 0.75 : 0.8);   /* MEGA BASS */
    md_rbj(md_f[MDF_S35], 2u, 35.0, 3.0, 1.0);         /* (SOUND 1's sub warmth) */
    md_rbj(md_f[MDF_SHS], 3u, 10000.0, snd == 2u ? 3.5 : 2.0, 0.7);   /* the air lift for small earbuds */
    md_rbj(md_f[MDF_VHP], 1u, 130.0, 0, 0.7071);       /* V-UP: the rumble cut, 12 dB/oct */
    md_rbj(md_f[MDF_VPK], 2u, 2600.0, 6.0, 1.1);       /* .. the voice's presence */
    md_rbj(md_f[MDF_VSB], 4u, 2191.0, 0, 0.42);        /* .. the side's 800 Hz .. 6 kHz (a band, 0 dB at its peak) */
    md_rbj(md_f[MDF_KHP], 1u, 340.0, 0, 1.0);          /* the 28 mm SPEAKER: 18 dB/oct up from 340 Hz (2nd + 1st order), */
    md_rbj(md_f[MDF_KH1], 6u, 340.0, 0, 0);
    md_rbj(md_f[MDF_KPK], 2u, 950.0, 5.0, 2.2);        /* the plastic case's peak, */
    md_rbj(md_f[MDF_KLP], 0u, 4800.0, 0, 1.0);         /* 18 dB/oct down from 4.8 kHz */
    md_rbj(md_f[MDF_KL1], 5u, 4800.0, 0, 0);
    md_fkey = key;
}
#define MDQ(f, c, x) fos_bq(md_f[f], md_fz[f][c], (x))
static uint32_t md_init, md_was, md_w, md_g0, md_g1, md_t, md_snd = 99u, md_fill;
static void md_fft(float *re, float *im, int inv)        /* in place, MD_N points, radix 2 */
{
    uint32_t i, j = 0, len, k;
    for (i = 1; i < MD_N; i++) {
        uint32_t b = MD_N >> 1;
        for (; j & b; b >>= 1)
            j ^= b;
        j |= b;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= MD_N; len <<= 1) {
        uint32_t half = len >> 1, step = MD_N / len;
        for (i = 0; i < MD_N; i += len)
            for (k = 0; k < half; k++) {
                float wr = md_cos[k * step], wi = inv ? md_sin[k * step] : -md_sin[k * step];
                uint32_t a = i + k, b = a + half;
                float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr; im[b] = im[a] - xi;
                re[a] += xr; im[a] += xi;
            }
    }
}
/* one channel's spectrum (bins 0..256, re and im) through the codec: bits a frame, cut above top */
static void md_code(float *re, float *im, double bits, uint32_t top)
{
    double e[MD_NB], m[MD_NB], sc[MD_NB];
    uint8_t q[MD_NB];
    uint32_t b, j, k;
    for (k = top; k <= MD_N / 2u; k++)
        re[k] = im[k] = 0;
    for (b = 0; b < MD_NB; b++) {
        e[b] = 1e-12;
        for (k = MD_EDGE[b]; k < MD_EDGE[b + 1] && k < top; k++)
            e[b] += (double)re[k] * re[k] + (double)im[k] * im[k];
        q[b] = 0;
    }
    for (b = 0; b < MD_NB; b++) {                        /* the masking: neighbours spread (-25 dB a band below, -10 above), less 12 dB,
                                                         * over a floor ~90 dB under full scale */
        double s = 0, f = 1e-6 * (MD_EDGE[b + 1] - MD_EDGE[b]);
        for (j = 0; j < MD_NB; j++) {
            int d = (int)b - (int)j;
            s += e[j] * (d == 0 ? 0.16 : d > 0 ? pow(10.0, -1.0 * d) : pow(10.0, 2.5 * d));   /* (a band's own: -20 dB) */
        }
        m[b] = s * 0.063 + f;
        sc[b] = 10.0 * log10(e[b] / m[b]);
    }
    for (;;) {                                           /* the bits: to the band the noise is most heard in, 6 dB a bit, till a
                                                         * frame's are spent (a constant bit rate: a plain sound comes through clean,
                                                         * a busy one is what's starved) */
        uint32_t best = MD_NB, w;
        double bs = -1e9;
        for (b = 0; b < MD_NB; b++) {
            double v = sc[b] - 6.02 * q[b];
            if (q[b] < 15u && MD_EDGE[b] < top && v > -24.0 && v > bs) {   /* (not past 24 dB under the mask) */
                bs = v;
                best = b;
            }
        }
        if (best == MD_NB)
            break;
        w = 2u * (uint32_t)(MD_EDGE[best + 1] - MD_EDGE[best]) * (q[best] ? 1u : 2u) + (q[best] ? 0u : 6u);
        if ((double)w > bits)
            break;
        bits -= w;
        q[best] = (uint8_t)(q[best] ? q[best] + 1u : 2u);
    }
    for (b = 0; b < MD_NB; b++) {                        /* each band's values on its own scale, (2^bits - 1) levels */
        float pk = 0, d;
        for (k = MD_EDGE[b]; k < MD_EDGE[b + 1]; k++) {
            float a = re[k] < 0 ? -re[k] : re[k], c = im[k] < 0 ? -im[k] : im[k];
            if (a > pk) pk = a;
            if (c > pk) pk = c;
        }
        if (!q[b] || pk <= 0) {
            for (k = MD_EDGE[b]; k < MD_EDGE[b + 1]; k++)
                re[k] = im[k] = 0;
            continue;
        }
        d = 2.0f * pk / (float)((1u << q[b]) - 2u);
        for (k = MD_EDGE[b]; k < MD_EDGE[b + 1]; k++) {
            re[k] = d * (float)(int32_t)(re[k] / d + (re[k] < 0 ? -0.5f : 0.5f));
            im[k] = d * (float)(int32_t)(im[k] / d + (im[k] < 0 ? -0.5f : 0.5f));
        }
    }
}
/* 256 more of the device's frames, POLISHed, through the codec, into md_buf */
static void md_frame(uint32_t mode)
{
    static float zr[MD_N], zi[MD_N], ar[MD_N / 2 + 1], ai[MD_N / 2 + 1], br[MD_N / 2 + 1], bi[MD_N / 2 + 1];
    static const double KBPS[4] = {66.0, 132.0, 292.0, 146.0};
    uint32_t i, k;
    double fb = KBPS[mode] * 1000.0 * MD_H / FS * 2.0 * 0.85;   /* (a frame's bits: twice for the half-overlapped spectra, less the side info) */
    uint32_t top = mode == 0u ? 157u : mode == 1u ? 192u : 233u;   /* (13.5, 16.5, 20 kHz) */
    memmove(md_in[0], md_in[MD_H], sizeof md_in[0] * MD_H);
    for (i = 0; i < MD_H; i++) {
        while (ring_w - ring_r < 1u)
            web_ms();
        uint32_t j = (ring_r++ % RING) * 2u;
        md_in[MD_H + i][0] = ring[j];
        md_in[MD_H + i][1] = ring[j + 1u];
    }
    {
        float l[MD_H], r[MD_H];
        for (i = 0; i < MD_H; i++) { l[i] = md_in[MD_H + i][0]; r[i] = md_in[MD_H + i][1]; }
        pol_master_on(l, r, MD_H);                     /* POLISH first: the finished mix is what's recorded */
        for (i = 0; i < MD_H; i++) { md_in[MD_H + i][0] = l[i]; md_in[MD_H + i][1] = r[i]; }
    }
    for (i = 0; i < MD_N; i++) {
        float a = md_in[i][0], b = md_in[i][1];
        if (mode == 3u)
            a = b = 0.5f * (a + b);
        else if (mode == 0u) {                           /* (LP4: joint stereo, coded as mid and side) */
            float mm = 0.5f * (a + b), ss = 0.5f * (a - b);
            a = mm;
            b = ss;
        }
        zr[i] = a * md_win[i];
        zi[i] = b * md_win[i];
    }
    md_fft(zr, zi, 0);
    for (k = 0; k <= MD_N / 2u; k++) {                   /* (two real channels out of one complex spectrum) */
        uint32_t n = (MD_N - k) % MD_N;
        ar[k] = 0.5f * (zr[k] + zr[n]); ai[k] = 0.5f * (zi[k] - zi[n]);
        br[k] = 0.5f * (zi[k] + zi[n]); bi[k] = -0.5f * (zr[k] - zr[n]);
    }
    if (mode == 3u) {
        md_code(ar, ai, fb, top);
        memcpy(br, ar, sizeof br); memcpy(bi, ai, sizeof bi);
    } else if (mode == 0u) {
        md_code(ar, ai, fb * 0.8, top);
        md_code(br, bi, fb * 0.2, 47u);                  /* (the side: a fifth of the bits, nothing over 4 kHz) */
    } else {
        md_code(ar, ai, fb * 0.5, top);
        md_code(br, bi, fb * 0.5, top);
    }
    for (k = 0; k <= MD_N / 2u; k++) {
        uint32_t n = (MD_N - k) % MD_N;
        zr[k] = ar[k] - bi[k]; zi[k] = ai[k] + br[k];
        if (k && k < MD_N / 2u) { zr[n] = ar[k] + bi[k]; zi[n] = br[k] - ai[k]; }
    }
    md_fft(zr, zi, 1);
    for (i = 0; i < MD_N; i++) {
        float a = zr[i] / MD_N * md_win[i], b = zi[i] / MD_N * md_win[i];
        if (mode == 0u) { float l = a + b, r = a - b; a = l; b = r; }
        if (i < MD_H) {
            md_buf[(md_w + i) % MD_BUF][0] = md_ola[i][0] + a;
            md_buf[(md_w + i) % MD_BUF][1] = md_ola[i][1] + b;
        } else {
            md_ola[i - MD_H][0] = a;
            md_ola[i - MD_H][1] = b;
        }
    }
    md_w += MD_H;
}
static void md_render(uint32_t n)
{
    static const double SPD[7] = {0.80, 0.85, 0.90, 0.95, 1.0, 1.05, 1.10};
    uint32_t k, mode = vap_md_mode(), snd = vap_md_sound(), out = vap_md_out();
    double sp = SPD[vap_md_speed()];
    if (!md_init) {
        for (k = 0; k < MD_N / 2u; k++) { md_cos[k] = (float)sin_d(0.25 + (double)k / MD_N); md_sin[k] = (float)sin_d((double)k / MD_N); }
        for (k = 0; k < MD_N; k++) md_win[k] = (float)sin_d(0.5 * (double)k / MD_N);   /* (sqrt-Hann: in and out, Hann's sum) */
        md_init = 1;
    }
    if (md_was != 1u) {                                  /* (a fresh disc) */
        memset(md_in, 0, sizeof md_in); memset(md_ola, 0, sizeof md_ola); memset(md_bz, 0, sizeof md_bz);
        memset(md_fz, 0, sizeof md_fz);                  /* (every filter from rest: no pop on switching) */
        md_lim = 0;
        md_w = md_g0 = md_g1 = md_t = 0;
        md_rp = 0;
        md_fill = 0;
        md_was = 1u;
    }
    if (snd != md_snd) {                                 /* MEGA BASS: an RBJ low shelf, 90 Hz, S 1 */
        double g = snd ? (snd == 1u ? 8.0 : 14.0) : 0.0, A = pow(10.0, g / 40.0), w = 90.0 / FS, cs = sin_d(0.25 + w), sn = sin_d(w),
               al = sn / 2.0 * sqrt(2.0), sa = 2.0 * sqrt(A) * al, a0 = (A + 1) + (A - 1) * cs + sa;
        md_bass[0] = A * ((A + 1) - (A - 1) * cs + sa) / a0;
        md_bass[1] = 2 * A * ((A - 1) - (A + 1) * cs) / a0;
        md_bass[2] = A * ((A + 1) - (A - 1) * cs - sa) / a0;
        md_bass[3] = -2 * ((A - 1) + (A + 1) * cs) / a0;
        md_bass[4] = ((A + 1) + (A - 1) * cs - sa) / a0;
        md_snd = snd;
    }
    if (snd == 3u && mode == 3u)                         /* (V-UP: off in MONO, as the hardware locks it out) */
        snd = 0;
    md_filters(mode, snd);
    for (k = 0; k < n; k++) {
        float v[2];
        uint32_t c;
        if (sp == 1.0) {                                 /* (100 %: straight through) */
            uint32_t p = (uint32_t)md_rp;
            while (md_w < p + 1u)
                md_frame(mode);
            v[0] = md_buf[p % MD_BUF][0];
            v[1] = md_buf[p % MD_BUF][1];
            md_rp += 1.0;
            md_g0 = (uint32_t)md_rp;
            md_g1 = md_g0;
            md_t = 0;
        } else {                                         /* (grains of 2 MD_GH, a new one every MD_GH out, read at the pitch) */
            uint32_t a = md_g0 + md_t, b = md_g1 + md_t + MD_GH;
            float wa = (float)(0.5 - 0.5 * sin_d(0.25 + md_t / (2.0 * MD_GH))), wb = 1.0f - wa;
            while (md_w < (a > b ? a : b) + 1u)
                md_frame(mode);
            v[0] = wa * md_buf[a % MD_BUF][0] + wb * md_buf[b % MD_BUF][0];
            v[1] = wa * md_buf[a % MD_BUF][1] + wb * md_buf[b % MD_BUF][1];
            if (++md_t == MD_GH) {
                md_t = 0;
                md_g1 = md_g0;
                md_rp += sp * MD_GH;
                md_g0 = (uint32_t)md_rp;
            }
        }
        {
            /* (Nov 29) the codec's edge, LP4's joint stereo; SOUND; then PHONES (the 1.5 V amp) or the SPEAKER */
            double x[2], m, sd;
            for (c = 0; c < 2u; c++)
                x[c] = MDQ(MDF_LP2, c, MDQ(MDF_LP1, c, v[c]));
            if (mode == 0u) {                            /* LP4: the side above 3.5 kHz summed away, the lows kept apart */
                m = 0.5 * (x[0] + x[1]); sd = 0.5 * (x[0] - x[1]);
                sd -= MDQ(MDF_JS, 0, sd);
                x[0] = m + sd; x[1] = m - sd;
            }
            if (snd == 1u || snd == 2u) {                /* MEGA BASS 1 / 2 (a little of the boost given back: louder, not 13 dB louder) */
                for (c = 0; c < 2u; c++) {
                    double y = MDQ(MDF_S60, c, x[c]);
                    if (snd == 1u)
                        y = MDQ(MDF_S35, c, y);
                    x[c] = MDQ(MDF_SHS, c, y) * (snd == 1u ? 0.79 : 0.56);
                }
                if (snd == 1u) {                         /* SOUND 1's limiter: 2 ms in, 80 ms out, at the amp's 0.9 */
                    double pk = fabs(x[0]) > fabs(x[1]) ? fabs(x[0]) : fabs(x[1]), g;
                    pk *= MD_AMP;
                    md_lim += (pk - md_lim) * (pk > md_lim ? 1.0 - exp(-1.0 / (0.002 * FS)) : 1.0 - exp(-1.0 / (0.080 * FS)));
                    g = md_lim > 0.9 ? 0.9 / md_lim : 1.0;
                    x[0] *= g; x[1] *= g;
                }
            } else if (snd == 3u) {                      /* V-UP: the rumble cut, the voice's presence, the side +4.5 dB in 800 Hz .. 6 kHz */
                for (c = 0; c < 2u; c++)
                    x[c] = MDQ(MDF_VPK, c, MDQ(MDF_VHP, c, x[c]));
                m = 0.5 * (x[0] + x[1]); sd = 0.5 * (x[0] - x[1]);
                sd += 0.6788 * MDQ(MDF_VSB, 0, sd);
                x[0] = m + sd; x[1] = m - sd;
            }
            if (out) {                                   /* the 28 mm SPEAKER: mono, 340 Hz .. 4.8 kHz, the case's peak, the cone's
                                                         * give (soft, a little lopsided); 6 dB of make-up: the band is thin */
                double y = 0.5 * (x[0] + x[1]);
                y = MDQ(MDF_KH1, 0, MDQ(MDF_KHP, 0, y));
                y = MDQ(MDF_KL1, 0, MDQ(MDF_KLP, 0, MDQ(MDF_KPK, 0, y)));
                y *= 2.0 * MD_AMP;
                y = y > 0 ? tanh(y * 1.1) / 1.1 : tanh(y * 0.9) / 0.9;
                out_l[k] = out_r[k] = (float)(y / MD_AMP);
            } else
                for (c = 0; c < 2u; c++) {               /* PHONES: the 1.5 V amp's rails, 6 dB over the device's usual peaks (VOLUME
                                                         * at its start): soft from 0.8 of them (SOUND 2: 0.71, -3 dB: it crunches),
                                                         * the negative side a little later (the rail's lopsided give), flat at 0.98;
                                                         * the volume wheel's channels 0.4 dB apart; heard at the level it came in */
                    double t = (c ? 1.0233 : 0.9772) * x[c] * MD_AMP, kn = snd == 2u ? 0.71 : 0.8, ay;
                    if (t < 0) kn += 0.04;
                    ay = t < 0 ? -t : t;
                    if (ay > kn)
                        ay = kn + (0.98 - kn) * tanh((ay - kn) / (0.98 - kn));
                    (c ? out_r : out_l)[k] = (float)((t < 0 ? -ay : ay) / MD_AMP);
                }
        }
    }
}
/* (tests) frames of one's own into the ring, in place of the device's: VAPOR measured on a test signal */
static float web_feed_b[2048];
EXPORT float *web_feed_buf(void) { return web_feed_b; }
EXPORT uint32_t web_feed(uint32_t n)                    /* (the frames taken: the ring holds RING) */
{
    uint32_t i;
    for (i = 0; i < n && i < 1024u && ring_w - ring_r < RING - 1u; i++, ring_w++) {
        ring[(ring_w % RING) * 2u] = web_feed_b[2u * i];
        ring[(ring_w % RING) * 2u + 1u] = web_feed_b[2u * i + 1u];
    }
    return i;
}
/* VAPOR's kind (the page's drop-down): 0 CLEAN, 1 the FOSTEX at SLOW, 2 at SLOWER, 4 at REAL SPEED */
EXPORT void web_vapor_kind(uint32_t m)                  /* 0 CLEAN, 1 FOSTEX SLOW, 2 FOSTEX SLOWER, 3 MD-VE, 4 FOSTEX REAL SPEED */
{
    uint16_t a = (uint16_t)song.g[G_DRLVL], b = (uint16_t)song.g[G_DRREV], y = (uint16_t)song.g[G_SYNC];
    song.g[G_SYNC] = (int16_t)(m == 4u ? y | 0x8000u : y & ~0x8000u);
    song.g[G_INFO] = (int16_t)((uint32_t)(uint16_t)song.g[G_INFO] & ~0x0F00u);   /* (Dec 8: the kind's own speed till SPEED moves) */
    if (m == 4u)
        m = 1u;
    a = (uint16_t)(m == 1u || m == 2u ? a | 0x80u : a & ~0x80u);
    b = (uint16_t)(m == 2u || m == 3u ? b | 0x80u : b & ~0x80u);
    song.g[G_DRLVL] = (int16_t)a;
    song.g[G_DRREV] = (int16_t)b;
}

/* ---- Spelunkr: POLISH (Ed, Nov 25 2026: "some mastering options, maybe the option to put compression on one of the
 * tracks, a simple 3 channel EQ and an exciter with a handful of options for each"). The page's, not the song's
 * (index.html keeps them: this browser, SAVE's file, a song code), set here by web_polish(id, v):
 *   COMPRESS  on one track (k: NTRK order, NTRK = LEAD), in the device after its FX PAD and before its level (core.h
 *             POLISH_TRACK): STYLE GENTLE PUNCH SQUASH PUMP (ratio, attack, release, knee), AMOUNT (the threshold, 0
 *             .. -32 dB of a voice's full scale; make-up: as loud as it came in over ~2 s (up to
 *             +24 dB), so AMOUNT changes the feel, not the loudness), MIX (parallel: dry under it)
 *   EQ        on the master after VAPOR: LOW shelf 110 Hz, MID bell (MID AT 250 700 1.5k 3.5k Hz), HIGH shelf 7.5 kHz,
 *             -12 .. +12 dB each
 *   EXCITE    after the EQ: a band of the mix driven into a curve, only the harmonics it makes added back: AIR (over 5
 *             kHz, odd), SHINE (over 2.5 kHz, even), WARM (the mids, tube-like), BASS (the lows' harmonics, heard on
 *             small speakers); AMOUNT
 * With EQ or EXCITE on, a peak limiter at the end (-0.2 dB) catches what a boost pushes over. All off: nothing runs */
enum { PO_CON, PO_CTRK, PO_CSTY, PO_CAMT, PO_CMIX, PO_EON, PO_ELO, PO_EMID, PO_EHI, PO_EMF, PO_XON, PO_XMODE, PO_XAMT,
       PO_CPART, PO_SON, PO_SMASK, PO_SFEEL, PO_SAMT, PO_N };   /* (SIDECHAIN appended, Nov 25) */                   /* (CPART appended, Nov 25: 0 the whole track; on DRUMS 1 KICK, 2 SNARE; on PERC
                                            * 1 PERC 1, 2 PERC 2: core.h POLISH_VOICE) */
static int32_t pol[PO_N] = {0, 0, 0, 64, 127, 0, 0, 0, 0, 1, 0, 0, 48, 0, 0, 14, 1, 80};
static const int32_t POL_MAX[PO_N] = {1, NTRK, 3, 127, 127, 1, 12, 12, 12, 3, 1, 3, 127, 2, 1, (1 << (NTRK + 1)) - 2, 3, 127};
/* the part the compressor works on: 0 the whole track (CPART 0, not a kit track, or DRUMS playing another engine) */
static uint32_t pol_part_now(void)
{
    uint32_t k = (uint32_t)pol[PO_CTRK];
    if (!pol[PO_CPART] || !trk_is_kit(k) || !ENG_KIT(trk[k].engine % NENGINES))
        return 0;
    return (uint32_t)pol[PO_CPART];
}
/* a kit voice's part (1 KICK / PERC 1, 2 SNARE / PERC 2) when the compressor wants it on its own, else 0: on DRUMS
 * s[0] is the voice's lane (eng_cycle.c CK_KICK 0, CK_SNARE 1), on PERC its slot in bits 0-1 */
static uint32_t web_pol_part(uint32_t k, uint32_t s0, uint32_t kit)
{
    uint32_t want;
    if (!pol[PO_CON] || !pol[PO_CAMT] || k != (uint32_t)pol[PO_CTRK] || !kit || !(want = pol_part_now()))
        return 0;
    return (k == PERC_TRK ? (s0 & 3u) : s0) + 1u == want ? want : 0;
}
static const struct { float ratio, att, rel, knee; } PC_STY[4] = {
    {2.0f, 40.0f, 400.0f, 10.0f},          /* GENTLE: glue, barely there */
    {4.0f, 45.0f, 220.0f, 6.0f},           /* PUNCH: the attack let through, the body held */
    {10.0f, 3.0f, 90.0f, 3.0f},            /* SQUASH: flat and loud */
    {6.0f, 12.0f, 500.0f, 4.0f},           /* PUMP: a long release that breathes */
};
static float pc_env, pc_g, pc_grmin;       /* the detector, the gain reduction now (dB, <= 0), the deepest since the
                                             * guide's last look */
static float pc_pin, pc_pout, pc_mk = 1.0f; /* the make-up: the track's power in and out over ~2 s, its gain */
static uint32_t pc_last_ms, pc_k_was = 255u;   /* (the target: track x 4 + part) */
static float pol_ms(float ms) { return ms <= 0 ? 1.0f : 1.0f - expf(-1000.0f / (ms * (float)FS)); }
static void web_pol_comp(uint32_t k, uint32_t part, int32_t *b, int32_t *d, uint32_t n)
{
    float thr, R, W, ka, kr, gr2, ks, mix;
    uint32_t i, sty, tg = k * 4u + part;
    if (!pol[PO_CON] || k != (uint32_t)pol[PO_CTRK] || !pol[PO_CAMT] || part != pol_part_now())
        return;                                         /* (a part on its own: the track's own call passes it by) */
    sty = (uint32_t)pol[PO_CSTY] & 3u;
    if (tg != pc_k_was) {                               /* a new target: from rest */
        pc_env = pc_g = 0;
        pc_pin = pc_pout = 0;
        pc_mk = 1.0f;
    } else if (fm1_ms - pc_last_ms > 3u) {              /* silent a while (a drum between hits): let go as it would have */
        pc_env = 0;
        pc_g *= expf(-(float)(fm1_ms - pc_last_ms) / PC_STY[sty].rel);
    }
    pc_k_was = tg;
    pc_last_ms = fm1_ms;
    R = PC_STY[sty].ratio;
    W = PC_STY[sty].knee;
    thr = -32.0f * (float)pol[PO_CAMT] / 127.0f;
    ks = pol_ms(2000.0f);
    ka = pol_ms(PC_STY[sty].att);
    kr = pol_ms(PC_STY[sty].rel);
    gr2 = pol_ms(15.0f);                                  /* (the detector lets go quickly: the STYLE's release rules) */
    mix = (float)pol[PO_CMIX] / 127.0f;
    for (i = 0; i < n; i++) {
        float x = (float)b[i] * (1.0f / 32768.0f), a = fabsf(x), lv, ov, g, y;
        if (d)
            a += fabsf((float)d[i] * (1.0f / 32768.0f));
        pc_env = a > pc_env ? a : pc_env + (a - pc_env) * gr2;   /* (peak: at once up, ~15 ms down) */
        lv = 20.0f * log10f(pc_env + 1e-6f);
        ov = lv - thr;
        if (2.0f * ov < -W)
            g = 0;
        else if (2.0f * fabsf(ov) <= W)
            g = (1.0f / R - 1.0f) * (ov + W * 0.5f) * (ov + W * 0.5f) / (2.0f * W);
        else
            g = (1.0f / R - 1.0f) * ov;
        pc_g += (g - pc_g) * (g < pc_g ? ka : kr);     /* (Ed, Nov 25: "loosen it up": every STYLE's attack and release longer) */
        if (pc_g < pc_grmin)
            pc_grmin = pc_g;
        y = powf(10.0f, pc_g * 0.05f);
        pc_pin += (x * x - pc_pin) * ks;               /* make-up: as loud as it came in, over ~2 s (AMOUNT changes the
                                                         * feel, not the loudness) */
        pc_pout += (x * x * y * y - pc_pout) * ks;
        if (pc_pout > 1e-9f) {
            float w = sqrtf(pc_pin / pc_pout);
            pc_mk += ((w > 16.0f ? 16.0f : w < 1.0f ? 1.0f : w) - pc_mk) * ks;
        }
        y *= pc_mk;
        y = mix * y + (1.0f - mix);
        b[i] = (int32_t)((float)b[i] * y);
        if (d)
            d[i] = (int32_t)((float)d[i] * y);
    }
}

/* a biquad (RBJ), one channel's state */
typedef struct { float b0, b1, b2, a1, a2; } bq_t;
typedef struct { float x1, x2, y1, y2; } bqs_t;
static inline float bq_run(const bq_t *q, bqs_t *s, float x)
{
    float y = q->b0 * x + q->b1 * s->x1 + q->b2 * s->x2 - q->a1 * s->y1 - q->a2 * s->y2;
    s->x2 = s->x1; s->x1 = x; s->y2 = s->y1; s->y1 = y;
    return y;
}
enum { BQ_LP, BQ_HP, BQ_PEAK, BQ_LSH, BQ_HSH };
static void bq_make(bq_t *q, int type, float f, float Q, float db)
{
    float A = powf(10.0f, db / 40.0f), w = 6.2831853f * f / (float)FS, c = cosf(w), sn = sinf(w), al = sn / (2.0f * Q);
    float b0, b1, b2, a0, a1, a2, sq = 2.0f * sqrtf(A) * al;
    switch (type) {
    case BQ_LP: b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
    case BQ_HP: b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
    case BQ_PEAK: b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; break;
    case BQ_LSH:
        b0 = A * ((A + 1) - (A - 1) * c + sq); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - sq);
        a0 = (A + 1) + (A - 1) * c + sq; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - sq; break;
    default:
        b0 = A * ((A + 1) + (A - 1) * c + sq); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - sq);
        a0 = (A + 1) - (A - 1) * c + sq; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - sq; break;
    }
    q->b0 = b0 / a0; q->b1 = b1 / a0; q->b2 = b2 / a0; q->a1 = a1 / a0; q->a2 = a2 / a0;
}
static const float EQ_MIDF[4] = {250.0f, 700.0f, 1500.0f, 3500.0f};
static bq_t eq_q[3];
static bqs_t eq_s[3][2];
static int32_t eq_key = -1;
/* EXCITE: per mode the band in (HP, LP; 0 none), the curve's drive and lean (even harmonics), the band out (HP, LP),
 * how much of what it makes goes back */
static const struct { float hp, lp, drive, fund, lean, ohp, olp, gain; } XM[4] = {   /* (fund: the curve's own
                                                         * fundamental at that drive, taken back out) */
    {5000.0f, 0.0f, 4.0f, 1.24f, 0.0f, 5000.0f, 0.0f, 1.0f},          /* AIR */
    {2500.0f, 0.0f, 3.0f, 1.21f, 0.5f, 2500.0f, 0.0f, 0.9f},          /* SHINE */
    {180.0f, 1600.0f, 1.8f, 1.08f, 0.9f, 300.0f, 5000.0f, 1.0f},      /* WARM */
    {0.0f, 120.0f, 1.6f, 1.04f, 1.0f, 110.0f, 450.0f, 1.6f},          /* BASS */
};
static bq_t xq[4];                          /* in HP, in LP, out HP, out LP */
static bqs_t xs[4][2];
static int32_t xq_mode = -1;
static float lim_g = 1.0f;
static uint32_t pol_was_on;
static float xenv[2];                      /* EXCITE: the band's level, per side (the curve sees it at ~1) */
static inline float xcurve(float v, float lean) { float t = tanhf(v); return t + lean * (t * t - 0.5f); }
static void pol_master_on(float *out_l, float *out_r, uint32_t n)   /* (the output; ANALOG VAPOR: the tape's input) */
{
    uint32_t i, j, eq = pol[PO_EON] && (pol[PO_ELO] | pol[PO_EMID] | pol[PO_EHI]), xc = pol[PO_XON] && pol[PO_XAMT];
    if (!eq && !xc) {
        if (pol_was_on) {                               /* (off: from rest next time) */
            memset(eq_s, 0, sizeof eq_s);
            memset(xs, 0, sizeof xs);
            lim_g = 1.0f;
            pol_was_on = 0;
        }
        return;
    }
    pol_was_on = 1;
    if (eq) {
        int32_t key = (pol[PO_ELO] + 12) | (pol[PO_EMID] + 12) << 5 | (pol[PO_EHI] + 12) << 10 | pol[PO_EMF] << 15;
        if (key != eq_key) {
            bq_make(&eq_q[0], BQ_LSH, 110.0f, 0.707f, (float)pol[PO_ELO]);
            bq_make(&eq_q[1], BQ_PEAK, EQ_MIDF[pol[PO_EMF] & 3], 0.9f, (float)pol[PO_EMID]);
            bq_make(&eq_q[2], BQ_HSH, 7500.0f, 0.707f, (float)pol[PO_EHI]);
            eq_key = key;
        }
        for (i = 0; i < n; i++)
            for (j = 0; j < 3u; j++) {
                out_l[i] = bq_run(&eq_q[j], &eq_s[j][0], out_l[i]);
                out_r[i] = bq_run(&eq_q[j], &eq_s[j][1], out_r[i]);
            }
    }
    if (xc) {
        uint32_t m = (uint32_t)pol[PO_XMODE] & 3u;
        float amt = (float)pol[PO_XAMT] / 127.0f, g = XM[m].gain * amt, dr = XM[m].drive, xatt = pol_ms(1.0f), xrel = pol_ms(40.0f);
        if ((int32_t)m != xq_mode) {
            if (XM[m].hp > 0) bq_make(&xq[0], BQ_HP, XM[m].hp, 0.707f, 0);
            if (XM[m].lp > 0) bq_make(&xq[1], BQ_LP, XM[m].lp, 0.707f, 0);
            if (XM[m].ohp > 0) bq_make(&xq[2], BQ_HP, XM[m].ohp, 0.707f, 0);
            if (XM[m].olp > 0) bq_make(&xq[3], BQ_LP, XM[m].olp, 0.707f, 0);
            memset(xs, 0, sizeof xs);
            xenv[0] = xenv[1] = 0;
            xq_mode = (int32_t)m;
        }
        for (i = 0; i < n; i++) {
            float *o[2] = {&out_l[i], &out_r[i]};
            for (j = 0; j < 2u; j++) {
                float v = *o[j], h;
                if (XM[m].hp > 0) v = bq_run(&xq[0], &xs[0][j], v);
                if (XM[m].lp > 0) v = bq_run(&xq[1], &xs[1][j], v);
                {                                 /* the band at ~1 (its level followed), driven, only what the curve
                                                         * made kept, back at the band's level: the same colour loud or soft */
                    float a = fabsf(v), u;
                    xenv[j] += (a - xenv[j]) * (a > xenv[j] ? xatt : xrel);
                    u = v / (xenv[j] + 1e-4f);
                    h = (xcurve(u * dr, XM[m].lean) - XM[m].fund * u) * 0.5f * xenv[j];
                }
                if (XM[m].ohp > 0) h = bq_run(&xq[2], &xs[2][j], h);
                if (XM[m].olp > 0) h = bq_run(&xq[3], &xs[3][j], h);
                *o[j] += h * g * 2.0f;
            }
        }
    }
    {                                                   /* the limiter: instant down, ~120 ms back */
        float rel = pol_ms(120.0f);
        for (i = 0; i < n; i++) {
            float a = fabsf(out_l[i]) > fabsf(out_r[i]) ? fabsf(out_l[i]) : fabsf(out_r[i]), want = a * lim_g > 0.977f ? 0.977f / a : 1.0f;
            if (want < lim_g)
                lim_g = want;
            else
                lim_g += (1.0f - lim_g) * rel;
            out_l[i] *= lim_g;
            out_r[i] *= lim_g;
        }
    }
}
static void pol_master(uint32_t n) { pol_master_on(out_l, out_r, n); }
/* SIDECHAIN (Ed, Nov 25: "the side chain option inside the Polish menu"): the tracks in SMASK (bit k, NTRK order; bit
 * NTRK LEAD; DRUMS, whose kick it follows, never) dip at every kick of DRUMS (core.h duck_kick: the kit's KICK lane, any
 * note of another engine there; heard or not) and come back over a part of the beat, so it follows the tempo. FEEL:
 * TIGHT (a 16th, straight back), CLASSIC (an 8th, curved), PUMP (a quarter: the whole beat breathes), SWELL (a quarter,
 * held down, then up). AMOUNT: how deep (127: -20 dB at the kick). Into the dip in ~2 ms (no click) */
static const struct { float beats, pow, hold; } SC_FEEL[4] = {{0.25f, 1.0f, 0.0f}, {0.5f, 2.0f, 0.0f}, {1.0f, 1.6f, 0.1f},
                                                             {1.0f, 0.7f, 0.45f}};
static float sc_g[NTRK + 1] = {1, 1, 1, 1, 1, 1}, sc_min = 1.0f;   /* each track's gain now; the deepest since the guide's look */
static void web_pol_side(uint32_t k, int32_t *b, int32_t *d, uint32_t n)
{
    uint32_t i, f;
    float len, depth, down = pol_ms(2.0f);
    if (!pol[PO_SON] || !((pol[PO_SMASK] >> k) & 1u) || !pol[PO_SAMT] || !duck_seen) {
        sc_g[k] = 1.0f;
        return;
    }
    f = (uint32_t)pol[PO_SFEEL] & 3u;
    len = SC_FEEL[f].beats * (float)beat_samples();
    depth = 1.0f - powf(10.0f, -20.0f * (float)pol[PO_SAMT] / 127.0f / 20.0f);   /* (the gain at the kick: -0 .. -20 dB) */
    for (i = 0; i < n; i++) {
        float x = (float)(uint32_t)(rondo_clock - duck_at + i) / len, dip, g;
        if (x >= 1.0f)
            dip = 0;
        else if (x < SC_FEEL[f].hold)
            dip = 1.0f;
        else
            dip = powf(1.0f - (x - SC_FEEL[f].hold) / (1.0f - SC_FEEL[f].hold), SC_FEEL[f].pow);
        g = 1.0f - depth * dip;
        sc_g[k] = g < sc_g[k] ? sc_g[k] + (g - sc_g[k]) * down : g;   /* (down in ~2 ms, up as the curve) */
        if (sc_g[k] < sc_min)
            sc_min = sc_g[k];
        b[i] = (int32_t)((float)b[i] * sc_g[k]);
        if (d)
            d[i] = (int32_t)((float)d[i] * sc_g[k]);
    }
}
/* the track's POLISH in the device: the compressor (on the whole track), then the sidechain */
static void web_pol_track(uint32_t k, int32_t *b, int32_t *d, uint32_t n)
{
    web_pol_comp(k, 0u, b, d, n);
    if (k)
        web_pol_side(k, b, d, n);
}
EXPORT void web_polish(uint32_t id, int32_t v)
{
    int32_t lo;
    if (id >= PO_N)
        return;
    lo = id == PO_ELO || id == PO_EMID || id == PO_EHI ? -12 : 0;
    pol[id] = v < lo ? lo : v > POL_MAX[id] ? POL_MAX[id] : v;
}
EXPORT int32_t web_polish_get(uint32_t id) { return id < PO_N ? pol[id] : 0; }
EXPORT uint32_t web_polish_part(void) { return pol_part_now(); }   /* (the part it's on now: tests) */
/* ---- the user samples (Ed, Nov 22 2026): the page's SAMPLES panel loads them (IMA ADPCM at 22.05 kHz, made by the
 * page), here they play (core.h SPK_NU). Slot k: web_spk_clear(k) (silent at once: no voice reads a half-written
 * slot), the page writes the data at web_spk_data(k) (the whole sample, then each slice, each from a fresh ADPCM
 * state, at even byte offsets), the meta at web_spk_meta() (the whole's samples, its root in 1/16 semitones, the
 * slices' count, then each slice's byte offset and samples) and the name at web_spk_name(), then web_spk_commit(k).
 * They live in the page (its browser storage, the project file), not in the device's flash: a share link has none */
#define SPK_CAP (704u * 1024u)                       /* bytes a slot: ~32 s whole + its slices */
static uint8_t spk_pool[SPK_NU][SPK_CAP];
static uint32_t spk_meta[4 + 4 * SPK_NSLICE];          /* (the chops, then their reversed copies: REV) */
static char spk_nm[16];
static void spk_names(uint32_t k, const char *nm)
{
    uint32_t i, n = 0;
    for (i = 0; nm[i] && n < 8u; i++) {
        char c = nm[i] >= 'a' && nm[i] <= 'z' ? (char)(nm[i] - 32) : nm[i];
        if (c >= ' ' && c <= '~')
            spk_name[k][n++] = c;
    }
    if (!n) {
        static const char U[] = "USER ";
        for (n = 0; U[n]; n++)
            spk_name[k][n] = U[n];
        spk_name[k][n++] = (char)('1' + k);
    }
    spk_name[k][n] = 0;
    for (i = 0; i < n; i++)
        spk_chop[k][i] = spk_name[k][i];
    spk_chop[k][n] = ' ';
    spk_chop[k][n + 1] = 'C'; spk_chop[k][n + 2] = 'H'; spk_chop[k][n + 3] = 'O'; spk_chop[k][n + 4] = 'P';
    spk_chop[k][n + 5] = 0;
}
EXPORT uint8_t *web_spk_data(uint32_t k) { return spk_pool[k % SPK_NU]; }
EXPORT uint32_t web_spk_cap(void) { return SPK_CAP; }
EXPORT uint32_t *web_spk_meta(void) { return spk_meta; }
EXPORT char *web_spk_name(void) { return spk_nm; }
EXPORT void web_spk_clear(uint32_t k)
{
    uint32_t i;
    k %= SPK_NU;
    usr_nz[k] = usr_nz[SPK_NU + k] = usr_rnz[k] = 0;
    for (i = 0; i < SMP_UZ; i++)
        usr_zone[k][i].n = usr_zone[SPK_NU + k][i].n = 0;   /* (a voice on it ends: smp render's n) */
    for (i = 0; i < 8u; i++)
        spk_hit_n[k * 8u + i] = 0;
    spk_names(k, "");
    ui.force = 1;
}
/* 0: playing; 1: the meta out of range (the slot stays silent) */
EXPORT uint32_t web_spk_commit(uint32_t k)
{
    uint32_t n = spk_meta[0], ns = spk_meta[2], i, base;
    int32_t root = (int32_t)spk_meta[1];
    k %= SPK_NU;
    web_spk_clear(k);
    if (!n || (n + 1u) / 2u > SPK_CAP || ns > SPK_NSLICE || root < 0 || root > 127 * 16)
        return 1;
    for (i = 0; i < ns; i++)
        if (!spk_meta[5 + 2 * i] || (spk_meta[4 + 2 * i] & 1u) ||
            spk_meta[4 + 2 * i] + (spk_meta[5 + 2 * i] + 1u) / 2u > SPK_CAP)
            return 1;
    spk_nm[sizeof spk_nm - 1] = 0;
    spk_names(k, spk_nm);
    base = (uint32_t)(uintptr_t)spk_pool[k] - (uint32_t)(uintptr_t)SMP_DATA;   /* (zone offsets count from SMP_DATA) */
    usr_zone[k][0] = (smp_zone_t){base, n, n - 1u, n - 1u, 32768u, (int16_t)root, 0, 0, 0, 127, 0};
    for (i = 0; i < ns; i++) {
        uint32_t off = spk_meta[4 + 2 * i], sn = spk_meta[5 + 2 * i], key = SPK_CHOP_KEY + i;
        usr_zone[SPK_NU + k][i] = (smp_zone_t){base + off, sn, sn - 1u, sn - 1u, 32768u, (int16_t)(key * 16u), 0, 0,
                                               (uint8_t)key, (uint8_t)key, 0};
        if (i < 8u) {
            spk_hit_d[k * 8u + i] = spk_pool[k] + off;
            spk_hit_n[k * 8u + i] = sn;
        }
    }
    usr_nz[SPK_NU + k] = (uint8_t)ns;
    usr_nz[k] = 1;
    if (spk_meta[3] == ns && ns) {                   /* REV: the chops turned, when the slot had the room for them */
        uint32_t ok = 1;
        for (i = 0; i < ns; i++) {
            uint32_t off = spk_meta[4 + 2 * (ns + i)], sn = spk_meta[5 + 2 * (ns + i)];
            if (!sn || (off & 1u) || off + (sn + 1u) / 2u > SPK_CAP)
                ok = 0;
        }
        for (i = 0; ok && i < ns; i++) {
            uint32_t off = spk_meta[4 + 2 * (ns + i)], sn = spk_meta[5 + 2 * (ns + i)], key = SPK_CHOP_KEY + i;
            usr_rzone[k][i] = (smp_zone_t){base + off, sn, sn - 1u, sn - 1u, 32768u, (int16_t)(key * 16u), 0, 0,
                                           (uint8_t)key, (uint8_t)key, 0};
        }
        usr_rnz[k] = (uint8_t)(ok ? ns : 0u);
    }
    return 0;
}
/* MATCH TEMPO (Ed, Dec 2 2026): slot k's speed, Q16 of its 22.05 kHz over 44.1 kHz (32768: as recorded), a trim of a
 * percent or so so a loop is whole bars at a whole BPM; every zone of the slot, the chops and their REV too */
EXPORT void web_spk_rate(uint32_t k, uint32_t rate)
{
    uint32_t i;
    k %= SPK_NU;
    rate = rate < 29491u ? 29491u : rate > 36045u ? 36045u : rate;   /* (+-10 %) */
    usr_zone[k][0].rate = rate;
    for (i = 0; i < SMP_UZ; i++)
        usr_zone[SPK_NU + k][i].rate = usr_rzone[k][i].rate = rate;
}
/* the recorder's timing (seq.c rec_lag, rec_snap): the samples the page's audio is heard late by; SNAP on the step */
EXPORT void web_rec_timing(uint32_t lag, uint32_t snap)
{
    rec_lag = lag > 22050u ? 22050u : lag;
    rec_snap = snap ? 1u : 0u;
}
static void spk_boot(void)
{
    uint32_t k;
    for (k = 0; k < SPK_NU; k++)
        if (!usr_nz[k])
            spk_names(k, "");
}
EXPORT uint32_t web_spk_used(uint32_t k) { return usr_nz[k % SPK_NU]; }
/* the selected track plays user sample k: as 0 a synth (the whole, pitched), 1 chops (a slice a key from C3), 2 a kit
 * (slices 1..8 on the rows, every lane): the sound starts from UPRIGHT's (SAMPLE) / CRATE's (the kit) */
EXPORT void web_spk_use(uint32_t k, uint32_t mode)
{
    track_t *t = TSEL;
    uint32_t l;
    k %= SPK_NU;
    if (mode == 2u) {
        set_engine_of(t, ENGI_CKIT);
        apply_preset_to(t, 40);                      /* (CRATE: no fade, the hits as they are) */
        for (l = 0; l < 4u; l++)
            t->p[P_LN4 + l] = (int16_t)(CKM_N + FK_NOLD + k);
    } else if (mode == 3u && t->eng_req % NENGINES == ENGI_SAMPLE && smp_is_chop(t)) {
        if (smp_bank_b(t) >= SPK_NU) {               /* (a new BANK B: its effects off) */
            t->p[P_LN4] = 64;
            t->p[P_LN5] = t->p[P_LN6] = t->p[P_LN7] = 0;
        }
        t->p[P_LN3] = (int16_t)k;                    /* BANK B (Nov 27): this sample's chops on C4..B4, BANK A's stay */
    } else {
        uint32_t chop = mode != 0u, keep = chop && t->eng_req % NENGINES == ENGI_SAMPLE && smp_is_chop(t);
        int16_t b = keep ? t->p[P_LN3] : 127;        /* (BANK A over a chop track: its BANK B stays) */
        if (chop && !keep) {                         /* (a new chop track: BANK A's effects off) */
            t->p[P_E1] = t->p[P_E2] = t->p[P_E6] = 0;
            t->p[P_LN0] = 0;
        }
        if (!keep) {
            set_engine_of(t, ENGI_SAMPLE);
            apply_preset_to(t, 9);                   /* (UPRIGHT: clean) */
            t->p[P_E3] = 0;                          /* (no loop) */
        }
        t->p[P_E0] = (int16_t)(SMP_NSETS + (chop ? SPK_NU : 0u) + k);
        t->p[P_LN3] = b;                             /* (mode 3 on a track that plays no chops: BANK A, none in B) */
        if (chop)
            t->p[P_REL] = 20;
    }
    ui.force = 1;
}
/* PADS (Ed, Nov 27 2026: the chops "in a grid ... adjacent to an MPC ... something kinda like" the Koala app): a pad
 * the page's PADS view taps, as a MIDI keyboard's note on the picked track (midi_control.c: played, recorded under
 * REC, its own one-shot to the chop's end mark), on channel 16 of its own so a keyboard's notes and the pads' never
 * share an owner; the song's ROUT as it was after. note: C3.. BANK A, C4.. BANK B; vel 0 lets go */
EXPORT void web_chop_pad(uint32_t note, uint32_t vel)
{
    int16_t r = song.g[G_ROUTE];
    song.g[G_ROUTE] = ROUTE_SEL;
    midi_note_event(15u, note & 127u, vel & 127u);
    song.g[G_ROUTE] = r;
}
/* a chop bank's effects (Ed, Nov 27 2026: "adjust the pitch, reverse, bit crush and saturate all the chops in that
 * bank ... pitch effects time 1:1 ... just like an old sp-303"): bank 0 A, 1 B; id 0 PITCH (-12..12 semitones: the rate,
 * so the time with it), 1 REV (0 / 1), 2 CRUSH (0..120), 3 SAT (0..120); on the picked track (eng_sample.c smp_fx) */
EXPORT void web_chop_fx(uint32_t bank, uint32_t id, int32_t v)
{
    track_t *t = TSEL;
    static const uint8_t A[4] = {P_E1, P_LN0, P_E2, P_E6}, B[4] = {P_LN4, P_LN5, P_LN6, P_LN7};
    if (t->eng_req % NENGINES != ENGI_SAMPLE || !smp_is_chop(t) || id > 4u || (bank && id < 4u && smp_bank_b(t) >= SPK_NU))
        return;
    if (id == 4u) {                                  /* (Dec 1) CUT: a chop stops the one before (both banks): P_LN1 */
        t->p[P_LN1] = (int16_t)(v ? 127 : 0);
        ui.force = 1;
        return;
    }
    v = id == 0u ? clamp(v, -12, 12) : id == 1u ? (v ? 1 : 0) : clamp(v, 0, 120);
    t->p[(bank ? B : A)[id]] = (int16_t)(id == 0u && bank ? v + 64 : v);
    ui.force = 1;
}
/* the selected track's chops sounding now: bit i BANK A's chop i, bit 12 + i BANK B's (the PADS view lights them) */
static uint32_t web_chops_on(void)
{
    const track_t *t = TSEL;
    uint32_t i, m = spk_struck[song.sel % NTRK];
    spk_struck[song.sel % NTRK] = 0;
    if (t->engine != ENGI_SAMPLE || !smp_is_chop(t))
        return 0;
    for (i = 0; i < NVOICE; i++) {
        const voice_t *v = &t->v[i];
        uint32_t z = (uint32_t)v->s[4];
        if (v->active && (z & 0x8000u) && ((z >> 5) & 31u) >= SPK_NU && !v->s[6])
            m |= 1u << ((z & 31u) + (z & SMP_ZI_BANKB ? SPK_BANK : 0u));
    }
    return m;
}
/* the selected track's chop banks: A's slot + 1 (0: not a chop track), B's slot + 1 << 8 (0: none) (the page's) */
EXPORT uint32_t web_spk_banks(void)
{
    const track_t *t = TSEL;
    uint32_t a, b;
    if (t->eng_req % NENGINES != ENGI_SAMPLE || !smp_is_chop(t))
        return 0;
    a = ((uint32_t)t->p[P_E0] % SMP_NALL - SMP_NSETS - SPK_NU) % SPK_NU + 1u;
    b = smp_bank_b(t) < SPK_NU ? smp_bank_b(t) + 1u : 0u;
    return a | b << 8;
}

/* the user samples the song plays (the page's SHARE takes only these): bit k for slot k, from every track's sound and
 * the synth tracks' B sides (a pattern keeps only steps and timing, so the sounds are all here). SAMPLE's SET past the
 * built-in sets is slot k whole, then slot k's CHOP; the KIT's lane MODEL past the sampled sets is slot k's kit */
static uint32_t spk_of_sound(uint32_t eng, const int16_t *p)
{
    uint32_t m = 0, l;
    if (eng == ENGI_SAMPLE && p[P_E0] >= (int16_t)SMP_NSETS && p[P_E0] < (int16_t)(SMP_NSETS + 2u * SPK_NU))
        m |= 1u << ((uint32_t)(p[P_E0] - (int16_t)SMP_NSETS) % SPK_NU);
    if (eng == ENGI_SAMPLE && p[P_E0] >= (int16_t)(SMP_NSETS + SPK_NU) && p[P_E0] < (int16_t)(SMP_NSETS + 2u * SPK_NU) &&
        p[P_LN3] >= 0 && p[P_LN3] < (int16_t)SPK_NU)
        m |= 1u << (uint32_t)p[P_LN3];               /* (a chop track's BANK B) */
    if (eng == ENGI_CKIT)
        for (l = 0; l < 4u; l++)
            if (p[P_LN4 + l] >= (int16_t)(CKM_N + FK_NOLD) && p[P_LN4 + l] < (int16_t)(CKM_N + FK_NOLD + SPK_NU))
                m |= 1u << (uint32_t)(p[P_LN4 + l] - (int16_t)(CKM_N + FK_NOLD));
    return m;
}
EXPORT uint32_t web_spk_in_use(void)
{
    uint32_t k, m = 0;
    for (k = 0; k < NTRK; k++)
        m |= spk_of_sound(trk[k].eng_req % NENGINES, trk[k].p);
    for (k = 0; k < B_N; k++)
        if (bsr[k].s.on == 1)                           /* (a B side on; 2: off, kept for later) */
            m |= spk_of_sound(bsr[k].eng_req % NENGINES, bsr[k].s.p) | spk_of_sound(bsr[k].s.engine % NENGINES, bsr[k].s.p);
    return m;
}

/* ------------------------------------------------------------------ the page's shortcuts (Ed, Nov 22: out of the menus)
 * a track row's tools (SEQ held's: ui_tools.c tl_do, with its undo copy): 0 BEAT (a drum track), 1 RANDOM, 2 VARY
 * (COOK), 3 CLEAR, on track k (selected first). 1 done (the screen says what), 0 not (it says why) */
EXPORT uint32_t web_tool(uint32_t k, uint32_t which)
{
    static const uint8_t TL[4] = {TL_BEAT, TL_RANDOM, TL_COOK, TL_CLEAR};
    const char *m;
    if (k >= NTRK || which > 3u)
        return 0;
    if (ph_focus && which == 3u) {                       /* LEAD focused: CLEAR its lane of this pattern (lead.c) */
        ui_message("LEAD CLEARED");
        (void)lead_clear();
        ui.force = 1;
        return 1;
    }
    lead_ulast = 0;
    bank_ulast = 0;
    jam_ulast = 0;
    if (k != song.sel)
        track_select(k);
    if (!tl_cell(&trk[k], TL[which])) {
        ui_message("BEAT: A DRUM TRACK'S");
        return 0;
    }
    if (!(m = tl_do(&trk[k], TL[which], 0)))
        return 0;
    ui_message(m);
    ui.force = 1;
    return 1;
}
/* UNDO (SAVE held's: a NEW / RANDOM just done, else the last load or tool, ui.c undo_swap; again: redo) */
static uint8_t web_undo_k;                             /* what the last UNDO undid: 1 GENERATE's re-roll, 2 a NEW (a
                                                        * fresh GENERATE, RANDOM), 3 a pattern, 4 LEAD, 5 a load, 6 JAM (tests, the page) */
EXPORT uint32_t web_undo_last(void) { return web_undo_k; }
static uint8_t gen_ok;                                 /* (GENERATE's re-roll undo: web_gen, below) */
static uint32_t gen_after;
static int gen_swap(void);
#include "../../firmware/src/jam.c"             /* the Spelunkr Groovebox: JAM, the player's moves kept with the song */
EXPORT uint32_t web_undo(void)
{
    if (chain_busy()) {
        ui_message("STOP TO UNDO");
        return 0;
    }
    web_undo_k = 0;
    if (gen_ok && autosave_sig() == gen_after && gen_swap()) {   /* GENERATE's re-roll the last thing done (again: redo) */
        ui_message("ACCOMPANIMENT: UNDO");
        web_undo_k = 1;
        return 1;
    }
    if (bank_undo()) {                                   /* a pattern copied / cleared / made the last thing done */
        web_undo_k = 3;
        ui.force = 1;
        return 1;
    }
    if (jam_undo()) {                                    /* a KEEP / CLEAR of the JAM lane the last thing done (jam.c) */
        ui_message("JAM: UNDO");
        web_undo_k = 6;
        ui.force = 1;
        return 1;
    }
    if (lead_undo()) {                                   /* LEAD's take or CLEAR the last thing done (lead.c) */
        ui_message("LEAD: UNDO");
        web_undo_k = 4;
        ui.force = 1;
        return 1;
    }
    if (new_undo())
        web_undo_k = 2;
    else {
        undo_swap();
        web_undo_k = 5;
    }
    ui.force = 1;
    return 1;
}
/* REC tapped while stopped (Ed, Nov 22: "a prompt ... if they want a metronome"): the page asked; c 1 with the
 * metronome (two bars counted in, then the clicks while it records), 0 without, 2 cancel (disarmed). The metronome as it
 * was comes back when the take is over (web_ms). REC armed while it already plays: no question, no metronome */
EXPORT void web_rec_go(uint32_t c)
{
    if (!web_rec_ask)
        return;
    web_rec_ask = 0;
    if (c == 2u) {
        song.rec = 0;
        ui.force = 1;
        return;
    }
    web_click_held = 1;
    web_rec_ran = 0;
    web_click_mode = (uint8_t)(c == 1u ? CLICK_ON : CLICK_OFF);
    web_cin_bars = (uint8_t)(c == 1u ? 2u : 0u);          /* (Ed, Nov 27: two bars counted in) */
    click_mode = web_click_mode;                          /* (now: the transport starts before the next frame's rp_apply) */
    cin_bars = web_cin_bars;
    transport_req = 1;
    ui.force = 1;
}
/* MIDI: 1 a keyboard plays the picked track (any channel), 0 the song's ROUT (POWER USER's MENU > MIDI) */
EXPORT void web_midi_sel_set(uint32_t on)
{
    web_midi_sel = (unsigned char)(on != 0);
    if (!on && web_route_was >= 0 && song.g[G_ROUTE] == ROUTE_SEL)
        song.g[G_ROUTE] = web_route_was;                 /* (by channel: the song's own ROUT again) */
    web_route_was = -1;
}
/* the tempo (40..240) and the swing (0..100), from the page's header */
EXPORT void web_tempo(uint32_t bpm) { song.g[G_BPM] = (int16_t)clamp((int32_t)bpm, GP[G_BPM].min, GP[G_BPM].max); ui.force = 1; }
EXPORT void web_swing(uint32_t v) { song.g[G_SWING] = (int16_t)clamp((int32_t)v, 0, 100); ui.force = 1; }
/* the key: ROOT (0..11), SCALE (params.c N_SCALE: 0 CHR = any note) and the keys kept in it (QNT SNAP) on the
 * melodic tracks (the kits' keys are their drums); the steps as they are */
EXPORT void web_key(uint32_t root, uint32_t scale, uint32_t snap)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        if (trk_is_kit(k))
            continue;
        trk[k].p[P_ROOT] = (int16_t)(root % 12u);
        trk[k].p[P_SCALE] = (int16_t)(scale % 16u);
        trk[k].p[P_QUANT] = (int16_t)(snap && scale ? 1 : 0);   /* (seq.c QN_SNAP: every key onto the scale) */
    }
    ui.force = 1;
}

EXPORT uint32_t web_rs_style(void) { return rsg.genre; }   /* the last RANDOM SONG's genre asked for (ST_*): tests */
EXPORT uint32_t web_rs_source(void) { return rsg.sty; }   /* .. and whose song it is (VAPORWAVE: another's) */
EXPORT void web_rs_salt(uint32_t x) { rs_salt = x; }   /* (the next RANDOM SONG's: the page's randomness, boot_song.c) */   /* the last RANDOM SONG's style (boot_song.c ST_*): tests */

/* NEW SONG (the page's button; the device's SAVE > TOOLS > NEW + DEFAULT SOUNDS): every track cleared, the power-on
 * sounds; RANDOM SONG (MENU > SYSTEM > RANDOM SONG): a song rolled. The page has asked first, so no arming here; playing
 * stops first. Either can be undone: SAVE held */
EXPORT void web_new_song(uint32_t random)          /* 0 NEW, 1 RANDOM (any genre), 2 + g RANDOM in genre g (boot_song.c ST_*:
                                                    * the pop-up's GENRE, Nov 26 2026) */
{
    if (chain.running || chain.armed)
        chain_stop();
    if (song.playing)
        seq_stop();
    if (random) {
        rs_arm_t = (fm1_ms > 1u ? fm1_ms - 1u : 0u) | 1u;   /* (boot_song.c: confirmed. Not fm1_ms | 1: on an even ms that is
                                                    * a ms ahead, the roll not taken: every other RANDOM did nothing) */
        rs_genre = (uint8_t)(random >= 2u && random - 2u < ST_N ? random - 2u : RS_ANY);
        random_song();
        rs_genre = RS_ANY;
    } else {
        new_song(1);
        rs_fresh = 0;                              /* (a GENERATE / RANDOM after this NEW: its own roll, undone to this) */
    }
    lead_clear_all();                              /* (LEAD's lanes: the old song's) */
    jam_clear_all();                               /* (and its jam) */
    ui.force = 1;
}

/* GENERATE (Ed, Nov 29 2026: "a drop down for the genres and then have a drop down for a chosen key for the song to be
 * in. Under the drop down we can have buttons for Drums Perc Chords Bass and then users can select what they want
 * generated"; in PRESETS' place): the page writes six seeds (web_gen_seeds: the frame's, then DRUMS PERC CHORDS BASS
 * LEAD's, boot_song.c rs_seeds) and calls web_gen(genre ST_* or 255 any, key: root 0..11 (15 any) | 0 major / 1 minor
 * (3 any) << 4, parts: bit 0 DRUMS 1 PERC 2 CHORDS 3 BASS, fresh). Fresh: a new song of the genre and key, the parts
 * not ticked empty (with their sounds), SYNTH 3 and LEAD empty for the player's tune, undone as NEW is. Not fresh: the
 * same song's frame (its seeds), the ticked parts rolled again in every pattern, the rest as it was; undone by its own
 * copy (gen_swap). Either way the keys stay in key ("automatically tick the stay in key option") */
EXPORT uint32_t *web_gen_seeds(void) { return rs_seeds; }
/* (tests: the variety report) the last roll's plan: the parts' choices as numbers */
EXPORT const char *web_gen_plan(void)
{
    static char b[512];
    uint32_t h = 2166136261u, k, r;
    for (k = 0; k < 3u; k++)
        for (r = 0; r < 4u; r++)
            h = (h ^ (uint32_t)(rsg.prog[k][r].deg * 64 + rsg.prog[k][r].acc * 16 + rsg.prog[k][r].q * 4 + rsg.prog[k][r].inv)) * 16777619u;
    uint32_t h0 = 2166136261u;
    for (r = 0; r < 4u; r++)
        h0 = (h0 ^ (uint32_t)(rsg.prog[0][r].deg * 64 + rsg.prog[0][r].acc * 16 + rsg.prog[0][r].q * 4 + rsg.prog[0][r].inv)) * 16777619u;
    {
        uint32_t ha = 2166136261u;
        for (r = 0; r < chain_config.count; r++)
            for (k = 0; k <= NTRK; k++)
                ha = (ha ^ (k < NTRK ? chain_config.row[r].slot[k] : chain_config.row[r].repeat)) * 16777619u;
        snprintf(b, sizeof b, "{\"sty\":%u,\"bpm\":%u,\"swing\":%u,\"grv\":%u,\"half\":%u,\"kick\":[%u,%u,%u,%u],\"fill\":[%u,%u,%u,%u],"
                 "\"build\":%u,\"crhy\":%u,\"bmode\":%u,\"appr\":%u,\"hr\":%u,\"prog\":%u,\"minor\":%u,\"arr\":%u,\"rhy\":[%u,%u],\"snare\":%u,\"hat\":%u,\"prog0\":%u}",
                 rsg.sty, rsg.bpm, rsg.swing, rsg.grv, rsg.half, rsg.kick[0][0], rsg.kick[0][1], rsg.kick[1][0], rsg.kick[1][1],
                 rsg.fill[0], rsg.fill[1], rsg.fill[2], rsg.fill[3], rsg.build, rsg.crhy, rsg.bmode, rsg.appr, rsg.hr, h, rsg.minor,
                 ha, rsg.rhythm[0], rsg.rhythm[1], rsg.snare, rsg.hat, h0);
    }
    return b;
}
static project_store_t gen_copy __attribute__((section(".pool")));
static chain_pattern_t gen_pat[NBANK];
static uint8_t gen_used;
static int gen_snap(project_store_t *ps, chain_pattern_t *pp, uint8_t *used)
{
    project_capture(&proj_scratch);
    if (!proj_pack(ps, &proj_scratch))
        return 0;
    memcpy(pp, bank_pat, sizeof gen_pat);
    *used = bank.used;
    return 1;
}
static int gen_swap(void)                              /* (UNDO, then REDO: the re-roll and the song before change places) */
{
    static project_store_t now;
    static chain_pattern_t now_pat[NBANK];
    uint8_t now_used;
    uint32_t f;
    if (!gen_snap(&now, now_pat, &now_used))
        return 0;
    if (!proj_import(&proj_scratch, &gen_copy, sizeof gen_copy))
        return 0;
    proj_bound(&proj_scratch);
    if (project_restore_runtime(&proj_scratch))
        return 0;
    f = motion_guard();
    memcpy(bank_pat, gen_pat, sizeof gen_pat);
    bank.used = gen_used;
    bank.dirty = (uint8_t)((1u << NBANK) - 1u);
    bank.queue = CHAIN_OFF;
    bank_give(bank.cur);
    motion_unguard(f);
    memcpy(&gen_copy, &now, sizeof now);
    memcpy(gen_pat, now_pat, sizeof now_pat);
    gen_used = now_used;
    gen_after = autosave_sig();
    ui.force = 1;
    return 1;
}
/* ACCOMPANIMENT's instruments (Ed, Nov 30 2026: "pre-define instrumentation of their choice before it renders the song"):
 * track k's sound picked by the page before web_gen (engine << 8 | preset, + 1; 0: the genre's pick), put on by
 * web_gen after it writes the song, inside its undo (a fresh song: new_undo's copy; a re-roll: gen_snap's), and
 * forgotten. A kit for PERC keeps the two sounds the genre gave it, from the picked kit; a synth there is refused */
static uint16_t gen_force[NTRK];
EXPORT void web_gen_force(uint32_t k, uint32_t v) { if (k < NTRK) gen_force[k] = (uint16_t)v; }
static void gen_force_apply(void)
{
    uint32_t k, any = 0;
    for (k = 0; k < NTRK; k++) {
        uint32_t v = gen_force[k], e, p;
        track_t *t = &trk[k];
        if (!v)
            continue;
        any = 1;
        e = ((v - 1u) >> 8) % NENGINES;
        p = (v - 1u) & 255u;
        if (k == PERC_TRK && !ENG_KIT(e))
            continue;
        seq_release(t);
        if (k >= 1u && k <= B_N)                         /* (the picked sound alone: no B side) */
            b_set(t, 0);
        if (k == PERC_TRK) {
            int16_t s0 = t->p[PC_SND(0)], s1 = t->p[PC_SND(1)];
            if (t->eng_req != e)
                set_engine_of(t, e);
            apply_preset_to(t, p);
            t->p[PC_SND(0)] = s0;
            t->p[PC_SND(1)] = s1;
            t->p[PC_KIT(0)] = t->p[PC_KIT(1)] = (int16_t)p;
            pc_source(t, 0);
            pc_source(t, 1);
        } else {
            if (t->eng_req != e)
                set_engine_of(t, e);
            apply_preset_to(t, p);
        }
    }
    memset(gen_force, 0, sizeof gen_force);
    if (any) undo.trk = 0;                                       /* (these loads are the song's: UNDO undoes the song, not them) */
}
EXPORT void web_gen(uint32_t g, uint32_t key, uint32_t parts, uint32_t fresh)
{
    uint32_t k;
    if (chain.running || chain.armed)
        chain_stop();
    if (song.playing)
        seq_stop();
    rs_genre = (uint8_t)(g < ST_N ? g : RS_ANY);
    rs_key_root = (uint8_t)((key & 15u) < 12u ? key & 15u : RS_ANY);
    rs_key_minor = (uint8_t)(((key >> 4) & 3u) < 2u ? (key >> 4) & 3u : RS_ANY);
    rs_mask = (uint8_t)(parts & 15u);                    /* (never the lead: the player's) */
    if (fresh) {
        gen_ok = 0;
        rs_arm_t = (fm1_ms > 1u ? fm1_ms - 1u : 0u) | 1u;   /* (confirmed: web_new_song) */
        rs_given = 1;
        random_song();
        lead_clear_all();
        jam_clear_all();
    } else {
        gen_ok = (uint8_t)gen_snap(&gen_copy, gen_pat, &gen_used);
        jam_ulast = 0;
        rs_reroll();
        ui_message("ACCOMPANIMENT MADE");
    }
    gen_force_apply();
    for (k = 0; k < NTRK; k++)                         /* keys stay in key (as the page's tick, web_key): the player's tune */
        if (!trk_is_kit(k))
            trk[k].p[P_QUANT] = 1;
    if (fresh)
        nw.after = autosave_sig();                     /* (UNDO: the song generated is what's undone, project.c new_undo) */
    else
        gen_after = autosave_sig();
    rs_genre = RS_ANY;
    rs_key_root = rs_key_minor = RS_ANY;
    rs_mask = RP_ALL;
    ui.force = 1;
}
EXPORT uint32_t web_pat_sig(uint32_t p, uint32_t k)   /* (tests) a fingerprint of pattern p's track k: what plays (a rest's
                                                        * leftover bytes not counted) and its LEN */
{
    const chain_pattern_t *c = &bank_pat[p % NBANK];
    uint32_t h = 2166136261u, i, j;
#define PS_H(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    for (i = 0; i < NSTEP; i++) {
        const step_t *st = &c->step[k % NTRK][i];
        PS_H(st->time);
        if (st->time != ST_NOTE)
            continue;
        PS_H(st->n); PS_H(st->vel); PS_H(st->flags); PS_H(st->hit); PS_H(st->acc);
        for (j = 0; j < st->n && j < 4u; j++)
            PS_H(st->note[j]);
    }
#undef PS_H
    return h ^ (uint32_t)c->timing[k % NTRK][0];
}
EXPORT uint32_t web_pat_notes(uint32_t p, uint32_t k)  /* (tests) pattern p's track k: its steps that play */
{
    uint32_t i, n = 0;
    for (i = 0; i < NSTEP; i++)
        n += bank_pat[p % NBANK].step[k % NTRK][i].time == ST_NOTE;
    return n;
}
EXPORT uint32_t web_pat_step(uint32_t p, uint32_t k, uint32_t i)   /* (tests) a step: its first note | count << 8 | time << 16 */
{
    const step_t *st = &bank_pat[p % NBANK].step[k % NTRK][i % NSTEP];
    return st->note[0] | (uint32_t)st->n << 8 | (uint32_t)st->time << 16;
}
EXPORT uint32_t web_trk_sound(uint32_t k) { return (uint32_t)trk[k % NTRK].eng_req << 16 | trk[k % NTRK].preset; }   /* (tests) */
EXPORT void web_test_sound(uint32_t k, uint32_t e, uint32_t pi)   /* (tests: a track's engine and sound, POLY, 4 voices) */
{
    track_t *t = &trk[k % NTRK];
    set_engine_of(t, e);
    apply_preset_to(t, pi);
    t->p[P_VOICE] = V_POLY;
    t->p[P_VOICES] = 4;
}
EXPORT uint32_t web_trk_active(uint32_t k)               /* the track's sounding voices (tests: voices_test.mjs) */
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += trk[k % NTRK].v[i].active ? 1u : 0u;
    return n;
}
EXPORT uint32_t web_gen_info(void)                     /* the song's last roll: genre | its source << 8 | tonic << 16 | mode
                                                        * << 24 (tests, the page's line) */
{
    return rsg.genre | (uint32_t)rsg.sty << 8 | (uint32_t)(rsg.tonic % 12) << 16 | (uint32_t)rsg.mode << 24;
}

/* the beginner's device: 1 the screen's words plain and the in-depth pages hidden (the page's default), 0 the device's
 * words and every page (POWER USER): gfx.c ui_plain, ui_simple */
/* FX's job (Nov 25: "the Glitch effects ... tied to the Jam Pads button and if you're in any other menu and press the FX
 * button you get all the original effects"): on 1 a tap locks the FX keys (JAM PADS, the box), and open 1 locks them now;
 * on 0 FX opens the effects pages, and the FX keys locked open are let go */
EXPORT void web_fx_mode(uint32_t on, uint32_t open)
{
    web_fx_keys = on ? 1u : 0u;
    if (on && open && ui.lock != LAYER_FX && !ui.menu && !name_on()) {
        lys.nv.home = ui.home; lys.nv.page = ui.page; lys.nv.act = ui.act; lys.nv.seq = song.seq_mode; lys.nv.rec = song.rec;
        memcpy(lys.nv.fam, ui.fam_last, sizeof lys.nv.fam);
        ui.ly = (uint8_t)LAYER_FX;
        layer_lock(LAYER_FX, fm1_ms);
    } else if (!on && ui.lock == LAYER_FX)
        ui.lock = 0;
    ui.force = 1;
}
EXPORT uint32_t web_fx_locked(void) { return ui.lock == LAYER_FX; }   /* (tests) */
EXPORT void web_plain(uint32_t on) { ui_plain = ui_simple = on ? 1u : 0u; ui.force = 1; }   /* (and the in-depth pages hidden) */
EXPORT void web_vapor(uint32_t k, uint32_t v) { vap_set(k & 3u, v); }

/* n frames (<= 1024) into out_l / out_r: the device runs until they exist */
EXPORT void web_render(uint32_t n)
{
    uint32_t k, slow = vap_get(0), wow = vap_get(1), vinyl = vap_get(2), crush = vap_get(3), fos = vap_fostex();
    if (n > 1024u)
        n = 1024u;
    if (vap_md()) {                                    /* MD-VE: the MiniDisc */
        fos_was = 0;
        md_render(n);
        return;
    }
    md_was = 0;
    if (fos) {                                         /* THE FOSTEX: recorded, then played back slower (or at REAL SPEED) */
        uint32_t set = 0, st = vap_fos_step();          /* (Dec 8: the SPEED's step, 0 REAL SPEED .. 10 SLOWER) */
        fos_trim = pow(10.0, vap_trim_db() / 20.0);
        if (st != fos_step_was)
            fos_eq_step(st);
        double sp = fos_sp(st), f1 = 4.65 * sp, a1 = 0.0019 + (0.00095 - 0.0019) * fos_w, a2 = 0.0008 + (0.0012 - 0.0008) * fos_w,
               js = (0.00125 + (0.00139 - 0.00125) * fos_w) * FOS_JIT_NORM, nr = vap_nr() ? 0.5 : 2.0, wn = 3.77e-4 * nr, ln = 5.03e-3 * nr,
               hm = vap_nr() ? 0.25 : 1.0;   /* (the hiss, NR off: -105.9 dB/Hz white, -83.4 dB/Hz under 150 Hz: x sqrt(FS / 2);
                                               * Ed, Dec 6: BOLBY NR takes 75 % off the hiss and the hum, was half the hiss) */
        if (vap_eq_step(0) * 32u + vap_eq_step(1) != fos_peq_was) {   /* (EQ LO / HI turned: the shelves anew) */
            fos_peq_was = vap_eq_step(0) * 32u + vap_eq_step(1);
            fos_peq_set();
        }
        if (!fos_was) {                                /* (a fresh tape: its state cleared, four frames recorded; Dec 8:
                                                         * only when the deck comes on, the SPEED's steps move it on) */
            memset(fos_eq, 0, sizeof fos_eq);
            memset(fos_eq2, 0, sizeof fos_eq2);
            memset(fos_h, 0, sizeof fos_h);
            memset(fos_pz, 0, sizeof fos_pz);
            fos_pos = 0;
            fos_fill = 0;
            fos_was = fos;
        }
        while (fos_fill < 3u) {                        /* (the frames ahead: r, r + 1, r + 2) */
            while (ring_w - ring_r < 3u)
                web_ms();
            fos_record(set, ring_r + fos_fill, fos_h[1 + fos_fill]);
            fos_fill++;
        }
        for (k = 0; k < n; k++) {
            double f = fos_pos, dev, jit;
            uint32_t c;
            for (c = 0; c < 2u; c++) {                 /* (4-point cubic between the recorded frames) */
                double p0 = fos_h[0][c], p1 = fos_h[1][c], p2 = fos_h[2][c], p3 = fos_h[3][c];
                float v = (float)(p1 + 0.5 * f * (p2 - p0 + f * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + f * (3.0 * (p1 - p2) + p3 - p0))));
                double lo = fos_bq(FOS_LO, fos_lz[c], fos_rand() * ln);
                (c ? out_r : out_l)[k] = (float)fos_peq_run(c, v + fos_rand() * wn + lo + hm * (6.3e-5 * sin_d(fos_hum) + 7.9e-5 * sin_d(2.0 * fos_hum)));
            }
            fos_hum += 60.0 / FS;
            fos_hum -= (double)(uint32_t)fos_hum;
            jit = fos_bq(FOS_JIT[1], fos_jz[1], fos_bq(FOS_JIT[0], fos_jz[0], fos_rand()));
            fos_ph += f1 / FS;
            fos_ph -= (double)(uint32_t)fos_ph;
            dev = a1 * sin_d(fos_ph) + a2 * sin_d(2.0 * fos_ph + 0.175) + jit * js;
            fos_pos += sp * (1.0 + dev);
            while (fos_pos >= 1.0) {                   /* (the tape moves on a frame: the next one recorded) */
                fos_pos -= 1.0;
                ring_r++;
                memmove(fos_h[0], fos_h[1], sizeof fos_h[0] * 3u);
                while (ring_w - ring_r < 3u)
                    web_ms();
                fos_record(set, ring_r + 2u, fos_h[3]);
            }
        }
        return;                                        /* (POLISH: before the tape, fos_record) */
    }
    fos_was = 0;
    if (!slow && !wow) {
        vap_pos = 0;
        while (ring_w - ring_r < n)
            web_ms();
        for (k = 0; k < n; k++) {
            uint32_t i = (ring_r++ % RING) * 2u;
            out_l[k] = ring[i];
            out_r[k] = ring[i + 1];
        }
    } else {                                           /* SLOWED, WOW: the device's frames read at a speed under 1 */
        double sp = vap_speed(), dw = wow * 0.009 / 127.0;
        for (k = 0; k < n; k++) {
            uint32_t a, b;
            float f;
            while (ring_w - ring_r < 2u)
                web_ms();
            a = (ring_r % RING) * 2u;
            b = ((ring_r + 1u) % RING) * 2u;
            f = (float)vap_pos;
            out_l[k] = ring[a] + (ring[b] - ring[a]) * f;
            out_r[k] = ring[a + 1] + (ring[b + 1] - ring[a + 1]) * f;
            vap_ph1 += 0.52 / FS;
            vap_ph2 += 6.1 / FS;
            vap_ph1 -= (double)(uint32_t)vap_ph1;
            vap_ph2 -= (double)(uint32_t)vap_ph2;
            vap_pos += sp * (1.0 + dw * (0.75 * sin_d(vap_ph1) + 0.25 * sin_d(vap_ph2)));
            while (vap_pos >= 1.0) {
                vap_pos -= 1.0;
                ring_r++;
            }
        }
    }
    if (crush) {                                       /* CRUSH: the rate held, then the bits */
        uint32_t hold = 1u + crush * 5u / 127u;
        float q = (float)(1u << (15u - crush * 10u / 127u));
        for (k = 0; k < n; k++) {
            if (vap_hc == 0u) {
                vap_hold_l = (float)(int32_t)(out_l[k] * q) / q;
                vap_hold_r = (float)(int32_t)(out_r[k] * q) / q;
            }
            vap_hc = vap_hc + 1u >= hold ? 0u : vap_hc + 1u;
            out_l[k] = vap_hold_l;
            out_r[k] = vap_hold_r;
        }
    }
    if (vinyl) {                                       /* VINYL: crackle (sparse clicks, a few ms each) and hiss */
        float amt = vinyl / 127.0f, p = amt * amt * 9.0f / (float)FS, hiss = amt * 0.006f;
        for (k = 0; k < n; k++) {
            float r = vap_rand(), c;
            if ((r * 0.5f + 0.5f) < p * 4.0f && vap_rand() > 0.5f)
                vap_crk = (0.05f + 0.25f * (vap_rand() * 0.5f + 0.5f)) * amt * (vap_rand() > 0 ? 1.0f : -1.0f);
            vap_crk *= 0.86f;                          /* (a click rings ~1 ms) */
            vap_crk_y += (vap_crk - vap_crk_y) * 0.45f;
            c = vap_crk_y;
            vap_hiss_y += (vap_rand() * hiss - vap_hiss_y) * 0.25f;
            out_l[k] = out_l[k] * (1.0f - amt * 0.06f) + c + vap_hiss_y;
            out_r[k] = out_r[k] * (1.0f - amt * 0.06f) + c * 0.85f + vap_hiss_y;
        }
    }    pol_master(n);                                     /* POLISH: EQ, EXCITE, the limiter (off: nothing) */
}

/* the flash: erased, then the page's saved sectors (web_nor), then boot */
EXPORT uint8_t *web_nor(void) { return nor; }
EXPORT uint32_t web_nor_size(void) { return sizeof nor; }
EXPORT void web_nor_erase(void) { memset(nor, 0xFF, sizeof nor); }
EXPORT uint32_t web_flash_writes_count(void) { return web_flash_writes; }
EXPORT void web_seed(uint32_t s) { web_seed_v = s; }   /* (before web_boot: the power-on song's seed) */
EXPORT void web_boot(void)
{
    if (!web_booted)
        web_power_on();
}

/* input, by the printed labels: buttons bit b = B_FX .. B_OCTUP (panel.c), keys bit k = key k (F3 .. G5),
 * encoders by role (EN_SELECT .. EN_K4), MASTER 0..1023 */
static uint32_t web_btn_labels, web_key_mask;
/* the buttons the screen's touch holds (ui_touch.c TOUCH_BTN), by label; a tap's release waits web_touch_rel_ms so the
 * UI sees it pressed for a frame or more */
static uint32_t web_touch_lab, web_touch_rel, web_touch_rel_ms;
static void web_btn_apply(void)
{
    uint32_t m = 0, b, old = fm1_in.buttons, labels = web_btn_labels | web_touch_lab;
    for (b = 0; b < NB; b++)
        if ((labels >> b) & 1u)
            m |= 1u << panel.btn[b];
    web_pressed |= m & ~old;
    web_released |= old & ~m;
    fm1_in.buttons = m;
}
EXPORT void web_buttons(uint32_t labels)
{
    web_btn_labels = labels;
    web_btn_apply();
}
static uint32_t web_touch_down_ms[NB];
static void web_touch_btn(uint32_t b, int on)
{
    if (b >= NB)
        return;
    if (on) {
        web_touch_lab |= 1u << b;
        web_touch_rel &= ~(1u << b);
        web_touch_down_ms[b] = fm1_ms;
        web_btn_apply();
    } else if (web_touch_lab >> b & 1u) {
        web_touch_rel |= 1u << b;                       /* (let go in web_touch_tick, a frame on at least) */
        if (web_touch_rel_ms < web_touch_down_ms[b] + 60u)
            web_touch_rel_ms = web_touch_down_ms[b] + 60u;
    }
}
static uint32_t web_touch_keys, web_touch_krel, web_touch_krel_ms, web_touch_kdown_ms;   /* (touch: a layer's cells) */
static void web_keys_apply(void);
static void web_touch_tick(void)
{
    if (web_touch_krel && (int32_t)(fm1_ms - web_touch_krel_ms) >= 0) {
        web_touch_keys &= ~web_touch_krel;
        web_touch_krel = 0;
        web_keys_apply();
    }
    if (web_touch_rel && (int32_t)(fm1_ms - web_touch_rel_ms) >= 0) {
        web_touch_lab &= ~web_touch_rel;
        web_touch_rel = 0;
        web_btn_apply();
    }
}
/* the screen touched (the page's pointer on the canvas): phase 0 down, 1 move, 2 up; x y in the screen's layout pixels */
EXPORT void web_touch(uint32_t phase, int32_t x, int32_t y) { ui_touch(phase, x, y); }
static void web_keys_apply(void)
{
    uint32_t old = fm1_in.notes, mask = (web_key_mask | web_touch_keys) & ((1u << 27) - 1u);
    web_notes_pressed |= mask & ~old;
    fm1_in.notes = mask;
}
EXPORT void web_keys(uint32_t mask)
{
    web_key_mask = mask & ((1u << 27) - 1u);
    web_keys_apply();
}
static void web_touch_key(uint32_t k, int on)
{
    if (k >= 27u)
        return;
    if (on) {
        web_touch_keys |= 1u << k;
        web_touch_krel &= ~(1u << k);
        web_touch_kdown_ms = fm1_ms;
        web_keys_apply();
    } else if (web_touch_keys >> k & 1u) {
        web_touch_krel |= 1u << k;                      /* (let go in web_touch_tick, a frame on at least) */
        web_touch_krel_ms = web_touch_kdown_ms + 60u;
    }
}
EXPORT void web_enc(uint32_t role, int32_t n)
{
    if (role < NE)
        web_enc_steps[panel.enc[role] % 7u] += n * panel.dir[role];
}
EXPORT void web_master(uint32_t v) { web_master_adc = v > 1023u ? 1023u : v; }
/* a channel message from Web MIDI, as a USB-MIDI packet arrives (usb.c midi_enqueue): 0 = the ring was full */
EXPORT uint32_t web_midi(uint32_t status, uint32_t d1, uint32_t d2)
{
    if (status < 0x80u || status >= 0xF0u)
        return 1;
    if (web_midi_sel && (status & 0xF0u) != 0xB0u) {     /* a keyboard's notes (not its knobs' CCs) on the picked track:
                                                         * ROUT SEL while they arrive, the song's own ROUT back after */
        if (song.g[G_ROUTE] != ROUTE_SEL) {
            web_route_was = (int16_t)song.g[G_ROUTE];
            song.g[G_ROUTE] = ROUTE_SEL;
        }
    }
    return (uint32_t)midi_enqueue((status >> 4) | status << 8 | (d1 & 127u) << 16 | (d2 & 127u) << 24, 1);
}

/* the LEDs: bit b = the button labelled b lit (bit 14: PLAY's green), keys bit k; the dim glow and the breath alike */
static uint32_t led_on(const uint8_t *l, uint32_t id)
{
    uint32_t c, r;
    for (c = 0; c < FM1_NCOL; c++)
        for (r = 1; r < 5u; r++)
            if (FM1_KEYMAP[r][c] == (int8_t)id)
                return (l[c] >> r) & 1u;
    return 0;
}
static uint32_t led_buttons(const uint8_t *l)
{
    uint32_t b, m = 0;
    for (b = 0; b < NB; b++)
        m |= led_on(l, panel.btn[b]) << b;
    return m;
}
static uint32_t led_keys(const uint8_t *l)
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++)
        m |= led_on(l, 14u + k) << k;
    return m;
}
EXPORT uint32_t web_lit_buttons(void)
{
    return led_buttons(fm1_led) | ((fm1_led[LED_PLAY_GREEN >> 3] >> (LED_PLAY_GREEN & 7u)) & 1u) << 14;
}
EXPORT uint32_t web_lit_keys(void) { return led_keys(fm1_led); }
EXPORT uint32_t web_dim_buttons(void) { return led_buttons(fm1_led_dim); }
EXPORT uint32_t web_dim_keys(void) { return led_keys(fm1_led_dim); }
EXPORT uint32_t web_dim_level(void) { return web_dim_lo; }
EXPORT uint32_t web_breath_buttons(void) { return led_buttons(fm1_led_breath); }   /* #119: dark .. ~60 % of lit */
EXPORT uint32_t web_breath_keys(void) { return led_keys(fm1_led_breath); }
EXPORT uint32_t web_mid_keys(void) { return led_keys(fm1_led_mid); }   /* the DRUM grid's beats: a steady mid level */
/* the power-on sweep (or 1.2's idle animation) running: each LED's level now (hal/fm1_led_anim.h: 0..64 /64 of lit, | 0x80 the glow under
 * it), 0..13 the buttons by label, 14..40 the keys F3..G5; 0 when it is not */
EXPORT uint8_t *web_anim_levels(void)
{
    static uint8_t lv[FM1_ANIM_NBTN + FM1_ANIM_NKEY];
    uint32_t f = web_anim_frame(), i;
    if (!fm1_led_anim_on())
        return 0;
    for (i = 0; i < FM1_ANIM_NBTN + FM1_ANIM_NKEY; i++)
        lv[i] = (uint8_t)(web_anim_idle ? fm1_idle_level : fm1_anim_level)(f, i < FM1_ANIM_NBTN ? (i < NB ? panel.btn[i] : i) : i,
                                                                          web_anim_glow);
    return lv;
}

/* for the test and the bench (web/emu/emu_test.mjs), a heavy song straight into the tracks (as hostsim's
 * renders set them): T1 FM6 PAD, T2 PHYS DRONE STRING (SYMP), T3 GRAIN CLOUD PAD, 4-note chords on all 16
 * steps, held; T4 DRUM, kick snare and hats. PLAY is the page's (or the test's) to press */
EXPORT void web_test_heavy(void)
{
    static const uint8_t ENG[3][2] = {{12, 4}, {ENGI_PHYS, 7}, {8, 0}};
    static const uint8_t CH[4][4] = {{48, 55, 60, 64}, {45, 52, 57, 60}, {41, 48, 53, 57}, {43, 50, 55, 59}};
    uint32_t p, i;
    for (p = 0; p < 3u; p++) {
        track_t *t = &trk[p];
        host_preset(t, ENG[p][0], ENG[p][1]);
        t->p[P_VOICE] = V_POLY;
        t->p[P_SUS] = 127;
        for (i = 0; i < 16u; i++) {
            uint8_t n[4], k;
            for (k = 0; k < 4u; k++)
                n[k] = (uint8_t)(CH[i / 4u][k] + 12u * p);
            put_step(t, i, 4, n, ST_NOTE, 0);
        }
    }
    host_drums(&trk[3]);
    for (i = 0; i < 16u; i++) {
        uint8_t n[4];
        uint32_t k = 0;
        if (i % 4u == 0u)
            n[k++] = 36;
        if (i == 4u || i == 12u)
            n[k++] = 38;
        n[k++] = i % 2u ? 42 : 46;
        put_step(&trk[3], i, k, n, ST_NOTE, 0);
    }
    ui.force = 1;
}

EXPORT uint32_t web_test_user_preset(uint32_t i) { return (uint32_t)up_used(i); }

/* the sounds' audition (tests/spk_audition.mjs): part p takes engine e's factory preset k (e 255: as it is), then
 * note n on (vel > 0) or off (vel 0; n 0: none) */
EXPORT void web_test_note(uint32_t p, uint32_t e, uint32_t k, uint32_t n, uint32_t vel)
{
    track_t *t = &trk[p % NPART];
    if (e < NENGINES)
        host_preset(t, e, k);
    if (n && vel)
        trk_note_on(t, n & 127u, vel & 127u);
    else if (n)
        trk_note_off(t, n & 127u);
}

/* (tests / renders: a part's mix and envelope, -1000 leaves one as it is; the reverb bus's TYPE and SIZE) */
EXPORT void web_test_fx(uint32_t p, int32_t rev, int32_t chor, int32_t pan, int32_t det, int32_t atk, int32_t rel, int32_t dly)
{
    track_t *t = &trk[p % NPART];
    if (rev != -1000) t->p[P_REV] = (int16_t)rev;
    if (chor != -1000) t->p[P_CHOR] = (int16_t)chor;
    if (pan != -1000) t->p[P_PAN] = (int16_t)pan;
    if (det != -1000) t->p[P_DETUNE] = (int16_t)det;
    if (atk != -1000) t->p[P_ATK] = (int16_t)atk;
    if (rel != -1000) t->p[P_REL] = (int16_t)rel;
    if (dly != -1000) t->p[P_DLY] = (int16_t)dly;
}
EXPORT void web_test_reverb(uint32_t type, uint32_t size) { song.g[G_RTYPE] = (int16_t)type; song.g[G_RSIZE] = (int16_t)size; }
EXPORT uint16_t *web_screen(void) { return web_fb; }
EXPORT uint32_t web_screen_px(void) { return LCD_PX; }   /* the frame's side in pixels (480) */
EXPORT uint32_t web_screen_draws(void) { return web_draws; }
/* the changed rows since the last call, y0 | y1 << 16 (y1 exclusive; 0 nothing), then none */
EXPORT uint32_t web_screen_rows(void)
{
    uint32_t r = web_dy1 > web_dy0 ? web_dy0 | web_dy1 << 16 : 0u;
    web_dy0 = LCD_PX;
    web_dy1 = 0;
    return r;
}
EXPORT uint32_t web_now_ms(void) { return fm1_ms; }
EXPORT uint32_t web_playing(void) { return song.playing; }
EXPORT uint32_t web_sample_rate(void) { return FS; }

/* ------------------------------------------------------------------ the studio (index.html, bounce.js)
 * The page's recorder takes what the worklet plays. A bounce runs in a clone: the worklet's whole memory copied into a
 * second instance (in a worker), which then plays the song from the top faster than real time, nothing on its screen.
 * Between calls the clone's state is all in its memory (the stack pointer is back at its base), so the copy is exact. */

/* the music into the autosave now, as SAVE > PROJECT's QUICK (project.c quick_save) but silent: the page's project
 * export takes the flash after it. 0 saved, 1 playing (stop first), 2 failed */
EXPORT uint32_t web_save_now(void)
{
#if FELUCCA_FLASH
    uint32_t sig;
    if (transport_busy())
        return 1;
    if (!flash_ok)
        return 2;
    if (jam_dirty) {                                     /* (the JAM lane too: jam.c) */
        jam_dirty = 0;
        jam_save();
    }
    sig = autosave_sig();
    project_capture(&proj_scratch);
#if RONDO_LAYOUT
    proj_scratch.rsv = (uint8_t)(bank.cur + 1u);
    proj_scratch.sum = proj_sum(&proj_scratch);
#endif
    proj_wire_gen++;
    if (!proj_pack(&proj_wire, &proj_scratch) || st_save(OBJ_AUTOSAVE, &proj_wire, sizeof proj_wire) != 0)
        return 2;
    as.saved = as.seen = sig;
    as.last = fm1_ms;
    as.wrote = 1;
    as.err = 0;
    as.writes++;
    as.pend = 0;
    as.have = 1;
#if RONDO_LAYOUT
    {                                                     /* FREQ A..F too, as bank_poll stores them one by one */
        uint32_t p;
        fm1_irq_off();
        bank_keep();
        fm1_irq_on();
        for (p = 0; p < NBANK; p++) {
            bank_store_t *b = (bank_store_t *)(void *)&proj_wire;
            uint32_t len = 8u;
            if (!((bank.dirty >> p) & 1u))
                continue;
            proj_wire_gen++;
            memset(b, 0, sizeof *b);
            b->magic = BANK_MAGIC;
            b->pat = (uint8_t)p;
            b->ver = (uint8_t)(bank_has(p) ? BANK_VER : 0u);
            if (bank_has(p)) {
                uint32_t e = rle_enc((const uint8_t *)&bank_pat[p], sizeof bank_pat[p], b->enc, sizeof b->enc);
                if (!e)
                    return 2;
                b->len = (uint16_t)e;
                len = 8u + e;
            }
            if (st_save(OBJ_BANK0 + p, b, len) != 0)
                return 2;
            bank.dirty &= (uint8_t)~(1u << p);
            bk.writes++;
        }
    }
#endif
    return 0;
#else
    return 2;
#endif
}

/* a song to play (GLO > SONG has sections) */
EXPORT uint32_t web_song_sections(void) { return chain_valid(&chain_config) ? chain_config.count : 0u; }
EXPORT uint32_t web_bpm(void) { return (uint32_t)song.g[G_BPM]; }
/* one loop of the pattern: the longest FEED's LEN of steps at its DIV (and SWING), in samples */
EXPORT uint32_t web_pattern_frames(void)
{
    uint32_t k, i, best = 0;
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        uint32_t per = div_samples((uint32_t)t->p[P_SDIV]), n = 0, len = (uint32_t)t->p[P_SLEN];
        for (i = 0; i < len; i++)
            n += step_samples(t, per, i);
        if (n > best)
            best = n;
    }
    return (uint32_t)(best / vap_speed() + 0.5);       /* (in the page's frames: SLOWED stretches it) */
}
/* the same in the device's own samples (EXPORT MIDI's clock: ncap) */
EXPORT uint32_t web_pattern_dev_frames(void) { return (uint32_t)(web_pattern_frames() * vap_speed() + 0.5); }

/* the clone: stop what plays, let it ring out (frames, the page's: the tails), the panel let go, no recording, the
 * internal clock; then (web_bounce_go) PLAY from the top: song 1 plays GLO > SONG once (the chain stops at its end:
 * web_playing 0), else the pattern; mute: bit k (NTRK order) leaves FEED k out (a stem: the others muted) */
EXPORT void web_bounce_stop(void)
{
    uint32_t k;
    web_headless = 1;
    web_buttons(0);
    web_keys(0);
    song.rec = 0;
    song.g[G_CLOCK] = 0;
    cin_bars = 0;
    for (k = 0; k < NTRK; k++)
        trk[k].p[P_MUTE] = 0;
    if (song.playing || chain_busy() || transport_req)
        transport_req = 2;
}
EXPORT uint32_t web_bounce_go(uint32_t as_song, uint32_t mute)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        trk[k].p[P_MUTE] = (int16_t)((mute >> k) & 1u);
    jam_stem = mute;                                      /* (the JAM lane's mutes keep a stem's) */
    if (as_song) {
        uint32_t rc = chain_prepare();
        return rc;                                        /* 0 armed (PLAY follows), else project.c's reasons */
    }
    transport_req = 1;
    return 0;
}
EXPORT uint32_t web_ntrk(void) { return NTRK; }
/* EXPORT MIDI's catch (ncap): on (cleared, waiting for the sequencer's start) / off; what was caught; a track a kit */
EXPORT void web_ncap(uint32_t on) { ncap_on = (uint8_t)(on != 0); if (on) { ncap_n = 0; ncap_go = 0; } }
EXPORT uint32_t web_ncap_n(void) { return ncap_n; }
EXPORT uint32_t *web_ncap_buf(void) { return &ncap[0][0]; }
EXPORT uint32_t web_trk_kit(uint32_t k) { return k < NTRK && drum_track(&trk[k]); }
/* IMPORT MIDI (Ed, Dec 3): a file's notes into track k's pattern (the one playing: FREQ A..F), the page having put them
 * on its steps (midifile.js): mimp[i] = {step, note, velocity, steps held, nudge + 8 (1/16 of a step, -8..+7)}, in
 * step order. The pattern's LEN becomes len (1..NSTEP); what it held goes (UNDO brings it back: bank_snap). A kit: the
 * eight lanes' notes as hits (an accent over 110), another drum a note of the step (4 at most); else up to 4 notes a
 * step, held over the steps after it as TIEs (to the next note's step). 0 done, 1 not now (a song playing), 2 nothing */
#define MIMP_MAX (NSTEP * 8u)
static uint8_t mimp[MIMP_MAX][5];
EXPORT uint8_t *web_mimp_buf(void) { return &mimp[0][0]; }
EXPORT uint32_t web_mimp_max(void) { return MIMP_MAX; }
EXPORT uint32_t web_midi_import(uint32_t k, uint32_t n, uint32_t len)
{
    track_t *t;
    uint32_t i, j, kit, hold[NSTEP] = {0};
    uint8_t used[NSTEP] = {0};
    if (k >= NTRK || chain_busy())
        return 1;
    if (n > MIMP_MAX)                                   /* (n 0: the pattern emptied, at len: a stretch of a section's
                                                         * import where this part rests) */
        return 2;
    if (song.playing)
        seq_stop();
    t = &trk[k];
    kit = (uint32_t)drum_track(t);
    len = len < 1u ? 1u : len > NSTEP ? NSTEP : len;
    bank_take(bank.cur);
    BANK_SNAP(1u, bank.cur);                            /* (UNDO: the pattern as it was) */
    memset(t->step, 0, sizeof t->step);                  /* (an empty step: all 0, as a cleared pattern's) */
    t->p[P_SLEN] = (int16_t)len;
    for (i = 0; i < n; i++) {
        uint32_t at = mimp[i][0], note = mimp[i][1] & 127u, vel = mimp[i][2], lanes;
        step_t *s;
        if (at >= len || !vel)
            continue;
        s = &t->step[at];
        if (!used[at]) {                                /* (the step's first note: its time) */
            used[at] = 1;
            step_set_nudge(s, (int32_t)mimp[i][4] - 8);
        }
        lanes = NLANE;
        if (kit)
            for (j = 0; j < NLANE; j++)
                if (DRUM_LANE_NOTE[j] == note) { lanes = j; break; }
        if (lanes < NLANE) {
            s->hit |= (uint8_t)(1u << lanes);
            if (vel > 110u)
                s->acc |= (uint8_t)(1u << lanes);
        } else {
            for (j = 0; j < s->n && s->note[j] != note; j++)
                ;
            if (j == s->n && s->n < 4u)
                s->note[s->n++] = (uint8_t)note;
            if (vel > 110u)
                s->flags |= SF_ACCENT;
            if (!kit && mimp[i][3] > hold[at])
                hold[at] = mimp[i][3];
        }
        if (vel > s->vel)
            s->vel = (uint8_t)vel;
    }
    for (i = 0; i < len; i++)                           /* (held: TIEs over the empty steps after it) */
        for (j = 1; j < hold[i] && i + j < len && !used[i + j]; j++)
            t->step[i + j].time = ST_TIE;
    t->seq_active = 1;
    bank_take(bank.cur);
    ui.force = 1;
    return 0;
}
/* FEED k's place on the panel (core.h fd_pos: DRUMS PERC SYNTH 1-3) */
EXPORT uint32_t web_feed_pos(uint32_t k) { return k < NTRK ? (uint32_t)fd_pos(k) : k; }
/* for the studio's test (web/emu/studio_test.mjs): MENU > SYSTEM > RANDOM SONG (a song in GLO > SONG) */
EXPORT void web_test_random_song(void) { random_song(); }
EXPORT uint32_t web_test_bank_used(void) { return bank.used; }

/* ------------------------------------------------------------------ the studio's share link (index.html)
 * A song as a link: the music's own storage objects, the autosave (the music as SAVE > PROJECT's QUICK holds it: the
 * FEEDs, their sounds, the song) and FREQ A..F, as stored (each already run-length coded), compressed by the page into
 * the link's #fragment. Opening one puts them into the visitor's flash before boot (the rest of it, their projects
 * and sounds, untouched) and boots restoring them. */
static uint8_t web_obj[ST_PAYLOAD_MAX];
EXPORT uint8_t *web_obj_buf(void) { return web_obj; }
EXPORT uint32_t web_obj_max(void) { return ST_PAYLOAD_MAX; }
EXPORT uint32_t web_obj_autosave(void) { return OBJ_AUTOSAVE; }
EXPORT uint32_t web_obj_bank0(void) { return OBJ_BANK0; }
EXPORT uint32_t web_obj_lead(void) { return OBJ_LEAD; }          /* (LEAD's sound and lanes: lead.c; a song's id 7) */
EXPORT uint32_t web_obj_jam0(void) { return OBJ_JAM0; }          /* (the JAM lane: jam.c; a song's ids 8..) */
EXPORT uint32_t web_jam_nobj(void) { return JAM_NOBJ; }
EXPORT uint32_t web_jam_objs(void) { return jam_n ? jam_objs() : 0u; }   /* the objects the lane fills (0: none kept) */
/* JAM (jam.c): REC armed (the take kept when the music stops), KEEP THAT now (the moves kept, 0 none), CLEAR the lane
 * (undoable), the lane muted (not played) */
EXPORT void web_jam_rec(uint32_t on)
{
    jam_armed = (uint8_t)(on != 0);
    if (!on && jam_live && jam_tn && !jam_fresh)        /* (let go while playing: kept now) */
        (void)jam_keep();
    ui.force = 1;
}
EXPORT uint32_t web_jam_keep(void)
{
    uint32_t n = jam_keep();
    if (n)
        ui_message("JAM KEPT");
    ui.force = 1;
    return n;
}
EXPORT void web_jam_clear(void) { jam_clear(); ui_message("JAM CLEARED"); ui.force = 1; }
EXPORT void web_jam_mute(uint32_t m)
{
    jam_muted = (uint8_t)(m != 0);
    if (jam_muted) {
        jam_release();
        jam_rs_back();
    }
    jam_dirty = 1;
    ui.force = 1;
}
EXPORT uint32_t web_jam_n(void) { return jam_n; }           /* (tests) */
EXPORT uint32_t web_jam_ev(uint32_t i) { return i < jam_n ? (uint32_t)jam_ev[i].k | (uint32_t)jam_ev[i].a << 8 | (uint32_t)jam_ev[i].b << 16 : 0u; }
EXPORT uint32_t web_jam_t(uint32_t i) { return i < jam_n ? jam_ev[i].t : 0u; }
EXPORT void web_jam_save_now(void) { jam_dirty = 0; jam_save(); }
/* LEAD focused from the page (1) or back to the track it came from (0): as TRACK past the last track does */
EXPORT void web_lead_focus(uint32_t on)
{
    if (on && !ph_focus) {
        if (!ui.home)
            go_home();
        ph_focus = 1;
        ph_page = 0;
    } else if (!on && ph_focus)
        ph_focus = 0;
    ui.force = 1;
}
EXPORT uint32_t web_lead_clear(void) { uint32_t p = lead_clear(); ui_message("LEAD CLEARED"); ui.force = 1; return p; }
EXPORT uint32_t web_obj_count(void) { return OBJ_COUNT; }
/* the object's current copy into web_obj: its length, or -1 (none) */
EXPORT int32_t web_obj_get(uint32_t obj) { return obj < OBJ_COUNT ? st_load(obj, web_obj, sizeof web_obj) : -1; }
/* web_obj's first len bytes as the object (before web_boot: the flash as restored); 0 written */
EXPORT int32_t web_obj_put(uint32_t obj, uint32_t len)
{
    if (obj != OBJ_AUTOSAVE && (obj < OBJ_BANK0 || obj >= OBJ_COUNT))
        return -1;                                        /* the music's objects only: never the settings or presets */
    if (obj == OBJ_AUTOSAVE)
        web_shared = 1;
    return st_save(obj, web_obj, len);
}

/* ------------------------------------------------------------------ the Spelunkr page (index.html: the Guide)
 * The page draws the song as a TV guide and its own controls around the screen; it reads the device's state as JSON
 * (web_guide, a few times a second) and acts through the calls below, between the worklet's blocks. */
static char web_js[6144];
static uint32_t web_jn;
static void wj(const char *fmt, ...)
{
    va_list ap;
    int n;
    if (web_jn >= sizeof web_js - 1u)
        return;
    va_start(ap, fmt);
    n = vsnprintf(web_js + web_jn, sizeof web_js - web_jn, fmt, ap);
    va_end(ap);
    if (n > 0)
        web_jn += (uint32_t)n < sizeof web_js - web_jn ? (uint32_t)n : sizeof web_js - 1u - web_jn;
}
static void wj_str(const char *s)                 /* a JSON string: the names are ASCII, quotes and backslashes escaped */
{
    wj("\"");
    for (; *s; s++)
        wj(*s == '"' || *s == '\\' ? "\\%c" : (unsigned char)*s < 32u ? "?" : "%c", *s);   /* (UTF-8 as is) */
    wj("\"");
}
/* track k's pattern p: the share of its steps that play (0..100), -1 no such pattern */
static int32_t web_density(uint32_t k, uint32_t p)
{
    const step_t *st;
    uint32_t i, len, on = 0;
    if (p == bank.cur) {
        st = trk[k].step;
        len = (uint32_t)trk[k].p[P_SLEN];
    } else if (bank_has(p)) {
        st = bank_pat[p].step[k];
        len = (uint32_t)bank_pat[p].timing[k][0];
    } else
        return -1;
    if (!len || len > NSTEP)
        len = NSTEP;
    for (i = 0; i < len; i++)
        on += st[i].time == ST_NOTE && (st[i].n || st[i].hit);
    return (int32_t)(on * 100u / len);
}
static void web_buttons_json(void);
/* THE B SIDE in the Studio (Ed, Dec 9: "I don't think there is a way to have the B-Side sounds like we have in the
 * tracker"): a synth channel's second sound on the same notes (ui.c b_set, voice.c), as EDIT > B SIDE on the device.
 * web_bside: on / off (0 on a kit or PERC / DRUMS); web_bside_val: 1 TRN (-24..24), 2 LEVEL (0..127), 3 PAN (-64..63);
 * web_bside_sound: a factory sound into B (switched on first), loaded as the browser loads A's, with B in the track for
 * the moment and every value the sides share (LEVEL PAN, the sends ..) put back as it was */
EXPORT int32_t web_bside(uint32_t k, uint32_t on)
{
    track_t *t = &trk[k % NTRK];
    if (!bs_of(t))
        return 0;
    return b_set(t, on != 0) ? 1 : 0;
}
EXPORT void web_bside_val(uint32_t k, uint32_t what, int32_t v)
{
    bsr_t *b = bs_of(&trk[k % NTRK]);
    if (!b)
        return;
    if (what == 1u) b->s.tr = (int16_t)clamp(v, -24, 24);
    else if (what == 2u) b->s.lv = (int16_t)clamp(v, 0, 127);
    else if (what == 3u) b->s.pn = (int16_t)clamp(v, -64, 63);
    ui.force = 1;
}
EXPORT int32_t web_bside_sound(uint32_t k, uint32_t e, uint32_t pi)
{
    track_t *t = &trk[k % NTRK];
    bsr_t *b = bs_of(t);
    int16_t keep[P_COUNT];
    uint32_t i;
    if (!b || e >= NENGINES || ENG_KIT(e) || !ENGINES[e]->npresets || pi >= ENGINES[e]->npresets)
        return 0;
    if (!b_on(t) && !b_set(t, 1))
        return 0;
    if (!b->flip)
        b_flip(t);                                        /* (B's sound in the track) */
    memcpy(keep, t->p, sizeof keep);
    if (t->eng_req != e)
        set_engine_of(t, e);
    apply_preset_to(t, pi);
    for (i = 0; i < P_COUNT; i++)                         /* (the strip the sides share: as it was) */
        if (!b_own(i))
            t->p[i] = keep[i];
    b_flip(t);                                            /* (A back in the track) */
    ui.force = 1;
    return 1;
}
EXPORT const char *web_guide(void)
{
    uint32_t k, p, r;
    web_jn = 0;
    wj("{\"bpm\":%d,\"play\":%d,\"rec\":%d,\"sel\":%u,\"cur\":%u,\"queue\":%d,\"used\":%u,\"oct\":%d,", song.g[G_BPM],
       song.playing ? 1 : 0, song.rec != 0, (unsigned)song.sel, (unsigned)bank.cur, bank.queue < NBANK ? (int)bank.queue : -1,
       (unsigned)bank.used, song.octave);
    wj("\"recask\":%d,\"cin\":%d,\"click\":[%u,%u],", web_rec_ask, seq_counting() ? 1 : 0, (unsigned)click_mode, (unsigned)cin_bars);
    wj("\"swing\":%d,\"key\":[%d,%d,%d],", song.g[G_SWING], trk[1].p[P_ROOT], trk[1].p[P_SCALE], trk[1].p[P_QUANT]);
    wj("\"song\":{\"running\":%d,\"row\":%u,\"rows\":[", chain.running ? 1 : 0, (unsigned)chain.row);
    for (r = 0; chain_valid(&chain_config) && r < chain_config.count && r < CHAIN_ROWS; r++) {
        wj(r ? ",[%u" : "[%u", (unsigned)chain_config.row[r].repeat);
        for (k = 0; k < NTRK; k++) {
            uint32_t q = chain_pat(chain_config.row[r].slot[k]);
            wj(",%d", q == CHAIN_OFF ? -1 : (int)q);
        }
        wj("]");
    }
    wj("]},\"tracks\":[");
    for (k = 0; k < NTRK; k++) {
        char nm[20];
        const track_t *t = &trk[k];
        sound_name(t, nm);
        wj(k ? ",{" : "{");
        wj("\"pos\":%u,\"sound\":", (unsigned)fd_pos(k));
        wj_str(nm);
        wj(",\"engine\":");
        wj_str(plain_text(ENGINES[t->eng_req % NENGINES]->name));   /* (plain: the drum engine is KIT) */
        wj(",\"pan\":%d", t->p[P_PAN]);
        wj(",\"lv\":%d,\"mute\":%d,\"solo\":%d,\"b\":%d,\"step\":%u,\"len\":%d,\"vox\":%u,\"pats\":[", t->p[P_LEVEL], t->p[P_MUTE] ? 1 : 0,
           (web_solo >> k) & 1u, k < NTRK && b_on(t) ? 1 : 0, (unsigned)t->seq_idx, t->p[P_SLEN], (unsigned)trk_cap(k));
        for (p = 0; p < NBANK; p++)
            wj(p ? ",%d" : "%d", (int)web_density(k, p));
        wj("]");
        {                                                 /* (Dec 9, the Studio's B SIDE) on (0 never, 1 on, 2 off), TRN,
                                                           * LEVEL, PAN, B's engine and sound (the side not in the track) */
            const bsr_t *b = bs_of(t);
            if (b) {
                uint32_t be = (b->flip ? t->eng_req : b->eng_req) % NENGINES, bp = b->flip ? t->preset : b->s.preset;
                wj(",\"bs\":[%d,%d,%d,%d,", b->s.on, b->s.tr, b->s.lv, b->s.pn);
                wj_str(plain_text(ENGINES[be]->name));
                wj(",");
                wj_str(b->s.on && bp < ENGINES[be]->npresets ? ENGINES[be]->presets[bp].name : "");
                wj(",%u,%u]", (unsigned)be, (unsigned)bp);
            }
        }
        wj("}");
    }
    wj("],\"knobs\":[");
    for (k = 0; k < 4u; k++) {                          /* KNOB 1..4: what their cards on the screen say */
        int on = (web_cards_shown >> k) & 1u;
        char full[28];
        snprintf(full, sizeof full, "%s%s%s", on ? web_card_now[k].val : "", on && web_card_now[k].unit[0] ? " " : "",
                 on ? web_card_now[k].unit : "");
        wj(k ? ",{\"label\":" : "{\"label\":");
        wj_str(on ? web_card_now[k].label : "");
        wj(",\"val\":");
        wj_str(plain_text(full));                           /* (plain: 120 BPM, not HBT) */
        wj(",\"frac\":%d}", on && web_card_now[k].ratio >= 0 ? web_card_now[k].ratio : -1);
    }
    wj("],\"xy\":[%u,%u,%u,%u,%u,%u],\"xyk\":%d", xy_live[0].x, xy_live[0].y, xy_live[0].on, xy_live[1].x, xy_live[1].y, xy_live[1].on,
       web_pad ? (int)web_pad_k : -1);
    wj(",\"vapor\":[%u,%u,%u,%u]", vap_get(0), vap_get(1), vap_get(2), vap_get(3));
    wj(",\"veq\":[%u,%u]", vap_eq_step(0), vap_eq_step(1));
    wj(",\"vspeed\":%u", vap_fos_step());           /* (Dec 8: the FOSTEX's SPEED step, 0..10) */
    wj(",\"vkind\":%u,\"vnr\":%u,\"vtrim\":%u,\"vmd\":[%u,%u,%u,%u]", vap_kind_now(), vap_nr(), vap_trim_db(),
       vap_md_mode(), vap_md_speed(), vap_md_sound(), vap_md_out());                  /* (0 CLEAN, 1 BOURBY'S FOSTEX: SLOW, 2: SLOWER) */
    {                                                  /* the selected track's chop banks: slot + 1, 0 none (the PADS page, SAMPLES) */
        uint32_t bk = web_spk_banks();
        smp_fx_t fa, fb;
        smp_fx(TSEL, 0, &fa);
        smp_fx(TSEL, 1, &fb);
        wj(",\"banks\":{\"a\":%u,\"b\":%u,\"on\":%u,\"fx\":[%d,%d,%d,%d,%d,%d,%d,%d],\"rv\":[%u,%u],\"cut\":%u}", bk & 255u, bk >> 8, web_chops_on(),
           (int)fa.pitch, (int)fa.rev, (int)fa.crush, (int)fa.sat, (int)fb.pitch, (int)fb.rev, (int)fb.crush, (int)fb.sat,
           (bk & 255u) ? (unsigned)usr_rnz[((bk & 255u) - 1u) % SPK_NU] : 0u, (bk >> 8) ? (unsigned)usr_rnz[((bk >> 8) - 1u) % SPK_NU] : 0u, TSEL->p[P_LN1] != 0 ? 1u : 0u);
    }
    wj(",\"pal\":%u", (unsigned)palette_cur());
    wj(",\"polgr\":%d", (int)(pc_grmin * -10.0f));   /* POLISH: the compressor's deepest since the last (dB x 10) */
    wj(",\"polsc\":%d", (int)(-200.0f * log10f(sc_min > 1e-4f ? sc_min : 1e-4f)));   /* (the sidechain's, dB x 10) */
    sc_min = 1.0f;
    wj(",\"polk\":[%d,\"%s\",\"%s\"]", ENG_KIT(trk[0].engine % NENGINES) ? 1 : 0,   /* (POLISH's parts: DRUMS a kit?, */
       N_PC_SND[pc_snd(trk[PERC_TRK].p, 0)], N_PC_SND[pc_snd(trk[PERC_TRK].p, 1)]);       /* PERC's two sounds) */
    pc_grmin = 0;
    {   /* LEAD (lead.c): focused, its sound, its engine, recording, the lane playing, the notes a pattern */
        uint32_t p;
        wj(",\"lead\":{\"f\":%d,\"rec\":%d,\"pat\":%u,\"lv\":%d,\"pan\":%d,\"mute\":%d,\"solo\":%d,\"snd\":", ph_focus ? 1 : 0,
           lead_recording() ? 1 : 0, (unsigned)lead_pat(), ph_trk.p[P_LEVEL], ph_trk.p[P_PAN], ph_trk.p[P_MUTE] ? 1 : 0, (web_solo >> NTRK) & 1u);
        wj_str(ph_voice_name());
        wj(",\"eng\":");
        wj_str(plain_text(ENGINES[ph_trk.eng_req % NENGINES]->name));
        wj(",\"n\":[");
        for (p = 0; p < LEAD_PATS; p++)
            wj(p ? ",%u" : "%u", (unsigned)lead_count(p));
        wj("]}");
    }
    wj(",\"jam\":{\"n\":%u,\"tk\":%u,\"rec\":%d,\"m\":%d,\"loops\":%u,\"at\":%d,\"hit\":%u,\"full\":%d}", (unsigned)jam_moves(jam_ev, jam_n),
       (unsigned)jam_moves(jam_tk, jam_tn), jam_armed, jam_muted, (unsigned)jam_loops(), jam_live && jam_T_ok ? (int)jam_loop : -1,
       (unsigned)jam_fired, jam_n >= JAM_MAX || jam_tn >= JAM_MAX ? 1 : 0);
    web_buttons_json();
    wj("}");
    web_js[web_jn] = 0;
    return web_js;
}
EXPORT uint32_t web_guide_len(void) { return web_jn; }
#ifdef TEXT_LOG                                          /* (the debug build's word lint: gfx.c text_log) */
EXPORT const char *web_text_log(void) { text_log[text_log_n] = 0; return text_log; }
EXPORT uint32_t web_text_log_n(void) { return text_log_n; }
#endif
/* the page's controls */
EXPORT void web_track(uint32_t k)
{
    if (k < NTRK && ph_focus) {                          /* (from LEAD: back to the tracks) */
        ph_focus = 0;
        ui.force = 1;
    }
    if (k < NTRK && k != song.sel) { track_select(k); ui.force = 1; }
}
EXPORT void web_mute(uint32_t k)
{
    if (k < NTRK) {
        jam_mute_set(k, trk[k].p[P_MUTE] ? 1u : 0u, trk[k].p[P_MUTE] ? 0u : 1u);
        trk[k].p[P_MUTE] = (int16_t)!trk[k].p[P_MUTE];
    } else if (k == NTRK) {                                   /* LEAD (phantom.c: silent while muted; kept: lead.c) */
        jam_mute_set(k, ph_trk.p[P_MUTE] ? 1u : 0u, ph_trk.p[P_MUTE] ? 0u : 1u);
        ph_trk.p[P_MUTE] = (int16_t)!ph_trk.p[P_MUTE];
        lead_dirty = 1;
    }
    ui.force = 1;
}
/* PAN from the page's mixer (Nov 25): -64 .. 63, k NTRK = LEAD */
EXPORT void web_pan(uint32_t k, int32_t v)
{
    int16_t p = (int16_t)clamp(v, -64, 63);
    if (k <= NTRK)
        jam_pan_set(k, (k < NTRK ? &trk[k] : &ph_trk)->p[P_PAN], p);
    if (k < NTRK)
        trk[k].p[P_PAN] = p;
    else if (k == NTRK) {
        ph_trk.p[P_PAN] = p;
        lead_dirty = 1;
    }
    ui.force = 1;
}
/* the page's mixer (Control Room, Nov 24): a track's LEVEL (P_LEVEL 0..127, as MIX's faders), k = NTRK: LEAD's */
EXPORT void web_level(uint32_t k, uint32_t v)
{
    if (v > 127u) v = 127u;
    if (k <= NTRK) jam_level_set(k, (uint32_t)(k < NTRK ? &trk[k] : &ph_trk)->p[P_LEVEL], v);
    if (k < NTRK) trk[k].p[P_LEVEL] = (int16_t)v;
    else { ph_trk.p[P_LEVEL] = (int16_t)v; lead_dirty = 1; }
    ui.force = 1;
}
/* the screen's palette from the page (its THEME / SCREEN pickers, Nov 25): MENU > COLOR's built-in i (gen_ui_palettes.py's
 * order), saved with the settings like a pick in the menu */
EXPORT void web_palette(uint32_t i) { if (i < NPALETTES && (cpal_on() || settings.palette != i)) palette_choose(i); }
EXPORT void web_solo_toggle(uint32_t k)
{
    if (k <= NTRK) {
        jam_solo_set(web_solo, web_solo ^ (1u << k));
        web_solo ^= (unsigned char)(1u << k);
        ui.force = 1;
    }
}   /* (k NTRK: LEAD) */
EXPORT uint32_t web_cue(uint32_t p) { uint32_t rc = p < NBANK ? (uint32_t)bank_key(p) : 1u; ui.force = 1; return rc; }
/* (Dec 13, /studio's COPY) pattern s copied into d, the current one staying the current one (song_bank.c bank_copy_from;
 * UNDO takes it back). 0 done, 1 refused (the same one, out of range), 2 s is empty, 3 an orbit (chain) is playing */
EXPORT uint32_t web_pat_copy(uint32_t s, uint32_t d)
{
    uint32_t rc;
    if (s >= NBANK || d >= NBANK || s == d)
        return 1;
    if (chain_busy())
        return 3;
    if (!bank_has(s) && s != bank.cur)
        return 2;
    rc = bank_copy_from(s, d) ? 1u : 0u;
    ui.force = 1;
    return rc;
}
/* the FX PAD under the mouse: crosshair j at x y (0..127), on; on 0: let go (it springs back), and the pad closes
 * once both are let go */
/* the page's FX PAD j on track k (both pads are on one track: a new track takes them, the page sends the other's
 * again); held or LOCKED (index.html), it stays on k whichever track is picked after */
EXPORT void web_xy(uint32_t j, uint32_t x, uint32_t y, uint32_t on, uint32_t k)
{
    uint32_t ok = xy_trk < NTRK ? xy_trk : web_pad_k;
    if (j > 1u)
        return;
    jam_xy_set(j, xy_live[j].x, xy_live[j].y, xy_live[j].on, ok, on ? (x > 127u ? 127u : x) : 64u, on ? (y > 127u ? 127u : y) : 64u,
               on != 0, k < NTRK ? k : song.sel % NTRK);
    web_pad = 1;
    web_pad_k = (unsigned char)(k < NTRK ? k : song.sel % NTRK);
    xy_open(web_pad_k);
    xy_live[j].x = (uint8_t)(on ? (x > 127u ? 127u : x) : 64u);
    xy_live[j].y = (uint8_t)(on ? (y > 127u ? 127u : y) : 64u);
    xy_live[j].on = (uint8_t)(on != 0);
    if (!xy_live[0].on && !xy_live[1].on)
        web_pad = 0;
}

/* ------------------------------------------------------------------ the Spelunkr page: what each button does now
 * The face buttons change job with the page (EDIT clears a step on the GRID, renames a slot on SAVE ..): the page
 * labels each by what a tap does here and now, in plain words, and says what holding it does. */
static const char *const WEB_FAM[FAM_COUNT] = {"HOME", "ENVELOPE", "WOBBLE", "EFFECTS", "SCALE", "SOUND", "MIX", "SAVE",
                                               "ARP", "STEPS", "MIXER"};
/* a page's plain name */
static const char *web_page_name(uint32_t i)
{
    static const char *const MAP[][2] = {
        {"ENV", "ENVELOPE"}, {"ENV DEST", "ENV TARGETS"}, {"LFO", "WOBBLE"}, {"LFO 2", "WOBBLE 2"}, {"LFO DEST", "WOBBLE TARGETS"},
        {"MOD", "MOD MATRIX"}, {"FX", "SENDS"}, {"MASTER", "MASTER FX"}, {"DLY", "DELAY"}, {"SCL", "SCALE"},
        {"EDIT 1", "SOUND 1"}, {"EDIT 2", "SOUND 2"}, {"ORBIT", "SONG"}, {"USER", "SAVE SOUND"}, {"PRESETS", "BROWSE"},
        {"PROJECT", "SAVE SONG"}, {"GRID", "STEPS"}, {"CLOCK", "TEMPO"}};
    uint32_t k;
    const char *t = i < NPAGES ? PAGES[i].title : "";
    for (k = 0; k < sizeof MAP / sizeof MAP[0]; k++)
        if (!strcmp(t, MAP[k][0]))
            return MAP[k][1];
    return t;
}
/* the page a family's button opens from here (ui.c open_family, without opening it) */
static uint32_t web_fam_target(uint32_t fam)
{
    uint32_t n, i;
    if (!ui.home && cur_page()->fam == fam) {
        for (n = 0, i = ui.page; n < NPAGES; n++) {
            i = (i + 1u) % NPAGES;
            if (PAGES[i].fam == fam && page_visible(i))
                return i;
        }
        return ui.page;
    }
    if (fam == FAM_SAVE) {
        for (i = 0; i < NPAGES; i++)
            if (PAGES[i].graph == GR_USER)
                return i;
    }
    i = ui.fam_last[fam];
    return i && i < NPAGES && PAGES[i].fam == fam && page_visible(i) ? i : page_first(fam);
}
static const uint8_t WEB_BTN_FAM[14] = {FAM_FX, FAM_SCL, FAM_ENV, FAM_LFO, FAM_EDIT, FAM_GLO, FAM_HOME, FAM_SAVE, FAM_ARP,
                                        FAM_SEQ, 0xFF, 0xFF, 0xFF, 0xFF};   /* by panel.c B_* (FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+) */
static const char *const WEB_HOLD[14] = {"hold + keys: glitch effects", "hold + keys: pick a scale", "", "hold + knobs: try a change, let go to undo",
                                         "hold + keys: pick a synth engine", "hold + keys: mute and solo", "hold: settings menu",
                                         "hold: undo", "hold + knobs: ride an effect", "hold + keys: step tools", "", "hold: recording tools", "", ""};
static void web_btn(uint32_t b, char *act, char *sub)
{
    const page_t *pg = cur_page();
    int page = !ui.home && !ui.menu;
    uint32_t f = WEB_BTN_FAM[b];
    act[0] = sub[0] = 0;
    str_cpy(sub, WEB_HOLD[b], 48);
    if (b == B_EDIT && ui.home && ph_focus && !ui.menu) {   /* LEAD (PHANTOM): EDIT flips its knobs' two pages */
        str_cpy(act, ph_page ? "KNOBS 1" : "KNOBS 2", 24);
        return;
    }
    /* the dialogs and pickers first: there OCT- / OCT+ say no / yes */
    if (b == B_OCTDN || b == B_OCTUP) {
        int up = b == B_OCTUP;
        if (name_on() && !ui.confirm && !ui.menu) { str_cpy(act, up ? "SAVE NAME" : "CANCEL", 24); return; }
        if (ui.confirm) { str_cpy(act, up ? "YES" : "NO", 24); return; }
        if (ui.menu) {                                   /* (ui_menu.c menu_input: a value's row ±, else OCT+ does the row) */
            uint32_t r = ui.menu_sel;
            if (ui.menu >= 2u) str_cpy(act, up ? "—" : "BACK", 24);
            else if (menu_valued(r)) str_cpy(act, up ? "VALUE +" : "VALUE −", 24);
            else if (!up) str_cpy(act, "—", 24);
            else str_cpy(act, r == MI_LCLEAR ? "CLEAR LEARNED" : r == MI_PANEL ? "SET UP" :
#if RONDO_LAYOUT
                              r == MI_RANDOM ? "ROLL A SONG" :
#endif
                              "OPEN", 24);
            return;
        }
        if (layer_set_open()) {
            if (layer_open() == LAYER_FX) {              /* (ui_layer.c layer_oct: OCT+ latches ATTRITION, OCT- resets it) */
                str_cpy(act, up ? (attr_latch ? "GLITCH SPRINGS" : "LATCH GLITCH") : song.rec ? "CLEAR GLITCHES" : "RESET GLITCH", 24);
                str_cpy(sub, up ? "the pad's glitch stays when you let go" : "the FX knobs back to rest", 48);
            } else
                str_cpy(act, up ? "—" : "UNDO", 24);
            return;
        }
        if (act_cols()) {                                /* (ui_input.c: OCT+ does the picked action; OCT- drops it, or HOME) */
            uint32_t c = act_col();
            if (up) {
                if (!c) { str_cpy(act, "—", 24); str_cpy(sub, "pick an action with a knob first", 48); }
                else if (pg->graph == GR_SONG) str_cpy(act, song.playing || chain_busy() || seq_counting() ? "STOP" : "PLAY SONG", 24);
                else {
                    const char *nm = plain_text(act_name(c - 1u));
                    str_cpy(act, (!strcmp(nm, "SAVE") || !strcmp(nm, "ERASE")) && transport_busy() ? "STOP FIRST" : nm, 24);
                }
            }
            else str_cpy(act, ui.act && pg->graph != GR_PATS ? "CANCEL" : "HOME", 24);
            return;
        }
        if (xy_trk < NTRK && page && !up) { str_cpy(act, "CLEAR PRINTS", 24); return; }
        if (page && bank_keys_on()) {
            str_cpy(act, up ? "HOLD: COPY" : bank.queue < NBANK ? "STAY HERE" : "HOLD: CLEAR", 24);
            str_cpy(sub, up ? "hold + a pattern key: copy it there" : bank.queue < NBANK ? "the next pattern forgotten; hold + a key: clear it" : "hold + a pattern key: clear it", 48);
            return;
        }
        if ((page && pg->graph == GR_TRK) || (ui.home && home_tracks())) { str_cpy(act, up ? (strip_page() ? "—" : "PAGE ›") : strip_page() ? "‹ PAGE" : "—", 24); return; }
        str_cpy(act, up ? "OCTAVE +" : "OCTAVE −", 24);
        str_cpy(sub, "both: back to the middle", 48);
        return;
    }
    if (ui.menu && b == B_HOME) { str_cpy(act, "CLOSE MENU", 24); return; }
    if (ui.menu) { str_cpy(act, "—", 24); sub[0] = 0; return; }   /* (the menu takes no other button) */
    if (b == B_LFO) {                                    /* (ui_input.c page_tap: LFO tapped is RELAY LOCK, held 0.6 s its pages) */
        str_cpy(act, relay_on ? "STEPS LIVE" : "FREEZE STEPS", 24);
        str_cpy(sub, relay_on ? "edits play from the next step; hold: WOBBLE" : "edit while it plays as it was; hold: WOBBLE", 48);
        return;
    }
    if (b == B_PLAY) {
        str_cpy(act, song.playing || chain_busy() || seq_counting() ? "STOP" : page && pg->graph == GR_SONG ? "PLAY SONG" : "PLAY", 24);
        str_cpy(sub, ui.layer == LAYER_GLO ? "from the top" : "", 48);
        return;
    }
    if (b == B_REC) {                                   /* (ui_input.c rec_tap's order) */
        uint32_t bit = 1u << song.sel;
        if (chain_busy()) { str_cpy(act, "STOP FIRST", 24); str_cpy(sub, "the song plays: stop to record", 48); return; }
        if (page && pg->graph == GR_XY) { str_cpy(act, xy_print ? "PRINT OFF" : "PRINT PAD", 24); str_cpy(sub, "the pad's moves into the steps", 48); return; }
        if (page && pg->graph == GR_SONG && !(song.rec & bit)) {
            str_cpy(act, arr.on ? "—" : arr.armed ? "SONG REC OFF" : "RECORD SONG", 24);
            str_cpy(sub, arr.on ? "STOP ends the recording" : "then PLAY, and the pattern keys", 48);
            return;
        }
        str_cpy(act, song.rec & bit ? "REC OFF" : "RECORD", 24);
        return;
    }
    if (b == B_FX && (web_fx_keys || ui.lock == LAYER_FX)) {   /* (ui_layer.c WEB_FX_LOCK: a tap locks the FX keys) */
        str_cpy(act, ui.lock == LAYER_FX ? "FX KEYS OFF" : "FX KEYS", 24);
        return;
    }
    if (b == B_EDIT) {                                   /* (ui_input.c page_tap's order) */
        if (detail_on()) { str_cpy(act, "RESET STEP", 24); return; }
        if (song.seq_mode && page && pg->graph == GR_ROLL) { str_cpy(act, lock_held() ? "CLEAR LOCKS" : "CLEAR STEP", 24); return; }
        if (page && pg->graph == GR_EVENTS) { str_cpy(act, "DELETE", 24); return; }
        if (page && (pg->graph == GR_USER || pg->graph == GR_SLOTS)) { str_cpy(act, "RENAME", 24); return; }
    }
    if (b == B_HOME) {
        if (ui.home) { str_cpy(act, "MIXER", 24); str_cpy(sub, "hold: settings menu", 48); return; }
        if (page && pg->fam == FAM_TRK && ui.page + 1u < NPAGES && PAGES[ui.page + 1u].fam == FAM_TRK) { str_cpy(act, web_page_name(ui.page + 1u), 24); return; }
        str_cpy(act, "HOME", 24);
        return;
    }
    if (f < FAM_COUNT) {
        uint32_t t = web_fam_target(f);
        if (page && pg->fam == f && t != ui.page) {      /* its own page: the next one of the family */
            str_cpy(act, web_page_name(t), 24);
            str_cpy(act + str_len(act), " ›", 24 - str_len(act));
        } else if (page && pg->fam == f) {
            str_cpy(act, WEB_FAM[f], 24);                /* (a family of one page: it stays) */
        } else {
            str_cpy(act, WEB_FAM[f], 24);
        }
    }
}
/* (tests: the button audit) the UI's state as JSON: where it is, what's open, the message showing */
EXPORT const char *web_ui_state(void)
{
    static char b[400];
    snprintf(b, sizeof b, "{\"home\":%d,\"menu\":%d,\"page\":%d,\"title\":\"%s\",\"ly\":%d,\"layer\":%d,\"lock\":%d,\"confirm\":%d,"
             "\"name\":%d,\"detail\":%d,\"oct\":%d,\"sel\":%d,\"play\":%d,\"rec\":%d,\"lead\":%d,\"msg\":\"%s\",\"msgt\":%d,"
             "\"sig\":%u,\"cur\":%d,\"queue\":%d,\"hv\":%d,\"phpage\":%d,\"seqmode\":%d,\"grid\":%d,\"arr\":%d,\"mute\":%d}",
             ui.home, ui.menu, ui.page, ui.home ? "" : web_page_name(ui.page), ui.ly, ui.layer, ui.lock, ui.confirm ? 1 : 0, name_on(), detail_on(),
             song.octave, song.sel, song.playing || chain_busy() || seq_counting() ? 1 : 0, song.rec ? 1 : 0, ph_focus, ui.msg,
             ui.msg_t ? 1 : 0, (unsigned)autosave_sig(), bank.cur, bank.queue < NBANK ? bank.queue : -1, ui_home_view, ph_page, song.seq_mode,
             song.grid, chain.armed, (int)((trk[0].p[P_MUTE] ? 1 : 0) | (trk[1].p[P_MUTE] ? 2 : 0) | (trk[2].p[P_MUTE] ? 4 : 0)));
    return b;
}
/* "page": the page's plain name, "btn": [[act, sub] x 14] (appended to web_guide's JSON) */
static void web_buttons_json(void)
{
    uint32_t b;
    wj(",\"page\":");
    wj_str(ui.menu ? "MENU" : ui.home ? "HOME" : web_page_name(ui.page));
    wj(",\"b\":[");
    for (b = 0; b < 14u; b++) {
        char act[24], sub[48];
        web_btn(b, act, sub);
        wj(b ? ",[" : "[");
        wj_str(act);
        wj(",");
        wj_str(sub);
        wj("]");
    }
    wj("]");
}

/* ------------------------------------------------------------------ the editor protocol for /studio (editor.c above) */
static uint8_t web_sx_i[16384];
EXPORT uint8_t *web_sx_in(void) { return web_sx_i; }
EXPORT uint8_t *web_sx_out(void) { return web_sx_o; }
/* one editor frame (the bytes between F0 and F7, n of them, in web_sx_in): its replies (F0..F7 each) in web_sx_out,
 * their length returned */
EXPORT uint32_t web_sysex(uint32_t n)
{
    web_sx_on = 0;
    if (n >= 4u && n <= sizeof web_sx_i && web_sx_i[0] == ED_HDR0 && web_sx_i[1] == ED_HDR1 && web_sx_i[2] == ED_HDR2) {
        ed_w.last_ms = fm1_ms;
        ed_handle(web_sx_i, n);
    }
    return web_sx_on;
}
/* the editor's pushes while watched (ED_WATCH): what changed since, as frames in web_sx_out */
EXPORT uint32_t web_sx_poll(void) { web_sx_on = 0; ed_sync(); return web_sx_on; }
/* /studio's own calls: a note on track k (its preview: the track picked, as a click on its channel does; vel 0 lets
 * go), and the transport (1 play the pattern, 2 stop: SONG ops 6 / 7 play the song) */
EXPORT void web_m_note(uint32_t k, uint32_t note, uint32_t vel)
{
    int16_t r = song.g[G_ROUTE];
    if (k >= NTRK)
        return;
    if (ph_focus) {
        ph_focus = 0;
        ui.force = 1;
    }
    if (k != song.sel)
        track_select(k);
    song.g[G_ROUTE] = ROUTE_SEL;
    midi_note_event(0u, note & 127u, vel & 127u);
    song.g[G_ROUTE] = r;
}
/* (Dec 9) a controller's pads and faders on a track of their own, the picked one left as it is (spk_controllers.js:
 * the pads play DRUMS whatever the keys play): a note as MIDI channel 9 + k plays it under ROUT CH 9-12 for the moment
 * (midi_base 8; played, held and let go, recorded under REC as any MIDI note), and a CC as the standard CC map's */
EXPORT void web_trk_note(uint32_t k, uint32_t note, uint32_t vel)
{
    int16_t r = song.g[G_ROUTE];
    if (k >= NPART)
        return;
    song.g[G_ROUTE] = 3;                                  /* (base 8: channel 8 + k is track k) */
    midi_note_event(8u + k, note & 127u, vel & 127u);
    song.g[G_ROUTE] = r;
}
EXPORT void web_trk_cc(uint32_t k, uint32_t cc, uint32_t v)
{
    if (k < NPART)
        midi_cc_map(&trk[k], cc & 127u, v & 127u);
}
EXPORT void web_m_transport(uint32_t v) { if (v == 1u || v == 2u) transport_req = (uint8_t)v; }
/* /studio's JAM: the FX layer's knob macros as pads (Ed, Nov 30: "Stutter Tunnel Jump"): 0 STUTTER, 1 TUNNEL, 2 JUMP
 * (perform.c mk_a, 0..100), 3 CRUSH (perf_k[1]); the page lets each go back to 0 */
EXPORT void web_mk(uint32_t i, int32_t v)
{
    int8_t x = (int8_t)clamp(v, 0, 100);
    if (i < 3u)
        mk_a[i] = x;
    else if (i == 3u)
        perf_k[1] = x;
}
/* /studio's LEAD (Ed, Nov 30: "the Lead line isn't in the studio"): its lanes read and written whole (4 bytes an event:
 * t lo, t hi, note, on; t in 1/16 steps of the clock track's loop), its notes from the page's keys, its sound list */
static uint8_t web_lead_b[LEAD_PER * 4u];
static char web_lead_nm[40];
EXPORT uint8_t *web_lead_buf(void) { return web_lead_b; }
/* lane p into web_lead_buf: its count | the loop's length in 1/16 steps << 16 */
EXPORT uint32_t web_lead_get(uint32_t p)
{
    uint32_t i, n;
    if (p >= LEAD_PATS)
        return 0;
    n = lead_n[p];
    for (i = 0; i < n; i++) {
        web_lead_b[4u * i] = (uint8_t)(lead_ev[p][i].t & 255u);
        web_lead_b[4u * i + 1u] = (uint8_t)(lead_ev[p][i].t >> 8);
        web_lead_b[4u * i + 2u] = lead_ev[p][i].note;
        web_lead_b[4u * i + 3u] = lead_ev[p][i].on;
    }
    return n | lead_loop() << 16;
}
/* lane p from web_lead_buf's n events (in time order, every note closed): 1 written (UNDO: the lanes before), 0 refused */
EXPORT uint32_t web_lead_set(uint32_t p, uint32_t n)
{
    uint32_t i, t = 0;
    if (p >= LEAD_PATS || n > LEAD_PER)
        return 0;
    for (i = 0; i < n; i++) {
        uint32_t ti = web_lead_b[4u * i] | (uint32_t)web_lead_b[4u * i + 1u] << 8;
        if (ti < t || web_lead_b[4u * i + 2u] > 127u || web_lead_b[4u * i + 3u] > 1u)
            return 0;
        t = ti;
    }
    fm1_irq_off();
    lead_snap();
    for (i = 0; i < n; i++) {
        lead_ev[p][i].t = (uint16_t)(web_lead_b[4u * i] | web_lead_b[4u * i + 1u] << 8);
        lead_ev[p][i].note = web_lead_b[4u * i + 2u];
        lead_ev[p][i].on = web_lead_b[4u * i + 3u];
    }
    lead_n[p] = (uint16_t)n;
    lead_release();
    fm1_irq_on();
    lead_dirty = 1;
    ui.force = 1;
    return 1;
}
/* a key on LEAD (the page's keyboard, its computer keys): recorded when LEAD is focused with REC armed, else JAM's */
EXPORT void web_lead_note(uint32_t note, uint32_t vel)
{
    uint32_t k = (note & 127u) % PH_LIVE;
    if (vel)
        ph_key_on(k, note & 127u);
    else
        ph_key_off(k);
}
EXPORT uint32_t web_lead_at(void) { return ph_voice_at() | ph_voice_n() << 16; }
/* sound k of LEAD's list: "ENGINE|NAME" */
EXPORT const char *web_lead_name(uint32_t k)
{
    uint32_t e, pi;
    lead_of(k, &e, &pi);
    snprintf(web_lead_nm, sizeof web_lead_nm, "%s|%s%s", plain_text(ENGINES[e]->name),
             e != ENGI_MORPH && preset_off(e, pi) ? "~" : "",   /* (Dec 8: "~", a sound off the lists: the page skips it) */
             e == ENGI_MORPH ? SIG_NAME[pi % SIG_N] : ENGINES[e]->presets[pi].name);
    return web_lead_nm;
}
EXPORT void web_lead_sound(uint32_t k) { ph_voice(k); ui.force = 1; }
