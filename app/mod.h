/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW's movement. ENV 1, ENV 2, LFO 1 and LFO 2 are each a shape drawn of up to 32 points joined by curves;
 * with VEL, PRESS, WHEEL and KEY they are the matrix's eight sources, and any of them moves any of 28 destinations
 * by -100 .. +100. The patch (dsp.h) holds the four shapes, their timing and the matrix.
 *
 * mod.c makes the stock shapes, does the SHAPE page's tools and holds the names and laws. The part that runs every
 * step (8 samples) is here, inline, for dsp.c's render: that runs from RAM and must call nothing in the flash. */
#pragma once
#include <stdint.h>

enum { G_ENV1, G_ENV2, G_LFO1, G_LFO2, G_N };                    /* the four drawn sources */
#define G_IS_LFO(g) ((g) >= G_LFO1)
enum { SRC_ENV1, SRC_ENV2, SRC_LFO1, SRC_LFO2, SRC_VEL, SRC_PRESS, SRC_WHEEL, SRC_KEY, SRC_N };
enum {                                                            /* the destinations, in the order the sound runs */
    D_PITCH, D_PITCH_A, D_PITCH_B, D_BEAT, D_DETUNE, D_WIDTH, D_WAVE_A, D_WAVE_B, D_WARP, D_WARP_A, D_WARP_B,
    D_MIX, D_SUB, D_NOISE, D_DRIVE, D_SHAPE, D_SHAPER_MIX, D_CUTOFF, D_RES, D_MORPH, D_LEVEL, D_PAN,
    D_LFO1_RATE, D_LFO2_RATE, D_DIRT, D_PHASER, D_SQUASH, D_REVERB, D_N
};
/* the ones a later build brings (shown with a dash, never summed) */
#define D_DEAD_MASK (1u << D_WAVE_A | 1u << D_WAVE_B | 1u << D_WARP | 1u << D_WARP_A | 1u << D_WARP_B | \
                     1u << D_SHAPE | 1u << D_SHAPER_MIX | 1u << D_MORPH | 1u << D_DIRT | 1u << D_PHASER | \
                     1u << D_SQUASH | 1u << D_REVERB)
#define NBLACK 11u                                                /* the black keys F#3 .. F#5 */
extern const uint8_t BLACK_DEST[NBLACK];                          /* the destination each one picks */
extern const uint8_t BLACK_KEY[NBLACK];                           /* its key, 0 = F3 */

enum { TM_MS, TM_SYNC, TM_KEY, TM_N };                            /* ENV: MS, SYNC, KEY; LFO: HZ, SYNC, KEY */
enum { TR_NOTE, TR_LEGATO, TR_LOOP, TR_N };                       /* ENV's TRIG */
enum { TR_FREE, TR_LNOTE, TR_ONCE };                              /* LFO's TRIG */
enum { SNAP_OFF, SNAP_4, SNAP_8, SNAP_16, SNAP_32, SNAP_N };

#define SHP_PTS 32u
#define SHP_T1 3840u                     /* a shape's length in its time units: 1/32 is 120, so the grid's steps
                                          * are whole */
typedef struct {
    uint16_t t;                          /* 0 .. SHP_T1 */
    int8_t lv, cv;                       /* level (ENV 0 .. 100, LFO -100 .. 100); the curve into this point,
                                          * -100 a slow swell .. 0 straight .. 100 a sharp snap */
} spt_t;
typedef struct {
    uint8_t n, stock;                    /* points (2 .. 32); 0: YOURS plays, else the stock shape that does */
    uint8_t mode, trig;                  /* TM_*; TR_* (an LFO's: TR_FREE, TR_LNOTE, TR_ONCE) */
    uint8_t rate, div, ratio, snap;      /* LENGTH (ENV) or RATE (LFO) 0..100, for MS / HZ and an ENV's KEY; SYNC's
                                          * division (0 .. NDIV-1); an LFO's KEY ratio (0 .. NRATIO-1); the grid */
    uint8_t hold, amt, rsv[2];           /* ENV: SUSTAIN (0 OFF, k: point k holds), LFO: FADE 0..100;
                                          * ENV: VELOCITY 0..100, LFO: PHASE 0..100 (of a cycle) */
    spt_t p[SHP_PTS];                    /* YOURS: kept while a stock shape plays */
} shape_t;

/* the stock shapes: 0 is YOURS */
#define STOCK_N 22u
enum { STK_YOURS, STK_ADSR, STK_PLUCK, STK_SWELL, STK_RISE, STK_FALL, STK_CRISE, STK_CFALL, STK_SAWUP, STK_SAWDN,
       STK_TRI, STK_SINE, STK_SQUARE, STK_PULSE, STK_TEETH, STK_STAIRSUP, STK_STAIRSDN, STK_BOUNCE, STK_GATE,
       STK_DOUBLE, STK_SH, STK_DRIFT };
