/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* The voice against another build of itself, float for float: every sample's bits hashed, and the screen's view (the
 * sources, the matrix, the cutoff, the peak, the beat, the scope), over scenes that hold still (where the render's
 * caches answer) and scenes that move (where they must not). tests/same_as.sh builds it with another revision's
 * dsp.c and with this one's, on one core and two, and compares the hashes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsp.h"

int plat_cpu2_on(void) { return 1; }
static int way;
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg) { if (!way) return 0; fn(arg); return 1; }
int plat_cpu2_wait(void) { return 0; }
uint32_t plat_ticks24(void) { return 0; }

static uint64_t h = 1469598103934665603ull, hs;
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
        /* the screen's view too: the scope, the sources, the matrix, the cutoff, the peak */
        for (j = 0; j < SRC_N; j++) { memcpy(&u, (const void *)&dv.src[j], 4); hs = (hs ^ u) * 1099511628211ull; }
        for (j = 0; j < D_N; j++) { memcpy(&u, (const void *)&dv.mod[j], 4); hs = (hs ^ u) * 1099511628211ull; }
        memcpy(&u, (const void *)&dv.cutoff, 4); hs = (hs ^ u) * 1099511628211ull;
        memcpy(&u, (const void *)&dv.peak, 4); hs = (hs ^ u) * 1099511628211ull;
        memcpy(&u, (const void *)&dv.beat_ph, 4); hs = (hs ^ u) * 1099511628211ull;
        hs = (hs ^ dv.wrap_at ^ dv.scope_w << 13) * 1099511628211ull;
        for (j = 0; j < DSP_SCOPE; j += 37u) { memcpy(&u, &dsp_scope[j], 4); hs = (hs ^ u) * 1099511628211ull; }
    }
}

static void origin(void)
{
    uint32_t g;
    memset(&P, 0, sizeof P);
    P.wave[0] = P.wave[1] = W_SAW;
    P.voices[0] = P.voices[1] = 1;
    P.beat = 40;
    P.blend = 100;
    P.mix = 50;
    P.sub_clean = 1;
    P.ftype = F_LP24;
    P.cutoff = 44;
    P.res = 18;
    P.a = 5;
    P.d = 50;
    P.s = 100;
    P.r = 25;
    P.bend = 2;
    P.phase = PH_RESET;
    P.velo = 30;
    P.level = 74;
    for (g = 0; g < G_N; g++) shape_defaults(&P.g[g], g);
}

int main(int argc, char **argv)
{
    way = argc > 1 ? atoi(argv[1]) : 0;
    dsp_init();
    dsp_cores(way);
    origin();
    /* 1. ORIGIN held: everything settles */
    dsp_note_on(36, 100);
    blocks(200);
    dsp_bend(0.5f);                      /* a bend, held, then back */
    blocks(30);
    dsp_bend(0.0f);
    blocks(30);
    dsp_tune(7.0f);                      /* TUNE */
    blocks(30);
    dsp_tune(0.0f);
    dsp_note_on(43, 60);                 /* another note (MONO), softer */
    blocks(60);
    dsp_note_off(43);
    dsp_note_off(36);
    blocks(120);                         /* the release to silence */
    /* 2. the filter types under a held note; RES moved by the knob */
    dsp_note_on(40, 90);
    blocks(40);
    P.ftype = F_LP12;
    blocks(40);
    P.ftype = F_BP;
    P.res = 60;
    blocks(40);
    P.ftype = F_HP;
    blocks(40);
    P.ftype = F_LP24;
    P.res = 18;
    blocks(40);
    /* 3. the sub, CLEAN then THRU; drive; noise; KEY tracking; the cutoff knob */
    P.sub = 60;
    blocks(40);
    P.sub_clean = 0;
    blocks(40);
    P.sub_wave = SUB_TRI2;
    blocks(40);
    P.drive = 40;
    blocks(40);
    P.noise = 20;
    blocks(40);
    P.key = 50;
    P.cutoff = 60;
    blocks(40);
    dsp_note_off(40);
    blocks(80);
    /* 4. GLIDE and LEGATO, slides held */
    P.mode = VM_LEGATO;
    P.glide = 30;
    dsp_note_on(36, 100);
    blocks(40);
    dsp_note_on(48, 100);
    blocks(80);
    dsp_note_off(48);
    blocks(40);
    dsp_note_off(36);
    blocks(60);
    /* 5. LEVEL and PAN from VEL and KEY (still within a note, moving between); ENV 1 on CUTOFF; WIDTH */
    P.mod[D_LEVEL][SRC_VEL] = -40;
    P.mod[D_PAN][SRC_KEY] = 70;
    P.mod[D_CUTOFF][SRC_ENV1] = 40;
    dsp_note_on(30, 50);
    blocks(60);
    dsp_note_on(55, 120);
    blocks(60);
    P.width = 60;
    P.voices[0] = 3;
    P.voices[1] = 2;
    P.detune[0] = P.detune[1] = 30;
    blocks(60);
    dsp_note_off(55);
    dsp_note_off(30);
    blocks(80);
    /* 6. LFO 1 on PITCH (vibrato), the wheel and pressure moving */
    P.mod[D_PITCH][SRC_LFO1] = 10;
    P.mod[D_RES][SRC_WHEEL] = 50;
    P.mod[D_SUB][SRC_PRESS] = 50;
    dsp_note_on(33, 90);
    blocks(40);
    dsp_wheel(0.7f);
    dsp_press(0.4f);
    blocks(60);
    dsp_shape_busy = 1;                  /* the UI half way through a shape */
    P.g[G_LFO1].rate = 70;
    blocks(5);
    dsp_shape_busy = 0;
    blocks(40);
    dsp_bpm(120.0f);
    P.g[G_LFO1].mode = TM_SYNC;
    blocks(40);
    dsp_shed();
    blocks(30);
    dsp_unshed();
    blocks(30);
    dsp_note_off(33);
    blocks(80);
    printf("%016llx %016llx\n", (unsigned long long)h, (unsigned long long)hs);
    return 0;
}
