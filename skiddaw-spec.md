# Skiddaw: spec

A module for the Raskeld Modular plugin: a voice that is a whole set of
musical stones, after the stones of Skiddaw in Keswick Museum. Sixty-one
slabs of rock on a frame, each with a note, and each its own stone: its
own overtones, its own length of ring, and here and there a dull one.
They are struck by mallets, they ring on until they die, and a hand can
be laid on them.

It is named for the fell the stones came from, which was the user's
choice. Its subtitle is MUSICAL STONES.

The questions the draft ended with were put to the user and answered
(see **Decided**), and the module is built: see **As built**, which
says where it differs from the rest of this page. The rest is the draft
as it stood after the answers. Every figure is a first value, and
most of them are reckoned by me from the physics of a bar and not taken
from a measurement of any stone: **Where the figures come from** says
which is which.

## Decided

The user answered the draft's ten questions on 2026-12-31. Nine answers
were the one I had recommended; the name was not.

| Question | Answer |
|---|---|
| The name | **Skiddaw** (I had recommended Stán, Old English for stone) |
| The subtitle | MUSICAL STONES |
| Where the set lies | C3 to C8 as it comes, with TUNE to move it |
| Chance | A set is the same every time; eight to choose from in the menu |
| The rocks | All four: hornfels, limestone, granite, slate |
| Dampers | Stones ring on; a switch and a jack to damp |
| The roll | In the module: a ROLL gate and a pace knob |
| Polyphonic cables | Taken, up to sixteen channels |
| DULL's trigger | Kept |
| Measuring | Build from the reckoned figures; measure if recordings turn up, with leave asked for each download |

## Where it comes from

The user picked the Skiddaw stones from the list of British instruments
on 2026-12-31 ("I like the idea of the skiddaw stones") and then said
"Draft it", to the direction I had recommended: the set, the stone and
the players as one voice.

What was found, by searches and four pages read:

- Peter Crosthwaite made a set of 16 stones in 1785. Joseph Richardson,
  a stonemason of Keswick, spent thirteen years from 1827 on a larger
  one, finished in 1840. Both are in Keswick Museum.
- Richardson's has 35 stones on a main row and 25 on a row above, laid
  out as a piano's white and black notes are. (One page says 61 stones.)
- The stones are hornfels from Sinen Gill, in the ring of baked rock
  round the Skiddaw granite. The longest is 1.03 m by 8 cm, the shortest
  18.5 cm by 6 cm, and all are 2.5 to 3 cm thick.
- One page says the set covers eight octaves and another at least five.
- They were tuned by chipping. Of a like instrument it is said that
  chipping the ends raised the note and taking stone from the middle
  lowered it, and that once tuned it never goes out of tune.
- Hornfels rings longer than slate. A stone with a crack, or with open
  pores, does not ring.
- The tone is uneven: one account has some stones ringing like a wooden
  xylophone and others giving a thunk like a bottle struck with a stick.
- Richardson's sons toured it as the Rock, Bell and Steel Band, with
  steel bars, Swiss bells and percussion added.
- A later instrument made at Leeds used four rocks of Cumbria:
  hornfels, green slate, limestone and Shap blue granite.

Not found: any measured spectrum, overtone or ring time of these
stones; what they rest on; what they were struck with; how many played
at once.

## What makes it its own

A plain bar struck in the open is a well-known sound, and there are
modules that make it. What they make is one ideal bar, moved up and
down the keyboard. The stones are not that, in four ways, and the
module is built on the four:

1. **Each note is a different object.** A found slab is not a sawn bar.
   Its overtones sit where its shape puts them, so the second stone
   along is not the first stone a semitone higher.
2. **The set changes along its length by physics.** Every stone is the
   same thickness, so the low ones are long and thin and the high ones
   short and stubby. That alone moves the overtones against the note
   from one end of the frame to the other (see **The stone**).
