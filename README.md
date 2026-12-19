# UNDERTOW

**[Install it on your FM-1](https://soundbydrp-art.github.io/undertow/install/)** · [try it in the
browser](https://soundbydrp-art.github.io/undertow/emu/) · [the manual](https://soundbydrp-art.github.io/undertow/manual/)
· [the audio tour](https://soundbydrp-art.github.io/undertow/audio/undertow-tour.mp3)

The install page always offers the newest release. After you publish one, give it about four minutes: the release
builds, signs itself and then updates the page. The line above the Install button names the version it will install;
if it still shows the last one, reload the page (Ctrl+Shift+R, or Cmd+Shift+R on a Mac, skips the browser's copy).

A Reese bass firmware for the M-VAVE FM-1, from the 1988 classic to filthy neuro. Two oscillators of up to eight
unison voices each beat against each other, with a sub, noise, a saturating ladder filter and glide. Two envelopes
and two LFOs you draw point by point move it all through a mod matrix on the black keys, and every page draws what
it controls.

![UNDERTOW's PERFORM page](app/docs/img/perform.png)

**Status: 0.2.9, phases 1, 2 and 3 (the voice, the movement and the filth): the render runs on both of the FM-1's
cores; the eight warps, eight shapers, the filters NOTCH, COMB and FORMANT and the effects (DIRT, PHASER, CHORUS or
FLANGER, SQUASH, LOW CUT, TILT, SUB MONO, REVERB) are in.** The filthy factory patches come next; samples and PRINT
after (see the design doc).

## Layout

| Path | What |
| --- | --- |
| `app/dsp.c`, `app/dsp.h` | The voice: band-limited wave tables, unison, the warps, the beat, sub and noise, the eight shapers, the LP24 ladder, the LP12/BP/HP/NOTCH state-variable filter, COMB and FORMANT at 88.2 kHz, the half-band decimator, the AMP envelope, glide and legato; the effects after the amp at 44.1 kHz; the movement's render; the passes the two cores share |
| `app/mod.c`, `app/mod.h` | The movement: drawn shapes, stock shapes, the SHAPE page's tools, the matrix's names and laws |
| `app/app.c`, `app/app.h`, `app/move_ui.c` | The app: pages, controls, patches and the session, the bassline, MIDI, the screen; the SHAPE, TIMING and MOD pages |
| `app/fm1.toml` | Build settings and firmware.json's fields |
| `app/tests/basic.txt`, `migrate.txt`, `migrate2.txt` | Host simulator checks (231), 0.1's store moving over (20), 0.2's (28) |
| `app/tests/clicks.c`, `movement.c`, `cores.c` | The voice alone: clicks at note changes, the movement, two cores against one |
| `app/tests/screens.txt`, `app/tests/tour.txt` | The manual's screenshots; the audio tour |
| `app/docs/MANUAL.md`, `app/site/` | The manual; the site's front page (release and preview) |
| `app/HANDOFF.md` | Where the work stands, for picking it up |
| `base/` | [fm1-base](https://github.com/charlesvestal/fm1-base) (submodule, MPL-2.0), with felucca-bsp in `base/bsp/` |
| `docs/` | The GitHub Pages site: the emulator, the manual, the audio tour |

## Build

From the repository's root, with the submodules (`git submodule update --init --recursive`):

    ./build.sh --host                                         # the host simulator
    app/build/host/undertow_host app/tests/basic.txt app/build/host
    sh tests/run_tests.sh                                     # the same, as the release workflow runs it
    ./build.sh --web                                          # the browser emulator: app/build/emu
    ./make_docs.sh                                            # docs/: the emulator, the manual, the screenshots

The firmware itself (`app/build/undertow.fwsc`) needs the JieLi toolchain and the AC79 SDK, which the shared FM-1
builder has: on GitHub, Actions > Build and attest firmware > Run workflow, then download the run's `packages`
artifact. A release made on GitHub's website (Releases > Draft a new release, a new tag `vX.Y` or `vX.Y-beta`) builds,
tests, signs and publishes itself, then updates the site and its install page.

## Licence

GPL-3.0-only (LICENSE): use it, change it, share it, and share your changes under the same licence. fm1-base and
felucca-bsp keep their own licences (MPL-2.0 and theirs). M-VAVE and FM-1 are trademarks of their owners; UNDERTOW
is not affiliated with M-VAVE.
