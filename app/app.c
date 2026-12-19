/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW: a Reese bass for the FM-1, from the 1988 classic to neuro. One voice (dsp.c), pages that each draw what
 * they control, patches and a session saved in the store, a bassline to audition with, MIDI in.
 *
 * The panel: SELECT picks the page, ALGORITHM picks the kind, K1-K4 set how much, PRESETS picks the patch. HOME,
 * EDIT, ENV and GLO open their groups of pages, pressed again they step through them. SAVE stores the patch and the
 * settings (lit while there are changes; held, the factory's version comes back, unsaved). PLAY plays the bassline.
 *
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in
 * scope. The voice is dsp.c, compiled apart at -O2; its note functions are called from the render only, so the keys
 * reach it through a queue. */
#include <stddef.h>
#include "fastmath.h"
#include "dsp.h"

_Static_assert(offsetof(patch_t, shape) == PATCH_V2, "0.2's patch is this one's start (dsp.h)");
_Static_assert(offsetof(patch_t, dirt) == PATCH_V3, "0.2.7's patch is this one's start (dsp.h)");

/* ---------------------------------------------------------------------------------------------- colours --- */
#define UC_BG RGB(7, 9, 12)
#define UC_HEAD RGB(14, 20, 27)
#define UC_FOOT RGB(11, 16, 21)
#define UC_RULE RGB(30, 40, 51)
#define UC_GRID RGB(21, 28, 36)
#define UC_GRID2 RGB(34, 48, 64)
#define UC_TXT RGB(243, 245, 247)
#define UC_LBL RGB(141, 152, 168)
#define UC_SEC RGB(167, 176, 189)
#define UC_DEAD RGB(58, 68, 82)
#define UC_LIT RGB(20, 29, 39)
#define UC_TEAL RGB(99, 240, 218)        /* oscillator A, and the pages' accent */
#define UC_LAV RGB(183, 166, 255)        /* oscillator B */
/* one colour per source, everywhere: the SHAPE pages, MOD's bars, the footer (ENV 1, ENV 2, LFO 1, LFO 2, VEL, PRESS,
 * WHEEL, KEY) */
static const uint16_t SRC_COL[SRC_N] = {RGB(255, 138, 61), RGB(126, 224, 91), RGB(54, 215, 247), RGB(240, 98, 214),
                                        RGB(243, 245, 247), RGB(255, 211, 77), RGB(99, 240, 218), RGB(183, 166, 255)};

static uint16_t blend(uint16_t fg, uint16_t bg, uint32_t a)   /* fg over bg, a of 256 */
{
    uint32_t r = ((uint32_t)(fg >> 11) * a + (uint32_t)(bg >> 11) * (256u - a)) >> 8;
    uint32_t g = ((uint32_t)((fg >> 5) & 63u) * a + (uint32_t)((bg >> 5) & 63u) * (256u - a)) >> 8;
    uint32_t b = ((uint32_t)(fg & 31u) * a + (uint32_t)(bg & 31u) * (256u - a)) >> 8;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static int32_t iround(float x) { return (int32_t)(x + (x >= 0.0f ? 0.5f : -0.5f)); }

/* ---------------------------------------------------------------------------------------------- patches --- */
/* A patch keeps its number (and its store object) from one release to the next: a new one takes the next number,
 * and its place in PRESETS' order */
enum { PT_ORIGIN, PT_WAREHOUSE, PT_JUNGLE, PT_SUB_PRESSURE, PT_TECHSTEP, PT_SWARM, PT_808_REESE, PT_WOBBLE, NPATCH };
#define NPATCH1 6u                       /* 0.1's */
static const char *const PATCH_NAME[NPATCH] = {"ORIGIN", "WAREHOUSE", "JUNGLE", "SUB PRESSURE", "TECHSTEP", "SWARM",
                                               "808 REESE", "WOBBLE"};
static const uint8_t ORDER[NPATCH] = {    /* PRESETS, clean to filthy: the patch at each place */
    PT_ORIGIN, PT_WAREHOUSE, PT_JUNGLE, PT_SUB_PRESSURE, PT_808_REESE, PT_TECHSTEP, PT_WOBBLE, PT_SWARM};
static uint32_t place_of(uint32_t id)    /* its place in ORDER */
{
    uint32_t k;
    for (k = 0; k < NPATCH; k++)
        if (ORDER[k] == id) return k;
    return 0;
}
_Static_assert(OBJ_PATCH0 + NPATCH == OBJ_NOBJ, "a store object for each patch (app.h)");
static const patch_t FACTORY[NPATCH] = {
    {   /* ORIGIN: two saws 7 cents apart into a low, round LP24: the 1988 Reese */
        .wave = {W_SAW, W_SAW}, .voices = {1, 1}, .detune = {0, 0}, .bpitch = 0, .beat = 40, .beat_mode = BM_KEY,
        .width = 0, .blend = 100, .mix = 50, .sub = 0, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 0, .ftype = F_LP24, .cutoff = 44, .res = 18, .key = 0,
        .a = 5, .d = 50, .s = 100, .r = 25, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_RESET, .velo = 30, .level = 74},
    {   /* WAREHOUSE: a wider beat, a little unison, wider */
        .wave = {W_SAW, W_SAW}, .voices = {2, 2}, .detune = {18, 18}, .bpitch = 0, .beat = 56, .beat_mode = BM_KEY,
        .width = 55, .blend = 80, .mix = 50, .sub = 0, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 14, .ftype = F_LP24, .cutoff = 50, .res = 24, .key = 30,
        .a = 4, .d = 60, .s = 85, .r = 32, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_FREE, .velo = 30, .level = 62},
    {   /* JUNGLE: a FIXED beat, a short glide between overlapping notes, a touch of drive; ENV 1 opens the filter
         * on each note (factory_move) */
        .wave = {W_SAW, W_SAW}, .voices = {1, 1}, .detune = {0, 0}, .bpitch = 0, .beat = 45, .beat_mode = BM_FIXED,
        .width = 0, .blend = 100, .mix = 50, .sub = 0, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 28, .ftype = F_LP24, .cutoff = 42, .res = 32, .key = 50,
        .a = 0, .d = 45, .s = 70, .r = 20, .curve = EC_EXP,
        .mode = VM_LEGATO, .glide = 14, .bend = 2, .phase = PH_RESET, .velo = 40, .level = 72},
    {   /* SUB PRESSURE: a clean sine sub under a thin Reese, made for sampling into the MPC; leaning on the key
         * opens the filter */
        .wave = {W_SAW, W_SAW}, .voices = {2, 2}, .detune = {22, 22}, .bpitch = 0, .beat = 48, .beat_mode = BM_KEY,
        .width = 30, .blend = 75, .mix = 50, .sub = 100, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 10, .ftype = F_BP, .cutoff = 50, .res = 30, .key = 50,
        .a = 0, .d = 50, .s = 100, .r = 15, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_RESET, .velo = 25, .level = 50},
    {   /* TECHSTEP: the SOFT shaper into a darker LP24, resonance up, a sub through it all; ENV 1 swells the
         * filter open over a held note */
        .wave = {W_SAW, W_SAW}, .voices = {2, 2}, .detune = {26, 26}, .bpitch = 0, .beat = 50, .beat_mode = BM_KEY,
        .width = 40, .blend = 70, .mix = 50, .sub = 30, .sub_wave = SUB_SINE1, .sub_clean = 0, .noise = 0,
        .shaper = SH_SOFT, .drive = 55, .ftype = F_LP24, .cutoff = 34, .res = 40, .key = 40,
        .a = 2, .d = 60, .s = 90, .r = 25, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_FREE, .velo = 30, .level = 63},
    {   /* SWARM: eight unison voices on each oscillator, wide open */
        .wave = {W_SAW, W_SAW}, .voices = {8, 8}, .detune = {46, 46}, .bpitch = 0, .beat = 30, .beat_mode = BM_KEY,
        .width = 100, .blend = 85, .mix = 50, .sub = 40, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 4,
        .shaper = SH_SOFT, .drive = 12, .ftype = F_LP12, .cutoff = 62, .res = 14, .key = 60,
        .a = 10, .d = 70, .s = 90, .r = 40, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_RANDOM, .velo = 30, .level = 52},
    {   /* 808 REESE: a clean sine sub that drops in pitch on ENV 2 at each new note (a slide keeps it), a thin
         * Reese on top */
        .wave = {W_SAW, W_SAW}, .voices = {1, 1}, .detune = {0, 0}, .bpitch = 0, .beat = 44, .beat_mode = BM_KEY,
        .width = 20, .blend = 70, .mix = 50, .sub = 100, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 20, .ftype = F_LP24, .cutoff = 40, .res = 16, .key = 40,
        .a = 0, .d = 78, .s = 40, .r = 40, .curve = EC_EXP,
        .mode = VM_LEGATO, .glide = 30, .bend = 2, .phase = PH_RESET, .velo = 30, .level = 55},
    {   /* WOBBLE: LFO 1 at 1/8 of the tempo on CUTOFF and DRIVE, from the bottom at each note; WHEEL doubles it */
        .wave = {W_SAW, W_SAW}, .voices = {3, 3}, .detune = {24, 24}, .bpitch = 0, .beat = 50, .beat_mode = BM_KEY,
        .width = 50, .blend = 75, .mix = 50, .sub = 50, .sub_wave = SUB_SINE1, .sub_clean = 1, .noise = 0,
        .shaper = SH_SOFT, .drive = 30, .ftype = F_LP24, .cutoff = 40, .res = 38, .key = 30,
        .a = 0, .d = 50, .s = 100, .r = 20, .curve = EC_EXP,
        .mode = VM_MONO, .glide = 0, .bend = 2, .phase = PH_RESET, .velo = 20, .level = 55},
};

/* shape g of a factory patch: stock shape k (YOURS starts as it too), with its timing */
static shape_t *fac_shape(patch_t *p, uint32_t g, uint32_t k, uint32_t mode, uint32_t trig, uint32_t rate,
                          uint32_t hold)
{
    shape_t *s = &p->g[g];
    stock_get(k, G_IS_LFO(g), s);
    s->stock = (uint8_t)k;
    s->mode = (uint8_t)mode;
    s->trig = (uint8_t)trig;
    s->rate = (uint8_t)rate;
    s->hold = (uint8_t)hold;
    return s;
}

/* each factory patch's movement, over the shapes as new and an empty matrix */
static void factory_move(uint32_t i, patch_t *p)
{
    shape_t *s;
    switch (i) {
    case PT_JUNGLE:                      /* ENV 1 opens the filter at each note and lets it close in a tenth of
                                          * a second; a harder note is brighter */
        fac_shape(p, G_ENV1, STK_PLUCK, TM_MS, TR_NOTE, 45, 0);
        p->mod[D_CUTOFF][SRC_ENV1] = 50;
        p->mod[D_CUTOFF][SRC_VEL] = 30;
        break;
    case PT_SUB_PRESSURE:                /* leaning on the key opens the band, up to 3 octaves */
        p->mod[D_CUTOFF][SRC_PRESS] = 55;
        break;
    case PT_TECHSTEP:                    /* ENV 1 swells the filter open over two thirds of a second, and holds
                                          * it while the note does */
        fac_shape(p, G_ENV1, STK_SWELL, TM_MS, TR_NOTE, 55, 2);
        p->mod[D_CUTOFF][SRC_ENV1] = 55;
        break;
    case PT_808_REESE:                   /* ENV 2 drops the pitch 7 semitones, most of it in the first 50 ms, at
                                          * each note played apart (LEGATO: a slide keeps it) */
        fac_shape(p, G_ENV2, STK_CFALL, TM_MS, TR_LEGATO, 36, 0);
        p->mod[D_PITCH][SRC_ENV2] = 55;
        break;
    case PT_WOBBLE:                      /* LFO 1, a sine at 1/8, from its bottom at each note */
        s = fac_shape(p, G_LFO1, STK_SINE, TM_SYNC, TR_LNOTE, 50, 0);
        s->div = 5u;                     /* 1/8 */
        s->amt = 75u;                    /* PHASE: the sine's bottom */
        p->mod[D_CUTOFF][SRC_LFO1] = 60;
        p->mod[D_DRIVE][SRC_LFO1] = 45;
        p->mod[D_LFO1_RATE][SRC_WHEEL] = 50;   /* the WHEEL up: 1/16 */
        break;
    default:
        break;
    }
}

/* a factory patch whole: 0.1's settings above, the shapes as new, then its movement */
static void factory(uint32_t i, patch_t *p)
{
    uint32_t g;
    *p = FACTORY[i < NPATCH ? i : 0u];
    for (g = 0; g < G_N; g++) shape_defaults(&p->g[g], g);
    factory_move(i < NPATCH ? i : 0u, p);
}

static int patch_valid(const patch_t *p)
{
    uint32_t o;
    for (o = 0; o < 2u; o++)
        if (p->wave[o] >= W_N || p->voices[o] < 1u || p->voices[o] > DSP_NUNI || p->detune[o] > 100u) return 0;
    for (o = 0; o < G_N; o++)
        if (!shape_valid(&p->g[o], G_IS_LFO(o))) return 0;
    for (o = 0; o < D_N * SRC_N; o++)
        if (p->mod[o / SRC_N][o % SRC_N] < -100 || p->mod[o / SRC_N][o % SRC_N] > 100) return 0;
    for (o = 0; o < 2u; o++)
        if (p->warp[o] >= WP_N || p->wamt[o] > 100u) return 0;
    if (p->shape > 100u || p->shdry > 100u || p->place >= PL_N) return 0;
    if (p->dirt > 100u || p->dtype >= DT_N || p->phaser > 100u || p->phrate > 100u || p->tone < -100 ||
        p->tone > 100 || p->chorus > 100u || p->cmode >= CM_N || p->crate > 100u || p->reverb > 100u ||
        p->size > 100u || p->sqdepth > 100u || p->sqtime > 100u || p->squp > 100u || p->sqdown > 100u ||
        p->lowcut > 100u || p->submono > 100u || p->tilt < -100 || p->tilt > 100)
        return 0;
    return p->bpitch >= -24 && p->bpitch <= 24 && p->beat <= 100u && p->beat_mode < BM_N && p->width <= 100u &&
           p->blend <= 100u && p->mix <= 100u && p->sub <= 100u && p->sub_wave < SUB_N && p->sub_clean <= 1u &&
           p->noise <= 100u && p->shaper < SH_N && p->drive <= 100u && p->ftype < F_N && p->cutoff <= 100u &&
           p->res <= 100u && p->morph <= 100u && p->key <= 100u && p->a <= 100u && p->d <= 100u && p->s <= 100u &&
           p->r <= 100u && p->curve < EC_N && p->mode < VM_N && p->glide <= 100u && p->bend <= 24u &&
           p->phase < PH_N && p->velo <= 100u && p->level <= 100u;
}

/* ---------------------------------------------------------------------------------------------- session --- */
/* The settings (OBJ_SESSION, "UT02") and each patch slot (OBJ_PATCH0 + i: a slot without one plays the factory's).
 * 0.1 kept every patch in the settings ("UT01"): its saved patches move to their slots at the first start */
#define SES_MAGIC 0x32305455u            /* "UT02" */
#define SES1_MAGIC 0x31305455u           /* "UT01": 0.1's */
#define OCT_LO (-3)
#define OCT_HI 1
typedef struct {
    uint32_t magic;
    uint8_t slot;                        /* the patch in use */
    int8_t oct;                          /* the keys' octave: -2 puts F1 on the bottom key */
    uint8_t chan;                        /* MIDI in: 0 any channel, else 1..16 */
    uint8_t bpm;                         /* the bassline's tempo, 60..200 */
    int8_t tune;                         /* cents, -50..50 */
    int8_t press;                        /* PRESSURE: the keys' pressure, -5 .. 5 (0 as measured) */
    uint8_t cores;                       /* CORES: 2, or 1 (the second core off); 0 in 0.2's sessions: 2 */
    uint8_t rsv[1];
} session_t;
typedef struct {                         /* 0.1's settings, with its patches in them */
    uint32_t magic;
    uint8_t slot;
    int8_t oct;
    uint8_t chan, bpm;
    int8_t tune;
    uint8_t saved[NPATCH1], rsv[1];
    uint8_t user[NPATCH1][PATCH_V1];
} session1_t;
static session_t ses, disk;              /* as now, and as in the store */
static patch_t bank[NPATCH];             /* each slot as stored: as saved, or the factory's */
static uint8_t saved[NPATCH];            /* 1: the slot has a saved patch */

static const patch_t *stored(uint32_t i) { return &bank[i < NPATCH ? i : 0u]; }

static int same(const void *a, const void *b, uint32_t n)
{
    const uint8_t *x = a, *y = b;
    while (n--)
        if (*x++ != *y++) return 0;
    return 1;
}

static int patch_dirty(void) { return !same(&P, stored(ses.slot), sizeof P); }   /* edited since it was saved */

static int dirty(void)                   /* the SAVE light: the patch or a setting differs from the store (the patch
                                          * picked is kept by SAVE too, but picking one does not light it) */
{
    return patch_dirty() || ses.oct != disk.oct || ses.chan != disk.chan || ses.bpm != disk.bpm ||
           ses.tune != disk.tune || ses.press != disk.press || ses.cores != disk.cores;
}

static void session_defaults(void)
{
    ses.magic = SES_MAGIC;
    ses.slot = 0;
    ses.oct = -2;
    ses.chan = 0;
    ses.bpm = 172;
    ses.tune = 0;
    ses.press = 0;
    ses.cores = 2;
    ses.rsv[0] = 0;
}

static int session_ok(void)
{
    return ses.slot < NPATCH && ses.oct >= OCT_LO && ses.oct <= OCT_HI && ses.chan <= 16u && ses.bpm >= 60u &&
           ses.bpm <= 200u && ses.tune >= -50 && ses.tune <= 50 && ses.press >= -5 && ses.press <= 5 &&
           ses.cores <= 2u;
}

/* 0.1's settings: each saved patch into its slot (its sound as it was: no movement), then the settings as 0.2's.
 * The patches first, so a power cut part way leaves "UT01" to move again */
static int session_migrate(void)
{
    static session1_t old;               /* (244 bytes: not on the stack) */
    uint32_t i;
    if (plat_store_load(OBJ_SESSION, &old, sizeof old) != (int)sizeof old || old.magic != SES1_MAGIC) return 0;
    for (i = 0; i < NPATCH1; i++) {     /* (0.1's six keep their numbers) */
        patch_t p;
        uint32_t k;
        if (old.saved[i] != 1u) continue;
        factory(i, &p);                  /* the movement as new, then 0.1's bytes over the start */
        for (k = 0; k < G_N; k++) shape_defaults(&p.g[k], k);
        for (k = 0; k < D_N * SRC_N; k++) p.mod[k / SRC_N][k % SRC_N] = 0;
        for (k = 0; k < PATCH_V1; k++) ((uint8_t *)&p)[k] = old.user[i][k];
        if (patch_valid(&p)) plat_store_save(OBJ_PATCH0 + i, &p, sizeof p);
    }
    session_defaults();
    ses.slot = old.slot < NPATCH1 ? old.slot : 0u;
    ses.oct = old.oct;
    ses.chan = old.chan;
    ses.bpm = old.bpm;
    ses.tune = old.tune;
    if (!session_ok()) session_defaults();
    plat_store_save(OBJ_SESSION, &ses, sizeof ses);
    return 1;
}

static void session_load(void)
{
    uint32_t i;
    int ok = plat_store_load(OBJ_SESSION, &ses, sizeof ses) == (int)sizeof ses && ses.magic == SES_MAGIC &&
             session_ok();
    if (!ok && session_migrate()) ok = 1;
    if (!ok) session_defaults();
    if (ses.cores != 1u) ses.cores = 2u;   /* (0.2's: two) */
    disk = ses;
    for (i = 0; i < NPATCH; i++) {     /* (0.2's and 0.2.7's are shorter: the rest 0, as they sounded) */
        uint32_t k;
        int n;
        for (k = 0; k < sizeof bank[i]; k++) ((uint8_t *)&bank[i])[k] = 0;
        n = plat_store_load(OBJ_PATCH0 + i, &bank[i], sizeof bank[i]);
        saved[i] = (n == (int)sizeof bank[i] || n == (int)PATCH_V2 || n == (int)PATCH_V3) && patch_valid(&bank[i]);
        if (!saved[i]) factory(i, &bank[i]);
    }
}

/* -------------------------------------------------------------------------------- the keys to the render --- */
#define EVQ 64u
enum { QE_ON = 1u, QE_OFF, QE_ALL_OFF };
static volatile uint32_t evq[EVQ];
static volatile uint32_t ev_w, ev_r;

static void ev_push(uint32_t type, uint32_t note, uint32_t vel)   /* main loop only */
{
    uint32_t w = ev_w;
    if (w - ev_r >= EVQ) return;         /* (full: a key lost, never a note stuck: the next all-off clears it) */
    evq[w % EVQ] = type << 16 | (note & 127u) << 8 | (vel & 127u);
    ev_w = w + 1u;
}

static void ev_drain(void)               /* render */
{
    while (ev_r != ev_w) {
        uint32_t e = evq[ev_r % EVQ], n = (e >> 8) & 127u;
        ev_r = ev_r + 1u;
        if ((e >> 16) == QE_ON) dsp_note_on((int32_t)n, (int32_t)(e & 127u));
        else if ((e >> 16) == QE_OFF) dsp_note_off((int32_t)n);
        else dsp_all_off();
    }
}

/* ------------------------------------------------------------------------------------------ the bassline --- */
/* two bars of sixteenths in F minor, around F2; a note that starts before the last ends slides into it */
typedef struct { uint8_t at, len, note; } riff_ev_t;
static const riff_ev_t RIFF[] = {{0, 6, 41}, {6, 2, 41}, {8, 3, 44}, {10, 6, 43}, {16, 6, 41},
                              {22, 2, 39}, {24, 4, 48}, {27, 5, 46}};
#define NRIFF (sizeof RIFF / sizeof RIFF[0])
#define RIFF_STEPS 32u
static volatile uint8_t riff_want;       /* the UI: play */
static volatile uint32_t riff_step = 0xFFFFFFFFu;   /* the step playing (the screen) */
static uint8_t riff_on, riff_held[NRIFF];
static uint32_t riff_pos;                /* samples into the loop */

static void riff_block(uint32_t n)       /* render */
{
    uint32_t step = (uint32_t)(44100.0f * 15.0f / (float)(ses.bpm ? ses.bpm : 120u)), loop = step * RIFF_STEPS, i;
    if (!riff_want) {
        if (riff_on) {
            for (i = 0; i < NRIFF; i++)
                if (riff_held[i]) { dsp_note_off(RIFF[i].note); riff_held[i] = 0; }
            riff_on = 0;
            riff_step = 0xFFFFFFFFu;
        }
        return;
    }
    if (!riff_on) { riff_on = 1; riff_pos = 0; }
    riff_pos %= loop;
    for (i = 0; i < NRIFF; i++) {        /* the notes that end in this block, then the ones that start */
        uint32_t off = (RIFF[i].at + RIFF[i].len) * step % loop;
        if (riff_held[i] && (off + loop - riff_pos) % loop < n) { dsp_note_off(RIFF[i].note); riff_held[i] = 0; }
    }
    for (i = 0; i < NRIFF; i++) {
        uint32_t on = RIFF[i].at * step;
        if ((on + loop - riff_pos) % loop < n) { dsp_note_on(RIFF[i].note, 100); riff_held[i] = 1; }
    }
    riff_step = riff_pos / step;
    riff_pos += n;
}

/* --------------------------------------------------------------------------------------------- MIDI in --- */
static volatile uint32_t midi_seen;      /* messages in on our channel (the SETUP page) */
static int two_cores;                     /* the second core started (app_init); plat_cpu2_on says it still runs */
static volatile uint8_t midi_wheel;      /* CC1: WHEEL, the matrix's */
static volatile uint8_t midi_press;      /* aftertouch (channel, or the sounding note's): PRESS with the keys' */
static volatile uint8_t key_press;       /* the sounding key's pressure (the main loop's, touch_pressure) */

static void midi_block(void)             /* render */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu, ty = st & 0xF0u;
        if (st < 0x80u || st >= 0xF0u) continue;
        if (ses.chan && (st & 15u) + 1u != ses.chan) continue;
        midi_seen = midi_seen + 1u;
        if (ty == 0x90u && d2) dsp_note_on((int32_t)d1, (int32_t)d2);
        else if (ty == 0x80u || ty == 0x90u) dsp_note_off((int32_t)d1);
        else if (ty == 0xB0u) {
            if (d1 == 64u) dsp_sustain(d2 >= 64u);
            else if (d1 == 120u || d1 == 123u) dsp_all_off();
            else if (d1 == 1u) midi_wheel = (uint8_t)d2;
        } else if (ty == 0xE0u) dsp_bend(((float)(d2 << 7 | d1) - 8192.0f) / 8192.0f);
        else if (ty == 0xD0u) midi_press = (uint8_t)d1;   /* channel pressure */
        else if (ty == 0xA0u && (int32_t)d1 == dv.held) midi_press = (uint8_t)d2;   /* the sounding note's */
    }
}

