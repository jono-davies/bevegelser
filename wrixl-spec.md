# Wrixl: spec

A module for the Raskeld Modular plugin: a group of resonant filters
that stand on one bridge and pass energy to one another through it. A
filter that is ringing sets its neighbour ringing; the ring goes to and
fro between them; a hit dies quickly and then hangs on. Sound can pass
through it, or it can be struck.

*Wrixl* is Old English for an exchange, a turn, a giving to and fro
(*wrixlan*, to exchange). That is from my memory of the dictionary; I
have not opened its entry. Its subtitle is KINDRED FILTERS.

The questions the draft ended with were put to the user and answered
(see **Decided**), and the module is built: see **As built**, which
says where it differs from the rest of this page. The rest is the
draft as it stood.

## Decided

On 2026-12-28 the user said:

> And idea for the list which will need some research, I'd like to try
> and do something with a filter module, potentially a group of linked
> filters? I'd be interested in your research as to what can be done
> with filters.

I put four directions to them and mentioned research on filters
coupled so that energy passes between them. They said:

> I like the sound of the research you mention, especially beating and
> two stage delays, tell me more about what we could do with that?

and, shown what a module could do with it:

> Draft it

So the module is about coupling: beating and two-stage decays first.

Then, the same day, the draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| The name: Wrixl, Samod or Sibb? | **Wrixl** |
| The subtitle: COUPLED FILTERS, SYMPATHETIC FILTERS or KINDRED FILTERS? | **KINDRED FILTERS** |
| How many notes: six, four or eight? | **Six** |
| Filters to a note: two or three? | **Two** |
| How the notes are tuned? | **A root, a set and SPREAD**, with a polyphonic cable for notes of the user's own |
| Stereo? | **A to the left, B to the right** |
| As it comes? | **Ringing and beating** |
| CLIMB in the first build? | **In, at nothing** as it comes |
| The jacks for each note? | **All four**: STRIKE, OUT, LEVEL and SWAY |

I had recommended COUPLED FILTERS for the subtitle; the user chose
KINDRED FILTERS. The other eight were as I recommended.

Everything else here, every control and every number, is mine.

## What coupling is

Two bells of the same note on one beam do not ring as two bells. Each
moves the beam a little and the beam moves the other, and the pair has
two ways of moving: together, and against each other.

- If the beam is **springy**, the two ways have slightly different
  pitches, and a ring that starts in one bell passes over to the other
  and comes back, over and over. That is beating with nothing detuned.
- If the beam is **lossy**, moving together shakes it and loses energy
  fast, while moving against each other hardly shakes it and loses
  little. A hit sets both ways going: the first dies quickly and the
  second hangs on. Piano makers know this as the prompt sound and the
  aftersound of a note's two or three strings.
- If the two are **tuned a little apart**, the two things mix: close
  enough, and the pair pulls into one pitch with the two decays and no
  beat; further, and it beats while it dies.
- Tuned toward each other, their pitches **push apart** and will not
  cross.
- One that is fed nothing rings because the other does.

None of that happens between filters tuned far apart: a tie of this
kind only joins filters whose pitches are within about the tie's own
rate of each other. That decides the shape of the module.

## What it does

**Six notes, two filters to a note.** Each note is a pair of resonant
band-pass filters, A and B, tuned alike or nearly. All twelve stand on
one bridge. The bridge is what joins them: within a pair always, and
between notes whenever two notes are brought close.

**TUNE, NOTES, SPREAD.** TUNE is the root, with a V/OCT jack, and the
whole group follows it. NOTES chooses where the six notes stand over
the root: the harmonics 1 to 6, the odd harmonics, octaves and fifths,
a major chord, a minor chord, fourths, a pentatonic, a cluster. A
polyphonic cable at the NOTES jack gives the notes their own pitches
in place of that. SPREAD draws the notes in or out: at nothing all
twelve filters are on the root, one thick course; half way they stand
as NOTES says; at full they are twice as far apart. As notes pass
close to one another their pitches push apart and the ring passes
between them.

**NEAR** is how far B is tuned from A in every pair, from the same
pitch to a semitone above.

