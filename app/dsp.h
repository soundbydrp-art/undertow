/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW's voice: two oscillators of up to 8 unison voices beating against each other, a sub and noise, the shaper
 * (eight algorithms, before or after the filter), the filter (LP24 ladder, LP12, BP, HP, NOTCH, COMB, FORMANT), the AMP
 * envelope; one note at a time, MONO or LEGATO, with glide; then the effects (DIRT, PHASER, CHORUS or FLANGER, SQUASH,
 * LOW CUT, TILT, SUB MONO, REVERB) and LEVEL and PAN.
 * The patch P is the UI's to write (a byte at a time); everything else here is the render's: call the note functions
 * from the render (app.c queues the keys to it). dv is what the screen reads back. */
#pragma once
#include <stdint.h>
#include "mod.h"

#define DSP_FS 44100.0f
#define DSP_NUNI 8                       /* unison voices per oscillator, at most */
#define DSP_SCOPE 4096u                  /* the output's last samples, for the scope */

enum { W_SAW, W_SQUARE, W_TRI, W_SINE, W_PULSE, W_N };
/* WARP: how each voice's cycle is bent before it sounds, by AMOUNT (0: not at all) */
enum { WP_SYNC, WP_BEND, WP_PWM, WP_MIRROR, WP_QUANT, WP_PD, WP_FM, WP_RM, WP_N };
/* the filter: LP24 (the ladder), LP12, BP, HP and NOTCH (the state-variable filter), COMB (tuned to the note: MORPH from
 * the open tube, every harmonic, to the closed one, the odd ones: hollow) and FORMANT (three vowel peaks: MORPH glides
 * A, E, I, O, U). COMB's and FORMANT's CUTOFF is a pitch: 50 as set (at C2; with KEY 100, every note), half a semitone
 * a step */
enum { F_LP24, F_LP12, F_BP, F_HP, F_NOTCH, F_COMB, F_FORMANT, F_N };
enum { SUB_SINE1, SUB_SINE2, SUB_TRI1, SUB_TRI2, SUB_N };   /* a sine or triangle, one or two octaves down */
enum { PH_FREE, PH_RESET, PH_RANDOM, PH_N };
enum { VM_MONO, VM_LEGATO, VM_N };
enum { BM_KEY, BM_FIXED, BM_N };
/* the shaper's ALGORITHM: the curve DRIVE pushes the sound into; SHAPE changes its form (SOFT, HARD, FOLD, TRIFOLD:
 * an offset, even harmonics; CHEBY: the harmonic, 2nd to 7th; RECT: how much of the bottom half folds up; ASYM: its
 * bend; CRUSH: a lower sample rate, while DRIVE takes the bits) */
enum { SH_SOFT, SH_HARD, SH_FOLD, SH_TRIFOLD, SH_CHEBY, SH_RECT, SH_ASYM, SH_CRUSH, SH_N };
enum { PL_PRE, PL_POST, PL_N };          /* PLACE: the shaper before the filter, or after it */
/* the effects, after the amp: DIRT's ALGORITHM (SOFT a smooth clip, HARD flat, TUBE its bottom half later: even
 * harmonics); SPACE's: CHORUS or FLANGER */
enum { DT_SOFT, DT_HARD, DT_TUBE, DT_N };
enum { CM_CHORUS, CM_FLANGER, CM_N };
enum { EC_EXP, EC_LIN, EC_N };
enum { ST_IDLE, ST_A, ST_D, ST_S, ST_R };

