/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW's movement pages, part of app.c (included after its drawing kit): ENV 1, ENV 2, LFO 1 and LFO 2's SHAPE
 * and TIMING pages, MOD and MOD 2, the black keys as tools and destinations, and their lights. The shapes and the
 * matrix are the patch's (P.g, P.mod); a change to a shape's points goes in with dsp_shape_busy up, so the render
 * never plays one half changed. */

static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static const char *const TOOL_NAME[NBLACK] = {"X2 DOUBLE", "/2 HALF", "DELETE", "MIRROR", "FLIP", "SNAP",
                                              "RANDOM", "SMOOTH", "COPY", "PASTE", "UNDO"};
static const char *const KEY_NAME[NBLACK] = {"F#3", "G#3", "A#3", "C#4", "D#4", "F#4", "G#4", "A#4", "C#5", "D#5",
                                             "F#5"};
static const char *const SNAP_NAME[SNAP_N] = {"OFF", "1/4", "1/8", "1/16", "1/32"};
static const char *const ETRIG_NAME[TR_N] = {"NOTE", "LEGATO", "LOOP"};
static const char *const LTRIG_NAME[3] = {"FREE", "NOTE", "ONCE"};
static const char *const EMODE_NAME[TM_N] = {"MS", "SYNC", "KEY"};
static const char *const LMODE_NAME[TM_N] = {"HZ", "SYNC", "KEY"};

#define UNDO_N 8u
typedef struct {
    uint8_t g, n, stock, snap;
    spt_t p[SHP_PTS];
} undo_t;
static struct {
    uint8_t spos[G_N];                   /* the POINT knob on each shape: 2k is point k, 2k+1 the + after it */
    uint8_t mdest;                       /* the MOD pages' destination */
    uint8_t det[4];                      /* each MOD knob's clicks held at 0 so far */
    uint32_t tool_at;                    /* a tool's pill, for a second */
    char pill[32];
    undo_t undo[UNDO_N];                 /* the last 8 changes to a shape */
    uint32_t undo_w, undo_n;
    uint32_t edit_at;                    /* the last knob edit: a pause makes the next turn a new step of UNDO */
    uint8_t edit_k, edit_g;
    shape_t clip;
    uint8_t clip_ok, clip_lfo;
    uint32_t seed;
} mv = {.mdest = D_CUTOFF, .seed = 0x5EED1234u};

static int page_g(uint32_t page)          /* the shape a SHAPE or TIMING page shows, -1 none */
{
    switch (page) {
    case PG_ENV1S: case PG_ENV1T: return G_ENV1;
    case PG_ENV2S: case PG_ENV2T: return G_ENV2;
    case PG_LFO1S: case PG_LFO1T: return G_LFO1;
    case PG_LFO2S: case PG_LFO2T: return G_LFO2;
    default: return -1;
    }
}
static int page_shape(uint32_t p) { return p == PG_ENV1S || p == PG_ENV2S || p == PG_LFO1S || p == PG_LFO2S; }
static int page_mod(uint32_t p) { return p == PG_MOD || p == PG_MOD2; }
static int black_of(uint32_t key)         /* key 0 = F3: its black key's index, -1 a white one */
{
    uint32_t b;
    for (b = 0; b < NBLACK; b++)
        if (BLACK_KEY[b] == key) return (int)b;
    return -1;
}

/* the shape g plays: YOURS, or the stock one picked */
static void shown(uint32_t g, shape_t *out)
{
    *out = P.g[g];
    if (P.g[g].stock) stock_get(P.g[g].stock, G_IS_LFO(g), out);
}
static uint32_t pos_of(uint32_t g, const shape_t *v)   /* the POINT knob, kept on the shape */
{
    uint32_t m = 2u * v->n - 2u;
    return mv.spos[g] > m ? m : mv.spos[g];
}

static void move_patch_loaded(void)       /* another patch: UNDO's steps were the last one's */
{
    mv.undo_n = 0;
}

static void pill(const char *a, const char *b)   /* a tool names itself for a second (and to a screen reader) */
{
    mv.pill[0] = 0;
    text_cat(mv.pill, a);
    if (b && b[0]) {
        text_cat(mv.pill, "  ");
        text_cat(mv.pill, b);
    }
    mv.tool_at = plat_ms() | 1u;
    app_say(a, b ? b : "");
}

