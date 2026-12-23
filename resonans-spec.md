# Resonans: resonator module spec (as built, first version)

A resonator for the Raskeld Modular plugin: a small set of tuned, ringing
strings that sound takes on the pitch of when it is played through them, and
that can be struck to play as a voice. It starts from what the Befaco Iroi's
resonator does (three tuned combs, feedback up to self-oscillation) and does
the one thing that resonator does not: follow pitch at 1 V/oct, in tune, so it
can be played from a sequencer or a keyboard.

Numbers marked *(start)* are starting values to tune by ear. The engine is in
`src/resonator`, the module in `src/Resonans.cpp`, its tests in
`test/test_resonans.cpp`.

## Signal path

```
IN L, IN R ───────────────┬────────────────────────────────────── dry ─┐
STRIKE ──► exciter ───────┤                                             ▼
                          ▼                                            MIX ─► OUT L, OUT R
          ┌─► RESONATOR 1 (the root)      ─┐                            ▲
          ├─► RESONATOR 2 (CHORD's first)  ─┼─► SPREAD left/right ─ wet ─┘
          └─► RESONATOR 3 (CHORD's second) ─┘

each resonator:
  in, strike, BOW ─► (nothing far under the note) ─► (+) ─► delay, set by pitch ─► DAMP ─► PREPARE ─► DRIVE ─► ceiling ─┬─► RUST ─► out
                                                      ▲                                                                 │
                                                      └───────────── × the loop's gain, less the delay's average ◄──────┘

V/OCT + TUNE ─► pitch of the root      CHORD + DETUNE ─► pitch of the other two
HOLD ─► the ring is kept, and the way in is shut
```

## Panel

18 HP. Three bands, each a row of controls with its jacks directly underneath.

### Knobs, each with its CV jack under it

| Knob | Does | Default | Jack *(start)* |
|---|---|---|---|
| TUNE | The root's pitch, ±3 octaves around C4 | C3 | V/OCT, 1 V/oct, polyphonic. See **Pitch** |
| CHORD | The intervals of the second and third resonators above the root (see the table). Its name is shown in red | Fifths | 10 V steps through the whole list |
| DETUNE | Pulls the second resonator sharp and the third flat, 0 to 50 cents; with several notes at V/OCT, alternate ones | 0 | 10 V = the whole knob |
| DECAY | How long a ring lasts: the time to fall by 60 dB, 50 ms to 30 s; at full it never dies | 2 s | 10 V = the whole knob |
| DAMP | Which part of the ring dies first. Left of the middle, the top: bright and wiry to dull and soft. Right of it, the note itself, leaving its fourth harmonic | 40% to the left | 10 V = the whole knob, left to right |
| DRIVE | An overdrive inside the loop, so it bites again on every trip | 0 | 10 V = the whole knob |
| RUST | Keeps only so many steps of each period, and so many bits | 0 | 10 V = the whole knob |
| MIX | Dry to wet | 50% | 10 V = the whole knob |

CV is added to the knob's position, with no attenuators on the panel.

### The third band

| Control | Type | Does | Default |
|---|---|---|---|
| STRIKE | knob, with a TRIG jack | The sound of the built-in exciter: a dull thump, through a click, to a period of noise (a pluck) | click |
| BOW | knob, with a CV jack | Keeps the strings sounding, this loud, with no strike and nothing coming in | 0 |
| PREPARE | knob, with a CV jack | Left of the middle, a bridge the strings buzz against; right of it, something loose lying on them. Which is shown in red | middle: nothing |
| HOLD | latching button, with a GATE jack | Keeps the ring going and shuts the way in, so what is ringing is kept as it is | off |

SPREAD (how far apart the resonators sit between the two outputs, 50%) is in
the bottom row beside the inputs, and a row of eight lights over the logo
shows how hard each resonator is ringing, the first on the left.

### Chords *(start)*

Semitones above the root for the second and third resonators, in equal
temperament.

| Chord | 2nd | 3rd |
|---|---|---|
| Unison | 0 | 0 |
| Octaves | +12 | −12 |
| Fifths | +7 | +12 |
| Fourths | +5 | +10 |
| Major | +4 | +7 |
| Minor | +3 | +7 |
| Sus 2 | +2 | +7 |
| Sus 4 | +5 | +7 |
| Seventh | +4 | +10 |
| Minor 7th | +3 | +10 |
| Diminished | +3 | +6 |
| Cluster | +1 | +2 |

