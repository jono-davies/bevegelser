# Pìob: spec

A module for the Raskeld Modular plugin: a voice after the Highland
pipes. A chanter of nine notes that cannot stop and cannot play
louder or softer, so that its notes are parted by gracing; three
drones; and one bag that feeds all four reeds, so that the pressure
in it is the tuning of everything.

*Pìob* is the Gaelic for a pipe, and *pìob mhòr*, the great pipe, for
the Highland pipes. That is as I understand it; I have not opened a
dictionary. Its subtitle is HIGHLAND PIPES. The user chose both.

It is built: see **As built**, near the end, for what differs from
the rest of this page, which is left as it was drafted. Every figure
is a first value. The tone, the gracing and how the reeds lean on the
pressure are reasoned, not measured. I cannot listen: my checks are
by numbers. Where a piper would say it is wrong, the piper is right.

## Decided

The user answered the draft's twelve questions on 2026-12-29, each as
I had recommended.

| Question | Answer |
|---|---|
| The name | Pìob |
| The subtitle | HIGHLAND PIPES |
| Low A as it comes | 440 Hz, with 459 and 476 Hz in the menu |
| Rests | Never: the chanter sounds for as long as there is air |
| Notes off the scale | Taken to the nearest of the nine, and brought into range by octaves |
| Who chooses the gracing | The module, by rule, from GRACE and ACCENT. A voltage that names the ornament is for later |
| The piper | PLAY, a button and a gate, with a piper in the module who blows and holds the pressure as STEADY says |
| Which way the drones go with pressure | They fall a little as it rises, the bass more than the tenors. A guess, and said to be |
| The warming | In, with WARM at nothing as it comes |
| The drones' tuning | A slide for each of the three |
| SCALE | A switch of three: NOW, OLD, EQUAL |
| NOTE and CUT outputs | Kept |

## Where it comes from

On 2026-12-28 the user asked for research on instruments native to
Britain, "particularly interested in gaelic scottish instruments".
The pipes were the first of the directions I put. On 2026-12-29 the
user said "lets do the highland pipes, research that one", and, shown
the research, "Draft it".

Of the five directions in the research this draft is the first
three as one voice: the chanter that cannot stop, the bag as a
supply, and drones that are tuned. The piobaireachd maker is a
module of its own, later. Other pipes on a switch are in **Later**.

## What the pipes are

What follows is from the pages read on 2026-12-29 (they are listed
under **What was looked at**), except where it says it is from
memory.

- **The parts.** A bag, a blowpipe, a chanter with a double reed, two
  tenor drones and a bass drone with single reeds. Four reeds on one
  bag.
- **Nine notes.** Low G, low A, B, C, D, E, F, high G, high A. The C
  and F sound as C sharp and F sharp. Low A is the keynote and the
  drones' note: the tenors an octave under it, the bass two.
- **The scale is tuned against the drones.** Each note is a ratio to
  low A:

  | Note | Today | Older, or other |
  |---|---|---|
  | Low G | 7/8 | 8/9 |
  | Low A | 1/1 | |
  | B | 9/8 | |
  | C | 5/4 | |
  | D | 4/3 | 27/20, measured on eighteen chanters in 1954 |
  | E | 3/2 | |
  | F | 5/3 | |
  | High G | 7/4 | 9/5, measured in 1954; 16/9 is the just value |
  | High A | 2/1, played 10 to 30 cents flat | |

  The high G at 7/4 lies on the seventh harmonic of the drones.
- **Its pitch has climbed.** Low A was 441 Hz on one chanter in 1885,
  459 Hz on average in the 1950s, and is 470 to 480 Hz now: sharper
  than B flat.
- **No silence and no dynamics.** Chanter and drones sound without a
  break at one loudness. Two notes of the same pitch cannot be told
  apart, and no note can be leaned on. So notes are parted and
  accented by gracenotes: very short notes, in fixed sequences with
  names, and with rules about which notes each may come from and go
  to. One study worked from 54 of them.
- **A gracenote is short.** One piper, on a practice chanter, at one
  tempo: 44 ms on average, from 39 to 57. It began before the beat
  and straddled it. The study of ornaments counted anything up to
  85 ms as a gracenote.
- **The wave is steady.** The same study made its chanter from
  recordings cut to 10 ms and looped, and found that enough, since a
  chanter's wave hardly changes while a note lasts.