/* ------------------------------------------------------------------------------------- shape edits --- */
static void edit_begin(uint32_t g, uint32_t k)   /* before a change to shape g (k: its knob, 9 a tool) */
{
    uint32_t now = plat_ms();
    if (k >= 9u || now - mv.edit_at > 1000u || mv.edit_k != k || mv.edit_g != g) {
        undo_t *u = &mv.undo[mv.undo_w % UNDO_N];
        uint32_t i;
        u->g = (uint8_t)g;
        u->n = P.g[g].n;
        u->stock = P.g[g].stock;
        u->snap = P.g[g].snap;
        for (i = 0; i < SHP_PTS; i++) u->p[i] = P.g[g].p[i];
        mv.undo_w++;
        if (mv.undo_n < UNDO_N) mv.undo_n++;
    }
    mv.edit_at = now;
    mv.edit_k = (uint8_t)k;
    mv.edit_g = (uint8_t)g;
    dsp_shape_busy = 1;
    shape_own(&P.g[g], G_IS_LFO(g));     /* a stock shape becomes YOURS the moment it changes */
}
static void edit_end(void)
{
    dsp_shape_busy = 0;
    ui.r_main = ui.r_foot = ui.r_head = 1;
}
static void undo_drop(void)               /* a tool that changed nothing: its step goes */
{
    if (mv.undo_n) {
        mv.undo_w--;
        mv.undo_n--;
    }
}

static void shape_undo(void)
{
    undo_t *u;
    uint32_t i;
    char t[8];
    if (!mv.undo_n) {
        pill("UNDO", "NOTHING LEFT");
        return;
    }
    mv.undo_w--;
    mv.undo_n--;
    u = &mv.undo[mv.undo_w % UNDO_N];
    dsp_shape_busy = 1;
    P.g[u->g].n = u->n;
    P.g[u->g].stock = u->stock;
    P.g[u->g].snap = u->snap;
    for (i = 0; i < SHP_PTS; i++) P.g[u->g].p[i] = u->p[i];
    dsp_shape_busy = 0;
    t[0] = 0;
    int_text((int32_t)mv.undo_n, t);
    text_cat(t, " LEFT");
    pill("UNDO", t);
    ui.r_main = ui.r_foot = ui.r_head = 1;
}

/* SHAPE's knobs: POINT walks the points and the + between them; TIME, LEVEL and CURVE move the one picked, and on
 * a + they make a point there first */
static void shape_knob(uint32_t g, uint32_t k, int32_t e)
{
    shape_t *s = &P.g[g], v;
    int lfo = G_IS_LFO(g);
    uint32_t pos, i, n;
    shown(g, &v);
    n = v.n;
    pos = pos_of(g, &v);
    if (k == 0u) {
        int32_t d = e > 0 ? 1 : -1, np = (int32_t)pos + d;
        if (n >= SHP_PTS && (np & 1)) np += d;   /* (no + on a full shape) */
        mv.spos[g] = (uint8_t)clamp(np, 0, (int32_t)(2u * n - 2u));
        ui.turned_at[0] = plat_ms();
        ui.r_main = ui.r_foot = 1;
        return;
    }
    if (k == 1u && !(pos & 1u) && (pos == 0u || pos == 2u * n - 2u)) {
        app_say("TIME", "THE ENDS STAY PUT");
        return;
    }
    if (k == 3u && pos == 0u) {
        app_say("CURVE", "NO LINE INTO THE FIRST POINT");
        return;
    }
    edit_begin(g, k);
    if (pos & 1u) {
        int ni = shape_insert(s, pos / 2u);
        if (ni < 0) {
            edit_end();
            undo_drop();
            app_say("SHAPE", "32 POINTS AT MOST");
            return;
        }
        pos = 2u * (uint32_t)ni;
        mv.spos[g] = (uint8_t)pos;
    }
    i = pos / 2u;
    e = accel(EN_K1 + k, e);
    if (k == 1u) {
        int32_t st = s->snap ? (int32_t)snap_step(s->snap) : 24, t = (int32_t)s->p[i].t + e * st;
        if (s->snap) t = (t + st / 2) / st * st;   /* on the grid */
        s->p[i].t = (uint16_t)clamp(t, s->p[i - 1u].t, s->p[i + 1u].t);
    } else if (k == 2u) {
        s->p[i].lv = (int8_t)clamp(s->p[i].lv + e, lfo ? -100 : 0, 100);
    } else {
        s->p[i].cv = (int8_t)clamp(s->p[i].cv + e, -100, 100);
    }
    ui.turned_at[k] = plat_ms();
    edit_end();
}

