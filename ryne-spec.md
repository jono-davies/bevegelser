# Ryne: spec

A module for the Raskeld Modular plugin: a sequencer of rhythm and
pitch made from one shift-register loop, and four voices that each
listen to that loop at their own pace. Because of what such a loop is,
a voice listening at half the pace plays the same line at half speed,
and a voice listening at a third of the pace plays a shorter line that
is kin to it. One loop gives a canon. Nothing in it is left to chance.

*Ryne* is Old English for a running, a course, the round a thing
travels. That is from my memory of the dictionary; I have not opened
its entry. Its subtitle is CANON REGISTER.

The questions the draft ended with were put to the user and answered
(see **Decided**), and the module is built: see **As built**, which
says where it differs from the rest of this page. The rest is the
draft as it stood.

## Decided

The user answered the draft's nine questions on 2026-12-28. Each
answer was the one I had recommended.

| Question | Answer |
|---|---|
| The name | Ryne |
| The subtitle | CANON REGISTER |
| The lengths | The six where the canon is exact: 7, 15, 31, 63, 127, 255. Loops that fit bars stay on the Later list |
| How many voices | Four |
| Notes | Eight notes from ROOT and SCALE, or a polyphonic cable at NOTES |
| DENSITY | A knob for each voice |
| Each voice's pitch | An OCT switch: down, as it is, up |
| The clock | A CLOCK jack only |
| The exhaustive melody | A module of its own, later; not in Ryne |

## Where it comes from

The user asked (2026-12-22) to remember a shift-register random source
after the SHAOS section of the SOMA Pulsar-23 as a possible module,
and (2026-12-28) to research it for "unique opportunities or gaps we
can fill". The research found the plain thing well served already, in
hardware and in VCV (see **What was looked at**). What it turned up is
in the arithmetic of the loop itself, and this draft is built on that.
The user said "Draft it".

## The arithmetic

A shift register of n bits with the right feedback goes through every
state but one before it comes round: a loop of 7, 15, 31, 63, 127 or
255 steps for 3 to 8 bits. Write the loop as a line of ones and
noughts, and start it at the right place. Then:

- **Read every second step and it is the same line.** Every fourth,
  every eighth, the same again.
- **Read every third step** (or seventh, or ninth) and, where that
  number divides the length, it is a shorter loop: from 63, loops of
  21, 9 and 7. From 255, loops of 85, 51 and 17. From 15, loops of 5
  and 3.
- **Read at any other pace** and it is another full loop of the same
  length, and for some paces the same loop backwards.
- **Where the line and a late copy of itself differ** is the line
  again, later still.

I checked each of these by script for every length, not from a source.
The first is a known property of these sequences (see **What was
looked at**).

What follows for music: let a second voice listen to the first only on
every second clock, and hold what it hears. It plays the first voice's
own line at half speed. And since it took each of its notes from the
first voice at that moment, the two agree every time the slow one
moves. That is a canon in which the voices lock.

## What it does

**The loop.** **LENGTH** is 7, 15, 31, 63, 127 or 255 steps. **FORM**
chooses which loop of that length: there are 2 of 7 and of 15, 6 of 31
and of 63, 18 of 127 and 16 of 255. **START** is the place in the loop
that RESET goes to. A clock at **CLOCK** moves it on a step; a gate at
**BACK** makes each clock a step backwards while it is high, and the
loop retraces itself exactly.

**Hits and notes.** At each place in the loop there is a hit or there
is not, and there is a note. Both are made from the loop and its kin
at that place, so both keep the arithmetic: read at half the pace, the
rhythm is the same rhythm and the melody the same melody.

- The note is one of eight, from three bits: the loop's own and those
  of two of its kin. The eight are the notes of **SCALE** from
  **ROOT**, or the channels of a polyphonic cable at **NOTES**. A loop
  of 7 has only three different notes in it and a loop of 15 four;
  from 31 up there are seven or eight.
- The hit is thinned by each voice's **DENSITY**, in eighths. At half
  it is the loop itself, a hit on about every other step. Below that,
  hits are taken away by the kin, down to about one step in eight;
  above it they are added, up to every step. Each thinner rhythm is
  inside the fuller one: turning DENSITY down removes hits and moves
  none.

**The four voices.** The first reads the loop. Each of the others
listens to that reading every so many clocks and holds what it hears.

- **DIVIDE**, 1 to 16, is how many clocks a voice holds each step.
- **LAG**, 0 to 16, makes it listen to what was played that many of
  its own steps ago: a round.
