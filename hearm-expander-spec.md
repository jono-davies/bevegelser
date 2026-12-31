# Hearm Expander: spec

A module for the Raskeld Modular plugin: a narrow expander that adds one
drum voice to Hearm, with a lane of its own that runs down the panel and
the voice's knobs beside it. Which voice it is, is chosen on the module,
from eight. Several stand in a row to the right of Hearm.

This is a draft. Nothing here is built. Its nine questions were put to
the user and answered (see **Decided**), and the page is written to
those answers. Every number is a first proposal.

## Decided

The user answered the draft's questions on 2026-12-31, by question
cards. Eight answers were the ones I had recommended; the subtitle was
not.

| Question | Answer |
|---|---|
| The name | **Hearm Expander** |
| The subtitle | **DRUM VOICE** (I had recommended VOICE) |
| The voices' names | **Keep them**: STRUCK, GRIT, ARC, MOTOR, BOX, DUST, THUD, SAMPLE, and their knobs' names |
| How many in a row | **Eight** |
| Width and knobs | **7 HP, Hearm's knob** |
| Where the lane is kept | **In the expander** |
| AGE | **Hearm's four voices as well** |
| DUST's bed | **While Hearm runs** |
| DUCK | **Yes, unless the menu says no** |

## Where it comes from

The user said, on 2026-12-31:

> I've been thinking about extenders for Hearm, each adding an extra drum
> voice. The sequence for them could be oriented vertically with the
> knobs beside it to keep them as narrow as possible. 1: do you see any
> issues with that and 2: can you research other options for drum voices
> focussing on both industrial sounds and lo-fi/downtempo ambient
> percussive sounds.

I answered with the issues and eight voices, and the user said:

> I like the idea of a single expander which you can select a voice for
> and then add multiple of them next to hearm, is there a limit on how
> many expanders you can add? Draft the spec with all the voice ideas you
> turned up.

and, of the draft:

> Go through questions

So: one module, the voice chosen on it, all eight voices, and a row of
them. Beyond that and the nine answers, everything here is mine.

## What Hearm is now

Four voices (kick, snare, hat, metal), each a column 10 HP wide with
about sixteen knobs, four buttons and eleven jacks. A sequencer of four
patterns of eight steps, with a lane for each voice; each lane has a
length (1 to 8) and a division (every clock, or every second, third or
fourth), a step can ratchet up to eight times, SWING holds back every
second step, CHAIN plays the four patterns as one of 32 steps, and REC
puts hits played by hand into the pattern. A mix with PAN and SOLO for
each voice, a band-pass filter, OVERLOAD, and DUCK, by which each kick
pushes the other voices down. Three faults: SAG (a supply every hit
draws on), MISFIRE and DROPOUT.

A voice's first eight settings are the same on all four: TUNE, DECAY,
three of the voice's own, DRIVE, RUST and LEVEL (`hearm::Settings` in
`src/drum/Hearm.hpp`). The damage at the end of a voice (DRIVE, and RUST
or one of three swept effects in its place) is one piece of code shared
by all four (`hearm::Damage`).

## How many

Rack sets no limit on a row of expanders. The limits are the module's
own, and there is one: **eight expanders, twelve voices in all**.
A ninth in the row shows its link light dark and is a voice on its own
(see **Away from Hearm**).

Why a limit at all:

- Hearm keeps a place for each expander's sound and state, and a fixed
  number keeps that simple and its cost known.
- Every voice draws on the one SAG supply and sits in the one mix. Past
  a dozen the supply is always empty and the mix always at its ceiling.

Rack passes messages between touching modules a sample late. Hearm puts
out one message that every expander in the row reads for itself, and
each expander puts out one that Hearm reads, so every expander hears the
clock one sample after Hearm and its sound reaches Hearm's mix one
sample after that, whatever its place in the row. (If reading along the
row proves unsound in Rack, the messages are handed from neighbour to
neighbour instead, and each expander is a sample later than the one
before it: the eighth, a third of a millisecond behind in the mix at
48 kHz. That would be said in the manual.)

## What it is

One module, 7 HP, named HEARM on its panel as Hearm is, with the
subtitle DRUM VOICE. From the top:

- **The voice's name**, in a small screen. Click it for the next voice,
  right-click for the list. The names of the three knobs that are the
  voice's own are drawn in code and change with it.
