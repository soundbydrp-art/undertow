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

patch_t P;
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

static uint32_t level_for(float hz)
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
    uint32_t ph[DSP_NUNI], inc[DSP_NUNI];
    float ratio[DSP_NUNI], gl[DSP_NUNI], gr[DSP_NUNI];   /* the layout: each voice's detune and stereo place */
    float pos[DSP_NUNI], gn[DSP_NUNI];   /* and what they come from: its place -1..1, its level (BLEND, normed) */
    int32_t ql[DSP_NUNI], qr[DSP_NUNI];  /* the step's gains, Q15: the place, A-B and the table's scale in them */
    uint32_t n, sh, key;                 /* voices; the table's shift; the layout's knobs as last worked out */
    float rmax;                          /* the highest detune ratio (the table level follows it) */
    const int16_t *t;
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
static uint32_t sub_ph, sub_inc, rnd_s = 0x1234567u;
static float ph0, beat_ph;
static uint32_t uni_cap = DSP_NUNI, last_ftype = F_LP24;
static uint32_t scope_w;

static uint32_t rnd(void) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s; }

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
static uint32_t nroutes, dmask;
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
static lad_t lad[2];
static svf_t svf[2];
static float f_lc = 9.0f;                /* the cutoff, log2 Hz, smoothed */
static float cG, cG2, cG3, cG4, cg1i, cinv, ck, cmk;   /* the ladder's step: G, its powers, 1/(1+g), 1/(1+kG^4), k */
static float sa1, sa2, sa3, sk;          /* the SVF's */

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
static inline __attribute__((always_inline)) float ladder(lad_t *f, float x)
{
    float S = (cG3 * f->s[0] + cG2 * f->s[1] + cG * f->s[2] + f->s[3]) * cg1i;
    float y4 = (cG4 * x + S) * cinv, u = tanh_r(x - ck * y4), v, y;
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        v = (u - f->s[i]) * cG;
        y = v + f->s[i];
        f->s[i] = y + v;
        u = y;
    }
    return u * cmk;
}

/* LP12, BP and HP: Simper's state-variable filter */
static inline __attribute__((always_inline)) float svf_tick(svf_t *f, float x, uint32_t type)
{
    float v3 = x - f->ic2, v1 = sa1 * f->ic1 + sa2 * v3, v2 = f->ic2 + sa2 * f->ic1 + sa3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1;
    f->ic2 = 2.0f * v2 - f->ic2;
    if (type == F_LP12) return v2;
    if (type == F_BP) return sk * v1;
    return x - sk * v1 - v2;
}

#define KEY_REF 36.0f                    /* the note KEY tracking turns on: at C2 the cutoff is as set */

static float f_k, f_sk = 2.0f;           /* the ladder's feedback and the SVF's 1/Q, smoothed */

/* lc: log2 of CUTOFF's frequency; kt, skt: RES as the ladder's feedback and the SVF's 1/Q (worked out once a block) */
static void filter_step(float note, uint32_t type, float lc, float key, float kt, float skt, float lmod)
{
    float hz, g;
    lc = fm_clampf(lc + key * (note - KEY_REF) / 12.0f, 4.3219f, 15.2f);   /* 20 Hz .. 37.6 kHz (under 2x Nyquist) */
    f_lc += (lc - f_lc) * 0.12f;
    hz = fm_exp2f(fm_clampf(f_lc + lmod, 4.3219f, 15.2f));   /* (the matrix's octaves, after the smoothing) */
    dv.cutoff = hz;
    g = fm_tanf(FM_PI * fm_minf(hz, 0.45f * FS2) / FS2);
    f_k += (kt - f_k) * 0.12f;           /* (both kept moving: a change of filter finds its RES where it should be) */
    f_sk += (skt - f_sk) * 0.12f;
    if (type == F_LP24) {
        float k = f_k;
        cG = g / (1.0f + g);
        cG2 = cG * cG;
        cG3 = cG2 * cG;
        cG4 = cG3 * cG;
        cg1i = 1.0f / (1.0f + g);
        ck = k;
        cinv = 1.0f / (1.0f + k * cG4);
        cmk = 1.0f + 0.5f * k;           /* the bass the resonance takes, partly given back */
    } else {
        sk = f_sk;
        sa1 = 1.0f / (1.0f + g * (g + sk));
        sa2 = g * sa1;
        sa3 = g * sa2;
    }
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
    } else {
        float kk = 1.0f / dsp_res_q(P.res), re = 1.0f - w * w, im = kk * w;
        m2 = fm_sqrtf(re * re + im * im);
        if (P.ftype == F_LP12) return 1.0f / m2;
        if (P.ftype == F_BP) return kk * w / m2;
        return w * w / m2;
    }
}

