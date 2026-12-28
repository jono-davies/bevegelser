# Belhring: spec

A sequencer that rings changes: four to eight bells rung in rows by the
English ringers' methods, with no dice, and with the conductor's calls
as buttons and jacks so that it can be played. It is a player of pitch
and gates, as Folm and Bede are, and not a voice.

Its subtitle is CHANGE RINGER. *Belhring* is from Old English:
Bosworth-Toller infers a noun *hring*, a sound, from the compound
*bel-hring*, and another dictionary site gives *bel-hringes beácn*, a
sign by bell ringing. That is what a search showed; I did not open the
entries.

It was drafted on 2026-12-28, its questions were put to the user and
answered (see **Decided**), and it was built the same day on the
user's "Build it". What follows is the draft as the user agreed it;
where the module came out otherwise, **As built** at the end says so.

## Decided

On 2026-12-26 I proposed, among ideas for further modules, a "change
ringing sequencer (Belhring): up to eight notes rung in rows by the
English methods (plain hunt, Plain Bob, Grandsire), no dice, never
repeating a row until it comes round". The user said of the list: "All
sound good, lets remember those."

On 2026-12-28 the user said "Belhring, research that one". I put four
directions to them: the method ringer, the conductor, the band, and the
row as a routing; and recommended the first two as the module, the
third as a knob or two, and the fourth later. The user answered:
"Draft it".

The same day the user said "Go through questions" and answered the
nine the draft ended with, by question cards. Each answer was the one
the draft had recommended:

| Question | The user's answer |
|---|---|
| The name | Belhring |
| The subtitle | CHANGE RINGER |
| The bells' notes | A scale from TUNE and SCALE, or a polyphonic cable at RING in its place |
| How many bells | Four to eight |
| The handstroke gap | A switch, closed as it comes |
| STRIKE | In, at nothing as it comes |
| When it comes round | It rings on, and ROUNDS marks it; standing is in the menu |
| Typed methods and callings | Both, in the menu |
| The bell triggers | Eight jacks on the panel |

## What change ringing is

A ring of bells is tuned to a scale, the highest the treble and the
lowest the tenor, and numbered from the treble down. One **row** is
every bell struck once. **Rounds** is the row from treble to tenor.
The ringers do not play tunes: from one row to the next, each bell
either keeps its place or swaps with its neighbour, so the order
changes a little at a time. A **method** is a rule for those changes,
short enough to be learned by heart. A piece of ringing starts in
rounds and ends when it comes back to rounds, and it is **true** if no
row has been rung twice.

- The number of rows there can be, the **extent**, is 24 on four
  bells, 120 on five, 720 on six, 5,040 on seven and 40,320 on eight.
- **Plain hunt**, the simplest method, has every bell walk from the
  front to the back and return. It comes round after twice as many
  rows as there are bells.
- Other methods are plain hunt with a small deviation each time the
  treble leads, which sends the other bells on to new work. Their
  **plain course** is longer: 60 rows for Plain Bob on six bells.
- To go further than the plain course, a conductor makes **calls**: a
  **bob** or a **single** replaces one change with another at a set
  point, and the bells come out of it in a new order. Grandsire on
  five bells reaches all 120 rows with plain, bob, plain, bob, plain,
  single, rung twice.
- A method is written in **place notation**, one short string: `x`
  for every pair swapping, digits for the places that stay while the
  rest swap, dots between changes, and a comma where each side is to
  be read forwards and then back. Plain Bob on six bells is
  `x16x16x16,12`.
- Ringers leave a gap of one blow before each handstroke row, which
  is after every two rows: the **handstroke gap**. Bands in the Devon
  call change tradition leave none.

## What it does

**A clock pulse is a blow.** Each pulse at CLOCK, one bell strikes: the
next in the row. With no cable there the module keeps its own time, at
PACE. After the last bell of a row the next row begins, changed as the
method says.

**The bells.** BELLS is how many, four to eight. Their notes are a
scale: TUNE is the tenor's note and SCALE the scale, and the bells go
up it from the tenor, so eight bells in a major scale are an octave,
as a real ring is. A polyphonic cable at RING replaces the scale with
its own notes, the first channel the treble, so any chord from
elsewhere can be the ring. V/OCT is added to every bell.