- **The lane**: eight step buttons in a column, the first at the top.
- **Eight knobs** beside the lane, in two staggered columns: TUNE,
  DECAY, the voice's three, DRIVE, RUST and LEVEL, the same eight in the
  same order as a voice of Hearm, and the same knob as Hearm's.
- **HIT** and **SOLO** buttons and a small **PAN** knob.
- **Inputs**: TRIG, ACC, CHOKE, TUNE (1 V/oct), MOD and MUTE.
- **Outputs**, on a bone plate: OUT and TRIG.
- A link light by the title: lit when a Hearm is at the left end of the
  row.

What a Hearm voice has that this has not: FM from a neighbour, CUTOFF
and CLICK, HOLD, the IN jack, the random loop (RANDOM, its target, its
length, SKIP, NEW and the RND output), and CV jacks for DECAY and each
knob (MOD stands for them: it goes to the first of the voice's own
knobs, and the menu can send it to any of the eight). These are what
makes a Hearm voice 10 HP wide.

Changing the voice keeps the knobs where they are. The lane, its length
and division, the ratchets and the sample (for the SAMPLE voice) are the
expander's own and are saved with it, so duplicating an expander
duplicates its part, and moving it along the row moves its part with it.

## The lane

It is a ninth, tenth... lane of Hearm's sequencer, and does what Hearm's
lanes do:

- A pattern of eight steps for each of Hearm's four patterns. The
  buttons show and edit the pattern Hearm has on show. A set step is
  lit; the step playing is red.
- Right-click a step for its ratchet, once to eight times, spaced as
  Hearm spaces them.
- Length and division in the module's menu, written in red under the
  voice's name when either is set (1-5, /2), as on Hearm.
- SWING, RUN, RESET, the clock, CHAIN and a waiting pattern are all
  Hearm's and are followed.
- Hearm's REC: a hit played on the expander's HIT button or TRIG jack
  while REC is on is put on the lane's nearest step.
- Hearm's menu entries Copy this pattern to, Clear this pattern and
  Take the ratchets off this pattern act on the expanders' lanes too.
- MUTE, while high, leaves the lane's steps out; TRIG and HIT still
  play the voice.

Hearm's own Randomize and Initialize are Rack's and act on Hearm alone;
each expander answers to its own.

The lane reads down where Hearm's read across, so a step of Hearm's and
the same step of an expander are not in line. Expanders side by side are
in line with each other, row for row.

## What it shares with Hearm

| Of Hearm's | What the expander's voice does |
|---|---|
| The mix | It is in it, placed by its PAN, unless its OUT is plugged, as with Hearm's voices. So the band-pass filter and OVERLOAD act on it |
| SOLO | One solo across all twelve voices: any solo on, on Hearm or an expander, leaves only the soloed voices |
| DUCK | Each kick pushes it down, in the mix and at its OUT. The menu can stand a voice outside the duck |
| SAG | Every hit draws on Hearm's supply, by a share set for each voice below, and a low supply plays it lower, shorter and quieter |
| MISFIRE | Its triggers go wrong by Hearm's amount, each expander by its own dice |
| DROPOUT | Its output has the bad contact, by Hearm's amount |
| The AMOUNT jack and REFILL | As they act on Hearm |

Hearm's FM stays a ring of its own four voices. The expanders are not
in it.

Hearm's panel does not change, and it gains no controls: a patch saved
by any earlier Hearm opens as it did. The one thing Hearm gains is AGE
in its RUST knobs' lists (see **RUST, and AGE**).

## Away from Hearm

With no Hearm at the left end of its row (or as a ninth expander), the
lane is dark and does nothing, and the module is a drum voice played
from TRIG, ACC and HIT, heard at OUT. There are no faults and no duck.
With Hearm bypassed it is the same.

## The voices

Each has the eight knobs. TUNE is 1 V/oct either way from the pitch
given, by the knob and the jack. DECAY is the time the hit takes to
fall by 60 dB. The three of the voice's own are named here; no name is
longer than six letters, so that it fits beside its knob.

A new expander is STRUCK.

### STRUCK: a thing hit

Eight ringing modes, each a sine that dies at its own rate, started
together by the blow.