/* ------------------------------------------------------------------------------------------ half-band --- */
#define HB_N 55u                         /* 55 taps, Kaiser beta 7: flat to 18.5 kHz, -70 dB past 25.6 kHz */
static const float HB_C[14] = {3.169003267e-01f, -1.019328417e-01f, 5.691841286e-02f, -3.644950728e-02f,
                               2.443988286e-02f, -1.653171817e-02f, 1.104811956e-02f, -7.185252450e-03f,
                               4.484563794e-03f, -2.643424974e-03f, 1.439161580e-03f, -6.971884218e-04f,
                               2.776754113e-04f, -6.992741404e-05f};
static float hb[2][HB_N - 1u + 16u];

static void decimate(float *x, float *out)   /* x: the history then 16 new samples; out: 8 */
{
    uint32_t m, q;
    for (m = 0; m < 8u; m++) {
        const float *c = x + 28u + 2u * m;   /* the centre tap of output m */
        float y0 = 0.5000034f * c[0], y1 = 0.0f;
        for (q = 0; q < 14u; q += 2u) {      /* (two sums: each add waits on its own, not on every other) */
            y0 += HB_C[q] * (c[-(int32_t)(2u * q + 1u)] + c[2u * q + 1u]);
            y1 += HB_C[q + 1u] * (c[-(int32_t)(2u * q + 3u)] + c[2u * q + 3u]);
        }
        out[m] = y0 + y1;
    }
    for (m = 0; m < HB_N - 1u; m++) x[m] = x[m + 16u];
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
    for (v = q->n; v < n; v++) q->ph[v] = q->ph[0] + v * 0x9E3779B9u;   /* new voices join spread out */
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

/* the step's oscillator at hz: each voice's increment, the table for the highest voice, the gains in Q15 with the
 * table's own scale and A-B (go) folded in (at most ~0.85: room under 1) */
static void osc_step(uint32_t o, float hz, float go, float dk, float wk)   /* dk, wk: DETUNE, WIDTH moved (0..1), or
                                                                          * -1 (the layout's) */
{
    osc_t *q = &osc[o];
    uint32_t v, L, w = P.wave[o] < W_N ? P.wave[o] : 0u;
    float k, G, rmax = q->rmax, rb[DSP_NUNI], glb[DSP_NUNI], grb[DSP_NUNI];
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
    L = level_for(hz * rmax);
    k = hz / FS2 * 4294967296.0f;        /* (under 2^31 at 20 kHz: a signed conversion does) */
    G = go * 0.5f * tsc[w][L] * TAB_ONE * 32768.0f;
    q->t = tab[w][L];
    q->sh = 32u - TBITS[L];
    for (v = 0; v < q->n; v++) {
        q->inc[v] = (uint32_t)(int32_t)(k * r[v]);
        q->ql[v] = (int32_t)fm_minf(gl[v] * G + 0.5f, 32767.0f);
        q->qr[v] = (int32_t)fm_minf(gr[v] * G + 0.5f, 32767.0f);
    }
}

/* the step's 16 samples of an oscillator into the integer bus. A sample is the table's two points around the phase
 * and 15 bits of the fraction between them, all in integers: the FM-1's float operations each wait for the last
 * (0.1's float loop took ~76 cycles a voice-sample), its integer ones hardly wait. A voice adds (s * gain) >> 8: at
 * most 2^22 each, 2^26 for all 16 */
static int32_t ibl[16], ibr[16];

/* a voice's point at phase ph: the table's two points around it and 15 bits of the fraction between them */
static inline __attribute__((always_inline)) int32_t osc_pt(const int16_t *t, uint32_t sh, uint32_t fs, uint32_t ph)
{
    const int16_t *p = t + (ph >> sh);
    int32_t a = p[0];
    return a + (((p[1] - a) * (int32_t)((ph << fs) >> 17)) >> 15);
}

static void osc_run(osc_t *q, int mono)
{
    const int16_t *t = q->t;
    uint32_t sh = q->sh, fs = 32u - sh, v, j;
    for (v = 0; v < q->n; v++) {
        uint32_t ph = q->ph[v], inc = q->inc[v];
        int32_t gl = q->ql[v], gr = q->qr[v], s;
        if (mono)
            for (j = 0; j < 16u; j += 2u) {      /* (two samples a turn: the loop's own work halved) */
                ph += inc;
                s = osc_pt(t, sh, fs, ph);
                ibl[j] += (s * gl) >> 8;
                ph += inc;
                s = osc_pt(t, sh, fs, ph);
                ibl[j + 1u] += (s * gl) >> 8;
            }
        else
            for (j = 0; j < 16u; j += 2u) {
                ph += inc;
                s = osc_pt(t, sh, fs, ph);
                ibl[j] += (s * gl) >> 8;
                ibr[j] += (s * gr) >> 8;
                ph += inc;
                s = osc_pt(t, sh, fs, ph);
                ibl[j + 1u] += (s * gl) >> 8;
                ibr[j + 1u] += (s * gr) >> 8;
            }
        q->ph[v] = ph;
    }
}

#define KQ (1.0f / (128.0f * TAB_ONE))
#ifndef VEL_K
#define VEL_K 0.0075306f                /* VELOCITY's glide: 1 - e^(-1 / (3 ms x 44.1 kHz)) */
#endif  /* the integer bus to the voice's scale */
static float bus_l[16], bus_r[16];
static int was_mono = 1, last_stereo;

/* a block's settings, worked out from the knobs once a block (in the flash: their laws' pow and exp) for its steps
 * and samples (in RAM) */
typedef struct {
    float gk, a_lin, a_k, sus, d_k, r_k, d_lin, r_lin;      /* GLIDE; the amp's attack, decay and release */
    float ga, gb, subg, noiseg, drive, dcomp, outg;          /* A-B, SUB, NOISE, DRIVE, LEVEL */
    float bp, ra, rb, half_hz, sub_div;                      /* B PITCH; the beat; the sub's octave */
    float lc, key, kt, skt;                                  /* CUTOFF (log2 Hz), KEY, RES as k and 1/Q */
    float pk;                                                /* (out: the block's peak) */
    float gdx[G_N], gfade[G_N];                              /* each shape's step (SHP_T1 units); FADE's step */
    uint32_t dm;                                             /* the destinations the matrix moves */
    uint32_t lin, clean, ftype, sub_tri, fixed;
    int mono, xfade;
} blk_t;
static blk_t K;

#define STEP_DT ((float)SB / FS)          /* a step, in seconds */

/* every step: the four shapes move on, the sources are read, the matrix sums into m (each destination's move) */
static inline __attribute__((always_inline)) void mov_step(float f0, float note, float *m)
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
PLAT_RAM_CODE __attribute__((flatten)) static void render_steps(float *l, float *r, uint32_t n)
{
    uint32_t sbk, j, o, v;
    int mono = K.mono, xfade = K.xfade;
    float pk = 0.0f;
    for (sbk = 0; sbk < n / SB; sbk++) {
        float note, f0, fa, fb, fs, bhz, outl[8], outr[8], pinc, subk, m[D_N];
        float ra = K.ra, rb = K.rb, hh = K.half_hz, ga = K.ga, gb = K.gb, subg = K.subg, noiseg = K.noiseg;
        float drive = K.drive, dcomp = K.dcomp, kt = K.kt, skt = K.skt, lmod = 0.0f, wk = -1.0f, gl1, gr1;
        float dk[2] = {-1.0f, -1.0f};
        uint32_t dm = K.dm;
        const int16_t *st;
        uint32_t ssh, sl0;
        /* -- the step: pitch, oscillators, filter -- */
        if (glide_on) note_cur += (note_tgt - note_cur) * K.gk; else note_cur = note_tgt;
        note = note_cur + bend_st * (float)P.bend + tune_ct / 100.0f;
        f0 = 440.0f * fm_exp2f((note - 69.0f) / 12.0f);
        mov_step(f0, note, m);           /* the shapes move on, the matrix sums */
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
            if (dm & DM(D_MIX)) {
                float mb = fm_clampf((float)P.mix * 0.01f + m[D_MIX], 0.0f, 1.0f) * (FM_PI * 0.5f);
                ga = fm_cosf(mb);
                gb = fm_sinf(mb);
            }
            if (dm & DM(D_SUB)) subg = fm_clampf(K.subg + m[D_SUB], 0.0f, 1.0f);
            if (dm & DM(D_NOISE)) noiseg = fm_clampf((float)P.noise * 0.01f + m[D_NOISE], 0.0f, 1.0f) * 0.35f;
            if (dm & DM(D_DRIVE)) {      /* (moved, SOFT stays in: no jump in and out of it at 0) */
                float dx = fm_clampf((float)P.drive * 0.01f + m[D_DRIVE], 0.0f, 1.0f);
                drive = 1.0f + 19.0f * dx * dx;
                dcomp = 0.5f / tanh_r(drive * 0.5f);
            }
            if (dm & DM(D_CUTOFF)) lmod = m[D_CUTOFF] * 10.0f;   /* +-10 octaves at full depth */
            if (dm & DM(D_RES)) {
                float rx = fm_clampf((float)P.res * 0.01f + m[D_RES], 0.0f, 1.0f);
                kt = res_k_x(rx);
                skt = 1.0f / res_q_x(rx);
            }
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
        osc_step(0, fa, ga, dk[0], wk);
        osc_step(1, fb, gb, dk[1], wk);
        filter_step(note, K.ftype, K.lc, K.key, kt, skt, lmod);
        sub_inc = (uint32_t)(int32_t)(fm_minf(fs * K.sub_div, 20000.0f) / FS2 * 4294967296.0f);
        sl0 = K.sub_tri ? level_for(fs * K.sub_div) : 0u;
        st = tab[K.sub_tri ? W_TRI : W_SINE][sl0];
        subk = subg * 0.5f * tsc[K.sub_tri ? W_TRI : W_SINE][sl0];
        ssh = 32u - TBITS[sl0];
        pinc = f0 / FS;
        /* -- 16 samples at 88.2 kHz -- */
        for (j = 0; j < 16u; j++) { ibl[j] = 0; ibr[j] = 0; }
        for (o = 0; o < 2u; o++) {
            osc_t *q = &osc[o];
            if ((o ? gb : ga) < 1e-4f) { for (v = 0; v < q->n; v++) q->ph[v] += q->inc[v] * 16u; continue; }
            osc_run(q, mono);
        }
        for (j = 0; j < 16u; j++) bus_l[j] = (float)ibl[j] * KQ;
        if (!mono)
            for (j = 0; j < 16u; j++) bus_r[j] = (float)ibr[j] * KQ;
        if (!K.clean && subg > 0.0f) {                   /* THRU: the sub into the shaper and filter */
            uint32_t ph = sub_ph;
            for (j = 0; j < 16u; j++) {
                float s;
                ph += sub_inc;
                s = lookup(st, ssh, ph) * subk;
                bus_l[j] += s;
                bus_r[j] += s;
            }
            sub_ph = ph;
        }
        if (noiseg > 0.0f)
            for (j = 0; j < 16u; j++) {
                float s = (float)(int32_t)rnd() * (1.0f / 2147483648.0f) * noiseg;
                bus_l[j] += s;
                bus_r[j] += s;
            }
        if (drive > 0.0f) {                              /* SOFT: tanh, 0.5 kept at 0.5 */
            float d = drive, c = dcomp;
            for (j = 0; j < 16u; j++) bus_l[j] = tanh_r(bus_l[j] * d) * c;
            if (!mono)
                for (j = 0; j < 16u; j++) bus_r[j] = tanh_r(bus_r[j] * d) * c;
        }
        if (K.ftype == F_LP24) {
            if (mono)
                for (j = 0; j < 16u; j++) bus_l[j] = ladder(&lad[0], bus_l[j]);
            else
                for (j = 0; j < 16u; j++) {
                    bus_l[j] = ladder(&lad[0], bus_l[j]);
                    bus_r[j] = ladder(&lad[1], bus_r[j]);
                }
        } else {
            uint32_t t = K.ftype;
            if (mono)
                for (j = 0; j < 16u; j++) bus_l[j] = svf_tick(&svf[0], bus_l[j], t);
            else
                for (j = 0; j < 16u; j++) {
                    bus_l[j] = svf_tick(&svf[0], bus_l[j], t);
                    bus_r[j] = svf_tick(&svf[1], bus_r[j], t);
                }
        }
        for (j = 0; j < 16u; j++) hb[0][HB_N - 1u + j] = bus_l[j];
        decimate(hb[0], outl);
        if (!mono) {
            for (j = 0; j < 16u; j++) hb[1][HB_N - 1u + j] = bus_r[j];
            decimate(hb[1], outr);
        }
        /* -- 8 samples at 44.1 kHz: the amp, a CLEAN sub, the level -- */
        for (j = 0; j < 8u; j++) {
            float a, sl, sr;
            switch (stage) {
            case ST_A:
                if (K.lin) env += K.a_lin; else env += (1.3f - env) * K.a_k;
                if (env >= 1.0f) { env = 1.0f; stage = ST_D; }
                break;
            case ST_D:
                if (K.lin) { env -= K.d_lin; if (env <= K.sus) { env = K.sus; stage = ST_S; } }
                else { env = K.sus + (env - K.sus) * K.d_k; if (env - K.sus < 0.0001f) { env = K.sus; stage = ST_S; } }
                break;
            case ST_S:
                env += (K.sus - env) * 0.002f;
                break;
            case ST_R:
                if (K.lin) env -= K.r_lin; else env *= K.r_k;
                if (env <= 0.00002f) { env = 0.0f; stage = ST_IDLE; }
                break;
            default: env = 0.0f;
            }
            vel_g += (vel_t - vel_g) * VEL_K;
            a = env * vel_g;
            sl = outl[j] * a;
            sr = mono ? sl : outr[j] * a;
            if (xfade) sr += (sl - sr) * (float)(sbk * SB + j + 1u) / (float)n;
            if (K.clean && subg > 0.0f) {                /* CLEAN: the sub past it all, on the amp */
                float s;
                sub_ph += sub_inc * 2u;
                s = lookup(st, ssh, sub_ph) * subk * a;
                sl += s;
                sr += s;
            }
            {                            /* LEVEL and PAN, eased across the step's 8 samples */
                float u = (float)(j + 1u) * 0.125f;
                sl *= (out_gl + (gl1 - out_gl) * u) * K.outg;
                sr *= (out_gr + (gr1 - out_gr) * u) * K.outg;
            }
            l[sbk * SB + j] = sl;
            r[sbk * SB + j] = sr;
            if (fm_fabsf(sl) > pk) pk = fm_fabsf(sl);
            if (fm_fabsf(sr) > pk) pk = fm_fabsf(sr);
            dsp_scope[scope_w] = 0.5f * (sl + sr);
            ph0 += pinc;
            if (ph0 >= 1.0f) { ph0 -= 1.0f; dv.wrap_at = scope_w; }
            scope_w = (scope_w + 1u) & (DSP_SCOPE - 1u);
        }
        out_gl = gl1;
        out_gr = gr1;
        if (sbk + 1u == n / SB)          /* (the screen's: the block's last step) */
            for (o = 0; o < D_N; o++) mod_v[o] = m[o];
        beat_ph += bhz * (float)SB / FS;
        beat_ph -= fm_floorf(beat_ph);
        if (sbk == 0u) { dv.f0 = f0; dv.beat_hz = bhz; dv.note = note; dv.period = FS / f0; }
    }
    K.pk = pk;
}

/* The voice. Mono when WIDTH is 0 (every unison voice in the middle, the sub and noise always are): one channel
 * through the shaper, filter and half-band, copied to the other */
void dsp_render(float *l, float *r, uint32_t n)
{
    uint32_t j, o, v, g;
    float glide_s = dsp_glide_law(P.glide), a_t = dsp_time_law(P.a, 1), d_t = dsp_time_law(P.d, 0);
    float r_t = dsp_time_law(P.r, 0), mixb = (float)P.mix / 100.0f * (FM_PI * 0.5f), dx = (float)P.drive / 100.0f;
    int mono;
    /* the movement: the shapes to play (unless the UI is half way through changing one), their speeds, the routes */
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
        }
    }
    K.dm = dmask;
    mono = P.width == 0u && !(dmask & DM(D_WIDTH));   /* (WIDTH moved: the voice is stereo) */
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
    K.outg = OUT_G * 2.0f * ((float)P.level / 100.0f) * ((float)P.level / 100.0f);
    K.bp = fm_exp2f((float)P.bpitch / 12.0f);            /* B PITCH and the beat as ratios */
    K.lc = fm_log2f(dsp_cutoff_law(P.cutoff));
    K.key = (float)P.key / 100.0f;
    K.kt = dsp_res_k(P.res);
    K.skt = 1.0f / dsp_res_q(P.res);
    K.lin = P.curve == EC_LIN;
    K.clean = P.sub_clean;
    K.ftype = P.ftype < F_N ? P.ftype : F_LP24;
    K.sub_tri = P.sub_wave == SUB_TRI1 || P.sub_wave == SUB_TRI2;
    K.fixed = P.beat_mode == BM_FIXED;
    K.sub_div = (P.sub_wave == SUB_SINE2 || P.sub_wave == SUB_TRI2) ? 0.25f : 0.5f;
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
    if (K.ftype != last_ftype) {         /* a new filter starts from rest: no old state thumps */
        for (o = 0; o < 2u; o++) {
            for (v = 0; v < 4u; v++) lad[o].s[v] = 0.0f;
            svf[o].ic1 = svf[o].ic2 = 0.0f;
        }
        last_ftype = K.ftype;
    }
    if (!mono && was_mono) {             /* stereo again: the right channel starts where the left is */
        for (v = 0; v < 4u; v++) lad[1].s[v] = lad[0].s[v];
        svf[1].ic1 = svf[0].ic1;
        svf[1].ic2 = svf[0].ic2;
        for (j = 0; j < HB_N - 1u + 16u; j++) hb[1][j] = hb[0][j];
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
    PLAT_FAR(render_steps)(l, r, n);
    for (o = 0; o < 2u; o++) {                           /* the filters' states: no denormals */
        for (v = 0; v < 4u; v++) lad[o].s[v] = fm_flush(lad[o].s[v]);
        svf[o].ic1 = fm_flush(svf[o].ic1);
        svf[o].ic2 = fm_flush(svf[o].ic2);
        for (v = 0; v < osc[o].n; v++) dv.uph[o][v] = (float)(int32_t)(osc[o].ph[v] >> 1) * (1.0f / 2147483648.0f);
    }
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
    osc[0].t = osc[1].t = tab[W_SAW][0];
    osc[0].sh = osc[1].sh = 32u - TBITS[0];
    dv.held = -1;
    dv.uni_cap = uni_cap;
    dv.cutoff = 1000.0f;
    for (j = 0; j < G_N; j++) {          /* ENVs at their ends until a note; LFOs running */
        gen[j].x = G_IS_LFO(j) ? 0.0f : (float)SHP_T1;
        gen[j].fade = 1.0f;
        gen[j].run = (uint8_t)G_IS_LFO(j);
    }
}