/* the black keys on a SHAPE page */
static void shape_tool(uint32_t g, uint32_t b)
{
    shape_t *s = &P.g[g], v;
    int lfo = G_IS_LFO(g), r = 0;
    uint32_t pos, k;
    char t[16];
    shown(g, &v);
    pos = pos_of(g, &v);
    switch (b) {
    case 5u:                             /* SNAP: the grid steps (the drawing's, not the shape's) */
        s->snap = (uint8_t)((s->snap + 1u) % SNAP_N);
        pill("SNAP", SNAP_NAME[s->snap]);
        ui.r_main = 1;
        return;
    case 8u:                             /* COPY: the shape as it plays */
        mv.clip = v;
        mv.clip_ok = 1;
        mv.clip_lfo = (uint8_t)lfo;
        pill("COPY", "PASTE IT INTO ANY SHAPE");
        return;
    case 10u: shape_undo(); return;
    case 9u:
        if (!mv.clip_ok) { pill("PASTE", "COPY A SHAPE FIRST"); return; }
        break;
    case 2u:
        if ((pos & 1u) || pos == 0u || pos == 2u * v.n - 2u) { pill("DELETE", "PICK A POINT BETWEEN THE ENDS"); return; }
        break;
    default: break;
    }
    edit_begin(g, 9u);
    switch (b) {
    case 0u: r = shape_double(s); break;
    case 1u: shape_half(s); break;
    case 2u: r = shape_delete(s, pos / 2u); break;
    case 3u: shape_mirror(s); break;
    case 4u: shape_flip(s, lfo); break;
    case 6u: shape_random(s, lfo, &mv.seed); break;
    case 7u: r = shape_smooth(s); break;
    default:                             /* PASTE: the points, an LFO's levels made an ENV's or the other way */
        s->n = mv.clip.n;
        for (k = 0; k < mv.clip.n; k++) {
            int32_t lv = mv.clip.p[k].lv;
            if (mv.clip_lfo && !lfo) lv = (lv + 100) / 2;
            else if (!mv.clip_lfo && lfo) lv = 2 * lv - 100;
            s->p[k] = mv.clip.p[k];
            s->p[k].lv = (int8_t)lv;
        }
        break;
    }
    if (mv.spos[g] > 2u * s->n - 2u) mv.spos[g] = (uint8_t)(2u * s->n - 2u);
    edit_end();
    if (r < 0) {
        undo_drop();
        pill(TOOL_NAME[b], b == 2u ? "PICK A POINT BETWEEN THE ENDS" : "32 POINTS AT MOST");
        return;
    }
    t[0] = 0;
    int_text((int32_t)s->n, t);
    text_cat(t, " PTS");
    pill(TOOL_NAME[b], t);
}

/* ------------------------------------------------------------------------------------------ hooks --- */
static int move_controls(uint32_t page, ctl_t c[4])
{
    int g = page_g(page);
    shape_t *s, v;
    uint32_t k;
    if (page_mod(page)) {                /* the four sources' depths into the destination picked */
        uint32_t base = page == PG_MOD ? 0u : 4u, d = mv.mdest, dead = D_DEAD_MASK >> d & 1u;
        for (k = 0; k < 4u; k++) {
            ctl_set(&c[k], src_name(base + k), FM_MOD, -100, 100, dead ? 0 : (void *)&P.mod[d][base + k]);
            c[k].sgn = 1;
        }
        return 1;
    }
    if (g < 0) return 0;
    s = &P.g[g];
    shown((uint32_t)g, &v);
    if (page_shape(page)) {
        ctl_set(&c[0], "POINT", FM_SPOINT, 0, (int16_t)(2u * v.n - 2u), s);
        ctl_set(&c[1], "TIME", FM_STIME, 0, SHP_T1, s);
        ctl_set(&c[2], "LEVEL", FM_SLEVEL, G_IS_LFO(g) ? -100 : 0, 100, s);
        ctl_set(&c[3], "CURVE", FM_SCURVE, -100, 100, s);
        return 1;
    }
    if (!G_IS_LFO(g)) {                  /* an ENV's TIMING */
        if (s->mode == TM_SYNC) ctl_set(&c[0], "LENGTH", FM_DIV, 0, NDIV - 1, &s->div);
        else ctl_set(&c[0], "LENGTH", FM_ELEN, 0, 100, &s->rate);
        ctl_set(&c[1], "TRIG", FM_ENUM, 0, TR_N - 1, &s->trig);
        c[1].names = ETRIG_NAME;
        ctl_set(&c[2], "SUSTAIN", FM_SUS, 0, v.n, &s->hold);
        ctl_set(&c[3], "VELOCITY", FM_PCT, 0, 100, &s->amt);
    } else {                             /* an LFO's */
        if (s->mode == TM_SYNC) ctl_set(&c[0], "RATE", FM_DIV, 0, NDIV - 1, &s->div);
        else if (s->mode == TM_KEY) ctl_set(&c[0], "RATE", FM_RATIO, 0, NRATIO - 1, &s->ratio);
        else ctl_set(&c[0], "RATE", FM_LRATE, 0, 100, &s->rate);
        ctl_set(&c[1], "TRIG", FM_ENUM, 0, 2, &s->trig);
        c[1].names = LTRIG_NAME;
        ctl_set(&c[2], "FADE", FM_FADE, 0, 100, &s->hold);
        ctl_set(&c[3], "PHASE", FM_PHASE, 0, 100, &s->amt);
    }
    return 1;
}

