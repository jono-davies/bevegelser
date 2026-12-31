# Dræn: spec

A drone voice for the Raskeld Modular plugin. The name is Old English: the
drone, the male bee, from which the sound has its name; a companion to
Swearm. Five saws, each tuned on its own knob, that stand as a chord over one
pitch and follow 1 V/oct; eight chords kept on eight buttons, sliding from
one to the next; a rough two-pole filter on each side; and three slow LFOs
that can be sent where they are wanted. No envelope: it sounds until it is
told not to.

What the user asked for is under **Decided**. Everything else is a proposal
of mine. A first version is built: see **As built**, which is what the code
does where it and the draft differ. Numbers marked *(start)* are first values to tune by ear. What is
unsettled is under **Open**.

## Decided

On 2026-12-24, in the user's words:

> I'd like to make a drone synth module, I like the way the lunar 50 drone
> sounds (and the elta solar 42 which it's based on) but it lacks v/oct tuning
> and would be great to have selectable presets for chords etc. Would also be
> good to be able to combine it with some internally patchable LFOs and a
> filter (the lunar filter sounds good too). I'm less concerned about an
> internal envelope with this. I'd also like to include some of the usual
> quirks and ideas we've added to the other modules.

After a look at the two instruments and a proposal (five saws each with its
own tuning, V/OCT over the stack, chords, eight stored tunings with glide, a
filter in the same rough manner, three LFOs, beating in Hz, pure intervals,
saws modulating each other, a rotating chord, a dying supply, a screen):

> Dræn sounds good for this one, 5 saws, draft it.

So:

- **The name is Dræn.**
- **Five saws.**
- **It follows 1 V/oct.**
- **Chords can be chosen from presets.**
- **LFOs inside it that can be patched to different things, and a filter.**
- **No envelope is needed.**
- **Some of the plugin's usual ideas are in it.**

Which ideas, how each works, every number, the panel and the subtitle
("Drone Voice") are mine.

## What it is modelled on, and what is its own

The Lunar 50 is a Rack module (Lunar50Drone, in AmbientModules) that models
the "Classic Solar 50" drone voice of Elta Music's Solar 42: five sawtooth
oscillators, each with a tuning knob and a switch, tuned by ear against each
other, summed, with the oscillators able to modulate one another. Its filter
models the Solar's: two 12 dB filters, low-pass or band-pass, in the manner
of the Soviet Polivoks, with distortion.

What Dræn takes from them is the idea, which is older than either: several
plain saws, each tuned freely, into a rough two-pole filter. The code, the
panel, the names and every number are to be the plugin's own, written from
nothing, as with the other modules. Nothing is to be copied or measured from
either.

## Signal path

```
V/OCT ─► quantiser ─► + TUNE ─► glide ─► the root
                                           │
the five TUNE knobs (moved by CHORD) ──────┴─► five pitches ─► BEAT, DRIFT, STARVE ─► five saws
                                                                                        │  ▲
                                                                     TANGLE: each pushes the next
five saws ─► each its LEVEL, ON and CV (FADE) ─► placed left to right (WIDTH)
          ─► DRIVE ─► FILTER, one a side (CUTOFF, RES, SPLIT) ─► LEVEL ─► OUT L, R
CLOCK ─► IN TIME, and the LFOs when SYNC is on
LFO 1, 2, 3 ─► wherever each one's TO button says, and its own jack
```

## The five saws

Each saw has four things in a column of its own:

- **TUNE:** where it sits over the root, from two octaves below to three
  above *(start)*. This is the knob the instrument is played with.
- **LEVEL.**
- **ON:** a lit button.
- **A CV jack** for its level: 0 V shuts it, 10 V is all the knob gives.
  With no cable it is open. This is how a chord is played without an
  envelope: a Bevegelser lane to each saw brings its notes in and out.

**FADE** is how long a saw takes to come and go when its button is pressed or
its CV moves: from 5 ms to 20 s *(start)*. At the long end a press of ON is a
note that swells in over a breath.

Saw 1 is the root's own saw: its TUNE knob starts at nothing, and DRIFT
leaves it alone, so the drone keeps its place against the rest of a patch.
It can still be turned to anything.

**TUNING** (a stepping button) says what the TUNE knobs mean:

- **EQUAL:** each knob moves in semitones, twelve to the octave.
- **PURE:** each knob moves in semitones, and each is then put at its exact
  ratio over the root (a fifth is 3:2, a major third 5:4, and so on down a
  table of twelve). A chord in PURE stands dead still: the only beating is
  what BEAT puts there.
- **FREE:** the knobs are smooth, and the saws are tuned by ear, as on the
  instruments this is modelled on.

**WIDTH** places the saws left to right: saw 1 in the middle, 2 and 3 a
little to each side, 4 and 5 further out. At nothing it is mono.

## Chords

**Eight buttons, CHORD 1 to 8.** Each keeps a chord: where the five TUNE
knobs are, the five LEVELs, and which saws are ON. Pressing one moves the
knobs themselves to that chord, as Blandan's scenes move its faders, over
the **GLIDE** time: the saws slide from the old chord to the new. **STORE**
writes the knobs as they stand to the chord that is lit.

**CHORD CV:** 1 V a chord. A voltage between two chords gives the tuning
between them, so one slow ramp from a Bevegelser lane bends a whole piece
from its first chord to its last.

**A new module has eight chords already in it,** so that it is useful before
anything is stored *(start)*:

| | Chord | The saws, in semitones over the root |
|---|---|---|
| 1 | Octaves | −12, 0, 0, 12, 24 |
| 2 | Fifths | −12, 0, 7, 12, 19 |
| 3 | Sus 2 | 0, 7, 12, 14, 19 |
| 4 | Sus 4 | 0, 5, 7, 12, 17 |
| 5 | Triad | −12, 0, 7, 16, 19 |
| 6 | Seventh | 0, 7, 11, 16, 19 |
| 7 | Ninth | 0, 7, 11, 14, 16 |
| 8 | Harmonics | 0, 12, 19, 24, 28 (the first five of the harmonic series) |

The module's menu has a longer list (minor and major triads and sevenths,
sixths, elevenths, a cluster, stacked fourths, the undertone series), any of
which can be laid into the chord that is lit. A right click on a chord
button has the same list, for that button.

