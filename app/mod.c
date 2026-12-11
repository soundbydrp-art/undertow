/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW's movement (mod.h): the stock shapes, the SHAPE page's tools, the names and the laws. None of this runs
 * every step: the render reads shapes with mod.h's inline part. */
#include "mod.h"
#include "fastmath.h"

const uint8_t BLACK_DEST[NBLACK] = {D_PITCH, D_BEAT, D_DETUNE, D_WARP, D_MIX, D_DRIVE,
                                    D_SHAPE, D_CUTOFF, D_RES, D_MORPH, D_LEVEL};
const uint8_t BLACK_KEY[NBLACK] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};   /* F#3 G#3 A#3 C#4 D#4 F#4 G#4 A#4
                                                                                * C#5 D#5 F#5 */

static const char *const DEST_NAME[D_N] = {
    "PITCH", "PITCH A", "PITCH B", "BEAT", "DETUNE", "WIDTH", "WAVE A", "WAVE B", "WARP", "WARP A", "WARP B",
    "A - B", "SUB", "NOISE", "DRIVE", "SHAPE", "SHAPER MIX", "CUTOFF", "RES", "MORPH", "LEVEL", "PAN",
    "LFO 1 RATE", "LFO 2 RATE", "DIRT", "PHASER", "SQUASH", "REVERB"};
static const uint8_t DEST_GROUP[D_N] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6,
                                        7, 7, 7, 7};
static const char *const GROUP_NAME[8] = {"PITCH", "OSCILLATORS", "MIX", "SHAPER", "FILTER", "OUTPUT", "LFOS",
                                          "FX"};
static const char *const SRC_NAME[SRC_N] = {"ENV 1", "ENV 2", "LFO 1", "LFO 2", "VEL", "PRESS", "WHEEL", "KEY"};

const float DIV_BEATS[NDIV] = {0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 2.0f / 3.0f, 0.75f, 1.0f,
                               4.0f / 3.0f, 1.5f, 2.0f, 3.0f, 4.0f, 8.0f, 16.0f, 32.0f};
const char *const DIV_NAME[NDIV] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4",
                                    "1/2T", "1/4D", "1/2", "1/2D", "1 BAR", "2 BARS", "4 BARS", "8 BARS"};
const float RATIO_VAL[NRATIO] = {0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f};
const char *const RATIO_NAME[NRATIO] = {"X1/4", "X1/3", "X1/2", "X2/3", "X1", "X3/2", "X2", "X3", "X4"};

static const char *const STOCK_NAME[STOCK_N] = {
    "YOURS", "ADSR", "PLUCK", "SWELL", "RISE", "FALL", "CURVE RISE", "CURVE FALL", "SAW UP", "SAW DOWN",
    "TRIANGLE", "SINE", "SQUARE", "PULSE", "TEETH", "STAIRS UP", "STAIRS DOWN", "BOUNCE", "GATE", "DOUBLE HIT",
    "S&H", "DRIFT"};

const char *stock_name(uint32_t i) { return i < STOCK_N ? STOCK_NAME[i] : "?"; }
const char *dest_name(uint32_t d) { return d < D_N ? DEST_NAME[d] : "?"; }
const char *dest_group(uint32_t d) { return d < D_N ? GROUP_NAME[DEST_GROUP[d]] : ""; }
const char *src_name(uint32_t s) { return s < SRC_N ? SRC_NAME[s] : "?"; }

int dest_black(uint32_t d)
{
    uint32_t i;
    for (i = 0; i < NBLACK; i++)
        if (BLACK_DEST[i] == d) return (int)i;
    return -1;
}

float env_len_s(uint32_t rate) { return 0.01f * fm_exp2f((float)rate / 100.0f * 10.965784f); }   /* x 2000 */
float lfo_hz(uint32_t rate) { return 0.02f * fm_exp2f((float)rate / 100.0f * 10.965784f); }
float fade_s(uint32_t v) { return v ? 0.01f * fm_exp2f((float)v / 100.0f * 9.965784f) : 0.0f; }   /* x 1000 */

