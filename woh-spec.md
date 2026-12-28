# Wóh: spec

A stereo effect: a small digital memory that goes wrong in ways that stay
in time and in tune. Its address lines stick, its clock is starved, its
bits thin out and at the worst it locks up, and each of those is built so
that what comes out is still a rhythm and still a pitch.

Its subtitle is BENT MEMORY. *Wóh* is Old
English for bent, crooked or wrong, and as a noun for an error, by
Bosworth-Toller's entry as a search showed it; I did not open the full
entry.

The questions the first draft ended with were put to the user and
answered (see **Decided**), and the module was built on 2026-12-28: see
**As built**, which is to be believed over the sections before it
wherever the two differ.

## Decided

The idea is the user's, on 2026-12-27:

> and idea to pick up at some point, or at least an inspiration, I
> really like the Pladask Dradd and Romm modules and the organic feeling
> glitchy textures they create, same for the QBit Data Bender, it'd be
> good to be able to make something which has a spin on those sort of
> glitchy digital and analog destructive effects.

On 2026-12-28, asked to "research the glitch effect idea", I put three
directions: a memory with real faults in place of dice; faults with a
cause, where loudness drains a supply; and a lossy link. I recommended
the first two as one module. The user's answer:

> sounds good, I want to ensure it remains musical though, the genius of
> the modules I cited is that the faults never seem to sound unmusical,
> if we can achieve that with this lets proceed with your suggestion

So: the first two directions as one module, and **staying musical is a
requirement, not a hope**. The lossy link is left for later.

And then, the first draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| What should it be called: Wóh or Gemynd? | **Wóh** |
| The subtitle: BENT MEMORY, FAULTY MEMORY or STARVED MEMORY? | **BENT MEMORY** |
| When nothing is stuck, is the wet sound the input, or an echo a span late? | **The input** |
| The clock's steps: fifths and octaves, octaves only, or with the fourth too? | **Fifths and octaves** |
| Chance: DRIFT only, none at all, or more? | **DRIFT only** |
| The supply listens to: the input or SIDE, or SIDE only? | **Input, or SIDE** |
| One fixed order of failing, or a choice of orders? | **Fixed order** |
| How many lines: five, six or four? | **Five** |

The user took my recommendation on all eight. The one that changed the
draft is the clock's steps: the fourth is out.

Everything else here, every control and every number, is mine.

## What keeps it musical

This is the part the user asked for, so it comes first, and the rest of
the design is built on it. Each rule is something the machine does by
its construction, not something a knob has to be set right for. Three of
them can be turned off by anyone who wants it uglier.

1. **Every fault in time is a note value.** The memory holds exactly one
   SPAN of the clock: a bar, say. Its address is that bar counted in
   halves: the first address line says which half of the bar, the second
   which quarter, then eighth, sixteenth, thirty-second. A line that
   sticks can only ever repeat or skip a slice of one of those lengths,
   starting on its own grid. There is no fault this machine can have
   that puts a repeat off the beat.
2. **Every fault in pitch is an interval.** Starving the clock slows the
   whole machine, as in the modules the user named, and what is held in
   memory drops in pitch. Here the clock falls in steps: a fifth,
   an octave, an octave and a fifth, two octaves. Those are also
   the steps that keep once round the memory in a simple ratio to the
   beat (an octave down is twice as long, a fifth down half as long
   again), so a pitch fault does not throw the timing off the grid. (LAND at FREE lets it
   slide anywhere.)
3. **Slices have edges.** Where the reader jumps from one slice to
   another the two are faded across, a few milliseconds as it comes.
   (WINDOW at nothing gives the bare click.)
4. **Bits thin the way old samplers' did.** The sound is squeezed before
   its bits are taken and opened out again after, so a quiet tail gets
   grainy and does not chop to silence and buzz. What the starved clock
   folds back is filtered by a filter that follows the clock. (TONE at
   raw takes that filter away.)
5. **A crash is a loop, not a hang.** When the machine locks up it does
   not stick on one value or go silent: it goes round the slice it was
   in, in time, until the supply is back. It comes back on the beat.