**IN KEY** (a button; it needs a SCALE). Every saw is moved to the scale's
own note for its place in the chord: a third stays a third, major or minor
as the scale has it on that root, and a seventh is the scale's seventh. So
the Triad on the first note of a major scale is major, on the second minor,
on the seventh diminished, and the chord stays in key as V/OCT moves the
root. In a scale of other than seven notes each saw goes to the nearest note
of the scale, the lower of two equally near. In FREE it does nothing.

**GLIDE** is one time for both kinds of move: from chord to chord, and of
the root when V/OCT changes. From at once to 20 s *(start)*.

## Pitch

V/OCT through a quantiser (**SCALE** and **ROOT**, the same scales as
Guthan, or off), then **TUNE**, three octaves either way, C2 with nothing
patched *(start)*.

**A polyphonic cable at V/OCT gives each saw its own note.** Saw 1 plays the
first channel, saw 2 the second, and so on; the TUNE knobs and the chord
buttons then stand aside. With fewer than five channels the saws left over
take the channels round again, an octave up. A chord from Endebyrdnes or a
keyboard is then played as it is given.

## Motion

**BEAT** shifts the saws apart by a number of cycles a second, not by cents:
saws 2 and 3 one step above and below where they belong, saws 4 and 5 two
steps, a step being from nothing to 4 Hz *(start)*. Detune in cents beats
faster the higher it is played; this beats at the same speed in every
register, which is what a drone wants. Every beat in the chord is then a
whole multiple of one slow rate, so the pattern of throbbing comes round.

**IN TIME** (FREE, 1 BEAT, 1 BAR, 4 BARS; a bar is four pulses at CLOCK).
With a clock, a step is made a whole number of cycles in that time, the
nearest to where BEAT puts it and never fewer than one, so the throb repeats
with the bar. This is Swearm's idea, put to a chord.

**DRIFT:** saws 2 to 5 each wander on their own, slowly (a turn every 5 to
40 s), by up to 20 cents *(start)*.

