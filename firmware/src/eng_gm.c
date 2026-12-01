/* SPDX-License-Identifier: GPL-3.0-only */
/* GM (Spelunkr, Nov 30 2026; Ed: "Can we make an engine of just fluid R3 sounds?"): the 128 General MIDI programs,
 * the cheesy sound card's set, from FluidR3 GM (Frank Wen, MIT: LICENSES/MIT-FLUIDR3.txt) through
 * tools/gen_gm_samples.py: velocity 100 of each program, up to four zones, 22.05 kHz IMA ADPCM, sustained sounds on
 * short loops. Its sets sit in felucca_samples.h after SAMPLE's (SMP_SETS[SMP_GM0 ..]), so it plays them with SAMPLE's
 * own voice (sample_render: TUNE BITS LOOP CUT WOW DRV AGE work the same); PATCH (E0) is the program, a preset a
 * program with Fluid's envelope. Needs eng_sample.c. */
#ifndef SMP_NGM
#define SMP_NGM 0
#endif
#if SMP_NGM
static void gm_note_on(track_t *t, voice_t *v)
{
    const smp_set_t *set = &SMP_SETS[SMP_GM0 + (uint32_t)clamp(t->p[P_E0], 0, SMP_NGM - 1)];
    uint32_t i, zi = set->z0;
    for (i = 0; i < set->nz; i++)
        if (v->note >= SMP_ZONES[set->z0 + i].lo && v->note <= SMP_ZONES[set->z0 + i].hi) {
            zi = set->z0 + i;
            break;
        }
    v->s[4] = (int32_t)zi;
    v->ph[0] = v->ph[1] = 0;
    v->s[0] = v->s[1] = v->s[2] = v->s[3] = 0;
    v->s[5] = 0;
    v->s[6] = 0;
    v->s[7] = 0;
    v->ph[2] = (v->age + 1u) * 2654435761u ^ (uint32_t)v->note * 40503u;   /* WOW's phase (sample_note_on's) */
}
static const engine_t ENG_GM = {
    .name = "GM",
    .page_title = {"PATCH", "TAPE"},
    .edit = {
        {"PATCH", F_ENUM, 0, SMP_NGM - 1, 0, GM_SET_NAMES, 0},
        {"TUNE", F_SEMI, -24, 24, 0, 0, 0},
        {"BITS", F_INT, 0, 127, 0, 0, 0},
        {"LOOP", F_ENUM, 0, 1, 1, N_ONOFF_E, 0},
        {"CUT", F_INT, 0, 127, 127, 0, 0},
        {"WOW", F_PCT, 0, 127, 0, 0, 0},
        {"DRV", F_PCT, 0, 127, 0, 0, 0},
        {"AGE", F_PCT, 0, 127, 0, 0, 0},
    },
    .presets = GM_PRESET_TABLE,
    .npresets = GM_NPRESETS,
    .note_on = gm_note_on,
    .render = sample_render,
    .knob = {P_E0, P_E4, P_E5, P_E7},             /* PATCH, CUT, WOW, AGE */
    .sampled = 1,
};
#else
#define ENG_GM ENG_GONE                            /* (a build without assets/samples-gm: reserved, never offered) */
#endif