6. **It is never louder broken than whole.** What comes out of the
   memory is held to the level that went in, a held slice has no DC in
   it, and every output has the plugin's soft limit.
7. **Faults have a cause.** With STARVE up they follow the music's own
   loudness: loud passages break it and quiet ones let it mend, so the
   breaking phrases with the playing. Nothing fails by dice alone. (The
   one thing drawn by chance is DRIFT, a small wander of the clock.)

Whether this is enough to match the modules the user named is for the
user's ears. I cannot listen, and why those modules sound as they do is
my reading of descriptions of them, not something I have measured.

## What it does

### The memory

Sound comes in at IN L and IN R and is written into the memory, a
writer going round it once every SPAN. A reader follows just behind the
writer. While nothing is wrong the reader is reading what was written a
moment ago, and the wet sound is the sound that came in: a machine in
order passes its input.

SPAN is how long once round takes. With a clock at CLOCK it is so many
pulses: 1, 2, 4, 8 or 16. With none it is a time, from a tenth of a
second to four seconds. RESET puts the writer back at the start, so the
memory's bar can be the patch's bar.

### The five lines

Five buttons in a row, each with a gate jack: **1/2, 1/4, 1/8, 1/16,
1/32**. Each is one line of the reader's address. Closing one makes
that line stick at whatever it was, from the next edge of its own slice,
and it stays stuck while the button is lit or the gate is high.

- **One line.** With 1/8 stuck, the reader can only reach every other
  eighth of the bar. In the eighths it can reach it plays what is coming
  in; in the others it plays the eighth before again. Every second
  eighth has been replaced by a repeat of the one before it. The same
  goes for the others at their own lengths: 1/2 stuck plays each half
  bar and then plays it again in place of the next.
- **Neighbours from the top.** With 1/2 and 1/4 stuck, the reader is
  shut in one quarter of the bar and plays it four times a bar. With all
  five, it is shut in one thirty-second: a buzz at thirty-two times the
  bar's rate, which is a pitch.
- **Lines apart.** With 1/2 and 1/8 stuck and 1/4 free, the reader has
  two eighths of the bar, a quarter apart, and plays one then the other,
  over and over: a figure, not a stutter. Five lines give thirty-two
  such patterns, every one on the grid.
- The writer is not stuck, so the memory is still being written all the
  way round. Each time the writer comes through the reader's slices they
  are fresh: a stuck machine follows the music a bar at a time.
- When a line sticks is part of what is caught, so the buttons are
  played, and gates from a sequencer play them in rhythm.

**HOLD**, a button and a gate, is the writer's own fault: nothing more
is written, and what is in the memory stays. With HOLD on and lines
stuck, the slices repeat and do not refresh.

**LOOP** feeds what the reader plays back into the writer. A slice that
is being repeated is then written over the bar as it goes, and the
repeats pile up and stay after the line is let go, fading by as much as
LOOP is under full.

**LEAK** lets the left and right address lines leak into each other. At
nothing both sides stick alike. Turned up, a line stuck on one side
drags the other side's reader to a different slice of the same length,
and at full the two sides play each other's slices: fragments thrown
from side to side, in time.

### The clock and the supply

**RATE** is the machine's clock: full, or down a fifth, an
octave, an octave and a fifth, or two octaves. Slowing it does three
things at once, because it is one clock:

- what is already in the memory comes out lower, by that interval;
- once round takes longer by the same ratio, so slices lengthen: at an
  octave down the 1/8 line is a quarter note;
- there is less treble, and with TONE towards raw the top folds back.

What comes in after the clock has changed is at its right pitch again;
only what was stored at another rate is shifted. So a stuck slice drops
a fifth when the clock drops a fifth, and new sound over it does not.
RATE has a CV jack, and **LAND** chooses whether the clock moves in
those steps or FREE, sliding anywhere down two octaves.

**The supply** is what makes it fail by itself. The machine runs on a
supply that loudness drains.

