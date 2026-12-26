# Folm: spec

A player for the Raskeld Modular plugin, not a voice. It takes a chord, or a
line of single notes, and plays it as a hand would: the notes rolled or
strummed one after another, each with its own loudness, the soft ones
speaking later than the loud ones, each finger with its own habits, and no
two chords quite alike. What comes out is pitch, gates and velocity for other
modules to sound: Guthan, Swearm, Resonans, or anything else.

What the user asked for is under **Decided**. Everything else is a proposal
of mine. The first version is built (see **As built**); nobody has heard a
voice played by it. Numbers marked *(start)* are first values to tune by
ear. What is unsettled is under **Open**.

## Decided

On 2026-12-24, in the user's words:

> record another idea to come next, I'd like to look at something that can
> replicate a strum or piano rolling hand across notes to sound organic and
> human like.

On 2026-12-25:

> I'd like to pick up the previous idea I mentioned around producing more
> organic strum or similar style triggers. I'm particularly interested in
> replicating the natural roll of a hand on a piano or the playing of piano
> notes with organic finger falls. Strums are obviously similar. For now I
> see this as a module which produces CV and Gates/Triggers which can be used
> to organically play voices or other modules rather than a voice itself.

After the research below and a list of eight ideas (touch, roll, fingers,
wander, strum, held notes, single lines, and a trigger, a ramp and a screen)
with four choices I recommended:

> I like the sound of all that, draft it.

So:

- **It is a player: CV, gates and triggers out. It makes no sound.**
- **The roll of a hand on a piano, and fingers falling on single notes, come
  first; strums are in it too.**
- **The eight ideas are all wanted.**
- **A chord comes in on a polyphonic cable, or is built inside from one
  root,** with the list of chords Dræn has.
- **Up to eight notes.**
- **Piano and strum are one module,** with a switch between them.
- **Single lines get the same touch,** from the first version.

How each idea works, every number, the controls, the panel and the names are
mine.

## What it is modelled on, and what is its own

What was read, and what each gave:

- A grand piano's key takes about 25 ms to go down at forte and about 160 ms
  at piano, and the time follows an inverse power of the hammer's speed. A
  melody played louder than the rest of its chord sounds 20 to 30 ms before
  it; at the fingers the lead is about nothing, so the hands start together
  and the louder note's hammer gets there first. Some pianists lead with the
  bass, by 35 to 75 ms and now and then far more. (Goebl, "Melody lead in
  piano performance: expressive device or artifact?", JASA 2001:
  https://iwk.mdw.ac.at/goebl/papers/Goebl_JASA2001_melodyLead.pdf)
- A pianist's unevenness in scales is their own and lasts: players were told
  apart by it twenty months later. The thumb passing under leaves delays of
  its own. (van Vugt, Jabusch and Altenmüller, Frontiers in Psychology 2012
  and 2013: https://www.frontiersin.org/journals/psychology/articles/10.3389/fpsyg.2013.00134/full)
- Listeners like timing that wanders slowly, each error related to the one
  before, better than errors that are each drawn afresh. (Hennig and others,
  PLoS ONE 2011: https://pmc.ncbi.nlm.nih.gov/articles/PMC3202537)
- A strumming machine crossed six strings in about 28 ms. Guitarists place a
  stroke early or late partly by how hard and how long they strike. (NIME
  2017: https://vbn.aau.dk/ws/files/295153538/nime2017_paper0086.pdf;
  Câmara and others:
  https://duo.uio.no/bitstream/handle/10852/79965/MP3801_01_Camara.pdf?sequence=1)

Not found: how long pianists take over a rolled chord. The paper that has it
could not be reached, so SPAN's range is a guess.

What is in Rack already staggers triggers or gates by a set time (Nysthi's
Strummer), or turns a sweep of voltage into notes (Chinenual's Harp). None
ties loudness to time or has fingers. Nothing here is taken from them: the
code, the panel and the names are to be the plugin's own.

Of the numbers below, only the piano key's times and the size of the melody's
lead come from measurement. Which finger is weak or late, how far anything
wanders, and everything about the strum are mine.

## What goes in and what comes out

In:

| Jack | Takes |
|---|---|
| V/OCT | The notes, up to eight channels. With one channel it is a root, for a chord built inside, or a single line |
| GATE | Plays the notes. One channel plays them all; a channel for each note plays each as its own gate rises |
| BACK | A second gate: plays the same notes the other way |
| VEL | How hard, 0 to 10 V, for all or for each channel. Unpatched, FORCE alone says |
| PEDAL | While high, no note is let go |
| CVs | For SPAN, FORCE, VOICE, LOOSE and CHORD |

Out:

| Jack | Gives |
|---|---|
| V/OCT | Eight channels: each note's pitch, held from when it is struck |
| GATE | Eight channels: each note's gate, from when it sounds to when it is let go |
| VEL | Eight channels, 0 to 10 V: how hard each was struck |
| TRIG | One channel: a trigger each time any note sounds |
| HAND | Where the hand is in the roll, 0 V at its first note to 10 V at its last |

## A chord, and when it is played

- **The notes that arrive together are a chord.** When a gate rises the
  module waits 1 ms *(start)* for the others, then plays what it has.
- **A change of notes while the gate is high is a new chord.** A note that
  moves more than 10 cents is a new note.
- **A trigger is enough.** A note sounds for at least LENGTH however short
  the gate; a gate held longer holds the note.
- **No note sounds before its gate.** What is called a lead is the others
  held back. The earliest note of a chord sounds as the chord is played.
- **A note takes the output channel that has been silent longest,** so the
  tails of the last chord ring on while there is room. The menu sets how
  many channels are used, 1 to 8; with 1 everything is on one channel, for a
  voice that takes one note at a time.

## Roll

How the hand crosses the notes.

- **SPAN.** From the first note to the last: nothing to 1 s, most of the
  knob under 200 ms *(start)*.
- **CURVE.** To the left the roll gathers speed; in the middle the notes are
  evenly apart; to the right it settles.
- **DIRECTION.** RISE (lowest first), FALL, ALT (the other way each chord),
  IN (lowest, highest, and so inward), OUT (from the middle), PLAYED (the
  order of the channels). A gate at BACK plays whichever is set the other
  way round.
- **BASS.** The lowest note apart from the rest: before them by up to
  200 ms, or after *(start)*. In the middle it is one of the roll.
- **HAND** (the output) follows the roll across.

## Touch

The idea the module is built round: loudness and time are one gesture.

- **FORCE.** How hard the chord is played, with VEL.
- **VOICE.** Which note is brought out. To the right the top note is played
  as FORCE says and the rest more softly, by up to 45% *(start)*; to the
  left, the lowest; in the middle all alike.
- **SWELL.** Loudness along the roll: rising to its last note or falling
  from its first, by up to half *(start)*.
- **TOUCH.** How far loudness bends time. With MODE at HAND each note waits
  as a piano key would for how hard it is struck: nothing at the hardest,
  135 ms at the softest with TOUCH all the way up, by the inverse power law
  of the paper (160 ms at the softest, 25 ms at the hardest, a power of
  -1.15, loudness read as a hammer's speed from 1 to 5 m/s). So a note
  brought out leads without being told to: with TOUCH and VOICE both all
  the way, by about 20 ms at a middling FORCE (19 to 23 ms by my sums),
  which is what was measured; with either lower, by less.

## Fingers

- **Each note has a finger.** Five notes or fewer within a tenth are one
  hand, thumb at the bottom. More, or wider, are two hands, parted at the
  widest gap, the left hand's little finger lowest.
- **Each finger has habits:** a little early or late, a little strong or
  weak, the ring and little fingers weaker and less steady than the rest
  *(all start, and mine)*. FINGERS says how much of this there is: at most
  8 ms and a fifth of the loudness *(start)*.
- **The habits come from a number kept in the patch,** so a module is the
  same player every time it is opened. The menu has "A different player".
- **In a single line the fingers walk:** the next finger up as the line
  rises, the next down as it falls. Where they run out the thumb passes
  under, and that note is a little late.

## Wander

**LOOSE.** How far the playing strays, in time and in loudness: at the top
about 12 ms and an eighth of the loudness for each note *(start)*, with
SPAN and FORCE straying a little as a whole.

It is not drawn afresh for each chord. Most of it moves slowly, so a chord
is like the one before it and unlike the one a minute ago; a little is new
each time. How notes are let go strays with it.

## Strum

MODE at STRUM: strings and not keys.

- **TOUCH bends the whole stroke,** not each note: a hard stroke crosses the
  strings in as little as six tenths of SPAN, a soft one takes up to half
  as long again *(start)*.
- **The back stroke is lighter and catches less.** With ALT, or a gate at
  BACK, the stroke the other way is softer and plays only the upper notes.
  BACK (the knob) says how much: from the same as the forward stroke to two
  notes at half the force *(start)*.
- **BASS** gives the bass note and then the chord.
- The fingers' habits become the strings'.

## Held notes

- **LENGTH.** The least a note sounds: 10 ms to 4 s *(start)*.
- **Letting go is ragged:** each note falls a little after the gate does, by
  its finger and by LOOSE, up to 40 ms *(start)*.
- **TIE.** Lit, a note that is in the new chord and still sounding from the
  old one is not struck again: its gate stays high. Unlit, every note of a
  new chord is struck.
- **PEDAL** (a button and a jack). While it is down nothing is let go. A
  note struck again under the pedal has its gate dropped for 2 ms *(start)*
  so that it sounds again.

## Chords built inside

With one channel at V/OCT:

- **CHORD.** OFF, for a single line, or one of the twenty chords Dræn has,
  over the note at V/OCT. Its jack chooses too.
- **NOTES.** How many of the chord are played, 2 to 8; past its five the
  chord goes on upward in octaves.
- **SCALE, ROOT, IN KEY.** As Dræn: V/OCT is held to the scale, and with IN
  KEY each note of the chord is the scale's own, so one chord is right on
  every root.

With more than one channel at V/OCT the notes are as they come, held to the
scale if SCALE is on, and CHORD and NOTES do nothing.

## Screen

The last chord as it was played: time left to right, a mark for each note,
low notes at the bottom, each mark as tall as the note was loud. Over it the
chord's name (as on Dræn's screen), how many notes, and how long the roll
took.

## Panel

About 26 HP *(a guess)*, in the house style: the screen top left; ROLL,
TOUCH, FINGERS and WANDER as columns; the chord's controls together; the
inputs along the jack row, the five outputs on a bone plate at the bottom
right. No picture behind it unless the user has one.

## Engine and tests

The engine in `src/hand/` (or the name's own folder) with no Rack code:
given notes, gates and the controls it gives, for each of eight channels, a
pitch, a gate and a velocity, to the sample. Dræn's chord list, its IN KEY
and its chord names are used from where they are, moved to a shared place if
that is cleaner.

To test:

- the touch law's numbers, and that a brought-out note leads by about
  20 ms with TOUCH and VOICE all the way;
- SPAN, CURVE and each DIRECTION, to the sample; BACK; BASS;
- that no note sounds before its gate, and that every gate falls;
- triggers, LENGTH, TIE, PEDAL, a change of notes under a held gate;
- which channel a note takes, and the menu's count of channels;
- fingers: one hand and two, the walk in a single line, the thumb under;
- that the same number gives the same player, and another a different one;
- that LOOSE strays slowly: one chord is nearer the last than one long ago;
- the strum: force and speed, the back stroke;
- the same times at 44.1, 48 and 96 kHz;
- then a self-test in Rack, as the others have.

## As built (2026-12-25)

The user chose the name on 2026-12-25: "Folm is good, go ahead and build."
The first version is built: `src/folm/` (the player), `src/Folm.cpp` (the
module), `res/Folm.svg`, `test/test_folm.cpp`. Nobody has heard a voice
played by it. What follows is where it differs from the draft above, and
what was measured.

**The earliest note is not moved back onto the gate.** The draft said the
earliest note of a chord sounds as the chord is played (Open 3). As built
each note is late by its own sum: its place in the roll, what TOUCH costs
its softness, its finger's habit, and how far LOOSE has it stray; and
nothing is taken off afterwards. So a chord played softly with TOUCH up
begins later than one played hard (about 39 ms later at FORCE 30% and TOUCH
all the way), and a single line gets the timing too, which was the reason:
moved back, a line of single notes would have had no touch in its timing at
all. With TOUCH, FINGERS and LOOSE at nothing the first note is 1 ms after
the gate, to the sample. This is mine and wants the user's ear.

**The panel is 23 HP,** not 26: eight columns of 40 px under a screen the
width of the panel. CHORD (CHORD, NOTES; SCALE; ROOT, IN KEY; V/OCT and
CHORD's CV), ROLL (SPAN, BASS; CURVE, BACK; DIR, MODE; SPAN's CV and BACK's
gate), TOUCH (FORCE, VOICE; SWELL, TOUCH; their two CVs), HAND (FINGERS,
LOOSE; LENGTH; TIE, PEDAL; LOOSE's CV). GATE, VEL and PEDAL's jack are on
the bottom row with the five outputs on their plate. FINGERS and WANDER
became one section, HAND, and the knob for wander is LOOSE. The subtitle is
"Playing Hand", which is mine. There is no picture behind it.

**A chord, and when it is played.**
- The notes are waited for 1 ms after a gate rises. A note that moves more
  than 10 cents under a held gate is a new note, played once it has stood
  still for 1 ms, so a slide is one new chord when it comes to rest and not
  a run of them.
- With one channel at GATE (or a chord built inside) every note is played
  by it. With a channel for each note, each is played by its own gate, and
  gates that rise within the same millisecond are a chord and are rolled.
- A gate at BACK plays every note, the other way round, and they are let go
  when it falls.
- VEL has a channel for each note, or one for all; it is under FORCE.

**Roll.** As drafted. With BASS turned, the lowest note is taken out of the
roll and the rest are rolled among themselves: to the right it sounds first
and the rest begin up to 200 ms after; to the left the rest begin and it
sounds up to 200 ms after they do. BASS does nothing to a single note, nor
to a back stroke that misses strings. ALT turns each chord round from the
last; a gate at BACK turns it round again.

**Touch.**
- A note's loudness is FORCE, times VEL, times VOICE (the notes not brought
  out up to 45% softer), times SWELL (down to half at the far end), times
  the finger and the wander; never under 2%.
- The key: 160 ms of travel at the softest and 25 ms at the hardest, after
  Goebl's fit, 0.160 (1 + 4u)^-1.153 for a loudness u; a note waits for the
  difference from the hardest, times TOUCH. Measured: with TOUCH and VOICE
  all the way and FORCE at 60%, the note brought out sounds 21.6 ms before
  the rest.
- SWELL was in the draft's list of eight ideas and is on the panel.

**Fingers.**
- Up to five notes within a tenth are one hand (the right); more, or wider,
  are two, parted at the widest gap, the nearer the middle if two gaps are
  alike. A hand's fingers for one to five notes: 1; 1 5; 1 3 5; 1 2 3 5;
  1 2 3 4 5.
- Each of the ten fingers has four habits, dealt from the player's number:
  how late (up to 6 ms, the ring finger 2 ms and the little finger 1 ms
  more, the quickest finger of the ten counted as nothing), how strong (the
  ring finger 12% and the little finger 15% weaker, each 4% either way),
  how steady (the ring and little fingers stray 1.4 and 1.5 times as far)
  and how late it lifts (up to 10 ms). None of this is measured from
  anyone.
- A single line starts on the middle finger and walks: the next finger up
  for a note above, the next down for a note below, the thumb under (or a
  finger over) when the hand runs out, and that note 10 ms late with
  FINGERS all the way.
- **A different player**, in the menu, deals a new number; it is kept with
  the patch. A new module gets one of its own.

**Wander.** Each finger's lateness and loudness, the length of the roll and
the force of the whole each keep nine tenths of where they were from one
chord to the next and take a little that is new. Measured with LOOSE all
the way: a note strays by 5 to 16 ms about a mean of 10 to 30 ms late (none
may be early), one chord is like the last (a correlation over 0.55) and not
like one forty chords before (under 0.3); a roll of 200 ms is longer or
shorter by more than 10 ms. With LOOSE at nothing every chord is the same,
to the sample.

**Strum.** TOUCH does not delay each string; it changes the length of the
whole stroke, by 1 + TOUCH (0.5 - 0.9 FORCE): a hard stroke with TOUCH all
the way crosses in six tenths of SPAN, a soft one in 1.3 times it. The
strings never stray so far that two change places. The back stroke misses
the lowest strings, BACK times all but two of them, and is lighter by up to
half.

**Held notes.**
- A note is let go when its gate has fallen and LENGTH has passed, and not
  while PEDAL is down. The ragged release is up to 40 ms, from FINGERS (each
  finger's own) and LOOSE.
- TIE: a note still sounding at the same pitch is kept and not struck. If
  every note of the new chord would be kept, it is the same chord again and
  all of it is struck.
- A note struck on a channel that is still sounding has its gate dropped
  for 2 ms first, so that an envelope starts again.
- A new chord lets the last one go (it rings on for LENGTH, or under the
  pedal) and what was left of its roll is dropped.

**Channels.** A note takes the channel silent longest; then one that has
been let go; then the one held longest. The menu's count is 1 to 8, kept
with the patch; with 1 the chord is played on one channel a note at a time.

**Chords inside.** CHORD is OFF and Dræn's twenty; with fewer than two
channels at V/OCT it builds over the note there, NOTES of it, 2 to 8. A
chord's notes are sorted and no note is there twice; past its own notes it
goes on upward in octaves. CHORD's jack is 1 V a chord. Dræn's quantiser,
IN KEY and chord names are used from `src/drone/` where they are.

**The screen** also shows each note ringing on to the right, the loudest
note in red, what is asked for (`TRIAD OF 5`, `4 AT V/OCT`, `LINE`), `BACK`
for a stroke the other way, a tied note faintly, and a line that crosses
with the hand.

**Tests.** `make -C test folm`: 101 checks, of everything listed under
Engine and tests, and that four hundred rounds of nonsense at every input
leave every output a number and every gate fallen. It costs about 50 ns a
sample. In Rack (a self-test build in a throwaway profile): 22 checks, of
the jacks, the CVs, the menu and saving. The same chord is played at the
same times at 44.1, 48, 96 and 192 kHz, within 50 millionths of a second.

**Not built:** everything under Later.

## Later, not in the first version

- A clock, and a roll that ends on the beat and not after it. It needs the
  chord to arrive early or everything else to be late.
- Notes grazed or missed when LOOSE is far up.
- Accents by where in the bar a chord falls.
- Patterns from a held chord: broken chords, an Alberti bass.
- How open the chord is: inversions and spread.

## Open

All of this is mine and unconfirmed, apart from what is under Decided.

1. **The subtitle,** "Playing Hand". (The name is settled: Folm.)
2. **A chord is the notes that arrive together,** and a change of notes
   under a held gate is a new chord.
3. **A rising roll begins on the beat and ends after it;** and, as built,
   a soft chord begins later than a loud one (see As built).
4. **VOICE brings out the top or the bottom only,** not a note in the
   middle.
5. **The touch law at full is a whole piano action,** 135 ms from hardest
   to softest. That gives the lead that was measured and no more, so the
   knob may want to go further than a piano does; and how loudness is read
   as a hammer's speed is mine.
6. **Fingers:** how notes are given to hands, and every number in the
   habits.
7. **BASS as a control** in place of a control for the two hands.
8. **The strum's rules,** all of them.
9. **TIE, PEDAL and LENGTH,** and that a trigger is enough.
10. **Notes take the channel silent longest,** not the channel they came
    in on.
11. **Chords inside:** Dræn's twenty, NOTES, and SCALE, ROOT and IN KEY on
    the panel, which is five controls for something a chord module could do
    upstream.
12. **TRIG and HAND** as the two extra outputs, and no jack for each note.
13. **The size,** 23 HP as built, and where things are on it.
14. **The defaults:** a new module plays a triad of five, rolled over
    91 ms, with TOUCH, VOICE and FINGERS half up and LOOSE at 30%.

## The expander (2026-12-26)

The user asked, on 2026-12-26:

> I'd like Folm to be able to output separate trigger and v/oct outputs for
> each note in the strum.

Folm's panel was full, so I asked where the jacks should go and which note
each should follow. The answers: **an expander**, and **by order played**
(not by pitch, which I had recommended, nor by polyphonic channel).

As built:

- **Folm Expander** (slug `FolmExpander`, 6 HP), in `src/Folm.cpp` with
  Folm, panel `res/FolmExpander.svg`. Eight pairs of jacks on a bone plate,
  TRIG and V/OCT, numbered 1 to 8, a red light between each pair, and a
  light by the name that is on while a Folm is on its left.
- **The engine** gives every struck note a turn when the chord is planned:
  its rank by the time it is to be struck, and where two are struck
  together, by their places in the roll (the bass sent ahead first).
  `Output::inTurn[k]` is true on the sample the note with turn k begins and
  `Output::turnVolts[k]` holds its pitch. A tied note has no turn. Each
  chord's turns start again at the first, so a single line is always at
  pair 1.
- **Across to the expander:** Folm writes the eight triggers and pitches
  into the expander's message each sample, with a count so that a message
  is acted on once; the expander is a sample behind. A trigger is 10 V for
  1 ms.
- **Tests:** 16 checks in `test/test_folm.cpp` (`in_turn`), and 11 in Rack
  with the two side by side, the test passing the message across as the
  engine would. Not checked under Rack's engine itself, which does not run
  in the test profile; the path is the one the Bevegelser expander uses.

My choices, not asked for: no velocity jacks on the expander (the request
was for triggers and pitches); only an expander touching Folm's right side
is fed, and only one.

