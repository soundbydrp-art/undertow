# UNDERTOW — handoff

Paste this into a new session to resume. Last updated 2026-12-11 (0.1-beta released and running on Andy's FM-1:
phase 1, the voice, is done; next: CPU headroom, then phase 2).

## What it is
Andy's own firmware for his M-VAVE FM-1 (newer hardware: UC25HQ80 flash, JEDEC B3 60 14, which current fm1-base
accepts; firmware.json lists both flash IDs, 856014 and B36014). A mono Reese bass synth, "from classic to filthy
neuro": 2 oscillators with unison, the beat (the detune between them), shaping algorithms, a mod matrix on the black
keys with 2 drawn envelopes and 2 drawn LFOs, follow-the-key options, samples as oscillators, PRINT for the MPC 1000.
The full design, the decisions (5 Dec 2026), the panel table and the build plan are in the design doc "UNDERTOW:
Reese bass firmware for the FM-1" (claude.ai artifact YK69HurUDd5CDQVasHHwaZ); mock-ups in "UNDERTOW screens"
(artifact 1ZhY5gfLoG7Y4UoDtHwAA2).

Repo: github.com/soundbydrp-art/undertow (Andy's, GPL-3.0-only). Pages (when on: Settings > Pages > main, /docs):
soundbydrp-art.github.io/undertow — front page, emulator (emu/), manual, audio tour (audio/undertow-tour.mp3).

## Layout
- `app/dsp.c`, `app/dsp.h` — the voice (o2 unit, -O2). `app/app.c` — everything else (pages, controls, patches,
  session, bassline, MIDI, drawing). `app/app.h`, `app/fm1.toml`, `app/words.tsv`.
- `app/tests/basic.txt` (86 checks), `screens.txt` (manual shots into app/docs/img), `tour.txt` (the audio tour).
- `app/docs/MANUAL.md`, `app/site/landing.md` (release site, for base/tools/make_site.py), `app/site/preview.md`
  (front page before a release).
- Root: `build.sh` (base/tools/build.py app "$@"), `tests/run_tests.sh`, `make_docs.sh` (assembles docs/),
  `.github/workflows/release.yml` (zvenson/fm1-build@v1; pkg=undertow), `firmware.json` (written by the build).
- `base/` — fm1-base submodule @0a31f39 (bsp @7a9d4da).

## Build and test
- Host: `./build.sh --host`, then `app/build/host/undertow_host app/tests/basic.txt app/build/host`, or
  `sh tests/run_tests.sh`. All 86 pass.
- Web: `./build.sh --web` (Ubuntu emcc 3.1.6 needs a shim named `emcc` first on PATH rewriting `-sSTACK_SIZE=` to
  `-sTOTAL_STACK=`); `./make_docs.sh` rebuilds docs/ (emu, manual, words, fonts, screenshots). Checked in headless
  Chrome: the pages load, the emulator switches on, draws and plays (only 404: emu/reader/words.js, the optional
  fm1-reader voice).
- Device: GitHub Actions > "Build and attest firmware" > Run workflow (workflow_dispatch builds ./build.sh, the
  .rfm1, runs the tests); the run's `packages` artifact holds undertow.fwsc. First run 2026-12-05 (run 47520868375,
  commit 3824823): build, tests and attestation all passed; app 136,288 B of the 581 KB slot, RAM .data+.bss
  31,484 of 98,304 B, .ram_text 3,408 of 32,768 B, pool 191,460 of 344,064 B, package 616,816 B, identity FM-1_7400;
  no soft-double routines. The storage it's built with accepts both flash chips (base/device/fm1_flash_ok.h:
  0x856014 Puya, 0xB36014 UC25HQ80). The artifact couldn't be downloaded from the cloud session (its blob host is
  blocked), so the package itself wasn't opened here.
- Installing: a dev package needs the command-line installer (`python3 base/tools/fm1_install.py undertow.fwsc`,
  mido + python-rtmidi, from a recursive clone); the web installer comes with a release site.