static int32_t move_ctl_get(const ctl_t *c)   /* SHAPE's knobs: what the point picked has */
{
    int g = page_g(ui.page);
    shape_t v;
    uint32_t pos, i, seg = 0;
    if (g < 0) return 0;
    shown((uint32_t)g, &v);
    pos = pos_of((uint32_t)g, &v);
    i = pos / 2u;
    switch (c->fmt) {
    case FM_SPOINT: return (int32_t)pos;
    case FM_STIME: return pos & 1u ? ((int32_t)v.p[i].t + v.p[i + 1u].t) / 2 : v.p[i].t;
    case FM_SLEVEL:
        return pos & 1u ? iround(shp_level(&v, ((float)v.p[i].t + (float)v.p[i + 1u].t) * 0.5f, &seg)) : v.p[i].lv;
    default: return pos & 1u ? v.p[i + 1u].cv : v.p[i].cv;   /* (on a +: the line it sits on) */
    }
}

static void signed_text(int32_t x, char *v)   /* +40, 0, -30 */
{
    if (x > 0) text_cat(v, "+");
    int_text(x, v + (x > 0));
}

static void lfo_hz_text(float hz, char *v, const char **u)
{
    if (hz < 10.0f) small_text(hz, v);
    else int_text(iround(hz), v);
    *u = "HZ";
}

static int move_ctl_text(const ctl_t *c, char *v, const char **u)
{
    int32_t x;
    int g = page_g(ui.page);
    if (c->fmt < FM_SPOINT) return 0;
    x = ctl_get(c);
    switch (c->fmt) {
    case FM_SPOINT: {
        shape_t sv;
        if (g < 0) break;
        shown((uint32_t)g, &sv);
        if (x & 1) text_cat(v, "+");
        else {
            int_text(x / 2 + 1, v);
            text_cat(v, "/");
            int_text(sv.n, v + slen(v));
        }
        break;
    }
    case FM_STIME: fix_text((float)x / (float)SHP_T1, 2, v); break;
    case FM_SLEVEL:
        if (g >= 0 && G_IS_LFO(g)) signed_text(x, v);
        else int_text(x, v);
        break;
    case FM_SCURVE: case FM_MOD: signed_text(x, v); break;
    case FM_ELEN: time_text(env_len_s((uint32_t)x), v, u); break;
    case FM_LRATE: lfo_hz_text(lfo_hz((uint32_t)x), v, u); break;
    case FM_DIV: text_cat(v, DIV_NAME[clamp(x, 0, NDIV - 1)]); break;
    case FM_RATIO: text_cat(v, RATIO_NAME[clamp(x, 0, NRATIO - 1)]); break;
    case FM_SUS:
        if (!x) text_cat(v, "OFF");
        else { int_text(x, v); *u = "PT"; }
        break;
    case FM_FADE:
        if (!x) text_cat(v, "OFF");
        else time_text(fade_s((uint32_t)x), v, u);
        break;
    case FM_PHASE: int_text(x * 360 / 100, v); *u = "DEG"; break;
    default: return 0;
    }
    return 1;
}

static int move_algo_info(uint32_t page, const char **label, const char **val)
{
    static char lb[20];
    int g = page_g(page), b;
    if (page_mod(page)) {
        b = dest_black(mv.mdest);
        lb[0] = 0;
        if (b >= 0) {
            text_cat(lb, "KEY ");
            text_cat(lb, KEY_NAME[b]);
        } else {
            text_cat(lb, "ALGORITHM ");
            int_text((int32_t)mv.mdest + 1, lb + slen(lb));
            text_cat(lb, "/28");
        }
        *label = lb;
        *val = dest_group(mv.mdest);
        return 1;
    }
    if (g < 0) return 0;
    if (page_shape(page)) {
        uint32_t st = P.g[g].stock;
        lb[0] = 0;
        if (st) {
            text_cat(lb, "STOCK ");
            int_text((int32_t)st, lb + slen(lb));
            text_cat(lb, "/21");
        } else {
            text_cat(lb, "SHAPE");
        }
        *label = lb;
        *val = stock_name(st);
    } else {
        *label = "MODE";
        *val = G_IS_LFO(g) ? LMODE_NAME[P.g[g].mode % TM_N] : EMODE_NAME[P.g[g].mode % TM_N];
    }
    return 1;
}

