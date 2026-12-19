/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW's render on two cores (dsp.c's passes: the second core takes the upper half of each oscillator's voices,
 * then the right channel's chain). It must sound the same as one core, to the bit, whichever way the second core
 * behaves: it takes every job (way 1); it can't take one (way 2); it runs every third one wrong, here twice, and
 * drops it (way 3: cpu2_fallback, where the state before the job comes back and the first core does it again).
 * Way 0 is one core. tests/run_tests.sh builds it with FM1B_CPU2, runs each way and compares the hashes it prints.
 *
 * The patch: uneven unison (8 and 5 voices), stereo with WIDTH moving (and later mono, and the cross-fade back),
 * the sub THRU and noise (random numbers drawn in the render beside S&H's), drive moving, the four filter types, notes
 * held, slid and let go, the CPU guard shedding voices and giving them back, and one voice each (no job for the
 * second core) and then two and one */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsp.h"

static int way, njobs, drop;

int plat_cpu2_on(void) { return 1; }
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    if (way == 2) return 0;              /* it can't take a job: the first core does it */
    if (way == 3 && ++njobs % 3 == 0) {  /* a job run wrong (twice over), then dropped */
        fn(arg);
        fn(arg);
        drop = 1;
        return 1;
    }
    fn(arg);
    return 1;
}
int plat_cpu2_wait(void)
{
    if (!drop) return 0;
    drop = 0;
    return -1;
}
uint32_t plat_ticks24(void) { return 0; }

static uint64_t h = 1469598103934665603ull;   /* FNV-1a over every sample's bits */
static float L[128], R[128];
static void blocks(int n)
{
    int i;
    uint32_t j, k, u;
    for (i = 0; i < n; i++) {
        dsp_render(L, R, 128);
        for (j = 0; j < 128u; j++) {
            memcpy(&u, &L[j], 4);
            for (k = 0; k < 4u; k++) { h ^= (u >> (8u * k)) & 0xFFu; h *= 1099511628211ull; }
            memcpy(&u, &R[j], 4);
            for (k = 0; k < 4u; k++) { h ^= (u >> (8u * k)) & 0xFFu; h *= 1099511628211ull; }
        }
    }
}

