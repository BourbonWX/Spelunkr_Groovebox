/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Dungeon Tracker (RONDO) contributors */
/* Dungeon Tracker 1.1: eight engines, matched to Dungeon Tracker's dice (removed); 1.5: four families of two, FM (GENESIS,
 * GEN KIT), WAVE (WAVES, WAVE 32), AMIGA'D (MOD, MOD KIT), SUB (ANALOG, back, and SID). The others are retired: PHASE
 * VOICE TRIO WHEEL DRUM NOISE FM6 (1.1), FMTONE CHIP SAMPLE GRAIN PHYS (1.5; and Felucca's DIGITAL, SLICE before them). Their numbers stay reserved (projects, user presets, favourites, the editor protocol and MIDI hold
 * engine numbers: engines.c ENGINES[] keeps each slot, as a silent stub, ENG_GONE) and a sound of one plays as its
 * substitute: ENG_SUBST's engine, its first factory preset of the old sound's category (category.c; the old engines'
 * category strings stay for this), so a bass stays a bass, a kit a kit. Included by ui.c after category.c */
#ifndef DT_RETIRE_C
#define DT_RETIRE_C 1
/* the substitute of a sound of retired engine e of category c: ENG_SUBST's, but SAMPLE's sounds other than its kits
 * (PIANO, FLUTE) GENESIS' (1.5: its kits MOD KIT's; PHYS's drums MOD KIT's too) */
static uint32_t eng_subst_c(uint32_t e, uint32_t c)
{
    uint32_t ne, i;
    if (c == CAT_NONE || c == CAT_OTHER)
        c = cat_of_engine(eng_idx(e));
    if (eng_idx(e) == ENGI_SAMPLE && c != CAT_DRUM)
        return ENGI_PFM;
    ne = eng_subst(e);
    if (c == CAT_DRUM && !ENG_KIT(ne)) {                /* a drum where the substitute has none (Phantom Cosmonaut:
                                                         * MORPH's; CHIP's KICK, PHYS's TOMS): GEN KIT's */
        for (i = 0; i < ENGINES[ne]->npresets && preset_cat(ne, i) != CAT_DRUM; i++)
            ;
        if (i == ENGINES[ne]->npresets)
            return ENGI_CKIT;
    }
    return ne;
}
/* .. of its factory preset k */
static uint32_t eng_subst_k(uint32_t e, uint32_t k)
{
    return eng_subst_c(e, eng_idx(e) == ENGI_SAMPLE && k == SMP_SET_PERC ? CAT_DRUM : preset_cat(eng_idx(e), k));   /* (SAMPLE's
                                                           * once PERC, 4: a kit, as ever) */
}
/* the substitute's preset for a sound of retired engine e of category c: its first of that category (none: its first) */
static uint32_t eng_subst_cat(uint32_t e, uint32_t c)
{
    uint32_t ne = eng_subst_c(e, c), i;
    const engine_t *n = ENGINES[ne];
    if (c == CAT_NONE || c == CAT_OTHER)
        c = cat_of_engine(eng_idx(e));
    for (i = 0; i < n->npresets; i++)
        if (preset_cat(ne, i) == c)
            return i;
    return 0;
}
/* .. for factory preset k of retired engine e (1.5: SAMPLE's DUNGEON KIT and LOFI KIT, 1 and 3, MOD KIT's of the name,
 * rebuilt there; its FLUTE GENESIS' FLUTE) */
static uint32_t eng_subst_preset(uint32_t e, uint32_t k)
{
    const engine_t *o = ENGINES[eng_idx(e)];
    if (k < o->npresets) {                              /* (Spelunkr, Dec 8: the substitute's preset of the same name first:
                                                         * the frog GLORP's sounds, re-voiced on the merged GLORP) */
        uint32_t ne = eng_subst_k(e, k), i;
        for (i = 0; i < ENGINES[ne]->npresets; i++)
            if (str_eq(ENGINES[ne]->presets[i].name, o->presets[k].name))
                return i;
    }
    return eng_subst_cat(e, preset_cat(eng_idx(e), k));
}
/* a sound's values (P_COUNT of them) of retired engine e, category c, as its substitute's preset pi: E1..E8, the ENV
 * and the filter envelope the preset's (the old values meant another engine's), a kit's voices and GENESIS' operators
 * too (1.5), the rest as they were. -> the substitute engine */