static int move_algo_turn(int32_t e)
{
    int g = page_g(ui.page), d = e > 0 ? 1 : -1;
    if (page_mod(ui.page)) {
        mv.mdest = (uint8_t)clamp((int32_t)mv.mdest + d, 0, D_N - 1);
        app_say(dest_name(mv.mdest), D_DEAD_MASK >> mv.mdest & 1u ? "IN A LATER BUILD" : dest_group(mv.mdest));
    } else if (g >= 0 && page_shape(ui.page)) {   /* the stock shapes, YOURS first: each heard as it lands */
        P.g[g].stock = (uint8_t)clamp((int32_t)P.g[g].stock + d, 0, STOCK_N - 1);
        app_say(stock_name(P.g[g].stock), "");
    } else if (g >= 0) {
        P.g[g].mode = (uint8_t)clamp((int32_t)P.g[g].mode + d, 0, TM_N - 1);
        app_say("MODE", G_IS_LFO(g) ? LMODE_NAME[P.g[g].mode] : EMODE_NAME[P.g[g].mode]);
    } else {
        return 0;
    }
    ui.algo_at = plat_ms();
    ui.r_main = ui.r_foot = ui.r_head = 1;
    return 1;
}

static int move_turn(uint32_t k, int32_t e)
{
    int g = page_g(ui.page);
    if (g >= 0 && page_shape(ui.page)) {
        shape_knob((uint32_t)g, k, e);
        return 1;
    }
    if (page_mod(ui.page)) {             /* a depth: it pauses at 0 for a few clicks, so a route clears by feel */
        uint32_t src = (ui.page == PG_MOD ? 0u : 4u) + k, d = mv.mdest;
        int32_t v, nv;
        if (D_DEAD_MASK >> d & 1u) {
            app_say(dest_name(d), "IN A LATER BUILD");
            return 1;
        }
        v = P.mod[d][src];
        e = accel(EN_K1 + k, e);
        if (v == 0) {
            if (++mv.det[k] < 3u) {
                ui.turned_at[k] = plat_ms();
                ui.r_foot = 1;
                return 1;
            }
            nv = e;
        } else {
            nv = v + e;
            if ((v > 0 && nv < 0) || (v < 0 && nv > 0)) nv = 0;
        }
        if (nv == 0) mv.det[k] = 0;
        P.mod[d][src] = (int8_t)clamp(nv, -100, 100);
        ui.turned_at[k] = plat_ms();
        ui.r_main = ui.r_foot = 1;
        return 1;
    }
    return 0;
}

/* a key goes down: on SHAPE pages the black ones are tools, on MOD pages they pick the destination, and with SEL
 * held they jump there from any page. 1: taken (no note) */
static int move_key(uint32_t key)
{
    int b = black_of(key), g = page_g(ui.page);
    if (b < 0) return 0;
    if (g >= 0 && page_shape(ui.page)) {
        shape_tool((uint32_t)g, (uint32_t)b);
        return 1;
    }
    if (page_mod(ui.page) || (ui.btn & 1u << B_SEL)) {
        if (!page_mod(ui.page)) page_to(PG_MOD);
        mv.mdest = BLACK_DEST[b];
        app_say(dest_name(mv.mdest), D_DEAD_MASK >> mv.mdest & 1u ? "IN A LATER BUILD" : dest_group(mv.mdest));
        ui.r_main = ui.r_foot = ui.r_head = 1;
        return 1;
    }
    return 0;
}

/* the black keys' lights: on SHAPE pages they glow (SNAP lit while the grid is on); on MOD pages the picked one is
 * lit, and the ones whose destination moves glow brighter with it */
static void move_lights(uint32_t *bright, uint32_t *mid, uint32_t *dim)
{
    uint32_t b, s;
    int g = page_g(ui.page);
    if (g >= 0 && page_shape(ui.page)) {
        for (b = 0; b < NBLACK; b++) *dim |= 1u << BLACK_KEY[b];
        if (P.g[g].snap) *bright |= 1u << BLACK_KEY[5];
        return;
    }
    if (!page_mod(ui.page)) return;
    for (b = 0; b < NBLACK; b++) {
        uint32_t d = BLACK_DEST[b], bit = 1u << BLACK_KEY[b], routed = 0;
        for (s = 0; s < SRC_N; s++) routed |= P.mod[d][s] != 0;
        if (d == mv.mdest) *bright |= bit;
        else if (routed && !(D_DEAD_MASK >> d & 1u)) {
            if (fm_fabsf(dv.mod[d]) > 0.3f) *bright |= bit;
            else *mid |= bit;
        } else *dim |= bit;
    }
}