/* a patch: every value 0..100 unless its comment says otherwise */
typedef struct {
    uint8_t wave[2], voices[2], detune[2];   /* W_*; 1..8; DETUNE */
    int8_t bpitch;                       /* B PITCH, semitones -24..24 */
    uint8_t beat, beat_mode, width, blend;   /* BEAT, BM_*, WIDTH, BLEND */
    uint8_t mix, sub, sub_wave, sub_clean, noise;   /* A-B (0 all A), SUB, SUB_*, SUB PATH (1 CLEAN), NOISE */
    uint8_t shaper, drive;               /* SH_*, DRIVE */
    uint8_t ftype, cutoff, res, morph, key;   /* F_*, CUTOFF, RES, MORPH (later), KEY */
    uint8_t a, d, s, r, curve;           /* AMP: ATTACK, DECAY, SUSTAIN, RELEASE, EC_* */
    uint8_t mode, glide, bend, phase, velo, level;   /* VM_*, GLIDE, BEND (semitones 0..24), PH_*, VELOCITY, LEVEL */
    uint8_t warp[2], wamt[2];            /* each oscillator's WARP (WP_*) and AMOUNT (0 in 0.1's and 0.2's patches) */
    /* (0.1's patch ends here: PATCH_V1 bytes) the movement (mod.h) */
    shape_t g[G_N];                      /* ENV 1, ENV 2, LFO 1, LFO 2: their shapes and timing */
    int8_t mod[D_N][SRC_N];              /* how far each source moves each destination, -100 .. 100 */
    /* (0.2's patch ends here: PATCH_V2 bytes) the shaper's other knobs, 0 in 0.2's patches: as they sounded */
    uint8_t shape, shdry, place;         /* SHAPE; 100 - SHAPER MIX (0: all of it shaped); PLACE (PL_*) */
    uint8_t rsv3[1];
    /* (0.2.7's patch ends here: PATCH_V3 bytes) the effects, 0 in 0.2.7's patches: all off, as they sounded */
    uint8_t dirt, dtype, phaser, phrate; /* DIRT, its ALGORITHM (DT_*); PHASER, its RATE */
    int8_t tone;                         /* DIRT's TONE, -100 (dark) .. 100 (bright) */
    uint8_t chorus, cmode, crate;        /* CHORUS (or FLANGER), CM_*, its RATE */
    uint8_t reverb, size;                /* REVERB (what goes in), SIZE */
    uint8_t sqdepth, sqtime, squp, sqdown;   /* SQUASH: DEPTH, TIME, 100 - UP, 100 - DOWN (0: all of each) */
    uint8_t lowcut, submono;             /* LOW CUT, SUB MONO: 0 off, else where (Hz, by their laws) */
    int8_t tilt;                         /* TILT, -100 .. 100 */
    uint8_t rsv4[3];
} patch_t;
#define PATCH_V1 38u                     /* 0.1's patch_t: what a saved one of then holds */
#define PATCH_V2 822u                    /* 0.2's (to 0.2.6) */
#define PATCH_V3 826u                    /* 0.2.7's */

typedef struct {
    float note, f0, beat_hz, beat_ph, env, peak, period, cutoff;   /* the voice now: its pitch (MIDI, gliding),
                                                                    * the beat (Hz, its phase 0..1), the amp, the
                                                                    * last block's peak, a cycle in samples, the
                                                                    * filter's cutoff (Hz) */
    int32_t held;                        /* the note held, -1 none */
    uint32_t stage, scope_w, wrap_at, uni_cap, blocks;   /* ST_*; the scope's next write, where the note's cycle last
                                                          * began; unison voices allowed; blocks rendered */
    float uph[2][DSP_NUNI];              /* each unison voice's phase, 0..1 */
    float src[SRC_N];                    /* the matrix's sources now: ENVs 0..1, LFOs -1..1, VEL, PRESS, WHEEL 0..1,
                                          * KEY -1..1 */
    float mod[D_N];                      /* how far each destination is moved now (the matrix's sum) */
    float gx[G_N];                       /* where each shape is, 0..1 (the playheads) */
    uint32_t moved;                      /* bit d: destination d has a route */
    float wait_pct;                      /* the first core's waits for the second, % of a block's time (averaged) */
    float prof[9];                       /* each part of the render, % of a block's time (averaged): DSP_PR_* */
    float fz[4];                         /* the filter at the last step, for the screen: COMB its delay (samples at
                                          * 88.2 kHz), its feedforward and feedback, its level; FORMANT its three
                                          * peaks (Hz) and their Q */
    float sq_lv[3], sq_gn[3];            /* SQUASH: each band's level going in and the gain it gets now (dB) */
    float ph_hz, ch_ms[2], rv_pk;        /* PHASER's sweep now (its allpasses' corner, Hz); CHORUS's two taps (ms);
                                          * REVERB's peak out, the last block */
    uint32_t fx;                         /* the effects in, the last block: 1 DIRT, 2 PHASER, 4 CHORUS, 8 SQUASH,
                                          * 16 LOW CUT, 32 TILT, 64 SUB MONO, 128 REVERB */
} dsp_view_t;
/* the render's parts, as the CPU page shows them (timed in an app build, with the second core's code in it) */
enum { DSP_PR_SETUP, DSP_PR_CTL, DSP_PR_OSC, DSP_PR_OSCW, DSP_PR_CHAIN, DSP_PR_CHAINW, DSP_PR_OUT, DSP_PR_FX,
       DSP_PR_END, DSP_PR_N };

extern patch_t P;
extern volatile dsp_view_t dv;
extern float dsp_scope[DSP_SCOPE];

