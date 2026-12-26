# Eft: spec

A module for the Raskeld Modular plugin: a delay whose echoes are a row,
each one a step further up or down a ladder of pitch, each at a jack of its
own. It can be told the note that is played, and then the ladder stays in
key. The echoes can close up as they rise, go flat when the mix is loud,
wait until there is room for them, and smear into chirps. (*Eft* is Old
English for again, back, afterwards.) Its subtitle is ECHO LADDER.

Built on 2026-12-26 (the user: "Build it"). What the user asked for and
settled is under **Decided**; everything else is mine. Where what was built
differs from the draft below it is said under **As built**, which is the
one to believe. What is still unsettled is under **Open**. It was
checked by numbers, not by ear: its amounts are first values.

## Decided

On 2026-12-26, drafting Hearm's next changes, I put a "send effect" aside as
a module of its own: a delay whose feedback is pitch-shifted, since the
plugin has no delay. Shown the outstanding ideas later that day, the user
said:

> I like the idea of the pitch shifting delay, look at what we can do for
> that, I'd like to push the idea into more unique spaces for a delay,
> research other unique delay modules and apply some new ideas

I looked at what exists (see What is its own, and what was looked at) and
came back with seven ideas:

1. each echo at its own jack, with a gate;
2. echoes that stay in key, from a V/OCT input and a scale;
3. spacing tied to pitch: echoes that rise come sooner;
4. pitch that sags with the loudness of the mix;
5. echoes that wait for a gap;
6. chirp: each pass smears the echo, highs before lows;
7. the known things, cheaply: kinds of shift, every other echo reversed,
   and a send and return.

I recommended 1, 2 and 4 as the core, with 3 as a knob and the send and
return, and leaving 5 and 6 for later. The answer:

> Draft all seven

So all seven are in this draft. How each is done, every control and number
is mine.

The draft ended with twelve open questions. Asked whether to build as
drafted or settle them first, the user said "Go through questions", and
answered each from the choices I put (2026-12-26):

| Question | Answer |
|---|---|
| Row or loop | A row of four, with one send and return that act on laps |
| Mono or stereo echoes | Mono |
| A V/oct output for each echo | On the panel |
| The name | Eft |
| How many echoes in the row | Four |
| LEAN | Both ways, FREE and TIED, on a switch |
| WAIT and CHIRP | Keep both, off at rest |
| SAG with nothing at MIX IN | It listens to itself |
| A cable in an ECHO jack | The echo stays in OUT; the menu can change it |
| STEP | Whole semitones; the menu lets it move freely |
| Past two octaves | Go on; the other two ways in the menu |
| The subtitle | ECHO LADDER |

Every answer was the one I had recommended. The V/oct outputs are the one
change to the draft: they were under Later and are now in.

## What it does

Sound goes in, and comes back as echoes. Three things make it not an
ordinary delay.

**The echoes are a row, not a loop.** There are four, one after another:
the second is made from the first, the third from the second, the fourth
from the third. So each can be had on its own, at its own jack, and each
has a gate that is high while it sounds and a voltage that says what note
it is. With ROUND on, the fourth goes
back in at the first and the row is gone round again, for as long as
REPEATS lets it; the fifth echo comes out where the first did, the sixth
where the second did.

**Each echo is one step further on a ladder.** STEP says how far a step is
and STEPS BY says what a step is: semitones, degrees of a scale, notes of a
chord, or Hz. The first echo is one step from the sound, the second two,
and so on, round and round.

**What happens to an echo on its way happens again to the next.** Its
step of pitch, its tone, its chirp and its sag are all done once for each
echo, so the fourth has had four of each.

### The ladder, and staying in key

- **SEMITONES.** Every echo is STEP semitones from the one before, -12 to
  +12. The plain thing: fifths that climb out of hearing, octaves that
  sink. The knob moves in whole semitones; a choice in the menu lets it
  move freely, for echoes that drift a few cents each.