- **The bag is kept steady.** Pressure is not used for expression.
  When it moves, all four reeds change pitch, each by a different
  amount, and the pipes go out of tune with themselves. Under a
  certain pressure the chanter reed cuts out: a choke. Given more
  than they can bear, drone reeds shut off. Bass reeds are more
  easily moved than tenors. This is from piping teachers' pages, not
  from measurements.
- **The chanter sharpens as it warms**, so drones tuned at the start
  are out against it later. From the same pages.

## What it does

### The chanter

**V/OCT** is read as the written note, with 0 V at middle C as
everywhere in Rack: the A above middle C is low A. Whatever comes in
is taken to the nearest of the nine notes. A note outside the
chanter's range is brought into it by octaves. So any line from a
sequencer or a keyboard comes out as a pipe tune, whatever it was.

**The chanter sounds for as long as there is air.** GATE does not
turn it on or off.

- A gate that rises is a new note, and so is a pitch that changes
  while the gate is high.
- A gate that falls is nothing at all. The note goes on until the
  next.
- A new note at the same pitch as the last would not be heard as
  one. So it is parted from the last by gracing. This is the heart
  of the module: what other voices do with silence and loudness,
  this one does with gracenotes.

**GRACE** is how much gracing there is, and the module chooses it by
rule from the note before and the note being played.

| GRACE | What a new note gets |
|---|---|
| Nothing | No gracing. Notes change plainly, and a repeated note is one long note |
| Low | A single gracenote: a high G gracenote on an accented note, a D or E gracenote on others, a strike on a repeated note |
| Middle | Doublings on accented notes |
| High | The heavier movements where the notes allow them: throws, grips, birls, taorluaths |

**ACCENT** is a gate or a voltage read as a note begins: an accented
note gets the heavier ornament of those GRACE allows. With nothing
patched there, a note is accented if the gate was down for more than
a moment before it, which is where a sequencer leaves its gaps.

**CUT** is how long a gracenote is, 25 to 85 ms; 44 as it comes.

**HAND** is how clean the fingers are. At full, every gracenote is
its length and the fingers move as one. Turned down, gracenotes vary
in length, and a finger now and then arrives late, so that a false
note sounds for an instant between two notes. Pipers call that a
crossing noise; that is from memory.

How each ornament is built, from memory and to be checked against a
tutor book before anything is built:

- **G, D and E gracenotes**: the one short note named, before the
  note.
- **Strike**: a touch of a lower note, to part two of the same.
- **Doubling**: a high G gracenote, the note, a gracenote from just
  above it, the note again.
- **Throw on D**: low G, D, C, and D.
- **Grip**: low G, a D gracenote, low G.
- **Taorluath**: a grip, then an E gracenote down to low A.
- **Birl**: on low A, low G tapped twice.

A real piper's gracenote begins before the beat. The module cannot
know a note is coming, so its gracing begins when the note does and
takes its time from the new note. That is a difference, and it is
said under **Limits**.

**The scale.** A switch, **SCALE**:

- **NOW**: the ratios in the table's middle column, the high A
  15 cents flat.
- **OLD**: 8/9 for low G, 27/20 for D, 9/5 for high G.
- **EQUAL**: the same nine notes in equal temperament, for playing
  with voices that are.

**Its pitch.** **TUNE** moves everything by semitones, an octave
either way, and **FINE** by a semitone either way. The screen gives
low A in Hz. The menu sets the two knobs to the pipes' own pitches:
440, 459 and 476 Hz.

**Its tone.** A narrow pulse, rich in upper harmonics, through fixed
resonances that stand for the chanter's bore. **REED** is how narrow
the pulse is, from mild to hard. **BRIGHT** leans the resonances up
or down. I found no measured spectrum of a chanter, so both are mine
and by guess. A note changes in a few milliseconds and does not
glide: fingers open holes.

There is one loudness. Nothing in the module makes a note louder or
softer than another.

### The bag

**PLAY**, a button and a gate jack, is the piper. On, the bag fills.
Off, it empties.

- **Strike in.** As the pressure comes up the drones start first,
  under their note, and rise to it. The chanter comes in when the
  pressure passes its line, which is higher. About a second and a
  half in all. That the drones come first is from memory.
- **Cut off.** As the pressure falls the chanter stops first, and
  then the drones sag in pitch and stop.