**The method.** METHOD chooses among the methods built in for that
many bells, and the screen names it. COVER keeps the tenor last in
every row and rings the method on the bells above it, as ringers do
with methods for odd numbers. A new method is taken up at the next
lead end, where ringers splice one method to another. The methods to
be built in, each reckoned out from its notation (see **What was
checked**):

| Bells | Methods |
|---|---|
| 4 | Plain Hunt; Plain Bob Minimus, whose plain course of 24 is the extent |
| 5 | Plain Hunt; Plain Bob Doubles (40); Grandsire Doubles (30); Stedman Doubles (60) |
| 6 | Plain Hunt; Plain Bob Minor (60); Little Bob Minor (40); St Clement's College Bob Minor (60); Kent and Oxford Treble Bob Minor (120); Cambridge Surprise Minor (120) |
| 7 | Plain Hunt; Plain Bob Triples (84); Grandsire Triples (70); Stedman Triples (84) |
| 8 | Plain Hunt; Plain Bob Major (112); Little Bob Major (56); Double Norwich Court Bob Major (112); Kent Treble Bob Major (224); Cambridge, Yorkshire and Bristol Surprise Major (224) |

The module's menu also takes **a method typed in**: its place
notation, and the changes a bob and a single put at its lead end. So
any method a ringer can write down can be rung. Only `x` or `-`,
the place figures, the dot and the comma are read; jump changes are
not.

**GO** is a button and a gate jack. While it is on, the method is
rung. While it is off the band stands: the row it is in is rung over
and over, as ringers ring rounds before the conductor says go. As it
comes GO is off and the module rings rounds. **RESET** puts the bells
back in rounds at the start of a lead.

**The conductor.** BOB and SINGLE are buttons with jacks. A press, or
a trigger, arms the call, its light blinks, and it is made at the next
lead end, the one place where the method takes it. One call is taken
at a lead end; a later press replaces an earlier one. Stedman, which
has no lead end of that kind, takes its calls at the end of each six.
A calling can also be typed in the menu, a string of `p`, `b` and `s`,
one letter a lead, rung round and round: `pbpbps` for the 120 of
Grandsire Doubles. With a calling typed, the buttons still work, and
replace that lead's letter.

**Call changes.** With GO off, SWAP changes the row by hand. PLACE, a
knob with a CV jack, picks a pair of neighbouring places, and a press
of SWAP or a trigger at its jack swaps the two bells in them at the
next handstroke. That is call change ringing, and with a sequencer at
PLACE and SWAP it is a way to write a row by voltage. With GO on,
SWAP does nothing.

**Truth.** The module remembers every row rung since rounds. TRUE is
a gate that is high until a row is rung a second time, and a light.
The screen counts the rows rung against the extent. When the bells
come back to rounds, ROUNDS fires, the count starts again and TRUE
goes high.

**The band.** Two things here are about how it is struck and not what
is rung:

- **GAP**, a switch: closed, row follows row; open, one blow's rest
  is left after every two rows, so two rows of six bells are thirteen
  pulses long and of eight, seventeen.
- **STRIKE** is how unevenly the band strikes: at nothing every blow
  is on the pulse; turned up, each ringer is a little early or late,
  partly a habit of that ringer's own and partly by chance. This is
  the only chance in the module. To be early a blow has to be held
  back first, so with STRIKE up every blow is late by a fixed part of
  a pulse and the errors fall either side of that.

**What comes out.**

- **V/OCT and GATE**: the bell being struck, one note a blow. GATE
  LENGTH is how much of the blow the gate is high for, up to all of
  it.
- **1 to 8**: a trigger jack for each bell, the treble first, fired
  when that bell strikes. Every bell strikes once in each row and no
  two together, so eight drums or voices patched here each sound once
  a row, in an order that does not repeat until it comes round.
- **ROW**: a trigger as each row begins. **LEAD**: a trigger at each
  lead head. **ROUNDS**: a trigger when the bells come round.