- **SCALE.** Every echo is STEP degrees of the scale from the one before,
  -7 to +7. For that the module must know what note the sound is, and it
  does not listen for it: it is told, at V/OCT, by whatever is playing the
  voice. The note is taken when the sound goes in and travels with the
  sound from echo to echo, so a new note played while the old one's echoes
  are still sounding does not move them. A note that is not in the scale
  is taken as the nearest that is. With nothing at V/OCT the sound is taken
  to be the ROOT.
  So one note in C major, with STEP at 2, comes back as a third above, a
  fifth, a seventh, a ninth: the thirds are major or minor as the scale has
  them, where a fixed interval would have left the key by the third echo.
- **CHORD.** The rungs are the notes of one chord: the SCALE knob chooses
  it from the list Dræn and Folm use, on ROOT. Every echo goes to the next
  note of the chord above (or below, or STEP notes of it at a time). A note
  that is not in the chord goes to the nearest that is at its first echo.
  Whatever is played, its echoes resolve into the chord.
- **HZ.** Every echo is moved by STEP Hz, -500 to +500, fine near the
  middle. This is a shift of frequency, not of pitch: every partial moves
  by the same amount, so a harmonic sound comes back clangorous, and more
  so each time. ROOT, SCALE and V/OCT are not used.

The scales are the ones Dræn has (chromatic, major, minor, harmonic minor,
dorian, phrygian, and the two pentatonics).

Past two octaves from the note it began as, an echo by default goes on, up
out of hearing or down into the floor. The menu has two other ways: it
stops there, or it comes back an octave and goes on, so that a ladder never
ends.

### The echoes as notes

PITCH 1 to 4 give each echo's note at 1 V/oct: the note that went in at
V/OCT, moved as far as that echo has been moved. With GATE beside it, an
echo can be played by another voice altogether: Resonans struck at the
second echo's note, a drone tuned by the fourth. A PITCH jack holds its
note from one echo to the next, so a voice that is still ringing stays
where it was put. It goes flat with SAG, as the echo does, and follows the
choice for past two octaves. With nothing at V/OCT the note is taken as
ROOT, at 0 V for C4. In HZ there is no note to give and PITCH passes what
came in.

### Time, and LEAN

TIME is the gap before the first echo, 20 ms to 4 s. With a cable at CLOCK
it is the beat times one of a list of ratios (a quarter to four), and the
screen says which. A gap that is changed slides to its new length, and the
pitch bends as it does, as tape would.

LEAN makes the gaps unequal. In the middle every gap is TIME.

- **FREE.** Each gap is the one before times a ratio: to the right the
  echoes close up, halving at full, like a ball coming to rest; to the
  left they spread out, doubling at full.
- **TIED.** The ratio is taken from the pitch. With LEAN full right, an
  echo an octave up comes after half the gap, a fifth up after two thirds:
  what a tape played faster would do, or a wall coming nearer. Full left is
  the other way about. With no step of pitch, TIED does nothing; in HZ it
  is as FREE.

A gap is never under 5 ms or over 8 s.

### REPEATS and ROUND

REPEATS is how loud each echo is beside the one before, from nothing to a
little over the same. ROUND is whether the fourth echo goes back in at the
first. With ROUND off there are four echoes and no more, however REPEATS
is set. With it on and REPEATS at the top the echoes never end, and are
held from running away by a soft limit at each echo.

### SAG

A supply, as Wanian's: the loudness of what is at MIX IN draws it down, and
it fills again at RECOVER. SAG is how much the loudness asks of it. As it
empties, every echo is made a little flatter, duller and quieter on its
way: with the supply empty, 2 semitones flat, its top rolled off from
1 kHz, and 3 dB down, for each echo. So the fourth echo of a starved delay
is 8 semitones flat and far away, and as the mix clears the echoes come
back up into tune, as slowly as RECOVER says.

With nothing at MIX IN the module loads itself: what it listens to is its
own input and echoes. SUPPLY gives the supply as a voltage, 10 V full.

SAG takes an in-key ladder out of key. That is what it is for.

### WAIT

With WAIT on, the echoes are held while the sound is coming in and let go
when it stops: the delay answers and does not talk over. The sound has
stopped when IN has been quiet (40 dB under 5 V) for as long as GAP says,
50 ms to 2 s. The first echo then comes one TIME after that, with the whole
phrase in it, in order. With a cable at CLOCK it is let go on a beat.

