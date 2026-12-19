/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW: the voice engine (dsp.h). Compiled apart at -O2 (fm1.toml o2).
 *
 * The voice runs at 88.2 kHz in steps of 16 samples (8 at the output, 5.5 kHz): each step the pitch, the
 * oscillators' increments and tables and the filter's coefficients are worked out again, then 16 samples are made
 * and the half-band filter brings them down to 8. The amp, a CLEAN sub, the scope and the output run at 44.1 kHz.
 *
 * Oscillators read band-limited tables, a set of levels per wave, built at the start from their Fourier series.
 * Level L serves fundamentals up to 40 Hz * 2^L. Running at 88.2 kHz, a harmonic may go up to 60 kHz: what lies past
 * 44.1 kHz folds back above 28 kHz, where the half-band filter takes it out, so every level keeps its full top
 * octave and the sound never dulls just above a level's edge. */
#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "dsp.h"

#define FS DSP_FS
#define FS2 (2.0f * DSP_FS)
#define SB 8u                            /* output frames a control step */
#if defined(__clang__)                   /* a loop kept rolled: one copy of its body in the RAM code */
#define ROLLED _Pragma("clang loop unroll(disable)")
#else
#define ROLLED
#endif
#define NLEV 9u
/* each level's table: 2^TBITS points of 16 bits, THARM harmonics at most. Linear interpolation makes images of the
 * harmonics around multiples of the table's own rate (its points times the note); a table many points long for its
 * harmonics keeps them 80 dB down (the worst over the keyboard, measured), which 16-bit points make affordable: 96 KB */
#ifndef DSP_TBITS
#define DSP_TBITS {11, 11, 11, 10, 10, 9, 9, 8, 7}
#define DSP_THARM {819, 409, 204, 102, 51, 25, 12, 6, 1}
#define TAB_PTS (2048u * 3u + 1024u * 2u + 512u * 2u + 256u + 128u + NLEV)
#endif
#define TAB_ONE 32767.0f                 /* a table's full scale: each level fills it (fewer harmonics can peak higher) */
#define OUT_G 1.3f                       /* the voice's level into the output stage: ORIGIN peaks near -4.5 dBFS */

patch_t P __attribute__((aligned(4)));   /* (aligned: the render compares it a word at a time) */
volatile dsp_view_t dv;
float dsp_scope[DSP_SCOPE] PLAT_POOL;

/* -------------------------------------------------------------------------------------------- tables --- */
static int16_t tabmem[W_N * TAB_PTS] PLAT_POOL;
static const int16_t *tab[W_N][NLEV];
static float tsc[W_N][NLEV];             /* a level's points to the wave's own scale (its level 0 peaking at 1) */
static const uint8_t TBITS[NLEV] = DSP_TBITS;
static const uint16_t THARM[NLEV] = DSP_THARM;
static const float TTOP[NLEV] = {40.0f, 80.0f, 160.0f, 320.0f, 640.0f, 1280.0f, 2560.0f, 5120.0f, 3.0e38f};

/* harmonic k's sine and cosine weights */
static void harmonic(uint32_t w, uint32_t k, float *bs, float *bc)
{
    float saw = ((k & 1u) ? 1.0f : -1.0f) / (float)k;
    *bs = 0.0f;
    *bc = 0.0f;
    switch (w) {
    case W_SAW: *bs = saw; break;
    case W_SQUARE: if (k & 1u) *bs = 1.0f / (float)k; break;
    case W_TRI: if (k & 1u) *bs = ((((k - 1u) / 2u) & 1u) ? -1.0f : 1.0f) / (float)(k * k); break;
    case W_SINE: if (k == 1u) *bs = 1.0f; break;
    default: {                           /* PULSE, a quarter wide: a saw less itself a quarter of a cycle later */
        float a = FM_TWO_PI * 0.25f * (float)k;
        *bs = saw * (1.0f - fm_cosf(a));
        *bc = saw * fm_sinf(a);
        if (fm_fabsf(*bs) < 1e-6f) *bs = 0.0f;
        if (fm_fabsf(*bc) < 1e-6f) *bc = 0.0f;
    }
    }
}

static void tables_build(void)
{
    float *sn = dsp_scope, *acc = dsp_scope + 2048;   /* the scope's ring lends room: a sine of 2048 points, a table */
    int16_t *m = tabmem;
    uint32_t w, L, n, k, pass;
    for (n = 0; n < 2048u; n++) sn[n] = fm_sinf(FM_TWO_PI * (float)n / 2048.0f);
    for (w = 0; w < W_N; w++) {
        float peak0 = 1.0f;
        for (pass = 0; pass < 2u; pass++)    /* level 0 alone first, for the wave's scale; then every level */
            for (L = 0; L < (pass ? NLEV : 1u); L++) {
                uint32_t N = 1u << TBITS[L], stride = 2048u / N;
                float peak = 0.0f, sc;
                for (n = 0; n < N; n++) acc[n] = 0.0f;
                for (k = 1; k <= THARM[L] && k < N / 2u; k++) {
                    float bs, bc;
                    uint32_t i = 0, step = (k * stride) & 2047u;
                    harmonic(w, k, &bs, &bc);
                    if (bs == 0.0f && bc == 0.0f) continue;
                    for (n = 0; n < N; n++) {
                        acc[n] += bs * sn[i] + bc * sn[(i + 512u) & 2047u];
                        i = (i + step) & 2047u;
                    }
                }
                for (n = 0; n < N; n++) peak = fm_maxf(peak, fm_fabsf(acc[n]));
                if (peak <= 0.0f) peak = 1.0f;
                if (!pass) {
                    peak0 = peak;
                    continue;
                }
                tab[w][L] = m;
                tsc[w][L] = peak / peak0 / TAB_ONE;
                sc = TAB_ONE / peak;
                for (n = 0; n < N; n++) {
                    float x = acc[n] * sc;
                    m[n] = (int16_t)(int32_t)(x + (x >= 0.0f ? 0.5f : -0.5f));
                }
                m[N] = m[0];                 /* the guard point for interpolation */
                m += N + 1u;
            }
    }
    for (n = 0; n < DSP_SCOPE; n++) dsp_scope[n] = 0.0f;
}

static inline __attribute__((always_inline)) uint32_t level_for(float hz)   /* (RAM render and flash both) */
{
    uint32_t L = 0;
    while (L < NLEV - 1u && hz > TTOP[L]) L++;
    return L;
}

const int16_t *dsp_table(uint32_t wave, float hz, uint32_t *len, float *scale)
{
    uint32_t L = level_for(hz);
    if (wave >= W_N) wave = W_SAW;
    *len = 1u << TBITS[L];
    *scale = tsc[wave][L];
    return tab[wave][L];
}

/* a table read at phase ph (its top bits the point, the rest the fraction), in its own points */
static inline __attribute__((always_inline)) float lookup(const int16_t *t, uint32_t sh, uint32_t ph)
{
    uint32_t i = ph >> sh;
    float f = (float)((ph << (32u - sh)) >> 9) * (1.0f / 8388608.0f);
    float a = (float)t[i];
    return a + ((float)t[i + 1u] - a) * f;
}

/* ------------------------------------------------------------------------------------------------ laws --- */
/* the knobs' laws from a position 0..1 (a knob moved by the matrix is between its steps): inline, for the render */
static inline float beat_cents_x(float x) { return 30.0f * fm_powf(x + 1e-9f, 1.6f); }
static inline float detune_cents_x(float x) { return 40.0f * fm_powf(x + 1e-9f, 1.8f); }
static inline float res_k_x(float x) { return 4.0f * fm_powf(x + 1e-9f, 1.3f); }
static inline float res_q_x(float x) { return 0.5f * fm_exp2f(x * 5.321928f); }

float dsp_beat_cents(uint32_t beat) { return beat_cents_x((float)beat / 100.0f); }
float dsp_beat_fixed_hz(uint32_t beat) { float x = (float)beat / 100.0f; return 6.0f * x * x; }
float dsp_cutoff_law(uint32_t cutoff) { return 20.0f * fm_exp2f((float)cutoff / 100.0f * 9.9657843f); }
float dsp_time_law(uint32_t v, int attack)   /* x 10000 over the range: 0.5 ms .. 5 s (attack), 1 ms .. 10 s */
{
    return (attack ? 0.0005f : 0.001f) * fm_exp2f((float)v / 100.0f * 13.287712f);
}
float dsp_glide_law(uint32_t v) { float x = (float)v / 100.0f; return 2.0f * x * x; }
float dsp_detune_cents(uint32_t d) { return detune_cents_x((float)d / 100.0f); }
float dsp_res_k(uint32_t res) { return res_k_x((float)res / 100.0f); }
float dsp_res_q(uint32_t res) { return res_q_x((float)res / 100.0f); }   /* Q 0.5 .. 20 */

/* ------------------------------------------------------------------------------------------- the voice --- */
typedef struct {
    uint32_t ph[DSP_NUNI];
    uint32_t sph[DSP_NUNI], mph[DSP_NUNI];   /* WARP's: SYNC's slave, and FM and RM's copy of the other oscillator */
    float ratio[DSP_NUNI], gl[DSP_NUNI], gr[DSP_NUNI];   /* the layout: each voice's detune and stereo place */
    float pos[DSP_NUNI], gn[DSP_NUNI];   /* and what they come from: its place -1..1, its level (BLEND, normed) */
    uint32_t n, key;                     /* voices; the layout's knobs as last worked out */
    float rmax;                          /* the highest detune ratio (the table level follows it) */
} osc_t;
static osc_t osc[2];

static int32_t stk[16];                  /* the notes held, the last on top */
static uint32_t nst;
static uint8_t key_down[128], sus_on;
static int gate;                         /* a note is held (or sustained) */
static float note_cur = 48.0f, note_tgt = 48.0f, bend_st, tune_ct;
static int have_note, glide_on;
static float vel_g = 1.0f, vel_t = 1.0f, env;   /* VELOCITY's level, gliding to its target; the AMP envelope */
static uint32_t stage = ST_IDLE;
static uint32_t sub_ph, rnd_s = 0x1234567u;
static float ph0, beat_ph;
static uint32_t uni_cap = DSP_NUNI, last_ftype = F_LP24;
static uint32_t scope_w;

static inline __attribute__((always_inline)) uint32_t rnd(void)   /* (in the RAM render and the flash both) */
{
    rnd_s ^= rnd_s << 13;
    rnd_s ^= rnd_s >> 17;
    rnd_s ^= rnd_s << 5;
    return rnd_s;
}

/* ---------------------------------------------------------------------------------- the movement --- */
/* the shapes the render plays: the patch's, copied each block (YOURS, or the stock shape playing), unless the UI is
 * in the middle of changing one; S&H and DRIFT keep the levels they rolled */
volatile uint8_t dsp_shape_busy;
static shape_t play[G_N];
static uint8_t play_stock[G_N] = {0xFF, 0xFF, 0xFF, 0xFF};   /* the random stock shape a play copy holds */
typedef struct {
    float x, fade;                       /* where along the shape (0 .. SHP_T1); an LFO's FADE, 0..1 */
    uint32_t seg;                        /* the segment it was in */
    uint8_t run;                         /* moving: an ENV until it ends, an LFO always but ONCE's after its cycle */
} gen_t;
static gen_t gen[G_N];
static float note_vel = 1.0f, press_t, press_v, wheel_t, wheel_v, bpm_v = 172.0f;
static float src_v[SRC_N], mod_v[D_N], rate_mul[2] = {1.0f, 1.0f};
typedef struct { uint8_t d, s; float depth; } route_t;
static route_t routes[D_N * SRC_N];      /* the matrix's knobs that are not 0, from live destinations */
static uint32_t nroutes, dmask, src_need;   /* src_need: bit g, a route takes shape g's level */
static float out_gl = 1.0f, out_gr = 1.0f;   /* LEVEL and PAN's gains at the last step's end */
#define DM(d) (1u << (d))

/* S&H and DRIFT: new levels (a cycle, or a note, starts) */
static inline __attribute__((always_inline)) void shape_roll(uint32_t g)   /* (in the RAM render and gens_note: the
                                                                         * device's flatten does not inline a function
                                                                         * called from more than one place) */
{
    shape_t *s = &play[g];
    uint32_t k, n = s->n, span = G_IS_LFO(g) ? 201u : 101u;
    int32_t lo = G_IS_LFO(g) ? -100 : 0;
    if (s->stock == STK_SH) {
        for (k = 0; k + 1u < n; k += 2u) {
            int8_t v = (int8_t)(lo + (int32_t)(((rnd() >> 16) * span) >> 16));
            s->p[k].lv = v;
            s->p[k + 1u].lv = v;
        }
    } else if (s->stock == STK_DRIFT) {
        s->p[0].lv = s->p[n - 1u].lv;    /* on from where the last cycle ended: no jump */
        for (k = 2; k < n; k += 2u) s->p[k].lv = (int8_t)(lo + (int32_t)(((rnd() >> 16) * span) >> 16));
        for (k = 1; k + 1u < n; k += 2u) s->p[k].lv = (int8_t)(((int32_t)s->p[k - 1u].lv + s->p[k + 1u].lv) / 2);
    }
}

/* a note starts (legato: one was already held). An ENV starts again for NOTE and LOOP, for LEGATO only from no
 * note held; an LFO starts its cycle at PHASE for NOTE and ONCE, FREE runs on; FADE starts over from no note */
static void gens_note(int legato)
{
    uint32_t g;
    for (g = 0; g < G_N; g++) {
        shape_t *s = &play[g];
        gen_t *q = &gen[g];
        if (!G_IS_LFO(g)) {
            if (s->trig == TR_LEGATO && legato) continue;
            q->x = 0.0f;
            q->seg = 0;
            q->run = 1;
            if (STOCK_RANDOM(s->stock)) shape_roll(g);
        } else {
            if (!legato && s->hold) q->fade = 0.0f;
            if (s->trig == TR_FREE) continue;
            q->x = (float)s->amt * 0.01f * (float)SHP_T1;
            q->seg = 0;
            q->run = 1;
        }
    }
}

static void phases_start(void)           /* a note from silence: the unison's phases as PHASE says */
{
    uint32_t o, v;
    if (P.phase == PH_FREE) return;
    for (o = 0; o < 2u; o++)
        for (v = 0; v < DSP_NUNI; v++)
            osc[o].ph[v] = P.phase == PH_RESET ? v * 0x9E3779B9u + o * 0x40000000u : rnd();
    for (o = 0; o < 2u; o++)             /* (WARP's phases from these: no more random numbers drawn) */
        for (v = 0; v < DSP_NUNI; v++) {
            osc[o].sph[v] = osc[o].ph[v];
            osc[o].mph[v] = osc[o ^ 1u].ph[v];
        }
}

/* a note starts, or the voice moves to one (legato: a note was already held). MONO starts the AMP envelope again
 * every time and glides whenever GLIDE is up; LEGATO starts it only from no note held, and glides only between
 * notes that overlap */
static void start_note(int32_t n, int legato)
{
    int glide = P.glide && have_note && (legato || P.mode == VM_MONO);
    note_tgt = (float)n;
    if (!glide) note_cur = note_tgt;
    have_note = 1;
    glide_on = glide;
    gens_note(legato);
    if (!legato || P.mode == VM_MONO) {
        if (stage == ST_IDLE) {
            phases_start();
            sub_ph = 0;
        }
        stage = ST_A;                    /* the attack from where the amp is: no click */
    }
    gate = 1;
}

void dsp_note_on(int32_t note, int32_t vel)
{
    uint32_t i, j;
    int legato = gate;
    if (note < 0 || note > 127) return;
    key_down[note] = 1;
    for (i = j = 0; i < nst; i++) if (stk[i] != note) stk[j++] = stk[i];
    nst = j;
    if (nst >= 16u) { for (i = 1; i < 16u; i++) stk[i - 1u] = stk[i]; nst = 15u; }
    stk[nst++] = note;
    note_vel = (float)vel / 127.0f;       /* (VEL, the matrix's) */
    if (!legato || P.mode == VM_MONO) {   /* a new velocity glides while the voice sounds (a jump in level clicks) */
        vel_t = 1.0f - (float)P.velo / 100.0f * (1.0f - (float)vel / 127.0f);
        if (stage == ST_IDLE) vel_g = vel_t;
    }
    start_note(note, legato);
}

static void stack_drop(int32_t note)
{
    uint32_t i, j;
    for (i = j = 0; i < nst; i++) if (stk[i] != note) stk[j++] = stk[i];
    nst = j;
}

static void after_release(void)
{
    if (nst) start_note(stk[nst - 1u], 1);   /* back to the note still held */
    else { gate = 0; if (stage != ST_IDLE) stage = ST_R; }
}

void dsp_note_off(int32_t note)
{
    int top;
    if (note < 0 || note > 127) return;
    key_down[note] = 0;
    if (sus_on) return;
    top = nst && stk[nst - 1u] == note;
    stack_drop(note);
    if (top) after_release();
}

void dsp_sustain(int on)
{
    uint32_t i;
    int32_t top = nst ? stk[nst - 1u] : -1;
    sus_on = (uint8_t)(on != 0);
    if (sus_on) return;
    for (i = 0; i < 128u; i++) if (!key_down[i]) stack_drop((int32_t)i);
    if (!nst || stk[nst - 1u] != top) after_release();
}

void dsp_all_off(void)
{
    uint32_t i;
    for (i = 0; i < 128u; i++) key_down[i] = 0;
    nst = 0;
    sus_on = 0;
    gate = 0;
    if (stage != ST_IDLE) stage = ST_R;
}

void dsp_bend(float amount) { bend_st = fm_clampf(amount, -1.0f, 1.0f); }
void dsp_tune(float cents) { tune_ct = cents; }
void dsp_shed(void) { if (uni_cap > 2u) uni_cap--; }
void dsp_unshed(void) { uni_cap = DSP_NUNI; }   /* (the layouts see the cap in their key: worked out again) */
void dsp_unshed_one(void) { if (uni_cap < DSP_NUNI) uni_cap++; }

void dsp_panic(void)
{
    dsp_all_off();
    stage = ST_IDLE;
    env = 0.0f;
}

/* ------------------------------------------------------------------------------------------- filters --- */
typedef struct { float s[4]; } lad_t;
typedef struct { float ic1, ic2; } svf_t;
typedef struct { uint32_t i, k; } comb_t;   /* COMB: where its open and closed tubes take their next samples */
typedef struct { float lp[3], bp[3]; } fmt_t;   /* FORMANT: its three peaks' states */
static lad_t lad[2];
static svf_t svf[2];
static comb_t comb[2];
static fmt_t fmt[2];
static float f_lc = 9.0f;                /* the cutoff, log2 Hz, smoothed */
/* COMB's two delay lines, a channel's (in the pool): the open tube's period D up to COMB_DMAX samples (40 Hz at
 * 88.2 kHz), the closed tube's D / 2; each 512 samples longer than its taps reach, so a second core's job done wrong
 * (even twice over) writes only where nothing is read before it is written again: its index put back is enough */
#define COMB_DMAX 2205.0f
#define COMB_N (2208u + 512u)
#define COMB_H (1104u + 512u)
static float comb_buf[2][COMB_N + COMB_H] PLAT_POOL;
/* a step's coefficients (filter_step makes them; the two channels read them, perhaps on two cores): the ladder's
 * G, G^2, G^3, G^4, 1/(1+g), 1/(1+kG^4), k, 1+k/2; the SVF's a1, a2, a3, k; COMB's period D, feedback g and its two
 * tubes' levels; FORMANT's three peaks' f (2 sin(pi F / fs)), their 1/Q and their gains */
enum { C_G, C_G2, C_G3, C_G4, C_G1I, C_INV, C_K, C_MK, C_N = 8 };
enum { C_A1, C_A2, C_A3, C_SK };
enum { C_CD, C_CG, C_CO, C_CC };
enum { C_F1, C_F2, C_F3, C_FQ, C_FG1, C_FG2, C_FG3 };

/* tanh, cheaply: its [5/4] Pade approximant, level from +-3.46 (within 0.1 % of tanh everywhere, -60 dB: no exp,
 * one divide). The ladder's input stage and SOFT */
static inline __attribute__((always_inline)) float tanh_r(float x)
{
    float z;
    x = x > 3.46f ? 3.46f : x < -3.46f ? -3.46f : x;
    z = x * x;
    return x * (945.0f + z * (105.0f + z)) / (945.0f + z * (420.0f + 15.0f * z));
}

/* LP24: Zavalishin's four-pole TPT ladder, the feedback solved for each sample, its input stage saturating */
static inline __attribute__((always_inline)) float ladder(lad_t *f, const float *c, float x)
{
    float S = (c[C_G3] * f->s[0] + c[C_G2] * f->s[1] + c[C_G] * f->s[2] + f->s[3]) * c[C_G1I];
    float y4 = (c[C_G4] * x + S) * c[C_INV], u = tanh_r(x - c[C_K] * y4), v, y;
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        v = (u - f->s[i]) * c[C_G];
        y = v + f->s[i];
        f->s[i] = y + v;
        u = y;
    }
    return u * c[C_MK];
}

/* LP12, BP, HP and NOTCH: Simper's state-variable filter */
static inline __attribute__((always_inline)) float svf_tick(svf_t *f, const float *c, float x, uint32_t type)
{
    float v3 = x - f->ic2, v1 = c[C_A1] * f->ic1 + c[C_A2] * v3, v2 = f->ic2 + c[C_A2] * f->ic1 + c[C_A3] * v3;
    f->ic1 = 2.0f * v1 - f->ic1;
    f->ic2 = 2.0f * v2 - f->ic2;
    if (type == F_LP12) return v2;
    if (type == F_BP) return c[C_SK] * v1;
    if (type == F_NOTCH) return x - c[C_SK] * v1;
    return x - c[C_SK] * v1 - v2;
}