Unison with DETUNE up is one thick, beating string.

### Jacks

Inputs: IN L and IN R (R takes L's signal when empty), V/OCT, TRIG (the
strike), GATE (hold), and nine CV inputs. Outputs: L / MONO and R.

## Behaviour

### Pitch

0 V at V/OCT is C4, as on Guthan. TUNE is added to it. A resonator's pitch can
be anywhere from C0 (16.35 Hz) to C8 (4186 Hz); beyond that it stays at the
end of the range.

**Measured** (in `test/test_resonans.cpp`, at 44.1, 48 and 96 kHz, at bright,
middle and dull DAMP, at a long DECAY and at full):

- every C from C0 to C8 is within 0.04 cents of the pitch asked for;
- forty pitches between the octaves are within 0.001 cents;
- harmonics 2 to 5 are within 0.5 cents of whole multiples of the note, a
  little sharp the higher they are, as a stiff string's are;
- in Rack, through the module's own V/OCT jack, seven octaves are within 0.1
  cents.

How it is done:

- The delay is not a whole number of samples: the part of a sample left over
  is read through four samples (third-order Lagrange).
- Three things sit in the loop besides the delay: DAMP's low-pass, the reading
  of the delay between samples, and the taking off of the delay's average (see
  below). Each holds the note up or hurries it a little, and takes a little
  off it or adds a little. The length of the delay and the gain of the loop
  are found together, by working out what the whole loop does to a note at
  exactly this pitch, dying at exactly this rate, and setting the two so that
  such a note comes round unchanged.
- To keep the loop from drifting off centre, the average of what is in the
  delay is taken off what goes round. Anything that repeats every period has
  no average over one, so the note and its harmonics are untouched, and
  nothing else rings: there is no second, lower resonance under the note.
  (A high-pass in the loop, the usual way, pulls the note sharp of its own
  harmonics by several cents, or leaves such a resonance. Both were tried.)
- Pitch changes are taken up over a few milliseconds, so a step does not
  click, and what is ringing bends to the new pitch like a string.

### One note or several at V/OCT

- **None or one channel:** three resonators. The first is at the pitch played;
  CHORD and DETUNE place the other two.
- **Two to eight channels:** one resonator for each channel, at that channel's
  pitch. CHORD is not used, and the panel shows how many notes there are where
  it shows the chord. DETUNE still pulls alternate resonators sharp and flat.
  A resonator no longer wanted rings out quickly.

### Decay

DECAY is a time, not an amount of feedback, so a low note and a high note ring
for the same length: the note itself falls by 60 dB in the time shown,
whatever DAMP is doing. The harmonics die sooner, by as much as DAMP says. At
full the ring is kept: the loop's gain is set a hair under one, so that what
cannot be worked out exactly errs towards dying away; a held note at the very
top of the range loses a few parts in a hundred a minute, and lower down far
less. Nothing grows by itself, and a soft ceiling in the loop (from 4 V, never
past 6 V) holds each resonator whatever is put in.

A long ring adds up more of what comes in than a short one, so the way in is
turned down as DECAY goes up, to keep the two about as loud.

### Damp

To the left of the middle: a low-pass in the loop whose cutoff follows the
resonator's pitch, so the same setting gives the same tone across the
keyboard: from 64 times the pitch (bright) down to twice it (dull) *(start)*.

To the right: the note dies before its overtones, which no real string does.
The delay is read twice more, an eighth of a period either side of the first
reading, and those two are taken off it. Being even either side, that holds
nothing up and hurries nothing, so every harmonic stays exactly in tune; but
it takes most from the note and least from its fourth harmonic, two octaves
up, and the knob sets how much. The loop is then tuned and its gain set by
whichever harmonic it loses least at, so DECAY is how long the last of the
ring lasts and nothing can grow. A pluck melts upward into a whistle two
octaves above; near the top of the knob there is little but the whistle.
Measured: the harmonic left ringing is within 0.001 cents of four times the
note, and falls at the rate DECAY sets.

### Bow