| Knob | What it does |
|---|---|
| TUNE | The size of the thing: the lowest mode, 110 Hz at rest |
| DECAY | How long it rings: 40 ms to 12 s for the lowest mode |
| STUFF | What it is made of: wood (the higher modes die within milliseconds), through glass, to metal (every mode rings nearly as long as the lowest) |
| SHAPE | Where the modes lie: a bar (1, 2.76, 5.40, 8.93, 13.34, 18.64 times the lowest and on), through a skin (1, 1.59, 2.14, 2.30, 2.65, 2.92), to a plate, whose modes lie close and uneven. Between two, the modes slide from one set to the other |
| BLOW | What it is hit with and how hard: felt (the higher modes are hardly started) to a hammer. Past the middle the blow also bends it: the pitch starts up to a fourth sharp and settles as the ring dies, as a thin sheet does when struck hard, and some of the low modes' strength goes up into the high ones |

At one end a woodblock, a log, a thumb piano's tine; at the other a
girder, an oil drum, a sheet of steel. SAG share 0.25.

### GRIT: many small things

One hit is many grains scattered through its length, each a click, a
tick of noise or a small ping. The dice are the voice's own.

| Knob | What it does |
|---|---|
| TUNE | The grains' pitch: where each one's filter sits, 1.2 kHz at rest. Each grain is drawn a little off it |
| DECAY | How long the scatter lasts: 10 ms to 6 s |
| THICK | How many: 3 grains to about 400 |
| GRAIN | What each is: a bare click, through a tick of noise, to a ping that rings |
| FALL | How they are spread in time: all near the start and thinning (a thing dropped), through even (a shake), to gathering towards the end (a thing poured, or a hit played backwards) |

A chain dropped, gravel, rivets, a ratchet; a shaker, a rain stick, a
clap of many hands. SAG share 0.15.

### ARC: a fault in the mains

A burst of mains hum with sparks on it.

| Knob | What it does |
|---|---|
| TUNE | The hum's pitch: 50 Hz at rest |
| DECAY | How long the fault lasts: 20 ms to 5 s |
| BUZZ | The hum's edge: a sine, through the rasp of a rectifier (the hum folded, so it sounds an octave up), to a hard buzz |
| SPARK | Crackle: how many sparks jump, and how loud against the hum. Each is a click with a short ring high up |
| FLICK | The arc catching and letting go: at nothing it burns steadily; further round it stutters, faster and more raggedly |

SAG share 0.3.

### MOTOR: a sound made of its own rhythm

A train of pulses whose rate moves through the hit, or air through a
valve at that rate.

| Knob | What it does |
|---|---|
| TUNE | Its speed at full: 4 to 400 pulses a second, 40 at rest. Low, it is a rhythm inside the hit; high, a pitch |
| DECAY | How long it runs: 30 ms to 8 s |
| RUN | Which way the speed goes: left of the middle it starts at full and runs down, to a stop at the far left; in the middle it holds; right of it, it starts from stopped and spins up |
| AIR | What each pulse is: a hard tick (a ratchet, a relay), through a dull knock (a piston), to a breath of noise (a valve, a compressor) |
| TEETH | How ragged it is: at nothing the pulses are even; further round some are weak and some are missed, the same ones each time round |

A drill, a ratchet, a winch running down, a piston, steam. SAG share
0.3.

### BOX: the small sounds of a rhythm box

Six sounds on one knob, each made the simple way such machines made
them.

| Knob | What it does |
|---|---|
| TUNE | The sound's pitch |
| DECAY | Its length: 10 ms to 2 s |
| KIND | Rim (a click through two tuned filters), clave (one short high sine), cowbell (two square waves through a band-pass), tambourine (jingles: bright noise, struck several times close together), guiro (a scrape: a run of ticks that speeds up), maracas (a puff of high noise with a soft front). Six steps |
| TONE | Where its filter sits: dull to bright |
| BODY | How much of the sound is the ringing part and how much the click at its front |

SAG share 0.1.

### DUST: clicks, and the noise under a record

A click through a filter that can ring, and a bed of crackle and hiss
that the hits move.

| Knob | What it does |
|---|---|
| TUNE | The click's pitch: its filter, 2 kHz at rest |
| DECAY | How long the click rings, when RING lets it: 2 ms to 1.5 s |
| RING | A bare click, through a tick, to a ping at TUNE |
| DUST | The bed: none, then crackle and a little hiss, louder and thicker further round |
| OPEN | What a hit does to the bed: left of the middle the bed ducks under each hit and comes back; right of it the bed is shut and each hit lets it through for the length of DECAY |

The bed is the one part of any voice here that sounds without a
trigger. It sounds while Hearm is running, and always when the expander
is on its own. SAG share 0.05.