/* ----------------------------------------------------------------------------------------- drawing --- */
#define SX0 12
#define SW 216

static void label_at(int32_t sx, int32_t y, const char *t, uint16_t col)   /* centred on sx, kept on the screen */
{
    int32_t w = text_w(&FONT_T, t), x = sx - w / 2;
    if (x < 2) x = 2;
    if (x + w > 238) x = 238 - w;
    cv_text(x, y, &FONT_T, t, col);
}

static int32_t shape_y(float lv, int lfo, int32_t top, int32_t bot)
{
    float f = lfo ? (lv + 100.0f) * 0.005f : lv * 0.01f;
    return bot - iround(fm_clampf(f, 0.0f, 1.0f) * (float)(bot - top));
}
static int32_t shape_x(uint32_t t) { return SX0 + (int32_t)((t * (uint32_t)(SW - 1) + SHP_T1 / 2u) / SHP_T1); }

/* a shape across the canvas, its playhead; the points when asked */
static void draw_shape(uint32_t g, const shape_t *v, int32_t top, int32_t bot, int points)
{
    int lfo = G_IS_LFO(g);
    uint16_t col = SRC_COL[g];
    uint32_t c, k, seg = 0, snap = P.g[g].snap;
    int32_t prev = -1, x;
    /* the grid: quarters, or SNAP's steps; the middle line an LFO's 0 */
    for (k = 1; k < 4u; k++) cv_rect(SX0 + (SW - 1) * (int32_t)k / 4, top, 1, bot - top + 1, UC_GRID);
    if (snap > 1u) {
        uint32_t st = snap_step(snap);
        for (k = st; k < SHP_T1; k += st)
            if (k % (SHP_T1 / 4u)) cv_rect(shape_x(k), bot - 3, 1, 4, UC_GRID2);
    }
    cv_rect(SX0, top, SW, 1, UC_GRID);
    cv_rect(SX0, bot, SW, 1, UC_GRID2);
    cv_rect(SX0, (top + bot) / 2, SW, 1, lfo ? UC_GRID2 : UC_GRID);
    if (P.g[g].stock && points) {        /* YOURS waits as a ghost under a stock shape */
        const shape_t *y = &P.g[g];
        int32_t py = -1;
        for (c = 0; c < SW; c++) {
            int32_t yy = shape_y(shp_level(y, (float)c * (float)SHP_T1 / (float)(SW - 1), &seg), lfo, top, bot);
            cv_rect(SX0 + (int32_t)c, py < 0 || py > yy ? yy : py, 1, py < 0 ? 1 : (py > yy ? py - yy : yy - py) + 1,
                    UC_DEAD);
            py = yy;
        }
        seg = 0;
    }
    for (c = 0; c < SW; c++) {
        int32_t y = shape_y(shp_level(v, (float)c * (float)SHP_T1 / (float)(SW - 1), &seg), lfo, top, bot);
        tr0[c] = (int16_t)(prev < 0 ? y : prev);
        tr1[c] = (int16_t)y;
        prev = y;
    }
    trace(SX0, SW, tr0, tr1, col, blend(col, UC_BG, 70));
    if (points)
        for (k = 0; k < v->n; k++) disc(shape_x(v->p[k].t), shape_y(v->p[k].lv, lfo, top, bot), 2, col);
    x = SX0 + iround(fm_clampf(dv.gx[g], 0.0f, 1.0f) * (float)(SW - 1));   /* the playhead */
    cv_rect(x, top, 1, bot - top + 1, blend(UC_TXT, UC_BG, 110));
}

static void draw_pill(uint16_t col)
{
    int32_t w;
    if (!mv.tool_at || plat_ms() - mv.tool_at > 1000u) return;
    w = text_w(&FONT_XS, mv.pill) + 16;
    cv_rect(120 - w / 2, 4, w, 20, blend(col, UC_BG, 90));
    text_c(120, 7, &FONT_XS, mv.pill, UC_TXT);
}