**TANGLE:** each saw's pitch is pushed by the saw before it, in a ring: 1
pushes 2, 2 pushes 3, and 5 pushes 1. A little puts a growl into the chord;
a lot breaks it into clang and then noise. A saw pushes as hard as it is
loud, so fading a saw out takes its pull away with it. Where the saws stand
in simple ratios (PURE most of all) the growl stays in tune.

**STARVE** is a supply that cannot keep up, as Brecan's can be starved. The
louder the five saws are together, the further the supply falls, and as it
falls the saws droop flat (the higher ones further, up to most of a semitone
*(start)*), the filter closes (up to two octaves *(start)*) and its
resonance chokes. Bringing a new saw in makes the others flinch. At nothing
it is not in the path, and the tuning is exact.

## Filter

A two-pole filter on each side, made the rough way: its two stages cannot
move faster than a set rate and bend as they near it, so a loud signal drags
the cutoff about and the resonance is ragged, not polite. It is to be the
plugin's own model of that kind of circuit.

- **CUTOFF** 20 Hz to 20 kHz, with 1 V/oct at its jack.
- **RES**, into self-oscillation: it sings from about four fifths of the
  knob *(start)*.
- **DRIVE:** how hard the saws are pushed into it, up to 30 dB *(start)*,
  with the level brought back after, so it is a change of sound and not of
  loudness.
- **MODE:** low-pass or band-pass.
- **SPLIT** pulls the two sides' cutoffs apart, the left down and the right
  up, by up to an octave each *(start)*. With an LFO on it the sound turns
  in the stereo field.
- **KEY:** the cutoff follows the root, so a sound keeps its colour as it is
  played up and down.

The saws and the filter run at twice the sample rate.

## The LFOs

Three, alike. Each has:

- **RATE:** from a cycle in five minutes to 20 Hz *(start)*.
- **DEPTH.**
- **SHAPE** (a stepping button): sine, triangle, ramp, square, steps (a new
  random value each cycle), and wander (a smooth random line).
- **TO** (a stepping button, its choice shown in red under it): OFF, CUTOFF,
  RES, SPLIT, DRIVE, TANGLE, BEAT, WIDTH, STARVE, PITCH, TIDE, and NEXT.
- **An output jack,** ±5 V, whatever TO says.

An LFO swings either side of where its knob stands. Two or three sent to the
same place add.

- **PITCH** is the whole stack, up to a semitone either way *(start)*.
- **TIDE** fans the LFO across the five saws' levels, each a fifth of a
  cycle behind the one before, so the chord turns slowly through its notes.
  DEPTH is how far each one dips: at full, to nothing.
- **NEXT** is the rate of the next LFO (1 to 2, 2 to 3, 3 to 1), up to two
  octaves either way *(start)*.

**SYNC** (one button for all three): with a clock, each LFO's cycle is a
whole number of beats, from a quarter of a beat to sixteen bars, and begins
on one.

Patched outside, an LFO's jack into CHORD CV walks the drone through its
chords.

## Level

**LEVEL**, and a CV jack that works as a VCA over it: 0 V shuts the voice,
10 V is all the knob gives, open with no cable. It is not slowed by FADE, so
an envelope from outside keeps its shape. With a cable in only one of OUT L
and OUT R it carries both sides.

## Panel

About 38 HP, in the plugin's manner. A screen across the top shows the five
saws as lines where they sit in pitch, each as bright as it is loud, with
the note each is playing under it (and how many cents off, in FREE) and the
number of the chord. Under it:

- **PITCH:** TUNE, GLIDE; SCALE, ROOT, TUNING, IN KEY.
- **The five saws,** a column each: TUNE, LEVEL, ON, and the level jack.
- **CHORD:** the eight buttons in a row under the saws, and STORE.
- **MOTION:** BEAT, DRIFT, TANGLE; WIDTH, FADE, STARVE; IN TIME.
- **FILTER:** CUTOFF, RES; DRIVE, SPLIT; MODE, KEY.
- **LFO 1, 2, 3:** RATE, DEPTH, SHAPE, TO, and a jack each; SYNC.
- **LEVEL.**