### THUD: a blow heard from far off

A low boom, with what distance and a wall do to it.

| Knob | What it does |
|---|---|
| TUNE | Its pitch: 45 Hz at rest |
| DECAY | How long the boom lasts: 60 ms to 6 s |
| FAR | Distance: near, it has a knock at its front and some top; far, the front is slow, the top is gone and the sound arrives a little after its trigger (up to 60 ms) |
| ROOM | The space it is in: none, to a large hard room, as a few early echoes and a short tail made in code |
| WEIGHT | A knock on a door, through a dropped crate, to something felt more than heard |

SAG share 0.35.

### SAMPLE: one sound of your own

One WAV or AIFF file, chosen in the module's menu.

| Knob | What it does |
|---|---|
| TUNE | Its pitch, by playing it faster or slower |
| DECAY | A fade over the hit: 10 ms, to the whole of what is played |
| START | Where in the file the hit begins |
| SPAN | How much of the file from there is played: a sliver, to all of it |
| DROP | The speed falls through the hit, as a tape does when it is stopped: none, to a stop by the end |

The file is read as Snæd reads its sample, is saved in the patch by its
path, and plays in mono. With no file it is silent. SAG share 0.2.

## RUST, and AGE

The seventh knob is Hearm's RUST, and right-click chooses what it is, as
on Hearm: RUST, CHORUS, FLANGE or PHASE. There is now a fifth,
**AGE**: the top filtered off (from 20 kHz down to 1.5 kHz at full), a
tape's soft saturation, a slow waver in pitch, and hiss that rises with
the hit and falls with it. RUST is the bright crunch of a low sample
rate; AGE is the dull, soft one.

BOX, DUST, THUD and SAMPLE start with the knob as AGE; STRUCK, GRIT, ARC
and MOTOR with it as RUST. Changing the voice does not change what the
knob is once it has been chosen by hand.

AGE is added to the shared damage code, and Hearm's four voices have it
too: it is a fifth entry in each RUST knob's list on Hearm. A Hearm
voice with AGE not chosen sounds exactly as it does now.

## Controls and jacks

| Control | Range | At rest |
|---|---|---|
| Voice | STRUCK, GRIT, ARC, MOTOR, BOX, DUST, THUD, SAMPLE | STRUCK |
| TUNE | 2 octaves either way | middle |
| DECAY | per voice | middle |
| The voice's three | 0 to 1 | per voice |
| DRIVE | clean to overdriven, as Hearm's | 0 |
| RUST (or AGE, CHORUS, FLANGE, PHASE) | none to full | 0 |
| LEVEL | as Hearm's | 0.8 |
| PAN | left to right | middle |
| HIT, SOLO | buttons | off |
| Eight steps | on or off, in each of four patterns | off |

| Jack | What it is |
|---|---|
| TRIG in | Plays the voice |
| ACC in | How hard, 0 to 10 V, read at each hit; unplugged, full |
| CHOKE in | Shuts the voice in 5 ms |
| TUNE in | 1 V/oct, added to the knob |
| MOD in | 0 to 10 V across a knob's range, added to it: the voice's first knob, or the one chosen in the menu |
| MUTE in | While high, the lane's steps are left out |
| OUT | The voice alone; plugging in takes it out of Hearm's mix |
| TRIG out | A pulse for each hit that sounds |

Menu: the voice; length and division; what MOD goes to; Stands outside
the duck; Load sample (SAMPLE only); Clear the lane.

## Panel

7 HP (105 px), dark, with the plugin's usual title and rule, drawn like
Hearm. The lane's buttons are Hearm's step buttons at Hearm's spacing
(26 px), in a column near the left edge. The eight knobs are Hearm's
knob, in two columns staggered against each other so that each has its
name above it. Below them HIT, SOLO and PAN in a row, then the six
inputs in two rows of three, then the bone plate with the two outputs.
The voice's name is in a small dark screen under the title, in the
plugin's screen style. No background print in this draft.

## Engine and tests

- `src/drum/Hearm.hpp` and `.cpp` (no Rack code): one lane taken out of
  `Sequencer` as a piece that both Hearm and the expander use, so that a
  lane is the same code wherever it is; AGE added to `Damage`.
- `src/drum/HearmVoices.hpp` and `.cpp` (new, no Rack code): the eight
  voices, each taking `hearm::Settings` and giving one sample.