- **STARVE** is how hard loudness drains it. At nothing the supply is
  always full and the machine only does what the buttons and RATE say.
- What is listened to is the input, or whatever is patched at **SIDE**:
  the whole mix, so that the machine fails when the band is loud.
- **RECOVER** is how fast the supply comes back, 50 ms to 5 s.
- **SUPPLY** in is a voltage that takes supply away directly: an
  envelope, an LFO, a sequencer.

As the supply sinks, things go wrong in this order, each a step further:

1. DRIFT deepens: the clock wanders more.
2. Bits thin, from whatever BITS says down towards two.
3. The clock falls, an interval at a time, below where RATE has it.
4. **Weak lines stick.** Each of the five buttons has a third state,
   weak, shown half lit: a weak line holds while the supply is good and
   sticks when it is low, the shortest slice first.
5. At the bottom it **crashes**: the writer stops, the reader is shut in
   the slice it has, and it goes round that until the supply is back
   above a mark. Then it starts again on the next edge of the bar.

**DRIFT** is a slow wander of the clock by itself, from none to a
semitone, drawn by chance and different for left and right. **BITS** is
how many bits the memory keeps, sixteen down to two.

### The rest of the sound

- **WINDOW**: how long the fade is where slices meet, from none to a
  fifth of the shortest slice.
- **TONE**: from the filter that follows the clock, which is dull when
  the clock is low, to raw, where the low clock's folding is heard.
- **MIX**: dry to wet.

### What it gives the rest of a patch

- **SLICE**: a trigger each time the reader starts a slice again. A
  stuck 1/8 gives eighth-note triggers on the repeats and nothing in
  between, so a drum or an envelope can land with the stutter.
- **FAULT**: a gate, high while any line is stuck.
- **CRASH**: a trigger when it locks up.
- **SUPPLY**: how much supply is left, 0 to 10 V.
- **PITCH**: how far the clock is below full, at 1 V/oct: 0 V at full,
  -0.583 V a fifth down, -1 V an octave down. Patched to other voices,
  they fall with the machine.

## What goes in and what comes out

| Input | What it is |
|---|---|
| IN L, IN R | The sound. R takes L when it has no cable |
| CLOCK | A pulse; SPAN is then so many of them |
| RESET | A trigger: the writer goes to the start of the memory |
| SIDE | What the supply listens to, in place of the input |
| SUPPLY | A voltage that takes supply away, 10 V all of it |
| RATE | CV for the clock, added to the knob |
| 1/2, 1/4, 1/8, 1/16, 1/32 | A gate each: the line is stuck while it is high |
| HOLD | A gate: nothing is written while it is high |
| CVs | Under STARVE, LOOP, BITS and MIX |

| Output | What it is |
|---|---|
| OUT L, OUT R | The sound |
| SLICE | A trigger each time a slice starts again |
| FAULT | A gate while any line is stuck |
| CRASH | A trigger when it locks up |
| SUPPLY | The supply left, 0 to 10 V |
| PITCH | How far the clock has fallen, 1 V/oct |

## Controls

| Control | What it does | As it comes |
|---|---|---|
| SPAN | Once round the memory: 1 to 16 pulses, or 0.1 s to 4 s | 4 pulses; 2 s |
| 1/2 to 1/32 | Each line: free, weak or stuck | All free |
| HOLD | Nothing more is written | Off |
| LOOP | How much of what is read is written back | None |
| LEAK | How far left and right stick unlike | A quarter |
| RATE | The clock: full, or a fifth, octave, octave and fifth, two octaves down | Full |
| LAND | The clock moves in STEPS or FREE | STEPS |
| STARVE | How hard loudness drains the supply | None |
| RECOVER | How fast it comes back, 50 ms to 5 s | Half a second |
| DRIFT | The clock's wander, none to a semitone | A little |
| BITS | Bits kept, 16 to 2 | 16 |
| WINDOW | The fade where slices meet | A few ms |
| TONE | Filtered to raw | Filtered |
| MIX | Dry to wet | All wet |

As it comes the module passes its input and does nothing: the first
thing to do is to press one of the five buttons.