The jack beside WAIT is a gate: while it is high the echoes are held
whatever is coming in, so a sequencer can say when the delay may speak.

While it waits it keeps up to 30 seconds. Past that the oldest is lost.
Echoes already on their way when the waiting starts stop where they are,
and go on from there.

### CHIRP

Each echo passes a chain of 64 all-pass sections, which pass every
frequency at its own level but not at the same time. To the right the
highs come first and the lows after: a click becomes a short falling
"pew", and the next echo a longer one. To the left the lows come first and
it rises. In the middle the chain is out of the path. At full, one echo's
smear is about 25 ms from top to bottom, and the fourth's four times that.

### TONE, FLIP, and the way round

- **TONE.** Each echo darker than the last to the left (its top rolled off,
  down to 800 Hz at full), thinner to the right (its bottom, up to 800 Hz).
- **FLIP.** Each echo is the one before, backwards, in pieces as long as
  its gap. So the first echo is backwards, the second the right way round
  again, the third backwards.
- **SEND and RETURN** are in the way round, after the fourth echo and
  before the first: Brecan, Resonans or Stede can sit there, and every lap
  goes through them once more. RETURN takes SEND when it has no cable.

### How the pitch is moved

In SEMITONES, SCALE and CHORD: two heads on a short line, read faster or
slower than it is written and crossfaded as each runs out, the way the
first harmonizers did it. It keeps the time and moves the pitch, and it is
not clean: there is a flutter at the rate of the crossfade, and since every
echo passes one more of them, the fourth has four. That grain is the sound
of the thing; a WINDOW choice in the menu (short, middling, long) trades
flutter for smear. An echo that is moved up has its top taken off first, so
that it does not fold back down.

In HZ: one sideband, from a pair of all-pass chains a quarter turn apart.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| IN L, IN R | The sound. The two are added for the echoes; the dry sound at OUT stays in stereo |
| V/OCT | The note being played, for SCALE and CHORD. Read as the sound goes in |
| CLOCK | A pulse a beat. TIME becomes a ratio of the beat, and WAIT lets go on a beat |
| MIX IN | What the supply listens to. With no cable, the module's own sound |
| RETURN | Back in from SEND |
| CV for TIME, REPEATS, STEP, LEAN, SAG, CHIRP | 0 to 10 V across the knob, added to it. TIME's is 1 V/oct when there is no clock |
| ROUND, FLIP, WAIT gates | While high, the other way round from the button (WAIT: held) |
| ECHO 1 to 4 | Each echo alone, mono. Later laps come out where they fall: the fifth at 1 |
| GATE 1 to 4 | High while that echo is sounding. The gate is made from IN and travels with the sound |
| PITCH 1 to 4 | That echo's note, 1 V/oct, held until its next |
| OUT L, OUT R | The dry sound and the echoes, by MIX, the echoes set out by WALK |
| SEND | What is on its way round |
| SUPPLY | The supply, 10 V full to 0 V empty |

Every jack is high from 1 V and low again at 0.1 V; one found high when the
patch opens is not a press.

## Controls

| Control | What it does | At rest |
|---|---|---|
| TIME | The first gap, 20 ms to 4 s, or a ratio of the beat | 375 ms |
| REPEATS | Each echo beside the one before | 0.7 |
| STEP | How far a step is | +7 semitones |
| STEPS BY | SEMITONES, SCALE, CHORD, HZ | SEMITONES |
| ROOT, SCALE | The key, or the chord | C, major |
| LEAN, and FREE / TIED | The gaps unequal | middle, FREE |
| SAG, RECOVER | How much the loudness asks; how fast it comes back | nothing, 2 s |
| CHIRP | The smear, falling or rising | middle |
| TONE | Darker or thinner each echo | middle |
| WAIT, GAP | Echoes held while sound comes in; how long a quiet counts | off, 250 ms |
| ROUND | The fourth echo goes back in at the first | on |
| FLIP | Each echo backwards from the last | off |
| WALK | Where the echoes sit at OUT: to the right they step across from left to right, to the left they go from side to side | middle |
| MIX | Dry to echoes at OUT | half |

