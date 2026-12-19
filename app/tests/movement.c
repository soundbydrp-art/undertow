/* UNDERTOW's movement test (tests/run_tests.sh builds and runs it): the shapes' speeds against their laws, an
 * envelope's SUSTAIN and TRIG, the LFOs' TRIG, S&H's new levels, routes that move pitch and cutoff by what they
 * should, routes to the destinations of later builds that move nothing, and the SHAPE page's tools, which must
 * leave every shape as the render can play it. Prints one line per check; a failed one fails the run. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dsp.h"

static int fails, checks;
static void check(int ok, const char *what, double got, double want)
{
    checks++;
    if (!ok) fails++;
    printf("%s %-46s %10.4f (want %.4f)\n", ok ? "ok  " : "FAIL", what, got, want);
}
static int near(double a, double b, double tol) { return fabs(a - b) <= tol; }

static float L[128], R[128];
static void block(void) { dsp_render(L, R, 128); }
#define BLOCKS_S (44100.0 / 128.0)

static void patch_plain(void)            /* one saw each, the filter open, no movement */
{
    uint32_t g;
    memset(&P, 0, sizeof P);
    P.wave[0] = P.wave[1] = W_SINE;
    P.voices[0] = P.voices[1] = 1;
    P.blend = 100;
    P.mix = 0;                           /* A alone */
    P.ftype = F_LP24;
    P.cutoff = 100;
    P.a = 0;
    P.d = 50;
    P.s = 100;
    P.r = 10;
    P.level = 60;
    P.bend = 2;
    P.phase = PH_RESET;
    for (g = 0; g < G_N; g++) shape_defaults(&P.g[g], g);
}

/* LFO g's cycles a second, counted from its playhead's wraps over secs */
static double lfo_rate(uint32_t g, double secs)
{
    int i, n = (int)(secs * BLOCKS_S), wraps = 0;
    float last = dv.gx[g];
    for (i = 0; i < n; i++) {
        block();
        if (dv.gx[g] < last - 0.02f) wraps++;
        last = dv.gx[g];
    }
    return wraps / secs;
}

/* the output's frequency, from its upward zero crossings over n blocks */
static double out_hz(int blocks)
{
    int i, k, ups = 0;
    float prev = 0.0f;
    long first = -1, lastc = -1, pos = 0;
    for (i = 0; i < blocks; i++) {
        block();
        for (k = 0; k < 128; k++, pos++) {
            if (prev < 0.0f && L[k] >= 0.0f) {
                if (first < 0) first = pos;
                else ups++;
                lastc = pos;
            }
            prev = L[k];
        }
    }
    return ups && lastc > first ? ups * 44100.0 / (double)(lastc - first) : 0.0;
}

/* the output's level (rms of the left) over n blocks */
static double out_rms(int blocks)
{
    int i, k;
    double s2 = 0.0;
    for (i = 0; i < blocks; i++) {
        block();
        for (k = 0; k < 128; k++) s2 += (double)L[k] * L[k];
    }
    return sqrt(s2 / (blocks * 128.0));
}