- `src/Hearm.cpp`: Hearm reads the row, adds the expanders' sound to the
  mix, counts their solos and their draws on the supply, and puts out
  the clock, the pattern, the swing, the duck, the droop and the faults'
  amounts. The expander module and its widget go in the same file, as
  with Endebyrdnes.
- `res/HearmExpander.svg`, slug `HearmExpander`, tags Expander and Drum.

Tests, in `test/test_hearm.cpp`, a new `test/test_hearmvoices.cpp`, and
in Rack:

- Hearm with no expander and AGE not chosen gives what it gives now,
  sample for sample, and a patch from release 2.4.0 opens and plays as
  it did;
- a lane on its own, fed Hearm's clock, plays the steps Hearm's own lane
  would, for every length and division, with ratchets and swing, through
  a chain and a waiting pattern;
- each voice: silent before a hit; within its level; gone by DECAY's
  time; TUNE tracks 1 V/oct where the voice has a pitch; each of its
  three knobs changes what it says it changes, measured (STRUCK's modes
  at the ratios given, BOX's cowbell at its two pitches, MOTOR's rate
  falling or rising with RUN, THUD's delay with FAR, and so on);
- GRIT, ARC and MOTOR's TEETH: the same seed gives the same hit;
- AGE at nothing leaves the sound alone, and at full takes the top off
  by what it says;
- with Hearm: an expander's voice is in the mix and leaves it when its
  OUT is plugged; a solo on either silences the other; a kick ducks it;
  its hits drain the supply and a drained supply lowers it; REC puts a
  hit on its lane; copying and clearing a pattern on Hearm reach it;
- eight expanders in a row all play on the same sample as each other; a
  ninth is a voice on its own;
- one expander moved out of the row and back keeps its lane;
- the cost of each voice, and of Hearm with eight.

## Limits to say plainly

- An expander's voice is one sample behind Hearm's own at its OUT, and
  two in Hearm's mix.
- It has no random loop, no FM, no filter of its own and no HOLD.
- The lane reads down, Hearm's read across.
- SAMPLE holds one file, in mono, and a patch finds it by its path.
- The voices are made in code (but for SAMPLE) and are not recordings of
  the things they are named for.
- I cannot listen. Every range here is a first value, set by reckoning.

## Later, not in this draft

- The random loop for an expander's voice, in the menu.
- A new expander taking the first voice not yet in its row.
- A 6 HP version with smaller knobs, or a wider one with the random
  loop: both were offered and 7 HP was chosen.
- A voice that ducks the others, as the kick does.
- More voices on the same frame.
- A second sample, or a sample chosen by a voltage.

## Open

The nine questions are answered (see **Decided**). The plate's modes are
settled in **As built**. Nothing is open but the ranges, which are first
values.

## As built

Built on 2026-12-31. Slug `HearmExpander`, 7 HP, in `src/Hearm.cpp` with
Hearm, panel `res/HearmExpander.svg`. The voices are in
`src/drum/HearmVoices`, tested in `test/test_hearmvoices.cpp`; AGE, the
lone lane and the draw on the supply are in `src/drum/Hearm`, tested in
`test/test_hearm.cpp`.

As the draft has it, with these differences and choices of mine:

- **Reading along the row holds.** Hearm writes one message a sample
  and each expander reads it for itself; each expander writes one and
  Hearm reads them all. In Rack, driven a sample at a time, the first
  expander and the eighth play on the same sample, one after Hearm, and
  an expander's OUT is in Hearm's mix the sample after. The fallback of
  handing messages from neighbour to neighbour was not needed.
- **The lane is written beside Hearm's sequencer, not taken out of it.**
  `Lane` in `src/drum/Hearm` does for one lane what `Sequencer` does for
  its four, and a test plays the two side by side through every length,
  division, ratchet, chain, waiting pattern and REC and finds them the
  same. `Sequencer` itself is untouched, so Hearm's four lanes are
  exactly as they were.
- **Hearm's own sound is unchanged.** A fingerprint of its four voices
  over many settings, and of a long random run of its sequencer, is the
  same before and after. Hearm's panel picture is the same file, byte
  for byte.
- **The plate's modes are by formula**, not from a table: a sheet 1.3
  times as long as it is wide, held at its edges, whose modes go as
  m squared plus n squared over 1.3 squared. The lowest eight, as
  multiples of the first: 1, 2.115, 2.885, 3.974, 4.000, 5.859, 6.026,
  6.576. Two pairs lie close together, which is what makes a plate beat.
  The bar's are the free bar's (1, 2.757, 5.404, 8.933...) and the
  skin's the round membrane's (1, 1.593, 2.136, 2.295...).
- **Panel.** The steps are 24.5 px apart and the knobs 23.5 px, not
  Hearm's 26, to fit the rows under them. HIT and SOLO are beside the
  screen at the top with their names over them, not in a row under the
  knobs, and PAN is the third place of the outputs' row. The lane's
  length and division are written on the screen, beside the voice's
  name. Ratchets are a column of pips at the right of the step's button.
- **MOD's jack takes the name of the knob it goes to**, in red, when
  that is not the first of the voice's own.
- **MOTOR's TUNE** knob is a tenth to ten times (4 to 400 pulses a
  second) where the others are two octaves either way. Its TUNE jack is
  still 1 V/oct.