static uint32_t eng_retire_values(uint32_t e, uint32_t c, uint32_t pi, int16_t *p)
{
    uint32_t ne = eng_subst_c(e, c), i;
    const engine_t *n = ENGINES[ne];
    if (eng_idx(e) == 0u)
        p[P_VOICES] = 0;                                /* (ANALOG's filter TYPE: VOICES AUTO here) */
    if (n->npresets) {
        const preset_t *pr = &n->presets[pi % n->npresets];
        for (i = 0; i < 8u; i++)
            p[P_E0 + i] = (int16_t)pr->e[i];
        p[P_ATK] = pr->env[0];
        p[P_DEC] = pr->env[1];
        p[P_SUS] = pr->env[2];
        p[P_REL] = pr->env[3];
        p[P_ED_FLT] = pr->fenv;
        eng_own_values(ne, pi, p);
    }
    return ne;
}

/* ---- Spelunkr (Dec 8 2026, Ed: "scrap those samples"): a saved sound on a sample set that has no data now becomes the
 * engine sound the keep / cut list named for it (project loads, share codes, user presets); kept as it was otherwise.
 * A KIT lane on a scrapped kit takes the synthesized kit's lane (HARAJUKU for VAPOR 808 ..); PERC's slot its kit.
 * (Without this a lane plays its set's model, eng_cycle.c fk_dropped, and a SAMPLE sound another set's zones) */
static uint32_t snd_preset_named(uint32_t e, const char *name)   /* engine e's factory preset of the name, else npresets */
{
    uint32_t i;
    for (i = 0; i < ENGINES[e]->npresets && !str_eq(ENGINES[e]->presets[i].name, name); i++)
        ;
    return i;
}
static uint32_t snd_kit_named(const char *name) { return snd_preset_named(ENGI_CKIT, name); }
static const char *const KIT_DROP_TO[][2] = {{"VAPOR 808", "HARAJUKU"}, {"LINN", "SHIBUYA 84"}, {"NES", "NES KIT"},
                                             {"GAMEBOY", "GAME BOY KIT"}, {"SNES", "SNES KIT"}, {"CLUB 909", "MACROSS CLUB"}};
