# Hearm: the next changes, spec

Hearm is built and released: four drum voices, a step sequencer, random
loops, ducking and faults. It has no spec of its own; what it does now is in
the README. This file is only about what comes next: the things set aside
while it was being built, gathered into one proposal.

What the user asked for is under **Decided**. Everything else is mine. All
of it is built (2026-12-26), installed, and neither committed nor heard:
what was built, and where it differs from the draft, is under **As built**.
What is unsettled is under **Open**.

## Decided

On 2026-12-22, choosing the random loop and the kick's ducking as the first
additions, the user said of the rest of a list drawn from the SOMA Pulsar-23
and the Metal Fetishist:

> lets come back to the rest of it, particularly remember the Shaos idea as
> a potential next module

My notes from then also say the user is happy for Hearm's panel to grow
wider for new functions. On 2026-12-26, shown the list again:

> Lets spec out the next changes for Hearm

So: a draft was wanted of what Hearm gets next, from that list. Which of the
list went in, how each thing works, and every number below are mine.

Shown the draft, with my order for cutting it (HOLD and CHOKE first) and
asked which part to build first:

> All of it

Having tried it:

> the fm feels too subtle imo

So FM was made stronger. How is mine: see "FM, as changed" under As built.

So all nine additions are built as drafted, in one go. The eleven open
questions were not answered one by one; where the draft left a choice, I
took the one it proposed, and say so under As built.

## The list, and where each thing stands

| From the list | Now |
|---|---|
| An external audio input per voice, ahead of the filter and damage | Proposed here: **IN** |
| Envelopes that hold while the trigger is high (drones) | Proposed here: **HOLD** |
| A hat choke | Proposed here, for every voice: **CHOKE** |
| Audio-rate FM between voices | Proposed here: **FM**. It can already be done with a cable (below) |
| A filter decay envelope ("click") per voice | Proposed here: **CUTOFF** and **CLICK** (drafted as FILTER) |
| A pitched bass voice | Not a fifth voice: the kick, held, is one (below) |
| Chorus, flanger or phaser as alternatives to RUST | Proposed here, in RUST's menu |
| Random-value outputs | Proposed here: **RND** |
| A trigger looper | Proposed here: **REC** on the sequencer |
| Clock dividers | Proposed here: a length and a division for each lane |
| A send effect: delay or reverb with a pitch shifter in the feedback | Not in Hearm: a module of its own (below) |
| Trigger outputs | Built: TRIG on each voice's plate |
| "Fault" controls | Built: SAG, MISFIRE, DROPOUT |
| A shift-register random source (Shaos) | A module of its own, not part of this |

## The shape of it

Each voice's column gets a fourth column of controls, so the panel grows by
one knob's width a voice: from 59 HP to about 69. Everything new does
nothing where a new module has it, and a patch saved before opens sounding
as it did.

A voice's column now, and with the new column at its right:

```
 TUNE    DECAY   RANDOM  │  FM
 (own 1) (own 2) (what)  │  CUTOFF
 (own 3) DRIVE   LOOP    │  CLICK
 RUST    LEVEL   SKIP    │  HOLD   (a latch)
 PAN     SOLO    NEW     │  .
 TRIG    HIT     ACC     │  CHOKE  (a jack)
 tune cv decay   own 1   │  IN     (a jack)
 ─────── on the plate ───┴──────────────
   OUT     TRIG     RND
```

One slot of the new column is left empty. The sequencer's changes are a
button and two menus, and RUST's are a menu, so they add no width.

## The voices

### HOLD: a voice that stays

A latch on each voice. Off, a voice is as now: a trigger starts a hit and
its length is nothing to the voice.

On, the voice sounds for as long as its trigger is high and then dies away
as DECAY says. A short trigger still plays a plain hit. What is held is the
voice after its attack has happened:

| Voice | Held |
|---|---|
| KICK | Its pitch has dropped, and it stays at the bottom: a sine or square drone at the pitch TUNE says. With TUNE's jack at 1 V/oct this is a bass voice, which is why there is no fifth one |
| SNARE | The noise goes on; the drum body has rung once and gone |
| HAT | Open for as long as it is held, and closed when it is let go |
| METAL | The two pairs go on ringing against each other: a drone |

