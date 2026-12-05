# UNDERTOW

A Reese bass firmware for the M-VAVE FM-1, from the 1988 classic to filthy neuro. Two oscillators of up to eight
unison voices each beat against each other, with a sub, noise, a saturating ladder filter and glide, and every page
draws what it controls.

![UNDERTOW's PERFORM page](app/docs/img/perform.png)

**Status: 0.1, phase 1 (the voice).** Plays in the browser emulator and the host simulator; the device package is
built by GitHub Actions and is being tested on an FM-1. The mod matrix on the black keys, drawn envelopes and LFOs,
the shaping algorithms, the effects, samples and PRINT come in the next phases (see the design doc).

- Try it in the browser: https://soundbydrp-art.github.io/undertow/emu/ (once GitHub Pages is on: Settings > Pages,
  main, /docs)
- The manual: [app/docs/MANUAL.md](app/docs/MANUAL.md)
- The audio tour: [docs/audio/undertow-tour.mp3](docs/audio/undertow-tour.mp3)

## Layout

| Path | What |
| --- | --- |
| `app/dsp.c`, `app/dsp.h` | The voice: band-limited wave tables, unison, the beat, sub and noise, the SOFT shaper, the LP24 ladder and the LP12/BP/HP state-variable filter at 88.2 kHz, the half-band decimator, the AMP envelope, glide and legato |
| `app/app.c`, `app/app.h` | The app: pages, controls, patches and the session, the bassline, MIDI, the screen |
| `app/fm1.toml` | Build settings and firmware.json's fields |
| `app/tests/basic.txt` | Host simulator checks (86) |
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
artifact. A pushed tag `vX.Y` builds, tests, signs and publishes a release.

## Licence

GPL-3.0-only (LICENSE): use it, change it, share it, and share your changes under the same licence. fm1-base and
felucca-bsp keep their own licences (MPL-2.0 and theirs). M-VAVE and FM-1 are trademarks of their owners; UNDERTOW
is not affiliated with M-VAVE.