/* ---------------------------------------------------------------------------------------------- render --- */
/* the output's limit: straight up to 0.7 of full scale, then a soft shoulder to 1 (from FM-1 KEYS). Inline: called
 * twice a frame (a call each was most of its time); |x| against 0.7 as bits, which order as the numbers do */
static inline __attribute__((always_inline)) float soft_limit(float x)
{
    fm_bits_t b;
    float a;
    b.f = x;
    if ((b.u & 0x7FFFFFFFu) <= 0x3F333333u) return x;   /* (0.7f) */
    a = 0.7f + 0.3f * fm_tanhf((fm_fabsf(x) - 0.7f) / 0.3f);
    return x < 0.0f ? -a : a;
}

static float bl[APP_BLOCK], br[APP_BLOCK], gain_now;
static volatile uint32_t load_avg_q8, load_peak_q8;   /* the voice's share of a block's time, % x 256 */
static float prof_ev, prof_lim;          /* the CPU page: before the voice (events, MIDI, the bassline) and after it
                                          * (the limiter), % of a block's time, averaged */
static void guard_block(void);

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, t0 = plat_ticks24(), t1, t2, t3, us, q;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    if (n > APP_BLOCK) n = APP_BLOCK;
    ev_drain();
    midi_block();
    riff_block(n);
    dsp_tune((float)ses.tune);
    dsp_bpm((float)ses.bpm);
    dsp_wheel((float)midi_wheel / 127.0f);
    dsp_press((float)(key_press > midi_press ? key_press : midi_press) / 127.0f);
    t1 = plat_ticks24();
    dsp_render(bl, br, n & ~7u);
    t2 = plat_ticks24();
    for (i = n & ~7u; i < n; i++) bl[i] = br[i] = 0.0f;
    {
        float g = gain_now;
        int still = 0;
        for (i = 0; i < n; i++) {
            if (!still) {                /* (~5 ms: MASTER turned, no step; settled, it stays) */
                float ng = g + (gain - g) * 0.004f;
                still = ng == g;
                g = ng;
            }
            lr[2u * i] = (int32_t)(soft_limit(bl[i] * 1.2f) * g);
            lr[2u * i + 1u] = (int32_t)(soft_limit(br[i] * 1.2f) * g);
        }
        gain_now = g;
    }
    t3 = plat_ticks24();
    {
        float k = 100.0f * 44100.0f / ((float)PLAT_TICKS_PER_US * 1e6f) / (float)(n ? n : 1u);
        prof_ev += ((float)(t1 - t0) * k - prof_ev) * 0.015f;
        prof_lim += ((float)(t3 - t2) * k - prof_lim) * 0.015f;
    }
    us = (t3 - t0) / PLAT_TICKS_PER_US;
    q = us * 25600u / (n * 1000000u / 44100u);   /* % x 256 of the block's time */
    load_avg_q8 = (load_avg_q8 * 15u + q) / 16u;
    load_peak_q8 = q > load_peak_q8 ? q : load_peak_q8 - (load_peak_q8 >> 9);
    guard_block();
}

void app_panic(void)
{
    riff_want = 0;
    dsp_panic();
}

/* The CPU guard. A block that took over 90 % of its time (app_overload, from the base) costs a unison voice per
 * oscillator at once. One comes back after a quiet spell: GUARD_CALM blocks (2 s) with no overload while the voice
 * takes under 55 % of the time. An overload soon after a voice came back doubles the next wait (up to a minute), so a
 * one-off spike (a flash write, say) costs a voice only for a moment, and a patch that really is too heavy cannot
 * swap voices in and out often. A patch change gives every voice back (load_patch) */
#define GUARD_CALM 689u                  /* 2 s of 128-sample blocks */
static volatile uint32_t sheds;
static uint32_t calm_blocks, since_back = 0xFFFFFFFFu, calm_need = GUARD_CALM;

static void guard_block(void)            /* each block, after it is measured */
{
    if (calm_blocks < 0xFFFFFFFFu) calm_blocks++;
    if (since_back < 0xFFFFFFFFu) since_back++;
    if (dv.uni_cap < DSP_NUNI && calm_blocks >= calm_need && load_avg_q8 < 55u * 256u) {
        dsp_unshed_one();
        calm_blocks = 0u;
        since_back = 0u;
    }
}

void app_overload(void)                  /* a block took over 90 % of its time: one unison voice fewer */
{
    dsp_shed();
    sheds = sheds + 1u;
    if (since_back < calm_need && calm_need < GUARD_CALM * 32u) calm_need *= 2u;   /* (soon after one came back) */
    calm_blocks = 0u;
}

static void guard_reset(void)            /* a patch change: every voice back, the wait as at first */
{
    dsp_unshed();
    calm_blocks = 0u;
    since_back = 0xFFFFFFFFu;
    calm_need = GUARD_CALM;
}

/* ---------------------------------------------------------------------------------------------- the UI --- */
enum { PG_PERFORM, PG_FILTER, PG_OSCA, PG_OSCB, PG_TUNE, PG_MIX, PG_SHAPER, PG_AMP, PG_ENV1S, PG_ENV1T, PG_ENV2S,
       PG_ENV2T, PG_LFO1S, PG_LFO1T, PG_LFO2S, PG_LFO2T, PG_MOD, PG_MOD2, PG_COLOUR, PG_SPACE, PG_SQUASH, PG_OUT,
       PG_VOICE, PG_SETUP, PG_CPU, NPAGE };
static const char *const PAGE_NAME[NPAGE] = {"PERFORM", "FILTER", "OSC A", "OSC B", "TUNE", "MIX", "SHAPER", "AMP",
                                             "ENV 1 SHAPE", "ENV 1 TIMING", "ENV 2 SHAPE", "ENV 2 TIMING",
                                             "LFO 1 SHAPE", "LFO 1 TIMING", "LFO 2 SHAPE", "LFO 2 TIMING",
                                             "MOD", "MOD 2", "COLOUR", "SPACE", "SQUASH", "OUT", "VOICE", "SETUP",
                                             "CPU"};
static const uint8_t PAGE_BTN[NPAGE] = {B_HOME, B_HOME, B_EDIT, B_EDIT, B_EDIT, B_EDIT, B_EDIT, B_ENV, B_ENV, B_ENV,
                                        B_ENV, B_ENV, B_LFO, B_LFO, B_LFO, B_LFO, B_SEL, B_SEL, B_FX, B_FX, B_FX,
                                        B_FX, B_GLO, B_GLO, B_GLO};