/* COMB over a step: two tubes tuned to the comb's period D, MORPH between them. The open one, y = x + g y[n - D],
 * rings at every harmonic of 1/D; the closed one, half as long with its feedback turned over, y = x - g y[n - D/2],
 * rings at the odd ones (hollow, like a clarinet: a closed tube sounds an octave below an open one as long, so this
 * one's half the length to stay in tune). Each held at its peaks' level (1 - g); their taps read between samples
 * (linear: a little damping, as a tube has) */
static inline __attribute__((always_inline)) void comb_run(float *bf, comb_t *cb, const float *c, const float *x,
                                                           float *y)
{
    float d = c[C_CD], h = 0.5f * d, g = c[C_CG], lo = c[C_CO], lc = c[C_CC], *bh = bf + COMB_N;
    uint32_t d1 = (uint32_t)(int32_t)d, d2 = (uint32_t)(int32_t)h, wi = cb->i, wk = cb->k, j;
    float f1 = d - (float)(int32_t)d1, f2 = h - (float)(int32_t)d2;
    uint32_t p1 = wi >= d1 ? wi - d1 : wi + COMB_N - d1, p2 = wk >= d2 ? wk - d2 : wk + COMB_H - d2;
    for (j = 0; j < 16u; j++) {
        uint32_t q1 = p1 ? p1 - 1u : COMB_N - 1u, q2 = p2 ? p2 - 1u : COMB_H - 1u;
        float t1 = bf[p1] + (bf[q1] - bf[p1]) * f1, t2 = bh[p2] + (bh[q2] - bh[p2]) * f2;
        float yo = x[j] + g * t1, yc = x[j] - g * t2;
        bf[wi] = yo;
        bh[wk] = yc;
        y[j] = yo * lo + yc * lc;
        if (++wi == COMB_N) wi = 0u;
        if (++wk == COMB_H) wk = 0u;
        if (++p1 == COMB_N) p1 = 0u;
        if (++p2 == COMB_H) p2 = 0u;
    }
    cb->i = wi;
    cb->k = wk;
}

/* FORMANT over a step: three Chamberlin band-passes (cheap, and steady as they glide), summed */
static inline __attribute__((always_inline)) void formant_run(fmt_t *fm, const float *c, const float *x, float *y)
{
    float f1 = c[C_F1], f2 = c[C_F2], f3 = c[C_F3], q = c[C_FQ], g1 = c[C_FG1], g2 = c[C_FG2], g3 = c[C_FG3];
    float l1 = fm->lp[0], l2 = fm->lp[1], l3 = fm->lp[2], b1 = fm->bp[0], b2 = fm->bp[1], b3 = fm->bp[2], h;
    uint32_t j;
    for (j = 0; j < 16u; j++) {
        float xx = x[j];
        l1 += f1 * b1;
        h = xx - l1 - q * b1;
        b1 += f1 * h;
        l2 += f2 * b2;
        h = xx - l2 - q * b2;
        b2 += f2 * h;
        l3 += f3 * b3;
        h = xx - l3 - q * b3;
        b3 += f3 * h;
        y[j] = g1 * b1 + g2 * b2 + g3 * b3;
    }
    fm->lp[0] = l1;
    fm->lp[1] = l2;
    fm->lp[2] = l3;
    fm->bp[0] = b1;
    fm->bp[1] = b2;
    fm->bp[2] = b3;
}

/* -------------------------------------------------------------------------------------------- shaper --- */
/* The shaper bends the sound through a curve, a step (16 samples) at a time at 88.2 kHz: twice the output's rate, so
 * what the curve adds between 22 and 62 kHz is taken out by the half-band instead of folding back. It runs before the
 * filter or after it (PLACE). DRIVE's gain g (1 + 19 d^2, SOFT's since 0.1) pushes the sound into the curve; the
 * curves are drawn around SH_R, near the oscillators' peaks (SOFT keeps 0.5 at 0.5). SHAPE is s, 0..1:
 *   SOFT     (tanh(g x + s) - tanh s) k        k keeps the swing between +-R at +-R (with s 0: R / tanh(g R))
 *   HARD     (clamp(g x / R + s, -1, 1) - s) R n         n the same
 *   FOLD     R (sin(pi/2 (g x / R + s)) - sin(pi/2 s))   a sine folding back on itself as g rises
 *   TRIFOLD  R (tri(g x / R + s) - s)                    the same with straight lines: brighter, more metallic
 *   CHEBY    R (T(u) - T(0)), u = clamp(1.4 (1 + 3 d^2) x, -1, 1)   T between the Chebyshev polynomials T2 .. T7 by
 *            SHAPE; DRIVE 0 puts the oscillators' peaks near u = +-1 (where T gives its one harmonic of a sine), more
 *            pushes them past it into its flat ends
 *   RECT     tanh(g (x + s (|x| - x))) k          s of the bottom half turned up, then SOFT's curve
 *   ASYM     tanh(g (x + s x^2 / R)) k            bent, then SOFT's curve: even harmonics
 *   CRUSH    q round(x / q), held at SHAPE's rate  q from 12 bits (DRIVE 0) to 2 (DRIVE 100); SHAPE 0 not held
 * Each takes x = 0 to 0 (silence stays silent). Then SHAPER MIX (the shaped against the dry) and, where the curve can
 * leave DC (an offset, a rectifier, an even polynomial, a crusher), a two-pole high-pass at 10 Hz (DC_S) */
#define SH_R 0.5f
#define DC_R 0.99964387f                 /* the warps' DC filter's pole: (1 - 2 pi 5 / 88200), 5 Hz */
#define DC_S 0.99928763f                 /* the shaper's: two poles at 10 Hz (1 - 2 pi 10 / 88200), so that DC that
                                          * moves (an LFO on DRIVE through RECT) goes too: 5.7 Hz down 12 dB, 43.7 Hz
                                          * (F1) 0.4 */
#define SHF_A 33554432.0f                /* FOLD's and TRIFOLD's phase: a quarter cycle is 2^25, then << 5 */
#define SH_VM 62.0f                      /* (so |v| stays under 64 quarter cycles: 2^31 in that phase) */
#define SH_EPS 1e-3f                     /* ADAA: a step in v smaller than this takes the curve at the middle */
typedef struct {
    uint32_t alg, inc;                   /* 1 + SH_* (0: none, DRIVE at 0); CRUSH: its rate (2^32 every sample; 0
                                          * not held) */
    float a, b, c, k, mix;               /* the algorithm's numbers (shp_make); SHAPER MIX (1: all of it shaped) */
    float p[7], q[7];                    /* CHEBY: its polynomial's u .. u^7, times R; its integral's u^2 .. u^8 */
    float e0, e1;                        /* CHEBY: the polynomial at u = -1 and 1 (beyond them, where u is held) */
} shp_t;
typedef struct {                         /* a channel's: the DC filter after it, CRUSH's held sample and its rate's
                                          * phase; the block's peak in (the screen's) */
    float x1, y1, z1, h, pk;
    float v1, f1;                        /* ADAA: the last sample's v and the curve's integral there */
    uint32_t acc, dcon, aalg;            /* (aalg: the algorithm v1 and f1 are for, 0 none) */
} shs_t;
static shs_t shs[2];
static float sh_in_pk;                   /* the last block's peak into the shaper (the screen's) */

/* sin(pi/2 t) for |t| <= 1, within 7e-5 */
static inline __attribute__((always_inline)) float sin_q(float t)
{
    float z = t * t;
    return t * (1.57032107f + z * (-0.64211815f + z * 0.0718652496f));
}

/* FOLD and TRIFOLD: the triangle (-1 .. 1, rising through 0 at v = 0, a quarter cycle a unit) at v, |v| <= SH_VM, from a
 * phase's top bits (|i| by its bits: |i| - 1 below 0, a step of 2^-30 apart). off: 2^30 for the triangle at v, 2^31 at
 * v + 1; *fall: -1 where it falls, 0 where it rises */
static inline __attribute__((always_inline)) float tri_at(float v, uint32_t off, int32_t *fall)
{
    int32_t i = (int32_t)(((uint32_t)(int32_t)(v * SHF_A) << 5) + off);
    *fall = i >> 31;
    return (float)(i ^ (i >> 31)) * (1.0f / 1073741824.0f) - 1.0f;
}

/* The curves that fold or clip alias most (they make harmonics far above 44 kHz, which fold back): HARD, FOLD,
 * TRIFOLD and CHEBY take the curve's average between this sample's v and the last's, its integral's difference over theirs
 * (first-order antiderivative anti-aliasing); a step too small for that takes the curve at the middle. Each: the
 * curve f at v, and its integral F (one that is periodic for the folds) */
static inline __attribute__((always_inline)) float hard_f(float v) { return fm_clampf(v, -1.0f, 1.0f); }
static inline __attribute__((always_inline)) float hard_F(float v)
{
    float u = fm_fabsf(v);
    return u <= 1.0f ? 0.5f * v * v : u - 0.5f;
}
static inline __attribute__((always_inline)) float fold_f(float v)
{
    int32_t fl;
    return sin_q(tri_at(v, 0x40000000u, &fl));
}
static inline __attribute__((always_inline)) float fold_F(float v)   /* -(2 / pi) cos(pi/2 v) */
{
    int32_t fl;
    return -0.63661977f * sin_q(tri_at(v, 0x80000000u, &fl));
}
static inline __attribute__((always_inline)) float tri_f(float v)
{
    int32_t fl;
    return tri_at(v, 0x40000000u, &fl);
}
static inline __attribute__((always_inline)) float tri_F(float v)   /* (t^2 - 1) / 2 rising, (1 - t^2) / 2 falling */
{
    int32_t fl;
    float t = tri_at(v, 0x40000000u, &fl);
    return (t * t - 1.0f) * (fl ? -0.5f : 0.5f);
}

static inline __attribute__((always_inline)) float cheby_p(const float *p, float w)   /* at w = x a, held at +-1 */
{
    float u = fm_clampf(w, -1.0f, 1.0f);
    return u * (p[0] + u * (p[1] + u * (p[2] + u * (p[3] + u * (p[4] + u * (p[5] + u * p[6]))))));
}
static inline __attribute__((always_inline)) float cheby_q(const shp_t *s, float w)   /* its integral */
{
    const float *q = s->q;
    float u = fm_clampf(w, -1.0f, 1.0f);
    return u * u * (q[0] + u * (q[1] + u * (q[2] + u * (q[3] + u * (q[4] + u * (q[5] + u * q[6])))))) +
           (w - u) * (w > 0.0f ? s->e1 : s->e0);
}

/* CRUSH's steps: round(x / q) (from 8192 up: a truncation that rounds), times q */
static inline __attribute__((always_inline)) float crush_q(float x, float a, float k, float c)
{
    return (float)(int32_t)(x * a + 8192.5f) * k - c;
}

/* one sample through the curve (no SHAPER MIX, no DC out): the screen's */
static inline __attribute__((always_inline)) float shp_one(const shp_t *s, float x)
{
    switch (s->alg) {
    case 1u + SH_SOFT: return s->b == 0.0f ? tanh_r(x * s->a) * s->k : tanh_r(x * s->a + s->b) * s->k - s->c;
    case 1u + SH_HARD: return hard_f(x * s->a + s->b) * s->k - s->c;
    case 1u + SH_FOLD: return fold_f(fm_clampf(x * s->a + s->b, -SH_VM, SH_VM)) * s->k - s->c;
    case 1u + SH_TRIFOLD: return tri_f(fm_clampf(x * s->a + s->b, -SH_VM, SH_VM)) * s->k - s->c;
    case 1u + SH_CHEBY: return cheby_p(s->p, x * s->a);
    case 1u + SH_RECT: return tanh_r((x + s->b * (fm_fabsf(x) - x)) * s->a) * s->k;
    case 1u + SH_ASYM: return tanh_r((x + s->b * x * x) * s->a) * s->k;
    case 1u + SH_CRUSH: return crush_q(x, s->a, s->k, s->c);
    default: return x;
    }
}

