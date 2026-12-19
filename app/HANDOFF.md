# UNDERTOW — handoff

Paste this into a new session to resume. Last updated 2026-12-19 (phase 3's sound is built: the render runs in
passes on two cores; the warps (0.2.6-beta), the shapers and NOTCH, COMB and FORMANT (0.2.7-beta) and the effects
(DIRT, PHASER, CHORUS/FLANGER, SQUASH, LOW CUT, TILT, SUB MONO, REVERB on the FX button's four pages: 0.2.8-beta,
published 19 Dec) are out. Andy's CPU page with everything on read EFFECTS 21-23 %; 0.2.9-beta (the effects on both
cores, REVERB at half rate) is ready for him to publish. Next: his new readings, the filthy factory patches, then
phase 4).

## What it is
Andy's own firmware for his M-VAVE FM-1 (newer hardware: UC25HQ80 flash, JEDEC B3 60 14, which current fm1-base
accepts; firmware.json lists both flash IDs, 856014 and B36014). A mono Reese bass synth, "from classic to filthy
neuro": 2 oscillators with unison, the beat (the detune between them), shaping algorithms, a mod matrix on the black
keys with 2 drawn envelopes and 2 drawn LFOs, follow-the-key options, samples as oscillators, PRINT for the MPC 1000.
The full design, the decisions (5 Dec 2026), the panel table and the build plan are in the design doc "UNDERTOW:
Reese bass firmware for the FM-1" (a Claude doc: claude.ai/artifact/YK69HurUDd5CDQVasHHwaZ, Docs container
fd91db14-69fb-4c1f-b1d1-a83081f32932; its Handoff block mirrors this file); mock-ups in "UNDERTOW screens"
(claude.ai/artifact/1ZhY5gfLoG7Y4UoDtHwAA2, slug 0490c821-76b5-4280-8ed8-0f8200d9cf9f).

Repo: github.com/soundbydrp-art/undertow (Andy's, GPL-3.0-only). Site (Pages from main /docs):
soundbydrp-art.github.io/undertow — front page, installer (install/), emulator (emu/), manual, audio tour.

## Releases so far
- 0.1-beta (6 Dec): phase 1, the voice. 0.1.1-beta (11 Dec, 02:49 UTC): the CPU work. 0.1.2-beta (11 Dec, 17:38):
  a new velocity glides in over 3 ms (ORIGIN clicked at note changes). All pre-releases; Andy has 0.1.2 on his FM-1
  and confirmed the click has gone.
- 0.2-beta (11 Dec, 23:46 UTC): phase 2, the movement, from 1107d6a. Andy published it from the prefilled form
  (releases/new?tag=v0.2-beta&target=main&title=UNDERTOW+0.2-beta&prerelease=1); run 48900276592 built, tested,
  attested and published it, then site.yml (run 48900625699, commit 68c3f1f) remade docs/ with its installer.
  undertow-0.2-beta.fwsc 616,816 B, identity FM-1_74000200, sha256 00d962a2...97ff96 (matches SHA256SUMS and the
  site's copy, docs/firmware/). Installed on Andy's FM-1 by 12 Dec, 03:07.
- 0.2.1-beta (12 Dec, 08:50 UTC): the two-core render. Run 48954216814 built, tested, attested and published it;
  site.yml run 48954418354 (commit e40cb8f) remade docs/. undertow-0.2.1-beta.fwsc 616,816 B, identity FM-1_74000201,
  sha256 43fda418...99e995f8 (matches SHA256SUMS and docs/firmware/). On Andy's FM-1 by 09:44.
- 0.2.2-beta (12 Dec, 10:00 UTC): the balanced split, SETUP's WAITS. Run 48960503398 built and published it, site
  run 48960722987 (23dea9b). undertow-0.2.2-beta.fwsc sha256 7068f014...990378e45 (matches docs/firmware/), identity
  FM-1_74000202. Andy's message with "origin stayed the same, as did swarm, and wobble dropped to 22" came at 09:59,
  before 0.2.2 was live (published 10:00:12): most likely still 0.2.1's numbers (asked him to check SETUP's version).
- The install page is always https://soundbydrp-art.github.io/undertow/install/ (the newest release, a few minutes
  after publishing). Since 838c030 it heads the README, and release.yml's prepare job opens every release's notes
  with it. From a session, editing a release and the repo's settings (its About link) are refused (403): Andy can
  set About > Website himself.
- 0.2.3-beta (published 12 Dec, 10:20 UTC; the site c48c51b offers FM-1_74000203): SETUP's K1 is CORES (1 stops the second core
  at once: plat_cpu2_set(0), dsp_cores(0); 2 starts it at the next start; the session's cores byte, 0.2's 0 read as
  2; SAVE keeps it). Link:
  https://github.com/soundbydrp-art/undertow/releases/new?tag=v0.2.3-beta&target=main&title=UNDERTOW+0.2.3-beta&prerelease=1
  The A/B (Andy, 14 Dec, 0.2.3): ORIGIN 20 % at CORES 2, 19 % at CORES 1 (the idle second core costs ~1 %), and
  SETUP's VOICE 1 % under CPU: the extra (~6 % over 0.1.2's 13 %; ORIGIN wasn't read on 0.2) is in app_render.
  CLOCK lost its place on SETUP's K1 (it was a dash): it needs a home when it comes.
- 0.2.4-beta (published 14 Dec, 01:17 UTC; run 49190399658, site run 49190690827, d8b32b7): the CPU page (GLO,
  third press): each part's share of the block on the first core, averaged ~0.2 s (dsp.c STAMP at each pass's end:
  dv.prof[DSP_PR_*]; app_render's events before and limiter after: prof_ev, prof_lim), ALL and CPU, CORES on K1.
  Andy's first "nothing was added when glo pressed" (01:18) was 0.2.3 reinstalled: the install page offered 0.2.4
  only from ~01:18. His photos (15 Dec, both at CORES 1) are under Readings.