- **THUD's pitch** moves with WEIGHT: 84 Hz at nothing, 34 Hz at full,
  about 49 Hz where the knob rests. TUNE's tooltip follows it.
- **AGE.** The tape's ceiling brings a quiet sound up by about twice at
  full (a push of three was tried and was more loudness than damage).
  Its delay grows with the knob, 4 ms on average at full, so that a
  touch of AGE is a touch. Its waver is up to half a semitone either way
  at full. The tape runs only while there is sound on it, so hits
  through AGE are not sample for sample alike, where hits through
  CHORUS, FLANGE and PHASE are.
- **Put the knobs where this voice rests** is in the menu, since
  changing the voice keeps the knobs and a voice can then come up
  nearly silent (SAMPLE with SPAN at nothing).
- **DUST.** Its click takes the whole of its accent going in. Its bed is
  not shut by CHOKE, draws nothing from the supply and is not a hit.
  DECAY also sets how long a hit holds the bed down or open, never under
  80 ms.
- **SAMPLE** reads a file with the reader Snæd has. A stereo file's two
  sides are added at half size. The patch keeps the path; a file that
  has gone is named as missing and its place kept.
- **A bypassed expander** in the row is silent and those beyond it still
  reach Hearm. It still counts as one of the eight.
- **Hearm's pattern lights and Copy to the next empty pattern** count a
  pattern with steps only in an expander's lane as one with steps in it.
- **SOLO is left out of Rack's Randomize** on the expander.
- **The supply's shares** are as drafted: THUD 0.35, ARC and MOTOR 0.3,
  STRUCK 0.25, SAMPLE 0.2, GRIT 0.15, BOX 0.1, DUST 0.05.

Checks, all by numbers (I cannot listen):

- `test/test_hearmvoices.cpp`: 283 checks. Each voice silent before a
  hit and after it, finite and within its level at every corner of its
  knobs and at 44.1 and 96 kHz, quieter for a soft hit, longer for more
  DECAY, silent 6 ms after a choke; and each knob doing what it says
  (STRUCK's modes where a bar's are, ARC's hum at 50 Hz and an octave up
  when folded, MOTOR at 40 pulses a second and running down or spinning
  up, the cowbell's two squares, the tambourine struck three times, the
  guiro speeding up, DUST's bed ducking and opening, THUD arriving late,
  SAMPLE playing the file as it is).
- `test/test_hearm.cpp`: 714 checks, of which the new ones are AGE and
  the lone lane against the sequencer's.
- In Rack, Hearm with nine expanders, driven a sample at a time: 83
  checks. The row and the ninth; the mix a sample behind; the lane
  against Hearm's kick lane with swing, ratchets, a chain, a length and a
  division (98 hits, each one sample after the kick's); MUTE, a stop and
  RESET; the step buttons and Hearm's three menu entries; REC; SOLO both
  ways; DUCK and standing outside it; SAG, MISFIRE and DROPOUT; each
  voice through the module; TUNE, MOD and CHOKE; DUST's bed with RUN; a
  WAV file written, loaded, played, saved with the patch and gone
  missing; AGE on Hearm's kick; Hearm bypassed, and an expander bypassed;
  a click on the screen.
- Hearm's own test in Rack: 172 checks, as before.

Loudness of a plain hit at LEVEL 0.8, for setting the ranges by ear
later: STRUCK 3.9 V peak, GRIT 4.2, ARC 3.8, MOTOR 4.7, BOX 3.6 (the
cowbell), DUST 5.1 (a bare click), THUD 3.3, SAMPLE as the file.