/* the Chebyshev polynomials T2 .. T7: u^1 .. u^7 (their constants, T(0), left out) */
static const float CHEB[6][7] = {
    {0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {-3.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, -8.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f},
    {5.0f, 0.0f, -20.0f, 0.0f, 16.0f, 0.0f, 0.0f},
    {0.0f, 18.0f, 0.0f, -48.0f, 0.0f, 32.0f, 0.0f},
    {-7.0f, 0.0f, 56.0f, 0.0f, -112.0f, 0.0f, 64.0f}};

/* a step's numbers for algorithm alg: drive the gain g (0: the shaper off), dcomp SOFT's k with no offset
 * (R / tanh(g R)), dx DRIVE's place 0..1 (CRUSH's bits), sv SHAPE 0..1, mix SHAPER MIX 0..1 */
static inline __attribute__((always_inline)) void shp_make(uint32_t alg, float drive, float dcomp, float dx, float sv,
                                                           float mix, shp_t *s)
{
    uint32_t j;
    s->alg = drive > 0.0f ? 1u + alg : 0u;
    s->inc = 0u;
    s->a = drive;
    s->b = 0.0f;
    s->c = 0.0f;
    s->k = dcomp;
    s->mix = mix;
    for (j = 0; j < 7u; j++) s->p[j] = s->q[j] = 0.0f;
    s->e0 = s->e1 = 0.0f;
    if (!s->alg) return;
    switch (alg) {
    case SH_SOFT:
        if (sv > 0.0f) {                 /* (s 0: SOFT as it always was, to the bit) */
            float t1 = tanh_r(drive * SH_R + sv), t0 = tanh_r(sv - drive * SH_R);
            s->b = sv;
            s->k = 2.0f * SH_R / (t1 - t0);
            s->c = tanh_r(sv) * s->k;
        }
        break;
    case SH_HARD: {
        float n = 2.0f / (fm_clampf(drive + sv, -1.0f, 1.0f) - fm_clampf(sv - drive, -1.0f, 1.0f));
        s->a = drive * (1.0f / SH_R);
        s->b = sv;
        s->k = SH_R * n;
        s->c = sv * SH_R * n;
        break;
    }
    case SH_FOLD:
    case SH_TRIFOLD:
        s->a = drive * (1.0f / SH_R);
        s->b = sv;
        s->k = SH_R;
        s->c = SH_R * (alg == SH_FOLD ? sin_q(sv) : sv);
        break;
    case SH_CHEBY: {
        float n = 5.0f * sv, f;
        uint32_t lo = (uint32_t)(int32_t)n;
        if (lo > 4u) lo = 4u;
        f = n - (float)(int32_t)lo;      /* (int32_t: a signed conversion, the FPU's own) */
        for (j = 0; j < 7u; j++) {
            s->p[j] = SH_R * (CHEB[lo][j] + (CHEB[lo + 1u][j] - CHEB[lo][j]) * f);
            s->q[j] = s->p[j] / (float)(int32_t)(j + 2u);
        }
        s->e0 = cheby_p(s->p, -1.0f);
        s->e1 = cheby_p(s->p, 1.0f);
        s->a = 1.4f * (1.0f + 3.0f * dx * dx);
        s->b = 0.0f;
        s->k = 1.0f;
        break;
    }
    case SH_RECT:                        /* (louder as more is turned up: half the swing at all of it) */
        s->b = sv;
        s->k = dcomp * (1.0f + sv);
        break;
    case SH_ASYM: s->b = sv * (1.0f / SH_R); break;
    case SH_CRUSH: {
        float q = fm_exp2f(10.0f * dx - 11.0f);
        s->a = 1.0f / q;
        s->k = q;
        s->c = 8192.0f * q;
        if (sv > 0.0f)                   /* (the rate over 88.2 kHz, under 1, as 2^32 a sample) */
            s->inc = (uint32_t)(int32_t)(fm_minf(fm_exp2f(-7.5f * sv), 0.99999988f) * 2147483648.0f) << 1;
        break;
    }
    default: break;
    }
}

/* an ADAA curve over the step: v = x a + b (clamped to lim), the curve's average from the last v, times k, less c */
#define ADAA_RUN(fF, ff, lim)                                                                                       \
    do {                                                                                                          \
        float v0 = st->v1, f0 = st->f1;                                                                            \
        if (st->aalg != s->alg) {        /* (a curve that has just started: from where the sound is) */           \
            v0 = fm_clampf(x[0] * a + b, -(lim), (lim));                                                           \
            f0 = fF(v0);                                                                                           \
            st->aalg = s->alg;                                                                                     \
        }                                                                                                          \
        for (j = 0; j < 16u; j++) {                                                                                \
            float v = fm_clampf(x[j] * a + b, -(lim), (lim)), f1 = fF(v), dd = v - v0, y;                          \
            if (fm_fabsf(dd) > SH_EPS) y = (f1 - f0) / dd;                                                         \
            else y = ff(0.5f * (v + v0));                                                                          \
            v0 = v;                                                                                                \
            f0 = f1;                                                                                               \
            x[j] = y * k - c;                                                                                      \
        }                                                                                                          \
        st->v1 = v0;                                                                                               \
        st->f1 = f0;                                                                                               \
    } while (0)

/* the shaper over a step's 16 samples of x, in place: the curve, SHAPER MIX, the DC out. st: the channel's state */
static inline __attribute__((always_inline)) void shape_run(float *x, const shp_t *s, shs_t *st)
{
    float d[16], a = s->a, b = s->b, c = s->c, k = s->k, w = s->mix;
    uint32_t j, m = 0;
    fm_bits_t u;
    for (j = 0; j < 16u; j++) {          /* the peak in, for the screen (|x|'s bits order as |x| does) */
        u.f = x[j];
        if ((u.u & 0x7FFFFFFFu) > m) m = u.u & 0x7FFFFFFFu;
    }
    u.u = m;
    if (u.f > st->pk) st->pk = u.f;
    if (s->alg != 1u + SH_HARD && s->alg != 1u + SH_FOLD && s->alg != 1u + SH_TRIFOLD && s->alg != 1u + SH_CHEBY &&
        s->alg != 1u + SH_CRUSH)
        st->aalg = 0u;
    if (!s->alg) return;
    if (w < 1.0f)
        for (j = 0; j < 16u; j++) d[j] = x[j];
    switch (s->alg) {
    case 1u + SH_SOFT:
        if (b == 0.0f)                   /* (0.1's SOFT, to the bit) */
            for (j = 0; j < 16u; j++) x[j] = tanh_r(x[j] * a) * k;
        else
            for (j = 0; j < 16u; j++) x[j] = tanh_r(x[j] * a + b) * k - c;
        break;
    case 1u + SH_HARD: ADAA_RUN(hard_F, hard_f, 3.0e38f); break;
    case 1u + SH_FOLD: ADAA_RUN(fold_F, fold_f, SH_VM); break;
    case 1u + SH_TRIFOLD: ADAA_RUN(tri_F, tri_f, SH_VM); break;
    case 1u + SH_CHEBY: {
        const float *p = s->p;
#define CHEBY_F(w) cheby_q(s, w)
#define CHEBY_P(w) cheby_p(p, w)
        ADAA_RUN(CHEBY_F, CHEBY_P, 3.0e38f);
#undef CHEBY_F
#undef CHEBY_P
        break;
    }
    case 1u + SH_RECT:
        for (j = 0; j < 16u; j++) x[j] = tanh_r((x[j] + b * (fm_fabsf(x[j]) - x[j])) * a) * k;
        break;
    case 1u + SH_ASYM:
        for (j = 0; j < 16u; j++) x[j] = tanh_r((x[j] + b * x[j] * x[j]) * a) * k;
        break;
    case 1u + SH_CRUSH: {
        uint32_t acc = st->acc, inc = s->inc;
        float h = st->h;
        if (st->aalg != s->alg) {        /* (just started: a new sample at once, not one held from before) */
            acc = 0xFFFFFFFFu;
            st->aalg = s->alg;
        }
        if (!inc)
            for (j = 0; j < 16u; j++) x[j] = h = crush_q(x[j], a, k, c);
        else
            for (j = 0; j < 16u; j++) {  /* held: a new step only as the rate's phase wraps */
                uint32_t n = acc + inc;
                if (n < acc) h = crush_q(x[j], a, k, c);
                acc = n;
                x[j] = h;
            }
        st->acc = acc;
        st->h = h;
        break;
    }
    default: break;
    }
    if (w < 1.0f)
        for (j = 0; j < 16u; j++) x[j] = d[j] + (x[j] - d[j]) * w;
    if (st->dcon) {                      /* (two one-poles: the second's input is the first's output) */
        float x1 = st->x1, y1 = st->y1, z1 = st->z1;
        for (j = 0; j < 16u; j++) {
            float yy = x[j] - x1 + DC_S * y1, zz = yy - y1 + DC_S * z1;
            x1 = x[j];
            y1 = yy;
            z1 = zz;
            x[j] = zz;
        }
        st->x1 = x1;
        st->y1 = y1;
        st->z1 = z1;
    }
}

#define KEY_REF 36.0f                    /* the note KEY tracking turns on: at C2 the cutoff is as set */

static float f_k, f_sk = 2.0f;           /* the ladder's feedback and the SVF's 1/Q, smoothed */
static float f_rx, f_mo;                 /* RES's and MORPH's places, smoothed: COMB's and FORMANT's */
#define LOG2_C2 6.0313597f               /* log2 of C2's Hz: COMB's and FORMANT's CUTOFF 50 */
#define FMT_LEVEL 1.4433757f              /* FORMANT's make-up: 2.5 sqrt(Q / 3), as 2.5 / sqrt(3) sqrt(1/Q) times
                                          * 1/Q's own (narrower peaks take less of the sound) */
/* FORMANT's vowels A, E, I, O, U: their first three formants (Peterson and Barney's, a man's), log2 Hz; and the
 * peaks' levels */
static const float VOWEL[5][3] = {{9.511753f, 10.090112f, 11.252665f}, {9.049849f, 10.845490f, 11.276124f},
                                  {8.076816f, 11.161132f, 11.555548f}, {9.154818f, 9.714246f, 11.234817f},
                                  {8.228819f, 9.764872f, 11.129283f}};
static const float FGAIN[3] = {1.0f, 0.63f, 0.32f};

/* The control pass's dearest work (exp2, tan, divides: each float operation on the FM-1 waits for the last) mostly
 * gives what the step before gave: a held note, a filter that has settled. Each part keeps its last inputs and
 * results and works them out again only when an input differs, so every number is the one it would have been */
static struct {
    float note, f0, pinc;                /* the pitch */
    float fnote, fkey, kn;               /* KEY tracking's octaves */
    float xa, hz, g, k, sk;              /* the cutoff (exp2's argument), its Hz and g; the RES the coefficients hold */
    float rx, mo;                        /* COMB's and FORMANT's RES and MORPH */
    float c[C_N];                        /* the coefficients */
    float sfs, sdiv;                     /* the sub's pitch and octave */
    float bhz, bst;                      /* the beat and its phase's step */
    uint32_t sinc, sl0, stri;            /* the sub's increment and table level */
    uint8_t pok, fok, gok, cok, sok, bok;   /* each part holds something (cok: 1 the ladder's, 2 the SVF's, 3 COMB's,
                                             * 4 FORMANT's) */
} cc;

/* lc: log2 of CUTOFF's frequency; kt, skt: RES as the ladder's feedback and the SVF's 1/Q (worked out once a block);
 * rx, mo: RES's and MORPH's places 0..1; the step's coefficients into c */
static inline __attribute__((always_inline)) void filter_step(float note, uint32_t type, float lc, float key,
                                                              float kt, float skt, float rx, float mo, float lmod,
                                                              float *c)
{
    float xa, lo = 4.3219f, hi = 15.2f;  /* 20 Hz .. 37.6 kHz (under 2x Nyquist) */
    uint32_t j;
    if (type == F_COMB) {                /* 40 Hz (its delay line's length) .. 10 kHz */
        lo = 5.3219281f;
        hi = 13.287712f;
    } else if (type == F_FORMANT) {      /* its vowels three octaves down or up at most */
        lo = LOG2_C2 - 3.0f;
        hi = LOG2_C2 + 3.0f;
    }
    if (!cc.fok || note != cc.fnote || key != cc.fkey) {
        cc.fnote = note;
        cc.fkey = key;
        cc.kn = key * (note - KEY_REF) / 12.0f;
        cc.fok = 1u;
    }
    lc = fm_clampf(lc + cc.kn, lo, hi);
    f_lc += (lc - f_lc) * 0.12f;
    xa = fm_clampf(f_lc + lmod, lo, hi); /* (the matrix's octaves, after the smoothing) */
    if (!cc.gok || xa != cc.xa) {
        cc.xa = xa;
        cc.hz = fm_exp2f(xa);
        cc.g = fm_tanf(FM_PI * fm_minf(cc.hz, 0.45f * FS2) / FS2);
        cc.gok = 1u;
        cc.cok = 0u;
    }
    dv.cutoff = cc.hz;
    f_k += (kt - f_k) * 0.12f;           /* (all kept moving: a change of filter finds its RES where it should be) */
    f_sk += (skt - f_sk) * 0.12f;
    f_rx += (rx - f_rx) * 0.12f;
    f_mo += (mo - f_mo) * 0.12f;
    if (type == F_LP24) {
        if (cc.cok != 1u || f_k != cc.k) {
            float g = cc.g, k = f_k, G = g / (1.0f + g), G2 = G * G, G3 = G2 * G, G4 = G3 * G;
            cc.c[C_G] = G;
            cc.c[C_G2] = G2;
            cc.c[C_G3] = G3;
            cc.c[C_G4] = G4;
            cc.c[C_G1I] = 1.0f / (1.0f + g);
            cc.c[C_K] = k;
            cc.c[C_INV] = 1.0f / (1.0f + k * G4);
            cc.c[C_MK] = 1.0f + 0.5f * k;   /* the bass the resonance takes, partly given back */
            cc.k = k;
            cc.cok = 1u;
        }
    } else if (type == F_COMB) {
        if (cc.cok != 3u || f_rx != cc.rx || f_mo != cc.mo) {
            /* RES: the feedback g (0 .. 0.98); MORPH: the open tube (0) to the closed (100); each tube's peaks held at
             * the input's level */
            float r = f_rx, g = 0.98f * r * (2.0f - r), m = fm_clampf(f_mo, 0.0f, 1.0f);
            cc.c[C_CD] = fm_minf(FS2 / cc.hz, COMB_DMAX);
            cc.c[C_CG] = g;
            cc.c[C_CO] = (1.0f - m) * (1.0f - g);
            cc.c[C_CC] = m * (1.0f - g);
            cc.rx = f_rx;
            cc.mo = f_mo;
            cc.cok = 3u;
        }
        for (j = 0; j < 4u; j++) dv.fz[j] = cc.c[j];
    } else if (type == F_FORMANT) {
        if (cc.cok != 4u || f_rx != cc.rx || f_mo != cc.mo) {
            /* MORPH: between two vowels (log2 Hz); CUTOFF (with KEY and the matrix) moves all three; RES: Q 3 .. 20 */
            float pos = fm_clampf(f_mo, 0.0f, 1.0f) * 4.0f, t, sh = cc.xa - LOG2_C2;
            float q = 1.0f / (3.0f * fm_exp2f(2.7369656f * f_rx));
            uint32_t v = (uint32_t)(int32_t)pos, i;
            if (v > 3u) v = 3u;
            t = pos - (float)(int32_t)v;
            for (i = 0; i < 3u; i++) {
                float hz = fm_clampf(fm_exp2f(VOWEL[v][i] + (VOWEL[v + 1u][i] - VOWEL[v][i]) * t + sh), 30.0f, 16000.0f);
                float w = FM_PI * hz / FS2;
                cc.c[C_F1 + i] = 2.0f * w * (1.0f - w * w * (1.0f / 6.0f));   /* 2 sin(w), within 0.1 % */
                cc.c[C_FG1 + i] = FGAIN[i] * fm_sqrtf(q) * FMT_LEVEL;   /* (a band-pass's peak is 1/q) */
                dv.fz[i] = hz;
            }
            cc.c[C_FQ] = q;
            dv.fz[3] = 1.0f / q;
            cc.rx = f_rx;
            cc.mo = f_mo;
            cc.cok = 4u;
        }
    } else if (cc.cok != 2u || f_sk != cc.sk) {
        float g = cc.g, sk = f_sk, a1 = 1.0f / (1.0f + g * (g + sk)), a2 = g * a1;
        cc.c[C_SK] = sk;
        cc.c[C_A1] = a1;
        cc.c[C_A2] = a2;
        cc.c[C_A3] = g * a2;
        cc.sk = sk;
        cc.cok = 2u;
    }
    for (j = 0; j < C_N; j++) c[j] = cc.c[j];
}

float dsp_filter_mag(float hz)
{
    /* the analog prototypes, for drawing: s = j w / wc, at the cutoff the voice has now */
    float w = hz / fm_maxf(dv.cutoff, 1.0f), m2;
    if (P.ftype == F_LP24) {
        float k = dsp_res_k(P.res);
        /* 1/(1+s)^4 = (1 - jw)^4 / (1 + w^2)^4; H = L / (1 + k L) */
        float d = 1.0f + w * w, a = 1.0f - 6.0f * w * w + w * w * w * w, b = -4.0f * w + 4.0f * w * w * w;
        float d4 = d * d * d * d, lr = a / d4, li = b / d4, dr = 1.0f + k * lr, di = k * li;
        m2 = (lr * lr + li * li) / (dr * dr + di * di);
        return fm_sqrtf(m2) * (1.0f + 0.5f * k);
    } else if (P.ftype == F_COMB) {      /* the two tubes now: lo / (1 - g z^-D) + lc / (1 + g z^-D/2) */
        float th = 2.0f * FM_PI * hz * dv.fz[C_CD] / FS2, g = dv.fz[C_CG], c1 = fm_cosf(th), s1 = fm_sinf(th);
        float c2 = fm_cosf(0.5f * th), s2 = fm_sinf(0.5f * th);
        float ar = 1.0f - g * c1, ai = g * s1, br = 1.0f + g * c2, bi = -g * s2;   /* (z^-D = cos - j sin) */
        float da = ar * ar + ai * ai, db = br * br + bi * bi;
        float re = dv.fz[C_CO] * ar / da + dv.fz[C_CC] * br / db, im = -dv.fz[C_CO] * ai / da - dv.fz[C_CC] * bi / db;
        return fm_sqrtf(re * re + im * im);
    } else if (P.ftype == F_FORMANT) {   /* its three band-passes now, summed: (jw/Q) / (1 - w^2 + jw/Q) each */
        float re = 0.0f, im = 0.0f, iq = 1.0f / fm_maxf(dv.fz[3], 1.0f);
        uint32_t i;
        for (i = 0; i < 3u; i++) {
            float u = hz / fm_maxf(dv.fz[i], 1.0f), a = 1.0f - u * u, b = u * iq, d = a * a + b * b;
            re += FGAIN[i] * FMT_LEVEL * fm_sqrtf(iq) * b * b / d / iq;   /* (the render's gain, over 1/Q's) */
            im += FGAIN[i] * FMT_LEVEL * fm_sqrtf(iq) * b * a / d / iq;
        }
        return fm_sqrtf(re * re + im * im);
    } else {
        float kk = 1.0f / dsp_res_q(P.res), re = 1.0f - w * w, im = kk * w;
        m2 = fm_sqrtf(re * re + im * im);
        if (P.ftype == F_LP12) return 1.0f / m2;
        if (P.ftype == F_BP) return kk * w / m2;
        if (P.ftype == F_NOTCH) return fm_fabsf(re) / m2;
        return w * w / m2;
    }
}

/* the shaper's curve as it is now: its knobs, and the matrix's moves at the last block's end */
void dsp_shaper_view(const float *x, float *y, uint32_t n)
{
    shp_t s;
    uint32_t i, mv = dmask;
    float dx = (float)P.drive / 100.0f, sv = (float)P.shape / 100.0f, mix = (float)(100 - (int32_t)P.shdry) / 100.0f;
    float drive, dcomp;
    if (mv & DM(D_DRIVE)) dx = fm_clampf(dx + dv.mod[D_DRIVE], 0.0f, 1.0f);
    if (mv & DM(D_SHAPE)) sv = fm_clampf(sv + dv.mod[D_SHAPE], 0.0f, 1.0f);
    if (mv & DM(D_SHAPER_MIX)) mix = fm_clampf(mix + dv.mod[D_SHAPER_MIX], 0.0f, 1.0f);
    drive = P.drive || (mv & DM(D_DRIVE)) ? 1.0f + 19.0f * dx * dx : 0.0f;
    dcomp = drive > 0.0f ? 0.5f / tanh_r(drive * 0.5f) : 0.0f;
    shp_make(P.shaper < SH_N ? P.shaper : SH_SOFT, drive, dcomp, dx, fm_clampf(sv, 0.0f, 1.0f),
             fm_clampf(mix, 0.0f, 1.0f), &s);
    for (i = 0; i < n; i++) y[i] = s.alg ? x[i] + (shp_one(&s, x[i]) - x[i]) * s.mix : x[i];
}
float dsp_shaper_in(void) { return sh_in_pk; }
float dsp_crush_bits(float drive) { return 12.0f - 10.0f * drive; }
float dsp_crush_hz(float shape) { return shape > 0.0f ? FS2 * fm_exp2f(-7.5f * shape) : 0.0f; }

/* ------------------------------------------------------------------------------------------ half-band --- */
#define HB_N 55u                         /* 55 taps, Kaiser beta 7: flat to 18.5 kHz, -70 dB past 25.6 kHz */
static const float HB_C[14] = {3.169003267e-01f, -1.019328417e-01f, 5.691841286e-02f, -3.644950728e-02f,
                               2.443988286e-02f, -1.653171817e-02f, 1.104811956e-02f, -7.185252450e-03f,
                               4.484563794e-03f, -2.643424974e-03f, 1.439161580e-03f, -6.971884218e-04f,
                               2.776754113e-04f, -6.992741404e-05f};
#define HB_H (HB_N - 1u)                 /* the history it keeps: 54 samples */

/* outputs [m0, m1) of a block, 44.1 kHz, from x: the history, then the block's samples at 88.2 kHz. The sums of 0.2,
 * a step at a time, in the same order; the history moves on once a block (hb_next), not every step */
static inline __attribute__((always_inline)) void decimate(const float *x, float *out, uint32_t m0, uint32_t m1)
{
    uint32_t m, q;
    for (m = m0; m < m1; m++) {
        const float *c = x + 28u + 2u * m;   /* the centre tap of output m */
        float y0 = 0.5000034f * c[0], y1 = 0.0f;
        for (q = 0; q < 14u; q += 2u) {      /* (two sums: each add waits on its own, not on every other) */
            y0 += HB_C[q] * (c[-(int32_t)(2u * q + 1u)] + c[2u * q + 1u]);
            y1 += HB_C[q + 1u] * (c[-(int32_t)(2u * q + 3u)] + c[2u * q + 3u]);
        }
        out[m] = y0 + y1;
    }
}

/* ------------------------------------------------------------------------------------------- the step --- */
static const float JIT[DSP_NUNI] = {0.0f, 0.031f, -0.047f, 0.019f, -0.023f, 0.041f, -0.013f, 0.0f};

/* a unison voice's place across the spread, -1 .. 1 (uneven inside, so no two beats repeat exactly) */
float dsp_uni_pos(uint32_t v, uint32_t n)
{
    float p;
    if (n < 2u) return 0.0f;
    p = -1.0f + 2.0f * (float)v / (float)(n - 1u);
    if (n > 2u && v && v < n - 1u) p += JIT[v];
    return p;
}

/* a unison voice's level against the loudest, by BLEND: the outer voices quieter as BLEND comes down */
float dsp_uni_gain(float p, uint32_t blend) { return 1.0f - (1.0f - (float)blend / 100.0f) * 0.9f * fm_fabsf(p); }

/* the unison's layout: each voice's detune ratio and its place in the stereo, worked out again only when VOICES,
 * DETUNE, WIDTH, BLEND or the CPU guard's cap change (exp2, cos and sin for each voice: too dear for every step) */
static void osc_layout(uint32_t o)
{
    osc_t *q = &osc[o];
    uint32_t n = P.voices[o], v, key;
    float spread, width, sum = 0.0f, norm, rmax = 1.0f;
    if (n < 1u) n = 1u;
    if (n > DSP_NUNI) n = DSP_NUNI;
    if (n > uni_cap) n = uni_cap;
    key = n | (uint32_t)P.detune[o] << 4 | (uint32_t)P.width << 12 | (uint32_t)P.blend << 20;
    if (key == q->key) return;
    q->key = key;
    for (v = q->n; v < n; v++) {         /* new voices join spread out */
        q->ph[v] = q->ph[0] + v * 0x9E3779B9u;
        q->sph[v] = q->ph[v];
        q->mph[v] = q->mph[0] + v * 0x9E3779B9u;
    }
    q->n = n;
    spread = dsp_detune_cents(P.detune[o]);
    width = (float)P.width / 100.0f;
    for (v = 0; v < n; v++) {
        float p = dsp_uni_pos(v, n), g = dsp_uni_gain(p, P.blend);
        float a = (fm_clampf(p * width, -1.0f, 1.0f) + 1.0f) * (FM_PI * 0.25f);
        q->ratio[v] = fm_exp2f(spread * p / 1200.0f);
        rmax = fm_maxf(rmax, q->ratio[v]);
        q->gl[v] = g * fm_cosf(a) * 1.41421356f;
        q->gr[v] = g * fm_sinf(a) * 1.41421356f;
        sum += g * g;
    }
    norm = 1.0f / fm_sqrtf(sum);
    for (v = 0; v < n; v++) {
        q->pos[v] = dsp_uni_pos(v, n);
        q->gn[v] = dsp_uni_gain(q->pos[v], P.blend) * 1.41421356f * norm;
        q->gl[v] *= norm;
        q->gr[v] *= norm;
    }
    q->rmax = rmax;
}

/* a step's oscillator, for the oscillator pass (all of it worked out in the control pass, before) */
typedef struct {
    const int16_t *t;                    /* the table for the highest voice */
    uint32_t sh, on;                     /* its shift; 0: A-B has it silent (its phases still move on) */
    uint32_t wm, wnew, wp[4];            /* WARP: 0 none, else 1 + WP_*; SYNC begun this step; its numbers (below) */
    uint32_t inc[DSP_NUNI];              /* each voice's increment */
    int32_t ql[DSP_NUNI], qr[DSP_NUNI];  /* its gains, Q15: its place, A-B and the table's scale in them */
} ostep_t;

/* ------------------------------------------------------------------------------------------ the warps --- */
/* WARP bends each voice's cycle before the table is read, by AMOUNT a (0..1: the knob and the matrix's move). All
 * in integers on the phase (the FM-1's float operations each wait for the last), with no 64-bit products (beside
 * loads they upset registers on this chip: base/bsp/docs/CPU.md). a = 0 is no warp: the plain loop, the same sound.
 * Where a warp speeds part of the cycle up, the table one level down keeps it band-limited (up to twice the speed:
 * 2x oversampling clears that much; past it a little alias is the warp's own grit), SYNC's slave the table for its
 * own pitch, PWM's squeezed cycle the table for its speed */
#define WSYNC (1u + WP_SYNC)
#define WBEND (1u + WP_BEND)
#define WPWM (1u + WP_PWM)
#define WMIRROR (1u + WP_MIRROR)
#define WQUANT (1u + WP_QUANT)
#define WPD (1u + WP_PD)
#define WFM (1u + WP_FM)
#define WRM (1u + WP_RM)

/* x times s/65536, for a product known to be under 2^32 and s under 2^24: about 24 bits of it */
static inline __attribute__((always_inline)) uint32_t mulq16(uint32_t x, uint32_t s)
{
    return (x >> 16) * s + (((x & 0xFFFFu) * (s >> 8)) >> 8);
}

/* BEND: u + b u (1 - u), twice (b1, b2: Q15, 0..1): the cycle's content pushed smoothly toward its start */
static inline __attribute__((always_inline)) uint32_t warp_bend(uint32_t ph, uint32_t b1, uint32_t b2)
{
    uint32_t v = ph >> 16, w = (v * (65536u - v)) >> 16;   /* u (1 - u), Q16, at most 0.25 */
    ph += ((w * b1) >> 15) << 16;
    v = ph >> 16;
    w = (v * (65536u - v)) >> 16;
    return ph + (((w * b2) >> 15) << 16);
}

/* PWM: the whole cycle in the first w of the time, then its start held (W = w 2^32, s = 65536 / w) */
static inline __attribute__((always_inline)) uint32_t warp_pwm(uint32_t ph, uint32_t W, uint32_t s)
{
    return ph < W ? mulq16(ph, s) : 0u;
}

/* PD: half a cycle in the first w of the time, the other half in the rest, as Casio's CZ did (s1 = 32768 / w,
 * s2 = 32768 / (1 - w)), read from r on: turned (by up to a quarter, with AMOUNT) so that the saw's jump, half way
 * through its cycle, sits in the middle of the fast half: brighter as AMOUNT rises, the table for that speed */
static inline __attribute__((always_inline)) uint32_t warp_pd(uint32_t ph, uint32_t W, uint32_t s1, uint32_t s2,
                                                              uint32_t r)
{
    return (ph < W ? mulq16(ph, s1) : 0x80000000u + mulq16(ph - W, s2)) + r;
}

/* MIRROR: forward to p, then back to where it began by the cycle's end (P = p 2^32, s = 65536 p / (1 - p)), from r
 * on: turned (by up to a quarter) so that neither turn is at the saw's jump, half way through its cycle */
static inline __attribute__((always_inline)) uint32_t warp_mirror(uint32_t ph, uint32_t P_, uint32_t s, uint32_t r)
{
    return (ph < P_ ? ph : mulq16(0u - ph, s)) + r;
}

/* QUANT: the cycle in N steps, each read at its middle (step = (2^32 - 1) / N) */
static inline __attribute__((always_inline)) uint32_t warp_quant(uint32_t ph, uint32_t N, uint32_t step)
{
    return (((ph >> 16) * N) >> 16) * step + (step >> 1);
}

/* the step's oscillator at hz into e: each voice's increment, the table for the highest voice, the gains in Q15 with
 * the table's own scale and A-B (go) folded in (at most ~0.85: room under 1); WARP's numbers for AMOUNT wa */
static inline __attribute__((always_inline)) void osc_step(uint32_t o, float hz, float go, float dk, float wk, float wa,
                                                           float mr, ostep_t *e)
/* dk, wk: DETUNE, WIDTH moved (0..1), or -1 (the layout's); mr: the other oscillator's pitch over this one's (FM's).
 * (always_inline: the render's RAM code and the screen's both call it, and the device's flatten inlines only a
 * function called once) */
{
    osc_t *q = &osc[o];
    uint32_t v, L, w = P.wave[o] < W_N ? P.wave[o] : 0u, wm = wa > 0.0f && P.warp[o] < WP_N ? 1u + P.warp[o] : 0u;
    float k, G, rmax = q->rmax, rb[DSP_NUNI], glb[DSP_NUNI], grb[DSP_NUNI], speed = 1.0f;
    const float *r = q->ratio, *gl = q->gl, *gr = q->gr;
    hz = fm_clampf(hz, 1.0f, 20000.0f);
    if (dk >= 0.0f) {                    /* each voice's ratio, exp2 by its series (+-40 cents: under 0.01 cent off) */
        float sp = detune_cents_x(dk) * (FM_LN2 / 1200.0f);
        rmax = 1.0f;
        for (v = 0; v < q->n; v++) {
            float x = sp * q->pos[v];
            rb[v] = 1.0f + x * (1.0f + x * (0.5f + x * (1.0f / 6.0f)));
            rmax = fm_maxf(rmax, rb[v]);
        }
        r = rb;
    }
    if (wk >= 0.0f) {                    /* each voice's place in the stereo again */
        for (v = 0; v < q->n; v++) {
            float a = (fm_clampf(q->pos[v] * wk, -1.0f, 1.0f) + 1.0f) * (FM_PI * 0.25f);
            glb[v] = q->gn[v] * fm_cosf(a);
            grb[v] = q->gn[v] * fm_sinf(a);
        }
        gl = glb;
        gr = grb;
    }
    k = hz / FS2 * 4294967296.0f;        /* (under 2^31 at 20 kHz: a signed conversion does) */
    e->wm = wm;
    switch (wm) {
    case WSYNC: {                        /* the slave at 1 .. 16 times the voice, under 2^31 an increment */
        float rs = fm_minf(fm_exp2f(4.0f * wa), 2147483648.0f / (k * rmax * 1.01f));
        e->wp[0] = (uint32_t)(int32_t)(rs * 256.0f);   /* (Q8: the slave's phase from the master's) */
        speed = rs;
        break;
    }
    case WBEND: {
        float b1 = fm_minf(2.0f * wa, 1.0f), b2 = fm_maxf(2.0f * wa - 1.0f, 0.0f);
        e->wp[0] = (uint32_t)(int32_t)(b1 * 32768.0f);
        e->wp[1] = (uint32_t)(int32_t)(b2 * 32768.0f);
        speed = fm_minf((1.0f + b1) * (1.0f + b2), 2.0f);
        break;
    }
    case WPWM: {                         /* w 1 .. 0.1 (under 1: W under 2^32) */
        float pw = fm_minf(1.0f - 0.9f * wa, 0.99999f);
        e->wp[0] = (uint32_t)(int32_t)(pw * 2147483648.0f) << 1;
        e->wp[1] = (uint32_t)(int32_t)(65536.0f / pw);
        speed = 1.0f / pw;
        break;
    }
    case WMIRROR: {                      /* p 1 .. 0.5 (at most 255/256: s under 2^24) */
        float pm = fm_minf(1.0f - 0.5f * wa, 255.0f / 256.0f);
        e->wp[0] = (uint32_t)(int32_t)(pm * 2147483648.0f) << 1;
        e->wp[1] = (uint32_t)(int32_t)(65536.0f * pm / (1.0f - pm));
        e->wp[2] = (uint32_t)(int32_t)(wa * 1073741824.0f);   /* (a quarter at full) */
        speed = fm_minf(pm / (1.0f - pm), 4.0f);
        break;
    }
    case WQUANT: {                       /* 4096 steps .. 2 */
        uint32_t nq = (uint32_t)(int32_t)(fm_exp2f(12.0f - 11.0f * wa) + 0.5f);
        if (nq < 2u) nq = 2u;
        e->wp[0] = nq;
        e->wp[1] = 0xFFFFFFFFu / nq;
        break;
    }
    case WPD: {                          /* w 0.5 .. 0.05 */
        float pw = 0.5f - 0.45f * wa;
        e->wp[0] = (uint32_t)(int32_t)(pw * 2147483648.0f) << 1;
        e->wp[1] = (uint32_t)(int32_t)(32768.0f / pw);
        e->wp[2] = (uint32_t)(int32_t)(32768.0f / (1.0f - pw));
        e->wp[3] = (uint32_t)(int32_t)(wa * 1073741824.0f);   /* (a quarter at full) */
        speed = 0.5f / pw;               /* (the fast half's, the jump in it: brighter, as a CZ's sweep) */
        break;
    }
    case WFM:                            /* up to a cycle's swing of phase at the modulator's peak (6.3 radians), the
                                          * table for the fastest the swing drives the voice (a sine's: 1 + 2 pi d mr) */
        e->wp[0] = (uint32_t)(int32_t)(wa * wa * (4294967296.0f / 32767.0f));
        speed = fm_minf(1.0f + 6.2831853f * wa * wa * mr, 8.0f);
        break;
    case WRM:                            /* (the product's harmonics reach the sum of both's) */
        e->wp[0] = (uint32_t)(int32_t)(wa * 32768.0f);
        speed = 2.0f;
        break;
    default: break;
    }
    L = level_for(hz * rmax * speed);
    G = go * 0.5f * tsc[w][L] * TAB_ONE * 32768.0f;
    e->t = tab[w][L];
    e->sh = 32u - TBITS[L];
    e->on = !(go < 1e-4f);
    for (v = 0; v < q->n; v++) {
        e->inc[v] = (uint32_t)(int32_t)(k * r[v]);
        e->ql[v] = (int32_t)fm_minf(gl[v] * G + 0.5f, 32767.0f);
        e->qr[v] = (int32_t)fm_minf(gr[v] * G + 0.5f, 32767.0f);
    }
}

/* a voice's point at phase ph: the table's two points around it and 15 bits of the fraction between them, all in
 * integers (the FM-1's float operations each wait for the last: 0.1's float loop took ~76 cycles a voice-sample; its
 * integer ones hardly wait). A voice adds (s * gain) >> 8 to its core's bus: at most 2^22 each, 2^26 for all 16 */
static inline __attribute__((always_inline)) int32_t osc_pt(const int16_t *t, uint32_t sh, uint32_t fs, uint32_t ph)
{
    const int16_t *p = t + (ph >> sh);
    int32_t a = p[0];
    return a + (((p[1] - a) * (int32_t)((ph << fs) >> 17)) >> 15);
}

#define KQ (1.0f / (128.0f * TAB_ONE))
#ifndef VEL_K
#define VEL_K 0.0075306f                /* VELOCITY's glide: 1 - e^(-1 / (3 ms x 44.1 kHz)) */
#endif  /* the integer bus to the voice's scale */
static int was_mono = 1, last_stereo;

/* a block's settings, worked out from the knobs once a block (in the flash: their laws' pow and exp) for its steps
 * and samples (in RAM) */
typedef struct {
    float gk, a_lin, a_k, sus, d_k, r_k, d_lin, r_lin;      /* GLIDE; the amp's attack, decay and release */
    float ga, gb, subg, noiseg, drive, dcomp, outg;          /* A-B, SUB, NOISE, DRIVE (its gain; SOFT's k), LEVEL */
    float dx, shv, shmix;                                    /* DRIVE's place, SHAPE, SHAPER MIX: 0..1 */
    float rx, morph;                                         /* RES's place, MORPH: 0..1 */
    uint32_t sh, post, shdc;                                 /* the ALGORITHM (SH_*); PLACE after the filter; the
                                                              * shaper can leave DC (taken out after it) */
    float bp, ra, rb, half_hz, sub_div;                      /* B PITCH; the beat; the sub's octave */
    float lc, key, kt, skt;                                  /* CUTOFF (log2 Hz), KEY, RES as k and 1/Q */
    float bendf, tune_st;                                    /* BEND (semitones), TUNE (cents to semitones) */
    float wa[2];                                             /* each oscillator's WARP AMOUNT, 0..1 */
    uint32_t warped;                                         /* a warp is on, or the matrix moves one (DC out) */
    float pk;                                                /* (out: the block's peak) */
    float gdx[G_N], gfade[G_N];                              /* each shape's step (SHP_T1 units); FADE's step */
    uint32_t dm;                                             /* the destinations the matrix moves */
    uint32_t lin, clean, ftype, sub_tri, fixed;
    int mono, xfade;
} blk_t;
static blk_t K;

#define STEP_DT ((float)SB / FS)          /* a step, in seconds */

/* ------------------------------------------------------------------------------------------ the effects --- */
/* After the amp, at 44.1 kHz, a block at a time (fx_pass): DIRT, PHASER, CHORUS (or FLANGER) and SQUASH; then the
 * CLEAN sub joins, and LOW CUT, TILT, SUB MONO and REVERB; then LEVEL and PAN, the peak and the scope. An effect at 0
 * that the matrix doesn't move is out: not run, the sound as without it, to the bit (REVERB rings on until its tail
 * has died). A voice in the middle (mono) runs as one channel until CHORUS or REVERB makes it two */
enum { FX_DIRT = 1u, FX_PHASER = 2u, FX_CHORUS = 4u, FX_SQUASH = 8u, FX_LOWCUT = 16u, FX_TILT = 32u,
       FX_SUBMONO = 64u, FX_REVERB = 128u };
#define FX_PRE (FX_DIRT | FX_PHASER | FX_CHORUS | FX_SQUASH)   /* the ones the CLEAN sub joins after */
#define DIRT_A0 0.4f                     /* DIRT's make-up keeps a peak of 0.4 (a voice's usual, here) as it was */
#define DIRT_LIM 4.0f                    /* (its curves are flat past -1/0.7: held to +-4, ADAA's sums stay exact) */
#define TUBE_A 0.7f                      /* TUBE: its bottom half clips at -1/0.7 */
#define PH_LO 300.0f                     /* PHASER: its allpasses' corner sweeps 300 Hz .. 4.8 kHz */
#define PH_OCT 4.0f
#define CH_N 1024u                       /* CHORUS's two lines: 23 ms each */
#define CH_HPK 0.0211f                   /* their input's high-pass, 150 Hz (1 - e^(-2 pi 150 / 44100)): the bass
                                          * stays put */
#define RV_HPK 0.0554f                   /* REVERB's input's two high-passes, 200 Hz at its 22.05 kHz: fed from above
                                          * the sub */
#define FX_DN 1e-18f                     /* (into what feeds back: a tail dies to this, not to denormals) */
#define SQ_TD -30.0f                     /* SQUASH: each band pulled down above this (dB, 66:1) */
#define SQ_TU -42.0f                     /* and lifted below it (4:1, 24 dB at most) */
#define SQ_UMAX 24.0f
#define SQ_GATE -80.0f                   /* (silence isn't lifted: from -80 dB the lift fades in over 20 dB) */
static const float SQ_MK[3] = {14.0f, 14.0f, 14.0f};   /* each band's make-up, dB */
static const float SQ_RL[3] = {0.2f, 0.15f, 0.1f};   /* each band's release at TIME 0, s (its rise: at once) */
#define RV_N 2419u                       /* REVERB: three diffusers, four lines (samples at 22.05 kHz, all prime) */
static const uint16_t RV_LEN[7] = {107, 79, 199, 389, 467, 547, 631};
static const float RV_DG[3] = {0.75f, 0.75f, 0.625f};
#define RV_OUT 0.71f                     /* its level out (REVERB 100: what goes in at full; 3 dB up at half rate) */

typedef struct {                         /* the effects' settings for the block (worked out in the flash) */
    uint32_t on, dt;                     /* FX_*: the ones in; DIRT's ALGORITHM */
    float a[4];                          /* DIRT, PHASER, SQUASH's DEPTH, REVERB: the knobs, 0..1 (cstep_t.fxa: as
                                          * the matrix moves them) */
    float off, c2, c4, e1, e3, an, ian, ian2;   /* DIRT's curve (dirt_F, dirt_c) */
    uint32_t tone, tube;                 /* TONE: 0 flat, 1 the low-pass, 2 the shelf; TUBE (its DC out) */
    float t[4];                          /* TONE's SVF (a1, a2, a3) and the shelf's gain - 1 */
    float ph_inc, ch_inc;                /* PHASER's and CHORUS's LFOs: cycles a step */
    float cw, cfb, cdm, cdx, coff, chi;  /* CHORUS: the wet's level, the feedback (FLANGER), the delay's middle
                                          * (samples) and swing (octaves), the right's LFO behind the left's; how much
                                          * of the dry's highs FLANGER takes (half, at its fullest: the comb deep, its
                                          * peaks where the sound was) */
    float s1[3], s2[3];                  /* SQUASH: its splits' SVFs (120 Hz, 2.5 kHz) */
    float sq_rl[3], sq_up, sq_dn;        /* each band's release a step; UP and DOWN (their ratios in them) */
    float lc[3], sm[3];                  /* LOW CUT's and SUB MONO's SVFs */
    float tl[3];                         /* TILT: its one-pole, the lows' and the highs' gains */
    float rv_g[4], rv_d, rv_out;         /* REVERB: each line's feedback (x 0.5 for the mix), its damping, out */
    uint32_t rv_tail;                    /* blocks its tail rings on once it isn't fed */
} fxk_t;
static fxk_t FK;
typedef struct {                         /* a channel's */
    float v1, f1, t1, t2, dx, dy;        /* DIRT: ADAA's last input and integral, TONE's SVF, TUBE's DC filter */
    float ap[7];                         /* PHASER: the six allpasses' states */
    float chp, cfb, cd;                  /* CHORUS: its input's high-pass, its tap's last, its delay now */
    float s1[2], s2[2], sd[2];           /* SQUASH: its two splits, its level's high-passes (mid, high) */
    float lc[2], tl;                     /* LOW CUT's SVF, TILT's one-pole */
} fxc_t;
static fxc_t fxc[2];
static struct {
    float ph, ch;                        /* PHASER's and CHORUS's LFOs, 0..1 */
    uint32_t cw;                         /* CHORUS's write place */
    float env[3], g[3];                  /* SQUASH: each band's level (both channels'), its gain */
    float sm[2];                         /* SUB MONO's SVF */
    float rh[2], rl[4], rs, rm1, ry[2];  /* REVERB: its input's high-passes, its lines' damping, what goes in, the
                                          * last input (its 1-2-1 filter), the last outputs (for the between) */
    uint32_t ri[7];                      /* where it is in each diffuser and line */
    uint32_t was, rv_left, dt;           /* FX_*: in the last block; REVERB's tail: blocks to go; DIRT's curve */
    uint32_t st0, st1;                   /* the last block ran in stereo: before CHORUS, after it */
    uint32_t sub;                        /* this block, the CLEAN sub waits in sub_b to join after the FX */
} fx;
static float ch_buf[2][CH_N] PLAT_POOL;
static float rv_buf[RV_N] PLAT_POOL;

/* every step: the four shapes move on, the sources are read, the matrix sums into m (each destination's move). A
 * shape's level is read only where need has its bit (a route takes it, or the screen will: the block's last step) */
static inline __attribute__((always_inline)) void mov_step(float f0, float note, float *m, uint32_t need)
{
    uint32_t g, r;
    for (g = 0; g < G_N; g++) {
        const shape_t *s = &play[g];
        gen_t *q = &gen[g];
        float dx = K.gdx[g], lv;
        if (G_IS_LFO(g)) {
            if (s->mode == TM_KEY) dx = (float)SHP_T1 * STEP_DT * f0 * RATIO_VAL[s->ratio < NRATIO ? s->ratio : 4u];
            dx *= rate_mul[g - G_LFO1];
            if (s->trig != TR_ONCE) q->run = 1;   /* (FREE and NOTE always run: one stopped by ONCE goes again) */
            if (q->run) {
                q->x += dx;
                if (q->x >= (float)SHP_T1) {
                    if (s->trig == TR_ONCE) {
                        q->x = (float)SHP_T1;
                        q->run = 0;
                    } else {
                        q->x -= (float)SHP_T1 * fm_floorf(q->x * (1.0f / (float)SHP_T1));
                        q->seg = 0;
                        if (STOCK_RANDOM(s->stock)) shape_roll(g);
                    }
                }
            }
            if (q->fade < 1.0f) q->fade = fm_minf(1.0f, q->fade + K.gfade[g]);
            if (!(need >> g & 1u)) continue;
            lv = shp_level(s, q->x, &q->seg) * 0.01f * q->fade;
        } else {
            if (s->mode == TM_KEY) dx *= f0 * (1.0f / 65.406391f);   /* KEY: the length is C2's, shorter above */
            if (q->run) {
                float x = q->x + dx;
                uint32_t h = s->hold;
                if (h && h <= s->n && gate) {   /* SUSTAIN: the point holds while the key is down */
                    float th = (float)s->p[h - 1u].t;
                    if (q->x <= th && x >= th) x = th;
                }
                if (x >= (float)SHP_T1) {
                    if (s->trig == TR_LOOP && gate) {   /* LOOP: again while the key is down */
                        x -= (float)SHP_T1 * fm_floorf(x * (1.0f / (float)SHP_T1));
                        q->seg = 0;
                        if (STOCK_RANDOM(s->stock)) shape_roll(g);
                    } else {
                        x = (float)SHP_T1;
                        q->run = 0;
                    }
                }
                q->x = x;
            }
            if (!(need >> g & 1u)) continue;
            lv = shp_level(s, q->x, &q->seg) * 0.01f;
            lv *= 1.0f - (float)s->amt * 0.01f * (1.0f - note_vel);   /* VELOCITY: a harder note raises it */
        }
        src_v[g] = lv;
    }
    press_v += (press_t - press_v) * 0.05f;
    wheel_v += (wheel_t - wheel_v) * 0.05f;
    src_v[SRC_VEL] = note_vel;
    src_v[SRC_PRESS] = press_v;
    src_v[SRC_WHEEL] = wheel_v;
    src_v[SRC_KEY] = fm_clampf((note - 36.0f) * (1.0f / 48.0f), -1.0f, 1.0f);   /* 0 at C2, +1 four octaves up */
    for (r = 0; r < D_N; r++) m[r] = 0.0f;
    for (r = 0; r < nroutes; r++) m[routes[r].d] += routes[r].depth * src_v[routes[r].s];
}

/* A block's steps and samples, from RAM: out of the way of the flash cache's misses, which the screen's drawing
 * between blocks brings. flatten inlines everything it calls, so it reaches nothing in the flash (the build checks
 * that over the disassembly) */
/* ------------------------------------------------------------------------------------------- the passes --- */
/* A block runs in passes, so that the FM-1's two cores can share it:
 * 1. control (the first core): each step's pitch and movement, the oscillators' increments and gains, the filter's
 *    coefficients, the THRU sub and the noise (their random numbers drawn in the order 0.2 drew them);
 * 2. the oscillators: each voice over the whole block into its core's integer buses. The second core takes the upper
 *    half of each oscillator's voices, rounded down: the first keeps an odd one (the second is slower at it, and a
 *    core waiting for the other slows it further: Andy's FM-1, 0.2.1), and with one voice each, both. An A voice
 *    and its B partner stay together (for the FM and RM warps);
 * 3. the chain, a channel at a time: the buses summed, the sub and the noise, SOFT, the filter, the half-band. The
 *    second core takes the right;
 * 4. the output (the first core): the amp, a CLEAN sub, LEVEL and PAN, the scope.
 * The buses' integer sums in another order are the same sums, and every float is worked out as before, in the same
 * order: the sound is 0.2's to the bit, on one core or two */
#define NST_MAX 16u                      /* steps in a block: 128 frames at most */
typedef struct {                         /* the rest of a step, for the chain and the output */
    float c[C_N];                        /* the filter's coefficients */
    float subg, subk, gl1, gr1, pinc;    /* the sub's level and scale; LEVEL and PAN; the scope */
    const int16_t *st;                   /* the sub's table, its shift and increment */
    uint32_t ssh, sub_inc, thru, noise;  /* (the THRU sub and the noise: this step's in sbuf and nbuf) */
    uint32_t shi;                        /* the shaper's numbers: shq[shi] */
    float fxa[4];                        /* DIRT, PHASER, SQUASH's DEPTH and REVERB as the matrix moves them, 0..1 */
} cstep_t;
static ostep_t ost[NST_MAX][2];
static cstep_t cst[NST_MAX];
static uint32_t nst_blk;                 /* the block's steps */
static int32_t ibus[2][2][NST_MAX * 16u];   /* [core][channel]: the oscillators, at 88.2 kHz */
static float sbuf[NST_MAX * 16u], nbuf[NST_MAX * 16u];   /* the THRU sub; the noise */
static float hb[2][HB_H + NST_MAX * 16u];   /* each channel's half-band history, then the block after the filter */
static float dout[2][NST_MAX * 8u];      /* each channel after the chain, 44.1 kHz */
static float sub_b[NST_MAX * 8u];        /* the CLEAN sub, waiting to join after the FX (fx.sub) */
static uint32_t one_bus;                 /* the second core's half of the voices is empty: its buses go unused */
static shp_t shq[NST_MAX];               /* the shaper's numbers this block: a new one only when a step's differ */
static struct { float drive, dx, sv, mix; uint32_t alg, i; } shc;   /* the last ones' inputs, and where they went */
/* a warp can leave DC in the oscillators (BEND's pushed saw, RM's product): while one is on, a one-pole high-pass at
 * 5 Hz takes it out of each channel, from rest when it starts (no step), and off with the warps (none to take out) */
typedef struct { float x1, y1; uint32_t on; } dcb_t;
static dcb_t dcb[2];

static struct {                          /* each oscillator's last step: its inputs, and where its results went */
    float hz, go, dk, wk, wa, mr;
    uint32_t key, w, wmode, ok, wprev;
    const ostep_t *last;
} oc[2];

/* the step's oscillator: as the last step's when nothing it comes from has changed (copied, for its voices) */
static inline __attribute__((always_inline)) void osc_step_c(uint32_t o, float hz, float go, float dk, float wk,
                                                             float wa, float mr, ostep_t *e)
{
    const osc_t *q = &osc[o];
    uint32_t v, w = P.wave[o], wmode = P.warp[o];
    if (oc[o].ok && hz == oc[o].hz && go == oc[o].go && dk == oc[o].dk && wk == oc[o].wk && wa == oc[o].wa &&
        mr == oc[o].mr && q->key == oc[o].key && w == oc[o].w && wmode == oc[o].wmode) {
        const ostep_t *s = oc[o].last;
        if (s != e) {
            e->t = s->t;
            e->sh = s->sh;
            e->on = s->on;
            e->wm = s->wm;
            e->wp[0] = s->wp[0];
            e->wp[1] = s->wp[1];
            e->wp[2] = s->wp[2];
            e->wp[3] = s->wp[3];
            for (v = 0; v < q->n; v++) {
                e->inc[v] = s->inc[v];
                e->ql[v] = s->ql[v];
                e->qr[v] = s->qr[v];
            }
        }
    } else {
        osc_step(o, hz, go, dk, wk, wa, mr, e);
        oc[o].mr = mr;
        oc[o].hz = hz;
        oc[o].go = go;
        oc[o].dk = dk;
        oc[o].wk = wk;
        oc[o].wa = wa;
        oc[o].key = q->key;
        oc[o].w = w;
        oc[o].wmode = wmode;
        oc[o].ok = 1u;
    }
    e->wnew = e->wm == WSYNC && oc[o].wprev != WSYNC;   /* (the slave starts where the voice is) */
    oc[o].wprev = e->wm;
    oc[o].last = e;
}

/* 1. control, every step of the block */
PLAT_RAM_CODE __attribute__((flatten)) static void ctl_pass(uint32_t n)
{
    uint32_t sbk, j;
    nst_blk = n / SB;
    for (sbk = 0; sbk < nst_blk; sbk++) {
        cstep_t *e = &cst[sbk];
        float note, f0, fa, fb, fs, bhz, m[D_N];
        float ra = K.ra, rb = K.rb, hh = K.half_hz, ga = K.ga, gb = K.gb, subg = K.subg, noiseg = K.noiseg;
        float drive = K.drive, dcomp = K.dcomp, kt = K.kt, skt = K.skt, lmod = 0.0f, wk = -1.0f, gl1, gr1;
        float dx = K.dx, sv = K.shv, smix = K.shmix, rx = K.rx, mo = K.morph;
        float dk[2] = {-1.0f, -1.0f}, wa[2] = {K.wa[0], K.wa[1]};
        uint32_t dm = K.dm, sl0;
        if (glide_on) note_cur += (note_tgt - note_cur) * K.gk; else note_cur = note_tgt;
        note = note_cur + bend_st * K.bendf + K.tune_st;
        if (!cc.pok || note != cc.note) {   /* (the same note: the same pitch) */
            cc.note = note;
            cc.f0 = 440.0f * fm_exp2f((note - 69.0f) / 12.0f);
            cc.pinc = cc.f0 / FS;
            cc.pok = 1u;
        }
        f0 = cc.f0;
        mov_step(f0, note, m, sbk + 1u == nst_blk ? 0xFu : src_need);   /* the shapes move on, the matrix sums */
        if (dm) {                        /* each destination moved from where its knob is */
            if (dm & DM(D_BEAT)) {
                float bx = fm_clampf((float)P.beat * 0.01f + m[D_BEAT], 0.0f, 1.0f);
                if (K.fixed) hh = 3.0f * bx * bx;
                else {
                    float c = beat_cents_x(bx) * (1.0f / 2400.0f);
                    ra = fm_exp2f(-c);
                    rb = K.bp * fm_exp2f(c);
                }
            }
            if (dm & DM(D_DETUNE)) {
                dk[0] = fm_clampf((float)P.detune[0] * 0.01f + m[D_DETUNE], 0.0f, 1.0f);
                dk[1] = fm_clampf((float)P.detune[1] * 0.01f + m[D_DETUNE], 0.0f, 1.0f);
            }
            if (dm & DM(D_WIDTH)) wk = fm_clampf((float)P.width * 0.01f + m[D_WIDTH], 0.0f, 1.0f);
            if (dm & (DM(D_WARP) | DM(D_WARP_A) | DM(D_WARP_B))) {   /* WARP moves both, WARP A and B their own */
                wa[0] = fm_clampf(wa[0] + m[D_WARP] + m[D_WARP_A], 0.0f, 1.0f);
                wa[1] = fm_clampf(wa[1] + m[D_WARP] + m[D_WARP_B], 0.0f, 1.0f);
            }
            if (dm & DM(D_MIX)) {
                float mb = fm_clampf((float)P.mix * 0.01f + m[D_MIX], 0.0f, 1.0f) * (FM_PI * 0.5f);
                ga = fm_cosf(mb);
                gb = fm_sinf(mb);
            }
            if (dm & DM(D_SUB)) subg = fm_clampf(K.subg + m[D_SUB], 0.0f, 1.0f);
            if (dm & DM(D_NOISE)) noiseg = fm_clampf((float)P.noise * 0.01f + m[D_NOISE], 0.0f, 1.0f) * 0.35f;
            if (dm & DM(D_DRIVE)) {      /* (moved, the shaper stays in: no jump in and out of it at 0) */
                dx = fm_clampf((float)P.drive * 0.01f + m[D_DRIVE], 0.0f, 1.0f);
                drive = 1.0f + 19.0f * dx * dx;
                dcomp = 0.5f / tanh_r(drive * 0.5f);
            }
            if (dm & DM(D_SHAPE)) sv = fm_clampf(K.shv + m[D_SHAPE], 0.0f, 1.0f);
            if (dm & DM(D_SHAPER_MIX)) smix = fm_clampf(K.shmix + m[D_SHAPER_MIX], 0.0f, 1.0f);
            if (dm & DM(D_CUTOFF)) lmod = m[D_CUTOFF] * 10.0f;   /* +-10 octaves at full depth */
            if (dm & DM(D_RES)) {
                rx = fm_clampf((float)P.res * 0.01f + m[D_RES], 0.0f, 1.0f);
                kt = res_k_x(rx);
                skt = 1.0f / res_q_x(rx);
            }
            if (dm & DM(D_MORPH)) mo = fm_clampf(K.morph + m[D_MORPH], 0.0f, 1.0f);
        }
        rate_mul[0] = dm & DM(D_LFO1_RATE) ? fm_exp2f(m[D_LFO1_RATE] * 4.0f) : 1.0f;   /* +-4 octaves */
        rate_mul[1] = dm & DM(D_LFO2_RATE) ? fm_exp2f(m[D_LFO2_RATE] * 4.0f) : 1.0f;
        if (K.fixed) {
            fa = fm_maxf(f0 - hh, 1.0f);
            fb = f0 * rb + hh;
            bhz = 2.0f * hh;
        } else {
            fa = f0 * ra;
            fb = f0 * rb;
            bhz = fb - fa * K.bp;
        }
        fs = f0;                         /* the sub's: PITCH moves the whole voice, the sub too */
        if (dm & DM(D_PITCH)) {          /* +-24 semitones at full depth */
            float pm = fm_exp2f(m[D_PITCH] * 2.0f);
            fa *= pm;
            fb *= pm;
            fs *= pm;
        }
        if (dm & DM(D_PITCH_A)) fa *= fm_exp2f(m[D_PITCH_A] * 2.0f);
        if (dm & DM(D_PITCH_B)) fb *= fm_exp2f(m[D_PITCH_B] * 2.0f);
        gl1 = gr1 = dm & DM(D_LEVEL) ? fm_clampf(1.0f + m[D_LEVEL], 0.0f, 2.0f) : 1.0f;
        if (dm & DM(D_PAN)) {            /* equal power, the middle as it was */
            float a = (fm_clampf(m[D_PAN], -1.0f, 1.0f) + 1.0f) * (FM_PI * 0.25f);
            gl1 *= fm_cosf(a) * 1.41421356f;
            gr1 *= fm_sinf(a) * 1.41421356f;
        }
        {                                /* (one call in a loop: one copy of the step in the RAM code, not two) */
            float fo[2], go[2], mr[2];
            uint32_t o;
            fo[0] = fa;
            fo[1] = fb;
            go[0] = ga;
            go[1] = gb;
            mr[0] = P.warp[0] == WP_FM && wa[0] > 0.0f ? fb / fa : 1.0f;
            mr[1] = P.warp[1] == WP_FM && wa[1] > 0.0f ? fa / fb : 1.0f;
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
            for (o = 0; o < 2u; o++) osc_step_c(o, fo[o], go[o], dk[o], wk, wa[o], mr[o], &ost[sbk][o]);
        }
        filter_step(note, K.ftype, K.lc, K.key, kt, skt, rx, mo, lmod, e->c);
        if (!cc.sok || fs != cc.sfs || K.sub_div != cc.sdiv || K.sub_tri != cc.stri) {
            cc.sfs = fs;
            cc.sdiv = K.sub_div;
            cc.stri = K.sub_tri;
            cc.sinc = (uint32_t)(int32_t)(fm_minf(fs * K.sub_div, 20000.0f) / FS2 * 4294967296.0f);
            cc.sl0 = K.sub_tri ? level_for(fs * K.sub_div) : 0u;
            cc.sok = 1u;
        }
        e->sub_inc = cc.sinc;
        sl0 = cc.sl0;
        e->st = tab[K.sub_tri ? W_TRI : W_SINE][sl0];
        e->subk = subg * 0.5f * tsc[K.sub_tri ? W_TRI : W_SINE][sl0];
        e->ssh = 32u - TBITS[sl0];
        e->subg = subg;
        e->pinc = cc.pinc;
        if (sbk == 0u || drive != shc.drive || dx != shc.dx || sv != shc.sv || smix != shc.mix) {
            shc.i = sbk == 0u ? 0u : shc.i + 1u;   /* (a new block starts the list again) */
            shp_make(K.sh, drive, dcomp, dx, sv, smix, &shq[shc.i]);
            shc.drive = drive;
            shc.dx = dx;
            shc.sv = sv;
            shc.mix = smix;
        }
        e->shi = shc.i;
        e->gl1 = gl1;
        e->gr1 = gr1;
        for (j = 0; j < 4u; j++)         /* DIRT, PHASER, SQUASH, REVERB (in that order in D_*) */
            e->fxa[j] = dm >> (D_DIRT + j) & 1u ? fm_clampf(FK.a[j] + m[D_DIRT + j], 0.0f, 1.0f) : FK.a[j];
        e->thru = !K.clean && subg > 0.0f;
        if (e->thru) {                   /* THRU: the sub into the shaper and filter */
            uint32_t ph = sub_ph, inc = e->sub_inc, sh = e->ssh;
            const int16_t *st = e->st;
            float k = e->subk;
            for (j = 0; j < 16u; j++) {
                ph += inc;
                sbuf[sbk * 16u + j] = lookup(st, sh, ph) * k;
            }
            sub_ph = ph;
        }
        e->noise = noiseg > 0.0f;
        if (e->noise)
            for (j = 0; j < 16u; j++)
                nbuf[sbk * 16u + j] = (float)(int32_t)rnd() * (1.0f / 2147483648.0f) * noiseg;
        if (sbk + 1u == nst_blk)         /* (the screen's: the block's last step) */
            for (j = 0; j < D_N; j++) mod_v[j] = m[j];
        if (!cc.bok || bhz != cc.bhz) {
            cc.bhz = bhz;
            cc.bst = bhz * (float)SB / FS;
            cc.bok = 1u;
        }
        beat_ph += cc.bst;
        beat_ph -= fm_floorf(beat_ph);
        if (sbk == 0u) { dv.f0 = f0; dv.beat_hz = bhz; dv.note = note; dv.period = FS / f0; }
    }
}

/* a voice's 16 samples through its WARP, into xs, its phases moved on: e this oscillator's step, m the other's (FM
 * and RM read the other oscillator's wave at its pitch, from a copy of its voice mv kept beside this voice: the same
 * on either core, with any number of voices each) */
static inline __attribute__((always_inline)) void warp_run(const ostep_t *e, const ostep_t *m, uint32_t mv,
                                                           uint32_t inc, uint32_t *php, uint32_t *spp,
                                                           uint32_t *mpp, int32_t *xs)
{
    const int16_t *t = e->t;
    uint32_t j, ph = *php, sh = e->sh, fs = 32u - sh, a = e->wp[0], b = e->wp[1], c = e->wp[2], d = e->wp[3];
    switch (e->wm) {
    case WSYNC: {                        /* the slave at a/256 times the voice, begun again at each of its cycles */
        uint32_t sp = e->wnew ? (ph >> 8) * a : *spp, si = (inc >> 8) * a;
        for (j = 0; j < 16u; j++) {
            ph += inc;
            sp += si;
            if (ph < inc) sp = (ph >> 8) * a;   /* (the voice's cycle begins: the slave's too, where it would be) */
            xs[j] = osc_pt(t, sh, fs, sp);
        }
        *spp = sp;
        break;
    }
    case WBEND:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, warp_bend(ph, a, b));
        }
        break;
    case WPWM:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, warp_pwm(ph, a, b));
        }
        break;
    case WMIRROR:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, warp_mirror(ph, a, b, c));
        }
        break;
    case WQUANT:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, warp_quant(ph, a, b));
        }
        break;
    case WPD:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, warp_pd(ph, a, b, c, d));
        }
        break;
    case WFM: {                          /* the other's wave moves this one's phase (a: the swing at its peak) */
        const int16_t *mt = m->t;
        uint32_t mp = *mpp, mi = m->inc[mv], msh = m->sh, mfs = 32u - msh;
        for (j = 0; j < 16u; j++) {
            ph += inc;
            mp += mi;
            xs[j] = osc_pt(t, sh, fs, ph + (uint32_t)osc_pt(mt, msh, mfs, mp) * a);
        }
        *mpp = mp;
        break;
    }
    case WRM: {                          /* times the other's wave, by a (Q15) */
        const int16_t *mt = m->t;
        uint32_t mp = *mpp, mi = m->inc[mv], msh = m->sh, mfs = 32u - msh;
        for (j = 0; j < 16u; j++) {
            int32_t x, y;
            ph += inc;
            mp += mi;
            x = osc_pt(t, sh, fs, ph);
            y = osc_pt(mt, msh, mfs, mp);
            xs[j] = x + (((((x * y) >> 15) - x) * (int32_t)a) >> 15);
        }
        *mpp = mp;
        break;
    }
    default:
        for (j = 0; j < 16u; j++) {
            ph += inc;
            xs[j] = osc_pt(t, sh, fs, ph);
        }
        break;
    }
    *php = ph;
}