int main(void)
{
    int i;
    double t, t2;
    dsp_init();

    /* --- the shapes' speeds */
    patch_plain();
    P.g[G_LFO1].mode = TM_MS;            /* (an LFO's TM_MS is HZ) */
    P.g[G_LFO1].rate = 50;
    block();
    t = lfo_rate(G_LFO1, 20.0);
    check(near(t, lfo_hz(50), 0.06), "LFO 1 HZ at RATE 50: cycles a second", t, lfo_hz(50));
    dsp_bpm(120.0f);
    P.g[G_LFO2].mode = TM_SYNC;
    P.g[G_LFO2].div = 8;                 /* 1/4 */
    P.g[G_LFO2].trig = TR_FREE;
    block();
    t = lfo_rate(G_LFO2, 10.0);
    check(near(t, 2.0, 0.11), "LFO 2 SYNC 1/4 at 120 BPM", t, 2.0);
    P.g[G_LFO1].mode = TM_KEY;
    P.g[G_LFO1].ratio = 4;               /* x1 */
    dsp_note_on(36, 100);                /* C2, 65.41 Hz */
    block();
    t = lfo_rate(G_LFO1, 4.0);
    check(near(t, 65.406, 1.0), "LFO 1 KEY x1 on C2: the note's rate", t, 65.406);
    P.g[G_LFO1].ratio = 2;               /* x1/2 */
    block();
    t = lfo_rate(G_LFO1, 4.0);
    check(near(t, 32.703, 0.6), "LFO 1 KEY x1/2 on C2", t, 32.703);
    dsp_note_off(36);
    for (i = 0; i < 200; i++) block();

    /* --- an envelope: its length, SUSTAIN, TRIG */
    patch_plain();
    P.g[G_ENV1].stock = STK_RISE;
    P.g[G_ENV1].hold = 0;
    P.g[G_ENV1].rate = 50;               /* env_len_s(50): 0.447 s */
    block();
    dsp_note_on(48, 100);
    block();
    for (i = 1; i < 2000 && dv.src[SRC_ENV1] < 0.999f; i++) block();
    t = i / BLOCKS_S;
    check(near(t, env_len_s(50), 0.01), "ENV 1 RISE: seconds to the top (MS 50)", t, env_len_s(50));
    dsp_note_off(48);
    for (i = 0; i < 100; i++) block();
    P.g[G_ENV1].stock = STK_ADSR;        /* its 4th point at level 60 holds */
    P.g[G_ENV1].hold = 4;
    block();
    dsp_note_on(48, 100);
    for (i = 0; i < 600; i++) block();
    check(near(dv.src[SRC_ENV1], 0.60, 0.005), "ENV 1 ADSR: held at SUSTAIN's point", dv.src[SRC_ENV1], 0.60);
    dsp_note_off(48);
    for (i = 0; i < 600; i++) block();
    check(dv.src[SRC_ENV1] < 0.001f, "ENV 1 ADSR: on to its end once let go", dv.src[SRC_ENV1], 0.0);
    P.g[G_ENV1].stock = STK_FALL;        /* LEGATO: overlapping notes do not start it again */
    P.g[G_ENV1].hold = 0;
    P.g[G_ENV1].trig = TR_LEGATO;
    P.g[G_ENV1].rate = 60;               /* (0.96 s: still falling when the legato note comes) */
    block();
    dsp_note_on(48, 100);
    for (i = 0; i < 40; i++) block();
    t = dv.src[SRC_ENV1];
    dsp_note_on(50, 100);
    block();
    check(dv.src[SRC_ENV1] < t, "ENV 1 LEGATO: a legato note runs on", dv.src[SRC_ENV1], t);
    P.g[G_ENV1].trig = TR_NOTE;
    block();
    dsp_note_on(52, 100);
    block();
    check(dv.src[SRC_ENV1] > 0.9f, "ENV 1 NOTE: every note starts it", dv.src[SRC_ENV1], 1.0);
    dsp_all_off();
    for (i = 0; i < 200; i++) block();

    /* --- LFO TRIG: NOTE starts at PHASE, ONCE holds at its end */
    patch_plain();
    P.g[G_LFO1].stock = STK_SAWUP;
    P.g[G_LFO1].trig = TR_LNOTE;
    P.g[G_LFO1].amt = 50;                /* PHASE: half way */
    P.g[G_LFO1].rate = 0;                /* slow: 0.02 Hz */
    block();
    dsp_note_on(48, 100);
    block();
    check(near(dv.gx[G_LFO1], 0.5, 0.01), "LFO 1 NOTE: starts at PHASE 50", dv.gx[G_LFO1], 0.5);
    P.g[G_LFO1].trig = TR_ONCE;
    P.g[G_LFO1].rate = 100;              /* 40 Hz: one cycle in 25 ms */
    P.g[G_LFO1].amt = 0;
    block();
    dsp_note_on(50, 100);
    for (i = 0; i < 100; i++) block();
    check(near(dv.src[SRC_LFO1], 1.0, 0.01), "LFO 1 ONCE: held at the cycle's end", dv.src[SRC_LFO1], 1.0);
    dsp_all_off();
    for (i = 0; i < 200; i++) block();

    /* --- S&H: a new shape every cycle */
    patch_plain();
    P.g[G_LFO2].stock = STK_SH;
    P.g[G_LFO2].mode = TM_MS;
    P.g[G_LFO2].trig = TR_FREE;
    P.g[G_LFO2].rate = 80;               /* ~9 Hz */
    {
        float a[8], b[8];
        int k, same = 0;
        for (i = 0; i < 300; i++) block();   /* (rolled at least once) */
        for (k = 0; k < 8; k++) a[k] = dv.src[SRC_LFO2], block();
        for (i = 0; i < 345; i++) block();
        for (k = 0; k < 8; k++) b[k] = dv.src[SRC_LFO2], block();
        for (k = 0; k < 8; k++) same += a[k] == b[k];
        check(same < 8, "LFO 2 S&H: different levels a second on", same, 0.0);
    }

    /* --- routes: PITCH by 24 semitones at full depth; CUTOFF; WARP */
    patch_plain();
    P.g[G_ENV1].stock = STK_RISE;        /* (rises to 1 and stays) */
    P.g[G_ENV1].rate = 0;
    P.g[G_ENV1].hold = 0;
    block();
    dsp_note_on(45, 127);                /* A2, 110 Hz */
    for (i = 0; i < 100; i++) block();
    t = out_hz(200);
    check(near(t, 110.0, 0.5), "no route: A2 plays at 110 Hz", t, 110.0);
    P.mod[D_PITCH][SRC_ENV1] = 50;       /* 0.25 x 24 = 6 semitones */
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 110.0 * pow(2.0, 0.5), 1.0), "ENV 1 -> PITCH 50: up 6 semitones", t, 110.0 * pow(2.0, 0.5));
    P.mod[D_PITCH][SRC_ENV1] = 0;
    P.cutoff = 0;                        /* the oscillators shut out at 20 Hz: the CLEAN sub alone, an octave down */
    P.sub = 100;
    P.sub_wave = SUB_SINE1;
    P.sub_clean = 1;
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 55.0, 0.5), "the sub alone: 55 Hz", t, 55.0);
    P.mod[D_PITCH][SRC_ENV1] = 50;
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 55.0 * pow(2.0, 0.5), 0.6), "ENV 1 -> PITCH 50: the sub up 6 semitones too", t,
          55.0 * pow(2.0, 0.5));
    P.mod[D_PITCH][SRC_ENV1] = 0;
    P.cutoff = 100;
    P.sub = 0;
    P.mod[D_WARP][SRC_ENV1] = 100;       /* WARP (SYNC on both): the slaves at 16 times the voice, whole cycles */
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 1760.0, 2.0) && (dv.moved & 1u << D_WARP), "ENV 1 -> WARP 100 (SYNC): the slave at 16x", t, 1760.0);
    P.mod[D_WARP][SRC_ENV1] = 0;
    /* SHAPE and SHAPER MIX: CHEBY on the sine, pushed into its flat ends (DRIVE 100) so that each sweep across them
     * crosses every root: T2 rises twice a cycle, T7 seven times */
    P.shaper = SH_CHEBY;
    P.drive = 100;
    P.shape = 0;
    P.shdry = 100;                       /* MIX 0: none of it shaped */
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 110.0, 0.5), "CHEBY at MIX 0: the sine as it was", t, 110.0);
    P.mod[D_SHAPER_MIX][SRC_ENV1] = 100;
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 220.0, 1.0) && (dv.moved & 1u << D_SHAPER_MIX), "ENV 1 -> SHAPER MIX 100: all of it T2", t, 220.0);
    P.mod[D_SHAPE][SRC_ENV1] = 100;
    for (i = 0; i < 20; i++) block();
    t = out_hz(200);
    check(near(t, 770.0, 8.0) && (dv.moved & 1u << D_SHAPE), "ENV 1 -> SHAPE 100 too: T7", t, 770.0);
    /* (+-1 %: its crossings come seven together at each of the sine's, so the count's ends sit unevenly) */
    P.mod[D_SHAPE][SRC_ENV1] = 0;
    P.mod[D_SHAPER_MIX][SRC_ENV1] = 0;
    P.shaper = SH_SOFT;
    P.drive = 0;
    P.shdry = 0;
    /* MORPH: FORMANT on the sine at 1 kHz (a note an octave and a bit up), the vowel moved from A (its first peak
     * 730 Hz, its second 1090: the sine, near both, comes through) to I (270 and 2290: the sine falls between and the
     * level drops) */
    P.ftype = F_FORMANT;
    P.cutoff = 50;                       /* (FORMANT's vowels where they are) */
    P.key = 0;
    P.res = 60;
    P.morph = 0;
    dsp_note_off(45);
    dsp_note_on(83, 100);                /* B5, 988 Hz */
    for (i = 0; i < 40; i++) block();
    t = out_rms(200);
    P.mod[D_MORPH][SRC_ENV1] = 71;       /* (depth 71: 0.5 of MORPH's range, A to I) */
    for (i = 0; i < 40; i++) block();
    t2 = out_rms(200);
    check(t2 < t * 0.5 && (dv.moved & 1u << D_MORPH), "ENV 1 -> MORPH: FORMANT from A to I, the sine drops", t2, t);
    P.mod[D_MORPH][SRC_ENV1] = 0;
    dsp_note_off(83);
    dsp_note_on(45, 100);
    P.ftype = F_LP24;
    P.res = 0;
    P.cutoff = 50;
    P.mod[D_CUTOFF][SRC_LFO1] = 100;     /* +-10 octaves */
    P.g[G_LFO1].mode = TM_MS;
    P.g[G_LFO1].rate = 40;               /* ~0.4 Hz */
    {
        float lo = 1e9f, hi = 0.0f;
        for (i = 0; i < 2000; i++) {
            block();
            if (dv.cutoff < lo) lo = dv.cutoff;
            if (dv.cutoff > hi) hi = dv.cutoff;
        }
        t = log2((double)hi / lo);
        check(t > 10.5, "LFO 1 -> CUTOFF 100: octaves (all 10.9 it has)", t, 10.88);
    }
    dsp_all_off();
    for (i = 0; i < 100; i++) block();

    /* --- the effects the matrix moves, their knobs at 0: ENV 1 (held at 0.6) brings each in */
    patch_plain();
    dsp_note_on(45, 100);                /* A2: a sine at 110 Hz */
    for (i = 0; i < 60; i++) block();
    {
        float pk = 0.0f;
        double s2 = 0.0;
        int j;
        P.mod[D_DIRT][SRC_ENV1] = 100;   /* DIRT 0.6: 22 dB into the curve, the sine near a square */
        for (i = 0; i < 40; i++) block();
        for (i = 0; i < 100; i++) {
            block();
            for (j = 0; j < 128; j++) {
                s2 += (double)L[j] * L[j];
                if (fabsf(L[j]) > pk) pk = fabsf(L[j]);
            }
        }
        t = pk / sqrt(s2 / 12800.0);
        check(t < 1.2 && (dv.fx & 1u), "ENV 1 -> DIRT: the sine squared (its crest from 1.41)", t, 1.0);
        P.mod[D_DIRT][SRC_ENV1] = 0;
    }
    {
        float lo = 1e9f, hi = 0.0f;
        P.mod[D_PHASER][SRC_ENV1] = 100; /* PHASER 0.6, its sweep at 10 Hz: the sine's level rises and falls */
        P.phrate = 100;
        for (i = 0; i < 40; i++) block();
        for (i = 0; i < 400; i++) {
            float r = (float)out_rms(1);
            if (r < lo) lo = r;
            if (r > hi) hi = r;
        }
        check(lo < 0.85f * hi && (dv.fx & 2u), "ENV 1 -> PHASER: the sweep moves the sine's level", lo / hi, 0.7);
        P.mod[D_PHASER][SRC_ENV1] = 0;
        P.phrate = 0;
    }
    for (i = 0; i < 40; i++) block();
    t = out_rms(100);
    P.mod[D_SQUASH][SRC_ENV1] = 100;     /* SQUASH 0.6: the sine pulled down, then made up */
    for (i = 0; i < 100; i++) block();
    t2 = out_rms(100);
    check(fabs(20.0 * log10(t2 / t)) > 1.0 && (dv.fx & 8u), "ENV 1 -> SQUASH: the sine's level moved (dB)",
          20.0 * log10(t2 / t), -2.0);
    P.mod[D_SQUASH][SRC_ENV1] = 0;
    dsp_note_off(45);
    for (i = 0; i < 100; i++) block();
    dsp_note_on(57, 100);                /* a short note, then its release: REVERB's tail, fed only by the matrix */
    for (i = 0; i < 30; i++) block();
    dsp_note_off(57);
    for (i = 0; i < 10; i++) block();
    t = out_rms(40);
    P.mod[D_REVERB][SRC_ENV1] = 100;
    for (i = 0; i < 300; i++) block();
    dsp_note_on(57, 100);
    for (i = 0; i < 30; i++) block();
    dsp_note_off(57);
    for (i = 0; i < 10; i++) block();
    t2 = out_rms(40);
    check(t2 > 30.0 * t + 1e-6 && (dv.fx & 128u), "ENV 1 -> REVERB: a tail after the note", t2, t);
    P.mod[D_REVERB][SRC_ENV1] = 0;
    for (i = 0; i < 1500; i++) block();  /* (it rings on unfed, then stops) */
    check(!(dv.fx & 128u), "REVERB: stopped once its tail died", dv.fx, 0.0);
    dsp_all_off();
    for (i = 0; i < 100; i++) block();

    /* --- the shapes: every stock one valid, and every tool leaves a valid one */
    {
        uint32_t k, lfo, bad = 0, seed = 7;
        shape_t s, u;
        for (lfo = 0; lfo < 2; lfo++)
            for (k = 1; k < STOCK_N; k++) {
                shape_defaults(&s, lfo ? G_LFO1 : G_ENV1);
                stock_get(k, (int)lfo, &s);
                s.stock = 0;
                bad += !shape_valid(&s, (int)lfo);
                u = s;
                shape_double(&s);
                bad += !shape_valid(&s, (int)lfo);
                shape_half(&s);
                bad += !shape_valid(&s, (int)lfo);
                shape_mirror(&s);
                shape_mirror(&s);
                shape_flip(&s, (int)lfo);
                shape_flip(&s, (int)lfo);
                bad += !shape_valid(&s, (int)lfo);
                shape_random(&s, (int)lfo, &seed);
                shape_smooth(&s);
                bad += !shape_valid(&s, (int)lfo);
                if (shape_insert(&s, 0) >= 0) bad += !shape_valid(&s, (int)lfo);
                if (s.n > 2) shape_delete(&s, 1);
                bad += !shape_valid(&s, (int)lfo);
                s = u;
                shape_mirror(&s);
                shape_mirror(&s);
                bad += memcmp(&s.p, &u.p, sizeof(spt_t) * u.n) != 0;
            }
        check(bad == 0, "stock shapes and tools: shapes left unplayable", bad, 0);
        shape_defaults(&s, G_LFO1);
        stock_get(STK_RISE, 1, &s);      /* one tooth, doubled twice: four (Teeth's mock-up: 8 points) */
        s.stock = 0;
        shape_double(&s);
        shape_double(&s);
        check(s.n == 8, "x2 twice on one tooth: points", s.n, 8);
    }

    printf("movement: %d of %d checks passed\n", checks - fails, checks);
    return fails != 0;
}
