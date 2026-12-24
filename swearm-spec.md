# Swearm: spec (first version built, not yet listened to)

A supersaw voice for the Raskeld Modular plugin. The name is Old English: a
swarm. Seven saws round one pitch, a filter, an ADSR and three LFOs in one
module, as Guthan is a voice in one module. What makes it a Raskeld module:
the saws' beating can be locked to a clock, a gate can gather them into one
saw and let them come apart again, the spread goes on past detune into a
chord in a scale, and each saw wanders on a random path that repeats.

What the user asked for is under **Decided**. Everything else is a proposal
of mine, built as written here except where **As built** says otherwise.
Numbers marked *(start)* are first values to tune by ear. What is unsettled
is under **Open**.

## Decided

On 2026-12-24, in the user's words:

> Next module to work on, a super saw oscillator. Similar concept to the other
> voice where it's self contained and has built in modulation of parameters
> and some raskeld flair.

After a survey of supersaw oscillators and a list of ideas (beating in time,
gather and scatter, a spread that goes on into chords, wander, a clean mono
sub, dirt, a screen, and Guthan's filter, envelope, LFOs, quantiser and
polyphony round it):

> I like Swearm and all the ideas you've suggested, lets do the whole thing.
> The envelope for this should be adsr rather than an lpg like last time.

So:

- **The name is Swearm.**
- **All of the ideas are in.**
- **The envelope is an ADSR,** not a pinged low-pass gate.

How each idea works in detail, every number, the panel and the subtitle
("Supersaw Voice") are mine.

## Signal path

```
V/OCT ─► quantiser ─► + TUNE ─► seven saws ─► sum, left and right ─► GRIT ─► DRIVE ─► FILTER ─┐
                                   ▲                                         (low-pass)      ├─► ADSR ─► OUT L, R
        SPREAD, WANDER, IN TIME, GATHER              SUB (a sine an octave down, mono) ───────┘
GATE ──► the ADSR; and, with GATHER on, pulls the saws together
CLOCK ─► IN TIME, the wander's steps, and the LFOs when SYNC is on
LFO 1 ─► SPREAD      LFO 2 ─► CUTOFF      LFO 3 ─► WIDTH
```

## The swarm

Seven saws: one in the middle at the note, and three pairs, one of each pair
below it and one above.

**SPREAD** is one knob with two halves.

- *The first half is detune.* The pairs sit at 0.2, 0.55 and 1 times the
  outer detune, which rises gently and then fast: 17 cents at a quarter of the
  knob's travel, 100 cents (a semitone) at half *(start)*. The lower of each
  pair is 6% further out than the upper, so the two sides do not beat alike.
- *The second half turns the swarm into a chord.* In three stages the pairs
  leave their detune and glide to notes: first the outer pair to the octaves
  below and above, then the middle pair to the fifth (and the fifth an octave
  down), then the inner pair to the third (and the third an octave down). At
  full it is a seven-note chord over two octaves. With a SCALE chosen the
  third and fifth are the scale's own for the note played; with SCALE off
  they are a major third and a perfect fifth.

**MIX** is the middle saw against the six round it: at half all seven are
equal, to the left only the middle one is left, to the right only the six.

**WIDTH** places the pairs left and right, the outer ones furthest; at
nothing the swarm is mono.

**IN TIME** (FREE, 1 BEAT, 2 BEATS, 1 BAR, 2 BARS, 4 BARS; a bar is four
pulses at CLOCK). In FREE the detune is in cents, as on any supersaw, and the
beating speeds up with the pitch. Otherwise, with a clock, each saw's distance
from the middle one is made a whole number of cycles in that many beats: the
nearest to where SPREAD puts it, and never fewer than one, two and three for
the three pairs. The whole pattern of beating then repeats exactly once in
that time, at any pitch, and stays in step with the clock.

**GATHER** (a button). When it is on, a gate pulls all seven saws and the sub
to the start of their cycle (over 3 ms, so it does not click), so every note
begins the same way: as one hard saw. **BLOOM** is how long SPREAD then takes
to open from nothing to where it is set, from at once to 8 s *(start)*. With
GATHER off the saws run free, as the original does, and BLOOM does nothing.

When the saws line up they add to far more than when they do not, so the
level is brought down as they come into line: a gathered swarm peaks at about
1.6 times one saw, not 2.6 *(start)*.

**WANDER** gives each saw a push up or down on every step of a pattern
sixteen steps long, by up to 40 cents *(start)*; over the sixteen steps the
pushes cancel, so the saws are back where they began and the pattern repeats.
A step is one pulse at CLOCK, or half a second with no clock. **NEW** makes
another pattern; the pattern is saved with the patch.

**SUB** is a sine an octave below the note, mono, added after the filter and
the drive, so the low end stays whole.

## Dirt

**GRIT**: at nothing the saws are band-limited. Over the first half the
correction is taken away, so they alias as plain saws do. Over the second
half the summed swarm is also held, as an old machine would hold it, down to
a twelfth of the sample rate *(start)*.

**DRIVE**: the summed swarm into a soft clipper, up to 30 dB of gain
*(start)*, a little lopsided, run at twice the sample rate. At nothing it is
not in the path.

## Filter and envelope

**CUTOFF** 20 Hz to 20 kHz, with 1 V/oct at its jack; **RES**; a low-pass at
24 dB an octave, the same on both sides. **ENV** is how far the envelope
opens it, up to five octaves *(start)*.