3. **Nothing stops a stone.** There are no dampers. A tune leaves every
   stone it has touched ringing, the low ones for seconds.
4. **Some stones are poor.** A set made of what the fell gave has dull
   notes in it, and a tune that crosses one has a hole in it at that
   place every time.

## The set

Sixty-one stones, a semitone apart, five octaves from C to C. As it
comes the lowest is C3 and the highest C8, which is where Richardson's
lie by my reckoning from their sizes (see **Where the figures come
from**). 0 V at V/OCT is C4, as elsewhere in the plugin. A note outside
the set is played on the stone of the same name nearest to it.

**TUNE** moves the whole set, two octaves either way, and it does so by
making the stones larger or smaller: turned down, the frame is of
longer slabs, which ring longer as well as lower. A fine tune of a
semitone either way is in the menu.

**FOUND** is how the set was come by. At nothing every stone is sawn
true and chosen: sixty-one alike, even from end to end. Turned up, they
are more and more as the fell left them:

- each stone's overtones move off where a true bar's would be, up to a
  quarter either way at the top of the knob;
- each stone's note is a little out, up to 35 cents;
- each rings for a longer or a shorter time than its neighbours, up to
  half as long or twice;
- from the middle of the knob upward some stones are dull: one in
  twelve at the middle, one in four at the top. A dull stone has a
  hairline crack. It gives its note for a moment and dies in a tenth of
  the time, with a rattle in it when it is struck hard.

**Which set** it is, is in the menu: eight sets, each a different
fell's worth. A set is the same every time: the same stones are dull,
and the same one is sharp.

**ROCK** is a switch of four, after the Leeds instrument:

| ROCK | Rings | Character |
|---|---|---|
| HORNFELS | longest | bright, clear, the stones of Skiddaw |
| LIMESTONE | long | softer at the top, a rounder note |
| GRANITE | shorter | hard and bright at the stroke, soon gone |
| SLATE | shortest | thin slabs, a clack with a note in it |

The rock sets how long a stone rings, how fast sound travels in it
(and so, for a given note, how long the stone must be), and how thick
the slabs are: slate cleaves thin, and thin slabs are longer for their
note and thinner in tone.

## The stone

Each stone is a handful of ringing modes, each a pitch that dies away
at its own pace. There are two families.

**Bending.** A true bar free at both ends rings at 1, 2.76, 5.40, 8.93
and 13.3 times its note, which is not a chord of anything: the second
is an octave and a sharp fourth above the first. The stones are not
carved underneath to pull these into tune, as a marimba's bars are.
Short stubby bars bend less freely than long thin ones, and their upper
modes come lower than those figures: by my reckoning the highest
stones' second mode is nearer 2.3 than 2.76.

**Twisting.** A slab also twists along its length, and it is heard when
the stone is struck off its middle line. A bar's bending note goes as
one over its length squared, and its twisting note as one over its
length, so the two do not keep step along the frame. By my reckoning
the twist is six and a half times the note on the longest stone, four
times on a stone of 60 cm, two and a half on one of 35 cm, and under
one and a half on the shortest. So the low stones have a high bright
ring over them and the top stones have a second pitch close to the
note, a clang.

**CHIP** is how the set was tuned. A stone lowered to its note by
taking stone from its middle has its overtones left high above the
note; a stone raised by chipping its ends has them left low. Fully to
the left every stone was cut from the middle until its second mode is
two octaves above the note, 4 times, which is the sweet tuning of a
marimba. Fully to the right every stone was chipped at the ends and
its second mode is only 2.2 times. In the middle the stones are as a
plain bar. FOUND's scatter is added to this.

**RING** is how long the stones ring, from a tenth of what the rock
gives to three times it. A mode's ring is shorter the higher it is, so
the low stones ring longest and every stone's overtones die before its
note. As it comes a hornfels stone at C3 rings for about nine seconds
and one at C8 for a third of a second.