- **HAND**: a gate, high through handstroke rows and low through
  backstroke.
- **TRUE**: the gate above.
- **PATH**: the place of one bell in the row as a voltage, 0 V at the
  front to 10 V at the back, stepped once a row. WATCH picks the
  bell; as it comes it is the treble. In plain hunt it is a staircase
  up and down; in a method it is that with the dodges and places in
  it. It is the line ringers learn a method by, as a modulation.

## What goes in and what comes out

In: CLOCK, RESET, GO (gate), BOB, SINGLE, SWAP (triggers), PLACE (CV),
RING (polyphonic V/oct, the bells' notes), V/OCT (added to all),
METHOD (CV).

Out: V/OCT, GATE, eight bell triggers, ROW, LEAD, ROUNDS, HAND, TRUE,
PATH.

## Controls

| Control | What it does | As it comes |
|---|---|---|
| BELLS | 4 to 8. Changing it puts the bells in rounds | 6 |
| METHOD | The methods for that many bells | Plain Hunt |
| COVER | The tenor stays last and the rest ring the method | Off |
| PACE | Blows a minute with no clock, 30 to 1,200 | 240 |
| TUNE | The tenor's note | C3 |
| SCALE | Major, minor, the two pentatonics, Dorian, whole tone, fifths and octaves | Major |
| GATE LENGTH | How much of a blow the gate is high | Half |
| STRIKE | How unevenly the band strikes | None |
| GAP | Closed or open handstroke | Closed |
| WATCH | The bell whose place is at PATH | The treble |
| PLACE | Which pair of places SWAP swaps | 1 and 2 |
| GO | The method is rung; off, the row is rung over | Off |
| BOB, SINGLE | Arm a call for the next lead end | |
| SWAP | Swap the bells in the pair PLACE picks | |
| RESET (jack) | Back to rounds | |

In the menu: a method typed in (name, notation, bob, single); a
calling typed in; "Stand when it comes round", which turns GO off at
rounds.

## Screen

The rows as they are rung, written in figures as ringers write them,
the newest at the bottom and the older ones moving up, with the bell
being struck lit. A line is drawn through the treble's figures from
row to row, and another, in red, through the watched bell's: the two
lines a ringer draws to learn a method. At the right: the method's
name, the lead and the row within it, rows rung against the extent,
TRUE or in red FALSE, and the call that is armed.

## Panel

About 30 HP, the house panel: title BELHRING, the subtitle beside it,
the screen under the rule. Large knobs for BELLS, METHOD, PACE, TUNE,
SCALE, GATE LENGTH, STRIKE and WATCH. Under them the conductor's row:
GO, BOB, SINGLE and SWAP, each a button with its jack, PLACE with its
jack, and the COVER and GAP switches. Then the inputs, and the eight
bell jacks in a row numbered 1 to 8. On the plate: V/OCT, GATE, ROW,
LEAD, ROUNDS, HAND, TRUE and PATH.

## What is its own, and what was looked at

The rules, the methods and their names are the ringers' own, some of
them three and a half centuries old, and are followed as written:
this module is meant to ring them correctly.

What is the module's own: the conductor as jacks, so calls can come
from a hand or a patch; call changes by a place and a trigger; truth
as a gate; a bell's path as a voltage; a trigger for each bell; the
ring's notes from a chord; the band's striking.

What was looked at (2026-12-28):

- The Central Council of Church Bell Ringers' Framework for Method
  Ringing, edition 2, for the definitions (row, change, method, call,
  truth, extent) and for place notation, with its two worked examples
  of the comma.
- Wikipedia's pages on change ringing, method ringing, Grandsire and
  plain hunt, for the extents, plain hunt, the notations of Plain Bob
  Minor and Doubles, and the calling for Grandsire Doubles.
- The ringers' wiki for Stedman's quick and slow sixes, and a
  ringing teachers' page for the handstroke gap, both as a search
  showed them.
- A Disting NT script, "Tintinnalogia" by Electrum Modular (February
  2026), which is change ringing as triggers for a sample player. I
  read a post about it and not the script, and do not know which
  methods it rings or whether it takes calls.
- In VCV Rack I found no change ringing module, only a forum patch
  from 2023 that plays call changes on eight bells. A few searches;
  I cannot say none exists. This module is not to be described as
  the only or the first of its kind.

**The Council's methods library** (over 20,000 methods, as text and
XML) states no licence, only a copyright notice. It is not to be
copied into the repo or the plugin. The few methods built in are
written here as their notations, which are old and are facts, and a
user can type any other.