- The sequencer's steps are short and never hold. Held notes come from the
  TRIG jack or the HIT button.
- A held voice still goes through DRIVE, RUST, the faults and DUCK, so a
  held drone sags, drops out and ducks under the kick.
- SAG's supply is drawn once, at the start, as for any hit.
- The voice's TRIG output still sends one pulse, at the start.

### CHOKE: a voice cut short

A jack on each voice. A trigger at it closes the voice in 5 ms, whatever
DECAY says, without starting a new hit. The hat's is the one the list asked
for: a long open hat, and a trigger from the sequencer's next hat, or from a
pedal, shuts it. On the others it cuts a long kick or a drone dead.

Patched from another voice's TRIG output, one voice silences another: the
snare cutting the metal's ring, the kick shutting the hat.

### IN: a sound from outside, through the voice

A jack on each voice. What is patched in is added to the voice's own sound
before its envelope, so the hit opens on it, and it goes through everything
the voice has after that: the envelope, DRIVE, RUST, the faults.

- On the snare it goes through the noise's band-pass, so TONE tunes it; on
  the hat through the high-pass, so FILTER and RESO shape it. The kick and
  metal have no filter of their own; with FILTER (below) they have.
- The voice's menu chooses whether, with a cable at IN, the voice's own
  sound is kept or left out. Left out, the voice is a gate with damage: a
  drum-shaped burst of whatever is patched in. With HOLD on, it is a VCA
  that sags and drops out.
- 5 V at IN is as loud as the voice's own sound at full LEVEL.

### FM: a voice bent by its neighbour

A knob on each voice: how far the voice to its left bends this one's pitch,
at audio rate. The kick, having nothing to its left, takes the metal. At
nothing, none; at full the neighbour at its loudest moves the pitch an
octave either way. What bends it is the neighbour after its own envelope and
before its DRIVE, so the bending dies away as the neighbour does, and a
neighbour whose LEVEL is at nothing still bends.

**This can be done now with a cable**, and that is worth knowing before a
knob is spent on it: a voice's TUNE jack is read every sample, so one
voice's OUT into another's TUNE is audio-rate FM already. But a cable at OUT
takes that voice out of the mix, and the depth cannot be set. The knob does
it without either cost. See Open.

### FILTER and CLICK: a filter that the hit opens

Two knobs on each voice, and a low-pass filter (12 dB an octave, a little
resonant) after the voice's source and before its envelope's damage.

- **FILTER** is where it rests: from 60 Hz to open. At full, where a new
  module has it, the filter is out of the path altogether.
- **CLICK** is how far each hit throws it open, up to the top, and it falls
  back to rest in a time that goes with it: a few milliseconds for a small
  click, about 150 ms at full. With FILTER low and CLICK up, every hit is a
  bright click on a dark body; with DECAY long, a closing sweep.
- A harder hit (ACC) opens it further.

The hat and snare keep their own filters, which are part of what makes
their sound; this one comes after them.

### RUST, or something else

Right-click RUST on any voice for what that knob is: **RUST** as now,
**CHORUS**, **FLANGE** or **PHASE**. The name over the knob changes, in red
when it is not RUST, as the random loop's target does. One at a time for
each voice: the knob is how much.

- CHORUS: two short delays wandering a few milliseconds apart.
- FLANGE: one very short delay, swept, fed back on itself: the jet.
- PHASE: four all-pass stages, swept, fed back.
- Each sweeps at its own slow rate, and the sweep starts again at each hit,
  so hits match as they do now. The knob raises depth and feedback together.
- The voice's own output stays mono, so these are mono effects.
- The random loop's RUST target pushes whichever of them is chosen.

### RND: the random loop as a voltage

A third jack on each voice's plate. It holds the number the voice's random
loop drew for the last hit that sounded, as -5 to 5 V, whatever RANDOM is
set to. It steps at each hit and repeats with the loop, so it is a
sample-and-hold tied to the voice's pattern: for moving something outside
Hearm in step with what the loop is doing inside.

## The sequencer

### REC: hits played by hand are kept

A latch beside RUN. While it is on and the sequencer is running, a press of
a voice's HIT button, or a trigger at its TRIG jack, sets the step nearest
to it in the pattern playing, and is heard as it is played. Steps are only
added: taking one off is still a press of its button.