static void draw_shape_page(uint32_t g)
{
    const int32_t top = 40, bot = 150;
    shape_t v;
    int lfo = G_IS_LFO(g);
    uint16_t col = SRC_COL[g];
    uint32_t pos, i;
    char t[28];
    shown(g, &v);
    chip(col);
    t[0] = 0;                            /* the shape's points, and the grid when it is on */
    if (P.g[g].snap) {
        text_cat(t, "SNAP ");
        text_cat(t, SNAP_NAME[P.g[g].snap]);
        text_cat(t, "  ");
    }
    int_text(v.n, t + slen(t));
    text_cat(t, " PTS");
    text_r(230, 6, &FONT_T, t, UC_LBL);
    draw_shape(g, &v, top, bot, 1);
    if (P.g[g].stock) text_c(SX0 + SW / 2, bot + 2, &FONT_T, "EDIT IT AND IT BECOMES YOURS", UC_LBL);   /* (in
                                          * the middle: clear of the first and last points' rings) */
    if (!lfo && v.hold && v.hold <= v.n) {   /* where SUSTAIN holds */
        int32_t sx = shape_x(v.p[v.hold - 1u].t), sy = shape_y(v.p[v.hold - 1u].lv, 0, top, bot);
        text_r(sx - 7, sy - 16 < top ? sy + 5 : sy - 16, &FONT_T, "S", col);   /* (left of the point's guide) */
    }
    pos = pos_of(g, &v);
    i = pos / 2u;
    if (pos & 1u) {                      /* a +: where a point would go */
        uint32_t seg = 0, tm = ((uint32_t)v.p[i].t + v.p[i + 1u].t) / 2u;
        int32_t px = shape_x(tm), py = shape_y(shp_level(&v, (float)tm, &seg), lfo, top, bot);
        cv_rect(px - 5, py, 11, 1, UC_TXT);
        cv_rect(px, py - 5, 1, 11, UC_TXT);
    } else {                             /* the point picked: ringed, its guides, its time and level */
        int32_t px = shape_x(v.p[i].t), py = shape_y(v.p[i].lv, lfo, top, bot), tx;
        vdash(px, py + 4, bot, UC_GRID2);
        hdash(SX0, px - 4, py, UC_GRID2);
        disc(px, py, 6, UC_TXT);
        disc(px, py, 4, UC_BG);
        disc(px, py, 2, col);
        t[0] = 0;
        fix_text((float)v.p[i].t / (float)SHP_T1, 2, t);
        text_cat(t, "  ");
        if (lfo) signed_text(v.p[i].lv, t + slen(t));
        else int_text(v.p[i].lv, t + slen(t));
        tx = px + 10 + text_w(&FONT_XS, t) > 232 ? px - 10 - text_w(&FONT_XS, t) : px + 10;
        cv_text(tx, py - 20 < top ? py + 6 : py - 20, &FONT_XS, t, UC_TXT);
    }
    draw_pill(col);
}

static void draw_timing_page(uint32_t g)
{
    shape_t v;
    const shape_t *s = &P.g[g];
    int lfo = G_IS_LFO(g);
    uint16_t col = SRC_COL[g];
    char a[24], b[40];
    const char *u = "";
    shown(g, &v);
    chip(col);
    draw_shape(g, &v, 44, 112, 0);
    a[0] = b[0] = 0;                     /* how long it runs, or how fast; what starts it */
    if (!lfo) {
        if (s->mode == TM_SYNC) { text_cat(a, DIV_NAME[s->div % NDIV]); text_cat(b, "LONG, TO THE TEMPO"); }
        else {
            time_text(env_len_s(s->rate), a, &u);
            text_cat(a, u);
            text_cat(b, s->mode == TM_KEY ? "AT C2, SHORTER UP THE KEYS" : "LONG");
        }
        cv_text(10, 120, &FONT_B, a, UC_TXT);
        cv_text(14 + text_w(&FONT_B, a), 123, &FONT_T, b, UC_LBL);
        cv_text(10, 142, &FONT_T, s->trig == TR_NOTE ? "EVERY NOTE STARTS IT" :
                                  s->trig == TR_LEGATO ? "A NOTE FROM NONE HELD STARTS IT" :
                                                         "IT LOOPS WHILE A KEY IS DOWN", UC_LBL);
        if (s->hold && s->hold <= v.n) {
            int32_t sx = shape_x(v.p[s->hold - 1u].t);
            vdash(sx, 44, 112, col);
            label_at(sx, 32, "HOLDS", col);
        }
    } else {
        if (s->mode == TM_SYNC) { text_cat(a, DIV_NAME[s->div % NDIV]); text_cat(b, "A CYCLE, TO THE TEMPO"); }
        else if (s->mode == TM_KEY) { text_cat(a, RATIO_NAME[s->ratio % NRATIO]); text_cat(b, "THE NOTE'S FREQUENCY"); }
        else { lfo_hz_text(lfo_hz(s->rate), a, &u); text_cat(a, " "); text_cat(a, u); text_cat(b, "CYCLES A SECOND"); }
        cv_text(10, 120, &FONT_B, a, UC_TXT);
        cv_text(14 + text_w(&FONT_B, a), 123, &FONT_T, b, UC_LBL);
        cv_text(10, 142, &FONT_T, s->trig == TR_FREE ? "RUNS ON ACROSS NOTES" :
                                  s->trig == TR_LNOTE ? "EVERY NOTE STARTS IT AT PHASE" :
                                                        "ONE CYCLE A NOTE, THEN IT HOLDS", UC_LBL);
        if (s->trig != TR_FREE) {
            int32_t sx = shape_x((uint32_t)s->amt * SHP_T1 / 100u);
            vdash(sx, 44, 112, col);
            label_at(sx, 32, "STARTS", col);
        }
    }
}

