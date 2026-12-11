/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Andy (soundbydrp-art) */
/* UNDERTOW: a Reese bass for the M-VAVE FM-1, from classic to neuro. The app's half of the contract with fm1-base
 * (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "UNDERTOW"
#define APP_SPLASH_RGB RGB(99, 240, 218)
#define APP_BLOCK 128u                   /* frames per audio block: 2.9 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */
#define APP_CANVAS_PX (240u * 164u)      /* the main area between the header and the footer, drawn whole */
#define APP_OVERLOAD                     /* a block over 90 % of its time: unison voices shed (dsp_shed) */
void app_overload(void);

/* the store's objects (numbers kept from release to release): the settings, the panel's calibration, and since 0.2
 * each patch its own, by the patch's number (app.c PT_*: a patch with its shapes and matrix is ~820 bytes, and six
 * outgrew the settings' 3840). The 64 saved patches of a later build will want the store's pool instead of a pair
 * each */
enum { OBJ_SESSION, OBJ_PANEL, OBJ_PATCH0, OBJ_PATCH7 = OBJ_PATCH0 + 7, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, \
                       0xA5000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine's tables, then the saved session (or the factory's) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect"): see app_expect in app.c */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_HOST_CMD                     /* (its own commands: "overload N") */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