- Releasing: Claude sessions can't push tags (the git proxy answers 403), so Andy publishes the release on GitHub's
  website (Releases > new, a new tag vX.Y or vX.Y-beta on main, pre-release for -beta), which makes the tag and
  starts release.yml; its prepare job turns the empty release back into a draft, the build fills it, verify
  publishes it. If the website's tag doesn't start the workflow, run release.yml with workflow_dispatch on the tag
  (`gh workflow run release.yml --ref vX.Y`: a dispatch on a tag ref builds as a tag). verify's last step then starts
  site.yml (since 0.1.1; by hand: Actions > Site for a release, the version without the v): make_site.py with the
  release's package into docs/ on main, the emulator and words taken from docs/. So before Andy publishes, rebuild
  those here with `PATH=/home/claude/shim:$PATH ./make_docs.sh VERSION`, then `git checkout -- docs/index.html
  docs/manual/index.html` (make_docs writes preview pages without the Install link; keep the release's until
  site.yml remakes them) and push. Pages serves main /docs. (The emulator's `reader/words.js` 404 is base's optional
  fm1-reader import, caught by the page: it was there in 0.1 too.)
- Andy's 0.1.1-beta readings (SETUP's CPU, 11 Dec): ORIGIN 13 % (0.1: 28 %); his own SWARM (8+8 voices, lots of
  detune) 36 % (factory SWARM on 0.1: 54 %); with one oscillator's unison dropped "like 16 %". Not linear: 2 voices
  13 %, 9 about 16 %, 16 at 36 %; asked him for SETUP's UNISON line (the CPU guard sheds a voice for any block over
  90 % of its time, wall clock, and gives them back only on a patch change: one shed could explain it).
  On 0.1.2 after reloading the patch (22:34): his SWARM 8+8 38 %, 8+1 28 %. So ~1.4 % a unison voice (stereo: ~58
  cycles a voice-sample for a 20.5-instruction loop: memory-bound, two table loads and two bus read-modify-writes),
  ~15 % for the rest of SWARM; the earlier "16 %" was most likely the guard having cut voices. Since 11 Dec (in the
  next build, not released yet): the guard gives one voice per oscillator back after GUARD_CALM (689 blocks, 2 s)
  with no overload while the voice is under 55 %; an overload within the wait after a voice came back doubles the
  wait (to 64 s at most); a patch change resets it all (guard_reset). basic.txt tests it with the simulator command
  "overload N" (app_host_cmd, APP_HOST_CMD): 93 checks.
- Clicks at note changes (Andy, on ORIGIN): MONO set each new note's VELOCITY level at once, mid-waveform; the touch
  keys' velocities differ press to press, so +21 dB above 3 kHz at changes. Since 0.1.2: vel_g glides to vel_t over
  3 ms (VEL_K) unless the voice is idle. app/tests/clicks.c (run by tests/run_tests.sh) holds it under +3 dB. Left as
  voicing: ORIGIN's 0.8 ms ATTACK edge from silence and its snap back up when a note comes in the 10 ms RELEASE (each
  ~+10 dB; ATTACK 15 halves them, 20 removes them): Andy to try ATTACK on his FM-1 and say whether ORIGIN should change.
- 0.1.1-beta, released 2026-12-11 (pre-release, the CPU work): Andy published it on the website (02:49 UTC); run
  48700895013 built, tested, attested and published it, then started site.yml itself (run 48701151473: the chain
  works). undertow-0.1.1-beta.fwsc 616,816 B, identity FM-1_74000101, sha256 d01e420e...bacab (matches SHA256SUMS
  and the site's copy, docs/firmware/); the install page's meta names 0.1.1-beta. Waiting on Andy's SETUP readings.
- 0.1-beta, released 2026-12-06 (pre-release): Andy published it on the website (the form pre-filled by
  releases/new?tag=v0.1-beta&target=main&title=UNDERTOW+0.1-beta&prerelease=1), run 47635274942 built, tested,
  attested and published it: undertow-0.1-beta.fwsc 616,816 B, identity FM-1_74000100, sha256 6a3dbc39...dce3 (matches
  SHA256SUMS). The site (docs/, Pages from main /docs) was made here with make_site.py from that package:
  soundbydrp-art.github.io/undertow (install/, emu/ showing 0.1-BETA, manual/, audio/). From a session: `gh release
  download` is refused (GraphQL), but `gh api repos/OWNER/REPO/releases/assets/ID -H 'Accept: application/octet-stream'`
  works. Pages first failed: it was set to the repo's root, where Jekyll chokes on fm1-base's markdown; /docs has
  .nojekyll.
- The newer FM-1's screen: lcd_panel (M-VAVE's own panel set-up) is on by default, which the B36014 units need for
  their colours. If Andy's screen shows noise, set `lcd_slow_newer = true` in fm1.toml (12 MHz on newer units only;
  a full canvas then takes ~3x as long to send, so the animated pages would want fewer redraws).