**RING** is how long a filter rings by itself: from 5 ms, where the
module is twelve gentle band-passes colouring what goes through, to a
minute.

**TIE** is how strongly the filters are joined to the bridge, from not
at all, where they are twelve separate filters, upward. It is marked
as a rate, from once in twenty seconds to thirty times a second. With
a springy bridge it is how often the ring goes from A to B and back.
With a lossy bridge it is how quickly the pair dies when it moves
together, over and above RING: the length of the prompt sound, with
RING the length of the aftersound.

**BRIDGE** is what the bridge is made of: springy at the left, lossy
at the right, both between. Left is to and fro. Right is prompt sound
and aftersound.

**CLIMB** makes the bridge give unevenly: easily to a small push and
stiffly to a hard one, and not alike both ways. Then what passes
through it is no longer only at the pitches that went in. A note rung
hard hands energy to the note at twice its pitch, and two notes
together to the note at the sum of theirs, if a note stands there; so
with NOTES on the harmonics a hard blow on the lowest climbs the
series after the strike, as a gong blooms. It is loudness that does
it: a quiet sound does not climb. With it the pitch of a hard-rung
note bends up a little and settles as it dies.

**FEED** is how the sound or the blow is shared in each pair: to A
alone at the left, to both alike at the right. To both alike sets the
pair moving together: with a lossy bridge that is mostly prompt sound.
To A alone is half together and half apart: the prompt sound and the
aftersound in equal parts, or with a springy bridge the fullest to and
fro.

**HEAR** is which of each pair is listened to at the mono and the
note outputs: A, both, or B. Fed at A and heard at B, a sound arrives
late and swells.

**In stereo** the A filters are at OUT L and the B filters at OUT R,
so the to and fro is heard as the ring crossing from side to side.

**STRIKE** is a blow with no sound coming in: a button and a trigger
jack for all six notes, and a trigger jack for each. A trigger's
height is how hard, 10 V the hardest. **DAMP** is a gate: while it is
high a hand is on all of them and they die in a few hundredths of a
second.

**What comes out, for each note.** OUT, the note's pair. LEVEL, how
much the pair is ringing, 0 to 10 V: the shape of the two-stage decay
as a voltage. SWAY, which of the two has the ring, 5 V when it is all
in A and -5 V when it is all in B: the to and fro as a voltage, slow,
and tied to the sound. **BRIDGE** out is how hard the bridge itself is
moving, 0 to 10 V.

**TILT** leans the feed toward the low notes or the high. **IN** is
how hard the sound is driven in, which matters once CLIMB is up.
**MIX** is the sound as it came against the filters.

## What goes in and what comes out

In: IN L, IN R (R to the right side's dry sound only; the filters
hear both together), V/OCT, NOTES (polyphonic), STRIKE, STRIKE 1 to
6, DAMP; CV for SPREAD, NEAR, RING, TIE, BRIDGE, CLIMB (added to the
knob, 10 V across it).

Out: OUT L, OUT R; OUT, LEVEL and SWAY for each of the six notes;
BRIDGE.

## Controls

| Control | Range | As it comes |
|---|---|---|
| TUNE | C1 to C6 in semitones | C3 |
| NOTES | eight sets | the harmonics 1 to 6 |
| SPREAD | all on the root, to as NOTES says, to twice that | as NOTES says |
| NEAR | the same pitch to a semitone apart | 4 cents |
| RING | 5 ms to 60 s | 4 s |
| TIE | none, then once in 20 s to 30 times a second | twice a second |
| BRIDGE | springy to lossy | half way |
| CLIMB | none to full | none |
| FEED | A alone to both alike | A alone |
| HEAR | A, both, B | both |
| TILT | toward the low notes or the high | level |
| IN | nothing to four times | as it comes in |
| MIX | the sound as it came to the filters alone | the filters alone |
| STRIKE | a button | |

As it comes it rings and beats, since the user does not want ranges or
defaults that are hard to hear. Every figure is mine and is a first
value.

## Screen