A row of CV jacks: V/OCT, CHORD, CUTOFF, RES, DRIVE, TANGLE, BEAT, STARVE,
LEVEL, and CLOCK. OUT L and OUT R on a bone plate.

A picture behind the panel, if the user has one for it.

## Engine and tests

The sound in `src/drone/`, with no Rack in it, tested by
`test/test_draen.cpp`; the module in `src/Draen.cpp`. To be measured:

- Each saw's pitch against what its knob, the chord, V/OCT and TUNE say, to
  a tenth of a cent, across the range and at 44.1, 48 and 96 kHz.
- PURE: the ratios exact. BEAT: the shifts exact in Hz at any pitch, and in
  time with a clock.
- IN KEY in every scale: each saw on a note of the scale, and the triads of
  a major scale the right ones.
- A chord button, the CV between two chords, and GLIDE: where the knobs go
  and how long they take.
- A poly cable: each saw on its channel, and the doubling.
- TANGLE, DRIFT, STARVE and BEAT at nothing: not in the path, to the sample.
- The filter: its cutoff following 1 V/oct, the pitch it sings at, and that
  nothing blows up at any setting, level or sample rate.
- The LFOs: rates, shapes, SYNC, the fan of TIDE.
- Aliasing, and what the module costs.

Then a self-test in Rack, as the others have.

## As built (2026-12-24)

The first version is built: `src/drone/` (the engine), `src/Draen.cpp` (the
module), `res/Draen.svg`, `test/test_draen.cpp`. It was checked by numbers,
not by ear. What follows is where it differs from the draft above, and what was measured.

**The panel is 41 HP,** not 38: fifteen columns of 40 px. The screen is at
the top left and the chords are beside it, not under the saws: the eight
buttons, STORE, CHORD's jack, TUNING, IN KEY and GLIDE, since those three
are about how a chord is read and how it arrives. Under them: PITCH (TUNE,
SCALE, ROOT, V/OCT), the five saws, MOTION (BEAT, TANGLE, STARVE; DRIFT,
FADE; IN TIME), the three LFOs, FILTER (CUTOFF, RES; DRIVE, SPLIT; MODE,
KEY) and OUT (LEVEL, WIDTH). WIDTH went to OUT. CLOCK, SYNC and DRIVE's CV
are on the bottom row with the outputs; the LFOs' jacks have a plate of
their own. There is no picture behind it.

**Chords.**
- A chord slides. While the buttons or CHORD's jack are moving the knobs, a
  saw between two semitones is between where each would be (in PURE,
  between the two pure intervals; IN KEY, between the two notes of the
  scale), so it does not step in semitones on the way; and not in FREE, it
  arrives in whole semitones. A voltage that holds the knobs between two
  chords holds the saws between them too.
- Pressing the lit button again brings its chord back, over GLIDE.
- STORE writes to the chord nearest to where the buttons and the jack point
  together.
- The list in the menu has twenty: the eight, then Unison, Minor, Minor
  seventh, Dominant seventh, Sixth, Minor sixth, Add nine, Eleventh,
  Fourths, Diminished, Cluster and Undertones. Undertones is of the note an
  octave over the root (12, 0, -7, -12, -16), so that all five are in reach
  of the knobs.
- A right click on a chord button (asked for on 2026-12-25) has the twenty
  under what Rack offers for any button, with a tick by the one the button
  holds, if it holds one of them as it came. Choosing one lays it into that
  button, whichever is lit. If the knobs are at that chord, or held part of
  the way to it by the jack, they go to it over GLIDE; if not, nothing is
  heard until the button is pressed, so the next chord can be made ready
  while another sounds. (That it does not also press the button is my
  choice.)