static int32_t kit_drop_to(int32_t m)                   /* the kit a lane on scrapped set MODEL m takes its values from */
{
    int32_t s = fk_set_of(m);
    uint32_t i;
    if (s < 0 || !((FK_DROP_MASK >> s) & 1u))
        return -1;
    for (i = 0; i < NELEM(KIT_DROP_TO); i++)
        if (str_eq(FK_SET_NAME[s], KIT_DROP_TO[i][0]))
            return (int32_t)snd_kit_named(KIT_DROP_TO[i][1]);
    return -1;
}
static const struct { const char *was, *eng_name; uint8_t e; } SMP_DROP_TO[] = {   /* a scrapped set's preset -> the engine's */
    {"MALL EP", "DYNO EP", ENGI_EPIANO}, {"FM PIANO", "RHODES", ENGI_EPIANO}, {"8BIT KEYS", "SID KEYS", ENGI_SID},
    {"GLASS PAD", "GLASS PAD", ENGI_PFM}, {"BRASS STAB", "BRASS", 0}, {"HOOVER", "HOOVER 6", ENGI_DCO},
    {"MARIMBA", "MARIMBA", ENGI_GENESIS},
};
static const struct { const char *set, *eng_name; uint8_t e; } SMP_SET_TO[] = {      /* .. any other sound on the set */
    {"FM PIANO", "RHODES", ENGI_EPIANO}, {"MARIMBA", "MARIMBA", ENGI_GENESIS}, {"GLASS", "GLASS PAD", ENGI_PFM},
    {"BRASS", "BRASS", 0}, {"HOOVER", "HOOVER 6", ENGI_DCO},
};
/* track k's saved sound (engine *e, preset *pr, values p): -> 1 if it changed */
static int snd_dropped(uint32_t k, uint8_t *e, uint8_t *pr, int16_t *p)
{
    uint32_t l, i, ne = NENGINES, np = 0;
    int changed = 0;
    if (*e == ENGI_CKIT) {
        for (l = 0; l < CK_N; l++) {
            int32_t kk = kit_drop_to(p[P_LN4 + l]);
            const ck_kit_t *K;
            if (kk < 0 || (uint32_t)kk >= NELEM(CK_KITS))
                continue;
            K = &CK_KITS[kk];
            if (k == PERC_TRK) {                          /* (PERC: its slots name their kit) */
                if (l < 2u)
                    p[PC_KIT(l)] = (int16_t)kk;
                p[P_LN4 + l] = K->v[l][6];
            } else {
                p[CK_PITCH(l)] = K->v[l][0];
                p[CK_DECAY(l)] = K->v[l][1];
                p[CK_COLOR(l)] = K->v[l][2];
                p[CK_SWEEP(l)] = K->v[l][3];
                p[CK_SHAPE(l)] = K->v[l][4];
                p[P_LN0 + l] = K->v[l][5];
                p[P_LN4 + l] = K->v[l][6];
            }
            changed = 1;
        }
        if (k == PERC_TRK)
            for (l = 0; l < 2u; l++) {                    /* (a slot on a scrapped kit's preset: the synthesized one) */
                uint32_t pk = (uint32_t)clamp(p[PC_KIT(l)], 0, (int32_t)NELEM(CK_KITS) - 1);
                for (i = 0; i < NELEM(KIT_DROP_TO); i++)
                    if (str_eq(CK_PRESETS[pk].name, KIT_DROP_TO[i][0])) {
                        p[PC_KIT(l)] = (int16_t)snd_kit_named(KIT_DROP_TO[i][1]);
                        changed = 1;
                    }
            }
        if (changed && *pr < ENGINES[ENGI_CKIT]->npresets)
            for (i = 0; i < NELEM(KIT_DROP_TO); i++)
                if (str_eq(CK_PRESETS[*pr].name, KIT_DROP_TO[i][0]))
                    *pr = (uint8_t)snd_kit_named(KIT_DROP_TO[i][1]);
        return changed;
    }
    if (*e == ENGI_SAMPLE) {
        int32_t si = p[P_E0];
        uint32_t ix;
        if (si < 0 || !smp_builtin((uint32_t)si) || (ix = smp_set_ix((uint32_t)si)) >= 32u || !((SMP_DROP_MASK >> ix) & 1u))
            return 0;
        if (*pr < ENGINES[ENGI_SAMPLE]->npresets && ENGINES[ENGI_SAMPLE]->presets[*pr].e[0] == si)
            for (i = 0; i < NELEM(SMP_DROP_TO) && ne == NENGINES; i++)
                if (str_eq(ENGINES[ENGI_SAMPLE]->presets[*pr].name, SMP_DROP_TO[i].was))
                    ne = SMP_DROP_TO[i].e, np = snd_preset_named(ne, SMP_DROP_TO[i].eng_name);
        for (i = 0; i < NELEM(SMP_SET_TO) && ne == NENGINES; i++)
            if (str_eq(SMP_SETS[ix].name, SMP_SET_TO[i].set))
                ne = SMP_SET_TO[i].e, np = snd_preset_named(ne, SMP_SET_TO[i].eng_name);
        if (ne == NENGINES || np >= ENGINES[ne]->npresets)
            return 0;
        {
            const preset_t *q = &ENGINES[ne]->presets[np];
            for (i = 0; i < 8u; i++)
                p[P_E0 + i] = (int16_t)q->e[i];
            p[P_ATK] = q->env[0];
            p[P_DEC] = q->env[1];
            p[P_SUS] = q->env[2];
            p[P_REL] = q->env[3];
            p[P_ED_FLT] = q->fenv;
            eng_own_values(ne, np, p);
        }
        *e = (uint8_t)ne;
        *pr = (uint8_t)np;
        return 1;
    }
    return 0;
}
#endif