- "Nearest" is the step playing until halfway to the next, and the next one
  after that, so a hit played a little early lands where it was meant.
- With SWING on, the halfway point moves with the swung steps.
- In a chain it writes into whichever of the four patterns is playing.
- A hit recorded onto the step that is about to play is not played twice.

### A length and a division for each lane

Right-click a lane's name:

- **Length**, 1 to 8 steps. The lane comes round after that many steps while
  the others carry on, so the lanes drift against each other and meet again:
  three against eight, five against eight. The steps beyond a lane's length
  are dimmed and kept. RESET brings every lane back to its first step.
- **Division**: the lane takes every step, every second, every third or
  every fourth. A kick lane at every fourth step makes the eight steps a
  pattern four times as long, under hats that go round four times.

With either set, a lane's playing step is no longer the same as the
others', and each lane lights its own. In a chain, a lane with its own
length or division goes round within the pattern on show for it and does
not follow the chain; that needs saying plainly in the manual, or the two
should not be allowed together. See Open.

## As built (2026-12-26)

Everything above, with these differences and choices of mine:

- **CUTOFF, not FILTER.** The hat already has a knob called FILTER, and the
  new one would have been a second FILTER in the same column. The text
  above still calls it FILTER where it describes the draft.
- **The panel is 69 HP** (1035 px): each voice's column went from 114 to
  150 px and the mix's from 100 to 106. REC sits at the left of the
  sequencer's first row of jacks, since there was no room beside RUN.
- **A choke leaves alone a hit that came with it.** A choke within a
  millisecond after a hit began is ignored, so the same trigger patched to
  TRIG and CHOKE, or a voice's TRIG output choking a voice that is hit on
  the same step, plays the hit. A choke shuts what was already ringing.
- **Lanes and CHAIN are both allowed.** A lane with a length or division of
  its own keeps its own place and reads it from whichever pattern is
  playing. (The draft said it would not follow the chain; this is simpler
  and it is what the manual says.)
- **A lane's settings are written under its name in red** (1-5, /2), and
  the lane's menu is also in the module's menu, under the voice's name,
  with what its RUST knob is and what its IN does.
- **IN's choice is on the IN jack's right-click** as well as in that menu.
  Initialising the module brings the voice's own sound back.
- **REC late on a pattern's last step** writes into the pattern about to
  play (the next in a chain, or one waiting its turn).
- **The effects ring on for up to a tenth of a second** after a hit is
  over, then stop. The phaser's wet path is bent over softly so that its
  peaks stay within the voice's level; all three come out at most a third
  louder than the dry voice.
- **FM, as changed.** As drafted and first built, FM bent the voice's
  *pitch*, an octave either way. The user found it too subtle. Widening it
  to four octaves hardly helped, and the reason is in the arithmetic: a
  pitch bent by something much faster than itself (the metal on the kick,
  the hat on the metal) has a small index however wide the bend. So FM now
  bends the oscillators' *phase*, as an FM synth's operators do: up to two
  cycles either way at full, by the square of the knob. Its strength then
  does not depend on how the two pitches lie, and the voice keeps its
  pitch (a steady push moves nothing), which also suits the held kick as a
  bass. Measured with the metal on the kick at full: 90% of the kick's
  sound lies above 400 Hz, against 34% at four octaves of pitch bend and
  20% unbent. It bends oscillators only: the snare's and the hat's noise
  are untouched, so the snare (mostly noise as a new module has it) is
  changed least. The earlier text above describes the first version.
- The snare has a second pair of band-pass filters for IN, so that NOISE
  does not set its level.

Checked:

- The engine with nothing new set gives the same output as the released
  one, sample for sample, over 25 million samples of hits on every voice
  and 4,000 clocks of the sequencer (a one-off comparison against the
  engine in git).
- `test_hearm`: 624 checks (347 before), none failed. All 18 suites pass.
  FM's sidebands stand where the Bessel functions say (J1 of the push, to
  within a hundredth), for a neighbour near the voice's pitch and for one
  35 times above it.