/* ---------------------------------------------------------------------------------------- the stock --- */
/* in an envelope's units (levels 0 .. 100); an LFO's are 2 x level - 100. Times: SHP_T1 = 3840 is the whole */
typedef struct { uint16_t t; int8_t lv, cv; } st_pt_t;
#define Q (SHP_T1 / 4u)                  /* a quarter */
#define E (SHP_T1 / 8u)                  /* an eighth */
static const st_pt_t S_ADSR[] = {{0, 0, 0}, {384, 100, 30}, {1152, 60, 60}, {2688, 60, 0}, {3840, 0, 60}};
static const st_pt_t S_PLUCK[] = {{0, 100, 0}, {1152, 10, 80}, {3840, 0, 40}};
static const st_pt_t S_SWELL[] = {{0, 0, 0}, {3840, 100, -60}};
static const st_pt_t S_RISE[] = {{0, 0, 0}, {3840, 100, 0}};
static const st_pt_t S_FALL[] = {{0, 100, 0}, {3840, 0, 0}};
static const st_pt_t S_CRISE[] = {{0, 0, 0}, {3840, 100, 60}};
static const st_pt_t S_CFALL[] = {{0, 100, 0}, {3840, 0, 60}};
static const st_pt_t S_TRI[] = {{0, 0, 0}, {2 * Q, 100, 0}, {3840, 0, 0}};
static const st_pt_t S_SINE[] = {{0, 50, 0}, {Q, 100, 24}, {2 * Q, 50, -24}, {3 * Q, 0, 24}, {3840, 50, -24}};
static const st_pt_t S_SQUARE[] = {{0, 100, 0}, {2 * Q, 100, 0}, {2 * Q, 0, 0}, {3840, 0, 0}};
static const st_pt_t S_PULSE[] = {{0, 100, 0}, {Q, 100, 0}, {Q, 0, 0}, {3840, 0, 0}};
static const st_pt_t S_TEETH[] = {{0, 0, 0}, {Q, 100, 40}, {Q, 0, 0}, {2 * Q, 100, 40}, {2 * Q, 0, 0},
                                  {3 * Q, 100, 40}, {3 * Q, 0, 0}, {3840, 100, 40}};
static const st_pt_t S_STUP[] = {{0, 0, 0}, {Q, 0, 0}, {Q, 33, 0}, {2 * Q, 33, 0}, {2 * Q, 67, 0}, {3 * Q, 67, 0},
                                 {3 * Q, 100, 0}, {3840, 100, 0}};
static const st_pt_t S_STDN[] = {{0, 100, 0}, {Q, 100, 0}, {Q, 67, 0}, {2 * Q, 67, 0}, {2 * Q, 33, 0},
                                 {3 * Q, 33, 0}, {3 * Q, 0, 0}, {3840, 0, 0}};
static const st_pt_t S_BOUNCE[] = {{0, 100, 0}, {768, 0, -50}, {1344, 60, 50}, {1920, 0, -50}, {2304, 30, 50},
                                   {2688, 0, -50}, {2918, 12, 50}, {3149, 0, -50}, {3840, 0, 0}};
static const st_pt_t S_GATE[] = {{0, 100, 0}, {3072, 100, 0}, {3072, 0, 0}, {3840, 0, 0}};
static const st_pt_t S_DOUBLE[] = {{0, 100, 0}, {768, 0, 60}, {Q, 0, 0}, {Q, 80, 0}, {2 * Q, 0, 60}, {3840, 0, 0}};
/* S&H: eight steps; DRIFT: eight targets joined by S-curves (a swell to each midpoint, a snap into each target).
 * The render rolls new levels every cycle (dsp.c); these are what the page shows */
