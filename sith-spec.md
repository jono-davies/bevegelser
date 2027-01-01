# Síð: spec

A module for the Raskeld Modular plugin: a sequencer that makes its
own tune from a scale or a chord, in which every move from one note to
another is made once, and once only, before it comes round.

The name is Old English for a journey, and also for a time or an
occasion, as in "once" (the gloss is from my memory and was not
checked in a dictionary). It is said "seeth". It was the user's choice
from three. Its subtitle is MELODY ROUND, also the user's choice. The
slug and the file names are `Sith`.

This one was not drafted first. It came from the list of ideas as "the
exhaustive melody". It was built as a rough trial on 2027-01-01, under
the placeholder name "Trial: exhaustive melody", so that the user
could hear it before anything was decided, because whether a tune that
spends every move once is a tune worth having could only be judged by
ear. The user heard it and said to take it further, answered the
questions below, and the module was finished the same day. So this
page was written after the build and describes what is there. Every
range is a first value.

## Decided

The user answered eight questions on 2027-01-01.

| Question | Answer |
|---|---|
| The name | **Síð** |
| The subtitle | MELODY ROUND (I had recommended EXHAUSTIVE MELODY) |
| A change of setting | Starts a new round at the next clock, with a menu choice to wait for the round's end |
| Home | A HOME knob: which of the notes is the root, so that the tune can lie under it as well as over |
| The gate | A GATE knob, from a tick to the whole step, and tied at the top |
| CV jacks | REACH only (I had recommended REACH, FIRST and PHRASE) |
| Every run of three | Kept as the trial had it: every move allowed, REACH not read |
| At the round's end | It goes round again, with a menu choice to stop and wait for RESET |

## The idea, and what is like it

Take k notes. There are k(k - 1) moves from one of them to another.
A tune that makes each once and ends where it began is a closed walk
that uses every arrow of a graph once: an Eulerian circuit. With a
note to itself counted as a move there are k squared, and the round is
a de Bruijn sequence of order two; every run of three notes once is
one of order three. There are a great many such rounds (972,000 for
five notes without repeats), so the module's work is choosing one by
rule, and choosing one that sounds like a tune.

What I found like it, in four searches on 2027-01-01, reading no
pages: shift-register sequencers, which loop a line and vary it but do
not exhaust anything; an article on building melodies from Eulerian
walks in code; and Tom Johnson's Chord Catalogue, a piece that plays
every chord there is in an octave. I found no module built on this
rule. That is four searches and not a survey, and it is not a claim
that there is none.

## What it is like to play

Said before the build, and borne out by the trial as far as numbers
can show (I cannot listen):

- It is a long line in key that never falls into a rut. That it has
  used every move is not heard as such.
- It has no home of its own. No note comes more often for being home.
  So the module gives home by other means: phrases that begin and end
  there, BREATH, the HOME trigger, and a round that ends by steps.
- With every move allowed it is leapy: a round of seven notes has as
  many sevenths as seconds. REACH is the cure, and 2 or 3 is where it
  sings.
- Round lengths seldom fit bars of four. As it comes, with BREATH, a
  round is 24 clocks, which does.

## The round

`sith::make(Plan, Round)` in `src/sith/Round.cpp`.

The notes stand in a line, lowest first, and a move's size is how many
places it goes. A move from a to b is allowed if its size is no more
than REACH, or if a is b and REPEATS is on. Every note then has as
many ways in as ways out, and all can be reached, so a round exists.

The walk starts at home and at each note takes the first unspent exit
in that note's order of preference. Three rules say which that is.

1. **Order.** Exits are ranked by how near their size is to FIRST, the
   smaller of two equally near going first, and then by WAY, up before
   down or the reverse.
2. **The kept exit.** Every note but home keeps one exit till all its
   others are spent: its step toward home. Following kept exits from
   any note leads home, which is the condition for a greedy walk to
   spend every exit before it is stuck. This is why every plan gives a
   whole round, and it is why rounds tend to end by steps toward home.
3. **Phrases.** A count is kept of notes since home. Below PHRASE, an
   exit that goes home is passed over if another can be had. At or past
   PHRASE, an exit that goes home is taken if there is one unspent and
   it is not the kept one. At PHRASE 0 neither is done.

The number of phrases is the number of ways into home and is not
PHRASE's to set: with home lowest and REACH at 2 there are two.

For runs of three, a node is a pair of notes and an exit is the third.
Every move is allowed (a limited reach cannot then be gone round
whole, so REACH is not read). The kept exit of each pair is found by
searching backward from the start through the pairs. The phrase rule
is not used.

Lengths: k(k - 1) with every move; for seven notes 12, 22, 30, 36, 40
and 42 as REACH goes from 1 to 6; k more with REPEATS; k(k - 1)
squared for runs of three, or k cubed with REPEATS, at most 1728.

## Controls