**REST** is what the stones lie on. At nothing they lie on ropes under
the two places where a bar's first mode does not move, and lose almost
nothing. Turned up they lie flat on a bench: the note is damped most,
the ring is short, and at the top a hard stroke makes the stone chatter
against the wood.

## The stroke

A stroke is a short push, and what it leaves ringing depends on what
struck and where.

**HARD** is the mallet's head, from felt to wood to a steel hammer.
Felt stays on the stone for three thousandths of a second and wakes
only the note; steel is off it in a fifth of one thousandth and wakes
every mode the stone has. A harder stroke is also a shorter one, so
velocity brightens. The head itself is heard: a soft thud for felt, a
tick for steel.

**WHERE** is the place along the stone, from its middle to its end. The
middle gives the note strongest and none of the second mode. A fifth of
the way in from the end is the place where the note itself does not
move: struck there the stone gives almost no note and all overtone. The
end gives everything.

**EDGE** is how far from the middle line, from on it to at the stone's
edge, and it is how much of the twist is heard.

**VEL** is how hard, 0 to 10 V. With no cable every stroke is at 7 V.
Velocity changes loudness over a wide span, and tone as above.

## The players

**GATE** strikes the stone that V/OCT names, at each rise. V/OCT, GATE
and VEL each take a polyphonic cable of up to sixteen channels, a
mallet to each; with one channel at V/OCT every gate strikes that
stone's note.

**Stones ring on.** A gate's length means nothing as it comes: there
are no dampers. A stone struck again while it rings is added to, as a
real one is, and may come out louder or softer than the stroke by
where in its swing the mallet met it.

**LET RING / DAMP** is a switch. At DAMP a stone is stopped when its
gate falls, as by the player's other hand, and the module plays as a
damped keyboard does.

**DAMP** is also a gate jack: while it is high a hand is laid over the
whole frame and everything dies in a few hundredths of a second.
Strokes made while it is high are heard as dead knocks.

**ROLL** is a gate jack and a knob. While the gate is high the stone
at V/OCT is rolled with two mallets, hand to hand, at the knob's pace,
6 to 24 strokes a second, which is how a player holds a note on a thing
that only dies away. The two hands are not alike: the second is a
little softer and a little late, by rule and the same each time. The
pace follows VEL as well: a louder roll is a faster one.

**How many ring at once.** All sixty-one can. To keep the cost down a
stone is dropped when it has died to nothing, and above thirty-two
ringing the quietest is let go.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| V/OCT | Which stone. Polyphonic |
| GATE | A stroke at each rise. Polyphonic |
| VEL | How hard, 0 to 10 V. Polyphonic |
| ROLL | A gate: roll the stone at V/OCT while high |
| DAMP | A gate: a hand on the whole frame while high |
| HARD, WHERE, CHIP, RING | A voltage for each of those knobs, 10 V the whole knob |
| LEFT, RIGHT | The frame in stereo: low stones at the left, high at the right, as they lie. With no cable at RIGHT, LEFT is the two together |
| ENV | How loud the whole frame is, 0 to 10 V |
| DULL | A trigger each time a dull stone is struck |

DULL is the hole in the tune as a rhythm: a sequence that crosses the
dull stones fires it at the same notes every time round, and it moves
when the tune is transposed.

## Controls

| Control | What it does | As it comes |
|---|---|---|
| TUNE | The whole set, two octaves either way, by the stones' size | C3 to C8 |
| FOUND | Sawn and chosen, to as the fell left them | a third |
| ROCK | HORNFELS, LIMESTONE, GRANITE, SLATE | HORNFELS |
| CHIP | Tuned from the middle (sweet), to from the ends (clangorous) | as a plain bar |
| RING | A tenth to three times the rock's ring | the rock's |
| REST | On ropes, to flat on a bench | on ropes |
| HARD | Felt, to wood, to steel | wood |
| WHERE | The middle of the stone to its end | a third of the way out |
| EDGE | On the middle line to the edge | a little off it |
| ROLL | The roll's pace, 6 to 24 a second | 12 |
| WIDTH | One point to the whole frame's width | most of it |
| LEVEL | The whole frame | |
| LET RING / DAMP | Whether a gate's fall stops its stone | LET RING |
| *Which set* (menu) | One of eight | the first |
| *Fine tune* (menu) | A semitone either way | none |