- The screen names what the saws make together (asked for on 2026-12-25),
  in red beside the root: `Cmaj7`, `Dm`, `G5`; and `Fm/C` when the lowest
  saw is not the chord's root. It goes by the saws that are on with LEVEL
  up (not by the level jacks or TIDE, which would make it flicker), and by
  the notes as they are meant: in PURE the semitone each ratio stands for,
  in FREE the nearest semitone if every saw is within a fifth of a semitone
  of one, counted from the lowest. It follows the root, IN KEY and a
  polyphonic V/OCT. There is no name while a chord is on its way or held
  between two, nor for one note in octaves, a bare third, or a cluster.
  It knows the triads (major, minor, dim, aug, sus2, sus4), the bare fifth,
  sixths, sevenths (maj7, m7, 7, m(maj7), dim7, m7b5, 7sus4), add9,
  ninths, 6/9, 9sus4, m11, sevenths and ninths with no fifth, and five
  stacked fourths. The same notes are named from the lowest first (C6
  before Am7/C). Notes are written with sharps, as elsewhere on the screen.
  If the name is too long for its place the tuning's name gives way to it.
  Mine, unconfirmed: which chords it knows and what it calls them; that the
  name sits beside the root in red; and that the picture in the browser is
  now chord 6, Cmaj7.