static void draw_mod_page(void)
{
    uint32_t base = ui.page == PG_MOD ? 0u : 4u, d = mv.mdest, k, dead = D_DEAD_MASK >> d & 1u, b;
    const char *label, *val;
    move_algo_info(ui.page, &label, &val);
    cv_text(10, 5, &FONT_T, label, UC_LBL);
    cv_text(10, 20, &FONT_T, dest_group(d), UC_LBL);
    cv_text(10, 32, &FONT_L, dest_name(d), dead ? UC_DEAD : UC_TXT);
    if (dead) cv_text(10, 66, &FONT_T, "COMES WITH A LATER BUILD", UC_DEAD);
    for (k = 0; k < 4u; k++) {           /* each source's depth from the middle, its tick moving with it */
        uint32_t s = base + k;
        int32_t y = 80 + (int32_t)k * 16, a = P.mod[d][s], cx = 146, f = a * 80 / 100;
        uint16_t col = SRC_COL[s];
        cv_text(10, y, &FONT_T, src_name(s), dead ? UC_DEAD : col);
        cv_rect(66, y + 4, 161, 3, UC_RULE);
        cv_rect(cx, y + 1, 1, 9, UC_LBL);
        if (f) cv_rect(f > 0 ? cx : cx + f, y + 4, f > 0 ? f : -f, 3, col);
        if (a && !dead) {
            int32_t tk = cx + iround((float)f * fm_clampf(dv.src[s], -1.0f, 1.0f));
            cv_rect(tk, y, 1, 11, UC_TXT);
        }
    }
    for (b = 0; b < NBLACK; b++) {       /* the black keys: the one picked lit, the ones that move glowing */
        uint32_t dd = BLACK_DEST[b], s, routed = 0;
        int32_t x = 12 + (int32_t)b * 20;
        uint16_t c = UC_RULE;
        for (s = 0; s < SRC_N; s++) routed |= P.mod[dd][s] != 0;
        if (dd == d) c = UC_TXT;
        else if (routed && !(D_DEAD_MASK >> dd & 1u)) c = blend(UC_TEAL, UC_BG, fm_fabsf(dv.mod[dd]) > 0.3f ? 220 : 120);
        cv_rect(x, 147, 14, 11, c);
    }
}

static int move_draw(void)
{
    int g = page_g(ui.page);
    if (page_mod(ui.page)) draw_mod_page();
    else if (g >= 0 && page_shape(ui.page)) draw_shape_page((uint32_t)g);
    else if (g >= 0) draw_timing_page((uint32_t)g);
    else return 0;
    return 1;
}

#ifdef PLAT_HOST
static int move_expect(const char *what, int *got)
{
    int g = page_g(ui.page);
    shape_t v;
    if (g < 0) g = G_ENV1;
    shown((uint32_t)g, &v);
    if (!strcmp(what, "pts")) *got = v.n;
    else if (!strcmp(what, "spos")) *got = (int)pos_of((uint32_t)g, &v);
    else if (!strcmp(what, "stock")) *got = P.g[g].stock;
    else if (!strcmp(what, "snap")) *got = P.g[g].snap;
    else if (!strcmp(what, "smode")) *got = P.g[g].mode;
    else if (!strcmp(what, "strig")) *got = P.g[g].trig;
    else if (!strcmp(what, "plevel")) *got = v.p[pos_of((uint32_t)g, &v) / 2u].lv;
    else if (!strcmp(what, "ptime")) *got = v.p[pos_of((uint32_t)g, &v) / 2u].t;
    else if (!strcmp(what, "mdest")) *got = mv.mdest;
    else if (!strcmp(what, "m1")) *got = P.mod[mv.mdest][ui.page == PG_MOD2 ? 4 : 0];
    else if (!strcmp(what, "m3")) *got = P.mod[mv.mdest][ui.page == PG_MOD2 ? 6 : 2];
    else if (!strcmp(what, "undo")) *got = (int)mv.undo_n;
    else if (!strcmp(what, "moved")) *got = (int)dv.moved;
    else return 0;
    return 1;
}
#endif