A line of pitch from low to high with a mark for each of the twelve
filters where it is tuned, the pair of a note side by side, each
mark's height how much it is ringing; so the to and fro is seen as two
marks trading height, and notes drawn together by SPREAD are seen
closing and pushing apart. Under it a line for the bridge's motion.
Figures: the root, the set of notes, the tie as a rate, and what the
bridge is.

## Panel

About 38 HP, black with a bone plate for the outputs, as the others
are. The screen above; a row of knobs with their jacks; then six
columns, one a note, each with its STRIKE, OUT, LEVEL and SWAY.

## What is its own, and what was looked at

Looked at, 2026-12-28, by searches of makers', sellers' and reviewers'
pages. No manual was read.

- **Filters linked by spacing**: Mannequins' Three Sisters (three
  filters moved together and pushed apart, as a crossover or as
  formants), Make Noise's QPAS (four filter cores, their peaks
  spread), Bastl's Ikarie (two cores and the difference between
  them).
- **Linked by a scale**: 4ms's Spectral Multiband Resonator, six
  band-passes on the notes of a scale with rotate, spread and morph;
  in VCV as Prism's Rainbow, a port of it.
- **Fixed banks**: Buchla's 296 and Verbos's Bark Filter, with a
  follower on each band; VCV's Spectra.
- **Blocks of filters to route**: Frap Tools' Cunsa and Blaknblu's
  Foxtrot.
- **Whole shapes morphed**: Rossum's Morpheus.
- **In VCV** a few searches found no module of filters joined in this
  way. I cannot say none exists, and Wrixl is not to be described as
  the only or the first of its kind.

What the module rests on is old and open: coupled strings, as
Weinreich set them out for the piano in 1977, which I know from
Julius Smith's pages and a lecture of Weinreich's at KTH, found by
search. Two recent papers build filters that pass energy between
modes for gongs and cymbals (Poirot, Bilbao and Kronland-Martinet,
DAFx 2023 and EURASIP 2024). **I have not read them**: neither would
load, and I have only what a search showed of their abstracts. So the
arrangement here is mine, from the physics, and CLIMB in particular
is my own guess at a way to the same end and not their method.

In the plugin its nearest relative is Resonans, whose strings ring
each by itself. Wrixl is about what passes between.

Sources:

- Julius Smith, "Coupled Piano Strings":
  https://ccrma.stanford.edu/~jos/CoupledStrings/Coupled_Piano_Strings.html
- Gabriel Weinreich, "The Coupled Motion of Piano Strings" (lecture):
  https://www.speech.kth.se/music/5_lectures/weinreic/weinreic.html
- Poirot, Bilbao and Kronland-Martinet, "A Coupled Resonant Filter
  Bank for the Sound Synthesis of Nonlinear Sources", DAFx 2023 (not
  read): https://dafx.de/paper-archive/details/GojFyRZ7MKka_EHIyIGKCA
- The same authors, "A simplified and controllable model of mode
  coupling for addressing nonlinear phenomena in sound synthesis
  processes", EURASIP 2024 (not read):
  https://link.springer.com/article/10.1186/s13636-024-00358-2
- Three Sisters: https://schneidersladen.de/en/mannequins-three-sisters
- Spectral Multiband Resonator:
  https://www.thomann.co.uk/4ms_spectral_multiband_resonator.htm
- QPAS: https://www.soundonsound.com/reviews/make-noise-qpas
- Ikarie: https://bastl-instruments.com/eurorack/modules/ikarie
- Bark Filter:
  https://www.perfectcircuit.com/verbos-electronics-bark-filter.html
- Cunsa:
  https://www.synthtopia.com/content/2023/07/13/frap-tools-cunsa-quadruple-analog-multimode-resonant-filter/
- Prism Rainbow:
  https://community.vcvrack.com/t/prism-rainbow-a-port-of-the-4ms-spectral-multiband-resonator-to-vcv/4705

## Engine and tests

`src/wrixl/` with no Rack code, `test/test_wrixl.cpp`.

**Each filter is a turning arrow.** A filter is one complex number
that turns at its pitch and shrinks at its rate of decay each sample,
with the sound added to it: the long-known coupled form of a two-pole
resonator. Its length is how much it is ringing, which is where LEVEL
and SWAY come from with no follower. Its real part is what is heard.