/* one cycle of oscillator o's wave as its WARP bends it now, for the screen: the table the OSC page draws (160 Hz),
 * AMOUNT with the matrix's last move, and for FM and RM the other oscillator's wave at B PITCH's ratio. n points (a
 * power of 2, at least 16), the same integer warps as the render, one voice */
void dsp_warp_view(uint32_t o, int16_t *w, uint32_t n)
{
    static ostep_t e, m;                 /* (static: two of them are too big for the stack the UI runs on) */
    uint32_t i, j, ph, sp = 0, mp = 0, inc = 0xFFFFFFFFu / n + 1u;
    int32_t xs[16];
    float wa, ratio = fm_exp2f((float)P.bpitch / 12.0f);
    o &= 1u;
    wa = fm_clampf((float)P.wamt[o] * 0.01f + dv.mod[D_WARP] + dv.mod[o ? D_WARP_B : D_WARP_A], 0.0f, 1.0f);
    osc_step(o, 160.0f, 1.0f, -1.0f, -1.0f, wa, o ? 1.0f / ratio : ratio, &e);
    osc_step(o ^ 1u, 160.0f * (o ? 1.0f / ratio : ratio), 1.0f, -1.0f, -1.0f, 0.0f, 1.0f, &m);
    e.inc[0] = inc;                      /* (one cycle in n points, whatever the level's pitch) */
    m.inc[0] = (uint32_t)(int32_t)((float)inc * (o ? 1.0f / ratio : ratio));
    e.wnew = 1u;
    ph = 0u - inc;                       /* (the first point at the cycle's start) */
    for (i = 0; i + 16u <= n; i += 16u) {
        warp_run(&e, &m, 0u, inc, &ph, &sp, &mp, xs);
        e.wnew = 0u;
        for (j = 0; j < 16u; j++) w[i + j] = (int16_t)(xs[j] > 32767 ? 32767 : xs[j] < -32768 ? -32768 : xs[j]);
    }
}