static const st_pt_t S_SH[] = {{0, 50, 0}, {E, 50, 0}, {E, 80, 0}, {2 * E, 80, 0}, {2 * E, 20, 0}, {3 * E, 20, 0},
                               {3 * E, 65, 0}, {4 * E, 65, 0}, {4 * E, 35, 0}, {5 * E, 35, 0}, {5 * E, 90, 0},
                               {6 * E, 90, 0}, {6 * E, 10, 0}, {7 * E, 10, 0}, {7 * E, 55, 0}, {3840, 55, 0}};
static const st_pt_t S_DRIFT[] = {{0, 50, 0}, {240, 65, -40}, {480, 80, 40}, {720, 50, -40}, {960, 20, 40},
                                  {1200, 43, -40}, {1440, 65, 40}, {1680, 50, -40}, {1920, 35, 40}, {2160, 63, -40},
                                  {2400, 90, 40}, {2640, 50, -40}, {2880, 10, 40}, {3120, 33, -40}, {3360, 55, 40},
                                  {3600, 53, -40}, {3840, 50, 40}};
#undef Q
#undef E
#define S_(a) {a, (uint8_t)(sizeof a / sizeof a[0])}
static const struct { const st_pt_t *p; uint8_t n; } STOCK[STOCK_N] = {
    {S_RISE, 2}, S_(S_ADSR), S_(S_PLUCK), S_(S_SWELL), S_(S_RISE), S_(S_FALL), S_(S_CRISE), S_(S_CFALL),
    S_(S_RISE), S_(S_FALL), S_(S_TRI), S_(S_SINE), S_(S_SQUARE), S_(S_PULSE), S_(S_TEETH), S_(S_STUP), S_(S_STDN),
    S_(S_BOUNCE), S_(S_GATE), S_(S_DOUBLE), S_(S_SH), S_(S_DRIFT)};
#undef S_

void stock_get(uint32_t i, int lfo, shape_t *s)
{
    uint32_t k;
    if (i < 1u || i >= STOCK_N) i = STK_RISE;
    s->n = STOCK[i].n;
    for (k = 0; k < s->n; k++) {
        int32_t lv = STOCK[i].p[k].lv;
        s->p[k].t = STOCK[i].p[k].t;
        s->p[k].lv = (int8_t)(lfo ? 2 * lv - 100 : lv);
        s->p[k].cv = STOCK[i].p[k].cv;
    }
}

void shape_defaults(shape_t *s, uint32_t g)
{
    static const uint8_t STK[G_N] = {STK_ADSR, STK_PLUCK, STK_SINE, STK_TRI};
    int lfo = G_IS_LFO(g);
    uint32_t k;
    for (k = 0; k < sizeof *s; k++) ((uint8_t *)s)[k] = 0;
    stock_get(STK[g], lfo, s);           /* YOURS starts as the stock shape */
    s->stock = STK[g];
    s->mode = g == G_LFO2 ? TM_SYNC : TM_MS;
    s->trig = g == G_LFO2 ? TR_LNOTE : (uint8_t)(lfo ? TR_FREE : TR_NOTE);
    s->rate = g == G_ENV2 ? 40u : 50u;
    s->div = 8u;                         /* 1/4 */
    s->ratio = 4u;                       /* x1 */
    s->hold = g == G_ENV1 ? 4u : 0u;     /* ADSR holds at its fourth point */
}

/* --------------------------------------------------------------------------------------- checks --- */
int shape_valid(const shape_t *s, int lfo)
{
    uint32_t k;
    int32_t lo = lfo ? -100 : 0;
    if (s->n < 2u || s->n > SHP_PTS || s->stock >= STOCK_N || s->mode >= TM_N || s->trig >= (lfo ? 3u : TR_N) ||
        s->rate > 100u || s->div >= NDIV || s->ratio >= NRATIO || s->snap >= SNAP_N || s->amt > 100u ||
        s->hold > (lfo ? 100u : SHP_PTS))
        return 0;
    if (s->p[0].t != 0u || s->p[s->n - 1u].t != SHP_T1) return 0;
    for (k = 0; k < s->n; k++) {
        if (s->p[k].lv < lo || s->p[k].lv > 100 || s->p[k].cv < -100 || s->p[k].cv > 100) return 0;
        if (k && s->p[k].t < s->p[k - 1u].t) return 0;
    }
    return 1;
}