**The bridge is one sum.** Each sample the bridge's motion is the sum
of all twelve arrows. Every filter then has taken from it a share of
that sum, multiplied by one complex number, the tie, so the tie's
rate is the same for a low pair and a high one: its real part is the lossy bridge and its imaginary
part the springy one. TIE is that number's size and BRIDGE its angle.
The real part can only take energy out and the imaginary part only
moves it about, so with no sound coming in the whole can only die
down. The step is taken implicitly (the sum is one rank, so it is
solved exactly), so that holds at any setting and any sample rate.

**CLIMB** is a force of the bridge's real motion that is not in
proportion to it: a part by its square and a part by its cube, pushed
back into every filter. It is the slope of a hill the bridge sits in,
so by itself it passes energy and makes none; but a step of time can
make a little, so the test below holds it and the outputs have a soft
limit.

**Strike** is one short fixed pulse, the same every time. Nothing in
the module is by chance.

Tests would hold it to:

- TIE at nothing: twelve separate filters, each at its pitch to a
  cent, dying at RING's rate.
- Springy bridge, a pair tuned alike, A struck: the ring is all in B
  after half TIE's period and all in A again after the whole of it,
  at a low note and a high one alike.
- Lossy bridge, a pair tuned alike, A struck: two rates of dying, the
  second RING's and the first faster than it by TIE's rate.
- Struck both alike on a lossy bridge: the fast rate only.
- NEAR small on a lossy bridge: one pitch and no beat; NEAR larger:
  a beat at the rate reckoned.
- Two notes brought together by SPREAD: their pitches never closer
  than the tie makes them.
- A fed nothing rings when its neighbour is struck, and does not with
  TIE at nothing.
- With no sound coming in, the whole energy never rises, at every
  setting of TIE and BRIDGE; and with CLIMB, never by more than a set
  hair.
- CLIMB: the lowest note struck hard on the harmonics, the note at
  twice its pitch rises after the strike and peaks later; struck
  softly, in far smaller share; with CLIMB at nothing, not at all.
- LEVEL and SWAY against the arrows' lengths; the stereo sides; HEAR.
- DAMP's time; every pitch against V/OCT and a polyphonic cable.
- Whatever comes in, what goes out is a number and within its limit.
- What it costs.

## Limits to say plainly

- A tie joins only filters tuned close. Across notes that stand far
  apart nothing passes but by CLIMB, and CLIMB needs loudness.
- With a pair tuned alike on a springy bridge, the two filters summed
  do not beat: the ring goes from one to the other and their sum is
  steady. The to and fro is heard in stereo, at A or B alone, and at
  SWAY; or turn NEAR up.
- Each filter is one partial. It is not a string with harmonics.
- CLIMB is the least sure part. It may want its law changed once it
  is heard, and it is the part I could not check against the papers.

## As built

Built 2026-12-28: `src/wrixl/Bank.hpp` and `.cpp` (the filters, no
Rack code), `src/Wrixl.cpp` (the module), `res/Wrixl.svg`,
`test/test_wrixl.cpp`. 38 HP. It has every control, jack and output of
the table above, and no menu.

**Where the engine differs from the plan.**

- **The tie's step is exact, not implicit.** Each sample every filter
  turns and shrinks by itself; then the sum of the twelve, which is
  the bridge, is turned and shrunk by the tie for one sample's time,
  exactly, and each filter is moved by a twelfth of the change. What
  is not in the sum is not touched. With no sound coming in the sum of
  the squares of the twelve lengths cannot rise from one sample to the
  next, and the test holds it to that at sixty settings, changed as
  they ring.
- **A blow is not a pulse.** It sets the filter off directly, in the
  phase at which what is heard starts from nothing. The hardest is
  5 V of ring, shared between A and B as FEED says with the power
  kept the same.
- **What is heard of a filter** is its band-pass, made exact for a
  sample's step, so a steady voltage gives nothing at any RING.
- **How hard the sound is fed.** A tone at a filter's pitch comes out
  as it went in for a RING of half a second or less. A longer ring is
  fed harder by the root of how much longer (8 s: four times), so that
  noise comes out about as loud at any RING from half a second up.
