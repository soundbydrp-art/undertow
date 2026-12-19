# UNDERTOW manual

UNDERTOW turns the M-VAVE FM-1 into a mono Reese bass synth. Two oscillators, each a stack of up to eight unison
voices, beat against each other; a sub and noise join them, a shaper and a filter shape them, and the AMP
envelope plays them. Two envelopes and two LFOs that you draw yourself move it all, through a mod matrix on the black
keys. Every page draws what it controls, so you can see the beat, the filter and the shapes move as you play.

This is **0.2.9**, the end of phase 3 (filth): the warps, the shapers, the filters NOTCH, COMB and FORMANT and the
effects (DIRT, PHASER, CHORUS and FLANGER, SQUASH, the EQ and REVERB) are in, the effects now shared between the
FM-1's two cores. Samples and PRINT come next.

![PERFORM: ORIGIN's wave locked to the note, the beat ring at the top right, BEAT, DRIVE, CUTOFF and RES below](img/perform.png "PERFORM")

## The screen

Every page has the same frame:

- **The header**: the patch (a dot after its name means you've changed it since it was saved) and the page. A
  message replaces it for a moment when you press or turn something.
- **The middle**: what the page controls, live. Top left, under a small label, is the kind ALGORITHM picks on
  this page.
- **The footer**: K1 to K4, left to right. Each cell shows the knob's name, its value with its unit, and a bar for
  where it sits in its range. The cell lights while you turn it. A dash means the knob does nothing on this page as
  it's set (MORPH on a filter that has none, for instance).

## The controls

One rule runs the panel: **SELECT** picks the page, **ALGORITHM** picks the kind, **K1–K4** set how much, and
**PRESETS** picks the patch.

| Control | What it does |
| --- | --- |
| SELECT | Steps through every page in turn |
| ALGORITHM | The page's kind: the shaper, the filter type, the wave, the sub, the curve, a stock shape, the timing's mode, the destination, DIRT's kind, CHORUS or FLANGER |
| PRESETS | The next or previous patch (unsaved changes to the patch you leave are dropped) |
| K1–K4 | The four values in the footer. Turn slowly for single steps, quickly to move further |
| HOME | PERFORM, then FILTER |
| EDIT | OSC A, then OSC B, TUNE, MIX and SHAPER |
| ENV | AMP, then ENV 1 SHAPE, ENV 1 TIMING, ENV 2 SHAPE and ENV 2 TIMING |
| LFO | LFO 1 SHAPE, then LFO 1 TIMING, LFO 2 SHAPE and LFO 2 TIMING |
| SEL | MOD, then MOD 2 |
| SEL, held, and a black key | MOD with that key's destination, from any page |
| FX | COLOUR, then SPACE, SQUASH and OUT |
| GLO | VOICE, then SETUP and CPU |
| SAVE | Saves the patch (with its shapes and matrix) and the settings. Lit while there's something to save |
| SAVE, held | Brings back the factory version of the patch (not saved until you press SAVE) |
| PLAY | Plays a two-bar bassline in the patch, round and round, until you press it again |
| OCT− / OCT+ | Moves the keys by an octave, from three down to one up |

The other buttons (REC, ARP, SEQ) say what they'll do and that it's coming.

## Playing

All 27 keys play notes, with velocity. UNDERTOW starts two octaves down, so the bottom key plays F1 and the top key
G3: the range where a Reese lives. The key of the note sounding stays lit.

One note sounds at a time. Hold a note and play another: the new one takes over, and letting it go returns to the
one still held.

The bottom 20 keys (F1 to C3 at the starting octave) also sense how hard you lean on them: that's **PRESS**, a
source for the mod matrix. The top seven play with velocity but no pressure.

On the SHAPE and MOD pages the black keys turn into tools and shortcuts instead of notes; the white keys still
play, so you can hear what you're drawing.

## The voice

### PERFORM (HOME)

The output, locked to the note so it stands still and churns as A and B drift in and out of phase. The ring at the
top right turns once per beat, with the beat's rate in hertz beside it.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| The shaper: SOFT, HARD, FOLD, TRIFOLD, CHEBY, RECT, ASYM or CRUSH | BEAT | DRIVE | CUTOFF | RES |

**BEAT** is the Reese: it detunes B against A. **DRIVE** pushes the oscillators into the shaper, whose curve
ALGORITHM picks here as on the SHAPER page; at 0 the shaper is off.

### FILTER (HOME, again)

![FILTER: the LP24's response with its cutoff marked](img/filter.png "FILTER")

The filter's response, at the cutoff the voice has right now: watch it move when something modulates CUTOFF.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| LP24, LP12, BP, HP, NOTCH, COMB or FORMANT | CUTOFF | RES | MORPH (COMB and FORMANT) | KEY |

- **LP24**: a four-pole ladder with a saturating input, the dark, round classic Reese.
- **LP12**: two poles, brighter and more open.
- **BP**: band-pass, thin and nasal.
- **HP**: high-pass, for the top of a layered sound.
- **NOTCH**: a hollow cut at the cutoff; swept by an LFO or an envelope, it phases. RES narrows it.
- **COMB**: a tube that rings at the note's harmonics: metallic, resonant. RES sets how long it rings. **MORPH**
  turns the open tube (0: every harmonic rings, bright) into a closed one (100: only the odd harmonics, hollow like
  a clarinet). A closed tube as long as an open one sounds an octave lower; COMB's is half as long, so it stays in
  tune.
- **FORMANT**: three resonant peaks where a voice's vowels have them: the talking bass. **MORPH** glides through the
  vowels A, E, I, O and U (at 0, 25, 50, 75 and 100; between two, the screen shows both). RES sharpens the peaks.

**CUTOFF** runs from 20 Hz to 20 kHz. **RES** takes the LP24 to the edge of self-oscillation and the others to a
sharp peak. **KEY** sets how far the cutoff follows the note: at 0 every note has the same cutoff; at 100 % it
tracks the pitch exactly. The cutoff is as set at C2 and moves from there.

For COMB and FORMANT, CUTOFF is a pitch instead, shown in semitones: at 50 (0 ST) COMB is in tune with C2 and FORMANT's
vowels sit where a voice has them; each step is half a semitone, two octaves either way. With KEY at 100 %, COMB is
in tune with every note you play: CUTOFF 74 (+12 ST) rings an octave up, 64 (+7 ST) a fifth. FORMANT usually wants KEY
at 0, so its vowels stay put as you play.

![FILTER: COMB in tune with the note, its teeth at the harmonics](img/filter-comb.png "FILTER, COMB")

The screen draws COMB's teeth: where they are too close to draw one by one, it shows the span between the comb's
lowest and highest. For FORMANT it marks the three peaks and names the vowel.

![FILTER: FORMANT between O and U, its three peaks marked](img/filter-formant.png "FILTER, FORMANT")

### OSC A and OSC B (EDIT)

![OSC A with eight unison voices fanned out by DETUNE](img/osc-a-swarm.png "OSC A")

One cycle of the wave as its WARP bends it, with its unison voices fanned out by DETUNE and brighter or dimmer by
BLEND. While the matrix moves WARP, the picture moves with it.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SAW, SQUARE, TRIANGLE, SINE or PULSE | WARP | AMOUNT | VOICES | DETUNE |

**WARP** bends each voice's cycle before it sounds, and **AMOUNT** sets how far: at 0 the wave plays as it is.

![OSC A: ORIGIN's saw with FM at 60, B's saw bending its phase](img/osc-a-warp.png "OSC A, FM")

| WARP | What AMOUNT does |
| --- | --- |
| SYNC | Hard sync: a second wave inside, from the same pitch up to 16 times it, starting over with every cycle. The scream of a sync sweep |
| BEND | Pushes the cycle's shape toward its start, smoothly: a softer, vowel-like change |
| PWM | Squeezes the whole cycle into less and less of the time, down to a tenth, with silence after it. On SQUARE it's pulse width |
| MIRROR | Plays forward, then turns back before the cycle ends: from the wave toward a triangle of it |
| QUANT | Cuts the cycle into steps, from 4096 down to 2: grit, then a crushed square |
| PD | Phase distortion, as Casio's CZ: half the cycle squeezed into the first part, brighter as it rises |
| FM | The other oscillator bends this one's phase, at its own pitch (B PITCH and BEAT count). It works with A - B all the way over, too: then the other one is heard only through this |
| RM | Ring modulation: this oscillator times the other. With the beat between them, a slow throb |

**VOICES** stacks 1 to 8 unison voices. **DETUNE** spreads them: fine near zero, wide at the top, with the outer
voices up to 40 cents away. The waves are band-limited, so high notes stay clean, and the warps keep most of that:
where one speeds part of the cycle up, it plays a smoother table there. QUANT's steps are rough on purpose.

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

### SHAPER (EDIT, fifth press)

![SHAPER: TECHSTEP's SOFT curve, with the sound riding it](img/shaper.png "SHAPER")

The shaper bends the sound through a curve. The page draws it: the sound going in across, coming out up, and the
dotted line it would follow untouched. The part of the curve the sound swings over is lit, and two dots mark where
it reaches either way, moving as A and B beat.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SOFT, HARD, FOLD, TRIFOLD, CHEBY, RECT, ASYM or CRUSH | DRIVE | SHAPE | MIX | PLACE |

**DRIVE** pushes the sound into the curve; at 0 the shaper is off. **SHAPE** changes the curve's form, a different
thing for each:

| ALGORITHM | What it does | SHAPE |
| --- | --- | --- |
| SOFT | Warm saturation (tanh): odd harmonics, rounding into a square as DRIVE rises | Offset: pushes the curve off centre, for even harmonics |
| HARD | Clips flat at a level: buzzy, squaring the wave off | Offset, as SOFT |
| FOLD | A sine wavefolder: past the top, the wave folds back down, again and again as DRIVE rises. The classic growl | Offset: moves where the folds fall, from odd harmonics to even |
| TRIFOLD | The same with straight lines: brighter and more metallic | Offset, as FOLD |
| CHEBY | A Chebyshev polynomial: on a sine at DRIVE 0 it gives exactly one harmonic; more DRIVE pushes it into its flat ends | The harmonic, H2 to H7, gliding between them |
| RECT | Folds the bottom half of the wave up: hollow and hard, an octave up on a sine | How much of the bottom half |
| ASYM | Bends one half of the wave more than the other, then saturates: even harmonics, diode-like grit | How far it bends |
| CRUSH | Fewer bits: DRIVE shows them, from 12 down to 2 | A lower sample rate, from OFF down to about 500 Hz: digital filth |

**MIX** blends the shaped sound with the dry one: at 100 % you hear only the shaped one. **PLACE** puts the shaper
**PRE**, before the filter (the filter then smooths what the curve adds), or **POST**, after it (the filter's
resonance goes into the curve too: rawer and louder).

![SHAPER: ORIGIN through FOLD at DRIVE 40, SHAPE 25](img/shaper-fold.png "SHAPER, FOLD")

The shaper runs at twice the output's sample rate, and the curves that fold or clip hardest (HARD, FOLD, TRIFOLD,
CHEBY) are smoothed between samples, so high notes and high DRIVE stay clean. CRUSH's steps are rough on purpose. Where
a curve leaves the wave off centre (an offset, RECT, ASYM, CHEBY's even harmonics, CRUSH), the shaper takes that
out again after it.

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
keep the sound going, gives them back once there's room again, and **UNISON** shows how many it allows.

The **CORES** line is 2 while the FM-1's second core shares the work: it plays about half of each oscillator's
unison voices and the right channel's shaper, filter and effects. **WAITS** beside it is how much of the time the first core
spends waiting for the second to finish. Some FM-1s misread memory on their second core; if yours does, UNDERTOW
carries on with one, sounding the same, and the line says 1 with the reason (2ND MISREAD, for instance) until you
switch it off.

**CORES** on K1 chooses: 1 stops the second core at once, and 2 starts it again at the next switch-on (it can only
start then). SAVE keeps the choice. Either way the sound is the same; only the CPU changes.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| MIDI IN: ANY, or CH 1–16 | CORES | BPM | PRESSURE | TUNE |

**BPM** sets the tempo for the bassline (PLAY) and for anything set to SYNC. **PRESSURE** sets how hard you have to
lean on a key for full PRESS: up to +5 for less effort, down to −5 for more. **TUNE** moves the whole instrument by
up to 50 cents.

### CPU (GLO, third press)

How the first core spends each block of 2.9 ms, part by part, as a share of that time: the events and MIDI, the
block's setup, the control (the movement, the oscillators' settings), the oscillators, the wait for the second
core's voices, the shaper and filter, the wait for the second core's part of them (the right channel, or with WIDTH
at 0 half of the filter that brings the sound down to 44.1 kHz), the amp, the effects, the block's end and the
limiter. The effects row takes in the second core's part of them (the right channel's DIRT to TILT, while the first
core does the left's). ALL is their sum, beside the CPU figure from SETUP. CORES is on K1 here too, so you can compare one core with two on the spot. With one core, the
two waiting rows read **2ND HALF, HERE**: the second core's share, done by the first.

## Movement

Eight sources can move the voice: the four shapes you draw (**ENV 1**, **ENV 2**, **LFO 1** and **LFO 2**) and
four you play (**VEL**, **PRESS**, **WHEEL** and **KEY**). Each of the voice's destinations takes all eight at once,
each with its own depth, so there are no slots to run out of.

The envelopes run from 0 up to their peak and back; the LFOs swing either side of the middle. A shape is up to 32
points joined by lines, and each line can curve.

### ENV 1 SHAPE, ENV 2 SHAPE, LFO 1 SHAPE and LFO 2 SHAPE (ENV and LFO)

![ENV 1 SHAPE: TECHSTEP's SWELL, with the point picked ringed and the place it holds marked S](img/env1-shape.png "ENV 1 SHAPE")

The shape, with a line riding it while it plays. The point the knobs work on is ringed, with its time and level
beside it.

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| The stock shapes, YOURS first | POINT | TIME | LEVEL | CURVE |

- **POINT** picks a point, or the **+** between two. Turn TIME, LEVEL or CURVE on a + and a new point appears
  there.
- **TIME** moves the point between its neighbours. The first and last stay at the ends.
- **LEVEL** sets its height.
- **CURVE** bends the line into the point: up for a snap (fast at first, then easing in), down for a swell (slow
  at first, then rushing in).

**ALGORITHM** plays a stock shape instead: ADSR, PLUCK, SWELL, RISE, FALL, CURVE RISE, CURVE FALL, SAW UP, SAW
DOWN, TRIANGLE, SINE, SQUARE, PULSE, TEETH, STAIRS UP, STAIRS DOWN, BOUNCE, GATE, DOUBLE HIT, S&H and DRIFT. While
one plays, your own shape (YOURS) shows faintly behind it, kept. Edit the stock shape and it becomes YOURS, ready to
take further. S&H and DRIFT play new random levels every time round.

![LFO 2 SHAPE: the stock TEETH, with YOURS faintly behind](img/lfo2-stock.png "A stock shape")

The black keys are the shape's tools:

| Key | Tool | What it does |
| --- | --- | --- |
| F#3 | X2 DOUBLE | The shape twice over in the same time |
| G#3 | /2 HALF | Its first half, stretched over the whole time |
| A#3 | DELETE | Takes out the point picked (any but the first and last) |
| C#4 | MIRROR | The shape backwards |
| D#4 | FLIP | The shape upside down |
| F#4 | SNAP | A grid for TIME: off, then quarters, eighths, sixteenths and thirty-seconds of the shape (lit while on) |
| G#4 | RANDOM | New random levels for every point |
| A#4 | SMOOTH | Turns every line into an S-curve, with a new point in the middle of each |
| C#5 | COPY | Copies the shape |
| D#5 | PASTE | Pastes it here: into another envelope or LFO, or into another patch |
| F#5 | UNDO | Goes back a step, up to eight |

Press X2 DOUBLE a few times on TEETH, pick a point and pull it about, and you have crazy teeth of your own.

![LFO 2 SHAPE: TEETH doubled, then a point pulled down and curved: YOURS](img/lfo2-yours.png "YOURS")

### ENV 1 TIMING and ENV 2 TIMING (ENV)

![ENV 1 TIMING: TECHSTEP's swell, 654 ms long, holding at its top while the key is down](img/env1-timing.png "ENV 1 TIMING")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| MODE: MS, SYNC or KEY | LENGTH | TRIG | SUSTAIN | VELOCITY |

- **MS**: LENGTH is a time, from 10 milliseconds to 20 seconds for the whole shape.
- **SYNC**: LENGTH is a note value at the BPM, from 1/32 to 8 BARS.
- **KEY**: LENGTH is as set at C2, and shorter up the keys, in step with the pitch.

**TRIG** says what starts the envelope: **NOTE**, every note; **LEGATO**, only a note played with none held, so a
slide carries on without starting it again; **LOOP**, round and round while a key is down. **SUSTAIN** picks a point
for the envelope to wait at while the key is down (OFF: it runs straight through); when you let go, it runs on to
the end. **VELOCITY** lets a softer note lower the envelope: at 0 every note gets all of it.

### LFO 1 TIMING and LFO 2 TIMING (LFO)

![LFO 1 TIMING: WOBBLE's sine at 1/8, starting from its bottom at each note](img/lfo1-timing.png "LFO 1 TIMING")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| MODE: HZ, SYNC or KEY | RATE | TRIG | FADE | PHASE |

- **HZ**: RATE is cycles a second, from 0.02 to 40.
- **SYNC**: RATE is a note value at the BPM for each cycle, from 1/32 to 8 BARS.
- **KEY**: RATE is a multiple of the note's own frequency, from X1/4 to X4: up at audio rate, for growl and FM-like
  tones.

**TRIG**: **FREE** runs on across notes; **NOTE** starts it at PHASE with every note; **ONCE** plays one cycle from
PHASE at each note, then holds at its end. **FADE** brings the LFO in gradually after a note starts, over up to 10
seconds (OFF: at once); a note played while another is held carries on without fading in again. **PHASE** is where
NOTE and ONCE start in the cycle, marked STARTS on the shape.

### MOD and MOD 2 (SEL)

![MOD: WOBBLE's CUTOFF, moved by LFO 1 at +60](img/mod.png "MOD")

One destination at a time, with how far each source moves it. MOD has the shapes, MOD 2 the sources you play.

| Page | ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- | --- |
| MOD | The destination | ENV 1 | ENV 2 | LFO 1 | LFO 2 |
| MOD 2 | The destination | VEL | PRESS | WHEEL | KEY |

Each knob sets a depth from −100 to +100. Small depths are fine and big ones go a long way: +50 moves a quarter as
far as +100. A knob stops at 0 for a moment as you pass, so you can clear a route by feel. Each bar shows its depth,
with a tick for where the source has it right now.

The black keys jump to the destinations used most, and **ALGORITHM** steps through all of them. On the MOD pages
the key for the destination picked is lit, and the keys whose destinations something moves glow, brighter while
they move. Hold **SEL** and press a black key on any page to go straight there.

| Key | Destination | Key | Destination |
| --- | --- | --- | --- |
| F#3 | PITCH | G#4 | SHAPE |
| G#3 | BEAT | A#4 | CUTOFF |
| A#3 | DETUNE | C#5 | RES |
| C#4 | WARP | D#5 | MORPH |
| D#4 | A - B | F#5 | LEVEL |
| F#4 | DRIVE | | |

Every destination, with what +100 does:

| Group | Destination | At +100 |
| --- | --- | --- |
| PITCH | PITCH, PITCH A, PITCH B | Up two octaves: the whole voice with its sub, oscillator A, or oscillator B |
| OSCILLATORS | BEAT, DETUNE, WIDTH | The knob's whole range |
| OSCILLATORS | WARP, WARP A, WARP B | AMOUNT's whole range: both oscillators, A or B |
| MIX | A - B, SUB, NOISE | The knob's whole range |
| SHAPER | DRIVE, SHAPE, SHAPER MIX | The knob's whole range |
| FILTER | CUTOFF | Up ten octaves |
| FILTER | RES, MORPH | The knob's whole range (MORPH moves COMB's tube and FORMANT's vowel) |
| OUTPUT | LEVEL | Twice as loud; −100 silent |
| OUTPUT | PAN | Hard right; −100 hard left |
| LFOS | LFO 1 RATE, LFO 2 RATE | Sixteen times as fast; −100 sixteen times as slow |
| FX | DIRT, PHASER, SQUASH, REVERB | The knob's whole range (SQUASH: its DEPTH; REVERB: how much goes in) |

A negative depth moves the other way. An effect the matrix moves is in even with its knob at 0, so an envelope can
bring it in and take it out: ENV 1 drawn as a PLUCK on REVERB throws each note's start into the room. WAVE A and WAVE B are in the
list already and say IN A LATER BUILD; they come with the samples.

![MOD 2: WOBBLE's LFO 1 RATE, with the mod wheel on it at +50](img/mod2.png "MOD 2")

### The sources you play

- **VEL**: how hard the note was played, from the FM-1's keys or MIDI.
- **PRESS**: how hard you lean on the key that's sounding (SETUP's PRESSURE sets how much it takes), or aftertouch
  from MIDI, whichever is more.
- **WHEEL**: the mod wheel, MIDI CC1.
- **KEY**: the note played. It's 0 at C2, full four octaves up and full negative four octaves down.

## Effects (FX)

After the amp the sound runs through **DIRT**, the **PHASER**, **CHORUS** (or FLANGER) and **SQUASH**. A CLEAN sub
joins there, so the effects never smear it; then **LOW CUT**, **TILT**, **SUB MONO** and **REVERB**, and last LEVEL,
PAN and the limiter. Each effect is off at 0 and costs nothing there; turn it up and it comes in smoothly. Patches
saved before 0.2.8 load with every effect off, sounding as they did.

### COLOUR (FX)

![COLOUR: TUBE DIRT at 45, a little darker, and the PHASER at 70 mid-sweep](img/colour.png "COLOUR")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SOFT, HARD or TUBE | DIRT | TONE | PHASER | RATE |

**DIRT** is a last drive after the filter and the amp, up to 36 dB into its curve: **SOFT** a smooth clip,
**HARD** flat-topped, **TUBE** with its bottom half clipping later, for even harmonics. Because it comes after the
amp, a note gets cleaner as it dies away. The level stays about the same as you turn it, within a couple of dB.
**TONE** is DIRT's own filter: turned down it darkens (a low-pass from 18 kHz down to 700 Hz), turned up it
brightens (a shelf above 1.5 kHz, up to +6 dB); at 0 it's flat. The curve on the left is the one the sound goes
through now, with ticks where a voice usually peaks.

The **PHASER** is six allpass stages swept between 300 Hz and 4.8 kHz: the slow sweep under many jungle Reeses. Its
knob sets how deep the notches go; **RATE** runs from one sweep in ten seconds to ten a second. The curve on the
right is its response, moving as it sweeps.

### SPACE (FX, again)

![SPACE: CHORUS at 40, its two taps left and right, and a REVERB at SIZE 40](img/space.png "SPACE")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| CHORUS or FLANGER | CHORUS (or FLANGER) | RATE | REVERB | SIZE |

**CHORUS** adds two moving copies, one each side, for width. **FLANGER** swaps them for a short delay swept
between 0.3 and 4 ms and fed back on itself: the jet sweep. Both leave the bass alone: only what's above 150 Hz is
copied, so the low end stays centred and solid. **RATE** sets their sweep (FLANGER's runs a third as fast). The two
dots are the taps, left and right, moving.

**REVERB** is a small room, fed only from above 200 Hz so the sub stays dry. Its knob sets how much goes in, so turning
it down lets the tail ring out rather than cutting it. **SIZE** sets how long the room rings, from a quarter of a
second to two and a half; bigger rooms are darker. The slope on the right falls 60 dB in that time.

### SQUASH (FX, third press)

![SQUASH: a held Reese, the low and mid bands pulled down, the highs lifted](img/squash.png "SQUASH")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| none | DEPTH | TIME | UP | DOWN |

Three-band compression, split at 120 Hz and 2.5 kHz, that pulls loud bands down and lifts quiet ones up: the
over-the-top sheen of neuro. Each band is pulled down above −30 dB (66:1) and lifted below −42 dB (4:1, up to 24 dB),
then made up. **DEPTH** is how much of that you hear; **TIME** how fast the bands let go once they've been pulled
down (from the mid band's 150 ms up to 1.2 s: slower is smoother); **UP** and **DOWN** set how much of the lifting
and of the pulling down it does. Each meter is a band's level coming in, with an arrow to where its gain takes it:
up for lifted, down (red) for pulled down. The dashed lines are where it pulls down and where it lifts.

SQUASH brings up everything quiet, the fizz above a low filter included, so it's at its best on a sound with
something up there to bring out.

### OUT (FX, fourth press)

![OUT: LOW CUT at 44 Hz, SUB MONO below 121 Hz, a little TILT up](img/out.png "OUT")

| ALGORITHM | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| none | LOW CUT | SUB MONO | TILT | LEVEL |

**LOW CUT** takes out what's below it (12 dB an octave, 20 Hz to 1 kHz; OFF at 0). **SUB MONO** puts everything
below its frequency in the middle (40 to 400 Hz; 120 Hz is about 48), so a wide Reese stays mono where club systems
need it. **TILT** leans the sound darker or brighter about 700 Hz, up to 6 dB each way. **LEVEL** is the patch's
volume. The curve is LOW CUT and TILT together; the shaded part is what SUB MONO centres.

## Patches

Eight factory patches run from clean to filthy as you turn PRESETS:

1. **ORIGIN**: two saws 7 cents apart into a low, round LP24. The 1988 Reese.
2. **WAREHOUSE**: a wider beat, a little unison, wider.
3. **JUNGLE**: a FIXED beat, LEGATO with a short glide, a touch of drive. ENV 1 opens the filter at each note and
   lets it close in a tenth of a second; a harder note opens it further.
4. **SUB PRESSURE**: a clean sine sub under a thin, band-passed Reese. Made for sampling. Lean on the key and the
   band sweeps up.
5. **808 REESE**: a clean sine sub under a thin Reese, and the whole voice drops seven semitones into each note
   (ENV 2 on PITCH). Play a note while another is held and it slides there instead, with no drop.
6. **TECHSTEP**: the SOFT shaper into a darker LP24, with a sub through it all. ENV 1 swells the filter open over
   two thirds of a second and holds it there while the key is down.
7. **WOBBLE**: LFO 1, a sine with a cycle every eighth note at the BPM, wobbles CUTOFF and DRIVE, starting from the
   bottom at each note. Push the mod wheel up and it wobbles twice as fast.
8. **SWARM**: eight unison voices on each oscillator, wide open.

Change anything and press **SAVE** to keep it in that patch, with its shapes and matrix. Hold SAVE for a second to
bring back the factory version; it isn't saved until you press SAVE again, so turning PRESETS away and back brings
your saved one back. SAVE also keeps the octave, the MIDI channel, BPM, PRESSURE, TUNE and the patch you're on for
the next time you switch on.

Patches you saved in 0.1 come across as they were, with no movement, patches saved in 0.2 to 0.2.6 with the
shaper as it was (SHAPE 0, MIX 100 %, PRE), and patches saved in 0.2.7 with the effects off; a patch you never saved
plays the new factory version.

## MIDI

UNDERTOW plays from MIDI on USB and the TRS jack: notes, pitch bend, the mod wheel (CC1, as WHEEL), aftertouch
(channel or the sounding note's, as PRESS), the sustain pedal (CC64) and all notes off (CC120, CC123), on any channel
or on the one set on SETUP. Its own keys go out over USB, on that channel (or channel 1).

## Sampling into an MPC

For clean samples, pick **RESET** on VOICE (every note starts the same), **SUB PATH CLEAN** for the low end, and
leave the beat slow (THE KEY, a low BEAT) so a short sample loops without a jump in its movement. Set the LFOs' TRIG
to **NOTE** so every sampled note moves the same way; FREE drifts from note to note. Over USB the FM-1 is also an
audio interface, so you can record it straight into a computer. PRINT, which plays evenly spaced notes ready to
chop, comes in a later build.

## Coming next

- **The filthy patches**: RAVE, GROWL, TALKER, METAL TUBE, SYNC TEAR, BITE, NEURO and FILTH, made with the effects.
- **Samples and PRINT**: maths waves, single cycles, wavetables and samples as oscillators; PRINT for the MPC.

UNDERTOW is built on fm1-base by Charles Vestal and felucca-bsp, from Felucca by Leo Kuroshita, Hügelton
Instruments. It's GPL-3.0: change it, share it, and share your changes. M-VAVE and FM-1 are trademarks of their
owners; UNDERTOW is not affiliated with M-VAVE.
