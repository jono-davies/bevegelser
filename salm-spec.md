# Salm: spec

A module for the Raskeld Modular plugin: it makes no sound. It is
taught a tune a line at a time, and then gives each line out as a
precentor does and has four parts sing it back, slowly, each at its
own pace and with its own ornaments. It is made to drive the four
parts of Æðm, the breathing choir, after the way psalms are sung in
Gaelic in the Hebrides. It will drive any four voices.

*Salm* is the Gaelic for a psalm. Its subtitle is PSALM PRECENTOR.
The user chose both.

The questions the draft ended with were put to the user and answered
(see **Decided**), and the module is built: see **As built**, which
says where it differs from the rest of this page. The rest is the
draft as it stood after the answers. Every figure in it is a first
value. The ornaments and the
timing are my reading of descriptions of the singing, not of a
transcription or of the singing itself, which I cannot listen to. The
user knows the singing at first hand and is the one to say where this
is wrong.

## Decided

The user answered the draft's eleven questions on 2026-12-28. Two
answers were not the one I had recommended: the name (I had put
Sealm, the Old English word, as the plugin's other names are Old
English) and the subtitle (I had put LINING OUT).

| Question | Answer |
|---|---|
| The name | Salm |
| The subtitle | PSALM PRECENTOR |
| How it gets the tune | Taught and then sung by itself, with live answering as well |
| The opening | The first two lines joined gradually and not given out; a menu entry turns it off |
| The end of a line | The parts gather on the last note, then the next line is given out; PRESS brings it sooner |
| The ornaments | The four drafted: pass, cut, turn and lean, on one GRACE knob |
| The scale for ornaments | The tune's own notes |
| Chance | A new singing every time; each part keeps its character; NEW draws new characters |
| Octaves | One LOW switch: none, one or two parts an octave under |
| The VOWEL output | Kept |
| Tunes built in | One or two old psalm tunes in the menu, each checked to be out of copyright before it goes in |

One tune went in: FRENCH. See **As built** for where its notes came
from and why there is not a second.

## Where it comes from

The user asked (2026-12-28) for research on instruments native to
Britain and their synthesis, Gaelic Scotland above all. Of what was
found, the user picked out psalm singing: "I really like gaelic psam
singing, could we build something which could drive the breathing
choir module we built to reproduce it?" and, shown a sketch, "yeah
draft it, I'm not worried about any insensitivity, I have personal
experience and connections with psalm singing".

## How the psalms are sung

From what I read (see **What was looked at**):

- **The psalm** is in four-line verses of eight and six syllables
  (8.6.8.6), sung to one of some twenty tunes: DUNDEE, FRENCH,
  COLESHILL, STORNOWAY, MONTROSE, TORWOOD and others. Two to four
  verses are sung.
- **The precentor** starts the tune. For the first two lines the
  congregation joins him gradually. After that he gives out each line
  alone before it is sung, as a chant that carries the words and
  gives or suggests the tune.
- **The congregation** then sings the line, very slowly and drawn out.
  Each person varies the pace and the outline of the tune for
  themself, with passing notes and grace notes, several notes to a
  syllable. Nobody tries to make one choral sound. The gracing is
  said to be kin to that of the pipes.
- **They overlap.** Eager singers join the precentor on the last few
  syllables of his chant, so the giving out and the answer merge.
- **Unison or octaves**, with no harmony.
- **The tunes as sung** lean to a five-note scale and a flattened
  seventh, whatever the printed tune has.

What I did not find: how slow (no figures), where the ornaments fall,
whether the singers come together at the end of a line, and whether
the precentor begins the next line before the last has ended.

## What Æðm does already, and what it lacks

Within one of Æðm's parts the singers are a little off the note, come
in raggedly, slide to a new note each at their own speed while the
gate stays high, breathe, and tire. But every singer of a part sings
the same notes at the same moments. The singing above is made of
people who do not. So the driver's work is to make four different
singings of one line, one for each of Æðm's parts, and to do the
giving out.

## What it does

**It is taught.** With LEARN on, notes played in at V/OCT and GATE
are kept, in order: each note's pitch and how long it lasted. A line
ends at a trigger at END, or when the gate has been low for longer
than REST. Up to eight lines of up to thirty-two notes are kept.
Turning LEARN on and playing a note forgets the tune that was there.
The tune is saved with the patch.