The exciter's pulse, once in every period. Each pulse lands on the last, a
trip round the loop later, so they add up to a steady note at exactly the
pitch: a bowed string is driven, and cannot be anywhere but where the bow
puts it (within 0.03 cents in the tests, from C1 to F#7). How big the pulses
are is worked out every few samples from how big the ring is and how big it is
wanted: enough to make up what dies on each trip, and a share of what is still
missing. So the ring swells to the size the knob asks for in a fraction of a
second (a dozen periods at the least), settles within about 5% of it in the
tests whatever DECAY and the pitch are, and is never pushed past it; when the
bow is turned down the ring dies as DECAY says. A bright bow on a short DECAY
overshoots for the first second or two. A ring already louder than the bow
asks for is left alone.

STRIKE sets the bow's sound as it sets a strike's: a thump gives something
near a flute, a click something reedy and bright, noise a breath. With DRIVE
up the string is bowed harder, so that the drive has something to bite on.
HOLD shuts the bow out with everything else.

### Prepare

Two things that can be put on the strings, either side of the middle of one
knob. Neither touches a ring too quiet to reach it: below that, not a sample
is changed.

**A bridge, to the left.** While the string is past the bridge, what is past
it chatters, and the harder the string met the bridge the faster (from 4 to 24
times the note). Each touch comes at the same place in every period, so what
the chatter adds is in tune with the note. As the ring dies the chatter slows,
and it stops when the string no longer reaches: a buzz that starts high and
falls. The knob lowers the bridge, from the height of the ceiling to 50 mV.

**Something loose, to the right.** It lies on the string until the string
drops away under it faster than it can fall, which a string swinging more than
a certain height does; then it is thrown, and knocks the string where it
lands, the harder the faster they met. How long it is in the air depends on
how hard it was thrown, so the knocks do not come round the same each period:
a rattle, not a tone. How fast it falls is set by the pitch, so the same swing
throws it off a low string and a high one. The knob lowers the height at which
it is thrown, from 4 V to 100 mV, and deepens the knocks.

Both take from the ring. What they take is made up as DRIVE's is, but much of
what they leave is high in the sound and DAMP has it on the next trip, so a
buzzing or rattling ring wears down sooner than a clean one, as a real one
does, until it no longer reaches. The bow keeps it up.

### Drive

In the loop, so it acts again on every trip. It pushes what comes in up to 16
times harder into a lopsided soft clip that never makes anything larger, so a
ring cannot grow. By itself such a shape would also drain a loud ring within a
few trips. So the ring is measured going into the shape and coming out, each
as DAMP will leave it on the next trip, and what has been lost over the last
couple of periods is given back to the whole ring alike, and no more: a driven
ring falls at the rate DECAY sets (tested low and high), and the shape adds
its harmonics afresh on every trip.

Those harmonics die sooner than the note, as DAMP says, so over a long time
the note itself still sinks a little towards where the shape no longer bites.
Under HOLD, where nothing else can change the ring, the note is kept the size
it was when HOLD began: it is picked out by a narrow filter at the pitch and
nudged by at most a hundredth a trip. A held, driven chord is still there a
minute on, still driven (tested).

The output is turned down as DRIVE goes up *(start)*, so a full strike peaks
at about the same height. At zero DRIVE is exactly out of the way.

### Rust

On the way out of each resonator. Only so many steps of each period are kept
(64 at the bottom of the knob down to 3 at the top, always a whole number),
each one the average of what fell in it, and only so many bits (14 down to 6).
The steps are tied to the pitch, so what they add is in tune with the note:
with a dull sound the note stays within a cent. With a bright sound, harmonics
that are a cent or two sharp fold down beside the note and beat with it; that
is its shimmer. At zero it is exactly out of the way.

It is not in the loop, as first planned. There the steps are worn away a
little on every trip by DAMP, so a ring could not last and HOLD could not
hold; a fixed-rate reducer in the loop, as on Hearm's voices, also pulls high
notes out of tune. Out here it sounds much the same and takes nothing from
the ring, and turning it back down gives back the ring as it was.

### Strike

A trigger at TRIG fires the exciter into the resonators. The pulse's height
is how hard: 10 V is full, 5 V is half. A polyphonic cable strikes each
resonator by its own channel; a single one strikes them all. With nothing in
IN, the module is then a voice by itself.

### Hold

While HOLD is on (the button, or a gate), the ring is kept and nothing new
enters the loop: the chord that is ringing stays, and can still be re-pitched
from V/OCT and coloured by DAMP, DRIVE and RUST. Strikes are shut out too.

### Stereo and levels

Audio in is taken at Rack's usual ±5 V. Nothing far under a resonator's note
is let into it (it would not ring, only crowd the drive and the ceiling), so
the wet sound is what rings. Three resonators struck together at full peak at
about 3.7 V; the wet sound as a whole never passes 10 V.

With one output in use everything is in mono. With both, SPREAD places the
resonators: with CHORD, the root in the middle, the second to the left and
the third to the right; with several notes, fanned from the first on the left
to the last on the right. Each resonator also hears more of the input on the
side it sits. Rack's bypass passes IN straight to OUT.

## Tests

`test/test_resonans.cpp`, 1416 checks:

- Pitch, as above, and the measuring itself checked against notes known to be off.
- Harmonics in tune with the note; nothing ringing under it.
- A new pitch is glided to without a click and then held exactly.
- Decay: the measured fall matches the knob, low and high, at every DAMP.
- Full DECAY and HOLD: the note is the same size a minute on; never larger.
- With every mixture of pitch, DAMP, DRIVE and RUST, nothing grows.
- Silence in, silence out: exactly nothing once a ring has died.
- Strike: in proportion to its strength; each shape sounds, duller to brighter.
- DRIVE and RUST at zero change no sample; a driven ring falls at DECAY's rate
  and holds under HOLD; RUST's steps and bits; its pitch.
- Chords measured from each resonator's own ring; several notes at V/OCT.
- Mix at zero is the input untouched; spread; sound played through takes on
  the note; anything put in, at any extreme, gives a number under the ceiling.
- DAMP to the right: the fourth harmonic in tune at three sample rates, the
  note dying first, the harmonic falling at DECAY's rate, kept at full DECAY,
  nothing growing.
- BOW: silent when off; the size asked for, at every pitch and DECAY; its
  pitch; the swell and the dying away; noise for a bow; shut out by HOLD; a
  louder ring left alone; with DRIVE; a bowed chord.
- PREPARE: a quiet ring untouched; the buzz high in the sound and the note
  still in tune; the rattle not repeating; a bowed buzz going on; nothing
  growing; everything at full at once.

And an in-Rack self-test of the jacks (43 checks), as for the other modules.

## Later, not in the first version

- A structure control: from a plain string, through a stiff one whose
  harmonics are stretched, to a bar or bell made of separate tuned filters.
- A scale to hold the resonators to, with the notes rotated and spread by CV.
- Ducking of the ring by the input, so new sound stays clear of a held chord.
- A pitch shifter or a slow wobble inside the loop.

## Open

1. **Just or equal temperament for CHORD.** Equal is built. Just intervals
   ring more purely together but drift against anything else in equal
   temperament. A switch in the menu is possible.
2. **What HOLD does to the input.** Shut, as built, or left open so new sound
   piles onto the held chord.
3. **How many resonators with a polyphonic cable.** Eight is built. Sixteen is
   Rack's limit.
4. **A polyphonic audio input,** one channel into each resonator.
5. **Oversampling.** DRIVE in the loop at high pitches will alias a little.
6. **An input level knob.** How hard the input meets DRIVE and the ceiling
   depends on how loud it arrives.
7. **Which overtone DAMP leaves.** The fourth is built: two octaves up, with
   the third and fifth harmonics beside it on the way. It could be chosen.
8. **A bow put to a string that is already ringing** starts wherever it is in
   its own period, so the ring can dip before it swells. It could be brought
   in in step with the string.
9. **A mute** was the third preparation proposed. It is left out: it would do
   what DECAY and DAMP already do.

## Notes

- How the Oneiroi's resonator works was read from Befaco's published source
  (three combs, each a delay with a low-pass, a clipper and a DC blocker in
  its loop; pitch set from a 0-to-1 value that the CV is added to). Only
  facts were taken. Resonans's engine is written fresh, and differs in how it
  is tuned, how its decay is set, how it is kept centred, its chords, its
  exciter and what is in its loop.
- The print behind the panel is the owl, by Jonathan Davies.
- House style as on the other modules: black panel, the logo, the same
  lettering, knobs and jacks.