## What was checked

By reckoning, in a throwaway script and not yet in the repo: each
notation above was expanded and rung from rounds until it came round.
Every one gave a true course of the length in the table. With calls:
Grandsire Doubles with plain, bob, plain, bob, plain, single, twice,
gave 120 rows all unlike; Plain Bob Doubles with a bob at every fourth
lead, three times, gave 120; and for Plain Bob Minor a search of mine
found a calling, `ppppbppsbb` six times, that gives all 720. The
Framework's two comma examples expand as it says they do.

The notations themselves, other than those of Plain Bob Minor and
Doubles, Grandsire Doubles and Stedman, were from my memory when this
was drafted. They have since been checked against a ringers'
collection of methods: see **As built**.

## Engine and tests

`src/belhring/` with no Rack code, `test/test_belhring.cpp`. The
engine: a reader of place notation; a ringer that holds the row,
applies the next change, and knows where it is in the lead; calls as
changes put in place of others; a record of rows rung, one bit for
each row of the extent; the scale and the notes; the blow clock, the
gap and the striking.

Tests:

- place notation: `x`, places, places left out at the ends, the dot,
  the comma, and the Framework's two examples; what is not notation
  is refused and the method is left as it was;
- in every row of every built-in method each bell appears once, and
  from row to row no bell moves more than one place;
- each built-in method's plain course is the length in the table and
  is true, and Plain Bob Minimus's is the extent;
- the three callings above give 120, 120 and 720 rows, all unlike;
- a bob or a single is taken only at a lead end, one to a lead, the
  later press winning; Stedman takes them at the six ends;
- TRUE falls on the blow a repeated row begins, and not before;
  ROUNDS fires when it comes round and TRUE is high again;
- COVER keeps the tenor last in every row;
- GO off rings the same row over; SWAP then swaps exactly the pair
  PLACE picks, at a handstroke, and does nothing with GO on;
- a new METHOD is taken at a lead end and not before; BELLS puts it
  in rounds;
- a pulse is a blow; with GAP open there is one silent pulse after
  every two rows and nowhere else;
- with STRIKE at nothing every blow is on its pulse; turned up, no
  blow is out of its place in the row and none is lost;
- the notes are the scale from the tenor up, or the RING cable's;
  each bell's trigger fires once a row; PATH is the watched bell's
  place; ROW, LEAD and HAND are where they should be;
- every output is a number whatever comes in, and what it costs.

## Limits to say plainly

- One bell at a time: V/OCT and GATE are one voice. Bells ring over
  one another only through the eight trigger jacks.
- Four to eight bells. Ringers go to twelve and beyond.
- It rings what it is told. It does not compose, and it will ring a
  false touch if the calls make one; TRUE says so.
- Rung on a scale it sounds like bells being rung, a falling scale
  coming apart and together. On a chord or on drums it does not.
- A plain course is short: Plain Hunt on six bells is twelve rows.
  The long, unrepeating ringing is in the calls.

## Later, not built

- The row as a routing: eight inputs sent to eight outputs in the
  order of the row, as an expander.
- Weight: heavy bells striking later and ringing longer.
- Starting from a named row in place of rounds (Queens, Tittums,
  Whittingtons, Kings). The rows I remember for these are not
  checked.
- Nine to twelve bells.
- Jump changes in typed notation.
- A velocity output, the tenor and the treble's lead louder.
- The whole row as a polyphonic cable.

## Open

- **By ear, all of it.** I cannot listen; my checks are by numbers.
  PACE, STRIKE's reach and the gate lengths are at first values.