**It sings.** With SING on, it goes through the tune line by line,
and round again verse after verse until SING is off:

1. **The line is given out** at the PRECENTOR jacks, as it was
   taught: the same notes at the same pace, with a gate for each
   note.
2. **The four parts answer.** Each part has a pitch and a gate. A
   part's gate rises when it comes in and stays high to the end of
   the line, so that a voice which slides between notes while its
   gate is held (as Æðm does) sings the line unbroken and breathes
   only when it must. Each part sings the line's notes in order,
   stretched by STRETCH, and:
   - **at its own pace.** Each part is a little faster or slower
     than the others, by DRIFT, and its pace wanders from note to
     note. Each part has a character it keeps: the slow one is
     always the slow one.
   - **with its own ornaments,** as much as GRACE allows (see
     below).
3. **They gather.** A part that reaches the line's last note holds
   it until all four are there, and then for HOLD longer. Then the
   gates fall, not quite together, and a trigger goes out at DONE.
4. **The next line is given out**, after a breath or sooner, by
   PRESS.

**JOIN** is where the parts come in against the precentor: from a
breath after he has finished, through his last note, to under his
last few notes. They do not come in together: they are spread over
as much time as DRIFT gives.

**The opening.** In the first verse the first two lines are not
given out. The precentor starts the tune at the pace the parts will
sing it, and the parts join him one at a time over the first line.
From the third line on, and in every later verse, each line is given
out. A menu entry turns this off.

**Live.** With LEARN off and SING off, a line played in is passed to
PRECENTOR as it is played and answered when it ends. It is not added
to the tune. This is for a keyboard: give out a line, hear it sung
back, give out the next when ready.

**Ornaments.** They are made from the tune's own notes: every note
that was taught, in every octave, is the scale. So a five-note tune
is graced with those five notes and nothing is added that the tune
does not have. A part may:

- **pass** through the notes of the scale that lie between one note
  of the line and the next, in the last part of the first;
- **cut** into a note from the scale's next note above, for 40 to
  90 ms;
- **turn** on a long note: up to the note above and back, or down
  and back;
- **lean** into a note from the note below, or arrive at it early
  and wait.

How often is GRACE's, by chance. Which ones a part favours is its
character, and it keeps it. At GRACE nothing the parts sing the line
as it was taught, only slower and apart.

**Octaves.** LOW puts none, one or two of the parts an octave under
the rest.

**Vowels.** As each line is taught, each of its notes is given a
vowel, and the tune keeps them. VOWEL sends the vowel of the note
most of the parts are singing, as a voltage for Æðm's VOWEL jack, so
that the line seems to have words: the same ones each verse.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| V/OCT, GATE | The tune, to be taught or answered |
| END | A trigger: the line ends here |
| SING | A gate: it sings while this is high. Added to the button |
| RESET | A trigger: back to the first line of the first verse |
| STRETCH, DRIFT, GRACE | CV for each, added to the knob |
| PRECENTOR V/OCT, GATE | The line as it is given out |
| PART 1 to 4, V/OCT and GATE | The four singings. The gate's height is how hard: it rises as a part comes in |
| VOWEL | The vowel of the note being sung, 0 to 10 V |
| LINE | High while the parts are answering |
| DONE | A trigger when a line has been answered |
| VERSE | A trigger when the tune begins again |

## Controls

| Control | What it does | First value |
|---|---|---|
| LEARN | On, notes played in are kept as the tune | Off |
| SING | It sings the tune, verse after verse | Off |
| STRETCH | How much slower than taught the parts sing | 1 to 8 times; 3 |
| DRIFT | How far apart in pace the parts are | 0 to 40%; 12% |
| GRACE | How much ornament | None to nearly every note; a third |
| JOIN | Where the parts come in against the precentor | Just as he ends |
| PRESS | How soon the next line is given out | A breath after the gates fall, to on the gathered note |
| HOLD | How long the gathered last note is held | 0 to 6 s; 1.5 s |
| REST | How long a silence ends a line being taught | 0.2 to 4 s; 0.8 s |
| LOW | Parts an octave under: none, one or two | Two |
| NEW | Draws the four parts' characters again | |