static struct {
    uint8_t page;
    uint32_t keys, btn;
    int32_t key_note[NKEYS];             /* the note each held key started (the octave may change meanwhile) */
    char msg[2][28];
    uint32_t msg_until;
    uint32_t turned_at[4], algo_at;      /* a footer cell, the ALGORITHM chip: lit for a moment after a turn */
    uint32_t enc_t[NE];
    int8_t enc_dir[NE];
    uint32_t save_t;                     /* SAVE went down (0: not held) */
    uint8_t save_acted;
    uint8_t r_head, r_main, r_foot;      /* to draw again */
    uint32_t main_at, foot_lit, head_sig;
    float scope_pk;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)     /* signed, no padding */
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}

static void fix_text(float v, int dec, char *b)   /* v with dec decimals (0..2) */
{
    int32_t s = 1, i, w;
    char t[12];
    if (dec < 0) dec = 0;
    for (i = 0; i < dec; i++) s *= 10;
    w = iround(v * (float)s);
    if (w < 0) { *b++ = '-'; w = -w; }
    int_text(w / s, b);
    if (dec) {
        text_cat(b, ".");
        int_text(w % s + s, t);              /* (the leading 1 keeps the zeros) */
        text_cat(b, t + 1);
    }
}

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    if (note < 0) { text_cat(b, "-"); return; }
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[64];
    for (i = 0; i < 27u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.r_head = 1;
    if (ann_on()) {                          /* and to a screen reader (announce.c, fm1-reader) */
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) { text_cat(t, " "); text_cat(t, ui.msg[1]); }
        ann_say(t, 0, ANN_NOW);
    }
}

static void patch_label(uint32_t i, char *b)  /* "01 ORIGIN": its place in PRESETS, and its name */
{
    uint32_t n = place_of(i) + 1u;
    b[0] = (char)('0' + n / 10u);
    b[1] = (char)('0' + n % 10u);
    b[2] = ' ';
    b[3] = 0;
    text_cat(b, PATCH_NAME[i]);
}

/* a screen reader that has just started listening (or asks) hears where it is */
static void speak(void)
{
    char t[64], p[24];
    if (ann_on() && ann_where()) {
        patch_label(ses.slot, p);
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, PAGE_NAME[ui.page]);
        text_cat(t, ". ");
        text_cat(t, p);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ----------------------------------------------------------------------------------------- the controls --- */
enum { FM_DEAD, FM_NUM, FM_PCT, FM_BEAT, FM_CUTOFF, FM_ATTACK, FM_TIME, FM_GLIDE, FM_SEMI, FM_DETUNE, FM_ENUM,
       FM_TUNE, FM_DRIVE, FM_SHAPE, FM_MORPH, FM_SIGNED, FM_PRATE, FM_CRATE, FM_SIZE, FM_SQTIME, FM_LOWCUT,
       FM_SUBMONO, FM_TILT,
       /* the movement's (move_ui.c): SHAPE's knobs, TIMING's values, a MOD depth */
       FM_SPOINT, FM_STIME, FM_SLEVEL, FM_SCURVE, FM_ELEN, FM_LRATE, FM_DIV, FM_RATIO, FM_SUS, FM_FADE, FM_PHASE,
       FM_MOD };
typedef struct {
    const char *label;
    uint8_t fmt, sgn, inv;               /* how it shows; sgn: the value is an int8_t; inv: stored as lo + hi - it */
    int16_t lo, hi;
    void *p;                             /* the value (0: not in this build) */
    const char *const *names;            /* FM_ENUM */
} ctl_t;

/* the movement's pages (move_ui.c, included with the drawing below) */
static int page_g(uint32_t page);
static int move_controls(uint32_t page, ctl_t c[4]);
static int32_t move_ctl_get(const ctl_t *c);
static int move_ctl_text(const ctl_t *c, char *v, const char **u);
static int move_algo_info(uint32_t page, const char **label, const char **val);
static int move_algo_turn(int32_t e);
static int move_turn(uint32_t k, int32_t e);
static int move_key(uint32_t key);
static void move_lights(uint32_t *bright, uint32_t *mid, uint32_t *dim);
static void move_patch_loaded(void);

static const char *const PATH_NAME[2] = {"THRU", "CLEAN"};
static const char *const SH_NAME[SH_N] = {"SOFT", "HARD", "FOLD", "TRIFOLD", "CHEBY", "RECT", "ASYM", "CRUSH"};
static const char *const PLACE_NAME[PL_N] = {"PRE", "POST"};
static const char *const WARP_NAME[WP_N] = {"SYNC", "BEND", "PWM", "MIRROR", "QUANT", "PD", "FM", "RM"};
static const char *const PHASE_NAME[PH_N] = {"FREE", "RESET", "RANDOM"};
static const char *const DT_NAME[DT_N] = {"SOFT", "HARD", "TUBE"};
static const char *const CM_NAME[CM_N] = {"CHORUS", "FLANGER"};

static void ctl_set(ctl_t *c, const char *label, uint8_t fmt, int16_t lo, int16_t hi, void *p)
{
    c->label = label;
    c->fmt = fmt;
    c->sgn = 0;
    c->inv = 0;
    c->lo = lo;
    c->hi = hi;
    c->p = p;
    c->names = 0;
}

static void controls(uint32_t page, ctl_t c[4])
{
    uint32_t o = page == PG_OSCB;
    switch (page) {
    case PG_PERFORM:
        ctl_set(&c[0], "BEAT", FM_BEAT, 0, 100, &P.beat);
        ctl_set(&c[1], "DRIVE", FM_DRIVE, 0, 100, &P.drive);
        ctl_set(&c[2], "CUTOFF", FM_CUTOFF, 0, 100, &P.cutoff);
        ctl_set(&c[3], "RES", FM_NUM, 0, 100, &P.res);
        break;
    case PG_SHAPER:
        ctl_set(&c[0], "DRIVE", FM_DRIVE, 0, 100, &P.drive);
        ctl_set(&c[1], "SHAPE", FM_SHAPE, 0, 100, &P.shape);
        ctl_set(&c[2], "MIX", FM_PCT, 0, 100, &P.shdry);   /* (kept as 100 - MIX: 0.2's patches read all of it) */
        c[2].inv = 1;
        ctl_set(&c[3], "PLACE", FM_ENUM, 0, PL_N - 1, &P.place);
        c[3].names = PLACE_NAME;
        break;
    case PG_FILTER:
        ctl_set(&c[0], "CUTOFF", FM_CUTOFF, 0, 100, &P.cutoff);
        ctl_set(&c[1], "RES", FM_NUM, 0, 100, &P.res);
        if (P.ftype == F_COMB || P.ftype == F_FORMANT) ctl_set(&c[2], "MORPH", FM_MORPH, 0, 100, &P.morph);
        else ctl_set(&c[2], "MORPH", FM_DEAD, 0, 100, 0);   /* (COMB's and FORMANT's alone) */
        ctl_set(&c[3], "KEY", FM_PCT, 0, 100, &P.key);
        break;
    case PG_OSCA:
    case PG_OSCB:
        ctl_set(&c[0], "WARP", FM_ENUM, 0, WP_N - 1, &P.warp[o]);
        c[0].names = WARP_NAME;
        ctl_set(&c[1], "AMOUNT", FM_PCT, 0, 100, &P.wamt[o]);
        ctl_set(&c[2], "VOICES", FM_NUM, 1, DSP_NUNI, &P.voices[o]);
        ctl_set(&c[3], "DETUNE", FM_DETUNE, 0, 100, &P.detune[o]);
        break;
    case PG_TUNE:
        ctl_set(&c[0], "B PITCH", FM_SEMI, -24, 24, &P.bpitch);
        c[0].sgn = 1;
        ctl_set(&c[1], "BEAT", FM_BEAT, 0, 100, &P.beat);
        ctl_set(&c[2], "WIDTH", FM_PCT, 0, 100, &P.width);
        ctl_set(&c[3], "BLEND", FM_PCT, 0, 100, &P.blend);
        break;
    case PG_MIX:
        ctl_set(&c[0], "A - B", FM_NUM, 0, 100, &P.mix);
        ctl_set(&c[1], "SUB", FM_PCT, 0, 100, &P.sub);
        ctl_set(&c[2], "NOISE", FM_PCT, 0, 100, &P.noise);
        ctl_set(&c[3], "SUB PATH", FM_ENUM, 0, 1, &P.sub_clean);
        c[3].names = PATH_NAME;
        break;
    case PG_AMP:
        ctl_set(&c[0], "ATTACK", FM_ATTACK, 0, 100, &P.a);
        ctl_set(&c[1], "DECAY", FM_TIME, 0, 100, &P.d);
        ctl_set(&c[2], "SUSTAIN", FM_PCT, 0, 100, &P.s);
        ctl_set(&c[3], "RELEASE", FM_TIME, 0, 100, &P.r);
        break;
    case PG_COLOUR:
        ctl_set(&c[0], "DIRT", FM_NUM, 0, 100, &P.dirt);
        ctl_set(&c[1], "TONE", FM_SIGNED, -100, 100, &P.tone);
        c[1].sgn = 1;
        ctl_set(&c[2], "PHASER", FM_NUM, 0, 100, &P.phaser);
        ctl_set(&c[3], "RATE", FM_PRATE, 0, 100, &P.phrate);
        break;
    case PG_SPACE:
        ctl_set(&c[0], P.cmode == CM_FLANGER ? "FLANGER" : "CHORUS", FM_NUM, 0, 100, &P.chorus);
        ctl_set(&c[1], "RATE", FM_CRATE, 0, 100, &P.crate);
        ctl_set(&c[2], "REVERB", FM_NUM, 0, 100, &P.reverb);
        ctl_set(&c[3], "SIZE", FM_SIZE, 0, 100, &P.size);
        break;
    case PG_SQUASH:
        ctl_set(&c[0], "DEPTH", FM_PCT, 0, 100, &P.sqdepth);
        ctl_set(&c[1], "TIME", FM_SQTIME, 0, 100, &P.sqtime);
        ctl_set(&c[2], "UP", FM_PCT, 0, 100, &P.squp);   /* (kept as 100 - UP: 0.2.7's patches read all of it) */
        c[2].inv = 1;
        ctl_set(&c[3], "DOWN", FM_PCT, 0, 100, &P.sqdown);
        c[3].inv = 1;
        break;
    case PG_OUT:
        ctl_set(&c[0], "LOW CUT", FM_LOWCUT, 0, 100, &P.lowcut);
        ctl_set(&c[1], "SUB MONO", FM_SUBMONO, 0, 100, &P.submono);
        ctl_set(&c[2], "TILT", FM_TILT, -100, 100, &P.tilt);
        c[2].sgn = 1;
        ctl_set(&c[3], "LEVEL", FM_NUM, 0, 100, &P.level);
        break;
    case PG_VOICE:
        ctl_set(&c[0], "GLIDE", FM_GLIDE, 0, 100, &P.glide);
        ctl_set(&c[1], "BEND", FM_SEMI, 0, 24, &P.bend);
        ctl_set(&c[2], "PHASE", FM_ENUM, 0, PH_N - 1, &P.phase);
        c[2].names = PHASE_NAME;
        ctl_set(&c[3], "VELOCITY", FM_PCT, 0, 100, &P.velo);
        break;
    case PG_CPU:                         /* (CORES here too: two against one, read on the spot) */
        ctl_set(&c[0], "CORES", FM_NUM, 1, 2, &ses.cores);
        ctl_set(&c[1], "", FM_DEAD, 0, 1, 0);
        ctl_set(&c[2], "", FM_DEAD, 0, 1, 0);
        ctl_set(&c[3], "", FM_DEAD, 0, 1, 0);
        break;
    case PG_SETUP:
        ctl_set(&c[0], "CORES", FM_NUM, 1, 2, &ses.cores);   /* (CLOCK, when it comes, wants a home) */
        ctl_set(&c[1], "BPM", FM_NUM, 60, 200, &ses.bpm);
        ctl_set(&c[2], "PRESSURE", FM_NUM, -5, 5, &ses.press);   /* the keys': + full pressure with less lean */
        c[2].sgn = 1;
        ctl_set(&c[3], "TUNE", FM_TUNE, -50, 50, &ses.tune);
        c[3].sgn = 1;
        break;
    default: move_controls(page, c); break;
    }
}

static int32_t ctl_get(const ctl_t *c)
{
    if (!c->p) return c->lo;
    if (c->fmt >= FM_SPOINT && c->fmt <= FM_SCURVE) return move_ctl_get(c);
    if (c->inv) return c->lo + c->hi - (int32_t)*(uint8_t *)c->p;
    return c->sgn ? (int32_t)*(int8_t *)c->p : (int32_t)*(uint8_t *)c->p;
}

static void ctl_put(const ctl_t *c, int32_t v)
{
    v = clamp(v, c->lo, c->hi);
    if (c->inv) v = c->lo + c->hi - v;
    if (c->sgn) *(int8_t *)c->p = (int8_t)v;
    else *(uint8_t *)c->p = (uint8_t)v;
}

static void time_text(float s, char *v, const char **u)   /* seconds: ms below one, else s */
{
    if (s < 0.0095f) { fix_text(s * 1000.0f, 1, v); *u = "MS"; }
    else if (s < 0.9995f) { int_text(iround(s * 1000.0f), v); *u = "MS"; }
    else if (s < 9.95f) { fix_text(s, 1, v); *u = "S"; }
    else { int_text(iround(s), v); *u = "S"; }
}

static void hz_text(float hz, char *v, const char **u)
{
    if (hz < 999.5f) { int_text(iround(hz), v); *u = "HZ"; }
    else if (hz < 9950.0f) { fix_text(hz / 1000.0f, 1, v); *u = "KHZ"; }
    else { int_text(iround(hz / 1000.0f), v); *u = "KHZ"; }
}

static void vowel_text(int32_t x, char *v)  /* FORMANT's MORPH: A, E, I, O, U at 0, 25 .. 100; A-E between */
{
    static const char VW[5] = {'A', 'E', 'I', 'O', 'U'};
    int32_t i = clamp(x, 0, 100) / 25, r = clamp(x, 0, 100) % 25;
    v[0] = VW[i];
    if (r && i < 4) {
        v[1] = '-';
        v[2] = VW[i + 1];
        v[3] = 0;
    } else v[1] = 0;
}

static void tenth_text(float x, char *v)    /* 12, 6.5: a whole number without its .0 */
{
    if (fm_fabsf(x - (float)iround(x)) < 0.05f) int_text(iround(x), v);
    else fix_text(x, 1, v);
}

static void small_text(float x, char *v)    /* 0.26, 1.5, 12: two figures that matter */
{
    if (x < 0.005f) int_text(0, v);
    else if (x < 0.995f) fix_text(x, 2, v);
    else if (x < 9.95f) fix_text(x, 1, v);
    else int_text(iround(x), v);
}

/* what a control shows: its value (v) and its unit (u) */
static void ctl_text(const ctl_t *c, char *v, const char **u)
{
    int32_t x = ctl_get(c);
    *u = "";
    v[0] = 0;
    if (c->p && move_ctl_text(c, v, u)) return;
    switch (c->fmt) {
    case FM_DEAD: text_cat(v, "-"); break;
    case FM_NUM: int_text(x, v); break;
    case FM_PCT: int_text(x, v); *u = "%"; break;
    case FM_BEAT:
        if (P.beat_mode == BM_FIXED) { small_text(dsp_beat_fixed_hz((uint32_t)x), v); *u = "HZ"; }
        else { small_text(dsp_beat_cents((uint32_t)x), v); *u = "CT"; }
        break;
    case FM_CUTOFF:                      /* COMB's and FORMANT's: a pitch, half a semitone a step from 50 */
        if (P.ftype == F_COMB || P.ftype == F_FORMANT) {
            if (x > 50) text_cat(v, "+");
            if (x & 1) fix_text((float)(x - 50) / 2.0f, 1, v + (x > 50));
            else int_text((x - 50) / 2, v + (x > 50));
            *u = "ST";
        } else hz_text(dsp_cutoff_law((uint32_t)x), v, u);
        break;
    case FM_ATTACK: time_text(dsp_time_law((uint32_t)x, 1), v, u); break;
    case FM_TIME: time_text(dsp_time_law((uint32_t)x, 0), v, u); break;
    case FM_GLIDE:
        if (!x) text_cat(v, "OFF");
        else time_text(dsp_glide_law((uint32_t)x), v, u);
        break;
    case FM_SEMI:
        if (c->sgn && x > 0) text_cat(v, "+");
        int_text(x, v + (c->sgn && x > 0));
        *u = "ST";
        break;
    case FM_DETUNE: small_text(dsp_detune_cents((uint32_t)x), v); *u = "CT"; break;
    case FM_ENUM: text_cat(v, c->names[clamp(x, c->lo, c->hi)]); break;
    case FM_TUNE:
        if (x > 0) text_cat(v, "+");
        int_text(x, v + (x > 0));
        *u = "CT";
        break;
    case FM_DRIVE:                       /* CRUSH's DRIVE takes the bits */
        if (P.shaper == SH_CRUSH && x) { tenth_text(dsp_crush_bits((float)x / 100.0f), v); *u = "BIT"; }
        else int_text(x, v);
        break;
    case FM_MORPH:                       /* FORMANT's vowel (between two: both); COMB's, as % */
        if (P.ftype == F_FORMANT) vowel_text(x, v);
        else {
            int_text(x, v);
            *u = "%";
        }
        break;
    case FM_SIGNED:
        if (x > 0) text_cat(v, "+");
        int_text(x, v + (x > 0));
        break;
    case FM_PRATE: small_text(dsp_rate_hz((uint32_t)x), v); *u = "HZ"; break;
    case FM_CRATE:                       /* (FLANGER's a third as fast) */
        small_text(dsp_rate_hz((uint32_t)x) * (P.cmode == CM_FLANGER ? (1.0f / 3.0f) : 1.0f), v);
        *u = "HZ";
        break;
    case FM_SIZE: time_text(dsp_size_s((uint32_t)x), v, u); break;   /* its decay */
    case FM_SQTIME: time_text(0.15f * dsp_sqtime_x((uint32_t)x), v, u); break;   /* the mid band's release */
    case FM_LOWCUT:
    case FM_SUBMONO:
        if (!x) text_cat(v, "OFF");
        else hz_text(c->fmt == FM_LOWCUT ? dsp_lowcut_hz((uint32_t)x) : dsp_submono_hz((uint32_t)x), v, u);
        break;
    case FM_TILT:
        if (!x) text_cat(v, "FLAT");
        else {
            if (x > 0) text_cat(v, "+");
            fix_text(dsp_tilt_db(x), 1, v + (x > 0));
            *u = "DB";
        }
        break;
    case FM_SHAPE:                       /* what SHAPE is for the ALGORITHM: CHEBY's harmonic, CRUSH's rate */
        if (P.shaper == SH_CHEBY) {
            text_cat(v, "H");
            tenth_text(2.0f + 5.0f * (float)x / 100.0f, v + 1);
        } else if (P.shaper == SH_CRUSH) {
            if (!x) text_cat(v, "OFF");
            else hz_text(dsp_crush_hz((float)x / 100.0f), v, u);
        } else {
            int_text(x, v);
            *u = "%";
        }
        break;
    default: break;
    }
}

/* ALGORITHM on each page: what it picks (the chip's label) and the choice now */
static const char *const WAVE_NAME[W_N] = {"SAW", "SQUARE", "TRIANGLE", "SINE", "PULSE"};
static const char *const FTYPE_NAME[F_N] = {"LP24", "LP12", "BP", "HP", "NOTCH", "COMB", "FORMANT"};
static const char *const SUB_NAME[SUB_N] = {"SINE -1 OCT", "SINE -2 OCT", "TRI -1 OCT", "TRI -2 OCT"};
static const char *const BMODE_NAME[BM_N] = {"KEY", "FIXED"};
static const char *const CURVE_NAME[EC_N] = {"EXP", "LINEAR"};
static const char *const MODE_NAME[VM_N] = {"MONO", "LEGATO"};
static const char *const CHAN_NAME[17] = {"ANY", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8",
                                          "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16"};

static void algo_info(uint32_t page, const char **label, const char **val)
{
    switch (page) {
    case PG_PERFORM:
    case PG_SHAPER: *label = "SHAPER"; *val = SH_NAME[P.shaper < SH_N ? P.shaper : 0]; break;
    case PG_FILTER: *label = "FILTER"; *val = FTYPE_NAME[P.ftype]; break;
    case PG_OSCA: *label = "WAVE A"; *val = WAVE_NAME[P.wave[0]]; break;
    case PG_OSCB: *label = "WAVE B"; *val = WAVE_NAME[P.wave[1]]; break;
    case PG_TUNE: *label = "BEAT FOLLOWS"; *val = P.beat_mode == BM_KEY ? "THE KEY" : "NOTHING: FIXED"; break;
    case PG_MIX: *label = "SUB"; *val = SUB_NAME[P.sub_wave]; break;
    case PG_AMP: *label = "CURVE"; *val = CURVE_NAME[P.curve]; break;
    case PG_VOICE: *label = "MODE"; *val = MODE_NAME[P.mode]; break;
    case PG_COLOUR: *label = "DIRT"; *val = DT_NAME[P.dtype < DT_N ? P.dtype : 0]; break;
    case PG_SPACE: *label = "MODE"; *val = CM_NAME[P.cmode < CM_N ? P.cmode : 0]; break;
    case PG_SETUP: *label = "MIDI IN"; *val = CHAN_NAME[ses.chan]; break;
    case PG_CPU: *label = "EACH PART OF A BLOCK"; *val = "2.9 MS"; break;
    default: if (!move_algo_info(page, label, val)) { *label = ""; *val = ""; } break;
    }
}

static void algo_turn(int32_t e)
{
    int32_t d = e > 0 ? 1 : -1;
    const char *label, *val;
    if (move_algo_turn(e)) return;
    switch (ui.page) {
    case PG_PERFORM:
    case PG_SHAPER: P.shaper = (uint8_t)clamp((int32_t)P.shaper + d, 0, SH_N - 1); break;
    case PG_FILTER: P.ftype = (uint8_t)clamp((int32_t)P.ftype + d, 0, F_N - 1); break;
    case PG_OSCA: P.wave[0] = (uint8_t)clamp((int32_t)P.wave[0] + d, 0, W_N - 1); break;
    case PG_OSCB: P.wave[1] = (uint8_t)clamp((int32_t)P.wave[1] + d, 0, W_N - 1); break;
    case PG_TUNE: P.beat_mode = (uint8_t)clamp((int32_t)P.beat_mode + d, 0, BM_N - 1); break;
    case PG_MIX: P.sub_wave = (uint8_t)clamp((int32_t)P.sub_wave + d, 0, SUB_N - 1); break;
    case PG_AMP: P.curve = (uint8_t)clamp((int32_t)P.curve + d, 0, EC_N - 1); break;
    case PG_VOICE: P.mode = (uint8_t)clamp((int32_t)P.mode + d, 0, VM_N - 1); break;
    case PG_COLOUR: P.dtype = (uint8_t)clamp((int32_t)P.dtype + d, 0, DT_N - 1); break;
    case PG_SPACE: P.cmode = (uint8_t)clamp((int32_t)P.cmode + d, 0, CM_N - 1); break;
    case PG_SETUP: ses.chan = (uint8_t)clamp((int32_t)ses.chan + d, 0, 16); break;
    default: break;
    }
    ui.algo_at = plat_ms();
    ui.r_main = ui.r_foot = ui.r_head = 1;
    algo_info(ui.page, &label, &val);
    app_say(label, val);
}

/* ------------------------------------------------------------------------------------------------ input --- */
static int32_t accel(uint32_t enc, int32_t e)   /* quick turns move further */
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[enc];
    int32_t m = 1;
    if (ui.enc_t[enc] && (e > 0) == (ui.enc_dir[enc] > 0)) m = dt < 40u ? 4 : dt < 80u ? 2 : 1;
    ui.enc_t[enc] = now;
    ui.enc_dir[enc] = (int8_t)(e > 0 ? 1 : -1);
    return e * m;
}