**ATTACK** (1 ms to 5 s), **DECAY** and **RELEASE** (5 ms to 10 s),
**SUSTAIN**. With nothing in GATE the envelope stands open, so the module is
an oscillator. ENV OUT is the envelope, 0 to 10 V.

## The LFOs

As Guthan's: three, each OFF, SLOW, MEDIUM or FAST, each only ever adding to
its knob. LFO 1 to SPREAD (up to a fifth of the knob), LFO 2 to CUTOFF (up to
two octaves), LFO 3 to WIDTH (up to half) *(start)*. **SYNC** has them follow
the clock: a cycle is a whole number of beats and begins on one.

## Pitch

V/OCT through a quantiser (**SCALE** and **ROOT**, the same scales as
Guthan), then **TUNE**, ±3 octaves, C3 with nothing patched. One swarm for
each channel of a polyphonic cable at V/OCT, up to sixteen; GATE and the CVs
are read per channel.

## Panel

33 HP. A screen across the top shows the seven saws as lines where they sit
in pitch (and the sub), brightening as they come into line. Under it eleven
columns: PITCH (TUNE, SCALE, ROOT), SWARM (SPREAD, WIDTH, WANDER; BLOOM, MIX,
SUB; GATHER, IN TIME, NEW), DIRT (DRIVE, GRIT), FILTER (CUTOFF, RES; ENV),
ENVELOPE (the four), and the LFOs' four buttons under the envelope. A row of
CV jacks: V/OCT, SPREAD, WIDTH, WANDER, DRIVE, CUTOFF, RES. Then GATE and
CLOCK in, and ENV, OUT L and OUT R on a bone plate.

## As built

Built on 2026-12-24 as written above, with these additions and differences:

- **One output patched carries both sides.** With a cable in only OUT L or
  only OUT R, that jack has the sum of the two at half level.
- **ENV OUT is polyphonic,** a channel for each swarm.
- **IN TIME with no clock runs free,** and the screen says "(NO CLOCK)". The
  clock is found after two pulses and given up after two and a half missed.
- **IN TIME holds each saw at least one, two and three cycles out** (inner,
  middle and outer pair), so the saws never fall onto the note or each other.
- **BLOOM works only with GATHER on and a cable in GATE,** since it opens from
  the gathered saw.
- **GATHER crossfades** the old swarm out over 3 ms when a note is still
  sounding, so a gate in the middle of a note does not click.
- **Level:** the swarm is held to the loudness of one saw at 5 V however many
  saws MIX lets through, and turned down as the saws come into line so a
  gathered note is not seven times one saw (its peak is under 1.75 times).
- **A high-pass** at a fifth of the lowest saw's pitch takes out the beating's
  rumble under the note.
- **DRIVE** runs at twice the sample rate and holds the sound back by 15
  samples; with DRIVE at nothing the sound is held back the same, so turning
  it up makes no step.
- **The panel** has the logo between CUTOFF and RES under ENV; the LFOs'
  buttons are SPREAD, CUTOFF, WIDTH and SYNC under the envelope's knobs. NEW
  is a button only: it has no trigger jack.
- **The picture behind the panel** (2026-12-24, asked for as "a background
  image ... based on the images I provided for the other ones? Something in a
  similar style?") is a skep and seven bees, one in the middle and six round
  it, as the saws are. It is not one of the user's prints: it was drawn by a
  program, `tools/swearm-bees.py`, in bold shapes with rough edges and carved
  lines, pale bone on clear, and is drawn at a tenth strength as the prints
  are. The subject was my choice. It was then recut twice at the user's
  word ("make it rougher, less rounded edges, more hand made", then "rougher
  still"), and sits in the middle of the panel from under the screen to just
  above the rule over the row of ins and outs.

Measured by the engine's tests (`make -C test swearm`, 107 checks) and the
module's own test inside Rack (37 checks, in a build made with `SELFTEST=1`):

- One saw is at its pitch at 44.1, 48 and 96 kHz; the six round it sit where
  the detune law puts them; at full SPREAD they make the scale's chord.
- IN TIME over 1, 2 and 4 beats repeats the whole sound to under 0.02 V, and
  still does 300 beats on.
- With GATHER two notes are the same to the sample.
- WANDER with a clock repeats after sixteen steps.
- SUB is a 4.5 V sine at half the note, the same on both sides, untouched by
  the filter and the drive.
- The filter falls at 24 dB an octave and stays steady swept at full RES and
  DRIVE.
- Random and broken inputs at 11 to 192 kHz leave the output finite and
  inside 12 V.
- Cost at 48 kHz on the machine it was built on: one voice 0.3% of a core,
  sixteen voices 3.0%, sixteen with DRIVE, GRIT and a clock 6.6%.

Not checked: how any of it sounds; the controls by mouse; a patch with real
cables (the tests fake the jacks).

## Open

1. **Nobody has listened to it.** Every amount is a first value.
2. **The subtitle** ("Supersaw Voice") is mine.
3. **BLOOM opens the whole of SPREAD,** so with SPREAD in its chord half the
   chord fans out from one note on every gate. It could open only the detune.
4. **The chord** is fixed: octaves, then fifths, then thirds. It could be a
   choice of chords.
5. **No key tracking** on the filter, as on Guthan; a cable from the pitch to
   CUTOFF's jack does it.
6. **WANDER and IN TIME are counted in Hz-true cycles,** which is what lets
   them repeat exactly; the price is that IN TIME at low notes and short
   times is a wide detune (6 Hz either side of a 55 Hz note is a tone and a
   half).
7. **Seven saws,** always. A count could be a control.
8. **The LFOs only add,** and their depths are fixed, as on Guthan.