- Audio tour: `app/build/host/undertow_host app/tests/tour.txt app/build/host`, then
  `ffmpeg -i app/build/host/tour.wav -b:a 192k docs/audio/undertow-tour.mp3`.

## The voice as built (dsp.c)
- 88.2 kHz inside, steps of 16 samples (5.5 kHz control rate): pitch, glide, increments, tables and filter
  coefficients per step; 55-tap half-band FIR (Kaiser 7) down to 44.1 kHz; amp, CLEAN sub, scope at 44.1 kHz.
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
- CPU guard: APP_OVERLOAD → dsp_shed() (one unison voice fewer per oscillator, down to 2); dsp_unshed() on a patch
  load. SETUP shows CPU (plat_cpu_pct), the voice's own share (avg/peak), dropouts (xruns), the unison cap.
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
- The device's code, without a release: Actions > Device code check (devcheck.yml; app/tools/devcheck.py prints each
  voice function's size, loops and calls and the compiler's helpers linked). Dispatch it with
  `gh api -X POST repos/soundbydrp-art/undertow/actions/workflows/devcheck.yml/dispatches -f ref=main` (`gh workflow
  run` needs GraphQL, which this environment refuses); read the job's log with `gh api .../actions/jobs/ID/logs`.

## The app as built (app.c)
- Pages: PERFORM, FILTER (HOME); OSC A, OSC B, TUNE, MIX (EDIT); AMP (ENV); VOICE, SETUP (GLO). SELECT steps through
  all; a group button opens its first page, then steps through the group. SEL/LFO/FX/REC/ARP/SEQ say "next build" /
  "coming later". WARP, AMOUNT, MORPH, CLOCK, PRESSURE show a dash (FM_DEAD).
- Screen kit: header 24 px (patch "01 ORIGIN", a dot when the patch is edited, page name right; app_say messages
  replace it for 1.3 s), main 240×164 (APP_CANVAS_PX, 77 KB of pool), footer 52 px (4 cells: T label, M value with a
  T unit, a 44 px bar, bipolar from the middle; lit 700 ms after a turn). Chip top left = ALGORITHM's label/value.
  Colours: bg #07090C, header #0E141B, footer #0B1015, teal #63F0DA (accent, osc A), lavender #B7A6FF (osc B);
  source colours reserved for phase 2: ENV1 #FF8A3D, ENV2 #7EE05B, LFO1 #36D7F7, LFO2 #F062D6. Traces: every
  column's glow first, then the cores (else the next glow covers the core).
- Animated pages redraw every 33 ms (SETUP 250 ms): PERFORM (scope locked to the note: the window ends at the last
  cycle start, dv.wrap_at, 2 cycles below 200 Hz; the beat ring), FILTER, TUNE, AMP (while a note sounds), VOICE.
- Keys → a 64-slot queue → the render (dsp note functions only run in the render); MIDI in is read in the render
  (notes, bend, CC64, CC120/123, CC1 kept for later), channel filter from SETUP; keys go out over USB.
- Bassline (PLAY): render-side, 2 bars of 16ths in F minor around F2 (41), slides where notes overlap, BPM from
  SETUP (default 172).
- Patches (6): ORIGIN, WAREHOUSE, JUNGLE, SUB PRESSURE, TECHSTEP, SWARM. Session object (OBJ_SESSION at 0xFC000,
  magic "UT01"): slot, octave (default -2: F1 on the bottom key; range -3..+1), MIDI channel, BPM, tune, and each
  patch as saved. SAVE stores the patch into its slot plus the settings; held 1.2 s it restores the factory patch
  (unsaved). The SAVE light: the patch or a setting differs from the store (picking a patch does not light it).
  Phase 2's patches will be bigger than PLAT_STORE_MAX (3840 B) with shapes and the matrix: move them to the flash
  data windows then (the design doc: 64 patches, ~90 KB), migrating "UT01" sessions.