- Copy from (asked for on 2026-12-25: "copy settings from one chord to
  another so I can tweak from that base"): the first entry of a chord
  button's right-click menu, with the other seven chords under it, each
  with its five TUNEs beside it (a dash for a saw that is off). Choosing
  one lays that chord's TUNEs, LEVELs and ONs into this button; the two are
  separate after. As with the list of twenty, the knobs go to it only if
  this is the chord they are at. Mine, unconfirmed: that it is chosen from
  the chord being written to, and not "copy" on one and "paste" on another.
- PREV CHORD and NEXT CHORD (asked for on 2026-12-25: "a next and
  previous chord button and cv inputs"): two buttons in the bottom row, side
  by side, each with a trigger jack outside it. Each lights the chord before
  the lit one or after it, exactly as pressing that chord's button would,
  so the knobs go there over GLIDE and CHORD's jack is still added. The
  jacks are watched every sample (a trigger of two samples is counted) and
  rise at 1 V. Mine, unconfirmed: that they go round all eight (from the
  eighth to the first) with no way yet to make the round shorter, that the
  jacks take triggers and not a voltage, and where they sit.
- RESET (asked for on 2026-12-31: "add a cv input to draen to reset the
  chord position to 1"): a trigger jack in the bottom row, to the right
  of NEXT CHORD's. A trigger lights the first chord as pressing its
  button would, so the knobs go there over GLIDE and CHORD's jack is
  still added. It is watched every sample and rises at 1 V, as PREV's and
  NEXT's are. Mine, unconfirmed: that with the first chord lit already it
  does nothing (pressing the lit button brings the stored chord back over
  knobs turned by hand, and a reset arriving every few bars should not do
  that to someone who is turning them); that a trigger at PREV or NEXT in
  the same sample, or within a millisecond after, is not counted, and
  steps counted before it in the same turn are dropped, so that a clock
  and a reset sent together are the first chord and not the second; that
  it is a jack with no button, since the first chord's own button is
  that; and the word on the panel. In Rack, by the module's self-test:
  52 checks, 0 failed, four of them this jack's.
- The patch keeps the eight chords, which is lit, and the pattern of DRIFT.

**Pitch.** With nothing at V/OCT the jack reads 0 V and TUNE starts two
octaves down, so the root is C2; a cable's 0 V is C2 as well until TUNE is
moved. (Swearm does the same an octave up.) The five saws start out of
phase with each other, so that five on one note are not one saw five times
as loud.

**PURE** uses 1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32, 3/2, 8/5, 5/3, 9/5 and
15/8 for the twelve semitones.

**Motion.**
- DRIFT's turns take 9, 14, 23 and 37 s for saws 2 to 5.
- TANGLE at full is a push of up to one and a half times a saw's own pitch.
- STARVE at full, all five on: saw 1 droops by tens of cents and the top
  saw by more (75 cents in the self-test), the cutoff falls by up to two
  octaves, RES by up to three fifths and the level by up to three tenths.
- BEAT, DRIFT, TANGLE and STARVE at nothing are not in the path: with all
  four at nothing a clock, IN TIME and another pattern of drift change no
  sample by more than a tenth of a millivolt.

**The filter** is a two-pole state-variable filter on each side, run at
twice the sample rate. Each stage does as it is asked up to full scale and
bends from there, so a quiet sound is filtered exactly and a loud one drags
it about; what holds the ringing back grows with the ringing. DRIVE's
clipper is brought in over the first of the knob's travel, so at nothing it
is not in the path. Nothing leaves louder than 12 V.

**The LFOs.**
- DEPTH is how much goes to TO. The jacks are always the whole swing, -5 to
  5 V.
- At full DEPTH: CUTOFF three octaves either way, PITCH a semitone, NEXT
  two octaves of the next LFO's rate, and the rest half the travel of
  their knob. Two LFOs sent to one place add.
- NEXT from LFO 3 goes to LFO 1. It does nothing to an LFO that SYNC is
  holding to the clock.
- With SYNC a cycle is 64, 32, 16, 8, 4, 2, 1, a half or a quarter of a
  beat.
- TO is a knob that clicks through its twelve places, not a button.

**Measured** (`make -C test draen`, 98 checks; and 36 more in Rack):
- Every saw within a tenth of a cent of where its knob, V/OCT and TUNE put
  it, at 44.1, 48 and 96 kHz, C1 to C6.
- PURE: Harmonics is 1, 2, 3, 4, 5 times the root to within two parts in a
  million. BEAT: the shifts are 0, +1, -1, +2, -2 steps to a few
  thousandths of a Hz, at C2 and C5 alike; IN TIME at 1 BAR, each saw is a
  whole number of cycles from its note in the bar.
- IN KEY: the triads and sevenths of C major come out right on all seven
  notes, and every chord in the list, on every note of every scale, is
  made of that scale's notes.
- The filter: 12 dB an octave; with RES all the way up and no saws it
  sings within two cents of CUTOFF across seven octaves, the same at 44.1,
  48 and 96 kHz, at about 4.5 V.
- DRIVE across its travel changes the loudness by under 6 dB.
- 70 patches at the worst and at random, 22 to 192 kHz: always a number,
  never over 12 V. Not-a-number going in does not come out.
- A saw at 2100 Hz: what folds back is more than 55 dB under it.
- Everything on: about 0.8% of one core at 48 kHz on this machine.

**Not checked.** How any of it sounds: the amounts of TANGLE, STARVE and
DRIVE, the filter's character, the defaults (BEAT, DRIFT, WIDTH, CUTOFF and
RES start part of the way up so that a new module moves), the factory
chords. The panel has been looked at as a picture but not used by hand.
Windows and Linux have not been compiled.

## Later, not in the first version

- A wave other than a saw.
- A high-pass mode.
- HOLD: the root changing only on a trigger.
- Noise.

## Open

All of this is mine and unconfirmed, apart from the name, five saws, and
what is listed under Decided.

1. **The eight chord buttons hold the chords,** with the longer list of
   presets in the menu. The other way is a CHORD selector on the panel that
   steps through the whole list, with the stored tunings separate.
2. **Choosing a chord moves the knobs themselves,** as Blandan's scenes do,
   and a chord keeps the LEVELs and ONs as well as the tuning.
3. **IN KEY:** how a chord is kept in a scale, and that it does nothing in
   scales of other than seven notes beyond pulling to the nearest note.
4. **A poly cable at V/OCT gives each saw a note,** where Swearm gives a
   whole voice for each channel.
5. **No ON trigger jacks:** the level CVs do that work.
6. **Saw 1 does not drift.**
7. **BEAT in Hz** and its steps of one and two; **TANGLE as a ring.**
8. **STARVE** bends the tuning on purpose.
9. **Twelve places an LFO can go,** and that the list has no per-saw
   tuning in it.
10. **The size,** 41 HP as built: it is a lot of knobs. Dropping the
    per-saw LEVEL knobs or one LFO would bring it nearer 34.
11. **C2** with nothing patched, an octave under Swearm.
12. **The subtitle,** "Drone Voice".
13. **A chord slides and does not step,** and arrives in whole semitones
    outside FREE.
14. **Where things are on the panel:** the chords beside the screen, with
    TUNING, IN KEY and GLIDE; CLOCK alone at the bottom left.
15. **The defaults:** a new module beats, drifts and is part filtered.
16. **TO as a knob,** SHAPE as a button.