| Control | Range | As it comes |
|---|---|---|
| ROOT | C to B | C |
| SCALE | nine: major, minor, dorian, major and minor pentatonic, harmonic minor, whole tone, major seventh, minor seventh | major |
| NOTES | 2 to 12 | 7 |
| HOME | 1 to 12, held to NOTES | 1 |
| OCTAVE | -2 to 2 | 0 |
| REACH, and a jack (10 V is the whole knob) | 1 to 11, held to NOTES - 1 | 2 |
| FIRST | 1 to 11, held to NOTES - 1 | 1 |
| PHRASE | 0 to 16 | 6 |
| WAY | DOWN, UP | UP |
| REPEATS | NO, YES | NO |
| ONCE | MOVES, THREES | MOVES |
| BREATH | NO, YES | YES |
| GATE | 5% to 95% of a step, tied from 98% of the knob | half |
| RESET | button | |

Inputs: CLOCK, RESET, V/OCT (added to every note), NOTES (a polyphonic
cable of two or more pitches, up to twelve, put in order; the first
channel is home), REACH. Outputs: V/OCT (C4 at 0 V), GATE, HOME, END,
LEFT (10 V down toward 0 V through the round), LEAP (10 V for a move
from one end of the notes to the other).

Menu, saved with the patch: *A change starts a new round* (at the next
clock, or when the round playing ends) and *When the round ends* (it
goes round again, or it stops and waits for RESET).

How it plays:

- A plan is NOTES, HOME, REACH, FIRST, PHRASE, WAY, REPEATS and ONCE.
  A change of plan makes a new round. ROOT, SCALE, OCTAVE and the
  pitches on a cable are not part of the plan, so the round carries on
  over them; a cable makes a new round only when the number of its
  channels or the place of its first among them changes.
- BREATH: before a move into home, one clock passes with no gate.
- The gate's length is reckoned from the time between the last two
  clocks. Before there are two it is the clock's own pulse. Tied, it
  stays high until two steps' time has passed with no clock, and dips
  for 2 ms before a note at the same pitch as the last.
- END fires with the first note of the next round, or, stopping, on
  the clock after the last note.
- With the menu set to wait, a change at the round's end comes after
  the breath, if there is one.

## Screen

Left, a square of the moves: row the note left, lowest at the bottom,
column the note arrived at; not drawn if not allowed, dim if unspent,
lit if spent, red for the last; at THREES a square brightens as the
runs through it are spent; marks at the side and underneath for home.
Middle, the note sounding (its name, or its number with a cable), the
notes, the moves allowed, and the place in the round. Right, the round
as a line of notes, lit as far as played, the one sounding in red. In
the module browser the round as it comes is drawn.

## Panel

28 HP. `res/Sith.svg` is shapes only: the ground, a rule under the
title, and a bone plate under the six outputs. A row of eight knobs;
a row of four switches, GATE, REACH's jack and the RESET button; V/OCT
and NOTES; CLOCK and RESET beside the outputs.

## Engine and tests

`src/sith/Round.hpp/.cpp`, no Rack dependencies. `test/test_sith.cpp`:
621 checks. Every one of 54,200 plans gives every allowed move once
and once only, from home and round to it; lengths; REACH at 1 is the
scale up and down, the widest move is the reach, and the share of
steps falls as it widens; FIRST opens the round with a move of its
size; WAY; HOME anywhere, with one return by each way in; PHRASE
(at 6 the first phrase is six notes and none is a stub; at 0 a phrase
of 18 and stubs of two); REPEATS; every run of three once in 244
plans, to the longest round of 1728; figures out of bounds are held;
the same plan gives the same round; the scales, under the root as
over; the longest round is made in 0.03 ms.

In Rack, `make SELFTEST=1` writes `sith-selftest.log`: 26 checks. The
round as it comes is the engine's own, played in order with its rests
and HOME triggers; END, LEFT and LEAP; the gate half a step, a tick,
tied, and parted at a repeated note; every move counted from the
outputs; REACH's jack; REACH at 1; HOME at 4; a chord on a cable;
V/OCT; RESET by jack and button; a change at the next clock and, by
the menu, at the round's end; one round and stop; threes; the menu
saved; everything at its ends.

## Limits to say plainly

- I cannot listen. Every check is by counting.
- Every range is a first value.
- PHRASE shapes phrases but cannot add any: their number is fixed by
  REACH and HOME.
- With REACH at 1 there is only the scale.
- Runs of three always use every move, and are long.
- A round is made on the audio thread at the clock that needs it. The
  longest takes about 0.03 ms.

## Later

Not built and not asked for:

- CV for FIRST and PHRASE (offered; the user chose REACH alone).
- A limited reach for runs of three, by leaving out the runs that
  cannot be gone round.
- Rhythm exhausted as well as pitch: every pair of note lengths once.
- A second voice a set distance behind the first in the same round.
- More scales, or a scale from a cable held while the cable changes.
- A choice of which round by a knob, beyond FIRST and WAY.

## Open

- Whether the Old English gloss is right.
- Whether the tune wants more of a home than it has.