static void turn(uint32_t k, int32_t e)
{
    ctl_t c[4];
    if (move_turn(k, e)) return;
    controls(ui.page, c);
    if (!c[k].p) {
        app_say(c[k].label, "IN A LATER BUILD");
        return;
    }
    if (c[k].hi - c[k].lo >= 40) e = accel(EN_K1 + k, e);
    ctl_put(&c[k], ctl_get(&c[k]) + e);
    ui.turned_at[k] = plat_ms();
    ui.r_main = ui.r_foot = 1;
}

static void page_to(uint32_t p)
{
    if (p == ui.page) return;
    ui.page = (uint8_t)p;
    ui.r_head = ui.r_main = ui.r_foot = 1;
    app_say(PAGE_NAME[p], "");
}

static void page_button(uint32_t b)     /* a group's first page, or its next while one of its pages is up */
{
    uint32_t i, first = NPAGE;
    for (i = 0; i < NPAGE; i++)
        if (PAGE_BTN[i] == b && first == NPAGE) first = i;
    if (first == NPAGE) return;
    if (PAGE_BTN[ui.page] == b) {
        i = ui.page + 1u;
        page_to(i < NPAGE && PAGE_BTN[i] == b ? i : first);
    } else {
        page_to(first);
    }
}

static void load_patch(int32_t at)     /* the patch at place at in PRESETS (wrapping round) */
{
    char t[24];
    int32_t i;
    at = (at % (int32_t)NPATCH + (int32_t)NPATCH) % (int32_t)NPATCH;
    i = ORDER[at];
    ses.slot = (uint8_t)i;
    dsp_shape_busy = 1;                  /* (the render keeps its shapes until P is whole) */
    P = *stored((uint32_t)i);
    dsp_shape_busy = 0;
    move_patch_loaded();
    guard_reset();
    ui.r_head = ui.r_main = ui.r_foot = 1;
    patch_label((uint32_t)i, t);
    app_say(t, "");
}

/* SAVE: the patch into its slot's object if it changed, the settings into theirs if they did (one erase each) */
static void save(void)
{
    char t[24];
    int ok = 1;
    patch_label(ses.slot, t);
    if (patch_dirty()) {
        ok = plat_store_save(OBJ_PATCH0 + ses.slot, &P, sizeof P) == 0;
        if (ok) {
            bank[ses.slot] = P;
            saved[ses.slot] = 1;
        }
    }
    if (ok && !same(&ses, &disk, sizeof ses)) {
        ok = plat_store_save(OBJ_SESSION, &ses, sizeof ses) == 0;
        if (ok) disk = ses;
    }
    if (ok) app_say("SAVED", t);
    else app_say("SAVE", "FAILED");
}

static void keys_all_off(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++) ui.key_note[k] = -1;
    ev_push(QE_ALL_OFF, 0, 0);
}

static uint8_t midi_out_ch(void) { return (uint8_t)(ses.chan ? ses.chan - 1u : 0u); }

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53), moved by the octave */
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = clamp(53 + (int32_t)k + 12 * ses.oct, 0, 127);
            uint32_t v = touch_vel(k);
            if (move_key(k)) continue;   /* a tool or a destination: no note */
            ui.key_note[k] = note;
            ev_push(QE_ON, (uint32_t)note, v ? v : 100u);
            plat_midi_send(0x09u | (0x90u | midi_out_ch()) << 8 | (uint32_t)note << 16 | (v ? v : 100u) << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit) && ui.key_note[k] >= 0) {
            ev_push(QE_OFF, (uint32_t)ui.key_note[k], 0);
            plat_midi_send(0x08u | (0x80u | midi_out_ch()) << 8 | (uint32_t)ui.key_note[k] << 16, TO_USB);
            ui.key_note[k] = -1;
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (k == B_SAVE && !(btn & bit) && (ui.btn & bit)) {   /* SAVE let go: a press saves */
            if (!ui.save_acted) save();
            ui.save_t = 0;
        }
        if (!(btn & bit) || (ui.btn & bit)) continue;
        switch (k) {
        case B_HOME: case B_EDIT: case B_ENV: case B_LFO: case B_SEL: case B_GLO: case B_FX: page_button(k); break;
        case B_SAVE: ui.save_t = plat_ms() | 1u; ui.save_acted = 0; break;
        case B_PLAY:
            riff_want = (uint8_t)!riff_want;
            app_say(riff_want ? "PLAY" : "STOP", riff_want ? "BASSLINE" : "");
            break;
        case B_OCTDN: case B_OCTUP: {
            char t[4];
            int32_t o = clamp(ses.oct + (k == B_OCTUP ? 1 : -1), OCT_LO, OCT_HI);
            ses.oct = (int8_t)o;
            t[0] = o < 0 ? '-' : '+';
            t[1] = (char)('0' + (o < 0 ? -o : o));
            t[2] = 0;
            app_say("OCTAVE", t);
            ui.r_main = 1;
            break;
        }
        case B_REC: app_say("PRINT", "COMING LATER"); break;
        default: app_say(k == B_ARP ? "ARP" : "SEQ", "FREE FOR LATER"); break;
        }
    }
    if ((e = plat_enc(EN_SELECT)) != 0) page_to((uint32_t)((int32_t)ui.page + (e > 0 ? 1 : -1) + NPAGE) % NPAGE);
    if ((e = plat_enc(EN_ALGO)) != 0) algo_turn(e);
    if ((e = plat_enc(EN_PRESET)) != 0) load_patch((int32_t)place_of(ses.slot) + (e > 0 ? 1 : -1));
    for (k = 0; k < 4u; k++)
        if ((e = plat_enc((int)(EN_K1 + k))) != 0) turn(k, e);
    ui.keys = keys;
    ui.btn = btn;
}

void app_input_only(void) { input(); }

static void save_hold(uint32_t now)     /* SAVE held 1.2 s: the factory's version of the patch (not saved) */
{
    char t[24];
    if (!ui.save_t || ui.save_acted || now - ui.save_t < 1200u) return;
    ui.save_acted = 1;
    dsp_shape_busy = 1;
    factory(ses.slot, &P);
    dsp_shape_busy = 0;
    move_patch_loaded();
    patch_label(ses.slot, t);
    app_say("FACTORY", t);
    ui.r_main = ui.r_foot = 1;
}

static void lights(void)
{
    uint32_t b = 1u << PAGE_BTN[ui.page], k = 0, mid = 0, dimk = 0;
    uint32_t dim = 1u << B_HOME | 1u << B_EDIT | 1u << B_ENV | 1u << B_LFO | 1u << B_SEL | 1u << B_GLO | 1u << B_FX;
    int32_t held = dv.held, key = held - 53 - 12 * ses.oct;
    if (dirty()) b |= 1u << B_SAVE;
    if (riff_want) b |= LED_PLAY_GREEN;
    if (held >= 0 && key >= 0 && key < NKEYS) k |= 1u << key;   /* the note sounding */
    move_lights(&k, &mid, &dimk);        /* the black keys on the SHAPE and MOD pages */
    plat_lights(b | ui.btn, ui.keys | k, dim, dimk & ~k, 1);
    plat_lights_mid(0, mid & ~k);
}

/* ---------------------------------------------------------------------------------------------- drawing --- */
#define HEAD_H 24
#define MAIN_Y HEAD_H
#define MAIN_H 164
#define FOOT_Y (MAIN_Y + MAIN_H)
#define FOOT_H (240 - FOOT_Y)

static uint16_t accent(void)
{
    int g = page_g(ui.page);
    return g >= 0 ? SRC_COL[g] : ui.page == PG_OSCB ? UC_LAV : UC_TEAL;
}

static int32_t text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    return cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}

static int32_t text_r(int32_t rx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    return cv_text(rx - text_w(f, s), y, f, s, c);
}