- **DENSITY** as above.
- **OCT** puts the voice an octave down, as it is, or an octave up.

What DIVIDE makes of a voice depends on LENGTH, and the screen says
which it is:

| LENGTH | The same line, slower | A shorter kin | Another loop of that length | The loop backwards |
|---|---|---|---|---|
| 7 | 2, 4, 8, 9, 11, 15, 16 | none | none | 3, 5, 6, 10, 12, 13 |
| 15 | 2, 4, 8, 16 | 3, 6, 9, 12 (a loop of 5); 5, 10 (of 3) | none | 7, 11, 13, 14 |
| 31 | 2, 4, 8, 16 | none | 3, 5, 6, 7, 9 to 14 | 15 |
| 63 | 2, 4, 8, 16 | 3, 6, 12, 15 (of 21); 7, 14 (of 9); 9 (of 7) | 5, 10, 11, 13 | none to 16 |
| 127 | 2, 4, 8, 16 | none | all the rest | none to 16 |
| 255 | 2, 4, 8, 16 | 3, 6, 9, 12 (of 85); 5, 10 (of 51); 15 (of 17) | 7, 11, 13, 14 | none to 16 |

A DIVIDE equal to the length, or a multiple of it, holds one note. A
voice whose DIVIDE divides the length comes round with the loop: at
63, a voice at 3 plays 21 steps of three clocks, 63 clocks in all. A
voice whose DIVIDE does not takes that many loops to come round: at
63, the voice at 2 takes 126 clocks.

As it comes: LENGTH 63; the first voice at DIVIDE 1 and an octave up,
the second at 2, the third at 4 and an octave down, and the fourth at
3, a loop of 21. DENSITY at half on all four.

**What else comes out.** **END** gives a trigger when the loop comes
round. **MEET** is high on a clock where all four voices hit together.
**DIFFER** is high on a clock where the first two voices disagree: one
hits and the other does not. With the second voice at DIVIDE 1 and a
LAG, and DENSITY at half on both, DIFFER is a third voice of the same
round.

## What goes in and what comes out

In: CLOCK, RESET, BACK (a gate), V/OCT (added to ROOT), NOTES (a
polyphonic cable, up to eight notes), and a jack each for LENGTH, FORM
and START.

Out: for each voice GATE and PITCH; END, MEET, DIFFER.

## Controls

| Control | What it does | First value |
|---|---|---|
| LENGTH, and its jack | 7, 15, 31, 63, 127 or 255 steps | 63 |
| FORM, and its jack | Which loop of that length | the first |
| START, and its jack | The place RESET goes to; a voltage at the jack moves the place as it plays | 0 |
| ROOT, and V/OCT | The lowest of the eight notes | C3 |
| SCALE | The eight notes: the plugin's scales, or eight even steps of voltage | minor pentatonic |
| DIVIDE, four | Clocks to a step, 1 to 16 | 1, 2, 4, 3 |
| LAG, four | Steps behind, 0 to 16 | 0 |
| DENSITY, four | Hits, in eighths | half |
| OCT, four | Down, as it is, up | up, as it is, down, as it is |
| RESET button | Back to START | |

Menu: the length of a gate (a trigger of 1 ms, half the step, or the
whole step so that hits in a row run together); as it comes, half the
step.

## Screen

Four rows, one for each voice, time running left to right with a line
at now. Each step is a block as long as the voice holds it, lit where
it is a hit and standing as high as its note. So the half-speed voice
is seen under the first as the same shape at twice the width, and
their blocks begin together. Beside each row, what the voice is: "the
loop at half speed", "a loop of 21", "another loop of 63", "the loop
backwards", "one note held". At the side: the length, the form, the
place in the loop, the root.

## Panel

About 30 HP. The screen across the top. On the left the loop: LENGTH,
FORM, START with their jacks, ROOT with V/OCT, SCALE with NOTES, and
CLOCK, RESET and BACK. On the right four rows, one a voice: DIVIDE,
LAG, DENSITY, OCT, and on a bone plate GATE and PITCH. END, MEET and
DIFFER on the plate beneath.

## What is its own, and what was looked at

**Looked at**, by searches of retailer, review and forum pages. No
maker's manual was opened; SOMA's text is as a search showed it.