## Screen

The frame, seen from the player's side: two rows of stones, the
naturals below and the sharps above, drawn to their lengths, long at
the left. A stone lights when it is struck and fades as its ring dies,
so the screen shows what is still sounding. Dull stones are drawn
hollow. Under the frame, in words: the rock, the note last struck and
that stone's length in centimetres, and how many stones are ringing.

## Panel

About 28 HP, in the plugin's manner: dark, bone lettering, a bone
plate under the outputs, a red line. The screen across the top; the
set's knobs (TUNE, FOUND, CHIP, RING, REST) in a row under it with
ROCK's switch; the stroke's (HARD, WHERE, EDGE) and ROLL under those;
the jacks at the foot. The panel picture is the user's to choose.

## Where the figures come from

**Read, from the pages above:** the count and layout of the stones;
their lengths, widths and thickness; the rock; that the ends raise and
the middle lowers; that hornfels outrings slate; that cracks and pores
kill a stone; that the tone is uneven; the four rocks of the Leeds
instrument. And from lecture notes on bars: a free bar's modes at 1,
2.76, 5.40 and 8.93.

**Reckoned by me, to be checked:**

- *The set's pitch.* A free bar's note is 1.028 times its thickness
  over its length squared, times the speed of sound along it. With a
  thickness of 2.75 cm and a speed I have assumed of 5200 m/s, the
  longest stone comes to about 139 Hz and the shortest to about 4300 Hz:
  near C#3 to C#8, five octaves less a hair. Sixty stones a semitone
  apart is also five octaves. So I take the set as five octaves and not
  eight. The speed of sound in hornfels is my assumption, not a figure
  I have read, and the whole set moves with it.
- *The twist's place*, by the usual formula for a bar of rectangular
  section, with a shear speed I have assumed of 3200 m/s.
- *The stubby stones' flattened overtones*, which is known of thick
  bars in general; the amount is mine.
- *Ring times.* Taken as 2.2 times a quality figure over the pitch,
  with quality figures that are guesses in the right order and nothing
  more: hornfels 600, limestone 350, granite 250, slate 180.
- *Everything FOUND does*: how far overtones, notes and rings scatter,
  and how many stones are dull.
- *The mallet's times on the stone*, and what a crack sounds like.

**From memory, not found in what was read:** that such stones were
laid on ropes of straw.

If recordings of the stones can be had, a stone's overtones and ring
can be measured from them as the birds' figures were, and the reckoned
figures set against them. That needs the user's leave for each
download, and none has been asked for.

## What was looked at

By a few searches: Audible Instruments' Modal Synthesizer makes bars
among other ringing things, and VCV Pluck lists a struck quartz. No
module for a set of stones was found. That is not to say none exists.

In this plugin Resonans rings what is put into it and Wrixl is filters
that can be struck. Skiddaw takes no sound in, and is not to grow an
input: it is the frame of stones and nothing else.

Its own: each note a different stone; the set changing along its
length by its sizes; the dull stones and DULL's trigger; the tuning by
chipping as a knob; the roll; the hand on the frame.

## Engine and tests

In `src/skiddaw/`, with no Rack in it, tested as the others are:

- A set built from its number and FOUND is the same twice, and two
  sets differ.