/* the first voice of oscillator o the second core takes: the upper half, rounded down (n: none of one) */
#define UPPER(o) ((osc[o].n + 1u) / 2u)

/* 2. core c's oscillators over the block: of each oscillator, voices [UPPER, n) on the second core, the rest on the
 * first (a job for plat_cpu2_run: its own buses and its own voices' phases, nothing else written) */
PLAT_RAM_CODE __attribute__((flatten)) static void osc_pass(uint32_t c)
{
    uint32_t o, v, sb, j, ns = nst_blk, mono = (uint32_t)K.mono;
    int32_t *bl = ibus[c][0], *br = ibus[c][1];
    for (j = 0; j < ns * 16u; j++) bl[j] = 0;
    if (!mono)
        for (j = 0; j < ns * 16u; j++) br[j] = 0;
    for (o = 0; o < 2u; o++) {
        osc_t *q = &osc[o];
        uint32_t v0 = c ? UPPER(o) : 0u, v1 = c ? q->n : UPPER(o), no = osc[o ^ 1u].n;
        for (v = v0; v < v1; v++) {
            uint32_t ph = q->ph[v], sp = q->sph[v], mp = q->mph[v], mv = v % (no ? no : 1u);
            for (sb = 0; sb < ns; sb++) {
                const ostep_t *e = &ost[sb][o];
                const int16_t *t = e->t;
                uint32_t inc = e->inc[v], sh = e->sh, fs = 32u - sh;
                int32_t gl = e->ql[v], gr = e->qr[v], x, *pl = bl + sb * 16u, *pr = br + sb * 16u;
                if (!e->on) {           /* silent (A-B at the other end): the phase still moves on */
                    ph += inc * 16u;
                    continue;
                }
                if (e->wm) {            /* WARP: the voice's samples, then into the buses */
                    int32_t xs[16];
                    warp_run(e, &ost[sb][o ^ 1u], mv, inc, &ph, &sp, &mp, xs);
                    if (mono)
                        for (j = 0; j < 16u; j++) pl[j] += (xs[j] * gl) >> 8;
                    else
                        for (j = 0; j < 16u; j++) {
                            pl[j] += (xs[j] * gl) >> 8;
                            pr[j] += (xs[j] * gr) >> 8;
                        }
                    continue;
                }
                if (mono)
                    for (j = 0; j < 16u; j += 2u) {   /* (two samples a turn: the loop's own work halved) */
                        ph += inc;
                        x = osc_pt(t, sh, fs, ph);
                        pl[j] += (x * gl) >> 8;
                        ph += inc;
                        x = osc_pt(t, sh, fs, ph);
                        pl[j + 1u] += (x * gl) >> 8;
                    }
                else
                    for (j = 0; j < 16u; j += 2u) {
                        ph += inc;
                        x = osc_pt(t, sh, fs, ph);
                        pl[j] += (x * gl) >> 8;
                        pr[j] += (x * gr) >> 8;
                        ph += inc;
                        x = osc_pt(t, sh, fs, ph);
                        pl[j + 1u] += (x * gl) >> 8;
                        pr[j + 1u] += (x * gr) >> 8;
                    }
            }
            q->ph[v] = ph;
            q->sph[v] = sp;
            q->mph[v] = mp;
        }
    }
}

/* 3. channel ch's chain up to the half-band: both cores' buses (the first's alone when the second has no voices), the
 * THRU sub and the noise, the shaper and the filter (in PLACE's order), into hb[ch] after its history. Its own RAM
 * function (one copy, for chain_pass and filt_pass both), flattened (everything it calls inlined) */
PLAT_RAM_CODE __attribute__((noinline, flatten)) static void chain_filt(uint32_t ch)
{
    uint32_t sb, j, k, ns = nst_blk, type = K.ftype, post = K.post;
    const int32_t *b0 = ibus[0][ch], *b1 = ibus[1][ch];
    lad_t *ld = &lad[ch];
    svf_t *sv = &svf[ch];
    dcb_t *dc = &dcb[ch];
    shs_t *st = &shs[ch];
    comb_t *cb = &comb[ch];
    fmt_t *fm = &fmt[ch];
    float *h = hb[ch] + HB_H;
    if (K.warped && !dc->on) dc->x1 = dc->y1 = 0.0f;
    dc->on = K.warped;
    if (K.shdc && !st->dcon) st->x1 = st->y1 = st->z1 = 0.0f;   /* (from rest: no step as it starts) */
    st->dcon = K.shdc;
    st->pk = 0.0f;
    for (sb = 0; sb < ns; sb++) {
        const cstep_t *e = &cst[sb];
        const float *c = e->c;
        float x[16], *y = h + sb * 16u;
        if (one_bus)
            for (j = 0; j < 16u; j++) x[j] = (float)b0[sb * 16u + j] * KQ;
        else
            for (j = 0; j < 16u; j++) x[j] = (float)(b0[sb * 16u + j] + b1[sb * 16u + j]) * KQ;
        if (dc->on) {
            float x1 = dc->x1, y1 = dc->y1;
            for (j = 0; j < 16u; j++) {
                float yy = x[j] - x1 + DC_R * y1;
                x1 = x[j];
                y1 = yy;
                x[j] = yy;
            }
            dc->x1 = x1;
            dc->y1 = y1;
        }
        if (e->thru)
            for (j = 0; j < 16u; j++) x[j] += sbuf[sb * 16u + j];
        if (e->noise)
            for (j = 0; j < 16u; j++) x[j] += nbuf[sb * 16u + j];
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
        for (k = 0; k < 2u; k++) {       /* the shaper before the filter, or after it: one call to each */
            if (k == post) shape_run(k ? y : x, &shq[e->shi], st);
            if (k) continue;
            if (type == F_LP24)
                for (j = 0; j < 16u; j++) y[j] = ladder(ld, c, x[j]);
            else if (type == F_COMB)
                comb_run(comb_buf[ch], cb, c, x, y);
            else if (type == F_FORMANT)
                formant_run(fm, c, x, y);
            else
                for (j = 0; j < 16u; j++) y[j] = svf_tick(sv, c, x[j], type);
        }
    }
}

/* the half-band's history moved on: the block's last 54 samples to the front */
static inline __attribute__((always_inline)) void hb_next(uint32_t ch)
{
    float *h = hb[ch];
    uint32_t j, ns = nst_blk * 16u;
    for (j = 0; j < HB_H; j++) h[j] = h[j + ns];
}

/* channel ch's chain over the block (a job for plat_cpu2_run: its own channel's states and output, nothing else
 * written) */