void dsp_init(void);                     /* builds the wave tables (about 0.2 s) */
void dsp_note_on(int32_t note, int32_t vel);
void dsp_note_off(int32_t note);
void dsp_all_off(void);
void dsp_sustain(int on);
void dsp_bend(float amount);             /* -1 .. 1, times BEND */
void dsp_tune(float cents);
void dsp_bpm(float bpm);                 /* SYNC's tempo */
void dsp_press(float p);                 /* PRESS, 0..1: the held key's pressure or aftertouch */
void dsp_wheel(float w);                 /* WHEEL, 0..1: CC1 */
extern volatile uint8_t dsp_shape_busy;  /* the UI is changing P.g (several bytes): the render keeps its last copy */
void dsp_render(float *l, float *r, uint32_t n);   /* n a multiple of 8 */
void dsp_panic(void);
void dsp_shed(void);                     /* one unison voice fewer per oscillator (down to 2): the CPU guard */
void dsp_unshed(void);                   /* all 8 allowed again */
void dsp_unshed_one(void);               /* one voice per oscillator back (up to 8) */
void dsp_cores(int two);                 /* 1: the second core takes the lower half of each oscillator's voices (the
                                          * first keeps the odd one) and the right channel's chain (app_init, once
                                          * plat_cpu2_set says it runs) */

/* for the screen */
const int16_t *dsp_table(uint32_t wave, float hz, uint32_t *len, float *scale);   /* the table a wave plays at hz:
                                                                                * len + 1 points; times scale, the wave */
float dsp_filter_mag(float hz);          /* the filter's gain at hz, at the cutoff the voice has now */
void dsp_shaper_view(const float *x, float *y, uint32_t n);   /* the shaper's curve now (its knobs and the matrix's
                                                              * moves): n inputs x to outputs y, no DC taken out */
float dsp_shaper_in(void);               /* the last block's peak into the shaper (where the sound rides the curve) */
float dsp_crush_bits(float drive);       /* CRUSH: DRIVE 0..1 as bits, 12 .. 2 */
float dsp_crush_hz(float shape);         /* CRUSH: SHAPE 0..1 as its sample rate (0: not lowered) */
/* the effects, for the screen: DIRT's curve now (n inputs x, -1 .. 1, to outputs y, on its make-up's scale: the
 * sound's usual peak is 0.4 of x); the PHASER's, LOW CUT and TILT's and SUB MONO's gains at hz; their laws */
void dsp_dirt_view(const float *x, float *y, uint32_t n);
float dsp_phaser_mag(float hz);          /* the sweep where it is now, at the PHASER's depth now */
float dsp_eq_mag(float hz);              /* LOW CUT and TILT together */
float dsp_rate_hz(uint32_t rate);        /* PHASER's and CHORUS's RATE: 0.1 .. 10 Hz (FLANGER's a third of it) */
float dsp_size_s(uint32_t size);         /* REVERB's SIZE as its decay (RT60): 0.25 .. 2.5 s */
float dsp_lowcut_hz(uint32_t v);         /* LOW CUT: 20 .. 1000 Hz (0 off) */
float dsp_submono_hz(uint32_t v);        /* SUB MONO: 40 .. 400 Hz (0 off) */
float dsp_tilt_db(int32_t v);            /* TILT: -6 .. +6 dB each way of 700 Hz */
float dsp_sqtime_x(uint32_t v);          /* SQUASH's TIME: its attacks' and releases' scale, x1 .. x8 */
void dsp_warp_view(uint32_t o, int16_t *w, uint32_t n);   /* one cycle of oscillator o's wave as its WARP bends it
                                                           * now (AMOUNT and the matrix's move): n points, a power
                                                           * of 2, on the scale of dsp_table's points */
float dsp_beat_cents(uint32_t beat);
float dsp_beat_fixed_hz(uint32_t beat);
float dsp_cutoff_law(uint32_t cutoff);   /* Hz */
float dsp_time_law(uint32_t v, int attack);   /* seconds */
float dsp_glide_law(uint32_t v);         /* seconds */
float dsp_detune_cents(uint32_t d);      /* the outer unison voices' offset, cents */
float dsp_res_k(uint32_t res);           /* the ladder's feedback, 0 .. 4 */
float dsp_res_q(uint32_t res);           /* the SVF's Q, 0.5 .. 20 */
float dsp_uni_pos(uint32_t v, uint32_t n);   /* unison voice v of n: its place, -1 .. 1 */
float dsp_uni_gain(float p, uint32_t blend);  /* and its level by BLEND, 0.1 .. 1 */