- 0.2.5-beta (published 15 Dec, 10:01 UTC, from 1d449d0; run 49513262381, site run 49513900238, e3fefaa):
  undertow-0.2.5-beta.fwsc 616,816 B, sha256 7ef7e210...17051f30 (matches docs/firmware/). The voice cheaper on the
  first core, the same sound to the bit (below, "How it is kept cheap (0.2.5)"); at one core the CPU page's two waiting rows read 2ND
  HALF, HERE; the manual's CPU section moved after SETUP's table (0.2.4 put it in the middle of SETUP's). Link:
  https://github.com/soundbydrp-art/undertow/releases/new?tag=v0.2.5-beta&target=main&title=UNDERTOW+0.2.5-beta&prerelease=1
  Device build of d826ac6 (devcheck run 49511333367): image 175,744 B, .ram_text 20,520 B of 32,768 (app RAM code
  16,836 B in 7 functions, none calling out), RAM 60,992 B; no 64-bit multiply beside a load; no soft-float helpers.
- 0.2.6-beta (published 15 Dec, 20:51 UTC, from 5c8344e; run 49521006536 attempt 2, site run 49644376330,
  c792245): undertow-0.2.6-beta.fwsc sha256 eb47f3a0...cd5a1feb3, FM-1_74000206. The eight warps (below, "The
  warps"). Andy published it at 10:40; the build failed cloning the AC79 SDK from gitee.com (TLS dropped, three
  tries), so prepare's draft stayed a draft; he published again at 10:44, which made a second, empty release with the
  same tag. Fixed at 20:48: rerun-failed-jobs through the API (allowed from this session), and Andy deleted the empty
  one before verify ran. (Two releases on one tag break the flow: softprops' upload takes the first in the list, the
  draft; gh release edit and download take the published one by its tag.) If a build fails again: rerun it the same
  way, and tell Andy not to publish again while it's a draft.
  Device build of 6c78105 (devcheck run 49520006283): image 181,340 B, .ram_text 22,628 B of 32,768 (app RAM code
  18,944 B; bebc95a's ctl_pass held osc_step twice, 3,608 instructions, now one call in a loop, 3,014), RAM 63,264
  B; no 64-bit multiply beside a load; no calls out of RAM. A demo of the warps (ORIGIN at CUTOFF 70, each warp's AMOUNT swept up and
  down) went to Andy as an MP3 (made with the simulator: /home/claude/work/warpdemo/demo.txt).
- 0.2.7-beta (published 19 Dec, 01:32 UTC; site commit 91f66c5): the eight shapers and NOTCH, COMB and FORMANT
  (below, "The shapers", "The filters"). Demos went to Andy as MP3s: the shapers (ORIGIN at CUTOFF 70 on the SHAPER
  page, SHAPE 40, each ALGORITHM's DRIVE swept 0-69-0: /home/claude/work/shapedemo/demo.txt) and the filters (NOTCH
  swept, COMB in tune under a riff with MORPH open to closed, FORMANT A to U and back:
  /home/claude/work/filterdemo/demo.txt).
- 0.2.8-beta (published 19 Dec; site commit bf3bf52, 09:47 UTC): the effects (main from 80ab6de). A demo went to Andy as an MP3 (ORIGIN dry, then DIRT TUBE and HARD, PHASER, CHORUS, FLANGER, REVERB stabs, SQUASH
  coming in on a held note, all together: rendered by /home/claude/work/fxdemo/demo.c, not the simulator, so every
  knob is exact).
- 0.2.9-beta: ready, not published (main from 1a9c80b: the effects on both cores, REVERB at half rate; the docs
  and handoff after). Link:
  https://github.com/soundbydrp-art/undertow/releases/new?tag=v0.2.9-beta&target=main&title=UNDERTOW+0.2.9-beta&prerelease=1
- Pull before pushing after a release: site.yml pushes its own commit to main (a push from here is refused as not a
  fast-forward until rebased).

## Layout
- `app/dsp.c`, `app/dsp.h` — the voice and the movement's render (o2 unit). `app/mod.h`, `app/mod.c` — the
  movement's types, stock shapes, tools, names and laws (o2 unit; mod.h's per-step helpers are inline for the RAM
  render). `app/app.c` — pages, controls, patches, session, bassline, MIDI, drawing; it includes `app/move_ui.c`
  (the SHAPE, TIMING and MOD pages). `app/app.h`, `app/fm1.toml`, `app/words.tsv`.
- Tests: `app/tests/same.c` with `tests/same_as.sh [REV]` (the voice against another revision's, float for float, on
  one core and two: for render work that must not change the sound), `app/tests/basic.txt` (185 checks in the
  simulator; 198 since the filters), `migrate.txt` with `ut01-store.img` (a 1 MiB flash
  saved by 0.1.2's simulator: 20 checks), `migrate2.txt` with `ut02-store.img` (0.2.6-beta's simulator: ORIGIN at
  BEAT 43 and DRIVE 12, WOBBLE at CUTOFF 45, WOBBLE the slot: 28 checks), `clicks.c` (note-change clicks),
  `movement.c` (24 checks on the engine),
  `cores.c` (the render on two cores against one, to the bit, 3 ways the second core can behave), `screens.txt` (the
  manual's shots into app/docs/img), `tour.txt` (the audio tour). `tests/run_tests.sh` runs them.
- `app/docs/MANUAL.md`, `app/site/landing.md` (release site, base/tools/make_site.py), `app/site/preview.md`.
- Root: `build.sh`, `tests/run_tests.sh`, `make_docs.sh`, `.github/workflows/` (release.yml, site.yml,
  devcheck.yml), `firmware.json` (written by the build from fm1.toml).
- `base/` — fm1-base submodule @0a31f39 (bsp @7a9d4da).

## Build, test, release
- Host: `./build.sh --host`, then `sh tests/run_tests.sh`: 198 + 20 + 28 migration checks, clicks under +3 dB,
  movement 24 of 24, two cores the same as one.
- Web: `PATH=/home/claude/shim:$PATH ./build.sh --web` (the shim named `emcc` turns `-sSTACK_SIZE=` into
  `-sTOTAL_STACK=` for Ubuntu's emcc 3.1.6; recreate it if the workspace is new). `make_docs.sh VERSION` rebuilds
  docs/ (emu, manual, words, fonts, screenshots).
- Device code: Actions > Device code check (devcheck.yml). Dispatch with
  `gh api -X POST repos/soundbydrp-art/undertow/actions/workflows/devcheck.yml/dispatches -f ref=main` (`gh workflow
  run` needs GraphQL, which this environment refuses); logs with `gh api .../actions/jobs/ID/logs`. On 9bd6444 (run
  48953571176, the two-core render): image 169,056 B; .ram_text 16,820 of 32,768 B (app RAM code 13,136 B in 4
  functions: ctl_pass 2,662 instructions, osc_pass 199, chain_pass 574, out_pass 324, none calling out); RAM
  .data+.bss 57,960 of 98,304 B (the second core's stack and the passes' buffers: +14.6 KB); pool 191,460 of 344,064
  B; no soft-float helpers. The oscillator loop is as before: 17 instructions a sample mono, 20 stereo.
- Releasing: Claude sessions can't push tags (the git proxy answers 403; don't retry). Andy publishes the release on
  GitHub's website from a prefilled releases/new link (tag vX.Y or vX.Y-beta on main, pre-release for -beta); that
  makes the tag and starts release.yml (prepare turns it back to a draft, build fills it, verify publishes it and
  dispatches site.yml). Before that, here: `PATH=/home/claude/shim:$PATH ./make_docs.sh VERSION`, then
  `git checkout -- docs/index.html docs/manual/index.html` (make_docs writes preview pages without the Install link;
  site.yml remakes them at the release) and push. The emulator's `reader/words.js` 404 is base's optional fm1-reader
  voice, caught by the page (as in 0.1).
- From a session: `gh release download` is refused (GraphQL); `gh api repos/OWNER/REPO/releases/assets/ID -H 'Accept:
  application/octet-stream'` works. Actions artifact blobs, the Pages settings API and soundbydrp-art.github.io from
  the shell are blocked; WebFetch reads the site.
- Installing on Windows stuck at 0 % twice (the browser didn't see the update loader's port): quit Chrome fully and
  any MIDI programs, power-cycle the FM-1 (it stays in update mode), another USB port, Install again; or the MacBook.

## Phase 2 as built (MOVEMENT)
- The engine (dsp.c): every step (8 samples, 5.5 kHz) mov_step moves the four shapes on and reads the sources, then
  the routes (compiled once a block from P.mod, skipping zero depths and the later builds' destinations) sum into
  m[D_N]; each moved destination is worked out from its knob's position plus m, clamped. A patch with no routes
  renders bit-identical to 0.1.2. Depth = sign·(a/100)². At +100: PITCH ±24 st (the whole voice and since 951afec its
  sub too), PITCH A/B their oscillator, CUTOFF ±10 octaves, LFO RATE ×/÷16, LEVEL ×(1+m) 0..2, PAN equal power, the
  rest the knob's whole range. DRIVE moved keeps SOFT in (no jump at 0). LEVEL and PAN ease over the step.
- Shapes (mod.h): up to 32 points {t 0..3840, level, curve}; ENV levels 0..100, LFO -100..100; a curve is a snap
  (1+k)u/(1+ku) or a swell u/(1+k(1-u)), k = c²·24/10000. 21 stock shapes, YOURS (stock 0) kept while a stock plays.
  S&H and DRIFT roll new levels each cycle. ENV: MS (10 ms–20 s), SYNC (1/32–8 BARS at the BPM), KEY (C2's length,
  shorter up the keys); TRIG NOTE / LEGATO (only from no note held) / LOOP (while the key is down); SUSTAIN holds a
  point while the key is down; VELOCITY. LFO: HZ (0.02–40), SYNC, KEY (×1/4..×4 of the note: audio rate); TRIG FREE /
  NOTE (from PHASE every note) / ONCE (one cycle, then holds); FADE (10 ms–10 s, restarts on a note from silence);
  PHASE. Sources: VEL (the note's), PRESS (the sounding key's pressure or MIDI aftertouch, the larger; smoothed),
  WHEEL (CC1, smoothed), KEY (0 at C2, ±1 four octaves away).
- Pages (move_ui.c): ENV: AMP, ENV 1 SHAPE, ENV 1 TIMING, ENV 2 SHAPE, ENV 2 TIMING; LFO: the LFOs' SHAPE and TIMING;
  SEL: MOD (ENV 1, ENV 2, LFO 1, LFO 2), MOD 2 (VEL, PRESS, WHEEL, KEY). SHAPE: K1 POINT (points and the + between),
  K2 TIME, K3 LEVEL, K4 CURVE; ALGORITHM the stock shapes, YOURS first; editing a stock makes it YOURS; the black keys
  are tools (F#3 X2 DOUBLE, G#3 /2 HALF, A#3 DELETE, C#4 MIRROR, D#4 FLIP, F#4 SNAP, G#4 RANDOM, A#4 SMOOTH, C#5 COPY,
  D#5 PASTE, F#5 UNDO: 8 steps). MOD: the black keys pick F#3 PITCH, G#3 BEAT, A#3 DETUNE, C#4 WARP, D#4 A - B,
  F#4 DRIVE, G#4 SHAPE, A#4 CUTOFF, C#5 RES, D#5 MORPH, F#5 LEVEL (Andy hasn't said yes to this set: sent, no answer
  yet); ALGORITHM steps through all 28; knobs pause 2 clicks at 0; later builds' destinations say IN A LATER BUILD;
  SEL held + a black key opens MOD there. On these pages the black keys play no notes. SETUP's PRESSURE (-5..5) sets
  touch_sens. The black keys' lights: SHAPE pages glow them (SNAP lit while on); MOD lights the picked one and glows
  the routed ones, brighter while they move.
- Storage: the session "UT02" (OBJ_SESSION at 0xFC000: slot, octave, channel, BPM, tune, PRESSURE) and each patch
  its own object by its number (OBJ_PATCH0 + PT_*: 10 objects, 0x97000..0xA6FFF). A patch is ~820 B (38 B of 0.1's
  voice, 4 shapes, the 28x8 matrix). A patch keeps its number from release to release; PRESETS goes by ORDER (clean
  to filthy), and the label's number is the place in ORDER. 0.1's "UT01" session (its six patches inside it) moves
  over at the first start: each saved patch into its object with no movement (as it sounded), the settings into
  UT02 (NPATCH1 = 6 is 0.1's layout). The 64 saved patches of the design want the store's pool (APP_STORE_POOL) later.
- Factory patches (8, by place): ORIGIN, WAREHOUSE (no movement: bit-identical to 0.1.2); JUNGLE (ENV 1 PLUCK on
  CUTOFF +50, VEL +30; cutoff 42); SUB PRESSURE (PRESS on CUTOFF +55); 808 REESE (new: ENV 2 CURVE FALL 154 ms,
  TRIG LEGATO, on PITCH +55, ~7 st drop; LEGATO glide 30, clean sine sub); TECHSTEP (ENV 1 SWELL 654 ms holding at
  its top, CUTOFF +55; cutoff 34); WOBBLE (new: LFO 1 SINE SYNC 1/8, NOTE, PHASE 75, on CUTOFF +60 and DRIVE +45;
  WHEEL on LFO 1 RATE +50: twice as fast); SWARM (no movement). Measured on the host's bassline: peaks -2.9 to -4.5
  dBFS, RMS -11 to -15 dB; 808's drop and slide, JUNGLE's pluck (+15 dB at 1-3 kHz at the attack), TECHSTEP's swell,
  WOBBLE's 5.7 Hz at 172 BPM and SUB PRESSURE's PRESS (centroid 670 Hz to 2.4 kHz) all checked.
- Cost: on the host a SWARM-like 16 voices took 0.549 % of real time with no routes and 0.783 % with 10 routes
  (DETUNE and WIDTH re-lay the unison every step) and a KEY-rate LFO. On the FM-1 it is about 1 %: Andy's SWARM
  reads 38-40 % with an LFO on DETUNE and WIDTH, up 1 % at the LFO's peak (38 % on 0.1.2). The host's per-step work
  is a far bigger share of its time than on the FM-1, where the per-sample oscillator loop dominates.

## Two cores (since 0.2.1)
- dsp.c's render runs in passes (the block's 16 steps each): ctl_pass (the first core: pitch, movement, the
  oscillators' increments and gains into ost[step][osc], the filter's coefficients, drive, the sub's table, LEVEL
  and PAN into cst[step], the THRU sub into sbuf and the noise into nbuf, drawing rnd() in 0.2's order beside S&H);
  osc_pass(c) (core c's voices over the block into ibus[c][ch]: of each oscillator [0, n/2) on the first core,
  [n/2, n) on the second, so A voice k and B voice k stay together for phase 3's FM and RM); chain_pass(ch) (the
  buses summed, sub, noise, SOFT, LP24 or SVF with the step's coefficients, the half-band into dout[ch]: the
  second core takes the right); out_pass (the amp, a CLEAN sub, LEVEL and PAN, the scope). passes() (XIP) hands
  the jobs (plat_cpu2_run), does its own share, waits; a job refused, or dropped (plat_cpu2_wait -1: cpu2_fallback,
  the core given up), is done on the first core from a copy of the state before it (the upper voices' phases; the
  right's ladder, SVF and half-band). The filter's coefficients are per step, passed in (no globals: two channels on
  two cores at once).
- The sound is 0.2's to the bit: six simulator scenes (every patch, the filter types, WIDTH to mono and back, S&H
  with noise, the guard, wheel, pressure, glide, PITCH, LEVEL, PAN) byte for byte against 0.2's build, and cores.c.
  On the host the passes are a little faster than 0.2's loop on one core.
- fm1.toml cpu2 = true, cpu2_fallback = true; app_init: two_cores = plat_cpu2_set(1) == 0, dsp_cores(two_cores).
  SETUP's CORES row: 2 with WAITS (the first core's waits for the second, % of the block's time, ~0.2 s average:
  plat_ticks24 around plat_cpu2_wait in passes), or 1 with plat_cpu2_gave_up's reason (2ND MISREAD, LATE, BARRED,
  FAULTED, SILENT).
- Since 0.2.5: with one voice each (UPPER == n for both oscillators: one_bus) the second core's buses are neither
  cleared nor summed; a mono block's chain is filt_pass (the first core: buses, sub, noise, SOFT, the filter, into
  hb[0]) then the half-band's outputs shared (dec_pass: 0 the first half here, 1 the second as a job, 2 all), then
  next_pass (the history moved on). A dropped job's half is done again here (it writes only its outputs).
- Measured on 0.2.1 (Andy, 12 Dec): SWARM 27 % (0.2: 38-40), WOBBLE 23 % (32), ORIGIN 18 % (13). 0.2.1 gave the
  second core voices [n/2, n): with one voice each, both of ORIGIN's voices went to it while the first core waited.
  A model that fits SWARM and WOBBLE: the second core ~1.27x slower at the same work (contention on the shared
  memory: the oscillator loop is memory-bound); ORIGIN's extra ~5 % (~145 us a block) fits a core that spins in
  plat_cpu2_wait (csync and a timer read in a loop) slowing the one working, or the second core slow at it alone.
- Since 0.2.2 (d6845fc): the second core takes [UPPER(o), n), UPPER = (n+1)/2, so the first keeps an odd voice, and
  with one voice each (UPPER == n for both) no job is handed over: ORIGIN should be back at ~13 % if the second
  core's idle loop doesn't slow the first; WOBBLE (3+3) ~21 %; SWARM unchanged. If ORIGIN stays at ~18 % with no job,
  the idle second core's polling (base's fm1_cpu1_main: a load and a csync in a loop) costs the first core: ask
  upstream (fm1-base / felucca-bsp) about a pause in that loop. Device build of d6845fc (run 48959744875): image
  169,256 B, .ram_text 16,812 B, RAM 57,964 B, no calls out of the passes.

