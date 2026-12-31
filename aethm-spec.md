# Æðm: spec

A module for the Raskeld Modular plugin: a choir, made of singers. Not one
blurred voice with a chorus on it, but up to sixteen singers to a part and
four parts, each singer with a pitch a little off the others', a vibrato
and a way in of their own, and lungs. They run out of breath. On a long
note they take turns to breathe, or all gasp together. Sung for a long
time without rest they tire and the whole choir sinks flat. It sings
vowels and a hum, no words.

*Ǽðm* is Old English for breath, by Bosworth-Toller's entry as a search
showed it ("a vapour, breath"); I did not open the full entry. Its
subtitle is BREATHING CHOIR. Where plain letters are needed (the slug,
file names) it is Aethm.

It was drafted, its questions were put to the user and answered (see
**Decided**), and it was built on 2026-12-27. **As built**, near the end,
says what was made and where it differs from what is written above it.

## Decided

On 2026-12-27, of the remembered ideas, the user said:

> choir voice is interesting, research that one

I researched it and put two directions: a choir of separate synthesised
singers who breathe and tire, or the simpler sound of a string machine's
choir (oscillators through one fixed vowel filter and an ensemble chorus).
The user chose:

> Breathing singers

And then, the first draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| What should it be called: Æðm, Chor or Sangere? | **Æðm** |
| The subtitle? | **BREATHING CHOIR** |
| How are the four parts played: four mono pairs of jacks, one polyphonic pair, or both? | **Four mono pairs** |
| Should the height of a part's gate say how loudly that part sings? | **Yes, by height** |
| How many singers to a part: sixteen sharing throats, eight with a throat each, or four? | **Sixteen, sharing** |
| As it comes, should the choir tire and sink without being asked? | **Off until turned up** |
| Singers' wander, vibrato and entries by chance, or the same every time? | **Chance** |
| Where should the sung vowels' figures come from? | **Read and choose** (at build, at their source, and written down) |

Then:

> Build it

And when it was built:

> I need an overall tune knob, no?

It did: as first built, 0 V at V/OCT was middle C and nothing on the
panel moved that. TUNE was added the same day.

And on 2026-12-31:

> for aedthm (I can't type it easily), can we add cv control over the
> number of singers?

A jack under SINGERS was added that day: see **As built**.

Everything else here, every control and every number, is mine.

## What it does

### The singers

There are four parts. Each part has a V/OCT jack and a GATE jack, and
sings one note at a time: while its gate is high its singers sing the note
at its V/OCT. SINGERS is how many there are to a part, from 1 to 16, so the
choir is from one voice to sixty-four.

A singer is a buzz at the note's pitch put through a mouth. The buzz is
brighter the harder they sing and has a little breath in it. The mouth is
five resonances, set by the vowel and by the size of the singer's throat.
That is the way Stefn's voice is made, and what a train of formant grains
(the method of IRCAM's CHANT) comes to; the engine is new, written for
many voices at once.

What makes sixty-four of them a choir and not a loud voice is how they
differ. What wanders is drawn by chance, so no two performances are the
same, but each singer keeps a character of their own: the third singer of
a part is always a little under the note, the fifth always late.

- **Pitch.** Each singer is off the note by an amount of their own, which
  wanders slowly. SCATTER is how far: none, a few cents, or a great deal.
  Measured choirs have singers of one section 25 to 30 cents apart, and
  listeners are said to take about 14 before it sounds out of tune, so the
  knob runs from a machine through a good choir and a real one to a
  congregation: 0 to 60 cents, 15 as it comes.
- **Finding the note.** On each new note the singers land scattered wider
  and then close in on each other. LISTEN is how soon: at once, or over
  some seconds, or hardly at all.
- **Vibrato.** Each has their own, at a rate of their own between about 5
  and 6.5 times a second, which begins a little after the note does.
  VIBRATO is how wide, from none.
- **Coming in.** They do not start together. ENTRY is how ragged: all on
  the gate, or spread over as much as 150 ms, and the same raggedness when
  they stop.
- **Throats.** Each singer's throat is a little larger or smaller than
  the next one's, so their vowels do not line up exactly. Low notes are
  sung by larger throats and high notes by smaller, and THROAT moves all
  of them: giants at one end, children at the other.
- **Where they stand.** The parts stand side by side and each part's
  singers are spread over its place. WIDTH is how wide the whole choir is.

When a part's V/OCT moves while its gate stays high, the singers slide to
the new note, each at their own speed. When the gate falls and rises, they
sing it afresh.

### The vowel

VOWEL goes from a closed-mouth HUM through OO, OH, AH and EH to EE, and
anywhere between, with a jack. Each singer's mouth takes a moment to get
there. A high note sung by a small throat loses its vowel, as a real
soprano's does: the harmonics are too far apart to draw the mouth's shape,
and all vowels come to sound alike. (As built this is partly put in: on a
note above a mouth's lowest resonance the mouth opens to the note. See
**As built**.)

LOUD is how hard they sing, with a jack: soft is quiet, dull and breathy,
loud is bright and uses breath faster. The height of a part's gate says
how hard that part sings beside the others: 10 V is all that LOUD allows,
5 V about half, down to the softest at 1 V. A gate is high from 1 V and
low again at 0.1 V, as everywhere in the plugin.

### Breath

Each singer has lungs. Singing empties them: LUNGS is how long a full
breath lasts at full voice, 3 s to 40 s (12 s as it comes), a little
different for each singer, and longer when they sing softly. A breath
takes about half a second, and while a singer breathes they are not
singing.

- **Staggered.** With TOGETHER at nothing, a singer who is getting low
  drops out, breathes and comes back in softly, and no more than a
  quarter of a part breathe at once. A note held for a minute never
  stops; it shimmers as singers leave and rejoin, and a part of two or
  three singers thins audibly each time.
- **Together.** With TOGETHER at full, when the first singer of a part
  needs a breath the whole part takes one. A long note is broken by
  gasps, at a period LUNGS sets.
- **Between,** singers follow their neighbours more or less, and the
  part breathes in clumps.
- **Rests.** When the gate is low the singers breathe. A rest of half a
  second fills them; a shorter one fills them partly. So music with rests
  in it never runs them out, and music without rests does.
- **BREATHE** (a button and a trigger jack) makes every singer breathe
  now. A trigger on the bar line is phrasing; triggers faster than the
  choir can sing are panting.
- **Running out.** A singer who cannot get a breath (too many are
  already breathing, or TOGETHER holds them) goes on to the end of their
  lungs: quieter, breathier, a few cents flat, and then they stop and
  must breathe. This is the plugin's sag, in lungs.
- **BREATH** is how much of this is heard: the breath in the tone, and
  the intake, which is a hiss through the open mouth. At nothing the
  singers breathe silently; at full the choir is as much air as note.

### Tiring

TIRE is how fast the choir tires. Tiredness builds while they sing and
goes while they rest. A tired choir sinks flat, all of it together; its
singers scatter wider, hold less breath and shake more. At nothing they
never tire, and that is how it comes: a new choir stays in tune until
TIRE is turned up. In the middle an unbroken two minutes puts them about a
semitone flat; at full it takes twenty seconds and goes as far as two
semitones.

**NOTE** (a button and a trigger jack) gives them the note again: the
pitch comes back up at once. It does not rest them, so a tired choir
starts to sink again straight away.

**FLAT** is an output: how far the choir has sunk, at 1 V/oct, so 0 V in
tune and -83 mV a semitone flat. Patched to the pitch of everything else,
the whole patch sinks with the choir and nothing sounds out of tune;
patched to nothing, the choir goes flat against the band.

## What goes in and what comes out

| In | What it is |
|---|---|
| V/OCT 1 to 4 | Each part's note, 1 V/oct, 0 V at middle C |
| GATE 1 to 4 | Each part sings while its gate is high, as hard as the gate is high: 10 V full |
| BREATHE | A trigger: everyone breathes now |
| NOTE | A trigger: the pitch comes back up |
| Jacks under VOWEL, THROAT, LOUD, SCATTER, VIBRATO and TOGETHER | CV, added to the knob: 10 V covers the knob |

| Out | What it is |
|---|---|
| OUT L, OUT R | The choir |
| PART 1 to 4 | Each part alone, mono |
| AIR | How full the lungs of the singers are, taken together: 0 to 10 V |
| GASP | A trigger when half or more of a part begin a breath together |
| FLAT | How far the choir has sunk, at 1 V/oct |

A part with no cable at its gate is silent. Part 2's V/OCT takes part 1's
when it has no cable of its own, and so on down, so one V/OCT and four
gates is four parts in unison coming and going.

## Controls

| Knob | What it does | As it comes |
|---|---|---|
| SINGERS | Singers to a part, 1 to 16 | 8 |
| VOWEL | HUM, OO, OH, AH, EH, EE and between | AH |
| THROAT | Every throat larger or smaller, 0.6 to 1.6 times | Middle |
| LOUD | How hard they sing | Three quarters |
| SCATTER | How far apart in pitch, 0 to 60 cents | 15 cents |
| LISTEN | How soon they close in on a new note | A third of a second |
| VIBRATO | How wide, none to a semitone either way | A sixth of a semitone |
| ENTRY | How ragged the starts and stops, 0 to 150 ms | 40 ms |
| LUNGS | How long a breath lasts, 3 s to 40 s | 12 s |
| TOGETHER | Breathing staggered, in clumps, or all at once | Staggered |
| BREATH | How much breath is heard | A little |
| TIRE | How fast they tire and sink | Nothing: they do not tire |
| WIDTH | How wide the choir stands | Three quarters |

BREATHE and NOTE are buttons with a jack beside each.

## Screen

The choir as it stands: four rows, one to a part, each singer a small
mouth. A mouth is open while its singer sings, rounder or wider with the
vowel, and sits a little above or below its row by how sharp or flat that
singer is, so SCATTER and LISTEN can be seen working. It is brighter the
fuller the lungs behind it. A singer who is breathing is shut and dim; one
at the end of their lungs is red. At the right: the vowel, how flat the
choir is in cents, and how tired.

## Panel

About 30 HP. Title ÆÐM, subtitle BREATHING CHOIR. The screen across the top. The thirteen knobs in two
rows: the singers and their voice (SINGERS, VOWEL, THROAT, LOUD, SCATTER,
LISTEN, VIBRATO), then how they come in, breathe and tire (ENTRY, LUNGS,
TOGETHER, BREATH, TIRE, WIDTH). The four parts' V/OCT and GATE jacks, with
BREATHE and NOTE. On the bone plate: OUT L and R, PART 1 to 4, AIR, GASP
and FLAT. Laid out at build: see **As built**.

## What is its own, and what was looked at

Looked at, on 2026-12-27, by search and not by ear:

- **In VCV Rack:** Frozen Wasteland's Vox Inhumana (a voice range, a
  timbre and a vowel under CV), PinkTrombone (a vocal tract; one module,
  one voice), Squinky Labs Formants and autodafe's Formant Filter. Forum
  users make choirs by patching these in polyphony, and one says a
  realistic choir needs a sampler and a real choir's recordings.
- **Hardware:** the 2hp Vowel (two algorithms, one of them formant
  grains; vowel and formant under CV), Xaoc's Sofia (an analogue
  oscillator on the formant-grain idea), the Modor formant filter, and
  the Roland VP-330's choir (the string section's oscillators filtered
  to an "aah", with a bucket-brigade ensemble after).