- In Rack (the self-test build, throwaway profile): 166 checks, none
  failed, three runs running. One old check, "duck: two seconds on, the hat
  is back", failed once in an earlier run and not again: it compares two
  hits of the hat's noise against a threshold and is a matter of chance,
  as it was before this change.
- A patch as the earlier version saved it, with a module hard against
  Hearm's right side: Rack leaves the neighbours where they are and moves
  the wider Hearm left into free space (10 HP, by the autosave). Nothing
  overlaps. Its old settings, patterns and loops come back as they were and
  the new settings are at rest.
- Cost: the four voices together about 160 ns a sample before, about 180 ns
  with everything new on: under 1% of a core at 48 kHz.
- The panel rendered and looked at. The lanes' red settings under their
  names have not been seen drawn (the render has no module behind it).

Not checked: by ear, any of it; with cables under Rack's live engine; the
menus by hand; Windows and Linux builds.

## Ratchets (2026-12-28)

Asked for by the user after the list was closed: "Can we make a change to
hearm to allow ratchets per step?" Built the same day.

- **A number for each step**, one to eight: how many times it sounds. It
  is set by right-clicking the step's button, as Endebyrdnes sets its
  ratchets from a note's menu. Choosing more than one sets the step.
- **Where the hits fall.** Evenly through the step's own time, the first
  on the step. The time is from when the step plays to when the lane's
  next one does: the clock's step, longer before a swung step and shorter
  for one, and two, three or four of the clock's for a lane that takes
  every second, third or fourth. It is reckoned from the time between the
  clock's last two steps, which the swing already measures, so the very
  first step sounds once.
- **Each is a hit like any other**: it goes the way the sequencer's hits
  go, through the mute, the random loop and SKIP, MISFIRE, the sag, the
  duck and the TRIG output. So a ratchet moves the random loop on by as
  many steps as it has hits. No shape of its own (rising or falling):
  ACC is read at each hit.
- **Kept while off.** A step taken off keeps its number, shown as dim
  pips, and has it again when set. Clearing puts it back to one; copying
  takes it along; REC and Randomize leave it.
- **Dropped** by the lane's next step, a stop, a RESET; a mute is read at
  each hit. Never closer than 2 ms: fewer are played.
- **On the panel**: pips over the button, in rows of four. Nothing else
  moved, and the module is no wider.
- **Saved** as `ratchets` in the patch: a number for each lane of each
  pattern, three bits a step. A patch from before has every step at one.

In the engine: `Sequencer::hits` and `struck`, `stepSeconds()` and
`Ratchets` in `src/drum/Hearm.hpp`. `test_hearm`: 658 checks, none
failed. In Rack: 172, none failed. By numbers; I cannot listen.

Not done, and not asked for: a chance for a ratchet, a ratchet on only
some passes (Endebyrdnes has both), a quicker way to set one than the
menu, and the number under a voltage.

## SHIFT (2027-01-01)

The user asked on 2027-01-01 for "the ability to 'shift' a pattern back
or forth on the grid (so take all the programmed hits and move them
backwards or forwards on the grid one space)", wrapping in either
direction, so as to shift the beat without moving everything by hand.
Built the same day.

- **Two small buttons**, SHIFT, under REC at the left of the
  sequencer's jacks: the left one moves the pattern on show a step
  earlier, the right one a step later. One press is one step. The
  module's menu has the same two as entries.
- **What moves.** Every step of every lane of the pattern on show,
  each with its number of hits. The other three patterns are left.
- **Round the end.** A step that goes off one end comes on at the
  other. A lane with a length of its own goes round that length; steps
  set past its end are not played and are left where they are. A lane
  one step long does not change.
- **The expanders.** Hearm's message to its row carries the shift, and
  each expander moves its own lane, round its own length, a sample
  later. A bypassed expander does not read the message and is not
  moved.
- **The place in the bar is not moved.** Only the steps are; the
  sequencer plays on from where it was.

`Sequencer::shift()` and `Lane::shift()` in `src/drum/Hearm.hpp`; the
two buttons are new parameters at the end of Hearm's list, so patches
made before keep every setting. `test_hearm`: 733 checks, none failed.
In Rack, six checks in Hearm's self-test and four in the expander
row's.

Not done, and not asked for: shifting one lane by itself; shifting by a
trigger or a voltage; shifting all four patterns at once.