So as it comes out of the browser it is a delay in rising fifths, and SAG,
LEAN, CHIRP and WAIT are each one control away.

Menu: what an echo does past two octaves (go on, stop, come back an
octave); whether STEP moves freely; the shifter's WINDOW; whether a cable
in an ECHO jack takes that echo out of OUT (it does not, unless chosen).

## Screen

A wide strip under the title, a staff for the echoes: time from left to
right, pitch up and down. The sound is a mark at the left; each echo is a
mark at its place in time and at its height above or below the sound, as
bright as it is loud, lit as it sounds. In SCALE and CHORD each mark has
its note's name over it (C3, E3, G3, B3) when there is a note to name.
Under the staff a line for the supply, red as it empties. In red, the
things that are not as they are at rest: the clock's ratio, WAITING while
echoes are held, and the choice for past two octaves.

## Panel

About 47 HP in the draft (40 as built), in the house's black, bone and red, the screen across the top.
The title is EFT and the subtitle ECHO LADDER.
A row of the large knobs with a CV jack under each (TIME, REPEATS, STEP,
LEAN, SAG, CHIRP); a row of the rest (STEPS BY, ROOT, SCALE, RECOVER, TONE,
GAP, WALK, MIX); the three latches each with its gate, and the FREE / TIED
switch; the inputs; and on the bone plate the sixteen outputs, each echo's
ECHO, GATE and PITCH together.

## What is its own, and what was looked at

Looked at on 2026-12-26, by reviews, manuals' summaries and shop pages, not
by code, and none of it is taken:

- **Shift in the feedback**, climbing or falling: Make Noise Echophon (two
  loops crossfaded, one through the shifter), Red Panda Raster 2 (shift
  once or every time, reversed, or by Hz), the Eventide H910 (one interval
  and feedback make an arpeggio).
- **Pitch from stepping the delay time**, intervals in sequence: Chase
  Bliss Thermae.
- **A shift for each tap**: Intellijel Rainmaker.
- **Taps in a row with their own outputs**, and an octave up in the way
  back: Verbos Multi-Delay Processor.
- **Echoes as a rhythm and as voltages**: 4ms Tapographic Delay (a gate
  that plays the taps), Qu-Bit Nautilus (CV and gates from the delay, and a
  Doppler mode).
- **Shifts kept in key by tracking the note**: Eventide H90, in its
  diatonic shifters, which are not the ones in its feedback.
- **A send and return in the feedback**: Alright Devices Chronoblob2.

In the VCV Library, 169 modules were tagged Delay on that day. Read by
their one-line descriptions only, the near ones are: Unfiltered Audio Pitch
Delay ("granular pitch-shifting delay"), Baseband Spiral (every repeat
shifted in frequency), Frozen Wasteland Portland Weather (16 taps, each
with its own shift), Robot Boy Retours, Ambivalent Instruments Delay,
Chaotic Instruments Grain Shift Delay (a frequency shifter in the
feedback), forsitan modulare MMCCCXCIX (a send and return), Count Modula
Tapped Gate Delay (tapped outputs, of gates), nozoid DOPPLER, Ambivalent
Instruments GroupDelay (all-pass dispersion), Frequency Domain Delayed
Reaction (a spectral delay). By those descriptions none keeps its echoes in
a key, none changes its echoes' pitch with the loudness of a mix, and none
holds its echoes for a gap. A description is one line: before building,
the manuals of the nearest should be read.

So, plainly: a delay that shifts each repeat is not new, here or anywhere.
What I think is this module's own:

- the row, with the note travelling beside the sound, so that a ladder can
  be in a key and each echo can be named, had alone, gated, and given to
  another voice as a note;
- SAG: the plugin's supply, here pulling the echoes out of tune;
- WAIT;
- LEAN tied to the pitch;
- and that each of these is done once for each echo, so they deepen
  together down the row.

It must not be described as the only pitch-shifting delay, or the first.

## Engine and tests

`src/eft/`, plain C++ with no Rack code, tested in `test/test_eft.cpp`:

- `Line`: a delay line that holds, beside the sound, the note and the gate
  that go with it; read at a place that can slide; read backwards in
  pieces for FLIP; stopped and started for WAIT.
- `Shifter`: the two crossfaded heads; and the one-sideband shift.
- `Chirp`: the chain of all-pass sections, out of the path at the middle.
- `Ladder`: from a note, a scale or chord, a step and how many, the note
  that many rungs on, and its voltage. Dræn's scales and chord list, used
  as they are.
- `Supply`: Wanian's law. If Wanian's own lifts out cleanly it is shared;
  if not, the law is written again and tested against Wanian's.
- `Echoes`: the row of four, the way round, the gaps, WALK and MIX.

To test: an echo arrives when TIME says, and the four are where LEAN puts
them; a tone comes back at the pitch the ladder names, for every scale and
chord, up and down, and for a second lap; a note changed mid-echo does not
move the echoes already on their way; PITCH gives each echo's note, holds
it, and goes flat as the echo does; with STEP at nothing, TONE and CHIRP
in the middle and SAG at nothing, each echo is the sound, as it went in,
to within the shifter's own crossfade; HZ moves a tone by the Hz named;
the supply does what Wanian's does, and an empty one flattens an echo by
the amount written here; WAIT holds everything while a tone sounds, lets
it all go a GAP and a TIME after, in order and whole, and loses only what
is over 30 seconds; a gate at WAIT does the same; CHIRP at the middle
changes nothing, and at either end leaves a tone's level alone and spreads
a click by the time written; FLIP gives a phrase backwards and then
forwards; ROUND off gives four echoes and silence; REPEATS at the top is
held; SEND to RETURN with no cable is the same as with one; every output
is a number whatever comes in; what it costs.

A guess at the cost: four shifters and 256 all-pass sections a sample,
which should be a few percent of a core at most. To be measured.

## As built

40 HP, not 47: the six large knobs each with a jack under it and the thing
that goes with it below (STEP over STEPS BY, REPEATS over ROUND, TIME over
FLIP, LEAN over its switch, SAG over RECOVER, CHIRP over TONE), ROOT over
SCALE between them, GAP over WAIT, WALK and MIX; six inputs in a row; and
on the plate OUT L and R, SUPPLY under MIX IN, SEND under RETURN, and a
block of twelve jacks: a column for each echo, rows ECHO, GATE, PITCH.

What differs from the draft, or was not in it:

- **The heads are placed.** As each of the shifter's two heads starts, it
  is put (within 8 ms either way) where its sound best matches the other
  head's, and the crossfade follows how alike the two are. Without this a
  held note came back a few Hz out and quieter at every echo. With it,
  held notes are within 12 cents and at level in the tests. The search is
  done all at once when a head starts, so the cost has spikes (see below).
  An echo can begin up to half a window early.
- **CHIRP.** Falling is 64 one-pole all-passes, corner from the top down to
  800 Hz at full. Rising is 32 two-pole all-passes (the same order), set
  so the wait grows with frequency up to a top that comes down to 2.5 kHz
  at full. Both act mostly below about 2.5 kHz at full; about 25 ms an
  echo at full. It is crossfaded in and out over 10 ms, and goes out
  before it changes way.
- **WAIT.** 15 ms to know a sound has stopped, before GAP starts counting.
  The first echo of a phrase comes TIME (less a 10 ms fade) after the
  echoes are let go. The delay is then behind by as long as it waited: it
  catches up in the next silence longer than the first gap, by passing
  over the silence at eight times speed, and stops a gap short of the next
  sound. Rests shorter than that are kept as played. Turning WAIT off with
  no cable in its jack drops what was kept. With a clock it lets go on a
  beat, or after two and a half beats (or 2 s) without one.
- **FLIP.** Pieces as long as the gap: the second echo of a short sound is
  exactly the sound, two gaps later.
- **ROUND.** When the input and a lap sound together, the note that
  travels on is the input's. A 5 Hz DC blocker is in the way round.
- **SEND** is the fourth echo whether or not ROUND is on.
- **Limits in the shifter.** One echo is moved at most two octaves. An
  echo moved up passes a 4-pole low-pass first, blended in over the first
  semitone.