## Readings from Andy's FM-1 (SETUP's CPU)
- 0.1: ORIGIN 28 %, SWARM 54 %. 0.1.1: ORIGIN 13 %, his SWARM (8+8, lots of detune) 36 %. 0.1.2 after a patch
  reload: his SWARM 38 % at 8+8, 28 % at 8+1: ~1.4 % a unison voice. No dropouts. The guard gives voices back after
  2 s calm (since 0.2; before, only on a patch change).
- 0.2.4's CPU page (15 Dec, photos, both at CORES 1, % of a block): ORIGIN held: events 0.0, setup 0.8, control
  3.7, oscillators 2.0 (+0.2 for the empty second bus), shaper/filter 8.2 (mono, LP24, no drive), output 2.5, end
  0.0, limiter 1.8; ALL 19.6, CPU 19. SWARM: setup 0.8, control 4.6, oscillators 9.1 + 9.1, shaper/filter 6.8 +
  6.8, output 3.4, end 0.1, limiter 1.7; ALL 42.4, CPU 42 (0.2's single loop read 38-40: the passes cost a little
  on one core). The FM-1's cost model that fits these: a float operation ~4-5 cycles (each waits for the last),
  other instructions ~1-2; 1 % of a block is ~10,450 cycles. The half-band is 44 float operations an output (~2.7 %
  a channel plus ~0.4 % for moving its history every step, until 0.2.5), the ladder 39 a sample with one divide
  (~5 %), the output stage ~30 an output (0.2.4), the limiter ~150 cycles a frame (a call per sample).
  Expected on 0.2.5 (estimates): ORIGIN ~13-15 % on one core, a little less on two; SWARM ~35-37 % on one core.