PLAT_RAM_CODE __attribute__((flatten)) static void chain_pass(uint32_t ch)
{
    chain_filt(ch);
    decimate(hb[ch], dout[ch], 0u, nst_blk * 8u);
    hb_next(ch);
}

/* a mono block on two cores: the filter on the first (filt_pass), then the half-band's outputs shared (dec_pass:
 * part 0 the first half, 1 the second, a job for plat_cpu2_run that writes only those outputs; 2 all of them), then
 * its history moved on (next_pass) */
PLAT_RAM_CODE __attribute__((flatten)) static void filt_pass(uint32_t ch) { chain_filt(ch); }
PLAT_RAM_CODE __attribute__((flatten)) static void dec_pass(uint32_t part)
{
    uint32_t h = nst_blk * 4u;
    decimate(hb[0], dout[0], part == 1u ? h : 0u, part == 0u ? h : 2u * h);
}
PLAT_RAM_CODE __attribute__((flatten)) static void next_pass(uint32_t ch) { hb_next(ch); }

/* 4. the output, 44.1 kHz: the amp and a CLEAN sub (out_pass); then the effects, LEVEL and PAN and the scope
 * (fx_pass). The voice's state in locals for the block (stores to l and r could be to anything, so the compiler reread
 * every global after each); what stays put (a settled sustain or velocity, LEVEL and PAN not moving) not worked out
 * again: the same numbers */
PLAT_RAM_CODE __attribute__((flatten)) static void out_pass(float *l, float *r, uint32_t n)
{
    uint32_t sbk, j, ns = n / SB, stg = stage, sph = sub_ph;
    int mono = K.mono, xfade = K.xfade, lin = K.lin, clean = (int)K.clean, est = 0, vst = 0, sep = (int)fx.sub;
    float e = env, vg = vel_g, vt = vel_t, sus = K.sus;
    for (sbk = 0; sbk < ns; sbk++) {
        const cstep_t *c = &cst[sbk];
        const float *outl = dout[0] + sbk * 8u, *outr = dout[1] + sbk * 8u;
        int csub = clean && c->subg > 0.0f;
        for (j = 0; j < 8u; j++) {
            float a, sl, sr, s = 0.0f;
            switch (stg) {
            case ST_A:
                if (lin) e += K.a_lin; else e += (1.3f - e) * K.a_k;
                if (e >= 1.0f) { e = 1.0f; stg = ST_D; }
                break;
            case ST_D:
                if (lin) { e -= K.d_lin; if (e <= sus) { e = sus; stg = ST_S; } }
                else { e = sus + (e - sus) * K.d_k; if (e - sus < 0.0001f) { e = sus; stg = ST_S; } }
                break;
            case ST_S:                   /* (settled: where the glide's step no longer moves it) */
                if (!est) {
                    float ne = e + (sus - e) * 0.002f;
                    est = ne == e;
                    e = ne;
                }
                break;
            case ST_R:
                if (lin) e -= K.r_lin; else e *= K.r_k;
                if (e <= 0.00002f) { e = 0.0f; stg = ST_IDLE; }
                break;
            default: e = 0.0f;
            }
            if (!vst) {
                float nv = vg + (vt - vg) * VEL_K;
                vst = nv == vg;
                vg = nv;
            }
            a = e * vg;
            sl = outl[j] * a;
            sr = mono ? sl : outr[j] * a;
            if (xfade) sr += (sl - sr) * (float)(sbk * SB + j + 1u) / (float)n;
            if (csub) {                  /* CLEAN: the sub past it all, on the amp (after the FX, when they're in) */
                sph += c->sub_inc * 2u;
                s = lookup(c->st, c->ssh, sph) * c->subk * a;
                if (!sep) {
                    sl += s;
                    sr += s;
                }
            }
            if (sep) sub_b[sbk * SB + j] = s;
            l[sbk * SB + j] = sl;
            r[sbk * SB + j] = sr;
        }
    }
    env = e;
    stage = stg;
    vel_g = vg;
    sub_ph = sph;
}

/* DIRT's curve and its integral (for ADAA), from the block's constants (fx_settings): SOFT 1.5u - 0.5u^3, held at
 * +-1 past +-1; HARD u held to +-1; TUBE, SOFT with its bottom half stretched (an: clipping at -1/an) */
static inline __attribute__((always_inline)) float dirt_F(float v, float an, float ian2, float off, float c2,
                                                          float c4)
{
    float w = v < 0.0f ? v * an : v, a = fm_fabsf(w), f = a >= 1.0f ? a - off : w * w * (c2 + c4 * w * w);
    return v < 0.0f ? f * ian2 : f;
}
static inline __attribute__((always_inline)) float dirt_c(float v, float an, float ian, float e1, float e3)
{
    float w = v < 0.0f ? v * an : v, y = w >= 1.0f ? 1.0f : w <= -1.0f ? -1.0f : w * (e1 + e3 * w * w);
    return v < 0.0f ? y * ian : y;
}

/* DIRT over a channel: the curve at the step's gain g (ADAA; where the last sample and this one are both on the
 * curve's flat, the flat itself: no divide) and its make-up k into w, TONE, TUBE's DC out; in at mx of it (its first
 * 10 %: no step as it starts) */
static inline __attribute__((always_inline)) void fx_dirt(float *x, fxc_t *s, uint32_t ns, const float *g,
                                                          const float *k, const float *mx, float *w)
{
    float v0 = s->v1, f0 = s->f1, an = FK.an, ian = FK.ian, ian2 = FK.ian2, off = FK.off, c2 = FK.c2, c4 = FK.c4;
    float e1 = FK.e1, e3 = FK.e3, nl = -ian;
    uint32_t sbk, j, i, n = ns * SB;
    ROLLED for (sbk = 0; sbk < ns; sbk++)
        ROLLED for (j = 0; j < SB; j++) {
            float v, f1, dd, y;
            i = sbk * SB + j;
            v = fm_clampf(x[i] * g[sbk], -DIRT_LIM, DIRT_LIM);
            f1 = dirt_F(v, an, ian2, off, c2, c4);
            dd = v - v0;
            if (v >= 1.0f && v0 >= 1.0f) y = 1.0f;
            else if (v <= nl && v0 <= nl) y = nl;
            else y = fm_fabsf(dd) > SH_EPS ? (f1 - f0) / dd : dirt_c(0.5f * (v + v0), an, ian, e1, e3);
            w[i] = y * k[sbk];
            v0 = v;
            f0 = f1;
        }
    s->v1 = v0;
    s->f1 = f0;
    if (FK.tone) {                       /* TONE: dark, a low-pass from 18 kHz down; bright, a shelf from 1.5 kHz */
        float t1 = s->t1, t2 = s->t2, a1 = FK.t[0], a2 = FK.t[1], a3 = FK.t[2], sh = FK.t[3];
        int dark = FK.tone == 1u;
        ROLLED for (i = 0; i < n; i++) {
            float y = w[i], v3 = y - t2, v1 = a1 * t1 + a2 * v3, v2 = t2 + a2 * t1 + a3 * v3;
            t1 = 2.0f * v1 - t1;
            t2 = 2.0f * v2 - t2;
            w[i] = dark ? v2 : y + sh * (y - 1.41421356f * v1 - v2);
        }
        s->t1 = t1;
        s->t2 = t2;
    }
    if (FK.tube) {                       /* TUBE: its DC out (10 Hz) */
        float px = s->dx, py = s->dy;
        ROLLED for (i = 0; i < n; i++) {
            float y = w[i] - px + 0.998575f * py;
            px = w[i];
            w[i] = py = y;
        }
        s->dx = px;
        s->dy = py;
    }
    ROLLED for (sbk = 0; sbk < ns; sbk++)
        ROLLED for (j = 0; j < SB; j++) {
            i = sbk * SB + j;
            x[i] += mx[sbk] * (w[i] - x[i]);
        }
}

/* PHASER over a channel: six first-order allpasses at the step's a, mx of them over the sound (0.5: the notches
 * whole) */
static inline __attribute__((always_inline)) void fx_phaser(float *x, float *z, uint32_t ns, const float *a,
                                                            const float *mx)
{
    float s0 = z[0], s1 = z[1], s2 = z[2], s3 = z[3], s4 = z[4], s5 = z[5], s6 = z[6];
    uint32_t sbk, j;
    ROLLED for (sbk = 0; sbk < ns; sbk++) {
        float k = a[sbk], m = mx[sbk], u = 1.0f + 0.4f * m;   /* (u: what the notches take, back) */
        ROLLED for (j = 0; j < SB; j++) {
            float in = x[sbk * SB + j], y0, y1, y2, y3, y4, y5;
            y0 = k * (in - s1) + s0;
            y1 = k * (y0 - s2) + s1;
            y2 = k * (y1 - s3) + s2;
            y3 = k * (y2 - s4) + s3;
            y4 = k * (y3 - s5) + s4;
            y5 = k * (y4 - s6) + s5;
            s0 = in;
            s1 = y0;
            s2 = y1;
            s3 = y2;
            s4 = y3;
            s5 = y4;
            s6 = y5;
            x[sbk * SB + j] = (in + m * (y5 - in)) * u;
        }
    }
    z[0] = s0;
    z[1] = s1;
    z[2] = s2;
    z[3] = s3;
    z[4] = s4;
    z[5] = s5;
    z[6] = s6;
}

/* CHORUS (or FLANGER) over a channel: its line fed from above 150 Hz (and its tap, FLANGER's feedback), the tap
 * gliding to each step's delay d a sample at a time, read between samples, added. (Each sample is written before
 * anything near it is read, 13 samples back at least: a job done again from the same states writes the same) */
static inline __attribute__((always_inline)) void fx_chorus(float *x, float *bf, fxc_t *s, uint32_t ns,
                                                            const float *d, uint32_t wi)
{
    float hz = s->chp, tap = s->cfb, dc = s->cd, cw = FK.cw, fb = FK.cfb, hi = FK.chi;
    uint32_t sbk, j;
    ROLLED for (sbk = 0; sbk < ns; sbk++) {
        float dd = (d[sbk] - dc) * 0.125f;
        ROLLED for (j = 0; j < SB; j++) {
            float in = x[sbk * SB + j], fr, a0;
            uint32_t di;
            hz += (in - hz) * CH_HPK;
            bf[wi] = in - hz + fb * tap + FX_DN;
            dc += dd;
            di = (uint32_t)(int32_t)dc;
            fr = dc - (float)(int32_t)di;
            a0 = bf[(wi - di) & (CH_N - 1u)];
            tap = a0 + fr * (bf[(wi - di - 1u) & (CH_N - 1u)] - a0);
            x[sbk * SB + j] = in - hi * (in - hz) + cw * tap;
            wi = (wi + 1u) & (CH_N - 1u);
        }
    }
    s->chp = hz;
    s->cfb = tap;
    s->cd = dc;
}

/* SQUASH, in three parts so the two channels' bands can be had on the two cores: (1) a channel's bands over the
 * block (120 Hz and 2.5 kHz apart, each the rest less the band below: the three sum to the sound) and their peaks
 * each step (the mid's and high's with a pole more below them: the band below barely in their levels); (2) the
 * gains, in the flash (sq_gains): each band's level from both channels' peaks, up at once, down at its release,
 * the gain that gives it; (3) a channel's bands at their gains, eased across each step */
static float sq_bd[2][3][NST_MAX * SB];  /* each channel's bands over the block */
static uint32_t sq_pk[2][NST_MAX][3];    /* their peaks a step (|x|'s bits, which order as |x| does) */
static float sq_g0[NST_MAX][3], sq_dg[NST_MAX][3];   /* each step's gains: where they start, their step a sample */

static inline __attribute__((always_inline)) void sq_split(const float *x, uint32_t c, uint32_t ns)
{
    fxc_t *s = &fxc[c];
    float a1 = s->s1[0], a2 = s->s1[1], b1 = s->s2[0], b2 = s->s2[1], z1 = s->sd[0], z2 = s->sd[1];
    float p1 = FK.s1[0], p2 = FK.s1[1], p3 = FK.s1[2], q1 = FK.s2[0], q2 = FK.s2[1], q3 = FK.s2[2];
    float *lo = sq_bd[c][0], *mi = sq_bd[c][1], *hi = sq_bd[c][2];
    uint32_t sbk, j;
    ROLLED for (sbk = 0; sbk < ns; sbk++) {
        uint32_t m0 = 0u, m1 = 0u, m2 = 0u, t;
        ROLLED for (j = 0; j < SB; j++) {
            uint32_t i = sbk * SB + j;
            float in = x[i], v3 = in - a2, v1 = p1 * a1 + p2 * v3, v2 = a2 + p2 * a1 + p3 * v3, rest, h;
            fm_bits_t u;
            a1 = 2.0f * v1 - a1;
            a2 = 2.0f * v2 - a2;
            rest = in - v2;
            lo[i] = v2;
            u.f = v2;
            t = u.u & 0x7FFFFFFFu;
            if (t > m0) m0 = t;
            v3 = rest - b2;
            v1 = q1 * b1 + q2 * v3;
            v2 = b2 + q2 * b1 + q3 * v3;
            b1 = 2.0f * v1 - b1;
            b2 = 2.0f * v2 - b2;
            mi[i] = v2;
            hi[i] = h = rest - v2;
            z1 += (v2 - z1) * 0.01695f;
            z2 += (h - z2) * 0.2995f;
            u.f = v2 - z1;
            t = u.u & 0x7FFFFFFFu;
            if (t > m1) m1 = t;
            u.f = h - z2;
            t = u.u & 0x7FFFFFFFu;
            if (t > m2) m2 = t;
        }
        sq_pk[c][sbk][0] = m0;
        sq_pk[c][sbk][1] = m1;
        sq_pk[c][sbk][2] = m2;
    }
    s->s1[0] = a1;
    s->s1[1] = a2;
    s->s2[0] = b1;
    s->s2[1] = b2;
    s->sd[0] = z1;
    s->sd[1] = z2;
}

static void sq_gains(uint32_t ns, uint32_t nch)
{
    uint32_t sbk, b;
    for (sbk = 0; sbk < ns; sbk++) {
        float dp = cst[sbk].fxa[2];
        for (b = 0; b < 3u; b++) {
            uint32_t m = sq_pk[0][sbk][b];
            float e = fx.env[b], p, lv, gd = 0.0f, gu = 0.0f, gt, g0;
            fm_bits_t u;
            if (nch > 1u && sq_pk[1][sbk][b] > m) m = sq_pk[1][sbk][b];
            u.u = m;
            p = u.f;
            e = p > e ? p : e + (p - e) * FK.sq_rl[b];
            fx.env[b] = e;
            lv = 6.0205999f * fm_log2f(e + 1e-9f);
            if (lv > SQ_TD) gd = (SQ_TD - lv) * FK.sq_dn;
            else if (lv < SQ_TU) gu = fm_minf((SQ_TU - lv) * FK.sq_up, SQ_UMAX) *
                                      fm_clampf((lv - SQ_GATE) * 0.05f, 0.0f, 1.0f);
            gt = 1.0f + dp * (fm_exp2f((gd + gu + SQ_MK[b]) * 0.16609640f) - 1.0f);
            g0 = fm_minf(gt, fx.g[b]);   /* (pulled down at once: the step's peak is already in the level) */
            sq_g0[sbk][b] = g0;
            sq_dg[sbk][b] = (gt - g0) * 0.125f;
            fx.g[b] = gt;
        }
    }
}

static inline __attribute__((always_inline)) void sq_apply(float *x, uint32_t c, uint32_t ns)
{
    const float *lo = sq_bd[c][0], *mi = sq_bd[c][1], *hi = sq_bd[c][2];
    uint32_t sbk, j;
    ROLLED for (sbk = 0; sbk < ns; sbk++) {
        float g0 = sq_g0[sbk][0], g1 = sq_g0[sbk][1], g2 = sq_g0[sbk][2];
        float d0 = sq_dg[sbk][0], d1 = sq_dg[sbk][1], d2 = sq_dg[sbk][2];
        ROLLED for (j = 0; j < SB; j++) {
            uint32_t i = sbk * SB + j;
            g0 += d0;
            g1 += d1;
            g2 += d2;
            x[i] = lo[i] * g0 + mi[i] * g1 + hi[i] * g2;
        }
    }
}

/* LOW CUT (12 dB an octave) and TILT (the lows one way, the highs the other, about 700 Hz) over a channel */
static inline __attribute__((always_inline)) void fx_eq(float *x, fxc_t *s, uint32_t n, uint32_t on)
{
    uint32_t i;
    if (on & FX_LOWCUT) {
        float a1 = s->lc[0], a2 = s->lc[1], c1 = FK.lc[0], c2 = FK.lc[1], c3 = FK.lc[2];
        ROLLED for (i = 0; i < n; i++) {
            float in = x[i], v3 = in - a2, v1 = c1 * a1 + c2 * v3, v2 = a2 + c2 * a1 + c3 * v3;
            a1 = 2.0f * v1 - a1;
            a2 = 2.0f * v2 - a2;
            x[i] = in - 1.41421356f * v1 - v2;
        }
        s->lc[0] = a1;
        s->lc[1] = a2;
    }
    if (on & FX_TILT) {
        float z = s->tl, k = FK.tl[0], gl = FK.tl[1], gh = FK.tl[2];
        ROLLED for (i = 0; i < n; i++) {
            float in = x[i];
            z += (in - z) * k;
            x[i] = z * gl + (in - z) * gh;
        }
        s->tl = z;
    }
}

/* REVERB at half the rate (22.05 kHz: what it rings with is damped from 3-6 kHz anyway): each pair of samples' middle,
 * at what goes in (eased to each step's), through a 1-2-1 filter into one sample; from above 200 Hz, through three
 * diffusers into four lines that feed each other (Hadamard), each damped; the left out of two of them, the right of
 * the others, back up to 44.1 kHz between samples (a sample later) */
static const uint16_t RV_OFF[7] = {0, 107, 186, 385, 774, 1241, 1788};
static inline __attribute__((always_inline)) void fx_reverb(float *l, float *r, uint32_t ns, uint32_t fed)
{
    uint32_t ix[7], k, sbk, j, pkb = 0u;
    float z[4], h0 = fx.rh[0], h1 = fx.rh[1], rs = fx.rs, dmp = FK.rv_d, out = FK.rv_out, m1 = fx.rm1;
    float yl = fx.ry[0], yr = fx.ry[1];
    fm_bits_t u;
    for (k = 0; k < 7u; k++) ix[k] = fx.ri[k];
    for (k = 0; k < 4u; k++) z[k] = fx.rl[k];
    ROLLED for (sbk = 0; sbk < ns; sbk++) {
        float t = fed ? cst[sbk].fxa[3] : 0.0f, ds = (t * t - rs) * 0.125f;
        ROLLED for (j = 0; j < SB; j += 2u) {
            uint32_t i = sbk * SB + j;
            float x, x0, x1, a, b, c, e, nl, nr;
            rs += ds;
            x0 = 0.5f * (l[i] + r[i]) * rs;
            rs += ds;
            x1 = 0.5f * (l[i + 1u] + r[i + 1u]) * rs;
            x = 0.25f * (m1 + x0 + x0 + x1);
            m1 = x1;
            h0 += (x - h0) * RV_HPK;
            x -= h0;
            h1 += (x - h1) * RV_HPK;
            x -= h1;
            for (k = 0; k < 3u; k++) {
                float *d = rv_buf + RV_OFF[k], y = d[ix[k]] - RV_DG[k] * x;
                d[ix[k]] = x + RV_DG[k] * y;
                x = y;
            }
            for (k = 0; k < 4u; k++) z[k] += (rv_buf[RV_OFF[3u + k] + ix[3u + k]] - z[k]) * dmp;
            a = z[0] + z[1];
            b = z[0] - z[1];
            c = z[2] + z[3];
            e = z[2] - z[3];
            rv_buf[RV_OFF[3] + ix[3]] = x + (a + c) * FK.rv_g[0] + FX_DN;
            rv_buf[RV_OFF[4] + ix[4]] = (b + e) * FK.rv_g[1] - x + FX_DN;
            rv_buf[RV_OFF[5] + ix[5]] = x + (a - c) * FK.rv_g[2] + FX_DN;
            rv_buf[RV_OFF[6] + ix[6]] = (b - e) * FK.rv_g[3] - x + FX_DN;
            for (k = 0; k < 7u; k++)
                if (++ix[k] == RV_LEN[k]) ix[k] = 0u;
            nl = (z[0] + z[2]) * out;
            nr = (z[1] + z[3]) * out;
            l[i] += 0.5f * (yl + nl);
            r[i] += 0.5f * (yr + nr);
            l[i + 1u] += nl;
            r[i + 1u] += nr;
            yl = nl;
            yr = nr;
            u.f = nl;
            if ((u.u & 0x7FFFFFFFu) > pkb) pkb = u.u & 0x7FFFFFFFu;
        }
    }
    for (k = 0; k < 7u; k++) fx.ri[k] = ix[k];
    for (k = 0; k < 4u; k++) fx.rl[k] = z[k];
    fx.rh[0] = h0;
    fx.rh[1] = h1;
    fx.rs = rs;
    fx.rm1 = m1;
    fx.ry[0] = yl;
    fx.ry[1] = yr;
    u.u = pkb;
    dv.rv_pk = u.f;
}

/* DIRT's make-up at d (0..1, its gain g): a peak of 0.4 kept where it was, less as it fills the wave in (about as
 * loud through the knob's middle as at its ends: within 2 dB on ORIGIN), a little less for TUBE's bigger bottom */
static float dirt_k(float d, float g)
{
    float v = g * DIRT_A0;
    return DIRT_A0 * fm_exp2f(-1.2f * d - 1.38f * d * (1.0f - d)) * (FK.tube ? 0.89f : 1.0f) /
           (v >= 1.0f ? 1.0f : v * (FK.e1 + FK.e3 * v * v));
}