## On the FM-1 (2026-12-11)
- Andy installed 0.1-beta over the stock firmware it shipped with (Windows, from the web installer). The first try
  stopped at "the update loader did not appear" (the FM-1 sat in update mode at 0 %); unplugging, closing other MIDI
  users, replugging and pressing Install again resumed it and it finished. Worth knowing for the manual.
- It plays, with no dropouts. SETUP's CPU: ORIGIN 28 %, SWARM 54 % (16 voices, drive, LP12, noise, sub). Roughly 2 %
  per extra unison voice on a base of ~24 %: well over the 15-20 % estimated for SWARM, so the voice needs to get
  cheaper before phase 3's warps, shapers and effects (the design doc's whole budget was 37 %).
- 0.1.1-beta (CPU): everything in "How it is kept cheap" above, built and checked on the host and in the device build;
  Andy to install it and read SETUP's CPU and VOICE with ORIGIN and SWARM. Expected roughly ORIGIN ~20 %, SWARM
  ~30 %, if the estimates from the device's instruction counts hold.
- Further headroom if needed: osc B (or half the unison) on the second core (base/docs/SECOND-CORE.md: `cpu2 = true`
  in fm1.toml, one job a block, LOOM-8 does it); that needs the block's oscillators computed for all 16 steps first
  (per-step increments/gains, then 256 samples per oscillator), then the filter over the block. The output stage
  (app_render's soft_limit loop) and the amp loop (~2 % together) could go in RAM too.

## Not done yet (next steps, in order)
1. 0.1.2-beta (the velocity glide) for Andy to publish and try; his UNISON line; then phase 2. At 17:32 on 11 Dec it
   was not yet published (no release, no tag): the install page still offered 0.1.1-beta.
   On Andy's Windows PC an install twice stuck at 0 % (6 and 11 Dec): the FM-1 reboots into the update loader but the
   browser does not see the loader's port within the installer's 30 s ("noloader"). Unplug, replug, reload the page,
   press Install: it finds the FM-1 in update mode and resumes (the loader waits until it is finished). If that ever
   fails, ask for a photo of the log box under the bar.
   22:12, 11 Dec: Andy published 0.1.2-beta (17:38; built, signed, site updated: the page offers FM-1_74000102), but on
   his Windows PC it failed repeatedly: "noloader" (the FM-1 showed its updating screen), then after replugs "FM-1 not
   found". The loader is the same USB device every version (base/bsp/loader/loader.c: PID 0x0002, "ota-FM-1_900"), and
   this morning's 0.1.1 install met it, so this is Windows / Chrome: Chrome on Windows can stop seeing hot-plugged MIDI
   devices until it restarts, and a program holding a newly appeared port (WinMM ports are exclusive) blocks it. Nothing
   is written before the loader talks to the page. Suggested: quit Chrome fully and MIDI programs (DAW, Serato), switch
   the FM-1 off and on (it stays in update mode), another USB port, Install; if "not found", the page lists the ports
   Chrome sees ("Is the FM-1 under another name?"): a photo of it; or the MacBook with Chrome.
   22:31: installed in the end (which step did it: asked). Still to hear: whether ORIGIN's note-change click has gone,
   and ATTACK 15-20 on ORIGIN. The guard's recovery is built (above), for the next release. Then phase 2
   (envelopes and LFOs run per step: cheap).
   More headroom later (phase 3's warps and effects): fewer memory trips per voice (two voices a pass), or osc B on
   the second core.
2. Phase 2 (MOVEMENT): the SHAPE editor (points, curves, stock shapes, the black-key tools), TIMING pages, the MOD
   pages on the black keys with their lights, VEL/PRESS/WHEEL/KEY.
3. Phase 3 (FILTH), 4 (SAMPLES AND PRINT), 5 (RELEASE), as the design doc's build plan says.
4. `id_prefix` "FM-1_74" is not yet checked against The Firmware Hub's list.
5. Polish: changing the filter type while a note sounds jumps (the states reset, as in 0.1): a few ms' crossfade
   from the old filter to the new would smooth it.

## Andy's preferences that apply
Check work before handing over (one iteration); keep this file and the design doc's Handoff current after each chunk
of work. I'm "Wren" to him.