static int8_t clamp8(int32_t v, int32_t lo, int32_t hi) { return (int8_t)(v < lo ? lo : v > hi ? hi : v); }

void shape_fix(shape_t *s, int lfo)
{
    uint32_t k, j;
    if (s->n < 2u || s->n > SHP_PTS) {
        stock_get(STK_RISE, lfo, s);
        s->stock = 0;
    }
    for (k = 1; k < s->n; k++)               /* in order of time (stable: stacked points keep theirs) */
        for (j = k; j && s->p[j].t < s->p[j - 1u].t; j--) {
            spt_t t = s->p[j];
            s->p[j] = s->p[j - 1u];
            s->p[j - 1u] = t;
        }
    for (k = 0; k < s->n; k++) {
        if (s->p[k].t > SHP_T1) s->p[k].t = SHP_T1;
        s->p[k].lv = clamp8(s->p[k].lv, lfo ? -100 : 0, 100);
        s->p[k].cv = clamp8(s->p[k].cv, -100, 100);
    }
    s->p[0].t = 0;
    s->p[s->n - 1u].t = SHP_T1;
    if (s->stock >= STOCK_N) s->stock = 0;
    if (s->mode >= TM_N) s->mode = TM_MS;
    if (s->trig >= (lfo ? 3u : TR_N)) s->trig = 0;
    if (s->rate > 100u) s->rate = 100;
    if (s->div >= NDIV) s->div = 8;
    if (s->ratio >= NRATIO) s->ratio = 4;
    if (s->snap >= SNAP_N) s->snap = 0;
    if (s->amt > 100u) s->amt = 100;
    if (s->hold > (lfo ? 100u : SHP_PTS)) s->hold = 0;
}

void shape_own(shape_t *s, int lfo)
{
    if (!s->stock) return;
    stock_get(s->stock, lfo, s);
    s->stock = 0;
}

uint32_t snap_step(uint32_t snap)
{
    static const uint16_t STEP[SNAP_N] = {1, SHP_T1 / 4u, SHP_T1 / 8u, SHP_T1 / 16u, SHP_T1 / 32u};
    return snap < SNAP_N ? STEP[snap] : 1u;
}

/* ---------------------------------------------------------------------------------------- the tools --- */
int shape_insert(shape_t *s, uint32_t seg)
{
    uint32_t k, t;
    uint32_t sg = seg;
    float lv;
    if (s->n >= SHP_PTS || seg + 1u >= s->n) return -1;
    t = ((uint32_t)s->p[seg].t + s->p[seg + 1u].t) / 2u;
    lv = shp_level(s, (float)t, &sg);
    for (k = s->n; k > seg + 1u; k--) s->p[k] = s->p[k - 1u];
    s->p[seg + 1u].t = (uint16_t)t;
    s->p[seg + 1u].lv = (int8_t)(lv + (lv >= 0.0f ? 0.5f : -0.5f));
    s->p[seg + 1u].cv = s->p[seg + 2u].cv;   /* (both halves bend as the segment did) */
    s->n++;
    return (int)(seg + 1u);
}

int shape_delete(shape_t *s, uint32_t i)
{
    uint32_t k;
    if (s->n <= 2u || i == 0u || i + 1u >= s->n) return -1;
    for (k = i; k + 1u < s->n; k++) s->p[k] = s->p[k + 1u];
    s->n--;
    return 0;
}