/* the block's effects, before their samples (in the flash: a step at a time, not a sample): st0, the sound is in
 * stereo coming in; st1, after CHORUS. A channel's states start, as it goes stereo, where the left's are; an effect
 * coming in starts from rest (DIRT from where the sound is). Then each step's numbers: DIRT's gain, make-up and how
 * much of it is in; the PHASER's allpasses and depth; CHORUS's two delays (their LFOs move on) */
static struct {
    float dg[NST_MAX], dk[NST_MAX], dm[NST_MAX];   /* DIRT */
    float pa[NST_MAX], pm[NST_MAX];      /* PHASER */
    float cd[2][NST_MAX];                /* CHORUS */
    uint32_t st0, st1, n;
    float *x[2];                         /* the block's two channels (the jobs take a channel's number alone) */
} fs;

static void fx_prep(float *l, float *r, uint32_t n)
{
    uint32_t ns = n / SB, on = FK.on, sbk, j, c, b;
    fs.x[0] = l;
    fs.x[1] = r;
    fs.n = n;
    fs.st0 = !K.mono || K.xfade;
    fs.st1 = fs.st0 || (on & FX_CHORUS);
    if (fs.st0 && !fx.st0) {             /* DIRT's and the PHASER's */
        fxc[1].v1 = fxc[0].v1;
        fxc[1].f1 = fxc[0].f1;
        fxc[1].t1 = fxc[0].t1;
        fxc[1].t2 = fxc[0].t2;
        fxc[1].dx = fxc[0].dx;
        fxc[1].dy = fxc[0].dy;
        for (j = 0; j < 7u; j++) fxc[1].ap[j] = fxc[0].ap[j];
    }
    if (fs.st1 && !fx.st1) {             /* SQUASH's, LOW CUT's, TILT's */
        for (j = 0; j < 2u; j++) {
            fxc[1].s1[j] = fxc[0].s1[j];
            fxc[1].s2[j] = fxc[0].s2[j];
            fxc[1].sd[j] = fxc[0].sd[j];
            fxc[1].lc[j] = fxc[0].lc[j];
        }
        fxc[1].tl = fxc[0].tl;
    }
    fx.st0 = fs.st0;
    fx.st1 = fs.st1;
    if (on & FX_DIRT) {
        for (sbk = 0; sbk < ns; sbk++) {
            float d = cst[sbk].fxa[0];
            fs.dg[sbk] = fm_exp2f(6.0f * d);   /* 0 .. 36 dB */
            fs.dk[sbk] = dirt_k(d, fs.dg[sbk]);
            fs.dm[sbk] = fm_minf(1.0f, 10.0f * d);
        }
        for (c = 0; c < 2u; c++) {
            if (!(fx.was & FX_DIRT)) {   /* starting: from where the sound is */
                fxc[c].v1 = fm_clampf(l[0] * fs.dg[0], -DIRT_LIM, DIRT_LIM);
                fxc[c].t1 = fxc[c].t2 = fxc[c].dx = fxc[c].dy = 0.0f;
            }
            if (!(fx.was & FX_DIRT) || fx.dt != FK.dt)   /* (a new curve: its integral where the sound is) */
                fxc[c].f1 = dirt_F(fxc[c].v1, FK.an, FK.ian2, FK.off, FK.c2, FK.c4);
        }
        fx.dt = FK.dt;
    }
    if (on & FX_PHASER) {                /* its LFO a smoothed triangle, the sweep in octaves */
        float f = 0.0f;
        for (sbk = 0; sbk < ns; sbk++) {
            float p = fx.ph + FK.ph_inc, t, sm, wv, T;
            if (p >= 1.0f) p -= 1.0f;
            fx.ph = p;
            t = 1.0f - 4.0f * fm_fabsf(p - 0.5f);
            sm = t * (1.5f - 0.5f * t * t);
            f = PH_LO * fm_exp2f(PH_OCT * 0.5f * (1.0f + sm));
            wv = f * (FM_PI / FS);
            T = wv * (1.0f + wv * wv * (0.33333333f + wv * wv * 0.13333333f));   /* tan */
            fs.pa[sbk] = (T - 1.0f) / (T + 1.0f);
            fs.pm[sbk] = 0.5f * cst[sbk].fxa[1];
        }
        dv.ph_hz = f;
        if (!(fx.was & FX_PHASER))
            for (c = 0; c < 2u; c++)
                for (j = 0; j < 7u; j++) fxc[c].ap[j] = 0.0f;
    }
    if (on & FX_CHORUS) {                /* the right's LFO a quarter (FLANGER) or half (CHORUS) behind */
        for (sbk = 0; sbk < ns; sbk++) {
            float p = fx.ch + FK.ch_inc;
            if (p >= 1.0f) p -= 1.0f;
            fx.ch = p;
            for (c = 0; c < 2u; c++) {
                float q = c ? p + FK.coff : p, t, sm;
                if (q >= 1.0f) q -= 1.0f;
                t = 1.0f - 4.0f * fm_fabsf(q - 0.5f);
                sm = t * (1.5f - 0.5f * t * t);
                fs.cd[c][sbk] = FK.cdm * fm_exp2f(FK.cdx * sm);
            }
        }
        if (!(fx.was & FX_CHORUS)) {     /* starting: the lines empty, the taps where they'll be */
            for (j = 0; j < CH_N; j++) ch_buf[0][j] = ch_buf[1][j] = 0.0f;
            for (c = 0; c < 2u; c++) {
                fxc[c].chp = fxc[c].cfb = 0.0f;
                fxc[c].cd = fs.cd[c][0];
            }
        }
    }
    if ((on & FX_SQUASH) && !(fx.was & FX_SQUASH)) {   /* starting: the bands at rest, the gains at 1 */
        for (c = 0; c < 2u; c++)
            for (j = 0; j < 2u; j++) fxc[c].s1[j] = fxc[c].s2[j] = fxc[c].sd[j] = 0.0f;
        for (b = 0; b < 3u; b++) {
            fx.env[b] = 0.0f;
            fx.g[b] = 1.0f;
        }
    }
    for (c = 0; c < 2u; c++) {
        if ((on & FX_LOWCUT) && !(fx.was & FX_LOWCUT)) fxc[c].lc[0] = fxc[c].lc[1] = 0.0f;
        if ((on & FX_TILT) && !(fx.was & FX_TILT)) fxc[c].tl = l[0];
    }
    if ((on & FX_SUBMONO) && !(fx.was & FX_SUBMONO)) fx.sm[0] = fx.sm[1] = 0.0f;
    fx.was = on;
}

/* a channel's effects, in two parts with SQUASH's gains between them (two channels: the right on the second core,
 * a job each; each touches only its own channel's sound, states, scratch and line): (a) DIRT and the PHASER,
 * (b) CHORUS and SQUASH's bands, (c) SQUASH's gains on them, the CLEAN sub joining, LOW CUT and TILT */
PLAT_RAM_CODE __attribute__((flatten)) static void fx_a(uint32_t c)
{
    static float w[2][NST_MAX * SB];     /* (static: the audio interrupt's stack is small) */
    uint32_t ns = fs.n / SB;
    if (FK.on & FX_DIRT) fx_dirt(fs.x[c], &fxc[c], ns, fs.dg, fs.dk, fs.dm, w[c]);
    if (FK.on & FX_PHASER) fx_phaser(fs.x[c], fxc[c].ap, ns, fs.pa, fs.pm);
}

PLAT_RAM_CODE __attribute__((flatten)) static void fx_b(uint32_t c)
{
    uint32_t ns = fs.n / SB;
    if (FK.on & FX_CHORUS) fx_chorus(fs.x[c], ch_buf[c], &fxc[c], ns, fs.cd[c], fx.cw);
    if (FK.on & FX_SQUASH) sq_split(fs.x[c], c, ns);
}

PLAT_RAM_CODE __attribute__((flatten)) static void fx_c(uint32_t c)
{
    float *x = fs.x[c];
    uint32_t n = fs.n, i;
    if (FK.on & FX_SQUASH) sq_apply(x, c, n / SB);
    if (fx.sub)                          /* the CLEAN sub joins */
        ROLLED for (i = 0; i < n; i++) x[i] += sub_b[i];
    if (FK.on & (FX_LOWCUT | FX_TILT)) fx_eq(x, &fxc[c], n, FK.on);
}

static void fx_job1(uint32_t c)          /* the right's (a) and (b), as one job (in the flash: it calls the RAM) */
{
    if (fs.st0 && (FK.on & (FX_DIRT | FX_PHASER))) PLAT_FAR(fx_a)(c);
    PLAT_FAR(fx_b)(c);
}

/* SUB MONO, REVERB (it rings on, unfed, until its tail has died), then LEVEL and PAN (eased across each step's 8
 * samples), the peak and the scope. st: the sound is in stereo, as it goes */
PLAT_RAM_CODE __attribute__((flatten)) static void fx_out(float *l, float *r, uint32_t n)
{
    uint32_t ns = n / SB, on = FK.on, sbk, j, i, st = fs.st1, sw = scope_w, pkb = 0, b;
    float p0 = ph0, ogl = out_gl, ogr = out_gr, outg = K.outg;
    float *scope = dsp_scope;
    fm_bits_t u;
    if ((on & FX_SUBMONO) && st) {       /* SUB MONO: the sides below its frequency out */
        float a1 = fx.sm[0], a2 = fx.sm[1], c1 = FK.sm[0], c2 = FK.sm[1], c3 = FK.sm[2];
        ROLLED for (i = 0; i < n; i++) { /* (the side less its high-pass: its lows, 12 dB an octave) */
            float sd = 0.5f * (l[i] - r[i]), v3 = sd - a2, v1 = c1 * a1 + c2 * v3, v2 = a2 + c2 * a1 + c3 * v3;
            a1 = 2.0f * v1 - a1;
            a2 = 2.0f * v2 - a2;
            v2 += 1.41421356f * v1;
            l[i] -= v2;
            r[i] += v2;
        }
        fx.sm[0] = a1;
        fx.sm[1] = a2;
    }
    if ((on & FX_REVERB) || fx.rv_left) {
        if (!st)
            ROLLED for (i = 0; i < n; i++) r[i] = l[i];
        st = 1u;
        fx_reverb(l, r, ns, on & FX_REVERB);
        fx.rv_left = on & FX_REVERB ? FK.rv_tail : fx.rv_left - 1u;
    }
    ROLLED for (sbk = 0; sbk < ns; sbk++) {   /* LEVEL and PAN, the peak, the scope */
        const cstep_t *c0 = &cst[sbk];
        float gl1 = c0->gl1, gr1 = c0->gr1, pinc = c0->pinc, kl = ogl * outg, kr = ogr * outg;
        int ease = gl1 != ogl || gr1 != ogr;
        ROLLED for (j = 0; j < 8u; j++) {
            float sl = l[sbk * SB + j], sr = st ? r[sbk * SB + j] : sl;
            if (ease) {                  /* (eased across the step's 8 samples) */
                float t = (float)(j + 1u) * 0.125f;
                sl *= (ogl + (gl1 - ogl) * t) * outg;
                sr *= (ogr + (gr1 - ogr) * t) * outg;
            } else {                     /* (as eased from a gain to itself) */
                sl *= kl;
                sr *= kr;
            }
            l[sbk * SB + j] = sl;
            r[sbk * SB + j] = sr;
            u.f = sl;                    /* the peak: |x|'s bits order as |x| does */
            b = u.u & 0x7FFFFFFFu;
            if (b > pkb) pkb = b;
            u.f = sr;
            b = u.u & 0x7FFFFFFFu;
            if (b > pkb) pkb = b;
            scope[sw] = 0.5f * (sl + sr);
            p0 += pinc;
            if (p0 >= 1.0f) { p0 -= 1.0f; dv.wrap_at = sw; }
            sw = (sw + 1u) & (DSP_SCOPE - 1u);
        }
        ogl = gl1;
        ogr = gr1;
    }
    ph0 = p0;
    scope_w = sw;
    out_gl = ogl;
    out_gr = ogr;
    u.u = pkb;
    K.pk = u.f;
}

/* the passes, on one core or two. The second core takes the upper voices, then the right channel, while this one does
 * the rest; a job it can't take, or drops (given up: cpu2_fallback), is done here, from the state before it */
#ifndef FM1B_CPU2
#define FM1B_CPU2 0
#endif
static int cores2;
void dsp_cores(int two) { cores2 = two; }

/* the CPU page's timings: a stamp at each part's end (plat_ticks24), each part's share of the block averaged over
 * ~0.2 s (only where the platform's ticks are: an app build) */
#if FM1B_CPU2
static uint32_t stamp[DSP_PR_N + 1];
#define STAMP(k) (stamp[k] = plat_ticks24())
#else
#define STAMP(k) ((void)0)
#endif

static void passes(float *l, float *r, uint32_t n)
{
    int on2 = 0;
#if FM1B_CPU2
    static float wait_avg;
    uint32_t keep[2][3][DSP_NUNI], o, v, j, t0, waited = 0;
    lad_t lk;
    svf_t sk;
    dcb_t dk;
    shs_t shk;
    fmt_t fk;
    comb_t ck;
    fxc_t fck;
    float hk[HB_H];
    static float rk[NST_MAX * SB];       /* (the right's sound before an effects job: static, the stack is small) */
#endif
    one_bus = !(UPPER(0) < osc[0].n || UPPER(1) < osc[1].n);   /* (one voice each: all on the first core) */
    PLAT_FAR(ctl_pass)(n);
    STAMP(DSP_PR_CTL + 1);
#if FM1B_CPU2
    if (cores2 && plat_cpu2_on() && !one_bus) {
        for (o = 0; o < 2u; o++)
            for (v = UPPER(o); v < osc[o].n; v++) {
                keep[o][0][v] = osc[o].ph[v];
                keep[o][1][v] = osc[o].sph[v];
                keep[o][2][v] = osc[o].mph[v];
            }
        on2 = plat_cpu2_run(osc_pass, 1u);
    }
#endif
    PLAT_FAR(osc_pass)(0u);
    STAMP(DSP_PR_OSC + 1);
#if FM1B_CPU2
    if (on2) {
        t0 = plat_ticks24();
        if (plat_cpu2_wait() != 0) {     /* dropped: its voices' phases as they were */
            for (o = 0; o < 2u; o++)
                for (v = UPPER(o); v < osc[o].n; v++) {
                    osc[o].ph[v] = keep[o][0][v];
                    osc[o].sph[v] = keep[o][1][v];
                    osc[o].mph[v] = keep[o][2][v];
                }
            on2 = 0;
        }
        waited += plat_ticks24() - t0;
    }
#endif
    if (!on2 && !one_bus) PLAT_FAR(osc_pass)(1u);
    STAMP(DSP_PR_OSCW + 1);
    on2 = 0;
    if (K.mono) {                        /* the filter here, the half-band's outputs shared */
        PLAT_FAR(filt_pass)(0u);
#if FM1B_CPU2
        if (cores2 && plat_cpu2_on()) on2 = plat_cpu2_run(dec_pass, 1u);
#endif
        PLAT_FAR(dec_pass)(on2 ? 0u : 2u);
        STAMP(DSP_PR_CHAIN + 1);
#if FM1B_CPU2
        if (on2) {
            t0 = plat_ticks24();
            if (plat_cpu2_wait() != 0) on2 = 0;   /* dropped: its outputs here (it wrote nothing else) */
            waited += plat_ticks24() - t0;
            if (!on2) PLAT_FAR(dec_pass)(1u);
        }
#endif
        PLAT_FAR(next_pass)(0u);
    } else {
#if FM1B_CPU2
        if (cores2 && plat_cpu2_on()) {
            lk = lad[1];
            sk = svf[1];
            dk = dcb[1];
            shk = shs[1];
            fk = fmt[1];
            ck = comb[1];                /* (COMB's delay lines: their indexes alone, as COMB_N says) */
            for (j = 0; j < HB_H; j++) hk[j] = hb[1][j];
            on2 = plat_cpu2_run(chain_pass, 1u);
        }
#endif
        PLAT_FAR(chain_pass)(0u);
        STAMP(DSP_PR_CHAIN + 1);
#if FM1B_CPU2
        if (on2) {
            t0 = plat_ticks24();
            if (plat_cpu2_wait() != 0) { /* dropped: the right's filter and half-band as they were */
                lad[1] = lk;
                svf[1] = sk;
                dcb[1] = dk;
                shs[1] = shk;
                fmt[1] = fk;
                comb[1] = ck;
                for (j = 0; j < HB_H; j++) hb[1][j] = hk[j];
                on2 = 0;
            }
            waited += plat_ticks24() - t0;
        }
#endif
        if (!on2) PLAT_FAR(chain_pass)(1u);
    }
    STAMP(DSP_PR_CHAINW + 1);
    PLAT_FAR(out_pass)(l, r, n);
    STAMP(DSP_PR_OUT + 1);
    fx_prep(l, r, n);                    /* the effects: a channel's on each core, when there are two */
    {
        uint32_t on = FK.on, i;
        if (!fs.st0 && (on & (FX_DIRT | FX_PHASER))) PLAT_FAR(fx_a)(0u);   /* mono coming in: once */
        if (!fs.st0 && fs.st1)           /* CHORUS makes two from here */
            for (i = 0; i < n; i++) r[i] = l[i];
        if (on & (FX_DIRT | FX_PHASER | FX_CHORUS | FX_SQUASH)) {
            on2 = 0;
#if FM1B_CPU2
            if (fs.st1 && cores2 && plat_cpu2_on()) {
                fck = fxc[1];
                for (i = 0; i < n; i++) rk[i] = r[i];
                on2 = plat_cpu2_run(fx_job1, 1u);
            }
#endif
            if (fs.st0 && (on & (FX_DIRT | FX_PHASER))) PLAT_FAR(fx_a)(0u);
            if (on & (FX_CHORUS | FX_SQUASH)) PLAT_FAR(fx_b)(0u);
#if FM1B_CPU2
            if (on2) {
                t0 = plat_ticks24();
                if (plat_cpu2_wait() != 0) { /* dropped: the right's sound and states as they were */
                    fxc[1] = fck;
                    for (i = 0; i < n; i++) r[i] = rk[i];
                    on2 = 0;
                }
                waited += plat_ticks24() - t0;
            }
#endif
            if (!on2 && fs.st1) fx_job1(1u);
            if (on & FX_CHORUS) fx.cw = (fx.cw + n) & (CH_N - 1u);
        }
        if (on & FX_SQUASH) sq_gains(n / SB, 1u + fs.st1);
        if ((on & (FX_SQUASH | FX_LOWCUT | FX_TILT)) || fx.sub) {
            on2 = 0;
#if FM1B_CPU2
            if (fs.st1 && cores2 && plat_cpu2_on()) {
                fck = fxc[1];
                for (i = 0; i < n; i++) rk[i] = r[i];
                on2 = plat_cpu2_run(fx_c, 1u);
            }
#endif
            PLAT_FAR(fx_c)(0u);
#if FM1B_CPU2
            if (on2) {
                t0 = plat_ticks24();
                if (plat_cpu2_wait() != 0) {
                    fxc[1] = fck;
                    for (i = 0; i < n; i++) r[i] = rk[i];
                    on2 = 0;
                }
                waited += plat_ticks24() - t0;
            }
#endif
            if (!on2 && fs.st1) PLAT_FAR(fx_c)(1u);
        }
    }
    PLAT_FAR(fx_out)(l, r, n);
    STAMP(DSP_PR_FX + 1);
#if FM1B_CPU2                            /* SETUP's WAITS: the share of the block's time spent waiting, over ~0.2 s */
    wait_avg += ((float)waited * (100.0f * FS / (float)PLAT_TICKS_PER_US / 1e6f) / (float)n - wait_avg) * 0.015f;
    dv.wait_pct = wait_avg;
#endif
}

/* the block's settings from the patch: the shapes to play (unless the UI is half way through changing one), their
 * speeds, the routes, the knobs' laws (exp, pow, cos and sin, in the flash). Worked out again only when the patch or
 * the tempo differ from the last time, word for word (the UI writes P a byte at a time, from anywhere): the same
 * settings, ~200 words compared instead */
static patch_t p_seen __attribute__((aligned(4)));
static float bpm_seen;
static int seen, mono_p;

static int patch_seen(void)
{
    const uint32_t *a = (const uint32_t *)(const void *)&P, *b = (const uint32_t *)(const void *)&p_seen;
    const uint8_t *ab = (const uint8_t *)(const void *)&P, *bb = (const uint8_t *)(const void *)&p_seen;
    uint32_t k, d = 0;
    for (k = 0; k < sizeof(patch_t) / 4u; k++) d |= a[k] ^ b[k];
    for (k = sizeof(patch_t) & ~3u; k < sizeof(patch_t); k++) d |= (uint32_t)(ab[k] ^ bb[k]);
    return d == 0u;
}

/* the effects' laws */
float dsp_rate_hz(uint32_t rate) { return 0.1f * fm_exp2f((float)(int32_t)rate / 100.0f * 6.6438562f); }   /* x 100 */
float dsp_size_s(uint32_t size) { return 0.25f * fm_exp2f((float)(int32_t)size / 100.0f * 3.3219281f); }   /* x 10 */
float dsp_lowcut_hz(uint32_t v) { return 20.0f * fm_exp2f((float)(int32_t)v / 100.0f * 5.6438562f); }   /* x 50 */
float dsp_submono_hz(uint32_t v) { return 40.0f * fm_exp2f((float)(int32_t)v / 100.0f * 3.3219281f); }   /* 120: 48 */
float dsp_tilt_db(int32_t v) { return (float)v * 0.06f; }
float dsp_sqtime_x(uint32_t v) { return fm_exp2f((float)(int32_t)v / 100.0f * 3.0f); }

/* a TPT state-variable filter's coefficients for fc (Q 1/sqrt 2): a1, a2, a3 */
static void svf_set(float fc, float *a)
{
    float g = fm_tanf(FM_PI * fm_minf(fc, 0.45f * FS) / FS);
    a[0] = 1.0f / (1.0f + g * (g + 1.41421356f));
    a[1] = g * a[0];
    a[2] = g * a[1];
}