- **Methods:** IRCAM's CHANT and its formant wave functions; Csound's
  `fof`.
- **Measured choirs:** dispersion between singers of 25 to 30 cents (Jers
  and Ternström, as cited by others); listeners' tolerance of about 14
  cents (Ternström 1993, as cited; not read); pitch drift in
  unaccompanied choirs, said mostly to be downward but found to go both
  ways (the Open University's work); staggered breathing.

I found no module that is many singers. That is from a few searches and
is not a finding that there is none: it must not be described as the only
choir module or the first.

What would be its own: singers as separate things with lungs; breath as a
supply that runs out, with staggered and together breathing between one
knob's ends and a trigger to breathe; the choir tiring and sinking, with
the sinking given out as a voltage the rest of the patch can follow; the
gasp as a trigger; the screen.

No code, table, name or panel of another maker's is to be used. The
resonances of sung vowels are measurements and published in several
places. At build they are to be read at their source (the page of
Csound's manual that is most copied, and what it cites), chosen, and the
spec is to say which figures came from where. The copies a search showed
disagree with each other, so no copy is to be trusted.

## Engine and tests

`src/aethm/`, plain C++ with no Rack code, tested in
`test/test_aethm.cpp`:

- `Singer`: the buzz (a band-limited pulse, its brightness by effort, its
  breath), the pitch with its offset, wander, landing and vibrato, the
  way in and out, the lungs.
- `Throat`: five resonances for a vowel and a size, moving between
  vowels.
- `Choir`: the four parts, who breathes when, tiredness and flatness,
  where each singer stands, and the outputs.

**Cost.** Sixty-four mouths of five resonances is more than it needs to
cost, and since the resonances only add up what goes through them,
singers with the same throat can share one. So each part has four
throats, of slightly different sizes and standing in four places, and its
singers are shared among them: up to four singers each have a throat to
themselves, and beyond that they double up. That is sixty-four buzzes and
eighty resonances at most. My guess is a few per cent of a core; to be
measured.

To test: a singer alone is at its note to within a cent with SCATTER and
VIBRATO at nothing; the spread of pitch across a part is what SCATTER
says; it narrows after a new note as LISTEN says; each vowel has its
peaks where its table says and THROAT moves them in proportion; a high
note's vowels come out alike and a low note's do not; a full breath lasts
what LUNGS says; with TOGETHER at nothing no more than a quarter of a
part breathe at once and a held note never falls silent; with it at full
the part falls silent together and GASP fires; a rest refills; BREATHE
makes everyone breathe; a singer at the end of their lungs is quieter and
flat; tiredness builds as TIRE says and goes in silence; FLAT is the
choir's pitch error at 1 V/oct to within a cent; NOTE brings the pitch
back; a part with no gate is silent; unison parts follow part 1's V/OCT;
every output is a number whatever comes in, at 44.1, 48, 96 and 192 kHz;
what it costs.

## Limits to say plainly

- It sounds like a synthetic choir: held vowels, well; a recording of
  people, no.
- No words and no consonants. It cannot sing a text.
- One note to a part. Four parts is the most it sings at once.
- Singers who share a throat differ in pitch, timing and breath but not
  in the shape of their mouth.
- The breathing is a rule, not a body: nobody coughs.

## Later, not in this draft

- Words, by taking syllables from a Stefn beside it.
- A carrier in place of the buzz.
- More parts, by an expander.
- A conductor's input: one voltage that pulls SCATTER, ENTRY and
  TOGETHER tight or lets them go.
- Each part's vowel apart.

## As built

Built 2026-12-27. 30 HP. Files: `src/aethm/Choir.hpp/.cpp`,
`src/Aethm.cpp`, `res/Aethm.svg`, `test/test_aethm.cpp`, a section of the
README, `docs/modules/aethm.html`, `screenshots/aethm.png`; the slug is
`Aethm`. `tools/build-site.py` now spells ð as "th" in a page's name (it
had "d", which no module used).

**The vowel figures.** Read on 2026-12-27 at
`https://csound.com/docs/manual/MiscFormants.html`, the Csound manual's
Appendix D, "Formant Values": five formants' frequency, level and
bandwidth for soprano, alto, countertenor, tenor and bass on a, e, i, o
and u. All twenty-five tables were legible. **The page names no source
for its figures and shows no licence.** Used: the bass's and the
soprano's, as the two ends, in the order OO (u), OH (o), AH (a), EH (e),
EE (i); the alto's, countertenor's and tenor's are not used. A throat is
between the two ends by its part's note: the bass's at an octave under
middle C and below, the soprano's at an octave over and above, and
between them by ratio. The HUM's figures are mine (a low resonance of
250 to 280 Hz, 120 Hz wide, and little else). The figures are in
`Choir.cpp`, with a comment saying where they are from, and the README
says so too.