int shape_double(shape_t *s)
{
    uint32_t n = s->n, k, m, join = s->p[n - 1u].lv == s->p[0].lv;   /* the two halves meet without an edge */
    spt_t q[SHP_PTS];
    if (2u * n - join > SHP_PTS) return -1;
    for (k = 0; k < n; k++) {
        q[k] = s->p[k];
        q[k].t = (uint16_t)(s->p[k].t / 2u);
    }
    m = n;
    for (k = join; k < n; k++) {
        q[m] = s->p[k];
        q[m].t = (uint16_t)(SHP_T1 / 2u + s->p[k].t / 2u);
        m++;
    }
    q[m - 1u].t = SHP_T1;
    for (k = 0; k < m; k++) s->p[k] = q[k];
    s->n = (uint8_t)m;
    return 0;
}

void shape_half(shape_t *s)
{
    uint32_t k, m = 0, seg = 0, h = SHP_T1 / 2u;
    float lv = shp_level(s, (float)h, &seg);
    spt_t q[SHP_PTS];
    for (k = 0; k < s->n && s->p[k].t <= h; k++) q[m++] = s->p[k];
    if (q[m - 1u].t < h) {               /* cut the segment that crosses the middle */
        q[m].t = (uint16_t)h;
        q[m].lv = (int8_t)(lv + (lv >= 0.0f ? 0.5f : -0.5f));
        q[m].cv = s->p[k < s->n ? k : s->n - 1u].cv;
        m++;
    }
    for (k = 0; k < m; k++) {
        s->p[k] = q[k];
        s->p[k].t = (uint16_t)(q[k].t * 2u);
    }
    if (m < 2u) {                        /* (a shape that was all one edge at the middle) */
        s->p[1] = s->p[0];
        m = 2;
    }
    s->p[m - 1u].t = SHP_T1;
    s->n = (uint8_t)m;
}

void shape_mirror(shape_t *s)
{
    uint32_t n = s->n, k;
    spt_t q[SHP_PTS];
    for (k = 0; k < n; k++) {
        q[k].t = (uint16_t)(SHP_T1 - s->p[n - 1u - k].t);
        q[k].lv = s->p[n - 1u - k].lv;
        q[k].cv = k ? (int8_t)-s->p[n - k].cv : 0;   /* backwards, a snap is a swell */
    }
    for (k = 0; k < n; k++) s->p[k] = q[k];
}

void shape_flip(shape_t *s, int lfo)
{
    uint32_t k;
    for (k = 0; k < s->n; k++) s->p[k].lv = (int8_t)(lfo ? -s->p[k].lv : 100 - s->p[k].lv);
}

void shape_random(shape_t *s, int lfo, uint32_t *seed)
{
    uint32_t k, x = *seed ? *seed : 0x2545F491u;
    for (k = 0; k < s->n; k++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s->p[k].lv = (int8_t)(lfo ? (int32_t)(x % 201u) - 100 : (int32_t)(x % 101u));
    }
    *seed = x;
}

int shape_smooth(shape_t *s)
{
    uint32_t n = s->n, k, m = 0, add = 0;
    spt_t q[SHP_PTS];
    for (k = 0; k + 1u < n; k++) add += s->p[k + 1u].t > s->p[k].t;
    if (n + add > SHP_PTS) return -1;
    for (k = 0; k < n; k++) {
        if (k && s->p[k].t > s->p[k - 1u].t) {   /* a swell to the middle, a snap into the point: an S */
            q[m].t = (uint16_t)(((uint32_t)s->p[k - 1u].t + s->p[k].t) / 2u);
            q[m].lv = (int8_t)(((int32_t)s->p[k - 1u].lv + s->p[k].lv) / 2);
            q[m].cv = -50;
            m++;
            q[m] = s->p[k];
            q[m].cv = 50;
        } else {
            q[m] = s->p[k];
        }
        m++;
    }
    for (k = 0; k < m; k++) s->p[k] = q[k];
    s->n = (uint8_t)m;
    return 0;
}