- **The calls** are the least sure part. Plain Bob's and Grandsire's
  give the extents ringers say they give, and Stedman Doubles' single
  gives its 120. The singles of Kent, Oxford, Bristol and Double
  Norwich, and Plain Bob Triples' calls, rest on a ringer's page that
  describes them in words and on my reading of it; nothing reckoned
  confirms them beyond that the rows stay rows. A ringer would know
  at once, and a typed method can carry other calls.
- **Tintinnalogia** was not read; if the user knows it, they will
  know how far this overlaps.
- **The name's entry** in the dictionary has not been opened.

## As built

Built 2026-12-28: `src/belhring/Ring` (the engine, no Rack code),
`src/Belhring.cpp`, `res/Belhring.svg`, `test/test_belhring.cpp`.
30 HP.

**The methods were checked before they went in.** Twenty pages of
rsw.me.uk's Blue Line collection were read (2026-12-28), one for each
built-in method but Plain Hunt. Every notation in the draft agreed
with its page, and the tests hold each method to the page's figures:
the lead's length, the plain course's length, and the first lead
head. The Council's library was not read or copied. Erin, Reverse
Canterbury and Double Oxford, reckoned for the draft, were left out.

**The calls**, as place notation put in place of the method's own:

| Method | Where | Bob | Single |
|---|---|---|---|
| Plain Bob, Little Bob, St Clement's, Kent, Oxford, Cambridge, Yorkshire, Bristol (six or eight) | lead end | `14` | `1234` |
| Plain Bob Doubles | lead end | `145` | `123` |
| Plain Bob Triples | lead end | `147` | `12347` |
| Double Norwich Court Bob Major | lead end | `16` | `1678` |
| Grandsire Doubles, Triples | the last two changes | `3.1` | `3.123` |
| Stedman Triples | changes 3 and 9 of the twelve, the sevenths between the sixes | `5` | `567` |
| Stedman Doubles | changes 6 and 12, the middle of each six | none | `345` (slow), `145` (quick) |

They come from a ringers' page on standard calls (in words: a place
in fourths for seconds, or in N-2 for N; Kent, Oxford and Bristol
with fourths place bobs whatever the stage), from the ringers' wiki
on Stedman (Triples: fifths for sevenths, and `567`; Doubles: a
single in the middle of a six on the two bells behind), and from my
memory for Plain Bob Doubles and Triples and Grandsire. Reckoned:
Grandsire Doubles `pbpbps` and Plain Bob Doubles `pppb` give 120,
Plain Bob Minor `ppppbppsbb` gives 720, and Stedman Doubles with a
single and the same again sixty rows on gives 120.

**Where it differs from the draft, or says more:**

- A calling's letters are one for each place a call can be made, not
  one a lead: the same thing for all but Stedman, where it is one a
  six. `-` is read as a bob.
- METHOD gives each method an equal share of the knob; the typed
  method, when it reads for the bells there are, is the last. What is
  typed is read again whenever the number of bells changes, so one
  notation can serve more than one stage.
- A typed method's calls are at its lead end only.
- Rounds is rung as a backstroke, and a change is only begun at the
  stroke it belongs to: after GO the band may ring one more row
  first. HAND is low through the opening rounds.
- ROUNDS, the count and TRUE go by the row the ringing set out from.
  That is rounds unless call changes made another row, and a call
  change starts the count again.
- TUNE moves in semitones, C1 to C5.
- STRIKE at the top is up to half a blow late: six tenths of it a
  habit each ringer has at each stroke, four tenths chance.
- Until two pulses of a clock have come, a blow's length is not
  known: gates are 5 ms and STRIKE does nothing.
- A rest in an open lead drops the gate even when GATE is at the top.
- A light by each bell's jack, and a red one by TRUE for false.
- V/OCT out is held within 10 V either way.
- Where the ringing had reached is not kept in a patch: it opens in
  rounds. GO, the typed method, the calling and "Stand when it comes
  round" are kept.
- Three bells are rung only as four with COVER.

**Checked:** `test/test_belhring.cpp`, 367 checks, none failed; the
in-Rack self-test, 31 checks, none failed; under 0.1% of one core.
The panel was rendered and looked at.