**How the engine differs from the draft.**

- One class, `Choir`, holds the singers and the throats; there is no
  separate `Singer` or `Throat` file.
- The buzz is a train of pulses (the change from sample to sample of a
  sawtooth with its step rounded off), dulled by one pole that LOUD
  opens: 600 Hz at the softest to 12 kHz at full.
- A throat's lowest resonance lets through everything under it, so the
  fundamental is always heard; the other four are each two stages in a
  row, which gives them steep sides. With one stage each, a bass's EE
  lost its second resonance under the skirt of the first.
- **A mouth opens to a high note.** Where the note is above the lowest
  resonance, that resonance goes up to the note, and the second keeps
  1.3 times clear of it. Without this a soprano's HUM, OO and EE were a
  tenth as loud as her AH.
- **Throats even out their notes.** A note that falls between a mouth's
  resonances is quiet and one that falls on them loud: at first one part
  was four times as loud as another two octaves under it. Each throat
  now works out how much of its note its mouth lets through and makes up
  three quarters of the difference. Measured, a part of eight over four
  octaves and five vowels is between 0.85 and 1.40 V rms; a hum is set
  at about six tenths of an open mouth.
- Breath: a singer wants a breath when their lungs are between 16% and
  46% full (the mark is drawn again after each breath, and is the same
  for all when TOGETHER is at full). A breath is 0.4 to 0.7 s, the
  singer's own. Under 15% a singer is at the end of their lungs: down to
  two fifths as loud, breathier, up to 25 cents flat. A rest fills empty
  lungs in half a second, once the singer has stopped.
- **TUNE**, asked for by the user once it was built: the whole choir up
  or down, three octaves either way, as the plugin's other voices have
  it. It is added to every part's V/OCT, so the throats' sizes follow
  it. In the middle, 0 V is middle C.