- **TIME's jack** is 1 V/oct with no clock (a volt up halves the time);
  with a clock it is added to the knob. STEP's, LEAN's and CHIRP's jacks
  are 10 V across the whole knob, so 5 V from the middle reaches an end.
- **MIX** has both whole at the middle. **WALK** is a plain balance: an
  echo right over to one side is silent on the other.
- **V/OCT with no cable** gives ROOT in the octave of C4 (0 V for C).
- **The screen** also shows a red bar for each echo's level, BACKWARDS
  when FLIP is on, and how many seconds are kept or behind. The staff is
  as tall as the ladder is, at least an octave.
- **The supply** is Wanian's law written again beside it (using Wanian's
  own functions for what the loudness asks and how long it takes to
  fill), and tested against Wanian's sample for sample.
- **The Hz shift** is two chains of six one-pole all-passes a quarter turn
  apart to within 0.54 degrees from about 20 Hz to 20 kHz at 48 kHz, the
  other sideband 46 dB down. The coefficients are from a search of my own.

Tests: `test/test_eft.cpp`, 614 checks; and 78 in Rack (`make SELFTEST=1`,
`eft-selftest.log`), which drive the module's own jacks and knobs.

Cost at 48 kHz, one module, measured in the engine test: as it comes,
about 1% of a core; with SAG, CHIRP, TONE and FLIP, 2.3%; octaves up with
short gaps and CHIRP, 3.1%; at 192 kHz, 3.4%. The longest single run of 64
samples was 0.09 to 0.21 ms at 48 kHz (of 1.33 ms) and 0.26 ms at 192 kHz
(of 0.33 ms): the head-matching search. At 192 kHz with small buffers that
is tight.

Memory: about 18 MB at 48 kHz (the first line holds 46 s for WAIT, the
others 16 s), four times that at 192 kHz.

## Limits to say plainly

- It does not hear pitch. SCALE and CHORD work from the note at V/OCT, one
  note at a time. A chord played in is moved whole, by the step its named
  note takes, and its other notes may leave the key.
- The shifter is not clean, and the fourth echo has been through four.
- LEAN starts again each lap: the gaps are a row of four, gone round.
- SEND and RETURN are in the way round only. The first four echoes do not
  pass them, and with ROUND off nothing does.
- The echoes are mono. Stereo is where they are put.
- WAIT gives up keeping time, unless there is a clock to let go on.
- SAG takes the ladder out of key, on purpose.
- A polyphonic cable at an input is added together.

## Later, not in this draft

- More echoes than four in the row.
- Stereo echoes.
- A return for each echo, so that an effect can sit between any two.
- A TAP trigger that sets each gap by hand.

## Open

Settled on 2026-12-26 (see Decided): the name and subtitle, the row of
four, mono echoes, the PITCH outputs, LEAN's two ways, WAIT and CHIRP
staying, SAG listening to itself, the ECHO jacks, STEP, and what happens
past two octaves.

The manuals of the nearest modules in the VCV Library were read before
building (2026-12-26): Unfiltered Audio Pitch Delay (pitch an octave either
way, every echo shifted again; no jack for each echo, no scale), Frozen
Wasteland Portland Weather (16 taps each with its own pitch, the feedback
not passing the shifters, and an expander with a send and return for each
tap), Robot Boy Retours (two octaves either way, shifted again each
repeat, one gate output that fires on every repeat, no scale). Baseband
Spiral's manual could not be read; only its one-line description was. By
what those pages say, none has a jack, gate and note for each echo, a
ladder kept in key, pitch that follows loudness, or echoes held for a gap.

Still open:

1. **What the PITCH jacks do that was not asked about**, all mine: that
   they hold between echoes, go flat with SAG, and pass the note unchanged
   in HZ.
2. **By ear, all of it**: every number here is a first value. The
   shifter's grain most of all, since it is heard four times over; then
   how deep SAG goes, how long CHIRP smears, and whether catching up after
   WAIT at eight times speed can be heard.
3. **The cost spikes at 192 kHz**: if they are heard as clicks or dropouts
   the head-matching search can be spread over several samples.
