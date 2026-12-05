# UNDERTOW manual

UNDERTOW turns the M-VAVE FM-1 into a mono Reese bass synth. Two oscillators, each a stack of up to eight unison
voices, beat against each other; a sub and noise join them, a SOFT shaper and a filter shape them, and the AMP
envelope plays them. Every page draws what it controls, so you can see the beat, the filter and the envelope move
as you play.

This is the first build, **0.1 (phase 1: the voice)**. The mod matrix on the black keys, the drawn envelopes and
LFOs, the other shapers and filters, the effects, samples and PRINT come in the next builds; their knobs show a
dash until then.

![PERFORM: ORIGIN's wave locked to the note, the beat ring at the top right, BEAT, DRIVE, CUTOFF and RES below](img/perform.png "PERFORM")

## The screen

Every page has the same frame:

- **The header**: the patch (a dot after its name means you've changed it since it was saved) and the page. A
  message replaces it for a moment when you press or turn something.
- **The middle**: what the page controls, live. Top left, under a small label, is the kind ALGORITHM picks on
  this page.
- **The footer**: K1 to K4, left to right. Each cell shows the knob's name, its value with its unit, and a bar for
  where it sits in its range. The cell lights while you turn it. A dash means the knob arrives in a later build.

## The controls

One rule runs the panel: **SELECT** picks the page, **ALGORITHM** picks the kind, **K1–K4** set how much, and
**PRESETS** picks the patch.

| Control | What it does |
| --- | --- |
| SELECT | Steps through every page in turn |
| ALGORITHM | The page's kind: the filter type, the wave, the sub, the curve, the voice mode, the MIDI channel |
| PRESETS | The next or previous patch (unsaved changes to the patch you leave are dropped) |
| K1–K4 | The four values in the footer. Turn slowly for single steps, quickly to move further |
| HOME | PERFORM, then FILTER |
| EDIT | OSC A, then OSC B, TUNE and MIX |
| ENV | AMP |
| GLO | VOICE, then SETUP |
| SAVE | Saves the patch and the settings. Lit while there's something to save |
| SAVE, held | Brings back the factory version of the patch (not saved until you press SAVE) |
| PLAY | Plays a two-bar bassline in the patch, round and round, until you press it again |
| OCT− / OCT+ | Moves the keys by an octave, from three down to one up |

The other buttons (SEL, LFO, FX, REC, ARP, SEQ) say what they'll do and that it's coming.

## Playing

All 27 keys play notes, with velocity. UNDERTOW starts two octaves down, so the bottom key plays F1 and the top key
G3: the range where a Reese lives. The key of the note sounding stays lit.

One note sounds at a time. Hold a note and play another: the new one takes over, and letting it go returns to the
one still held.

## The pages

### PERFORM (HOME)

The output, locked to the note so it stands still and churns as A and B drift in and out of phase. The ring at the
top right turns once per beat, with the beat's rate in hertz beside it.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| Shaper (SOFT for now) | BEAT | DRIVE | CUTOFF | RES |

**BEAT** is the Reese: it detunes B against A. **DRIVE** pushes the oscillators into the SOFT shaper (tanh), a
warm saturation; at 0 the shaper is off.

### FILTER (HOME, again)

![FILTER: the LP24's response with its cutoff marked](img/filter.png "FILTER")

The filter's response, at the cutoff the voice has right now.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| LP24, LP12, BP or HP | CUTOFF | RES | MORPH (later) | KEY |

- **LP24**: a four-pole ladder with a saturating input, the dark, round classic Reese.
- **LP12**: two poles, brighter and more open.
- **BP**: band-pass, thin and nasal.
- **HP**: high-pass, for the top of a layered sound.

**CUTOFF** runs from 20 Hz to 20 kHz. **RES** takes the LP24 to the edge of self-oscillation and the others to a
sharp peak. **KEY** sets how far the cutoff follows the note: at 0 every note has the same cutoff; at 100 % it
tracks the pitch exactly. The cutoff is as set at C2 and moves from there.

### OSC A and OSC B (EDIT)

![OSC A with eight unison voices fanned out by DETUNE](img/osc-a-swarm.png "OSC A")

One cycle of the wave, with its unison voices fanned out by DETUNE and brighter or dimmer by BLEND.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SAW, SQUARE, TRIANGLE, SINE or PULSE | WARP (later) | AMOUNT (later) | VOICES | DETUNE |

**VOICES** stacks 1 to 8 unison voices. **DETUNE** spreads them: fine near zero, wide at the top, with the outer
voices up to 40 cents away. The waves are band-limited, so high notes stay clean.

### TUNE (EDIT, third press)

![TUNE: the beat across the keyboard, and the unison across the stereo](img/tune.png "TUNE")

The beat's rate across the keyboard, with a dot on the note playing, and every unison voice placed across the
stereo.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| BEAT FOLLOWS: THE KEY, or NOTHING: FIXED | B PITCH | BEAT | WIDTH | BLEND |

- **THE KEY**: BEAT is set in cents (up to 30), so the beat speeds up with the note, doubling every octave. That's
  the classic Reese: at 7 cents, C2 beats about once every four seconds.
- **NOTHING: FIXED**: BEAT is set in hertz (up to 6), so every note beats at the same rate.

**B PITCH** moves oscillator B by up to two octaves either way, for fifths and octaves; BEAT then works on top.
**WIDTH** pans the unison voices across the stereo. **BLEND** sets the outer voices against the middle ones: at
100 % all are equal, lower and the sound focuses on the middle.

### MIX (EDIT, fourth press)

![MIX: the levels of A, B, the sub and the noise](img/mix-techstep.png "MIX")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SUB: SINE or TRI, one or two octaves down | A - B | SUB | NOISE | SUB PATH |

**A - B** crossfades the oscillators (0 all A, 100 all B, 50 both at once). **SUB** is a clean sine or triangle
under the note; **NOISE** adds white noise for air and grit. **SUB PATH CLEAN** sends the sub past the shaper and
filter, so the low end stays clean however filthy the rest gets; **THRU** sends it through with A and B.

### AMP (ENV)

![AMP: the envelope's shape, with the note's place on it](img/amp.png "AMP")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| EXP or LINEAR | ATTACK | DECAY | SUSTAIN | RELEASE |

The note's volume. **EXP** curves like an analogue envelope; **LINEAR** runs in straight lines. Attack runs from
half a millisecond to 5 seconds, decay and release from 1 millisecond to 10 seconds. A dot rides the shape while a
note plays.

### VOICE (GLO)

![VOICE in MONO](img/voice.png "VOICE")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| MONO or LEGATO | GLIDE | BEND | PHASE | VELOCITY |

- **MONO**: every note starts the AMP envelope again, and glides whenever GLIDE is up.
- **LEGATO**: a note played while another is held carries on from it without starting the envelope again, and
  glides to it; a note from silence starts fresh, with no glide.

**GLIDE** is the time to slide to the new note (up to 2 seconds). **BEND** is the pitch bend's range in semitones.
**PHASE** sets how each note's oscillators start: FREE (still running, as an analogue synth), RESET (the same start
every time, for punch and for sampling) or RANDOM. **VELOCITY** sets how much a harder note plays louder.

### SETUP (GLO, again)

What the FM-1 is doing: **CPU** is the audio's load, **VOICE** the voice's own share (average and peak), and
**DROPOUTS** counts the times the audio ran late. If the FM-1 runs short of time, UNDERTOW drops unison voices to
keep the sound going, and **UNISON** shows how many it allows.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| MIDI IN: ANY, or CH 1–16 | CLOCK (later) | BPM | PRESSURE (later) | TUNE |

**BPM** sets the bassline's tempo (PLAY). **TUNE** moves the whole instrument by up to 50 cents.

## Patches

Six factory patches run from clean to dirty as you turn PRESETS:

1. **ORIGIN**: two saws 7 cents apart into a low, round LP24. The 1988 Reese.
2. **WAREHOUSE**: a wider beat, a little unison, wider.
3. **JUNGLE**: a FIXED beat, LEGATO with a short glide, a touch of drive.
4. **SUB PRESSURE**: a clean sine sub under a thin, band-passed Reese. Made for sampling.
5. **TECHSTEP**: the SOFT shaper into a darker LP24, with a sub through it all.
6. **SWARM**: eight unison voices on each oscillator, wide open.

Change anything and press **SAVE** to keep it in that patch. Hold SAVE for a second to bring back the factory
version; it isn't saved until you press SAVE again, so turning PRESETS away and back brings your saved one back.
SAVE also keeps the octave, the MIDI channel, BPM, TUNE and the patch you're on for the next time you switch on.

## MIDI

UNDERTOW plays from MIDI on USB and the TRS jack: notes, pitch bend, the sustain pedal (CC64) and all notes off
(CC120, CC123), on any channel or on the one set on SETUP. Its own keys go out over USB, on that channel (or
channel 1).

## Sampling into an MPC

For clean samples, pick **RESET** on VOICE (every note starts the same), **SUB PATH CLEAN** for the low end, and
leave the beat slow (THE KEY, a low BEAT) so a short sample loops without a jump in its movement. Over USB the FM-1
is also an audio interface, so you can record it straight into a computer. PRINT, which plays evenly spaced notes
ready to chop, comes in a later build.

## Coming next

- **Movement**: ENV 1, ENV 2, LFO 1 and LFO 2 drawn point by point; the mod matrix on the black keys; velocity,
  pressure, the mod wheel and the key as sources.
- **Filth**: the warps, the eight shaping algorithms, NOTCH, COMB and FORMANT, and DIRT, PHASER, CHORUS, SQUASH,
  EQ and REVERB.
- **Samples and PRINT**: maths waves, single cycles, wavetables and samples as oscillators; PRINT for the MPC.

UNDERTOW is built on fm1-base by Charles Vestal and felucca-bsp, from Felucca by Leo Kuroshita, Hügelton
Instruments. It's GPL-3.0: change it, share it, and share your changes. M-VAVE and FM-1 are trademarks of their
owners; UNDERTOW is not affiliated with M-VAVE.