static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y;
    for (y = -r; y <= r; y++) {
        int32_t w = (int32_t)fm_sqrtf((float)(r * r - y * y) + 0.3f);
        cv_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

static void arc(int32_t cx, int32_t cy, float r, float a0, float a1, uint16_t c)   /* turns, 0 at the top */
{
    int32_t i, n = 2 + (int32_t)(fm_fabsf(a1 - a0) * 64.0f), px = 0, py = 0;
    for (i = 0; i <= n; i++) {
        float a = (a0 + (a1 - a0) * (float)i / (float)n) * FM_TWO_PI;
        int32_t x = cx + iround(r * fm_sinf(a)), y = cy - iround(r * fm_cosf(a));
        if (i) cv_line(px, py, x, y, c);
        px = x;
        py = y;
    }
}

static void vdash(int32_t x, int32_t y0, int32_t y1, uint16_t c)
{
    int32_t y;
    for (y = y0; y < y1; y += 4) cv_rect(x, y, 1, y + 2 < y1 ? 2 : y1 - y, c);
}

static void hdash(int32_t x0, int32_t x1, int32_t y, uint16_t c)
{
    int32_t x;
    for (x = x0; x < x1; x += 4) cv_rect(x, y, x + 2 < x1 ? 2 : x1 - x, 1, c);
}

/* a trace: column c of w spans y0[c]..y1[c]; every column's glow first, then every core over them */
static void trace(int32_t x0, int32_t w, const int16_t *y0, const int16_t *y1, uint16_t core, uint16_t glow)
{
    int32_t c;
    for (c = 0; c < w; c++) {
        int32_t a = y0[c] < y1[c] ? y0[c] : y1[c], b = y0[c] < y1[c] ? y1[c] : y0[c];
        cv_rect(x0 + c - 1, a - 1, 3, b - a + 3, glow);
    }
    for (c = 0; c < w; c++) {
        int32_t a = y0[c] < y1[c] ? y0[c] : y1[c], b = y0[c] < y1[c] ? y1[c] : y0[c];
        cv_rect(x0 + c, a, 1, b - a + 1, core);
    }
}
static int16_t tr0[240], tr1[240];        /* a trace's spans */

/* the chip at the canvas's top left: what ALGORITHM picks, and the choice */
static void chip(uint16_t ac)
{
    const char *label, *val;
    int lit = ui.algo_at && plat_ms() - ui.algo_at < 700u;
    int32_t w;
    algo_info(ui.page, &label, &val);
    cv_text(10, 5, &FONT_T, label, UC_LBL);
    w = text_w(&FONT_B, val);
    if (lit) cv_rect(6, 17, w + 8, FONT_B.h + 2, blend(ac, UC_BG, 70));
    cv_text(10, 18, &FONT_B, val, lit ? UC_TXT : ac);
}

static void draw_header(void)
{
    char t[24];
    uint16_t ac = accent();
    cv_begin(240, HEAD_H, UC_HEAD);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 4, &FONT_B, ui.msg[0], UC_TXT);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], ac);
    } else {
        int32_t x;
        patch_label(ses.slot, t);
        x = cv_text(8, 4, &FONT_B, t, UC_TXT);
        if (patch_dirty()) disc(x + 7, 12, 2, ac);   /* edited since it was saved */
        text_r(232, 6, &FONT_XS, PAGE_NAME[ui.page], UC_LBL);
    }
    cv_rect(0, HEAD_H - 1, 240, 1, blend(ac, UC_HEAD, 150));
    cv_blit(0, 0);
}

static void draw_footer(void)
{
    ctl_t c[4];
    uint32_t i, now = plat_ms();
    uint16_t ac = accent();
    controls(ui.page, c);
    cv_begin(240, FOOT_H, UC_FOOT);
    cv_rect(0, 0, 240, 1, UC_RULE);
    for (i = 1; i < 4u; i++) cv_rect((int32_t)i * 60, 5, 1, FOOT_H - 10, UC_RULE);
    for (i = 0; i < 4u; i++) {
        int32_t x0 = (int32_t)i * 60, cx = x0 + 30, w, uw, x;
        int lit = c[i].p && ui.turned_at[i] && now - ui.turned_at[i] < 700u;
        const char *u;
        const felucca_font_t *f = &FONT_M;
        char v[24];
        if (lit) {
            cv_rect(x0 + 1, 1, 58, FOOT_H - 1, UC_LIT);
            cv_rect(x0 + 1, 1, 58, 2, ac);
        }
        text_c(cx, 5, &FONT_T, c[i].label, !c[i].p ? UC_DEAD : lit ? UC_TXT : UC_LBL);
        ctl_text(&c[i], v, &u);
        uw = u[0] ? text_w(&FONT_T, u) + 2 : 0;
        w = text_w(f, v);
        if (w + uw > 56) { f = &FONT_B; w = text_w(f, v); }
        if (w + uw > 56) { f = &FONT_XS; w = text_w(f, v); }
        x = cx - (w + uw) / 2;
        cv_text(x, 17 + (FONT_M.h - f->h) * 2 / 3, f, v, !c[i].p ? UC_DEAD : UC_TXT);
        if (uw) cv_text(x + w + 2, 17 + FONT_M.h - FONT_T.h - 4, &FONT_T, u, UC_LBL);
        if (c[i].p) {                    /* where the value sits in its range: from the middle when it has a sign */
            int32_t lo = c[i].lo, hi = c[i].hi, val = ctl_get(&c[i]), bw = 44, bx = x0 + 8, f0, f1;
            cv_rect(bx, FOOT_H - 8, bw, 3, UC_RULE);
            if (lo < 0) {
                int32_t mid = bx + bw / 2, p = bx + (val - lo) * bw / (hi - lo);
                f0 = p < mid ? p : mid;
                f1 = p < mid ? mid : p;
                cv_rect(mid, FOOT_H - 10, 1, 7, UC_LBL);
            } else {
                f0 = bx;
                f1 = bx + (val - lo) * bw / (hi - lo);
            }
            if (f1 > f0) cv_rect(f0, FOOT_H - 8, f1 - f0, 3, ac);
        }
    }
    cv_blit(0, FOOT_Y);
}

/* PERFORM: the output, locked to the note so it stands still and churns as A and B drift; the beat's ring */
static void beat_ring(int32_t cx, int32_t cy, int32_t r, uint16_t ac)
{
    float ph = dv.beat_ph;
    arc(cx, cy, (float)r, 0.0f, 1.0f, UC_RULE);
    arc(cx, cy, (float)r - 1.0f, 0.0f, 1.0f, UC_RULE);
    arc(cx, cy, (float)r, ph - 0.22f, ph, blend(ac, UC_BG, 110));
    arc(cx, cy, (float)r - 1.0f, ph - 0.22f, ph, blend(ac, UC_BG, 110));
    {
        float a = ph * FM_TWO_PI;
        int32_t x = cx + iround((float)r * fm_sinf(a)), y = cy - iround((float)r * fm_cosf(a));
        disc(x, y, 5, blend(ac, UC_BG, 70));
        disc(x, y, 3, ac);
    }
}

static void beat_label(int32_t rx, int32_t y)
{
    char t[16];
    float hz = dv.beat_hz;
    small_text(fm_fabsf(hz), t);
    text_cat(t, " HZ");
    text_r(rx, y, &FONT_T, "BEAT", UC_LBL);
    text_r(rx, y + 12, &FONT_B, t, UC_TXT);
}

static void draw_scope(int32_t x0, int32_t yc, int32_t w, int32_t hh, uint16_t ac)
{
    static int16_t mn[240], mx[240];
    float per = dv.period, pk = 0.0f, g;
    uint32_t wrap = dv.wrap_at, sw = dv.scope_w, cyc, W, s0, c;
    uint16_t glow = blend(ac, UC_BG, 64);
    if (!(per > 1.0f)) per = 400.0f;
    cyc = per >= 220.0f ? 2u : (uint32_t)(440.0f / per) + 1u;
    W = (uint32_t)(per * (float)cyc);
    if (W > 3600u) W = 3600u;
    if (W < 64u) W = 64u;
    if (((sw - wrap) & (DSP_SCOPE - 1u)) > DSP_SCOPE - W - 256u) wrap = sw;   /* (an old start: the latest samples) */
    s0 = (wrap - W) & (DSP_SCOPE - 1u);
    for (c = 0; c < (uint32_t)w; c++) {
        uint32_t a = c * W / (uint32_t)w, b = (c + 1u) * W / (uint32_t)w, i;
        float lo = 1e9f, hi = -1e9f;
        for (i = a; i <= b; i++) {
            float s = dsp_scope[(s0 + i) & (DSP_SCOPE - 1u)];
            lo = fm_minf(lo, s);
            hi = fm_maxf(hi, s);
        }
        pk = fm_maxf(pk, fm_maxf(hi, -lo));
        mn[c] = (int16_t)iround(lo * 10000.0f);
        mx[c] = (int16_t)iround(hi * 10000.0f);
    }
    ui.scope_pk = fm_maxf(pk, ui.scope_pk * 0.92f);
    g = (float)(hh - 3) / fm_maxf(ui.scope_pk, 0.03f) / 10000.0f;
    hdash(x0, x0 + w, yc, UC_GRID2);
    for (c = 0; c < (uint32_t)w; c++) {
        tr0[c] = (int16_t)(yc - iround((float)mx[c] * g));
        tr1[c] = (int16_t)(yc - iround((float)mn[c] * g));
    }
    trace(x0, w, tr0, tr1, ac, glow);
}

static void draw_perform(uint16_t ac)
{
    char t[24], h[16];
    int32_t held = dv.held, x;
    chip(ac);
    note_name(held, t);
    x = cv_text(96, 7, &FONT_B, held >= 0 ? t : "", UC_TXT);
    if (held >= 0) {
        small_text(dv.f0, h);
        text_cat(h, " HZ");
        cv_text(x + 6, 9, &FONT_XS, h, UC_LBL);
    }
    beat_ring(220, 19, 11, ac);
    beat_label(201, 5);
    draw_scope(10, 92, 220, 54, ac);
    {
        char o[24] = "KEYS ";
        char a[8], b[8];
        note_name(53 + 12 * ses.oct, a);
        note_name(79 + 12 * ses.oct, b);
        text_cat(o, a);
        text_cat(o, "-");
        text_cat(o, b);
        cv_text(10, 150, &FONT_T, o, UC_LBL);
        if (riff_want) text_r(230, 150, &FONT_T, "BASSLINE PLAYING", ac);
    }
}

/* FILTER: the response, with the cutoff the voice has now */
static float fx_of(int32_t x) { return 20.0f * fm_exp2f((float)(x - 10) / 220.0f * 9.9657843f); }   /* 20 Hz..20 kHz */
static int32_t x_of_f(float f) { return 10 + iround(fm_log2f(f / 20.0f) / 9.9657843f * 220.0f); }

static void draw_filter(uint16_t ac)
{
    static const float GRID[] = {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f};
    const int32_t top = 36, bot = 144;
    const float db_top = 24.0f, db_bot = -48.0f;
    uint32_t i;
    int32_t x, px = 0, py = 0, xc;
    uint16_t fill = blend(ac, UC_BG, 38);
    char t[16];
    const char *u;
    chip(ac);
    for (i = 0; i < sizeof GRID / sizeof GRID[0]; i++) {
        int major = GRID[i] == 100.0f || GRID[i] == 1000.0f || GRID[i] == 10000.0f;
        cv_rect(x_of_f(GRID[i]), top, 1, bot - top, major ? UC_GRID2 : UC_GRID);
    }
    cv_rect(10, top + iround((db_top - 0.0f) / (db_top - db_bot) * (float)(bot - top)), 220, 1, UC_GRID2);
    cv_rect(10, top + iround((db_top + 24.0f) / (db_top - db_bot) * (float)(bot - top)), 220, 1, UC_GRID);
    text_c(x_of_f(100.0f), bot + 4, &FONT_T, "100", UC_LBL);
    text_c(x_of_f(1000.0f), bot + 4, &FONT_T, "1K", UC_LBL);
    text_c(x_of_f(10000.0f), bot + 4, &FONT_T, "10K", UC_LBL);
    text_r(228, top + iround(db_top / (db_top - db_bot) * (float)(bot - top)) - 11, &FONT_T, "0 DB", UC_LBL);
    if (P.ftype == F_COMB) {                 /* its teeth: each column from its valley to the peak in it (a column
                                              * wider than a tooth: the comb's whole span, lowest to highest) */
        float fc = 88200.0f / fm_maxf(dv.fz[0], 1.0f), lo = 1e9f, hi = 0.0f;
        for (i = 1; i <= 4u; i++) {          /* (both tubes' peaks and valleys sit at multiples of fc / 2) */
            float m = dsp_filter_mag(0.5f * fc * (float)i);
            lo = fm_minf(lo, m);
            hi = fm_maxf(hi, m);
        }
        for (x = 10; x < 230; x++) {
            float f0 = fx_of(x), f1 = fx_of(x + 1), mn, mx, k;
            int32_t y0, y1, dense = f1 - f0 >= fc;
            if (dense) {
                mn = lo;
                mx = hi;
            } else {
                mn = mx = dsp_filter_mag(0.5f * (f0 + f1));
                k = fc * (float)(int32_t)(f0 / fc + 1.0f);   /* the first harmonic past f0 */
                if (k < f1) mx = fm_maxf(mx, dsp_filter_mag(k));
            }
            y0 = top + iround((db_top - fm_clampf(20.0f * fm_log2f(fm_maxf(mx, 1e-6f)) * 0.30103f, db_bot, db_top)) /
                              (db_top - db_bot) * (float)(bot - top));
            y1 = top + iround((db_top - fm_clampf(20.0f * fm_log2f(fm_maxf(mn, 1e-6f)) * 0.30103f, db_bot, db_top)) /
                              (db_top - db_bot) * (float)(bot - top));
            cv_rect(x, y1, 1, bot - y1, fill);
            cv_rect(x, y0, 1, y1 - y0 + 1, dense ? blend(ac, UC_BG, 110) : ac);
        }
    } else
        for (x = 10; x < 230; x++) {         /* the response: filled under, the curve over */
            float m = dsp_filter_mag(fx_of(x)), db = 20.0f * fm_log2f(fm_maxf(m, 1e-6f)) * 0.30103f;
            int32_t y = top + iround((db_top - fm_clampf(db, db_bot, db_top)) / (db_top - db_bot) * (float)(bot - top));
            cv_rect(x, y, 1, bot - y, fill);
            if (x > 10) {
                cv_line(px, py - 1, x, y - 1, blend(ac, UC_BG, 90));
                cv_line(px, py, x, y, ac);
                cv_line(px, py + 1, x, y + 1, ac);
            }
            px = x;
            py = y;
        }
    if (P.ftype == F_FORMANT) {              /* the three peaks now, and the vowel MORPH is at */
        float mo = fm_clampf((float)P.morph / 100.0f + (dv.moved & 1u << D_MORPH ? dv.mod[D_MORPH] : 0.0f), 0.0f, 1.0f);
        for (i = 0; i < 3u; i++) vdash(clamp(x_of_f(dv.fz[i]), 10, 229), top, bot, UC_SEC);
        t[0] = 0;
        text_cat(t, "VOWEL ");
        vowel_text(iround(mo * 100.0f), t + 6);
        cv_text(12, top - 1, &FONT_XS, t, UC_TXT);
        return;
    }
    xc = clamp(x_of_f(dv.cutoff), 10, 229);   /* the cutoff now (KEY moves it with the note); COMB's pitch */
    vdash(xc, top, bot, UC_SEC);
    hz_text(dv.cutoff, t, &u);
    text_cat(t, " ");
    text_cat(t, u);
    if (xc > 150) text_r(xc - 4, top - 1, &FONT_XS, t, UC_TXT);
    else cv_text(xc + 4, top - 1, &FONT_XS, t, UC_TXT);
}