- **The SINGERS jack**, asked for by the user on 2026-12-31: a voltage
  for the number of singers, added to the knob as the other jacks are,
  10 V across it (two thirds of a volt a singer). Three things in the
  engine changed with it, since until then the number only moved when
  a hand turned the knob. A singer who steps in while the part's gate
  is high now comes in on the note, as at a gate (before, they waited
  for the next gate). One who steps out rests, and their lungs fill.
  And each singer's share of the part's loudness, 1 over the root of
  the number, follows the number in a moment (0.06 s falling, 0.18 s
  rising, which is no faster than those who step out fade) where it
  used to jump. The module holds the number it has until the voltage
  is 0.6 of a singer past it, so a voltage between two numbers does
  not flicker one in and out. The logo moved from under SINGERS to
  under LUNGS to make room.
- GASP is one jack: four parts gasping at the same instant are one
  trigger.
- With no cable at OUT R, OUT L is both sides.
- Only the first channel of a polyphonic cable is used.
- No menu.

**As it comes:** 8 singers, AH, THROAT 1.0, LOUD three quarters, SCATTER
15 cents, VIBRATO 16.7 cents, TOGETHER 0, LUNGS 12 s, WIDTH three
quarters, ENTRY 40 ms, LISTEN 0.33 s, BREATH a fifth, TIRE 0, TUNE in
the middle.

**The panel.** Eight large knobs across (SINGERS, VOWEL, THROAT, LOUD,
SCATTER, VIBRATO, TOGETHER, LUNGS) with a jack under every one but
LUNGS, and the logo there; under them WIDTH, ENTRY, LISTEN, BREATH, BREATHE with its jack, TIRE,
NOTE with its jack, and TUNE; then V/OCT and GATE for each part, side by side;
on the plate the nine outputs, with a light by GASP. The screen is 74 px
high.

**Measured** (by `test/test_aethm.cpp`, 137 checks, and a few runs
beside it):

- A singer alone is within half a cent of the note from two octaves
  under middle C to 1.75 over, and is heard there within 2 cents at
  44.1, 48, 96 and 192 kHz.
- SCATTER at 15, 30 and 60 cents spreads a part's singers by 0.7 to
  1.35 times that. A new note lands them nearly twice as wide (31 cents
  for SCATTER 20) and LISTEN at 0.3 s has them at 17 a second and a half
  later.
- From one breath to the next: 4.6 s with LUNGS at 6 s and 13.9 s at
  20 s, at full voice; 10.6 s as it comes. Eight singers holding a note
  for two minutes in turn take 84 breaths, never more than two at once,
  and the quietest tenth of a second is about three fifths of the usual.
  With TOGETHER at full, all eight at once, and a gasp every ten
  seconds as it comes.
- TIRE in the middle: 34 cents flat after a minute, 100 after two. At
  full: 200 after twenty seconds, and no further.
- A part of eight, as it comes: about 1.2 V rms, peaks of 4.5 V. All
  sixty-four at full voice: 2.2 V rms at OUT L with peaks bent to 9.2 V
  by the soft limit.
- A breath in, one singer alone: 0.08 V rms as it comes, 0.38 V with
  BREATH at full.
- **Cost:** four parts of sixteen at 48 kHz are about 1% of one core on
  this machine; 1.3% with every note sliding and the vowel turning.
  SINGERS' top stays at sixteen.
- The number of singers changed in the middle of a note: from four to
  twelve, the eight who step in are singing 0.6 s later. One singer
  joined by fifteen is as loud in the fiftieth of a second after as in
  the one before (103%), and the sixteen settle at 0.92 V rms against
  the one's 1.04. In Rack, a voltage sweeping a part between one and
  sixteen four times a second: 1.19 V rms and peaks of 4.5 V, as for a
  part left alone.

In Rack, by the module's self-test: 38 checks, 0 failed. Every suite in
`test/`: 0 failed. The panel was rendered and looked at as it comes and
with sixteen singers on EE, tired, flat and some out of breath.

## Open

1. **By ear, all of it.** Every range here is a first value of mine, and
   so are the hum, the breath's loudness and how even the notes are made.
   I cannot listen; my checks are by numbers.
2. **Where the vowel figures are from.** The Csound manual's page gives
   no source for them and shows no licence. They are measurements, and
   the same figures are in many places; if a cited source is wanted, the
   two tables in `Choir.cpp` are the only thing to change.
3. **The name's entry.** The dictionary's full entry for *ǽðm* has not
   been opened; what is said of it here, and in the README, is what a
   search showed.