## Screen

The memory as a bar across the screen, with what is in it drawn as a
wave, ruled into its halves, quarters and so on. The writer is a line
moving across it. The slices the reader can reach are lit and the rest
are dim, so a stuck pattern is seen as lit blocks, and the reader is a
second line jumping between them. At the right: the supply as a bar,
the clock's interval (FULL, -5TH, -8VE, -12TH, -15TH), the bits, and CRASHED in
red while it is.

## Panel

About 30 HP. Title WÓH, subtitle BENT MEMORY. The screen across the
top. The five line buttons in a row with their gate jacks under them,
and HOLD beside them. Then the clock and the supply (RATE, LAND,
STARVE, RECOVER, DRIFT, BITS), then the sound (LOOP, LEAK, WINDOW, TONE,
MIX, SPAN). On the bone plate the seven outputs. To be laid out at
build.

## What is its own, and what was looked at

Looked at, by search and by pages read through a helper, on 2026-12-28.
I read third-party reference pages and ModularGrid listings, not the
makers' manuals; one manual site refused.

- **Pladask Elektrisk Dradd / Stereo Dradd**: a short memory (0.6 to
  2.5 s), three algorithms (GRAIN, TDL, TAPE), and one clock from 12 to
  48 kHz that pitch, time and noise all follow, with random clock
  modulation and feedback that can run away.
- **Pladask Elektrisk Stereo ROM** (the user wrote "Romm"): a reverb of
  invented spaces with the same variable clock and random FM and AM.
- **Qu-Bit Data Bender**: a clocked stereo buffer of about a minute. On
  each clock division dice choose a tape fault (BEND) or a jump, repeats
  or silence (BREAK); CORRUPT crushes, drops out or clips; FREEZE.
- **In VCV**: Unfiltered Audio Glitch Shifter, RJ Modules Stutter,
  Wrong People Tourette, Sulamith GenEcho, Voxglitch Ghosts, a tape
  stop, and a forum thread asking what gets near a Data Bender. I found
  no one module of this kind in a few searches, and cannot say there is
  none.

Taken as ideas, which are common property: one clock that everything
follows (Pladask, and every sampler whose pitch is its clock); slices
tied to a clock (Data Bender, and every beat repeater); bit reduction;
a hold.

What would be its own: the memory's address as the bar counted in
halves, so that a stuck line is a note value and the thirty-two
patterns of five lines are all rhythms; lines that stick where they
were, so pressing is playing; weak lines; the supply that loudness
drains and the fixed order in which things fail as it sinks; the crash
that loops and comes back on the beat; the clock falling by intervals
that keep the memory on the grid; SLICE and PITCH as outputs.

It must not use the other makers' names for things: no BEND, BREAK or
CORRUPT, no MACRO or MICRO, none of Pladask's algorithm names. It is not
to be described as the only or the first glitch module, or as a Data
Bender or a Dradd for Rack.

## Engine and tests

`src/woh/` with no Rack code, tested in `test/test_woh.cpp`. A memory
of fixed length in cells for each side, read and written at a rate the
clock sets, with interpolation in and out so that Rack's own sample
rate is not the machine's; a control rate for the supply.

What the tests should show, by numbers, with **the musical rules as
tests**:

- with nothing stuck the wet output is the input, to within the
  machine's own filter;
- each line alone repeats slices of its own length and no other, and
  every repeat starts within a sample or two of the grid;
- all thirty-two patterns: the reader is only ever in the slices the
  pattern allows;
- a line sticks from the next edge of its own slice, and is let go on
  one;
- RATE at each step drops stored sound by that interval within a few
  cents and lengthens once round by the same ratio; sound written after
  the change is on pitch;
- no seam is a step larger than WINDOW allows; with WINDOW at nothing
  the step is there;
- BITS at two still passes a quiet tail as sound, not as silence;
- a held slice has no DC; wet is within a few dB of dry under every
  fault; nothing is over 10 V;