**The pressure is the tuning.** Each of the four reeds has its own
lean against pressure. The chanter sharpens as it rises. The bass
drone moves more than the tenors. So pressure that is off its mark
does not detune the pipes as a whole: it pulls them apart from one
another, and the drones beat against the chanter. The drones fall a
little as the pressure rises, the bass more than the tenors. That
they fall and do not rise is a guess of mine, which the user
accepted as one.

- **STEADY** is the piper's arm. At full the pressure is held on its
  mark. Turned down, it swells with each breath blown in and sinks
  while the piper breathes, a few seconds to the round, and wanders a
  little besides.
- **PRESSURE**, a jack, adds to the pressure: 5 V is from the mark to
  nothing, or as far again above it. An LFO, an envelope or the wind
  can lean on the bag.
- **Choke.** Under three quarters of the mark the chanter reed cuts
  out. The drones go on.
- **Overblown.** A quarter over the mark, the drones shut off, the
  bass first. The chanter goes on, sharp.

**PRESSURE** out is the pressure, 0 to 10 V with the mark at 8 V.
**CHOKE** is a gate, high while the chanter is choked.

### The drones

Two tenors an octave under low A, and a bass two octaves under. They
do not follow V/OCT. They follow TUNE and nothing else.

- **TENOR 1**, **TENOR 2** and **BASS** are their tuning slides, 50
  cents either way. In the middle each is dead on. Off the middle
  they beat, against each other and against the chanter.
- **TENORS** and **BASS LEVEL** are how loud they are. With both at
  nothing it is a chanter alone.
- **DRONE** is their tone, from hollow to buzzing. As with the
  chanter, by guess.

**WARM** is how far the chanter climbs as it is played: up to 30
cents, over the first five minutes of PLAY, and back down while it
is off. The drones stay where they were set. So a set tuned at the
start drifts sour, slowly, and the slides put it right. At nothing,
which is how it comes, nothing drifts.

**LOW A** out is the chanter's low A as a pitch at 1 V/oct, with
TUNE, the scale, the warming and the pressure in it. Another voice
patched from it follows the pipes as they drift.

### In stereo

The chanter and the bass are in the middle, one tenor to the left
and one to the right. **CHANTER** and **DRONES** are each alone, in
mono; a cable at either does not take it out of L and R.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| V/OCT | The note, taken to the nearest of the nine |
| GATE | A rise is a new note. A fall is nothing |
| ACCENT | A gate or 0 to 10 V, read as a note begins |
| PLAY | A gate: the piper blows while it is high |
| PRESSURE in | Added to the bag's pressure |
| GRACE in | Added to GRACE, 10 V the whole knob |
| L, R | The pipes |
| CHANTER, DRONES | Each alone |
| LOW A | The keynote as it stands, 1 V/oct |
| PRESSURE out | 0 to 10 V |
| CHOKE | A gate while the chanter is choked |
| NOTE | A trigger at each note of the tune |
| CUT | A trigger at each gracenote |

NOTE and CUT are for whatever plays with the pipes: a drum on the
notes, something small on the gracing.

## Controls

| Control | What it does | As it comes |
|---|---|---|
| TUNE, FINE | Semitones, an octave either way; a semitone either way | Low A at 440 Hz |
| SCALE | NOW, OLD, EQUAL | NOW |
| REED | The chanter's pulse, mild to hard | Middle |
| BRIGHT | The chanter's resonances, down or up | Middle |
| CHANTER | Its level | Full |
| GRACE | None, to the heaviest movements | A third: single gracenotes |
| CUT | A gracenote's length, 25 to 85 ms | 44 ms |
| HAND | How clean the fingers are | Full |
| PLAY | The piper blows | Off |
| STEADY | The arm: how well the pressure is held | Full |
| WARM | How far the chanter climbs as it is played, to 30 cents | None |
| TENOR 1, TENOR 2, BASS | The tuning slides, 50 cents either way | Dead on |
| TENORS, BASS LEVEL | How loud | Each a little under the chanter |
| DRONE | The drones' tone | Middle |

Seventeen knobs, a switch and a button.

## Screen

Three parts.

- **On the left, the bag**: a gauge of the pressure, with the mark,
  the chanter's line under it and the drones' line over it, and the
  breath moving it.
- **In the middle, the tune**: the last few seconds of the chanter
  on nine lines, one for each note, moving from right to left.
  Melody notes are bars, gracenotes are ticks. Over it, the name of
  the last ornament played.
- **On the right, the tuning**: low A in Hz, and each drone's place
  against the chanter in cents, so that a drone that is off can be
  seen as well as heard.