/* OSC A, OSC B: one cycle of the wave, its unison copies fanned out by DETUNE and brightened by BLEND */
static void wave_copy(const int16_t *t, uint32_t len, float ph, int32_t x0, int32_t w, int32_t yc, int32_t amp,
                      uint16_t core, uint16_t glow)
{
    int32_t c, pl = 0;
    for (c = 0; c < w; c++) {
        float a = ph + (float)c / (float)w, b = ph + (float)(c + 1) / (float)w;
        uint32_t i0 = (uint32_t)(int32_t)(a * (float)len), i1 = (uint32_t)(int32_t)(b * (float)len), i;
        int32_t lo = 40000, hi = -40000, y0, y1;
        for (i = i0; i <= i1; i++) {
            int32_t v = t[i & (len - 1u)];
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        y0 = yc - hi * amp / 32767;
        y1 = yc - lo * amp / 32767;
        if (c) {                         /* joined to the last column */
            if (pl < y0) y0 = pl;
            if (pl > y1) y1 = pl;
        }
        tr0[c] = (int16_t)y0;
        tr1[c] = (int16_t)y1;
        pl = yc - t[i1 & (len - 1u)] * amp / 32767;
    }
    trace(x0, w, tr0, tr1, core, glow);
}

static void draw_osc(uint16_t ac, uint32_t o)
{
    static int16_t t[512];               /* (the wave as its WARP bends it now) */
    uint32_t len = 512u, n = P.voices[o], v, order[DSP_NUNI], i, j;
    float det = (float)P.detune[o] / 100.0f;
    char s[24];
    dsp_warp_view(o, t, len);
    chip(ac);
    int_text((int32_t)n, s);
    text_cat(s, n == 1u ? " VOICE" : " VOICES");
    text_r(230, 7, &FONT_XS, s, UC_LBL);
    if (o) {
        char b[12];
        s[0] = 0;
        text_cat(s, "B PITCH ");
        if (P.bpitch > 0) text_cat(s, "+");
        int_text(P.bpitch, b);
        text_cat(s, b);
        text_r(230, 20, &FONT_XS, s, UC_LBL);
    }
    cv_rect(20, 92, 200, 1, UC_GRID2);
    for (v = 0; v < n; v++) order[v] = v;
    for (i = 0; i < n; i++)                  /* the outer voices first, the middle ones on top */
        for (j = i + 1u; j < n; j++)
            if (fm_fabsf(dsp_uni_pos(order[j], n)) > fm_fabsf(dsp_uni_pos(order[i], n))) {
                uint32_t k = order[i];
                order[i] = order[j];
                order[j] = k;
            }
    for (i = 0; i < n; i++) {
        float p = dsp_uni_pos(order[i], n), g = dsp_uni_gain(p, P.blend);
        int top = i == n - 1u;
        uint16_t core = top ? ac : blend(ac, UC_BG, (uint32_t)(60.0f + 120.0f * g)), glow = blend(ac, UC_BG, top ? 50 : 18);
        wave_copy(t, len, 1.0f + p * det * 0.2f, 20, 200, 92 + iround(p * det * 16.0f), 44, core, glow);
    }
    text_c(120, 150, &FONT_T, n > 1u ? "UNISON FANNED BY DETUNE, BRIGHTER BY BLEND" : "ONE VOICE: TURN K3 FOR UNISON",
           UC_LBL);
}

/* TUNE: the beat across the keyboard (rising with the key, or flat when FIXED) and the unison across the stereo */
static float beat_at(float note)
{
    float f0 = 440.0f * fm_exp2f((note - 69.0f) / 12.0f), bp = fm_exp2f((float)P.bpitch / 12.0f);
    if (P.beat_mode == BM_FIXED) return dsp_beat_fixed_hz(P.beat);
    {
        float c = dsp_beat_cents(P.beat) / 2400.0f;
        return f0 * bp * (fm_exp2f(c) - fm_exp2f(-c));
    }
}

static int32_t y_of_beat(float hz, int32_t top, int32_t bot)   /* 0.02 .. 20 Hz, log */
{
    float u = fm_log2f(fm_maxf(hz, 0.02f) / 0.02f) / 9.9657843f;
    return bot - iround(fm_clampf(u, 0.0f, 1.0f) * (float)(bot - top));
}

static void draw_tune(uint16_t ac)
{
    const int32_t top = 48, bot = 112, xl = 38, xr = 226;
    int32_t x, px = 0, py = 0, o;
    float note = dv.note;
    chip(ac);
    beat_ring(220, 19, 11, ac);
    beat_label(201, 5);
    for (x = 0; x < 3; x++) {               /* 0.1, 1, 10 Hz */
        static const char *const L[3] = {"0.1", "1", "10 HZ"};
        static const float F[3] = {0.1f, 1.0f, 10.0f};
        int32_t y = y_of_beat(F[x], top, bot);
        cv_rect(xl, y, xr - xl, 1, x == 1 ? UC_GRID2 : UC_GRID);
        text_r(xl - 4, y - 5, &FONT_T, L[x], UC_LBL);
    }
    for (x = 0; x < 3; x++) {               /* C1, C3, C5 */
        static const char *const N[3] = {"C1", "C3", "C5"};
        int32_t xx = xl + (xr - xl) * x / 2;
        cv_rect(xx, top, 1, bot - top, UC_GRID);
        text_c(xx, bot + 3, &FONT_T, N[x], UC_LBL);
    }
    for (x = xl; x <= xr; x++) {
        float n = 24.0f + 48.0f * (float)(x - xl) / (float)(xr - xl);
        int32_t y = y_of_beat(beat_at(n), top, bot);
        if (x > xl) {
            cv_line(px, py, x, y, ac);
            cv_line(px, py + 1, x, y + 1, ac);
        }
        px = x;
        py = y;
    }
    if (dv.held >= 0) {                      /* the note playing */
        int32_t xn = xl + iround((note - 24.0f) / 48.0f * (float)(xr - xl));
        if (xn >= xl && xn <= xr) {
            int32_t yn = y_of_beat(beat_at(note), top, bot);
            disc(xn, yn, 5, blend(UC_TXT, UC_BG, 60));
            disc(xn, yn, 3, UC_TXT);
        }
    }
    /* the stereo: each unison voice placed by WIDTH, sized by BLEND; A above, B below */
    cv_text(10, 128, &FONT_T, "L", UC_LBL);
    text_r(230, 128, &FONT_T, "R", UC_LBL);
    cv_rect(24, 133, 192, 1, UC_GRID2);
    cv_rect(120, 127, 1, 13, UC_GRID2);
    for (o = 0; o < 2; o++) {
        uint32_t n = P.voices[o], v;
        uint16_t c = o ? UC_LAV : UC_TEAL;
        for (v = 0; v < n; v++) {
            float p = dsp_uni_pos(v, n), g = dsp_uni_gain(p, P.blend);
            int32_t xv = 120 + iround(fm_clampf(p * (float)P.width / 100.0f, -1.0f, 1.0f) * 92.0f);
            disc(xv, o ? 138 : 128, 1 + iround(g * 2.0f), c);
        }
    }
    text_c(120, 146, &FONT_T, "UNISON ACROSS THE STEREO: A ABOVE, B BELOW", UC_LBL);
}

/* MIX: the four sources' levels, and where the sub goes */
static void level_bar(int32_t x, float lvl, uint16_t c, const char *name, int lit)
{
    const int32_t top = 58, bot = 128;
    int32_t h = iround(fm_clampf(lvl, 0.0f, 1.0f) * (float)(bot - top));
    char t[8];
    cv_rect(x, top, 26, bot - top, UC_GRID);
    cv_rect(x, bot - h, 26, h, blend(c, UC_BG, lit ? 230 : 170));
    cv_rect(x, bot - h, 26, 2, c);
    int_text(iround(lvl * 100.0f), t);
    text_c(x + 13, top - 16, &FONT_XS, t, UC_TXT);
    text_c(x + 13, bot + 4, &FONT_T, name, UC_LBL);
}

static void draw_mix(uint16_t ac)
{
    float m = (float)P.mix / 100.0f * (FM_PI * 0.5f);
    chip(ac);
    level_bar(36, fm_cosf(m), UC_TEAL, "A", 1);
    level_bar(86, fm_sinf(m), UC_LAV, "B", 1);
    level_bar(136, (float)P.sub / 100.0f, UC_TXT, "SUB", 1);
    level_bar(186, (float)P.noise / 100.0f, UC_SEC, "NOISE", 1);
    text_c(120, 148, &FONT_T,
           P.sub_clean ? "SUB PATH CLEAN: PAST THE SHAPER AND FILTER" : "SUB PATH THRU: SHAPED AND FILTERED WITH A AND B",
           UC_LBL);
}

/* SHAPER: the curve (the sound in across, out up, -1 .. 1 each way), the part the sound swings over lit, and dots
 * where it reaches; the line the dry sound would follow, dotted */
static const char *const SH_SAYS[SH_N] = {"WARM SATURATION", "CLIPPED FLAT", "SINE WAVEFOLDER", "TRIANGLE FOLDER",
                                          "ONE HARMONIC", "BOTTOM FOLDED UP", "EVEN HARMONICS", "FEWER BITS"};
static const char *const SH_KNOB[SH_N] = {"SHAPE: OFFSET", "SHAPE: OFFSET", "SHAPE: OFFSET", "SHAPE: OFFSET",
                                          "SHAPE: HARMONIC", "SHAPE: HOW MUCH", "SHAPE: BEND", "SHAPE: RATE"};

static void draw_shaper(uint16_t ac)
{
    enum { X0 = 46, W = 148, YC = 92, H = 52 };
    static float xi[W], yo[W];
    float pk = fm_minf(dsp_shaper_in(), 1.0f), e[2], f[2];
    int32_t c, py = 0;
    uint32_t sh = P.shaper < SH_N ? P.shaper : 0u, i;
    char t[48], h[16];
    const char *u;
    chip(ac);
    text_r(230, 7, &FONT_XS, SH_SAYS[sh], UC_LBL);
    text_r(230, 20, &FONT_XS, SH_KNOB[sh], UC_LBL);
    cv_rect(X0, YC, W, 1, UC_GRID2);
    cv_rect(X0 + W / 2, YC - H, 1, 2 * H + 1, UC_GRID2);
    for (c = 0; c < W; c += 4) cv_rect(X0 + c, YC - (2 * c - (W - 1)) * H / (W - 1), 1, 1, UC_LBL);
    text_r(X0 - 4, YC - H - 2, &FONT_T, "OUT", UC_LBL);
    cv_text(X0 + W + 4, YC + 3, &FONT_T, "IN", UC_LBL);
    for (c = 0; c < W; c++) xi[c] = (float)(2 * c - (W - 1)) / (float)(W - 1);
    dsp_shaper_view(xi, yo, W);
    for (c = 0; c < W; c++) {                /* the curve: bright where the sound goes */
        int32_t y = YC - iround(fm_clampf(yo[c], -1.0f, 1.0f) * (float)H);
        uint16_t col = fm_fabsf(xi[c]) <= pk ? ac : blend(ac, UC_BG, 100);
        if (c) {
            cv_line(X0 + c - 1, py, X0 + c, y, col);
            cv_line(X0 + c - 1, py + 1, X0 + c, y + 1, col);
        }
        py = y;
    }
    e[0] = -pk;
    e[1] = pk;
    dsp_shaper_view(e, f, 2u);
    for (i = 0; i < 2u; i++) {               /* where the sound reaches, either way */
        int32_t x = X0 + iround((e[i] + 1.0f) * 0.5f * (float)(W - 1));
        int32_t y = YC - iround(fm_clampf(f[i], -1.0f, 1.0f) * (float)H);
        disc(x, y, 4, blend(UC_TXT, UC_BG, 60));
        disc(x, y, 2, UC_TXT);
    }
    t[0] = 0;
    if (!P.drive && !(dv.moved & 1u << D_DRIVE)) text_cat(t, "DRIVE 0: THE SHAPER IS OFF");
    else {
        text_cat(t, P.place == PL_POST ? "AFTER THE FILTER" : "BEFORE THE FILTER");
        if (sh == SH_CRUSH && P.shape) {
            hz_text(dsp_crush_hz((float)P.shape / 100.0f), h, &u);
            text_cat(t, ", HELD AT ");
            text_cat(t, h);
            text_cat(t, " ");
            text_cat(t, u);
        }
    }
    text_c(120, 151, &FONT_T, t, UC_LBL);
}

/* AMP: the envelope's shape, with the note's place on it */
static float amp_seg(uint32_t seg, float u, float s, int lin)   /* level at u (0..1) along segment seg */
{
    switch (seg) {
    case 0: return lin ? u : 1.3f * (1.0f - fm_expf(-1.466f * u));
    case 1: return lin ? 1.0f - (1.0f - s) * u : s + (1.0f - s) * fm_expf(-4.6f * u);
    case 2: return s;
    default: return lin ? s * (1.0f - u) : s * fm_expf(-4.6f * u);
    }
}

static void draw_amp(uint16_t ac)
{
    const int32_t top = 44, bot = 136, x0 = 10;
    float s = (float)P.s / 100.0f, ta = dsp_time_law(P.a, 1), td = dsp_time_law(P.d, 0), tr = dsp_time_law(P.r, 0);
    float wa = fm_powf(ta * 1000.0f + 1.0f, 0.45f), wd = fm_powf(td * 1000.0f + 1.0f, 0.45f);
    float wr = fm_powf(tr * 1000.0f + 1.0f, 0.45f), k = 176.0f / (wa + wd + wr);
    int32_t w[4], seg, xs[5], px = x0, py = bot, x, lin = P.curve == EC_LIN;
    uint16_t fill = blend(ac, UC_BG, 38);
    static const char *const SEG[4] = {"A", "D", "S", "R"};
    chip(ac);
    w[0] = 3 + iround(wa * k * 0.97f);
    w[1] = 3 + iround(wd * k * 0.97f);
    w[2] = 44;
    w[3] = 3 + iround(wr * k * 0.97f);
    xs[0] = x0;
    for (seg = 0; seg < 4; seg++) xs[seg + 1] = xs[seg] + w[seg];
    cv_rect(x0, bot, 220, 1, UC_GRID2);
    cv_rect(x0, top, 220, 1, UC_GRID);
    for (seg = 0; seg < 4; seg++) {
        for (x = xs[seg]; x < xs[seg + 1] && x < 230; x++) {
            float u = (float)(x - xs[seg] + 1) / (float)w[seg];
            int32_t y = bot - iround(fm_clampf(amp_seg((uint32_t)seg, u, s, lin), 0.0f, 1.0f) * (float)(bot - top));
            cv_rect(x, y, 1, bot - y, fill);
            cv_line(px, py, x, y, ac);
            cv_line(px, py - 1, x, y - 1, ac);
            px = x;
            py = y;
        }
        if (seg) vdash(xs[seg], top, bot, UC_GRID2);
        text_c((xs[seg] + xs[seg + 1]) / 2, bot + 4, &FONT_T, SEG[seg], UC_LBL);
    }
    if (dv.stage != ST_IDLE) {               /* the note now */
        float e = dv.env, u = 0.5f;
        uint32_t st = dv.stage;
        seg = st == ST_A ? 0 : st == ST_D ? 1 : st == ST_S ? 2 : 3;
        if (st == ST_A) u = lin ? e : -fm_logf(fm_maxf(1.0f - e / 1.3f, 1e-4f)) / 1.466f;
        else if (st == ST_D) u = s < 0.999f ? (lin ? (1.0f - e) / (1.0f - s) : -fm_logf(fm_maxf((e - s) / (1.0f - s), 1e-4f)) / 4.6f) : 0.0f;
        else if (st == ST_R) u = s > 0.01f ? (lin ? 1.0f - e / s : -fm_logf(fm_maxf(e / s, 1e-4f)) / 4.6f) : 0.5f;
        u = fm_clampf(u, 0.0f, 1.0f);
        x = xs[seg] + iround(u * (float)w[seg]);
        px = bot - iround(fm_clampf(e, 0.0f, 1.0f) * (float)(bot - top));
        disc(x, px, 5, blend(UC_TXT, UC_BG, 60));
        disc(x, px, 3, UC_TXT);
    }
}

/* VOICE: two overlapping notes, the pitch gliding between them, and whether the amp starts again */
static void draw_voice(uint16_t ac)
{
    const int32_t n1 = 24, n2 = 104, e2 = 206, ylo = 64, yhi = 46;
    float gs = dsp_glide_law(P.glide);
    int32_t gw = P.glide ? 2 + iround(fm_sqrtf(gs / 2.0f) * 96.0f) : 0, x, px = n1, py = ylo;
    int legato = P.mode == VM_LEGATO;
    char t[16];
    chip(ac);
    note_name(dv.held, t);
    text_r(230, 7, &FONT_XS, dv.held >= 0 ? t : "", UC_TXT);
    cv_text(10, 38, &FONT_T, "NOTES", UC_LBL);
    cv_rect(n1, ylo - 3, 110, 6, UC_GRID2);
    cv_rect(n2, yhi - 3, e2 - n2, 6, UC_GRID2);
    for (x = n1; x < 226; x++) {                 /* the pitch */
        float y = (float)ylo;
        if (x >= n2) {
            float u = gw ? fm_clampf((float)(x - n2) / (float)gw, 0.0f, 1.0f) : 1.0f;
            y = (float)ylo + (float)(yhi - ylo) * (1.0f - fm_expf(-3.0f * u)) / (1.0f - fm_expf(-3.0f));
        }
        if (x > n1) cv_line(px, py, x, iround(y), ac);
        px = x;
        py = iround(y);
    }
    cv_text(10, 88, &FONT_T, "AMP", UC_LBL);
    px = n1;
    py = 140;
    for (x = n1; x < 226; x++) {                 /* the amp: MONO starts it again at the second note */
        float lv;
        if (x < n2 || legato) lv = fm_minf(1.0f, (float)(x - n1) / 8.0f) * (x < e2 ? 0.85f : 0.85f * fm_expf(-(float)(x - e2) / 6.0f));
        else lv = 0.85f * (x < e2 ? fm_minf(1.0f, 0.55f + (float)(x - n2) / 14.0f) : fm_expf(-(float)(x - e2) / 6.0f));
        {
            int32_t y = 140 - iround(lv * 44.0f);
            cv_rect(x, y, 1, 140 - y, blend(ac, UC_BG, 38));
            if (x > n1) cv_line(px, py, x, y, ac);
            py = y;
        }
        px = x;
    }
    cv_rect(n1, 140, 202, 1, UC_GRID2);
    text_c(120, 148, &FONT_T, legato ? "LEGATO: OVERLAPPING NOTES GLIDE, THE AMP RUNS ON"
                                     : "MONO: EVERY NOTE STARTS THE AMP, GLIDE ALWAYS", UC_LBL);
}

/* SETUP: what the FM-1 is doing: the CPU, the voice's share, MIDI */
static void row(int32_t y, const char *label, const char *val, uint16_t c)
{
    cv_text(10, y, &FONT_T, label, UC_LBL);
    cv_text(100, y - 3, &FONT_B, val, c);
}

/* x as "12.3%" */
static void pct1(float x, char *b)
{
    int32_t t = (int32_t)(x * 10.0f + 0.5f);
    char d[4];
    if (t < 0) t = 0;
    int_text(t / 10, b);
    d[0] = '.';
    d[1] = (char)('0' + t % 10);
    d[2] = '%';
    d[3] = 0;
    text_cat(b, d);
}

/* the CPU page: how long each part of the render takes on the first core, as a share of a block (2.9 ms), averaged
 * over ~0.2 s: what the first core does, and how long it waits for the second */
static void draw_cpu(uint16_t ac)
{
    static const char *const PART[11] = {"EVENTS, MIDI", "SETUP", "CONTROL", "OSCILLATORS", "  WAITING FOR 2ND",
                                         "SHAPER, FILTER", "  WAITING FOR 2ND", "AMP", "EFFECTS", "END", "LIMITER"};
    char t[24], b[12];
    float v[11], sum = 0.0f;
    uint32_t i;
    int32_t y, w;
    int two = two_cores && plat_cpu2_on();   /* (one core: the second's half is done here, after the first's) */
    v[0] = prof_ev;
    for (i = 0; i < DSP_PR_N; i++) v[1u + i] = dv.prof[i];
    v[10] = prof_lim;
    chip(ac);
    for (i = 0; i < 11u; i++) {
        y = 33 + (int32_t)i * 10;
        cv_text(10, y, &FONT_T, (i == 4u || i == 6u) && !two ? "  2ND HALF, HERE" : PART[i],
                i == 4u || i == 6u ? UC_LBL : UC_TXT);
        pct1(v[i], t);
        text_r(150, y, &FONT_T, t, UC_TXT);
        w = (int32_t)(v[i] * 4.0f + 0.5f);   /* (20 % across) */
        if (w > 76) w = 76;
        cv_rect(156, y + 3, 76, 5, UC_GRID);
        if (w > 0) cv_rect(156, y + 3, w, 5, ac);
        sum += v[i];
    }
    t[0] = 0;
    text_cat(t, "ALL ");
    pct1(sum, b);
    text_cat(t, b);
    text_cat(t, "   CPU ");
    int_text((int32_t)plat_cpu_pct(), b);
    text_cat(t, b);
    text_cat(t, "%");
    cv_text(10, 33 + 11 * 10 + 3, &FONT_T, t, ac);
}

static const char *const CORE_WHY[6] = {"", "2ND MISREAD", "2ND LATE", "2ND BARRED", "2ND FAULTED", "2ND SILENT"};

static void draw_setup(uint16_t ac)
{
    char t[32], b[12];
    uint32_t cpu = plat_cpu_pct(), why;
    int two = two_cores && plat_cpu2_on();
    chip(ac);
    int_text((int32_t)cpu, t);
    text_cat(t, "%");
    row(40, "CPU", t, cpu > 85u ? RGB(255, 120, 100) : UC_TXT);
    cv_rect(150, 42, 80, 6, UC_GRID);
    cv_rect(150, 42, (int32_t)(cpu > 100u ? 100u : cpu) * 80 / 100, 6, ac);
    int_text((int32_t)(load_avg_q8 / 256u), t);
    text_cat(t, "%  PEAK ");
    int_text((int32_t)(load_peak_q8 / 256u), b);
    text_cat(t, b);
    text_cat(t, "%");
    row(59, "VOICE", t, UC_TXT);
    int_text((int32_t)plat_xruns(), t);
    row(78, "DROPOUTS", t, UC_TXT);
    int_text((int32_t)dv.uni_cap, t);
    text_cat(t, dv.uni_cap < DSP_NUNI ? " OF 8: CPU GUARD" : " OF 8");
    row(97, "UNISON", t, dv.uni_cap < DSP_NUNI ? RGB(255, 120, 100) : UC_TXT);
    why = (uint32_t)plat_cpu2_gave_up();   /* (why the second core is off: it misread, was late, ...) */
    t[0] = two ? '2' : '1';
    t[1] = 0;
    if (two) {                           /* (the first core's waits for the second: a share of the time it has) */
        text_cat(t, "  WAITS ");
        int_text((int32_t)(dv.wait_pct + 0.5f), b);
        text_cat(t, b);
        text_cat(t, "%");
    } else if (why && why < 6u) {
        text_cat(t, "  ");
        text_cat(t, CORE_WHY[why]);
    } else if (ses.cores == 2u) {
        text_cat(t, "  2 AT NEXT START");
    }
    row(116, "CORES", t, two || !why ? UC_TXT : RGB(255, 120, 100));
    int_text((int32_t)midi_seen, t);
    text_cat(t, " IN");
    row(135, "MIDI", t, UC_TXT);
    text_r(230, 151, &FONT_T, "UNDERTOW " APP_VERSION, UC_LBL);
}

/* ------------------------------------------------------------------------------------------ the FX pages --- */
#define UC_PULL RGB(255, 120, 100)       /* SQUASH pulling a band down (lifting it: the accent) */

static int fx_live(uint32_t bit, uint32_t knob, uint32_t dest)   /* an effect in: its knob up, or the matrix moving it */
{
    return knob || (dest < D_N && (dv.moved >> dest & 1u)) || (dv.fx & bit);
}

/* a frequency's x across a panel x0..x0+w (20 Hz .. 20 kHz) */
static int32_t fpx(float f, int32_t x0, int32_t w) { return x0 + iround(fm_log2f(f / 20.0f) / 9.9657843f * (float)w); }
static float pxf(int32_t x, int32_t x0, int32_t w) { return 20.0f * fm_exp2f((float)(x - x0) / (float)w * 9.9657843f); }

static void panel_off(int32_t cx, int32_t y, const char *what)   /* "DIRT 0: OFF", dim, in the middle of a panel */
{
    char t[24];
    t[0] = 0;
    text_cat(t, what);
    text_cat(t, " 0: OFF");
    text_c(cx, y, &FONT_T, t, UC_DEAD);
}

/* COLOUR: DIRT's curve (in across, out up: the sound's usual peak at the ticks), and the PHASER's response as it
 * sweeps */
static const char *const DT_SAYS[DT_N] = {"A SMOOTH CLIP", "CLIPPED FLAT", "EVEN HARMONICS"};
static void draw_colour(uint16_t ac)
{
    enum { X0 = 14, W = 92, YC = 92, H = 44, PX = 130, PW = 100, PT = 48, PB = 136 };
    static float xi[W], yo[W];
    int32_t c, py = 0, x;
    int dirt = fx_live(1u, P.dirt, D_DIRT), ph = fx_live(2u, P.phaser, D_PHASER);
    uint16_t dim = blend(ac, UC_BG, 70);
    char t[24];
    chip(ac);
    text_r(230, 7, &FONT_XS, DT_SAYS[P.dtype < DT_N ? P.dtype : 0], UC_LBL);
    t[0] = 0;
    text_cat(t, P.tone < 0 ? "TONE: DARKER" : P.tone > 0 ? "TONE: BRIGHTER" : "TONE: FLAT");
    text_r(230, 20, &FONT_XS, t, UC_LBL);
    cv_rect(X0, YC, W, 1, UC_GRID2);                 /* DIRT */
    cv_rect(X0 + W / 2, YC - H, 1, 2 * H + 1, UC_GRID2);
    for (c = 0; c < W; c += 4) cv_rect(X0 + c, YC - (2 * c - (W - 1)) * H / (W - 1), 1, 1, UC_LBL);
    cv_rect(X0 + W / 4, YC - 3, 1, 7, UC_LBL);      /* (the usual peak, each way) */
    cv_rect(X0 + 3 * W / 4, YC - 3, 1, 7, UC_LBL);
    for (c = 0; c < W; c++) xi[c] = 0.8f * (float)(2 * c - (W - 1)) / (float)(W - 1);
    dsp_dirt_view(xi, yo, W);
    for (c = 0; c < W; c++) {
        int32_t y = YC - iround(fm_clampf(yo[c] / 0.8f, -1.0f, 1.0f) * (float)H);
        if (c) {
            cv_line(X0 + c - 1, py, X0 + c, y, dirt ? ac : UC_DEAD);
            cv_line(X0 + c - 1, py + 1, X0 + c, y + 1, dirt ? ac : UC_DEAD);
        }
        py = y;
    }
    if (dirt) text_c(X0 + W / 2, PB + 8, &FONT_T, "DIRT", UC_LBL);
    else panel_off(X0 + W / 2, PB + 8, "DIRT");
    for (c = 0; c < 4; c++) {                        /* PHASER: 0 dB and -12, -24 */
        cv_rect(PX, PT + c * (PB - PT) / 3, PW, 1, c ? UC_GRID : UC_GRID2);
    }
    cv_rect(fpx(100.0f, PX, PW), PT, 1, PB - PT, UC_GRID);
    cv_rect(fpx(1000.0f, PX, PW), PT, 1, PB - PT, UC_GRID);
    cv_rect(fpx(10000.0f, PX, PW), PT, 1, PB - PT, UC_GRID);
    for (x = PX; x < PX + PW; x++) {
        float m = ph ? dsp_phaser_mag(pxf(x, PX, PW)) : 1.0f;
        float db = fm_clampf(20.0f * fm_log2f(fm_maxf(m, 1e-4f)) * 0.30103f, -36.0f, 0.0f);
        int32_t y = PT + iround(-db / 36.0f * (float)(PB - PT));
        cv_rect(x, y, 1, PB - y, ph ? blend(ac, UC_BG, 38) : UC_GRID);
        if (x > PX) cv_line(x - 1, py, x, y, ph ? ac : UC_DEAD);
        py = y;
    }
    if (ph) {
        vdash(clamp(fpx(dv.ph_hz, PX, PW), PX, PX + PW - 1), PT, PB, dim);
        text_c(PX + PW / 2, PB + 8, &FONT_T, "PHASER", UC_LBL);
    } else panel_off(PX + PW / 2, PB + 8, "PHASER");
}

/* SPACE: CHORUS's (or FLANGER's) two taps on their delay line, left and right, and the REVERB's decay */
static void draw_space(uint16_t ac)
{
    enum { X0 = 16, W = 92, PX = 130, PW = 100, PT = 52, PB = 136 };
    int ch = fx_live(4u, P.chorus, D_N), rv = fx_live(128u, P.reverb, D_REVERB), fl = P.cmode == CM_FLANGER;
    float span = fl ? 5.0f : 20.0f, rt = dsp_size_s(P.size);
    int32_t c, y, x;
    char t[24], b[12];
    const char *u;
    chip(ac);
    text_r(230, 7, &FONT_XS, fl ? "A SWEPT COMB, FED BACK" : "TWO VOICES, LEFT AND RIGHT", UC_LBL);
    text_r(230, 20, &FONT_XS, "THE BASS STAYS PUT", UC_LBL);
    for (c = 0; c < 2; c++) {                        /* the taps: where each is now, ms */
        float ms = ch ? fm_clampf(dv.ch_ms[c], 0.0f, span) : (fl ? 1.1f : 12.0f);
        uint16_t col = c ? UC_LAV : UC_TEAL;
        y = 76 + c * 30;
        cv_rect(X0, y, W, 1, UC_GRID2);
        cv_text(X0 - 10, y - 4, &FONT_T, c ? "R" : "L", UC_LBL);
        x = X0 + iround(ms / span * (float)W);
        if (ch) {
            disc(x, y, 5, blend(col, UC_BG, 70));
            disc(x, y, 3, col);
        } else disc(x, y, 3, UC_DEAD);
    }
    cv_text(X0, 120, &FONT_T, "0", UC_LBL);
    int_text((int32_t)span, t);
    text_cat(t, " MS");
    text_r(X0 + W, 120, &FONT_T, t, UC_LBL);
    if (ch) text_c(X0 + W / 2, PB + 8, &FONT_T, fl ? "FLANGER" : "CHORUS", UC_LBL);
    else panel_off(X0 + W / 2, PB + 8, fl ? "FLANGER" : "CHORUS");
    cv_rect(PX, PT, 1, PB - PT, UC_GRID2);           /* REVERB: its level falling 60 dB in SIZE's time (3 s across) */
    cv_rect(PX, PB, PW, 1, UC_GRID2);
    x = PX + iround(fm_minf(rt / 3.0f, 1.0f) * (float)PW);
    for (c = PX + 1; c < x && c < PX + PW; c++) {
        int32_t h = (PB - PT) - iround((float)(c - PX) / (float)(x - PX) * (float)(PB - PT));
        cv_rect(c, PB - h, 1, h, rv ? blend(ac, UC_BG, 38) : UC_GRID);
    }
    cv_line(PX, PT, x, PB, rv ? ac : UC_DEAD);
    if (rv && dv.rv_pk > 0.0005f) {                  /* what rings now */
        float db = fm_clampf(20.0f * fm_log2f(dv.rv_pk) * 0.30103f + 12.0f, -60.0f, 0.0f);
        disc(PX + 4, PT + iround(-db / 60.0f * (float)(PB - PT)), 3, UC_TXT);
    }
    time_text(rt, b, &u);
    t[0] = 0;
    text_cat(t, "DECAY ");
    text_cat(t, b);
    text_cat(t, " ");
    text_cat(t, u);
    text_r(PX + PW, PT - 12, &FONT_T, t, rv ? UC_TXT : UC_DEAD);
    if (rv) text_c(PX + PW / 2, PB + 8, &FONT_T, "REVERB", UC_LBL);
    else panel_off(PX + PW / 2, PB + 8, "REVERB");
}

/* SQUASH: the three bands' meters: each one's level coming in, and an arrow to where its gain takes it (up: lifted,
 * down: pulled); the levels it pulls down above and lifts below, dashed */
static void draw_squash(uint16_t ac)
{
    static const char *const BAND[3] = {"LOW", "MID", "HIGH"};
    enum { TOP = 50, BOT = 136 };                    /* 0 dB .. -60 dB */
    int on = fx_live(8u, P.sqdepth, D_SQUASH);
    uint32_t b;
    char t[12];
    cv_text(10, 7, &FONT_XS, "LOUD BANDS PULLED DOWN,", UC_LBL);
    cv_text(10, 20, &FONT_XS, "QUIET ONES LIFTED UP", UC_LBL);
    text_c(34 + 34 + 14, BOT + 5, &FONT_T, "120", UC_DEAD);   /* (where the bands meet) */
    text_c(34 + 62 + 34 + 14, BOT + 5, &FONT_T, "2.5K", UC_DEAD);
    hdash(20, 220, TOP + iround(30.0f / 60.0f * (float)(BOT - TOP)), UC_GRID2);
    hdash(20, 220, TOP + iround(42.0f / 60.0f * (float)(BOT - TOP)), UC_GRID2);
    text_r(236, TOP + iround(30.0f / 60.0f * (float)(BOT - TOP)) - 10, &FONT_T, "DOWN", UC_LBL);
    text_r(236, TOP + iround(42.0f / 60.0f * (float)(BOT - TOP)) + 3, &FONT_T, "UP", UC_LBL);
    for (b = 0; b < 3u; b++) {
        int32_t x = 34 + (int32_t)b * 62, w = 34;
        float in = on ? fm_clampf(dv.sq_lv[b], -60.0f, 0.0f) : -60.0f;
        float gn = on ? dv.sq_gn[b] : 0.0f, out = fm_clampf(in + gn, -60.0f, 0.0f);
        int32_t yi = TOP + iround(-in / 60.0f * (float)(BOT - TOP)), yo = TOP + iround(-out / 60.0f * (float)(BOT - TOP));
        uint16_t col = gn >= 0.0f ? ac : UC_PULL;
        cv_rect(x, TOP, w, BOT - TOP, UC_GRID);
        cv_rect(x, yi, w, BOT - yi, blend(UC_SEC, UC_BG, 60));
        if (on && in > -59.0f) {
            int32_t ax = x + w / 2, d = yo < yi ? 1 : -1, k;
            cv_rect(ax - 1, yo < yi ? yo : yi, 3, (yo < yi ? yi - yo : yo - yi) + 1, col);
            for (k = 0; k < 5; k++) cv_rect(ax - k, yo + d * k, 2 * k + 1, 1, col);   /* the arrow's head */
            cv_rect(x, yo, w, 2, col);
            t[0] = gn >= 0.0f ? '+' : '-';
            int_text(iround(fm_fabsf(gn)), t + 1);
            text_c(x + w / 2, TOP - 13, &FONT_XS, t, col);
        }
        text_c(x + w / 2, BOT + 5, &FONT_T, BAND[b], UC_LBL);
    }
    if (!on) panel_off(120, 82, "DEPTH");
}

/* OUT: LOW CUT and TILT together, the part SUB MONO centres shaded, LEVEL and the peak going out */
static void draw_out(uint16_t ac)
{
    const int32_t top = 52, bot = 136, mid = (top + bot) / 2;   /* +12 .. -12 dB */
    int32_t x, px = 0, py = 0;
    char t[32], b[12];
    const char *u;
    cv_text(10, 7, &FONT_XS, "AFTER IT ALL:", UC_LBL);
    cv_text(10, 20, &FONT_XS, "LOW CUT, TILT, SUB MONO", UC_LBL);
    if (P.submono) {
        float f = dsp_submono_hz(P.submono);
        int32_t xm = clamp(x_of_f(f), 10, 229);
        cv_rect(10, top, xm - 10, bot - top, blend(UC_LAV, UC_BG, 28));
        hz_text(f, b, &u);
        t[0] = 0;
        text_cat(t, "MONO BELOW ");
        text_cat(t, b);
        text_cat(t, " ");
        text_cat(t, u);
        cv_text(12, top - 11, &FONT_T, t, UC_LAV);
    }
    cv_rect(10, mid, 220, 1, UC_GRID2);
    cv_rect(x_of_f(100.0f), top, 1, bot - top, UC_GRID);
    cv_rect(x_of_f(1000.0f), top, 1, bot - top, UC_GRID);
    cv_rect(x_of_f(10000.0f), top, 1, bot - top, UC_GRID);
    text_c(x_of_f(100.0f), bot + 4, &FONT_T, "100", UC_LBL);
    text_c(x_of_f(1000.0f), bot + 4, &FONT_T, "1K", UC_LBL);
    text_c(x_of_f(10000.0f), bot + 4, &FONT_T, "10K", UC_LBL);
    for (x = 10; x < 230; x++) {
        float m = dsp_eq_mag(fx_of(x)), db = fm_clampf(20.0f * fm_log2f(fm_maxf(m, 1e-4f)) * 0.30103f, -12.0f, 12.0f);
        int32_t y = mid - iround(db / 12.0f * (float)(bot - mid));
        cv_rect(x, y < mid ? y : mid, 1, (y < mid ? mid - y : y - mid) + 1, blend(ac, UC_BG, 38));
        if (x > 10) {
            cv_line(px, py, x, y, ac);
            cv_line(px, py + 1, x, y + 1, ac);
        }
        px = x;
        py = y;
    }
    t[0] = 0;
    text_cat(t, "PEAK OUT ");
    if (dv.peak > 0.00001f) {
        fix_text(20.0f * fm_log2f(dv.peak) * 0.30103f, 1, b);
        text_cat(t, b);
        text_cat(t, " DB");
    } else text_cat(t, "-");
    text_r(230, 7, &FONT_XS, t, UC_LBL);
}

#include "move_ui.c"

static int animated(void)                 /* the pages that move with the sound */
{
    return ui.page == PG_PERFORM || ui.page == PG_TUNE || ui.page == PG_FILTER || ui.page == PG_SETUP ||
           ui.page == PG_CPU || ui.page == PG_SHAPER || (ui.page >= PG_COLOUR && ui.page <= PG_OUT) ||
           (ui.page == PG_AMP && dv.stage != ST_IDLE) || ui.page == PG_VOICE || page_g(ui.page) >= 0 ||
           page_mod(ui.page) ||
           (ui.page == PG_OSCA && (dv.moved & (1u << D_WARP | 1u << D_WARP_A))) ||   /* (a WARP the matrix moves) */
           (ui.page == PG_OSCB && (dv.moved & (1u << D_WARP | 1u << D_WARP_B)));
}

static void draw_main(void)
{
    uint16_t ac = accent();
    cv_begin(240, MAIN_H, UC_BG);
    switch (ui.page) {
    case PG_PERFORM: draw_perform(ac); break;
    case PG_FILTER: draw_filter(ac); break;
    case PG_OSCA: draw_osc(ac, 0); break;
    case PG_OSCB: draw_osc(ac, 1); break;
    case PG_TUNE: draw_tune(ac); break;
    case PG_MIX: draw_mix(ac); break;
    case PG_SHAPER: draw_shaper(ac); break;
    case PG_AMP: draw_amp(ac); break;
    case PG_VOICE: draw_voice(ac); break;
    case PG_SETUP: draw_setup(ac); break;
    case PG_CPU: draw_cpu(ac); break;
    case PG_COLOUR: draw_colour(ac); break;
    case PG_SPACE: draw_space(ac); break;
    case PG_SQUASH: draw_squash(ac); break;
    case PG_OUT: draw_out(ac); break;
    default: move_draw(); break;
    }
    cv_blit(0, MAIN_Y);
    ui.main_at = plat_ms();
}

void app_init(void)
{
    uint32_t k;
    dsp_init();
    session_load();
    two_cores = ses.cores == 2u && plat_cpu2_set(1) == 0;   /* the second core: half the voices and the right
                                                            * channel (else one) */
    dsp_cores(two_cores);
    P = *stored(ses.slot);
    for (k = 0; k < NKEYS; k++) ui.key_note[k] = -1;
}

void app_ui_init(void)
{
    touch_on(1);                             /* velocity from the keys */
    lcd_fill(0, 0, 240, 240, UC_BG);
    ui.r_head = ui.r_main = ui.r_foot = 1;
}

/* CORES turned to 1: the second core off now (until the next start, or for good once saved); turned back to 2, it
 * starts at the next start (it can only start then) */
static void cores_poll(void)
{
    static uint8_t was = 0;
    if (!was) was = ses.cores;
    if (ses.cores == was) return;
    was = ses.cores;
    if (ses.cores == 1u) {
        if (two_cores && plat_cpu2_on()) {
            dsp_cores(0);                /* (the render first: it stops handing jobs over) */
            plat_cpu2_set(0);
        }
        app_say("ONE CORE", "");
    } else if (!(two_cores && plat_cpu2_on())) {
        app_say("TWO CORES", "AT THE NEXT START");
    }
}

/* PRESS from the keys: the sounding note's key, while it is down (F3 to C5 sense it); PRESSURE's sensitivity */
static void press_poll(void)
{
    static int8_t set = 99;
    uint32_t k, p = 0;
    if (ses.press != set) {
        touch_sens(ses.press);
        set = ses.press;
    }
    for (k = 0; k < NKEYS; k++)
        if (ui.key_note[k] >= 0 && ui.key_note[k] == dv.held) p = touch_pressure(k);
    key_press = (uint8_t)p;
}

void app_frame(void)
{
    uint32_t now = plat_ms(), i, lit = 0, sig;
    input();
    press_poll();
    cores_poll();
    speak();
    save_hold(now);
    for (i = 0; i < 4u; i++)                 /* a footer cell's light goes out */
        if (ui.turned_at[i] && now - ui.turned_at[i] < 700u) lit |= 1u << i;
    if (ui.algo_at && now - ui.algo_at < 700u) lit |= 16u;
    if (lit != ui.foot_lit) {
        if ((lit ^ ui.foot_lit) & 16u) ui.r_main = 1;
        ui.foot_lit = lit;
        ui.r_foot = 1;
    }
    sig = (uint32_t)patch_dirty() | (now < ui.msg_until) << 1 | (uint32_t)ses.slot << 2;   /* the header's state */
    if (sig != ui.head_sig) {
        ui.head_sig = sig;
        ui.r_head = 1;
    }
    lights();
    if (ui.r_head) { ui.r_head = 0; draw_header(); }
    if (ui.r_main || (animated() && now - ui.main_at >= (ui.page == PG_SETUP || ui.page == PG_CPU ? 250u : 33u))) {
        ui.r_main = 0;
        draw_main();
    }
    if (ui.r_foot) { ui.r_foot = 0; draw_footer(); }
}

#ifdef PLAT_HOST
/* the simulator's own commands: "overload N" does what the base does after N blocks over 90 % (the guard's tests) */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    int n = 0;
    (void)b;
    (void)c;
    (void)d;
    if (strcmp(cmd, "overload")) return 0;
    while (*a >= '0' && *a <= '9') n = n * 10 + (*a++ - '0');
    while (n-- > 0) app_overload();
    return 1;
}