- At FOUND nothing, every stone's modes are at the true bar's ratios
  (with the stubby stones' correction) and its note within a cent.
- Each stone's note within FOUND's cents of its name, across TUNE.
- The twist's ratio falling from the low end to the high end.
- CHIP at the left putting the second mode at 4 times the note; at the
  right at 2.2.
- A mode's ring within a tenth of its reckoned time, at 44.1 and
  96 kHz; low stones outringing high; hornfels outringing slate.
- Struck at the middle, no second mode; struck at the still place, no
  note; EDGE at nothing, no twist.
- Felt darker than steel by a wide margin; a harder stroke brighter.
- A dull stone a tenth as long, and DULL firing on it and on no other.
- Stones ringing on after the gate; DAMP's switch stopping one; the
  DAMP jack stopping all; a stroke under the hand a dead knock.
- A roll's strokes at the knob's pace, the two hands unlike, the same
  each time.
- Sixty-one struck at once: no more than thirty-two ringing, the
  output inside its level, and the cost counted.
- In Rack: polyphonic cables; the screen; the patch keeping the set.

## Limits to say plainly

- It is made in code, and it is a likeness reckoned from sizes and
  physics. It is not the Keswick stones sampled, and it will not match
  a recording of them stone for stone.
- No measurement of the stones' sound was found. If one turns up, the
  reckoned figures may prove wrong and would be changed.
- A real set is one set. Eight sets and four rocks are the module's
  own.
- I cannot listen. Every range is a first value.

## Later, not in this draft

- The rest of Richardson's band: steel bars and bells on the same
  frame.
- Stones that hum when their neighbours are struck.
- The weak bottom of a low stone in the open air, and a room.
- A stone that cracks while it is played.
- An expander with a trigger for each octave or each row.
- Crosthwaite's sixteen as a set of its own.

## Open

The ten questions are answered (see **Decided**). Left after the build:

- **The reckoned figures** want checking against a measurement if one
  can be had: above all the speed of sound in hornfels, which places
  the whole set, and the ring times.
- **By ear, all of it.** I cannot listen.

## As built

Built on 2026-12-31 as drafted, with these differences and details.

**Where it is.** The module is `Skiddaw` in `src/Skiddaw.cpp`. Its
engine is `src/skiddaw/Stones.hpp` and `.cpp`; its unit tests are
`test/test_skiddaw.cpp`. The panel is 28 HP.

**Corrections to the draft.**

- *Slate.* The draft said thin slabs are longer for their note. They
  are shorter: a bar's note goes as its thickness over its length
  squared, so a thinner slab must be shorter to keep its note. Slate at
  C3 is 73 cm against hornfels's 106 cm.
- *The stubby stones.* The draft put the highest stones' second mode
  "nearer 2.3 than 2.76". As reckoned it is 2.46 in hornfels at C8, and
  2.34 in granite, whose slabs are thickest.
- *WHERE* as it comes is a fifth of the way out from the middle, not a
  third. At a third the second mode is louder than the note.
- *The middle of the stone.* The draft said the middle gives the note
  strongest. The end gives more of everything; the middle gives the
  note with none of the second or fourth mode.
- *ROCK* is a knob of four places, since Rack has no switch of four.

**Added to the draft.**

- *The mallet and the stone's size.* With one contact time for the
  whole frame the top stones were all but silent: by the numbers C7
  peaked at 0.16 V against C4's 3 V, since the head stayed on longer
  than the stone's swing. Now the contact time is the knob's at C4 and
  goes as the stone's pitch to the power -0.6, between a fifth and
  three times: a small stone throws the head back sooner. That law is
  mine.
- *A gate already high* when its cable goes in is not a stroke.
- *The switch* is labelled GATES, with RING and DAMP, so that it is not
  confused with DAMP's jack under it.

**The set.** A stone's numbers come from a hash of its set, its place
and what is asked, so they are the same every time and FOUND only
scales them. Which stones are dull is by rank within the set: at FOUND
one half the five lowest in rank are dull, at the top fifteen, and a
stone dull at one setting is dull at every higher one.

**The stone**, as reckoned:

- *Size.* Length from 1.028 times thickness times the speed of sound
  over the note, then shortened for the stubby stones' loss. Width from
  8 cm at the bottom to 6 cm at the top. TUNE scales every dimension
  alike.
- *Bending.* A plain bar's 1, 2.7565, 5.4039, 8.9330, 13.3443, each
  times 1 over the root of (1 + (beta t / L) squared over 3), which is
  the usual allowance for shear and the turning of the bar's sections.
- *Twisting.* The first at the shear speed times the root of
  (12 b t squared over (w squared + t squared)) over twice the length,
  with b = (1 - 0.63 t / w) / 3; the second at twice that.
- *CHIP* moves the second mode toward 4 or 2.2 and the higher ones by
  0.75, 0.55 and 0.4 of the same interval.
- *How much of each mode* a stone gives: 1, 0.7, 0.5, 0.35, 0.25 for
  the bending and 0.6, 0.3 for the twisting, tilted by the rock.
- *Ring.* 2.2 times the quality figure over the pitch, with the quality
  figure falling as 1 over (1 + pitch / 8 kHz), and no ring over 40 s.

| Rock | Speed | Shear | Quality | Thick | Rings at C3, C4, C8 |
|---|---|---|---|---|---|
| Hornfels | 5200 m/s | 3200 | 600 | 2.75 cm | 9.9 s, 4.9 s, 0.21 s |
| Limestone | 4700 | 2900 | 350 | 3 cm | 5.8 s, 2.9 s, 0.12 s |
| Granite | 4300 | 2650 | 250 | 3.5 cm | 4.1 s, 2.0 s, 0.09 s |
| Slate | 5600 | 3450 | 180 | 1.2 cm | 3.0 s, 1.5 s, 0.06 s |

Every figure in that table is my assumption.

| Hornfels | Long | Second, third mode | Twist |
|---|---|---|---|
| C3 | 106 cm | 2.74, 5.35 | 6.65 |
| C4 | 75 cm | 2.73, 5.29 | 4.89 |
| C5 | 53 cm | 2.71, 5.18 | 3.61 |
| C6 | 37 cm | 2.67, 4.99 | 2.67 |
| C7 | 26 cm | 2.59, 4.67 | 1.98 |
| C8 | 18 cm | 2.46, 4.20 | 1.49 |

**The stroke.** A half sine of force, its whole push the same whatever
its length; each mode is a turning pair of numbers that the push is
added to, so a stone struck again is added to with its swing or against
it. The push goes as 0.03 + 0.97 times velocity to the power 1.7. Where
it is struck weights each bending mode by a free bar's shape there, and
the twists by EDGE times the cosine of their own shapes. The head's own
sound is the push itself, a little of it.

**A crack, and the bench.** When the note's swing passes a mark the
note is checked by a tenth and the third and fourth modes are jarred.
The mark is low for a dull stone and falls as REST passes seven
tenths.

**Stopping.** The hand takes everything to 40 ms; a gate's fall with
GATES at DAMP takes its stone to 60 ms; a stone let go because too many
ring takes 30 ms. A stone is no longer reckoned once it is 94 dB down.

**Levels.** By the numbers, at the knobs as they come: one stroke at
7 V on C4 peaks at 4.5 V and a full one at 9.1 V; C3 at 7 V, 5.7 V; C6
and C7, 3.0 V; a chord of four, 10.4 V; steel at full, 11.3 V. LEVEL is
(knob / 0.7) squared. Past 8 V the sum is bent in, to 12 V at most.

**Checks.** 91 unit checks of the engine; in Rack, 26 checks of the
module. Thirty-two stones ringing with a stroke every twentieth of a
second cost 0.8 per cent of a processor on this machine.

**Not done.** Nothing of the stones' sound has been measured. The roll
and DAMP's jack read only the first channel of V/OCT and VEL. I cannot
listen: every check above is by numbers.