## Panel

About 30 HP. From the left: the pitch and the scale, the chanter, the
gracing, the bag, the drones. The outputs on the bone plate along the
bottom.

## What is its own, and what was looked at

**Its own**, as far as a few searches can say: a voice whose notes
are parted by gracing and not by silence; one supply that pulls four
reeds out of tune by different amounts; a keynote output that drifts
with the instrument. I found no pipes module for VCV Rack or for
Eurorack. I cannot say that none exists.

**What exists.** Electronic chanters, which are instruments that are
held and fingered, and make their sound from wavetables: DegerPipes,
Technopipes, Redpipes. In software, a Drambo project, a Reaktor
ensemble, ePipes on iOS, and a browser demo. On the VCV forum, a
thread of January 2025 in which someone patches a drone from an organ
module and a chorus. None of these was opened beyond the page that
describes it, and nothing here is taken from any of them.

**What was looked at.**

- Ewan Macpherson's pages on the pipes' pitch and scale, on chanters
  measured from recordings, and on the timing of gracenotes
  (publish.uwo.ca/~emacphe3/pipes/acoustics/).
- Menzies and McPherson, "An Electronic Bagpipe Chanter for
  Automatic Recognition of Highland Piping Ornamentation", NIME
  2012.
- Wikipedia: Great Highland bagpipe, Pibroch (its first part),
  Canntaireachd, Electronic bagpipes.
- BagpipeLessons.com, on pressure, the choke and reeds.

**Not read, and worth it before the tone is settled.** Kemp, "The
Great Highland bagpipe scale and sensory dissonance", Piping Today
75, 2015, which would not load. Lenihan and MacNeill's study of
1954. A tutor book, for the ornaments. Any measured spectrum of a
chanter or a drone: I found none.

## Engine and tests

`src/piob/`: the bag, the four reeds, the fingers and the gracing,
with no Rack code. To be checked by numbers:

- Each of the nine notes is at its ratio to low A, in each SCALE, to
  a cent.
- Any pitch in is one of the nine out; a note outside the range
  comes back into it.
- With PLAY on, the chanter never falls silent whatever GATE does.
- With GRACE at nothing, a repeated note makes no change in the
  sound. With GRACE up, it is parted by a gracenote of CUT's length.
- Every ornament played is one of the set, and is only ever played
  between notes its rule allows.
- No gracenote is a note off the chanter.
- With STEADY at full and WARM at nothing, the drones are at an
  octave and two octaves under low A and do not beat. A slide off
  the middle beats at the rate the cents say.
- Pressure off its mark moves the four reeds by different amounts.
  Under the chanter's line the chanter is silent and the drones are
  not. Over the drones' line the drones are silent and the chanter
  is not.
- Strike in: the drones sound before the chanter. Cut off: the
  chanter stops before the drones.
- WARM: the chanter climbs by what the knob says in five minutes,
  and LOW A out follows it.
- One loudness: a note's level does not depend on anything patched.
- No output over 10 V; nothing breaks with every control thrown
  about.
- What it costs.

## Limits to say plainly

- **The tone is a guess.** No measured spectrum was found. It will
  be a reed and a tube that sound like something, set by ear by
  someone who can listen.
- **The ornaments are from memory**, and the rules for choosing
  among them are mine. A piper chooses by the tune and by the
  setting they were taught.
- **Gracing comes on the beat, not before it.** The module cannot
  know a note is coming.
- **Which way the drones move with pressure is a guess**, and how
  far everything moves is a first value.
- **How far and how fast the chanter warms is a guess.**
- **It plays any line as a pipe tune.** It does not know a march
  from a reel, and it knows nothing of piobaireachd.
- **Nine notes.** That is the instrument.

## As built

Built 2026-12-29: `src/piob/Pipes.hpp` and `.cpp` (the engine),
`src/Piob.cpp` (the module), `res/Piob.svg`, `test/test_piob.cpp`.
30 HP. Sixteen knobs, a switch and a button (the draft said seventeen
knobs; it had miscounted its own table). Six inputs and nine outputs.

**Checks.** 135 on the engine (`make -C test piob`) and 24 inside
Rack, none failing. Four reeds at 48 kHz cost about 1.6% of a core.

**The ornaments, and where each came from.** Before building I looked
for a tutor page to check my memory against. Two teaching sites were
read (a doublings table and strikes on one; the grip and the
taorluath on the other), with a search summary of a third for the
throw. They do not agree with each other everywhere.