static uint32_t pct(uint32_t v) { return v <= 100u ? v : 100u; }

/* the effects' settings for the block: which are in (a knob up, or the matrix moving it), their laws */
static void fx_settings(void)
{
    uint32_t on = 0u, b;
    float t = (float)clamp(P.tone, -100, 100) / 100.0f, c = (float)(int32_t)pct(P.chorus) / 100.0f, x, rt;
    FK.a[0] = (float)(int32_t)pct(P.dirt) / 100.0f;
    FK.a[1] = (float)(int32_t)pct(P.phaser) / 100.0f;
    FK.a[2] = (float)(int32_t)pct(P.sqdepth) / 100.0f;
    FK.a[3] = (float)(int32_t)pct(P.reverb) / 100.0f;
    if (P.dirt || (dmask & DM(D_DIRT))) on |= FX_DIRT;
    if (P.phaser || (dmask & DM(D_PHASER))) on |= FX_PHASER;
    if (P.chorus) on |= FX_CHORUS;
    if (P.sqdepth || (dmask & DM(D_SQUASH))) on |= FX_SQUASH;
    if (P.lowcut) on |= FX_LOWCUT;
    if (P.tilt) on |= FX_TILT;
    if (P.submono) on |= FX_SUBMONO;
    if (P.reverb || (dmask & DM(D_REVERB))) on |= FX_REVERB;
    FK.on = on;
    FK.dt = P.dtype < DT_N ? P.dtype : DT_SOFT;
    if (FK.dt == DT_HARD) {              /* DIRT's curve: HARD's, else SOFT's (TUBE's top half) */
        FK.off = 0.5f;
        FK.c2 = 0.5f;
        FK.c4 = 0.0f;
        FK.e1 = 1.0f;
        FK.e3 = 0.0f;
    } else {
        FK.off = 0.375f;
        FK.c2 = 0.75f;
        FK.c4 = -0.125f;
        FK.e1 = 1.5f;
        FK.e3 = -0.5f;
    }
    FK.tube = FK.dt == DT_TUBE;
    FK.an = FK.tube ? TUBE_A : 1.0f;
    FK.ian = 1.0f / FK.an;
    FK.ian2 = FK.ian * FK.ian;
    FK.tone = P.tone < 0 ? 1u : P.tone > 0 ? 2u : 0u;
    svf_set(FK.tone == 1u ? 18000.0f * fm_exp2f(4.7f * t) : 1500.0f, FK.t);   /* dark: 18 kHz .. 690 Hz */
    FK.t[3] = t;                         /* bright: up to +6 dB */
    FK.ph_inc = dsp_rate_hz(P.phrate) * STEP_DT;
    if (P.cmode == CM_FLANGER) {         /* 0.3 .. 4 ms, a third as fast, feeding back */
        FK.ch_inc = dsp_rate_hz(P.crate) * STEP_DT * (1.0f / 3.0f);
        FK.cdm = 0.0011f * FS;
        FK.cdx = 1.87f;
        FK.chi = 0.5f * fm_minf(1.0f, 3.0f * c);
        FK.cfb = 0.5f * c;
        FK.cw = FK.chi * (1.0f - FK.cfb);   /* (its feedback's peaks back to 1) */
        FK.coff = 0.25f;
    } else {                             /* 12 ms, give or take 0.5 .. 3 */
        FK.ch_inc = dsp_rate_hz(P.crate) * STEP_DT;
        FK.cdm = 0.012f * FS;
        FK.cdx = fm_log2f(1.0f + (0.0005f + 0.0025f * c) / 0.012f);
        FK.cw = 0.6f * fm_minf(1.0f, 2.0f * c);
        FK.cfb = 0.0f;
        FK.chi = 0.0f;
        FK.coff = 0.5f;
    }
    svf_set(120.0f, FK.s1);
    svf_set(2500.0f, FK.s2);
    x = dsp_sqtime_x(P.sqtime);
    for (b = 0; b < 3u; b++) FK.sq_rl[b] = 1.0f - fm_expf(-STEP_DT / (SQ_RL[b] * x));
    FK.sq_up = 0.76f * (float)(int32_t)(100u - pct(P.squp)) / 100.0f;      /* 4:1 */
    FK.sq_dn = 0.98485f * (float)(int32_t)(100u - pct(P.sqdown)) / 100.0f;  /* 66:1 */
    svf_set(dsp_lowcut_hz(P.lowcut), FK.lc);
    svf_set(dsp_submono_hz(P.submono), FK.sm);
    FK.tl[0] = 1.0f - fm_expf(-FM_TWO_PI * 700.0f / FS);
    FK.tl[1] = fm_db2lin(-dsp_tilt_db(P.tilt));
    FK.tl[2] = fm_db2lin(dsp_tilt_db(P.tilt));
    rt = dsp_size_s(P.size);             /* each line loses 60 dB in SIZE's time; the highs sooner, more so big */
    for (b = 0; b < 4u; b++) FK.rv_g[b] = 0.5f * fm_exp2f(-9.9657843f * (float)RV_LEN[3u + b] / (rt * 0.5f * FS));
    FK.rv_d = 1.0f - fm_expf(-FM_TWO_PI * 6000.0f * fm_exp2f(-(float)(int32_t)pct(P.size) / 100.0f) / (0.5f * FS));
    FK.rv_out = RV_OUT;
    FK.rv_tail = (uint32_t)(int32_t)(rt * 1.5f * FS / 128.0f) + 2u;
    fx.sub = (on & FX_PRE) && P.sub_clean;
}

/* for the screen: DIRT's curve now (the knob and the matrix's move: in at its first 10 %, as the sound) */
void dsp_dirt_view(const float *x, float *y, uint32_t n)
{
    float d = FK.a[0], g, k, mx;
    uint32_t i;
    if (dmask & DM(D_DIRT)) d = fm_clampf(d + mod_v[D_DIRT], 0.0f, 1.0f);
    g = fm_exp2f(6.0f * d);
    k = dirt_k(d, g);
    mx = fm_minf(1.0f, 10.0f * d);
    for (i = 0; i < n; i++) {
        float c = dirt_c(fm_clampf(x[i] * g, -DIRT_LIM, DIRT_LIM), FK.an, FK.ian, FK.e1, FK.e3) * k;
        y[i] = x[i] + mx * (c - x[i]);
    }
}

/* the PHASER's gain at hz: the six allpasses at the sweep's place now, its depth now */
float dsp_phaser_mag(float hz)
{
    float m = FK.a[1], wv = dv.ph_hz * (FM_PI / FS), T, a, w, cw, sw, nr, ni, dr, di, q, ar, ai, pr = 1.0f, pi = 0.0f;
    uint32_t i;
    if (dmask & DM(D_PHASER)) m = fm_clampf(m + mod_v[D_PHASER], 0.0f, 1.0f);
    m *= 0.5f;
    T = fm_tanf(wv);
    a = (T - 1.0f) / (T + 1.0f);
    w = FM_TWO_PI * fm_minf(hz, 0.5f * FS) / FS;
    cw = fm_cosf(w);
    sw = fm_sinf(w);
    nr = a + cw;                         /* (a + e^-jw) / (1 + a e^-jw) */
    ni = -sw;
    dr = 1.0f + a * cw;
    di = -a * sw;
    q = 1.0f / (dr * dr + di * di);
    ar = (nr * dr + ni * di) * q;
    ai = (ni * dr - nr * di) * q;
    for (i = 0; i < 6u; i++) {           /* to the sixth */
        float t = pr * ar - pi * ai;
        pi = pr * ai + pi * ar;
        pr = t;
    }
    return fm_sqrtf((1.0f - m + m * pr) * (1.0f - m + m * pr) + m * pi * m * pi);
}

/* LOW CUT's and TILT's gain at hz */
float dsp_eq_mag(float hz)
{
    float g = 1.0f;
    if (P.lowcut) {
        float q = hz / dsp_lowcut_hz(P.lowcut), q4 = q * q * q * q;
        g = fm_sqrtf(q4 / (1.0f + q4));
    }
    if (P.tilt) {
        float q = hz / 700.0f, gl = fm_db2lin(-dsp_tilt_db(P.tilt)), gh = fm_db2lin(dsp_tilt_db(P.tilt));
        float re = (gl + gh * q * q) / (1.0f + q * q), im = q * (gh - gl) / (1.0f + q * q);
        g *= fm_sqrtf(re * re + im * im);
    }
    return g;
}

static void block_settings(void)
{
    uint32_t j, v, g;
    float glide_s = dsp_glide_law(P.glide), a_t = dsp_time_law(P.a, 1), d_t = dsp_time_law(P.d, 0);
    float r_t = dsp_time_law(P.r, 0), mixb = (float)P.mix / 100.0f * (FM_PI * 0.5f), dx = (float)P.drive / 100.0f;
    for (g = 0; g < G_N && !dsp_shape_busy; g++) {
        const shape_t *u = &P.g[g];
        int lfo = G_IS_LFO(g);
        if (!shape_valid(u, lfo)) continue;   /* (keep the last good one) */
        if (STOCK_RANDOM(u->stock) && play_stock[g] == u->stock) {   /* rolled levels kept: the timing only */
            for (j = 2; j < 12u; j++) ((uint8_t *)&play[g])[j] = ((const uint8_t *)u)[j];
            continue;
        }
        play[g] = *u;
        if (u->stock) stock_get(u->stock, lfo, &play[g]);
        play_stock[g] = STOCK_RANDOM(u->stock) ? u->stock : 0xFFu;
    }
    for (g = 0; g < G_N; g++) {
        const shape_t *u = &play[g];
        if (!G_IS_LFO(g)) {              /* an ENV's length; KEY's is C2's (the step scales it) */
            float len = u->mode == TM_SYNC ? DIV_BEATS[u->div < NDIV ? u->div : 8u] * 60.0f / bpm_v : env_len_s(u->rate);
            K.gdx[g] = (float)SHP_T1 * STEP_DT / len;
            K.gfade[g] = 1.0f;
        } else {                         /* an LFO's rate (KEY's comes from the note, every step) */
            float hz = u->mode == TM_SYNC ? bpm_v / 60.0f / DIV_BEATS[u->div < NDIV ? u->div : 8u] : lfo_hz(u->rate);
            float f = fade_s(u->hold);
            K.gdx[g] = (float)SHP_T1 * STEP_DT * hz;
            K.gfade[g] = f > 0.0f ? STEP_DT / f : 1.0f;
        }
    }
    nroutes = 0;
    dmask = 0;
    src_need = 0;
    for (v = 0; v < D_N; v++) {
        if (D_DEAD_MASK >> v & 1u) continue;
        for (j = 0; j < SRC_N; j++) {
            int32_t a = P.mod[v][j];
            if (!a) continue;
            routes[nroutes].d = (uint8_t)v;
            routes[nroutes].s = (uint8_t)j;
            routes[nroutes].depth = mod_depth(a);
            nroutes++;
            dmask |= DM(v);
            if (j < G_N) src_need |= 1u << j;
        }
    }
    K.dm = dmask;
    mono_p = P.width == 0u && !(dmask & DM(D_WIDTH));   /* (WIDTH moved: the voice is stereo) */
    K.gk = glide_s > 0.0005f ? 1.0f - fm_expf(-3.0f * (float)SB / (glide_s * FS)) : 1.0f;   /* 95 % in GLIDE */
    K.a_lin = 1.0f / (a_t * FS);
    K.a_k = 1.0f - fm_expf(-1.466f / (a_t * FS));
    K.sus = (float)P.s / 100.0f;
    K.d_k = fm_expf(-4.6f / (d_t * FS));
    K.r_k = fm_expf(-4.6f / (r_t * FS));
    K.d_lin = 1.0f / (d_t * FS);
    K.r_lin = 1.0f / (r_t * FS);
    K.ga = fm_cosf(mixb);
    K.gb = fm_sinf(mixb);
    K.subg = (float)P.sub / 100.0f;
    K.noiseg = (float)P.noise / 100.0f * 0.35f;
    K.drive = P.drive ? 1.0f + 19.0f * dx * dx : 0.0f;
    K.dcomp = K.drive > 0.0f ? 0.5f / tanh_r(K.drive * 0.5f) : 0.0f;
    K.dx = dx;
    K.sh = P.shaper < SH_N ? P.shaper : SH_SOFT;
    K.shv = (float)(int32_t)(P.shape <= 100u ? P.shape : 100u) / 100.0f;
    K.shmix = (float)(int32_t)(100u - (P.shdry <= 100u ? P.shdry : 100u)) / 100.0f;
    K.post = P.place == PL_POST;
    K.outg = OUT_G * 2.0f * ((float)P.level / 100.0f) * ((float)P.level / 100.0f);
    K.bp = fm_exp2f((float)P.bpitch / 12.0f);            /* B PITCH and the beat as ratios */
    K.lc = P.ftype == F_COMB || P.ftype == F_FORMANT ? LOG2_C2 + ((float)P.cutoff - 50.0f) / 24.0f   /* (a pitch) */
                                                     : fm_log2f(dsp_cutoff_law(P.cutoff));
    K.rx = (float)P.res / 100.0f;
    K.morph = (float)P.morph / 100.0f;
    K.key = (float)P.key / 100.0f;
    K.kt = dsp_res_k(P.res);
    K.skt = 1.0f / dsp_res_q(P.res);
    K.lin = P.curve == EC_LIN;
    K.clean = P.sub_clean;
    K.ftype = P.ftype < F_N ? P.ftype : F_LP24;
    K.sub_tri = P.sub_wave == SUB_TRI1 || P.sub_wave == SUB_TRI2;
    K.fixed = P.beat_mode == BM_FIXED;
    K.sub_div = (P.sub_wave == SUB_SINE2 || P.sub_wave == SUB_TRI2) ? 0.25f : 0.5f;
    K.bendf = (float)P.bend;
    K.wa[0] = (float)P.wamt[0] * 0.01f;
    K.wa[1] = (float)P.wamt[1] * 0.01f;
    if (K.fixed) {                       /* hertz: the same beat on every note */
        K.half_hz = dsp_beat_fixed_hz(P.beat) * 0.5f;
        K.ra = 1.0f;
        K.rb = K.bp;
    } else {                             /* cents: the beat follows the key */
        float c = dsp_beat_cents(P.beat) / 2400.0f;
        K.half_hz = 0.0f;
        K.ra = fm_exp2f(-c);
        K.rb = K.bp * fm_exp2f(c);
    }
    fx_settings();
}

/* The voice. Mono when WIDTH is 0 (every unison voice in the middle, the sub and noise always are): one channel
 * through the shaper, filter and half-band, copied to the other */
void dsp_render(float *l, float *r, uint32_t n)
{
    uint32_t j, o, v, g;
    int mono;
    if (n > NST_MAX * SB) {              /* (more than a block's steps: a block at a time) */
        dsp_render(l, r, NST_MAX * SB);
        dsp_render(l + NST_MAX * SB, r + NST_MAX * SB, n - NST_MAX * SB);
        return;
    }
    STAMP(0);
    if (!seen || dsp_shape_busy || bpm_v != bpm_seen || !patch_seen()) {
        block_settings();
        seen = !dsp_shape_busy;          /* (busy: its shapes not taken, so again next block) */
        if (seen) {
            p_seen = P;
            bpm_seen = bpm_v;
        }
    }
    K.tune_st = tune_ct / 100.0f;
    K.warped = P.wamt[0] || P.wamt[1] || (dmask & (DM(D_WARP) | DM(D_WARP_A) | DM(D_WARP_B)));
    K.shdc = (P.drive || (dmask & DM(D_DRIVE))) && (K.sh > SH_TRIFOLD || P.shape || (dmask & DM(D_SHAPE)));
    mono = mono_p;
    if (K.ftype != last_ftype) {         /* a new filter starts from rest: no old state thumps */
        for (o = 0; o < 2u; o++) {
            for (v = 0; v < 4u; v++) lad[o].s[v] = 0.0f;
            svf[o].ic1 = svf[o].ic2 = 0.0f;
            for (v = 0; v < 3u; v++) fmt[o].lp[v] = fmt[o].bp[v] = 0.0f;
            if (K.ftype == F_COMB) {     /* (its delay lines too: once, as COMB is picked) */
                for (j = 0; j < COMB_N + COMB_H; j++) comb_buf[o][j] = 0.0f;
                comb[o].i = comb[o].k = 0u;
            }
        }
        last_ftype = K.ftype;
    }
    if (!mono && was_mono) {             /* stereo again: the right channel starts where the left is */
        for (v = 0; v < 4u; v++) lad[1].s[v] = lad[0].s[v];
        svf[1].ic1 = svf[0].ic1;
        svf[1].ic2 = svf[0].ic2;
        for (j = 0; j < HB_H; j++) hb[1][j] = hb[0][j];
        dcb[1] = dcb[0];
        shs[1] = shs[0];
        fmt[1] = fmt[0];
        if (K.ftype == F_COMB) {
            for (j = 0; j < COMB_N + COMB_H; j++) comb_buf[1][j] = comb_buf[0][j];
            comb[1] = comb[0];
        }
    }
    was_mono = mono;
    K.xfade = 0;
    if (mono && last_stereo) {           /* mono again: one block more in stereo, the right fading into the left */
        mono = 0;
        K.xfade = 1;
    }
    last_stereo = !mono && !K.xfade;
    K.mono = mono;
    osc_layout(0);
    osc_layout(1);
    STAMP(DSP_PR_SETUP + 1);
    passes(l, r, n);
    for (o = 0; o < 2u; o++) {                           /* the filters' states: no denormals */
        for (v = 0; v < 4u; v++) lad[o].s[v] = fm_flush(lad[o].s[v]);
        svf[o].ic1 = fm_flush(svf[o].ic1);
        svf[o].ic2 = fm_flush(svf[o].ic2);
        dcb[o].x1 = fm_flush(dcb[o].x1);
        dcb[o].y1 = fm_flush(dcb[o].y1);
        shs[o].x1 = fm_flush(shs[o].x1);
        shs[o].y1 = fm_flush(shs[o].y1);
        shs[o].z1 = fm_flush(shs[o].z1);
        for (v = 0; v < 3u; v++) {
            fmt[o].lp[v] = fm_flush(fmt[o].lp[v]);
            fmt[o].bp[v] = fm_flush(fmt[o].bp[v]);
        }
        shs[o].h = fm_flush(shs[o].h);
        for (v = 0; v < osc[o].n; v++) dv.uph[o][v] = (float)(int32_t)(osc[o].ph[v] >> 1) * (1.0f / 2147483648.0f);
        {                                /* the effects' (a channel's: all floats) */
            float *q = (float *)(void *)&fxc[o];
            for (v = 0; v < sizeof(fxc_t) / sizeof(float); v++) q[v] = fm_flush(q[v]);
        }
        fx.sm[o] = fm_flush(fx.sm[o]);
        fx.rh[o] = fm_flush(fx.rh[o]);
        dv.ch_ms[o] = fxc[o].cd * (1000.0f / FS);
    }
    for (v = 0; v < 4u; v++) fx.rl[v] = fm_flush(fx.rl[v]);
    for (v = 0; v < 3u; v++) {           /* SQUASH: each band's level and gain, for its page */
        fx.env[v] = fm_flush(fx.env[v]);
        dv.sq_lv[v] = 6.0205999f * fm_log2f(fx.env[v] + 1e-9f);
        dv.sq_gn[v] = 6.0205999f * fm_log2f(fm_maxf(fx.g[v], 1e-9f));
    }
    fx.rs = fm_flush(fx.rs);
    fx.rm1 = fm_flush(fx.rm1);
    fx.ry[0] = fm_flush(fx.ry[0]);
    fx.ry[1] = fm_flush(fx.ry[1]);
    dv.fx = FK.on | (fx.rv_left ? (uint32_t)FX_REVERB : 0u);
    sh_in_pk = K.mono ? shs[0].pk : fm_maxf(shs[0].pk, shs[1].pk);
    dv.env = env;
    dv.stage = stage;
    dv.peak = K.pk;
    dv.held = gate && nst ? stk[nst - 1u] : -1;
    dv.scope_w = scope_w;
    dv.beat_ph = beat_ph;
    dv.uni_cap = uni_cap;
    for (g = 0; g < SRC_N; g++) dv.src[g] = src_v[g];
    for (g = 0; g < D_N; g++) dv.mod[g] = mod_v[g];
    for (g = 0; g < G_N; g++) dv.gx[g] = gen[g].x * (1.0f / (float)SHP_T1);
    dv.moved = dmask;
    dv.blocks++;
#if FM1B_CPU2
    STAMP(DSP_PR_END + 1);
    for (g = 0; g < DSP_PR_N; g++)
        dv.prof[g] += ((float)(stamp[g + 1] - stamp[g]) * (100.0f * FS / (float)PLAT_TICKS_PER_US / 1e6f) /
                       (float)n - dv.prof[g]) * 0.015f;
#endif
}

void dsp_bpm(float bpm) { bpm_v = fm_clampf(bpm, 20.0f, 300.0f); }
void dsp_press(float p) { press_t = fm_clampf(p, 0.0f, 1.0f); }
void dsp_wheel(float w) { wheel_t = fm_clampf(w, 0.0f, 1.0f); }

void dsp_init(void)
{
    uint32_t j;
    tables_build();
    osc[0].key = osc[1].key = 0xFFFFFFFFu;   /* (the layouts: worked out at the first block) */
    osc[0].n = osc[1].n = 1u;
    dv.held = -1;
    dv.uni_cap = uni_cap;
    dv.cutoff = 1000.0f;
    for (j = 0; j < G_N; j++) {          /* ENVs at their ends until a note; LFOs running */
        gen[j].x = G_IS_LFO(j) ? 0.0f : (float)SHP_T1;
        gen[j].fade = 1.0f;
        gen[j].run = (uint8_t)G_IS_LFO(j);
    }
}
