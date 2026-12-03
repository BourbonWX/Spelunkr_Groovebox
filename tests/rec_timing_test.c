/* SPDX-License-Identifier: GPL-3.0-only */
/* Spelunkr (Ed, Dec 2 2026: "my samples don't stay locked in time"): live recording with the browser's output delay
 * taken off (seq.c rec_lag: the step it was heard in, or the one before) and REC SNAP (rec_snap: on the step, no
 * nudge); both 0 (the device) as ever. Built and run by tests/run_tests.sh. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static uint32_t P16;
static track_t *seq1(void)
{
    track_t *t;
    ui_power_on();
    t = &trk[0];
    track_defaults_steps(t);
    t->p[P_SLEN] = 16; t->p[P_SDIV] = 2; t->p[P_SGATE] = 64; t->p[P_SSWING] = 0; t->p[P_VOICE] = V_POLY; t->p[P_SQNT] = 1;
    song.g[G_SWING] = 0; song.g[G_BPM] = 120;
    P16 = div_samples(2);
    song.sel = 0; song.rec = 1;
    seq_start();
    seq_tick(t, CTL);
    return t;
}
static void hit(track_t *t, uint32_t idx, uint32_t pos, uint32_t note) { t->seq_idx = (uint16_t)idx; t->seq_pos = pos; input_on(t, note, 100); input_off(t, note); }
static int chk(const char *l, int ok) { printf("REC TIMING: %s %s\n", l, ok ? "ok" : "FAIL"); return !ok; }
int main(void)
{
    int bad = 0;
    track_t *t = seq1();
    hit(t, 2, P16 * 3u / 16u, 64);
    bad += chk("no delay: as ever (+3/16 in its step)", t->step[2].note[0] == 64u && step_nudge(&t->step[2]) == 3);
    seq_stop();

    t = seq1();
    rec_lag = P16 / 4u;                              /* heard a quarter step late */
    hit(t, 2, P16 / 4u + P16 * 3u / 16u, 64);        /* in at 7/16 of step 3: played at 3/16 */
    bad += chk("a quarter step late: back to where it was played (+3/16, not +7/16)", t->step[2].n == 1u && step_nudge(&t->step[2]) == 3);
    hit(t, 5, P16 / 8u, 65);                         /* in at 1/8 of step 6: played 1/8 before it */
    bad += chk("in just after a step: its time before it (-2/16 of step 6)", t->step[5].note[0] == 65u && step_nudge(&t->step[5]) == -2 && !t->step[4].n);
    hit(t, 9, P16 / 16u, 66);                        /* in at 1/16 of step 10: played 3/16 before it */
    bad += chk("in at 1/16 of a step: -3/16 of it", t->step[9].note[0] == 66u && step_nudge(&t->step[9]) == -3);
    rec_lag = P16 * 3u / 4u;                         /* heard three quarters of a step late */
    hit(t, 10, P16 / 16u, 70);                       /* in at 1/16 of step 11: played 5/16 into step 10 */
    bad += chk("three quarters late: into the step before (+5/16 of step 10, step 11 empty)",
               t->step[9].n == 2u && t->step[9].note[1] == 70u && !t->step[10].n);
    hit(t, 0, P16 / 32u, 67);                        /* the pattern's first step: back into its last */
    bad += chk("from step 1 back into step 16", t->step[15].note[0] == 67u && !t->step[0].n);
    rec_snap = 1;
    hit(t, 12, P16 / 4u + P16 * 3u / 16u, 68);
    bad += chk("SNAP: on the step itself (no nudge)", t->step[12].note[0] == 68u && step_nudge(&t->step[12]) == 0);
    rec_lag = 0;
    hit(t, 13, P16 * 7u / 16u, 69);
    bad += chk("SNAP without a delay: the nearest step, no nudge", t->step[13].note[0] == 69u && step_nudge(&t->step[13]) == 0);
    rec_snap = 0;
    seq_stop();
    printf(bad ? "REC TIMING: FAILED\n" : "REC TIMING: all ok\n");
    return bad != 0;
}