| Ornament | As built | Standing |
|---|---|---|
| Grip | low G, D gracenote, low G | As one teaching site gives it. The other gives a different form |
| Taorluath | a grip and an E gracenote | As the same site gives it. The other differs |
| Throw on D | low G, D gracenote, C, D | As a search summary of a teaching page gave it. There are lighter and heavier ways and I built one |
| Doubling on B and C | G gracenote, note, D gracenote, note | As a search summary gave it for C. The table read gives a different second gracenote (C on B) |
| Doubling on D, E, F | G gracenote, note, the note above, note | Agrees with the table read for E and F (it gives "E or F" above high A's, and so on); D's second gracenote there is C, and mine is E. From memory |
| Doubling on low G and low A | second gracenote D | From memory. The table gives B for low A and nothing for low G |
| Doubling on high G and high A | high A, high G, F; and high A, high G | Close to the table read |
| Half doubling | no G gracenote from high G or high A | From memory |
| Strike | low G from low A, B, C, D; low A from E; the note below from F up | Low G on low A is as read. The table gives low A on B. The rest is my rule |
| Birl | low A, low G, low A, low G, low A | From memory |
| The B in a grip from D | | From memory |
| Single gracenotes | G on accented notes; D, E, G, A by height otherwise | My rule: that a gracenote must be above both notes is physics, and which is used where is custom I have not read |

Not built: the crunluath, the leumluath, thumb variants, and any
rule for which ornament a tune's idiom wants.

**Gracing lands on the beat.** A doubling should (as read). A grip
and a taorluath should be ahead of it (as read), and here they are
not: the module cannot know a note is coming. That stays in *Later*.

**What differs from the draft.**

- GRACE has six bands, not four: nothing; gracenotes on accented and
  repeated notes only; a gracenote to every note; doublings on
  accented notes; the heavy movements; and, at the top, doublings on
  unaccented notes too. Grips and taorluaths take turns with
  doublings so that the top of the knob is not all one figure.
- ACCENT with no cable: a note struck by a gate that had been down
  5 ms or more is accented; a pitch that moves under a held gate is
  not.
- V/OCT with no cable is low A, not middle C's nearest note.
- The tone is a sum of harmonics (48 for the chanter, 64 for a
  drone) weighted by a slope and by fixed peaks, brought to one
  loudness for every note; not a pulse through filters. Harmonics
  over 45% of the sample rate are left out. The chanter is 1.6 V rms
  (about 4 V peak) at every note, REED and BRIGHT setting; a tenor
  0.8 and the bass 1.05 at full level.
- The bag: fills with a time constant of 0.8 s, empties with 0.6 s.
  Drones in at 0.35 of the mark; chanter in at 0.78, out under 0.75.
  Bass shuts at 1.25, tenors at 1.30, back at 1.15. Breath 4.2 s.
  At STEADY nothing the pressure runs 0.73 to 1.27 of the mark.
- Leans, in cents for the whole of the mark: chanter +60, tenors -13
  and -17, bass -30. Under 0.7 of the mark the drones also fall
  steeply, which is the groan at striking in and cutting off.
- WARM: a time constant of 100 s warming (95% in five minutes) and
  200 s cooling, while the chanter is silent.
- LOW A, while the chanter is silent, leaves the pressure out, so
  that it reads 440 Hz before PLAY and not 30 cents under.
- In stereo a tenor is three quarters to its side and a quarter to
  the other.
- HAND, turned down: gracenote lengths vary by up to 60% either way
  and a false note of 8 to 25 ms sounds at up to half the changes.
- The screen's tune is the last four seconds.
- The PRESSURE jacks are labelled PRESS on the panel.

## Later, not in this draft

- **The piobaireachd maker**: a module of its own that is taught a
  ground and plays its variations by rule, to drive this one.
- **Other pipes on a switch**: smallpipes, an octave down and quiet;
  the Northumbrian chanter, closed at the end, which can be silent
  between notes.
- **Canntaireachd on the screen**: the sung syllable for each note
  and ornament as it is played.
- **Idioms**: gracing that knows a march from a strathspey.
- **A second chanter**, a little off the first, for a band.
- **Gracing before the beat**, with the tune a step late.
- **An ornament chosen by a voltage**, not by rule.
- **A drone that can be stopped by hand.**