int main(int argc, char **argv)
{
    uint32_t g;
    way = argc > 1 ? atoi(argv[1]) : 0;
    dsp_init();
    dsp_cores(way != 0);
    memset(&P, 0, sizeof P);
    P.wave[0] = W_SAW;
    P.wave[1] = W_SQUARE;
    P.voices[0] = 8;
    P.voices[1] = 5;
    P.detune[0] = 40;
    P.detune[1] = 30;
    P.width = 70;
    P.blend = 80;
    P.mix = 50;
    P.beat = 30;
    P.sub = 40;
    P.sub_wave = SUB_SINE1;
    P.sub_clean = 0;                     /* THRU */
    P.noise = 10;
    P.drive = 30;
    P.ftype = F_LP24;
    P.cutoff = 55;
    P.res = 30;
    P.key = 40;
    P.a = 5;
    P.d = 50;
    P.s = 80;
    P.r = 30;
    P.level = 60;
    P.bend = 2;
    P.glide = 20;
    P.mode = VM_LEGATO;
    P.phase = PH_RANDOM;
    for (g = 0; g < G_N; g++) shape_defaults(&P.g[g], g);
    P.g[G_LFO2].stock = STK_SH;          /* S&H: its random levels drawn in the render, between the noise's */
    P.mod[D_CUTOFF][SRC_LFO2] = 50;
    P.mod[D_DETUNE][SRC_LFO1] = 40;
    P.mod[D_WIDTH][SRC_LFO1] = 50;
    P.mod[D_PITCH][SRC_ENV1] = 20;
    P.mod[D_NOISE][SRC_LFO2] = 40;
    P.mod[D_DRIVE][SRC_ENV2] = 30;
    dsp_note_on(36, 100);
    blocks(60);
    dsp_note_on(43, 80);                 /* slid into (LEGATO) */
    blocks(60);
    dsp_note_off(43);
    blocks(40);
    P.ftype = F_LP12;
    blocks(40);
    P.ftype = F_BP;
    blocks(30);
    P.ftype = F_HP;
    blocks(30);
    P.ftype = F_LP24;
    dsp_shed();                          /* the CPU guard: 7 and 4 voices, then 6 and 3 */
    blocks(20);
    dsp_shed();
    blocks(20);
    dsp_unshed_one();
    blocks(20);
    dsp_note_off(36);
    blocks(60);
    P.mod[D_WIDTH][SRC_LFO1] = 0;        /* mono: WIDTH 0 and nothing moving it (one block cross-fading first) */
    P.width = 0;
    P.sub_clean = 1;                     /* CLEAN */
    dsp_note_on(31, 120);
    blocks(80);
    P.width = 40;                        /* stereo again */
    blocks(40);
    dsp_note_off(31);
    blocks(60);
    P.voices[0] = P.voices[1] = 1;       /* one voice each: all on the first core */
    dsp_note_on(38, 90);
    blocks(40);
    P.voices[0] = 2;                     /* two and one: the second core takes A's second */
    blocks(40);
    dsp_note_off(38);
    blocks(30);
    /* WARP: every kind, on 7 and 4 voices (FM and RM read the other's voice v mod its count, either core), moved by
     * LFO 1 through WARP and ENV 1 through WARP B; SYNC's slaves, FM and RM's copies kept or put back like the phases */
    P.voices[0] = 7;
    P.voices[1] = 4;
    P.width = 60;
    P.mod[D_WARP][SRC_LFO1] = 40;
    P.mod[D_WARP_B][SRC_ENV1] = 30;
    {
        uint32_t k;
        for (k = 0; k < WP_N; k++) {
            P.warp[0] = (uint8_t)k;
            P.warp[1] = (uint8_t)((k + 3u) % WP_N);
            P.wamt[0] = (uint8_t)(20u + 10u * k);
            P.wamt[1] = (uint8_t)(70u - 5u * k);
            dsp_note_on(40 + (int32_t)k, 100);
            blocks(25);
            dsp_note_off(40 + (int32_t)k);
            blocks(5);
        }
    }
    /* the shaper: every ALGORITHM, before the filter and after it, its SHAPE and MIX moved by LFO 1 and ENV 2 (CRUSH's
     * held sample, ADAA's last sample and the DC filter kept or put back like the filter's state), in stereo and mono */
    P.mod[D_WARP][SRC_LFO1] = 0;
    P.mod[D_WARP_B][SRC_ENV1] = 0;
    P.wamt[0] = P.wamt[1] = 0;
    P.mod[D_SHAPE][SRC_LFO1] = 60;
    P.mod[D_SHAPER_MIX][SRC_ENV2] = -50;
    {
        uint32_t k;
        for (k = 0; k < 2u * SH_N; k++) {
            P.shaper = (uint8_t)(k % SH_N);
            P.place = (uint8_t)(k / SH_N);
            P.drive = (uint8_t)(15u + 9u * (k % SH_N));
            P.shape = (uint8_t)(10u * (k % 9u));
            P.shdry = (uint8_t)(k % 3u == 0u ? 0u : 30u);
            P.width = (uint8_t)(k % 4u == 3u ? 0u : 50u);
            dsp_note_on(36 + (int32_t)k, 110);
            blocks(20);
            dsp_note_off(36 + (int32_t)k);
            blocks(4);
        }
    }
    /* the new filters: NOTCH, COMB (its two tubes' delay lines: the job's samples kept and put back) and FORMANT, with
     * MORPH and CUTOFF moving, in stereo and mono */
    P.mod[D_SHAPE][SRC_LFO1] = 0;
    P.mod[D_SHAPER_MIX][SRC_ENV2] = 0;
    P.shaper = SH_FOLD;
    P.drive = 20;
    P.shape = 0;
    P.shdry = 0;
    P.place = PL_PRE;
    P.mod[D_MORPH][SRC_LFO1] = 70;
    P.mod[D_CUTOFF][SRC_ENV2] = 30;
    {
        uint32_t k;
        for (k = 0; k < 9u; k++) {
            P.ftype = (uint8_t)(F_NOTCH + k % 3u);
            P.cutoff = (uint8_t)(40u + 5u * k);
            P.res = (uint8_t)(30u + 8u * k);
            P.morph = (uint8_t)(12u * k);
            P.key = (uint8_t)(k & 1u ? 100u : 0u);
            P.width = (uint8_t)(k % 4u == 3u ? 0u : 60u);
            dsp_note_on(33 + 4 * (int32_t)k, 110);
            blocks(30);
            dsp_note_off(33 + 4 * (int32_t)k);
            blocks(4);
        }
    }
    /* the effects (after the voice, on the first core: the same however the second behaves): each in and out, the
     * matrix moving DIRT, the PHASER, SQUASH and REVERB, the sound going mono and stereo under them, REVERB's tail */
    P.mod[D_MORPH][SRC_LFO1] = 0;
    P.mod[D_CUTOFF][SRC_ENV2] = 0;
    P.ftype = F_LP24;
    P.cutoff = 55;
    P.mod[D_DIRT][SRC_LFO1] = 40;
    P.mod[D_PHASER][SRC_ENV2] = 50;
    P.mod[D_SQUASH][SRC_LFO2] = -30;
    P.mod[D_REVERB][SRC_ENV1] = 60;
    {
        uint32_t k;
        for (k = 0; k < 12u; k++) {
            P.dirt = (uint8_t)(k % 3u ? 15u * k : 0u);
            P.dtype = (uint8_t)(k % DT_N);
            P.tone = (int8_t)(k % 4u == 1u ? -60 : k % 4u == 2u ? 70 : 0);
            P.phaser = (uint8_t)(k & 1u ? 60u : 0u);
            P.phrate = (uint8_t)(10u * k);
            P.chorus = (uint8_t)(k % 4u ? 20u + 6u * k : 0u);
            P.cmode = (uint8_t)(k / 6u);
            P.crate = (uint8_t)(8u * k);
            P.sqdepth = (uint8_t)(k % 5u ? 90u - 5u * k : 0u);
            P.sqtime = (uint8_t)(7u * k);
            P.squp = (uint8_t)(k * 3u);
            P.sqdown = (uint8_t)(50u - k * 4u);
            P.lowcut = (uint8_t)(k % 3u == 2u ? 30u : 0u);
            P.submono = (uint8_t)(k % 2u ? 48u : 0u);
            P.tilt = (int8_t)(k % 5u == 1u ? -40 : k % 5u == 3u ? 50 : 0);
            P.reverb = (uint8_t)(k < 9u ? 10u * k : 0u);
            P.size = (uint8_t)(9u * k);
            P.width = (uint8_t)(k % 4u == 3u ? 0u : 50u);
            if (k == 10u) P.mod[D_REVERB][SRC_ENV1] = 0;   /* (its tail rings on, then stops) */
            dsp_note_on(36 + 2 * (int32_t)k, 100);
            blocks(30);
            dsp_note_off(36 + 2 * (int32_t)k);
            blocks(8);
        }
        blocks(400);
    }
    printf("%016llx\n", (unsigned long long)h);
    return 0;
}