- **CLIMB's law.** With x the bridge's real motion in units of 5 V,
  every filter alike is pushed by CLIMB squared times
  5 · (20x² + 20x³) / (1 + x²/9) volts a second. It is the slope of a
  hill, so it passes energy and makes none but by the size of the
  step: with all six struck their hardest and CLIMB full the whole
  energy, the bridge's with it, was never more than 2% over where it
  began, at twelve settings. Each filter is also held to 40 V.
- **The outputs.** The six notes are summed at four tenths. Sound
  outputs are straight to 6 V and bent from there, never past 10 V.
  LEVEL is 1.4 times the length of the pair, 7 V for the hardest blow.
  BRIDGE is seven tenths of the length of the sum, smoothed over
  10 ms. DAMP is 60 dB in 30 ms. A trigger's height is the most it
  reaches in the third of a millisecond after it rises.

**Measured.** By numbers; I cannot listen.

- Untied, each of the twelve is at its pitch to 0.05 cent, at every
  set, at 44.1 and 96 kHz, and a filter alone falls 30 dB in half of
  RING's time to 0.05 dB.
- Springy bridge, pair alike, A struck: over 98.5% of the ring is in B
  after half TIE's period and over 97% back in A after the whole, at
  roots of C1, C3 and C6 and at TIE 0.5 and 2 a second.
- The pair's two pitches are apart by the root of TIE's rate squared
  and the untied difference squared, to 1.5%, so never under TIE's
  rate. That is with the other notes far off. On the harmonics at a
  low root they are near enough to quicken it: TIE at 4 a second gave
  4.29 at C3 and 5.36 at C1. **The rate is not quite the same at low
  and high roots**, which the plan said it would be.
- Lossy bridge at 2 a second, RING 4 s, A struck: the part moving
  against dies at RING's rate, the part moving together faster by
  12.6 nepers a second (60 dB in 0.48 s). Struck both alike, only the
  fast rate. NEAR at 4 cents: one pitch, to 0.002 Hz, and the ring
  never rises. NEAR at 60 cents: beats at the reckoned rate to 2%.
- As it comes (BRIDGE half way, NEAR 4 cents, TIE 2 a second, RING
  4 s) a blow to all six is 60 dB down in 3.7 s at the lowest note,
  3.0 s at the third and 2.0 s at the highest: the lossy half of the
  bridge shortens the ring where the pair is tuned further apart in
  cycles than the tie can hold.
- One filter struck with all twelve on one pitch: each of the others
  comes to a sixth of the blow. A cluster drawn in to under a cycle
  between notes passes the ring to the next note.
- CLIMB full, the lowest of the harmonics struck its hardest: the note
  at twice its pitch comes to 0.92 V; a quarter of the ringing is in
  the notes above at 180 ms and 17% at 100 ms. Struck a tenth as hard:
  0.44% at 100 ms, and 17% after two seconds with RING at 8 s, so a
  quiet ring climbs too if it lasts. The struck note is 9 cents sharp
  in its first 50 ms on the harmonics and 5 on the cluster.
- A minute of every control and input at once, with voltages that are
  not numbers among them: every output a number and within its limit.
- Cost: 0.23% of one core at 48 kHz.

**Checks.** `make -C test wrixl`: 67 checks, none failed; all 27
suites pass. In Rack, the self-test: 27 checks, none failed. The panel
was rendered and looked at.

## Later, not in this draft

- Three filters to a note.
- The filters tied by springs in pitch as well: one led and the rest
  following with weight, from the first list of directions.
- A hand on A only, so that B gives the ring back when it lifts.
- TIE's rate held to a clock.
- A bridge that rattles: meeting a stop one way, as a sitar's does.

## Open

- **By ear, all of it.** I cannot listen.
- **The two papers** are still unread. CLIMB's law is my own.
- **Every figure** is a first value: TIE's range, CLIMB's strength,
  how hard a long ring is fed, the level of the six notes together.
- **Loudness.** All six struck their hardest reach 6.4 V at OUT L in
  mono and 8.8 V in stereo, into the bend.
- **The dictionary's entry** for the name has not been opened.