## Not in Hearm

**The send effect.** A delay with a pitch shifter in its feedback, so each
repeat is higher or lower than the last. In Hearm it would need a SEND knob
on every voice, a return, and four or five controls of its own: about 10 HP
more for something every other module in the plugin could use too. The
plugin has no delay at all. I would make it a module of its own, fed from
Hearm's voice outputs or from Blandan's sends, and not put it in Hearm.

**The bass voice.** The kick with HOLD on and its TUNE jack at 1 V/oct is a
bass voice with DRIVE and RUST. A fifth voice would widen the panel by
another 12 HP for the sake of a second one.

**Shaos.** Still its own module, as the user said.

## What changes underneath

- `src/drum/Hearm.hpp` and `.cpp` (no Rack code): the voice gains its gate
  (held, let go, choked), an input sample, a neighbour's sample for FM, the
  filter and its envelope, and the three alternatives to RUST; the loop
  gives out its last number; the sequencer gains a length, a division and a
  playing step for each lane, and the nearest step for REC.
- `src/Hearm.cpp`: the new controls and jacks, the wider panel, the menus.
- New parameters and jacks go at the ends of their lists, so a saved patch
  finds its knobs where they were.
- The background print stands behind the voices' columns; it will need to
  be drawn across the wider panel or stand as it is with the columns moved.

Tests, in `test/test_hearm.cpp` and in Rack:

- with every new control where a new module has it, each voice's output is
  what it is now, sample for sample;
- HOLD: a voice sounds while its trigger is high and dies by DECAY after;
  a short trigger is a plain hit; the kick held is at TUNE's pitch;
- CHOKE: a voice is silent 5 ms after it, with no click and no new hit;
- IN: a sound patched in comes out shaped by the hit, and alone when the
  voice's own sound is left out;
- FM: at nothing, none; the sidebands are where the neighbour's pitch puts
  them; a silent neighbour bends nothing;
- FILTER at full leaves the sound alone; CLICK opens it by what it says and
  closes in the time it says;
- CHORUS, FLANGE and PHASE each at nothing leave the sound alone, and at
  full stay within the voice's level;
- RND holds the loop's last number and repeats with the loop;
- REC sets the nearest step and never plays a hit twice;
- lanes with lengths 3, 5 and 8 meet again after 120 steps; a division of
  four plays every fourth step;
- a patch saved by the released version opens and plays as it did;
- the cost of a voice with everything on.

## Limits to say plainly

- A wider Hearm in a patch saved before it grew will want room to its
  right. What Rack does with the modules standing there needs checking
  before this is released (see Open).
- HOLD does nothing for the sequencer's own steps.
- FM from a neighbour is one way round the ring only: each voice from the
  one on its left.
- CHORUS, FLANGE and PHASE are mono.
- REC only adds steps, and only to the eight steps of a pattern: it does
  not record how hard a hit was, or anything between steps.

## Open

Nothing. On 2026-12-26, shown these among everything outstanding, the user
said:

> Lets drop the remaining hearm stuff, happy with where that's at.

So the list below is dropped, and is kept only as a record of what was
considered. (The delay with a pitch shifter in its feedback is an idea for
a module of its own, not a change to Hearm, and stays on the list of module
ideas.) What is left is listening: every number here is a first value.

Dropped:


1. **By ear, all of it.** Every number is a first value: the choke's 5 ms,
   CLICK's 5 to 150 ms, CUTOFF's range and resonance, the three effects'
   rates and depths.
2. **FM's reach, again by ear.** Two cycles at full is a first value, as
   is the knob's square law. It could also choose its neighbour, and the
   snare's and hat's noise could be given something for it to bend.
3. **CUTOFF as a low-pass after the voice's own filter.** Or a band-pass;
   or, on the hat and snare, CLICK could work the filter they already have.
4. **Lane length and division in a menu.** They cannot be moved by a
   voltage there, and are seen only as the red text and the faint steps.
5. **REC only adds.** Whether it should also take steps off, and whether a
   hit's strength should be kept.
6. **The empty place** at the foot of each voice's fourth column.
7. **The send effect as its own module** (a delay with a pitch shifter in
   its feedback), and whether that is wanted soon.