- STARVE: a loud input sinks the supply and a quiet one lets it back in
  the time RECOVER says; the faults come in their order; weak lines
  stick shortest first; a crash loops the slice it had, holds FAULT
  high, fires CRASH once, and restarts on a bar edge;
- SLICE fires once for each restarted slice and not otherwise; PITCH is
  the clock's fall at 1 V/oct;
- HOLD, LOOP and LEAK do what is said of them;
- every output is a number whatever comes in, and what it costs.

## Limits to say plainly

- It is an effect on a short memory. It does not stretch time, shift
  pitch freely or granulate, as the Dradd does, and it has no reverb.
- A stuck machine is always at most one SPAN behind the music.
- With no clock, SPAN is a time, and the grid is the machine's own and
  not the patch's.
- With LAND at FREE, WINDOW at nothing and TONE at raw, three of the
  seven rules are off, and it can be as ugly as anything.

## As built

Built 2026-12-28 on the user's "Build it". 30 HP, slug `Woh`, name
"Wóh", tags Effect, Sampler, Digital, Delay. Engine `woh::Machine` in
`src/woh/`, module `src/Woh.cpp`, panel `res/Woh.svg`.

**How it works.** Each side has a memory of cells. A writer goes once
round it in a SPAN and a reader follows one cell behind, so with nothing
wrong the wet sound is the input one sample late, exactly. At full the
clock is a cell a sample; below full the writer steps by less than a
cell a sample and writes are interpolated in and reads interpolated out,
so stored sound falls by the interval, once round lengthens by the same
ratio, and sound that comes in afterwards is on pitch. The reader's
address is the slice it is in, 0 to 31; each stuck line forces one bit
of it to what that bit was in the slice just gone by. A line sticks and
lets go only when the reader crosses an edge of that line's own slice.

**Where it differs from the sections above, and what they left open.**

- **Stuck in the first or the second.** A line pressed during the first
  of a pair of slices sticks low and the first is played twice. Pressed
  during the second it sticks high, and each first slice plays the
  second as it was the last time round. The draft spoke only of the
  first.
- **Weak** is not a third press of the button. A press turns a line
  between free and stuck; weak is a tick in the button's right-click
  menu and in the module's menu, so that playing the buttons never has
  to pass through it. A weak line's light is low.
- **RATE's jack** is 1 V/oct added to the knob, held to between full and
  two octaves down. A new rate is taken up at the next edge of a
  thirty-second. With a clock, the writer is put back where the clock
  says only when RATE is at full.
- **The order of failing**, as supply (1 is full): DRIFT deepens from
  the first, to three times at empty; bits thin a whole bit at a time
  from 0.8 to two at 0.3; the clock falls a step at 0.6, 0.45 and 0.3;
  weak lines stick at 0.5 (1/32), 0.42, 0.34, 0.26 and 0.18 (1/2); it
  crashes at 0.08 and starts again at the next edge of the span once the
  supply is over 0.25. Each mends 0.04 above its mark. So the clock's
  falls and the weak lines are interleaved, the first fall before the
  first line. With LAND at FREE the clock slides down from 0.6 to two
  octaves at 0.15.
- **A crash** shuts the reader in the eighth of the span it was in (the
  top three lines), not in a thirty-second.
- **STARVE**: supply wanted is 1 less 1.5 times STARVE times the
  loudness over 5 V, less a tenth for each volt at the SUPPLY jack. It
  falls with a time of 30 ms and comes back in RECOVER, 50 ms to 5 s.
  Loudness is a peak follower, 3 ms up and 60 ms down.
- **BITS** are whole. The squeezing is mu-law at 255 with rounding. That
  rounds sound up, so two things were added to keep rule 6: what is kept
  is never higher than the input's own recent peak, and it is turned
  down so its mean square is never over the input's (20 ms followers).
  At two bits sound under 0.12 V is lost.
- **DRIFT** is on repeats only; what passes straight through does not
  wander. It moves the reader within the slice and not the slice's
  start.
- **LEAK** is by marks: a line sticks unlike on the two sides (first of
  the pair on the left, second on the right) once LEAK is over 0.1
  (1/32), 0.3, 0.5, 0.7 and 0.9 (1/2).