- 0.2.5 (Andy, 15 Dec, 10:06, totals only): ORIGIN 16 % on one core (0.2.4: 19.6), 15-16 % on two (0.2.3: 20);
  SWARM 23 % on two (0.2.1: 27). ORIGIN is ~2 % above the estimate: a CPU page photo would show which row (the
  likeliest: control's remaining per-step work, ctl_pass being 2,990 instructions; or setup's word compare and
  flash misses). The mono half-band shared with the second core gave ~0.5 %.
- 0.2.8 (19 Dec, CPU page photos, CORES 2, effects on): EFFECTS 21.4 % (ORIGIN) and 22.8 % (SWARM); below, "The
  effects". Expected on 0.2.9 (estimate): ~15 % for both.
- 0.2 (12 Dec): his SWARM 38-40 % with an LFO on DETUNE and WIDTH (+1 % at the LFO's peak); WOBBLE 32 %. WOBBLE's
  share, estimated: its 6 voices ~8 %, and ~22 % for a stereo LP24 chain: WIDTH above 0 runs SOFT, the ladder and
  the half-band for both channels (ORIGIN is mono at 13 % with 2 voices; SWARM's chain, LP12, ~16 % in stereo).
  So the ladder in stereo is the dearest part after the oscillators.

## The voice as built (dsp.c)
- 88.2 kHz inside, steps of 16 samples (5.5 kHz control rate): pitch, glide, increments, tables and filter
  coefficients per step; 55-tap half-band FIR (Kaiser 7) down to 44.1 kHz, a block at a time (hb[ch]: 54 samples of
  history, then the block); amp, CLEAN sub, scope at 44.1 kHz.
- Waves SAW, SQUARE, TRIANGLE, SINE, PULSE (25 %): band-limited tables built at boot from their Fourier series
  (~13 ms on the host), 9 levels an octave apart (level L for fundamentals up to 40·2^L Hz), points
  {2048,2048,2048,1024,1024,512,512,256,128}, harmonics {819,409,204,102,51,25,12,6,1}, int16, each level normalised
  to its own peak (tsc[] scales back; without that the band-limited square/pulse clipped: -50 dB junk). 96 KB in
  PLAT_POOL. Measured over F1–E7, the worst audible alias: saw -80.7 dB, square -80.9, pulse -77.8, tri -96. (Smaller
  tables, 64 points up top, were -44 dB: linear interpolation's images.)
- Unison 1–8 per oscillator, uneven spread (JIT), DETUNE = 40·(d/100)^1.8 cents for the outer voices; WIDTH pans
  (equal power); BLEND = outer voices' level (1 - (1-blend)·0.9·|p|), normalised to equal power.
- BEAT: KEY = 30·(b/100)^1.6 cents split ±half between A and B (A below, B above); FIXED = 6·(b/100)² Hz. Measured
  exact (C2, beat 40: 0.2616 Hz; FIXED 50: 1.500 Hz). B PITCH ±24 st on B.
- Sub: sine or triangle, 1 or 2 octaves down, CLEAN (past the shaper and filter: added after the decimator, at
  44.1 kHz, on the amp) or THRU (into the shaper and filter with A and B). Noise: white, ×0.35.
- SOFT shaper: tanh(drive·x)·(0.5/tanh(drive/2)), drive = 1 + 19·(d/100)², off at 0. Its tanh (and the ladder's) is
  tanh_r: the [5/4] Padé approximant clamped at ±3.46, within 0.1 % (-60 dB) of tanh, no exp, one divide.
- LP24: Zavalishin TPT ladder, feedback solved per sample, tanh on the input stage, k = 4·res^1.3, output ×(1+k/2).
  LP12/BP/HP: Simper SVF, Q 0.5–20. Cutoff 20·1000^(c/100) Hz, smoothed in log, KEY tracking around C2 (36).
  States zeroed when the type changes.
- AMP: EXP (attack an RC to 1.3, decay/release exponential, -40 dB at the time) or LINEAR; attack 0.5 ms–5 s,
  decay/release 1 ms–10 s (×10000 over the knob).
- Notes: a 16-deep stack, last note priority; MONO restarts the amp and glides whenever GLIDE > 0; LEGATO restarts
  only from no note held and glides only between overlapping notes. GLIDE = 2·(g/100)² s to 95 %. Sustain pedal,
  all-off, bend (±BEND st), tune (cents). PHASE FREE/RESET/RANDOM on notes from silence.
- OUT_G 1.3: ORIGIN peaks ~-4.5 dBFS at full MASTER; patches balanced to -3.8…-5 dBFS by LEVEL (SUB PRESSURE at 50:
  its sub dominates). Output: soft_limit(x·1.2) (KEYS': linear to 0.7, then a tanh shoulder).
- CPU guard: APP_OVERLOAD → dsp_shed() (one unison voice fewer per oscillator, down to 2); one voice per oscillator
  back (dsp_unshed_one) after GUARD_CALM (689 blocks, 2 s) with no overload while the voice is under 55 %, the wait
  doubling (to 64 s) after an overload that follows soon; all back on a patch change (guard_reset). basic.txt tests
  it with the simulator command "overload N". SETUP shows CPU (plat_cpu_pct), the voice's share (avg/peak), dropouts
  (xruns), the unison cap.
- How it is kept cheap (0.1.1): the oscillators in integer maths (int16 tables, a 15-bit fraction, Q15 gains with
  the table's scale and A-B in them, summed into int32 buses ibl/ibr, then one float conversion a sample; the FM-1's
  float operations each wait on the last, its integer ones hardly do: 0.1's float loop was ~76 cycles a voice-sample).
  The unison layout (each voice's detune ratio and pan: exp2, cos, sin) is worked out only when VOICES, DETUNE, WIDTH,
  BLEND or the CPU guard's cap change (osc_layout, keyed on them); per step only the increments and gains. WIDTH 0 is
  mono: one channel through the shaper, filter and half-band, copied (going back to mono, one block runs in stereo
  with the right fading into the left; going to stereo, the right's states are copied from the left). The filter's
  laws (pow) once a block, its smoothing and coefficients per step. The half-band sums in two accumulators. A block's
  steps and samples (render_steps) run from RAM (PLAT_RAM_CODE, flatten: everything it calls inlined, which the build
  checks; 6.5 KB of the 32 KB): dsp_render works out the block's settings (K) in XIP and calls it via PLAT_FAR.
  Against 0.1 on the host: the same sound (-57…-87 dB difference across the test scenes; extremes, RES 100 and the
  alias sweep unchanged), 33-40 % less time even there. On the device: the oscillator loop 17.5 instructions a
  sample mono, 20.5 stereo (unrolled two samples a turn), SOFT 29 a sample (86 with fm_tanhf).
- How it is kept cheap (0.2.5, the same floats as 0.2.4: tests/same_as.sh, the scenes byte for byte): the control
  pass keeps each costly part's inputs and results (cc: the pitch's exp2 and f0/FS; KEY tracking's divide; the
  cutoff's exp2 and tan, then the coefficients for the RES they hold; the sub's increment and level; the beat's
  step; oc[o]: each oscillator's step, copied from the last when hz, A-B, DETUNE, WIDTH, its layout key and wave are
  the same) and works them out again only when an input differs; mov_step reads a shape's level only where a route
  takes it, or at the block's last step (the screen's); TUNE's divide and BEND's conversion once a block (K). The
  half-band runs over the block and moves its history once. out_pass keeps the voice's state in locals (the
  compiler reread globals after every store to l and r), skips a settled sustain or velocity glide (the step that no
  longer moves it), eases LEVEL and PAN only while they move, takes the peak as bits (umax). The block's settings
  (block_settings: the knobs' laws, the shapes, the routes, src_need) are worked out again only when P (aligned 4,
  compared a word at a time) or the tempo differ, or the UI is mid-shape (dsp_shape_busy). app.c's limiter is inline
  (it was a call per sample), compares |x| with 0.7 as bits, and leaves a settled MASTER gain alone.
- Ruled out for now: a fixed-point half-band (base/bsp/docs/CPU.md: 32x32->64 multiplies beside loads corrupt
  registers on this chip; 32-bit products are too coarse for its coefficients). Next candidates: a polyphase IIR
  half-band (~26 float operations an output against 44; not the same bits), the ladder's coefficients folded (S and
  y4 into one sum: 3 operations a sample fewer, not the same bits), oscillator voices in pairs (half the bus
  read-modify-writes), and for mono, the second core decimating each step while the first filters the next.

## The warps (0.2.6)
- The patch: warp[2] (WP_SYNC, BEND, PWM, MIRROR, QUANT, PD, FM, RM) and wamt[2] (0..100) in what were rsv[4]: 0.1's
  and 0.2's patches read SYNC at 0, no warp; patch_valid checks them. OSC A/B: K1 WARP (FM_ENUM), K2 AMOUNT (FM_PCT).
  D_WARP, D_WARP_A, D_WARP_B left D_DEAD_MASK: AMOUNT (0..1) = knob + WARP + WARP A or B, clamped (ctl_pass, K.wa).
- Per step (osc_step, cached in oc[o] with the amount, the warp, mr): ostep_t.wm (0 none, else 1 + WP_*), wp[4] (the
  warp's integers), wnew (SYNC begun this step: the slave starts where the voice is), and the table level for the
  fastest the warp plays the cycle ("speed"): SYNC the slave's ratio, PWM 1/w, PD 0.5/w, MIRROR p/(1-p) capped at 4,
  BEND at 2, FM 1 + 2 pi d mr capped at 8 (mr: the other's pitch over this one's), RM 2.
- Per sample (osc_pass: warp_run into xs[16], then into the buses; wm 0 keeps the old fused loops, the same sound):
  integer phase maps with mulq16 (x s / 65536 for products known under 2^32: no 64-bit multiply). SYNC: slave phase
  sph[v] += (inc >> 8) * ratio_q8, restarted at the voice's wrap ((ph >> 8) * ratio_q8). BEND: u + b u (1-u), twice.
  PWM: the cycle in [0, w), then phase 0 held. PD: half the cycle in [0, w), turned by +0.25 AMOUNT so the saw's jump
  (half way through its cycle: the tables' saw jumps at 0.5) sits in the fast half. MIRROR: forward to p, back by the
  cycle's end, turned by 0.25 AMOUNT (neither turn on the jump). QUANT: 4096..2 steps. FM: phase += other's wave x
  (up to a cycle at its peak); RM: x + a (x y - x). FM and RM read the other oscillator's table at its pitch from a
  copy kept per voice (mph[v], voice v mod its count): either core, any counts. sph and mph start from the phases
  (no new random numbers), join with new voices, and are kept and put back for a dropped job.
- A warp can leave DC: while one is on (K.warped), a 5 Hz one-pole high-pass (dcb[ch]) in chain_filt, from rest when
  it starts, its state kept for a dropped job and copied going stereo.
- Measured (/home/claude/work/warps: render.c, alias.py) on a held saw at A1, A3, A5, AMOUNT 25..100: off-harmonic
  energy under -55 dB but QUANT (-27..-42: its steps alias, as a crusher's) and PWM 100 at A5 (-40); FM was -9..-36
  at a 2-cycle depth until the depth went to one cycle and the table followed it.
- The OSC page draws dsp_warp_view (the render's own warp_run over 512 points at the 160 Hz table, AMOUNT with
  dv.mod's move; FM and RM's other at B PITCH's ratio), animated while the matrix moves WARP.
- Device: the warp loops are 16-36 instructions a sample, plus 11 (mono) or 16 (stereo) into the buses; the plain
  loops 17 and 20.5. A warped voice costs about twice a plain one.

## The shapers (0.2.7)
- The patch: shaper (SH_SOFT .. SH_CRUSH, 8; 0.1's byte), drive, and new at its end (PATCH_V2 = 822: 0.2's patches
  stop there; a _Static_assert in app.c holds offsetof(shape) to it): shape, shdry (100 - SHAPER MIX, so 0.2's zeros
  read MIX 100), place (PL_PRE, PL_POST), rsv3[1]: 826 B. session_load takes a stored patch of 826 or 822 bytes
  (the rest zeroed first). patch_valid checks them. All zeros sound as 0.2.6 to the bit (tests/same_as.sh).
- UI: PG_SHAPER after PG_MIX (EDIT's fifth; every later page's number +1, basic.txt's too): ALGORITHM, K1 DRIVE
  (FM_DRIVE: CRUSH shows bits), K2 SHAPE (FM_SHAPE: CHEBY H2..H7, CRUSH its rate or OFF, else %), K3 MIX (ctl_t.inv:
  the byte stored as lo + hi - value), K4 PLACE (PRE, POST). PERFORM's ALGORITHM picks the shaper too. draw_shaper:
  dsp_shaper_view (the curve from P and dv.mod's moves, -1..1 each way), lit over +-dsp_shaper_in() (the last block's
  peak into it: rides the beat, 0.13..0.5 on ORIGIN), dots where it reaches, PLACE in words, CRUSH's rate. words.tsv:
  TRIFOLD, CHEBY, RECT, ASYM, BIT, PRE, POST, SHAPER MIX, H2..H7. D_SHAPE and D_SHAPER_MIX left D_DEAD_MASK.
- The render: chain_filt is its own RAM function now (PLAT_RAM_CODE, noinline, flatten: one copy for chain_pass and
  filt_pass) and runs the shaper (shape_run, 16 samples) before or after the filter (a two-pass loop, unroll
  disabled: one call each). ctl_pass works each step's numbers out (shp_make) only when DRIVE's gain, its place, SHAPE
  or MIX differ from the step before (shq[], cst.shi); the ALGORITHM is the block's. Laws (g = 1 + 19 d^2, SOFT's
  since 0.1; R = 0.5, near the oscillators' peaks; s = SHAPE 0..1):
  SOFT (tanh(g x + s) - tanh s) k, k keeping +-R's swing at +-R (s 0: 0.1's expression, to the bit); HARD
  (clamp(g x / R + s) - s) R n; FOLD R (sin(pi/2 (g x / R + s)) - sin(pi/2 s)) (sin_q: degree 5, 7e-5, on a
  triangle from an integer phase: a quarter cycle 2^25, << 5); TRIFOLD the same with the triangle; CHEBY R (T(u) -
  T(0)), u = clamp(1.4 (1 + 3 d^2) x), T blended between T2..T7 by 5 s (its own gentler DRIVE: at 1 + 19 d^2 most of
  the sound sat in the flat ends by DRIVE 50); RECT tanh(g (x + s (|x| - x))) k (1 + s); ASYM tanh(g (x + s x^2 / R))
  k; CRUSH q round(x / q), q = 2^(10 d - 11) (12 bits to 2), held at 88.2 kHz 2^(-7.5 s) (SHAPE 0 not held; a new
  sample at once when picked). x = 0 gives 0 for all. Then MIX (dry + (shaped - dry) w) and, where the curve leaves DC
  (K.shdc: not SOFT, HARD, FOLD or TRIFOLD at SHAPE 0, unmoved), two one-pole high-passes at 10 Hz (DC_S): a 5 Hz
  one let an LFO on DRIVE through RECT leave a slow thump (the offset moved 0.2 over a sweep; now under 0.03).
- ADAA (first order: the curve's average between the last v and this one, (F(v) - F(v0)) / (v - v0), the curve at
  the middle when |v - v0| < 1e-3) on HARD, FOLD, TRIFOLD and CHEBY; F periodic for the folds (no precision lost far
  out), CHEBY's polynomial integral plus a line beyond +-1. State per channel (shs[ch]: v1, f1, aalg, the DC filter,
  CRUSH's held sample and phase, the peak): kept and put back for a dropped job, copied going stereo, flushed.
- Measured (/home/claude/work/shapers: render.c, alias.py; a held saw alone, PLACE POST, nothing after but the
  half-band; off-harmonic energy against the harmonics, A1/A3/A5, DRIVE 25..100): SOFT (as shipped) -34..-79 dB;
  HARD -48..-70 (-30..-58 without ADAA); FOLD -34..-66 (-18..-65); TRIFOLD -33..-62 (-18..-50); CHEBY -30..-60
  (-15..-55); RECT -20..-79 (-20 at SHAPE 100, DRIVE 100, A5: no ADAA, its tanh's integral is a log); ASYM as SOFT;
  CRUSH by design. Levels within -2..+6 dB of the dry saw (SOFT's own +5.7 at DRIVE 100).
- Device (devcheck run on 5e95284): image 189,248 B, .ram_text 25,496 B of 32,768 (app RAM code 21,812 B, 8
  functions, none calling out), RAM 66,020 B; no 64-bit multiply beside a load; no compiler helpers. chain_filt 1,611
  instructions; ctl_pass 3,511 (shp_make inlined). A sample's loop: SOFT 30 (12 float, a divide: ~2.2 % of a block a
  channel, as before), RECT 34, ASYM 33, HARD 43, TRIFOLD 56, CHEBY 73, FOLD 91 (39 float with its fallback, 19
  memory: register spills; ~21 float on its main path, ~4 % a channel), CRUSH 10-16, the DC filter 12. Expected: a
  patch at SOFT as before; FOLD on ORIGIN (mono) ~+2 % over SOFT, on SWARM ~+2 % each core.

## The filters (0.2.7, aaf7b10)
- F_NOTCH, F_COMB, F_FORMANT after F_HP (F_N 7). MORPH is P.morph (0.1's byte, 0 in every patch so far); D_MORPH
  left D_DEAD_MASK. The FILTER page's K3 MORPH is live for COMB and FORMANT (FM_MORPH: COMB %, FORMANT the vowel,
  "A-E" between two), a dash for the others; FM_CUTOFF shows COMB's and FORMANT's CUTOFF in semitones.
- CUTOFF for COMB and FORMANT is a pitch: K.lc = log2(C2's Hz) + (cutoff - 50) / 24 (half a semitone a step, two
  octaves either way; 50 in tune at C2, KEY 100 every note), then KEY's octaves and the matrix's as for every type;
  clamped to 40 Hz .. 10 kHz (COMB) and three octaves either way (FORMANT) in filter_step. f_rx and f_mo (RES's and
  MORPH's places) smoothed as f_k and f_sk are; filter_step takes them (ctl_pass: rx from D_RES, mo from D_MORPH).
- NOTCH: svf_tick's x - k v1 (its compare made the SVF loop 34 instructions a sample, from 28: ~0.2 % a channel on
  LP12, BP and HP; specialised loops would cost ~400 B of RAM code, kept for later if wanted).
- COMB (comb_run): two tubes from the comb's period D (= 88.2 kHz / its Hz, up to 2205): the open one y = x + g y[n -
  D] (every harmonic of 1/D), the closed one half as long with its feedback turned over, y = x - g y[n - D/2] (the
  odd ones: hollow, and in tune; the design doc's "negative feedback, an octave down" cancelled an in-tune Reese by
  14-24 dB, as its peaks fell between the note's harmonics), each held at its peaks' level (1 - g), MORPH crossfading
  them. g = 0.98 r (2 - r) from RES. Taps read with linear interpolation. Delay lines in the pool (comb_buf[2],
  (2720 + 1616) floats each: 34.7 KB), 512 samples longer than the taps reach, so a second-core job done wrong (the
  test runs it twice) writes only where nothing is read before it is written again: passes() keeps and restores just
  comb[1]'s two indexes. Zeroed when COMB is picked; copied left to right going stereo.
- FORMANT (formant_run): three Chamberlin band-passes (f = 2 sin(pi F / fs) by w - w^3/6, within 0.1 %), Q = 3 2^(2.74
  r) (3..20), MORPH between Peterson and Barney's (a man's) A, E, I, O, U in log2 Hz, gains 1, 0.63, 0.32 times
  1.443 sqrt(1/Q) (the make-up that keeps it near ORIGIN's level as Q rises).
- Levels (/home/claude/work/filters/levels.c, ORIGIN's Reese at A1 and A3, against ORIGIN's LP24): COMB -3.6..+4.3 dB
  (RES and MORPH all through), FORMANT -3.2..+6.9, NOTCH +1..+4.
- The screen: dsp_filter_mag answers for the three (COMB from dv.fz: its D, g and the tubes' levels; FORMANT its
  three peaks and Q). draw_filter draws COMB a column at a time from its valley to the peak in it, or the comb's whole
  span where a column is wider than a tooth (both tubes repeat every 2 fc: their peaks and valleys sit at multiples of
  fc / 2); FORMANT's peaks marked, the vowel named.
- Device (devcheck on aaf7b10): image 194,876 B; .ram_text 27,924 B of 32,768 (app RAM code 24,240 B: 4.8 KB left);
  RAM 66,116 B; pool 226,148 B of 344,064 (118 KB free); no 64-bit multiply beside a load, no compiler helpers.
  chain_filt 1,797 instructions, ctl_pass 3,939. A sample: COMB 52 instructions (~15 float: ~2.7 % a channel), FORMANT
  34 (~26 float: ~3 %), the LP24 ladder 62 (~5 %).

## The effects (0.2.8, 80ab6de .. 9cf648e)
- After the amp, at 44.1 kHz: out_pass now does the amp and the CLEAN sub alone (the sub kept apart in sub_b when an
  effect before it is in: fx.sub); fx_prep (XIP) works out each step's numbers and the start-ups; fx_pass (RAM) runs
  DIRT, PHASER, CHORUS (or FLANGER), SQUASH, the sub joining, LOW CUT and TILT, SUB MONO, REVERB, then LEVEL and PAN,
  the peak and the scope (moved from out_pass: with every effect out the arithmetic is out_pass's, in its order:
  same_as.sh against 91f66c5 is to the bit). The CPU page's AMP and EFFECTS rows (DSP_PR_FX; dv.prof[9]).
- Patch bytes at the end, 20 of them (patch_t 846 B; PATCH_V3 = 826 loads with every effect off): dirt, dtype (DT_SOFT,
  DT_HARD, DT_TUBE), phaser, phrate, tone (int8 -100..100), chorus, cmode (CM_CHORUS, CM_FLANGER), crate, reverb, size,
  sqdepth, sqtime, squp and sqdown (kept as 100 - UP / DOWN: 0 is all of it), lowcut, submono (0 off), tilt (int8),
  rsv4[3]. An effect is in (FK.on, FX_* bits; dv.fx) when its knob is up or the matrix moves it; D_DIRT, D_PHASER,
  D_SQUASH, D_REVERB left D_DEAD_MASK (ctl_pass's cstep_t.fxa[4]: the knobs plus the matrix, 0..1, a step).
- DIRT: gain 2^(6d) (0..36 dB) into a curve with ADAA (first order, its integral a polynomial: SOFT 1.5u - 0.5u^3
  flat past 1, HARD a clamp, TUBE SOFT with the bottom half stretched by 1/0.7), the input held to +-4 (exact sums),
  make-up dirt_k (a 0.4 peak kept, less as the wave fills in: ORIGIN -1.6..+2.2 dB through the knob), in over its
  first 10 % (no step at its start); TONE an SVF after it (dark: an LP from 18 kHz down to 690 Hz; bright: a shelf
  from 1.5 kHz, up to +6 dB); TUBE's DC out at 10 Hz. A new curve restarts the integral where the sound is (fx.dt).
  Aliasing (/home/claude/work/fx/alias.py): a filtered saw (ORIGIN's LP24) -60..-90 dB; a wide-open saw at 100
  -45 (A1), -32 (A3), -26 (A5): 2x oversampling kept in reserve.
- PHASER: six first-order allpasses, one coefficient, swept 300 Hz .. 4.8 kHz (a smoothed triangle in octaves, RATE
  0.1..10 Hz), depth = PHASER/2 of them over the sound (no feedback: with it, DC rose 10 dB); make-up 1 + 0.4 depth.
- CHORUS: two lines (1024 each, the pool), fed from above 150 Hz (a one-pole), each tap gliding to its step's delay a
  sample at a time, read between samples: CHORUS 12 ms +-0.5..3, the right's LFO half a cycle behind, wet 0.6;
  FLANGER 0.3..4 ms, a third as fast, a quarter behind, feedback 0.5 x, half the dry's highs taken and the tap at
  (1 - fb): about level (-3.6..+0.6 dB). Lines zeroed when it starts.
- SQUASH: bands split at 120 Hz and 2.5 kHz, each the rest less the band below (exact sums); levels from the low band
  and the mid and high with a pole more each (a one-pole HP at their split), linked across channels, up at once (the
  step's own peak) and down at TIME's release (200/150/100 ms x 1..8); the gain: pulled down above -30 dB (66:1),
  lifted below -42 (4:1, 24 dB at most, fading out below -60), 14 dB made up, DEPTH of it (1 + depth (G - 1)); a
  falling gain applied at once, a rising one eased over the step. ORIGIN and SWARM -2.6..-0.2 dB at any DEPTH; an
  onset +1.6 dB over the settled peak (the dry's own +1.8).
- LOW CUT a 12 dB SVF high-pass (20 Hz .. 1 kHz); TILT a one-pole about 700 Hz, +-6 dB each way; SUB MONO the side
  less its own 12 dB high-pass (40..400 Hz; 48 is 120 Hz): SWARM's side below 80 Hz -14 dB more.
- REVERB: the middle (from above 200 Hz: two one-poles) at REVERB^2 (what goes in, eased a step), three diffusers
  (211, 157, 409; 0.75, 0.75, 0.625) into four lines (787, 937, 1093, 1259) mixed by a Hadamard / 2, each damped (6 kHz
  at SIZE 0 to 3 kHz) and set to lose 60 dB in SIZE's time (0.25 .. 2.5 s); left out of lines 0 and 2, right of 1 and
  3 (L-R correlation -0.1..-0.25); 19 KB of pool. It rings on unfed for 1.5 x its time (fx.rv_left), then stops (its
  lines below -90 dB, not zeroed). FX_DN (1e-18) into everything that feeds back, so no tail dies into denormals.
- Mono voices run DIRT and the PHASER on one channel; CHORUS and REVERB make two; a stage going stereo copies the
  left's states to the right first (fx_prep). Scratch buffers are static (the audio interrupt's stack).
- Andy's CPU page on 0.2.8-beta (19 Dec, 10:54, CORES 2, everything on, it seems): ORIGIN ALL 37.9 % (EFFECTS 21.4,
  AMP 1.6, shaper/filter 6.4, control 4.9, oscillators 2.1, limiter 0.8, setup 0.4); SWARM ALL 47.1 % (EFFECTS 22.8,
  AMP 2.1, oscillators 10.2, shaper/filter 6.4, control 4.2). The cost model (a float operation ~4.5 cycles) put
  everything on in stereo at ~1,650 cycles a frame, ~20 %: the effects cost what their float operations say, and the
  second core sat idle through them.
- Since 1a9c80b the effects are on both cores: a channel's stage (a) DIRT and the PHASER, (b) CHORUS and SQUASH's
  bands and their peaks a step (sq_split into sq_bd, sq_pk), then SQUASH's gains in the flash from both channels'
  peaks (sq_gains: sq_g0, sq_dg a step), then (c) the gains on the bands (sq_apply), the CLEAN sub, LOW CUT and TILT;
  with two channels the right's (a)+(b) (fx_job1, in the flash, calling the RAM's fx_a and fx_b) and (c) (fx_c) are
  jobs, the left's done meanwhile; a dropped job brings back the right's sound (rk) and fxc[1] and is done on the
  first core. CHORUS's line is safe to redo (each sample written before anything 13 back is read). With a mono voice
  and CHORUS, (a) runs once on the left, then the right copies it. fx_out: SUB MONO, REVERB, LEVEL and the scope.
  REVERB at 22.05 kHz (a 1-2-1 filter down, the outputs between samples up, a sample later; lines 107, 79, 199 /
  389, 467, 547, 631; RV_OUT 0.5 as before): decay times as before (0.26, 0.73, 2.10 s at SIZE 0, 50, 100); its
  own level on held notes (REVERB 100 less REVERB 0, so the dry's correlation with it doesn't count: the total
  level misled a 3 dB make-up, taken out again) within 0.8 dB of 0.2.8's, SWARM at SIZE 100 1-1.7 dB under; a
  pluck's tail the same to 3 kHz, 1.5-3 dB down at 3-9 kHz, 10 dB at 9-11; images of the half rate at 14-22 kHz
  38 dB under its body (work/fx: meas wet, rvspec.py). DIRT where the last sample and this one are both
  on the curve's flat: the flat itself, no divide. The model's estimate, everything on: SWARM's EFFECTS ~15 %
  (from 22.8), ORIGIN's ~16 % (from 21.4). Kept in reserve: REVERB a block behind on the first core while the
  second does the right's (a)+(b) (~1 %; not as a job: its lines aren't safe to redo without a copy of what a block
  writes).
- The device check on 1a9c80b: image 219,908 B; .ram_text 31,696 of 32,768 (552 B less than 0.2.8: SQUASH's gains
  left it); RAM 74,292 B; pool 244,016 B; no helpers, no 64-bit multiply beside a load, no calls out. Per sample:
  fx_a's DIRT 68 instructions, PHASER 33; fx_b's CHORUS 39, SQUASH's split 70; fx_c's gains on the bands 13, LOW
  CUT 18, TILT 10; fx_out's SUB MONO 25, REVERB 213 a pair, LEVEL and the scope 47.
- The pages (FX: COLOUR, SPACE, SQUASH, OUT, PG 18-21; VOICE, SETUP, CPU moved to 22-24): COLOUR's ALGORITHM is
  DIRT's kind, knobs DIRT, TONE, PHASER, RATE, drawn: DIRT's curve (dsp_dirt_view) and the PHASER's response
  (dsp_phaser_mag, moving with dv.ph_hz); SPACE's ALGORITHM CHORUS or FLANGER (K1's name follows), knobs CHORUS,
  RATE, REVERB, SIZE (shown as its decay), drawn: the taps (dv.ch_ms) and the decay; SQUASH (no ALGORITHM) DEPTH,
  TIME (shown as the mid band's release), UP, DOWN, drawn: three meters with arrows (dv.sq_lv, dv.sq_gn); OUT (no
  ALGORITHM) LOW CUT, SUB MONO, TILT, LEVEL (P.level had no knob before), drawn: the EQ curve (dsp_eq_mag), SUB MONO's
  part shaded, the peak out.
- Levels (/home/claude/work/fx/meas.c, ORIGIN and SWARM at A1 and A3 against dry): DIRT -1.6..+2.2 dB, PHASER
  -2.2..+0.4, CHORUS -1.2..+2.5, FLANGER -3.6..+0.6, SQUASH -2.6..-0.2, REVERB (SIZE 40) -0.9..+3.2.
- RAM code: the first build ran over RAMTEXT by 2.3 KB; the per-step maths moved to the flash (fx_prep) and every
  effect loop kept rolled (ROLLED, _Pragma("clang loop unroll(disable)")) fit it. Device (devcheck on 9cf648e):
  image 217,900 B; .ram_text 32,248 B of 32,768 (520 B left: the next RAM code needs ram_layout = "packed", or
  something moved out); RAM 69,784 B; pool 253,752 B of 344,064 (90 KB free); no 64-bit multiply beside a load, no
  helpers. fx_pass 1,371 instructions; a sample: DIRT's curve 62 instructions (+25 TONE, +7 DC, +7 the mix), the
  PHASER 33, CHORUS 37, SQUASH's split 66 (its gains 183 a band a step), LOW CUT 21, TILT 10, SUB MONO 24, REVERB 181,
  LEVEL and the scope 46. Expected all on, in stereo: ~15-20 % of a core.
- Tests: basic.txt's FX section (each knob and ALGORITHM, all eight in: fx 255, all back, the REVERB's tail stopping);
  movement.c's four (ENV 1 on DIRT squares a sine, on PHASER moves its level, on SQUASH moves it 2 dB, on REVERB leaves
  a tail that stops); cores.c's effects scene (each in and out, the matrix moving them, mono and stereo, the tail);
  migrate3.txt with ut03-store.img (0.2.7-beta's simulator's store: patches load with every effect off, a save with
  them comes back after a power-on).

## Not done yet (next steps, in order)
1. Andy publishes 0.2.9-beta and sends the CPU page again with the same effects on (ORIGIN and SWARM): EFFECTS
   should read ~15 % (0.2.8: 21.4 and 22.8). If it doesn't, the row to look at is which share the wait hides:
   the left's stages against the second core's (1.27x slower). Kept in reserve: a cheaper half-band (a polyphase IIR, ~1 % a channel, not the same bits);
   FOLD's loop spills (91 instructions; a leaner fold_F); RECT's aliasing at full (ADAA through a cubic clip); DIRT 2x
   oversampled; the packed RAM map (fm1.toml ram_layout = "packed": RAM code, data and pool in one 464 KB budget,
   Henri David's, used by Optimist) once more RAM code is needed.
2. Still to hear from Andy: whether the SHAPE editor feels right by hand (K1's points and +, the tools), and
   whether the black-key destination set suits him.
3. Phase 3 (FILTH): built (above). Left: the patches that need it (RAVE, GROWL, TALKER, METAL TUBE, SYNC TEAR, BITE,
   NEURO, FILTH; WAREHOUSE's PHASER) with new PT_ numbers and their places in ORDER (each needs a store object:
   app.h's OBJ_PATCH0 + NPATCH == OBJ_NOBJ). A patch's new bytes go at its end again (PATCH_V4 = 846 for the next
   loader, zeros meaning as it sounded).
4. Phase 4 (SAMPLES AND PRINT), phase 5 (RELEASE), as the design doc's build plan says.
5. Polish: changing the filter type while a note sounds jumps (the states reset): a few ms' crossfade. The
   emulator's screen-reader voice needs fm1-reader next to fm1-base (build.py copies it when found).
6. `id_prefix` "FM-1_74" is not yet checked against The Firmware Hub's list.
7. base/ is at 0a31f39; upstream has moved on (Bluetooth audio, cards, "flash windows wait for the second core's
   job": that one matters only to an app that leaves a job running past its render, which UNDERTOW doesn't).

## Andy's preferences that apply
Check work before handing over (one iteration); keep this file and the design doc's Handoff current after each chunk
of work. His voice input sometimes picks up the TV: stray fragments in a message are noise. I'm "Wren" to him.
