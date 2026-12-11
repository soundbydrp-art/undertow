/* UNDERTOW's click test (tests/run_tests.sh builds and runs it): ORIGIN's notes changed as a player changes them on
 * the FM-1's touch keys, whose velocities differ press to press. A jump in level at a change is broadband: after
 * ORIGIN's LP24 at ~420 Hz almost nothing is left above 3 kHz, so a click shows there as a peak well above the
 * steady one. Each change must stay within 3 dB of the steady peak.
 *
 * (Two clicks are left on purpose, as ORIGIN's voicing: the 0.8 ms ATTACK's edge from silence, and its snap back up
 * when a note comes in the 10 ms RELEASE. Each is ~+10 dB here, and gone with ATTACK at 20.) */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dsp.h"

#define N (44100 * 4)
static float buf[N], hp[N];
static int pos, marks[32], nm;

static void out(int blocks)
{
    float l[128], r[128];
    int i, k;
    for (i = 0; i < blocks && pos + 128 <= N; i++) {
        dsp_render(l, r, 128);
        for (k = 0; k < 128; k++) buf[pos++] = l[k];
    }
}

static void origin(void)                 /* app.c's FACTORY[0] */
{
    memset(&P, 0, sizeof P);
    P.wave[0] = P.wave[1] = W_SAW;
    P.voices[0] = P.voices[1] = 1;
    P.beat = 40;
    P.beat_mode = BM_KEY;
    P.blend = 100;
    P.mix = 50;
    P.sub_wave = SUB_SINE1;
    P.sub_clean = 1;
    P.shaper = SH_SOFT;
    P.ftype = F_LP24;
    P.cutoff = 44;
    P.res = 18;
    P.a = 5;
    P.d = 50;
    P.s = 100;
    P.r = 25;
    P.curve = EC_EXP;
    P.mode = VM_MONO;
    P.bend = 2;
    P.phase = PH_RESET;
    P.velo = 30;
    P.level = 74;
}

/* the peak above 3 kHz near the changes against the steady peak between them, in dB */
static float click_db(void)
{
    float w = 2.0f * 3.14159265f * 3000.0f / 44100.0f, c = cosf(w), al = sinf(w) / (2.0f * 0.7071f);
    float b0 = (1.0f + c) / 2.0f / (1.0f + al), b1 = -(1.0f + c) / (1.0f + al);
    float a1 = -2.0f * c / (1.0f + al), a2 = (1.0f - al) / (1.0f + al);
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0, at = 0, steady = 0;
    int i, m;
    for (i = 0; i < pos; i++) {
        float x = buf[i], y = b0 * x + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        hp[i] = fabsf(y);
    }
    for (i = 44100 / 20; i < pos; i++) {    /* (after the first note's start) */
        int near = 0;
        for (m = 0; m < nm; m++)
            if (i >= marks[m] - 64 && i < marks[m] + 600) near = 1;
        if (near) at = hp[i] > at ? hp[i] : at;
        else steady = hp[i] > steady ? hp[i] : steady;
    }
    return 20.0f * log10f((at + 1e-9f) / (steady + 1e-9f));
}

int main(void)
{
    static const int notes[2] = {29, 32}, vels[4] = {110, 70, 127, 52};
    float same, mixed;
    int i, fail = 0;
    dsp_init();
    /* notes overlapping, each pressed before the last is let go: the same velocity, then velocities that differ */
    origin();
    pos = nm = 0;
    dsp_note_on(notes[0], 100);
    out(60);
    for (i = 0; i < 8; i++) {
        marks[nm++] = pos;
        dsp_note_on(notes[(i + 1) & 1], 100);
        out(2);
        dsp_note_off(notes[i & 1]);
        out(60);
    }
    dsp_all_off();
    out(40);
    same = click_db();
    origin();
    pos = nm = 0;
    dsp_note_on(notes[0], vels[0]);
    out(60);
    for (i = 0; i < 8; i++) {
        marks[nm++] = pos;
        dsp_note_on(notes[(i + 1) & 1], vels[(i + 1) & 3]);
        out(2);
        dsp_note_off(notes[i & 1]);
        out(60);
    }
    mixed = click_db();
    printf("clicks at ORIGIN's note changes: same velocity %+.1f dB, velocities 52-127 %+.1f dB (limit +3)\n", same,
           mixed);
    if (same > 3.0f || mixed > 3.0f) fail = 1;
    return fail;
}