- **TONE** filtered is a four-pole low-pass at 0.45 of the sample rate
  times the clock's ratio, before the memory and after it; raw takes the
  filter away and holds each cell until the next.
- **The low cut** is on the repeats only: what is under 15 Hz is taken
  from the difference between what the reader plays and what it would
  have played with nothing stuck, so a machine in order is untouched.
- **SPAN** with no clock is even along the knob, 0.1 s to 4 s, so that
  the knob's place for four pulses is also its place for 2 s. The
  memory is never over 16 s.
- **MIX**: the wet sound is a cell late, the dry is now.
- **OUT L** with no cable at OUT R is half the sum of the two sides.
  IN L and IN R sum the channels of a polyphonic cable.
- **SLICE** follows the left side's reader.
- A patch keeps which lines are stuck, which are weak and HOLD, not the
  memory.
- **Panel**: nine large knobs (SPAN, RATE, STARVE, RECOVER, DRIFT, BITS,
  LOOP, LEAK, MIX) with jacks under RATE, STARVE, BITS, LOOP and MIX;
  under them the five line buttons and HOLD, each joined by a rule to
  its gate jack below, with WINDOW, TONE and LAND to the right and
  CLOCK, RESET, SIDE, SUPPLY, IN L and IN R below those; seven outputs
  on the plate, and a red light by CRASH.

**What was checked, and how.** I cannot listen; these are checks by
numbers.

- `test/test_woh.cpp`: 127 checks, 0 failed. Among them: a machine in
  order gives back its input exactly; each line alone repeats only its
  own slice length, to the sample, with SLICE on the sample each repeat
  begins; all thirty-one patterns, stuck low and stuck high, keep the
  reader in the slices the pattern allows, to the sample; lines stick
  and let go on their own edges; at each of the four steps a stored
  440 Hz tone comes out within 4 cents of the interval and once round
  takes the same ratio longer to within two samples; with WINDOW as it
  comes the largest step at a seam is 0.38 V where with none it is
  9.7 V; tones of 8 V to 50 mV at 8, 6 and 4 bits, and 8 V to 0.3 V at
  3 and 2, come out no louder than they went in (+0.0 dB at most) and at
  most 3 dB quieter; under every pattern the wet sound is within
  -0.3 to +0.2 dB of the input; the faults come in the order above;
  a crash fires CRASH once, goes round an eighth and starts again on the
  edge of the span.
- A crashed machine against the 5 V tone it was fed, measured apart from
  the tests in six cases (supply taken at once, over two seconds, and by
  its own loudness; 220 Hz and 55 Hz): -1.8 to +0.5 dB.
- In Rack, in a throwaway profile, the module's own self-test: 33
  checks, 0 failed (the buttons, gates, weak lines, the supply jack, a
  crash and its mending, HOLD, RATE and its jack, LAND, BITS, MIX, LOOP,
  RESET, what a patch keeps, every knob and jack at its ends).
- All 24 suites of `make -C test`: 0 failed.
- The panel was rendered and looked at as it comes, and the screen with
  the machine crashed.
- Cost: 0.34% of one core with lines stuck, the clock a fifth down, six
  bits and LOOP and DRIFT up, at 48 kHz.

## Later, not in this draft

- **The lossy link**: sound sent as packets over a bad line.
- A second reader, an octave up or down.
- Lines that stick high or low by a switch, not where they were.
- An expander with a gate for each of the thirty-two patterns.
- Scale-aware clock steps from a V/OCT input, as Eft has.

## Open

1. **By ear, all of it.** Every range and every mark is a first value
   of mine, and so is the claim that these rules are what makes a fault
   musical. I cannot listen; my checks are by numbers.
2. **The makers' manuals.** What is said here of the Dradd, the ROM and
   the Data Bender is from third-party pages. If the user knows a point
   to be wrong, it is the user who is right.
3. **The name's entry.** The dictionary's full entry for *wóh* has not
   been opened; what is said of it here is what a search showed.