- Registers that loop with a chance of change: the Music Thing
  Modular Turing Machine and its clones
  ([Sound On Sound](https://www.soundonsound.com/reviews/music-thing-modular-turing-machine-mkii),
  [Perfect Circuit](https://www.perfectcircuit.com/signal/learning-synthesis-random-3)).
- Registers bent by oscillators: Rob Hordijk's Rungler, in the
  Benjolin ([sdiy.info](https://sdiy.info/wiki/Rob_Hordijk_Rungler?oldid=8468),
  [Perfect Circuit](https://www.perfectcircuit.com/signal/rob-hordijk-benjolin)).
- The Klee sequencer, whose register holds several steps at once
  ([Cycling '74](https://cycling74.com/articles/softwarehardware-overview-let-us-praise-the-klee-sequencer));
  the Harvestman Zorlon Cannon, eight registers as noise and gates
  ([manual, by search](https://www.analoguehaven.com/the-harvestman/model-1986-mark-ii/manual.pdf));
  the Schlappi Nibbler
  ([Sound On Sound](https://www.soundonsound.com/reviews/schlappi-engineering-nibbler));
  Nonlinearcircuits' Cellular Automata
  ([ModularGrid](https://modulargrid.net/e/nonlinearcircuits-cellular-automata));
  analog shift registers for canons
  ([Perfect Circuit](https://perfectcircuit.com/signal/analog-shift-registers)).
- SOMA's SHAOS: a clock, a register with feedback and a sample and
  hold; loops of 63, 16 or 217 steps; outputs of 1, 2 and 3 bits, each
  offset from the others; a data post in the 16 mode; an unrelated
  clock at its sample and hold lengthens the sequence
  ([SOMA's manual, by search](https://pulsar23manual.somasynths.com/)).
- In VCV: Turing Machine ports and clones
  ([Sixtopus](https://apreslebip.github.io/Sixtopus/manual),
  [SickoCV](https://github.com/sickozell/SickoCV)); LFSR16
  ([VCV Library](https://library.vcvrack.com/TyrannosaurusRu/LFSR16));
  Cella's Cognitive Shift
  ([its thread](https://community.vcvrack.com/t/cella-announcements-thread-latest-version-2-9-0/22656?page=2));
  Venom's Benjolin modules
  ([VCV Library](https://library.vcvrack.com/VenomChaosBoxes/VenjolinPlus));
  Qwelk's automata; Count Modula's registers.
- The arithmetic: that reading such a sequence at a pace that is a
  power of two leaves it unchanged is in the literature
  ([arXiv 1612.07928](https://arxiv.org/pdf/1612.07928), by search).
  The rest I checked by script.
- From memory and not looked up: melodies that hold themselves at a
  slower pace are an idea with a history in written music (Tom
  Johnson's self-similar melodies, Per Nørgård's infinity series). One
  search for a module built on them found none.

**What can be patched already.** A register module, a clock divider
and a sample and hold will give the half-speed line and the shorter
kin today, in hardware or in VCV. Anyone with SHAOS and a divided
clock at its sample and hold has them without being told.

**What would be this module's own.**

- It is built around that property: loops chosen so that it holds
  exactly, started at the place where it holds, with the reckoning of
  what each voice is shown.
- Notes and thinned rhythms that keep the property. A register's
  usual voltage, made from neighbouring bits, does not: at half pace
  it is a different melody. Here the note and the density are made
  from the loop's kin at the same place, so they do.
- Four voices with LAG, OCT and DENSITY, and MEET and DIFFER.
- Nothing by chance. The same loop every time.

It is not the only or the first shift-register module, and a few
searches cannot show that nobody has built on this property.

## Engine and tests

`src/ryne/` with no Rack code, `test/test_ryne.cpp`.

The loops are made once, when the module is made: for each length a
register is run with a feedback that gives the full loop, the place is
found from which reading every second step is reading every step, and
the paces that give its kin are sorted into families. From there the
engine is a count of clocks and lookups. FORM chooses the pace at
which the first loop is read to give another of full length.

Tests, by numbers:

- each length's loop goes through every state but one, and every run
  of n steps in it comes once;
- from its starting place, every second step is every step, for every
  length and every form; the same for the note and for the hit at
  every density;
- the forms of a length are all different, and there are 2, 2, 6, 6,
  18 and 16;
- the table above: for every length and every DIVIDE to 16, the voice
  is what the table says, with the period it says;
- a voice at DIVIDE 2 or 4 is the first voice's line at that fraction
  of the speed, from any START, and agrees with the first voice on
  every clock where it moves;
- LAG delays a voice by that many of its own steps;
- each thinner density is inside the fuller;
- BACK retraces: forwards so many clocks and back as many returns to
  the same place with the same outputs on the way;
- RESET, START and its jack; END once a loop; MEET and DIFFER against
  the voices; DIFFER of a lagged pair is the line again;
- pitches against ROOT, V/OCT, SCALE and a cable of notes; OCT;
- whatever comes in, every output is a number within its limit; cost.

## Limits to say plainly

- **The lengths are odd.** 7, 15, 31, 63, 127, 255: none fits a bar
  of four. Against a 16-step pattern a 63-step loop slips a step each
  time round. RESET from a bar clock cuts it to fit, at the cost of
  the loop's end.
- **The loops are what they are.** There is no writing your own
  pattern into them, and no chance. The choice is LENGTH, FORM and
  START: 50 loops in all.
- **A slower voice that is the same line takes longer to come
  round**, 126 clocks at half speed on 63.
- **Short loops have few notes**: three in a loop of 7, four in 15.
  DENSITY has fewer real settings on them too, and at its lowest a
  loop of 7 or 15 has no hits at all.
- **The melody repeats itself inside itself.** That is the property;
  it also means a loop of 63 has 13 places' worth of free choice in
  it, not 63.
- It can be patched from parts, as said above.

## As built

Built 2026-12-28: `src/ryne/Canon.hpp` and `.cpp` (the loops and the
voices, no Rack code), `src/Ryne.cpp` (the module), `res/Ryne.svg`,
`test/test_ryne.cpp`. 30 HP. It has every control, jack and output of
the draft, and one menu entry, the length of a gate.

**What building it turned up.**

- **A short kin can be one note.** The draft's arithmetic said a
  voice at DIVIDE 9 on a loop of 63 has a loop of 7. From most STARTs
  it has. From START 0, where the loop begins at its own beginning,
  and from six other places, that loop of 7 is a single note; the same
  for the loop of 3 in the 15, from three places. No kin of the 255
  within DIVIDE 16 does this. The engine works out what each voice
  truly is from where the loop starts, and the screen and the knob
  say that.
- **Which kin make the note and thin the hits** were chosen by a
  search, for each length, for the most even use of the eight notes
  and the most even eighths of density. On the loop of 255 each note
  is on 31 or 32 steps and each eighth of density is within a hit of
  its share. On 63 the notes are on 6 to 12 steps each and the
  densities are 6, 12, 26, 32, 45, 51, 57 and 63 hits. A loop of 7
  has three notes, 15 has four, 31 has seven. No density is silent at
  any length (the draft feared the lowest would be, on 7 and 15).
- **A voice's pitch** is the note of its last hit. It does not move on
  a step that is no hit, nor at RESET, and is 0 V until the first hit.
- **RESET** does not play anything itself: the next clock plays
  START's place. Before any clock every output is at 0 V.
- **A change** to LENGTH, FORM, START, LAG or DENSITY is taken up by
  each voice at its next step.
- **MEET** is high on a clock where all four voices are on a hit,
  whether the hit began on that clock or is held from before. As it
  comes that is 54 clocks in 252.
- **Gates**: half the step as it comes; 5 ms until two clocks have
  come and the step's length is known.
- **NOTES**: up to eight channels; with fewer they come round again
  an octave higher. V/OCT and OCT are added to a cable's notes, and
  nothing is added to the eight even steps.

**Checks.** By numbers; I cannot listen. `make -C test ryne`: 97
checks, none failed; all 28 suites pass. In Rack, the self-test: 27
checks, none failed. The panel was rendered and looked at. Among the
engine's checks: every loop goes through every state but one; every
second step is every step, for the loop, the note and the hit at every
density, in all fifty forms; the table of what DIVIDE makes holds in
every form and from every START; voices at 2 and 4 play the first
voice's line at a half and a quarter of the speed from any START and
hit with it whenever they move; BACK retraces; DIFFER of a lagged pair
is the rhythm again. Cost: 0.02% of one core at 48 kHz.

## Later, not in this draft

- **Loops that fit bars.** A loop of 16, 32 or 64 in which every run
  of 4, 5 or 6 steps comes once. Read at half pace it is a loop of
  half the length, not itself: nested, not a canon.
- **The exhaustive melody**: a loop over the notes in which every
  move from one note to another comes once (5 notes, 25 steps; every
  run of three once, 125). The user chose to keep it for a module of
  its own.
- A jack for each voice's DIVIDE, LAG and DENSITY.
- An interval for each voice in steps of the scale, in place of OCT.
- A trigger for each voice when it comes round.
- More than four voices by an expander.