#define STOCK_RANDOM(i) ((i) == STK_SH || (i) == STK_DRIFT)       /* a new random shape every cycle */

#define NDIV 17u                         /* SYNC: 1/32 .. 8 BARS */
#define NRATIO 9u                        /* an LFO's KEY: x1/4 .. x4 of the note's frequency */
extern const float DIV_BEATS[NDIV], RATIO_VAL[NRATIO];
extern const char *const DIV_NAME[NDIV], *const RATIO_NAME[NRATIO];

/* -------------------------------------------------------------------------------- names, laws (mod.c) --- */
const char *stock_name(uint32_t i);
const char *dest_name(uint32_t d);
const char *dest_group(uint32_t d);      /* "FILTER", "OSCILLATORS"... */
const char *src_name(uint32_t s);
int dest_black(uint32_t d);              /* its black key (0..10), -1 none */
float env_len_s(uint32_t rate);          /* MS: 10 ms .. 20 s */
float lfo_hz(uint32_t rate);             /* HZ: 0.02 .. 40 Hz */
float fade_s(uint32_t v);                /* FADE: 0 off, 10 ms .. 10 s */

/* ------------------------------------------------------------------------------ the shapes (mod.c) --- */
void stock_get(uint32_t i, int lfo, shape_t *s);   /* stock shape i's points into s (n and p only) */
void shape_defaults(shape_t *s, uint32_t g);       /* a patch's shape g as new: a stock shape, its timing */
int shape_valid(const shape_t *s, int lfo);        /* 1: as the render may play it */
void shape_fix(shape_t *s, int lfo);               /* made valid: clamped, in order, ends at 0 and SHP_T1 */
void shape_own(shape_t *s, int lfo);               /* a stock shape playing becomes YOURS (before an edit) */
int shape_insert(shape_t *s, uint32_t seg);        /* a point in the middle of segment seg: its index, -1 full */
int shape_delete(shape_t *s, uint32_t i);          /* 0 done; -1 an end point, or only two left */
int shape_double(shape_t *s);                      /* x2: 0 done, -1 over 32 points */
void shape_half(shape_t *s);                       /* /2: the first half, stretched */
void shape_mirror(shape_t *s);
void shape_flip(shape_t *s, int lfo);
void shape_random(shape_t *s, int lfo, uint32_t *seed);   /* new levels, the same times */
int shape_smooth(shape_t *s);                      /* every corner rounded: 0 done, -1 no room for it all */
uint32_t snap_step(uint32_t snap);                 /* the grid's step in time units, 1 when off */

/* ---------------------------------------------------------------------------- every step (inline) --- */
/* a curve between two points: u 0..1 along the segment, c the point's curve. Rational, so cheap: -100 swell
 * (slow start, k = 24), 0 straight, +100 snap (a fast start that settles, k = 24) */
static inline __attribute__((always_inline)) float curve_f(float u, int32_t c)
{
    float k;
    if (!c) return u;
    k = (float)(c * c) * (24.0f / 10000.0f);
    return c > 0 ? (1.0f + k) * u / (1.0f + k * u) : u / (1.0f + k * (1.0f - u));
}

/* the level of shape s at x (0 .. SHP_T1), in its own units (-100 .. 100). *seg is the caller's: where the last
 * read was, so a position that moves forward finds its segment at once. Stacked points (the same time) are a
 * vertical edge: the later one wins from that time on */
static inline __attribute__((always_inline)) float shp_level(const shape_t *s, float x, uint32_t *seg)
{
    uint32_t i = *seg, n = s->n;
    const spt_t *p = s->p;
    float t0, t1, l0, l1;
    if (n < 2u) return n ? (float)p[0].lv : 0.0f;
    if (i > n - 2u || x < (float)p[i].t) i = 0;
    while (i < n - 2u && x >= (float)p[i + 1u].t) i++;
    *seg = i;
    t0 = (float)p[i].t;
    t1 = (float)p[i + 1u].t;
    l0 = (float)p[i].lv;
    l1 = (float)p[i + 1u].lv;
    if (t1 <= t0 || x >= t1) return l1;
    if (x <= t0) return l0;
    return l0 + (l1 - l0) * curve_f((x - t0) / (t1 - t0), p[i + 1u].cv);
}

/* the matrix's depth for a knob of -100 .. 100: squared, so small amounts are fine (vibrato) and big ones wide */
static inline float mod_depth(int32_t a)
{
    float x = (float)a / 100.0f;
    return x < 0.0f ? -x * x : x * x;
}