In the menu: the opening on or off; clear the tune; and a psalm tune
or two built in, so that there is something to sing before anything
is taught.

## Screen

The line being sung, as steps from left to right, as it was taught.
Over it four marks, one for each part, each where that part is in
the line, sitting above or below the step when it is on an ornament.
The precentor is a fifth mark, in red, while he gives out. Under it:
which line of how many, which verse, and LEARNING, GIVING OUT,
SINGING or GATHERED.

## Panel

About 24 HP. The screen across the top; the knobs in two rows under
it; the inputs at the left of the jack rows and the outputs on a
bone plate at the right, the four parts as two rows of four.

## What is its own, and what was looked at

It is, as far as I found by searching, not a thing that exists for
VCV Rack: I found harmonisers that make a second line from a melody
and a chord (Chinenual's Tintinnabulator), a generative module whose
harmony drives its melody and bass (Meander), and pitch followers
(Entrian's Follower). I found none that takes one line and gives
several singings of it with a pace and ornaments each, and none that
gives out and answers. A search is not proof that there is none.

Read for how the psalms are sung:

- [Gaelic Psalm singing](https://hymnology.hymnsam.co.uk/g/gaelic-psalm-singing),
  Morag MacLeod, in the Canterbury Dictionary of Hymnology: the order
  of a psalm, the opening, the tunes, the overlap, the scale.
- [Gaelic psalms](https://norient.com/academic/gaelic-psalms), Martin
  Schröder, Norient: each singer varying pace and outline.
- [Gaelic psalm singing](https://en.wikipedia.org/wiki/Gaelic_psalm_singing)
  and [Lining out](https://en.wikipedia.org/wiki/Lining_out),
  Wikipedia: unison or octaves, the gracing, the chant that suggests
  the tune.

Not read, and worth reading or hearing before the ornaments are
settled: Norman Campbell, *Reading the Line* (Stornoway, 2005);
Francis Collinson, *The Traditional and National Music of Scotland*
(1966); the School of Scottish Studies' *Gaelic Psalms from Lewis*;
the *Salm* recordings.

## Engine and tests

`src/salm/`: the tune, the precentor and the four parts, with no
Rack code. To be checked by numbers:

- A taught line comes out at PRECENTOR with the same notes and
  lengths.
- With DRIFT and GRACE at nothing, the four parts are the same, and
  each note is STRETCH times as long as it was taught.
- With GRACE up, every part still sings every note of the line in
  order, and every note it adds is one of the tune's own.
- No part's gate falls between its coming in and the end of the
  line.
- Every part is on the last note when the gates fall, and DONE comes
  once for each line.
- With DRIFT up, the parts are apart in the middle of a line by
  about what DRIFT says.
- LOW parts are exactly an octave under.
- The opening: no giving out for the first two lines of the first
  verse; every line after is given out.
- Live: a line played in with LEARN off is answered and not kept.
- A line of one note, a line of thirty-two, a note a minute long, a
  tune of one pitch: nothing breaks.
- The tune and the characters come back with the patch.
- What it costs.

## Limits to say plainly

- **No words.** Æðm sings vowels. VOWEL gives the look of words, not
  a psalm.
- **Four singings, not forty.** Each of Æðm's parts is up to sixteen
  singers who agree on their notes. A second Salm and a second
  choir doubles it.
- **The ornaments are made up from descriptions.** They are the
  kinds the sources name, placed where I guessed.
- **The gathering is my guess** at what happens at a line's end.
- **It reads a pitch at a gate's rise**, so a tune taught from a
  sequencer has that sequencer's lengths, and a line with no rests
  needs END or it runs on into the next.
- **Free time.** There is no clock in or out. DONE, LINE and VERSE
  are how the rest of a patch follows it.

## As built

Built 2026-12-28: `src/salm/Lining.hpp` and `.cpp` (the engine, no
Rack code), `src/Salm.cpp` (the module), `res/Salm.svg`,
`test/test_salm.cpp`. 24 HP. It has every control, jack and output of
this page.

**The tune built in is FRENCH, and only FRENCH.** It is in the
Scottish Psalter of 1615 and is the tune England calls DUNDEE. Its
notes were checked against three places that agree: the melody as
the hymn-tune index at hymnary.org gives it (13451 23432 11715,
marked public domain), the sol-fa of an old tune index, and the
soprano line of the Mutopia Project's public-domain engraving, which
is where the last line and the raised fourth of the third line were
read from. Its keynote is at 0 V; it went in at half a second a note
with a second for each line's last. A second tune was wanted
(COLESHILL). Its opening could be found but not a whole melody from a
source I could check, so it was left out. A new module comes with
FRENCH in it, so that SING does something at once.

**Where it differs from the draft.**

- **A note the tune has only once is not used to grace.** FRENCH has
  a raised fourth and a sixth once each. Taken into the scale they
  made every passing run chromatic. So the scale for ornaments is the
  notes the tune has twice or more, unless that leaves fewer than
  three, when it is all of them.
- **No turn on a line's last note.** That is where the parts gather,
  and it is held plain.
- **HOLD is a quarter of a second to 6 s**, not none to 6 s: with no
  hold at all the gates fell as the slowest part arrived.
- **A gate's height** is the part's own level (85% to 100%) times a
  rise from 55% to full over the first second and a half of a line.
  The draft said only that it would be softer coming in.
- **The gates fall over a tenth of a second or so**, not together.
- **A breath is kept.** However JOIN, PRESS, HOLD and STRETCH are set,
  a part's gate is down for 0.4 s between lines; a part that would
  come in sooner comes in late, and the line's end waits for it.
- **SING off finishes the line in hand**, and LEARN on does the same
  to a singing that is under way.
- **In the opening the precentor has one long gate** for the whole
  line, at the parts' pace, and a part that joins comes in where he
  is. Each part's place in the queue is its character's, so the same
  one is first every time until NEW.
- **Live answering uses the tune's notes and the line's own** to
  grace with. With no tune, the line's alone.
- **VOWEL follows one of the middle parts**, and the precentor until
  two parts are in.
- **STRETCH, DRIFT, GRACE, JOIN, PRESS and HOLD are read as a line
  begins** and hold for that line.

**Checked, by numbers; I cannot listen.** `make -C test salm`: 110
checks, none failed. In Rack, with `make SELFTEST=1`: 27 checks, none
failed. Among them:

- A taught line comes out at PRECENTOR with the notes, lengths and
  gate lengths it was played with.
- With DRIFT and GRACE at nothing every part sings the line's notes
  and only those, each STRETCH times as long.
- With GRACE at full, over two verses of FRENCH: every part sings
  every note of every line in order; every added note is one the tune
  has; there are more ornaments than half the notes; some come from
  above and some from below; each part's gate rises once a line.
- When a line ends every part is on its last note.
- With DRIFT at full the slowest part takes 1.7 to 2.3 times as long
  as the quickest to reach a line's last note, and is the slowest in
  every line. The draft's check, "apart by about what DRIFT says", is
  this.
- JOIN at nothing: 0.6 s after he has finished. In the middle: as he
  ends. At full: at the start of his last three notes.
- PRESS at full: the next line is given out HOLD before the gates
  fall.
- The opening: one gate from the precentor for each of the first two
  lines, the parts in one at a time through the first (more than a
  second apart), all with him for the second, the third given out;
  the second verse given out from its first line.
- A line played in with LEARN and SING off is answered once and not
  kept.
- One note, thirty-two notes at STRETCH 8, a note of seventy seconds,
  a tune of one pitch, ten minutes of every control thrown about:
  every output a number and in its range.
- The tune, the characters and the opening's setting come back with
  the patch.
- A minute of singing at 48 kHz costs 0.08% of one core.

**Not done.**

- The second tune.
- Anything in **Later**.
- The ornaments and the gathering are still my guesses, and every
  range and chance is a first value. The user is the one to say where
  they are wrong.

## Later, not in this draft

- The precentor's own gracing, and a pace for his chant apart from
  the pace taught.
- Words: the vowels of a typed text.
- Eight parts, for two choirs.
- A part that loses its place and finds it again.
- Lines of unlike pace within one tune.
- A knob for each kind of ornament.
- A switch for each part's octave.
- A scale set on the panel.