int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "patch")) *got = (int32_t)place_of(ses.slot);   /* its place in PRESETS */
    else if (!strcmp(what, "cores")) *got = two_cores && plat_cpu2_on() ? 2 : 1;   /* the cores rendering */
    else if (!strcmp(what, "note")) *got = dv.held;
    else if (!strcmp(what, "dirty")) *got = dirty();
    else if (!strcmp(what, "oct")) *got = ses.oct;
    else if (!strcmp(what, "riff")) *got = riff_want;
    else if (!strcmp(what, "cutoff")) *got = P.cutoff;
    else if (!strcmp(what, "beat")) *got = P.beat;
    else if (!strcmp(what, "beat_mode")) *got = P.beat_mode;
    else if (!strcmp(what, "ftype")) *got = P.ftype;
    else if (!strcmp(what, "morph")) *got = P.morph;
    else if (!strcmp(what, "wave_a")) *got = P.wave[0];
    else if (!strcmp(what, "wave_b")) *got = P.wave[1];
    else if (!strcmp(what, "voices_a")) *got = P.voices[0];
    else if (!strcmp(what, "warp_a")) *got = P.warp[0];
    else if (!strcmp(what, "warp_b")) *got = P.warp[1];
    else if (!strcmp(what, "wamt_a")) *got = P.wamt[0];
    else if (!strcmp(what, "wamt_b")) *got = P.wamt[1];
    else if (!strcmp(what, "shaper")) *got = P.shaper;
    else if (!strcmp(what, "drive")) *got = P.drive;
    else if (!strcmp(what, "shape")) *got = P.shape;
    else if (!strcmp(what, "shmix")) *got = 100 - P.shdry;   /* SHAPER MIX */
    else if (!strcmp(what, "place")) *got = P.place;
    else if (!strcmp(what, "shin")) *got = iround(dsp_shaper_in() * 1000.0f);   /* the peak into it, x 1000 */
    else if (!strcmp(what, "dirt")) *got = P.dirt;
    else if (!strcmp(what, "dtype")) *got = P.dtype;
    else if (!strcmp(what, "tone")) *got = P.tone;
    else if (!strcmp(what, "phaser")) *got = P.phaser;
    else if (!strcmp(what, "phrate")) *got = P.phrate;
    else if (!strcmp(what, "chorus")) *got = P.chorus;
    else if (!strcmp(what, "cmode")) *got = P.cmode;
    else if (!strcmp(what, "crate")) *got = P.crate;
    else if (!strcmp(what, "reverb")) *got = P.reverb;
    else if (!strcmp(what, "size")) *got = P.size;
    else if (!strcmp(what, "sqdepth")) *got = P.sqdepth;
    else if (!strcmp(what, "sqtime")) *got = P.sqtime;
    else if (!strcmp(what, "squp")) *got = 100 - P.squp;   /* UP */
    else if (!strcmp(what, "sqdown")) *got = 100 - P.sqdown;   /* DOWN */
    else if (!strcmp(what, "lowcut")) *got = P.lowcut;
    else if (!strcmp(what, "submono")) *got = P.submono;
    else if (!strcmp(what, "tilt")) *got = P.tilt;
    else if (!strcmp(what, "level")) *got = P.level;
    else if (!strcmp(what, "fx")) *got = (int)dv.fx;   /* the effects in: 1 DIRT .. 128 REVERB */
    else if (!strcmp(what, "mode")) *got = P.mode;
    else if (!strcmp(what, "glide")) *got = P.glide;
    else if (!strcmp(what, "chan")) *got = ses.chan;
    else if (!strcmp(what, "bpm")) *got = ses.bpm;
    else if (!strcmp(what, "tune")) *got = ses.tune;
    else if (!strcmp(what, "sub_clean")) *got = P.sub_clean;
    else if (!strcmp(what, "stage")) *got = (int)dv.stage;
    else if (!strcmp(what, "uni")) *got = (int)dv.uni_cap;
    else if (!strcmp(what, "peak")) *got = iround(dv.peak * 1000.0f);   /* the last block's, x 1000 */
    else if (!strcmp(what, "pitch")) *got = iround(dv.note * 100.0f);  /* the voice's pitch, MIDI x 100 */
    else return move_expect(what, got);
    return 1;
}
#endif
