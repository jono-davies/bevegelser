# Brosnian: spec

A module for the Raskeld Modular plugin: a looper whose loop dies. It
records what is played into it and plays it round, and each pass the tape
sheds a little, until what is left is gaps and then nothing. It holds for a
while and then goes quickly, as rot does. What it lets go is not thrown
away: it comes out of a second pair of outputs. And the dying is given to
the patch as voltages and gates, so the ruin of the loop can play other
things. (Old English *brosnian*: to decay, to rot, to perish; Bosworth and
Toller give *corrumpi, deficere, dissolvi, perire*, and one of their
examples is of a city's walls decaying with age.)

What the user asked for is under **Decided**. Everything else was a proposal
of mine, which the user then said to build as it stood. It is built: what
was built, and where it differs from the draft, is under **As built** and
**My choices**. What is unsettled is under **Open**.

## Decided

On 2026-12-26 the user asked for ideas for further modules: "Particularly
any gaps in what I've built so far which we could put a twist on." Among
mine was this one, as I put it then: a live looper whose tape sheds a little
each pass, holding and then collapsing, with a "what is left" voltage and a
trigger at each dropout. The answer to the whole list: "All sound good, lets
remember those." Later the same day, asked what else was on the list:

> Spec out Brosnian

So: the name is Brosnian, and a draft is wanted of a looper that dies in
that way. The rest of the draft is mine, and most of it is new here: FIRST,
SPREAD, the SHED outputs, what happens to an overdub on worn tape, MEND,
KEEP, GONE and LENGTH.

The draft ended with ten open questions. Asked "Build Brosnian as drafted?",
the answer, the same day:

> Build as drafted

So every open question but the last two is settled the way the draft had
it: the SHED outputs are in, an overdub takes only where there is oxide,
FIRST runs from quiet to loud with the grain in the middle, GAP is a gate,
SPEED, REVERSE, THRU and DUST are in, the loop is 60 seconds at most and is
saved with the patch. The subtitle was left to me (see My choices).

Later the same day, with it built:

> Given it's supposed to emulate tape can we add wow and flutter to it too?
> Should that not degrade with loops as the tape stretches?

So: wow and flutter, growing as the loop is played. How they grow, the
knob, its jack and every number are mine: see Wow and flutter.

Asked then whether the wow should keep growing with every pass even with
WEAR at nothing, or stay tied to the wear as built:

> Keep it tied to wear

Also asked, of the REC jack: whether it wants a gate or two triggers. It is
two triggers, and offered a gate mode as a menu choice the user said:
"Leave as triggers".

Later the same day, shown everything still outstanding (this draft's Later
list among it):

> Build out everything else you have for brosnian.

So the five things that were under Later are built. What each became, its
controls and every number are mine: see The rest of the list.

## What it does

Two things are kept apart inside it. **The tape** is the sound that was
recorded, and it is never worn: it is as it went in until it is recorded
over. **The oxide** is how much of the tape is still there to be heard, a
number for every 5 ms of the loop (a *flake*), from all of it to none. Only
the oxide wears.

```
IN ─► REC, DUB ─► the tape ─► the head ─┬─ what the oxide holds ─► (+ DUST) ─► OUT L, R
                     ▲                  └─ what it has let go ───────────────► SHED L, R
                     │
                 the oxide ─► LEFT, HEAD, GAP, GONE          the seam ─► END
                 ▲ wears each pass (WEAR, FIRST, SPREAD)
                 └ MEND makes it whole; KEEP stops the wearing
```

With DUST at nothing, OUT and SHED added together are the loop as it was
recorded, always. So the loop does not have to vanish as it dies: it can
move, from the dry sound into a reverb, or from one side to the other.

### Recording

- **REC** (a button, and a trigger jack that does what a press does). The
  first press starts a new tape; whatever was there is thrown away. The
  second closes it, and it plays from its start, at once. The loop is from
  a tenth of a second to 60 seconds long; at 60 it closes itself.
- **LENGTH** (a switch, FREE or KEPT). At KEPT, once there is a loop, a
  press of REC records for exactly the length of the loop that is there and
  closes itself: one trigger replaces the loop with what is playing now and
  the length does not drift. At FREE every recording is as long as it is
  made.
- **DUB** (a latch, and a gate jack). While it is on, what comes in is
  added to the tape as the head passes. **It takes only where there is
  oxide**: on tape that is half gone it takes half, and into a hole it does
  not take at all. A sound laid on a dying loop is born with the loop's
  holes in it.
- A new recording is new tape: all its oxide, and no passes.
- The ends of the loop are joined over 10 ms, and a recording starts and
  ends over 5 ms, so neither clicks.
- **THRU** (a switch): whether what comes in is also heard at OUT.

### Wearing

Each time the head passes a flake, the flake sheds some of its oxide. How
much is three knobs.

| Control | What it does | Law (first values) |
|---|---|---|
| WEAR | How fast. It is told in passes: how many times round an ordinary flake lasts when nothing else is hurrying it. A CV jack | from never at nothing, about 2,000 passes just above it, 90 half way, 4 at full |
| FIRST | Where the dying starts. To the left the quiet parts of the loop are weakest and go first, so the loop dies down to its loudest moments: its hits, a rhythm. To the right the loud parts go first, and what is left is what was under them. In the middle it is the tape's own grain, which is made from the sound itself and so is the same every time for the same recording. A CV jack | at either end a flake at the weak extreme wears three times as fast as one at the strong |
| SPREAD | Whether it thins or tears. At nothing every flake wears on its own: the whole loop grows thinner, duller and quieter together, a little mottled. Turned up, the weakest tenth of the flakes start holes, and a hole eats the tape beside it: a flake beside bare tape wears sixteen times as fast (the draft said up to eight; see My choices). The sound between the holes stays whole, and the holes grow until they meet. A CV jack | at full, a flake away from any hole does not wear at all |

Turned up, SPREAD is what makes it **hold and then collapse**. For as many
passes as WEAR names, only the weak places are going and nine tenths of the
loop is untouched. Once they are through, every hole is growing at both
edges, and by my arithmetic with these first values nearly all the rest
goes in about that many passes again. The numbers are to be measured in the
engine's tests and then set by ear.

Measured (see As built): the draft's law did not hold at all, and was
changed until it did. With WEAR naming twenty passes and SPREAD at full, a
tenth of the oxide is gone after 18 passes with 71% of the flakes still
untouched, half after 23, nine tenths after 35, and all of it after 44.

Wear is by the pass, not by the clock: it is the tape going past the head.
At half SPEED the loop lasts twice as long in time.

### What a worn flake sounds like

- It is quieter, and duller before it is quieter: the top goes first. As a
  first value, all the oxide is flat to 20 kHz, half of it is 3 dB down in
  level with its top rolled off from about 2.5 kHz, and none is silence.
- The oxide under the head is read smoothly from one flake to the next, so
  a hole has edges 5 ms wide and does not click.
- **DUST** (a knob): the noise of the bare places. Hiss where the oxide is
  thin, and a crackle at the edges of holes, so that a gap is tape running
  with nothing on it and not a digital nothing. At nothing, none, and then
  OUT and SHED together are exactly the tape.

### Keeping and mending

- **KEEP** (a latch, and a gate jack). While it is on nothing sheds: the
  loop stays as worn as it is. This is how a state that is liked is held.
- **MEND** (a button, and a trigger jack). The oxide is made whole: the
  same sound, on new tape, with its passes counted from nothing again. The
  weak places are where they were, so it dies the same way again.

### The head

- **SPEED** (a knob, and a 1 V/oct jack): the tape from half speed to
  double, as recorded in the middle. Pitch and time go together, as on
  tape.
- **REVERSE** (a latch, and a gate jack): the tape the other way.
- The three gate jacks (DUB, KEEP, REVERSE) are states: while one is high
  it is the other way round from its button, as Stede's REVERSE gate is.
  The two trigger jacks (REC, MEND) are moments: each does what a press
  does. High is from 1 V, low again at 0.1 V.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| IN L, IN R | The sound to record. The right takes the left when it has no cable |
| REC, MEND | Triggers, as above |
| DUB, KEEP, REVERSE | Gates, as above |
| WEAR, FIRST, SPREAD | CV, 0 to 10 V across the knob, added to it |
| SPEED | 1 V/oct, added to the knob, within half to double |
| OUT L, OUT R | What the oxide still holds, with DUST, and the input if THRU is on |
| SHED L, SHED R | What the oxide has let go: the tape less what OUT has of it. Silent while the loop is whole, and the whole loop when it is gone |
| LEFT | How much oxide is left on the whole loop, 0 to 10 V. It moves slowly: this is the shape of the death |
| HEAD | How much is under the head now, 0 to 10 V. It moves with every hole: an envelope that the ruin plays, the same each pass until the holes grow |
| GAP | A gate, high while the head is over a hole (under a fifth of the oxide, and until it is back over three tenths). Its rise is the dropout. The holes are where they are on the tape, so this is a rhythm that keeps time with the loop and changes as the loop dies |
| END | A trigger each time the loop comes round, to clock or reset the rest of the patch |
| GONE | A gate, high once less than a fiftieth of the oxide is left, until the tape is mended or recorded again |

Patched to itself: GONE into MEND, and the loop dies and comes back for
ever. GONE into REC with LENGTH at KEPT, and when the loop has died it
takes a new one, of the same length, from whatever is playing then.

## Screen

The tape as a strip across the screen, start to end: the sound's outline,
bright where the oxide is whole, dim where it is thin, absent where it is
gone, so the holes are seen growing. A red line is the head. Above it, the
loop's length in seconds, the passes it has made, and how much is left as a
percentage. While recording the strip is red and grows.

## Panel

About 26 HP (30 as it now stands), in the house's black, bone and red. The screen across the top.
Under it the five knobs, WEAR, FIRST, SPREAD, DUST and SPEED, with a jack
under each but DUST. Under those the five buttons, REC, DUB, MEND, KEEP and
REVERSE, each with its jack beside it under the one name, and the two
switches, LENGTH and THRU. Along the bottom IN L and IN R, and on the bone
plate OUT L and R, SHED L and R, LEFT, HEAD, GAP, END and GONE.

## Saved with the patch

The tape, the oxide and the passes are saved with the patch, in the patch's
own storage folder as Snæd's kept copy is, so a patch opens with its loop as
worn as it was left. The tape is written only when it has been recorded on
since the last save (it can be 23 MB); the oxide is small (12,000 numbers at
most) and is written every time.

The menu: load a loop from a file (it is then new tape); save the loop to a
file, as it was recorded or as it sounds now; clear the tape.

## What is its own, and what was looked at

**The idea** is William Basinski's *The Disintegration Loops* (2002–2003):
in 2001, transferring tape loops he had made in the early 1980s, he found
the oxide coming off the tape as it passed the head, and let the loops play
until they were gone. Nothing of that record is used. What is taken is that
a loop's decay can be the piece.
(<https://en.wikipedia.org/wiki/The_Disintegration_Loops>)

**What others do.** In the loopers and tape delays I know of, a loop decays
because it is recorded again each pass a little quieter and duller (a
feedback under one, a "degrade" knob): the whole loop fades evenly. Tape
effects such as ChowDSP's degradation and chew modules damage a sound as it
passes, not a place on a loop. I searched once for a Rack module built on a
loop that tears in fixed places and found none, but I have not been through
the VCV Library for it: see Open.

**Looked for before building (2026-12-26), and found: tabes.** The VCV
Library has a disintegration looper already: *tabes*, in gosub's forsitan
modulare (GPL-3.0-or-later; the library lists version 2.17.4). Only its
manual was read
(<https://github.com/gosub/forsitan-modulare/blob/master-v2/doc/tabes.md>,
<https://library.vcvrack.com/forsitan/tabes>); its code was not opened.
Its manual names the same record of Basinski's as its idea. By that manual:

- each pass its write head records a slightly worse copy of the tape in
  place, so the loss gathers: the top dulls, it saturates, the level sags,
  hiss comes in and dropouts come more and more often. One knob (decay) is
  how much is lost a pass. It does not say that the damage belongs to
  places on the loop, or that it spreads;
- it keeps a clean copy of the recording off the tape, and a button
  (splice) puts it back and sets the age to nothing;
- it has wow that grows with age, a second play head that can start before
  the first has finished (overlap), and a send and return so that an
  effect outside is recorded back onto the tape and builds up each pass;
- overdub, with a level that is also how much of the old tape is rubbed
  out; polyphonic, 16 tracks; loops to 30 seconds; the loop is not saved
  with the patch;
- its outputs: the sound, the send, the play head as a ramp, the age as a
  voltage (0.1 V a pass), and a trigger each time round.

So the idea of a loop that rots is not new to Rack, and Brosnian must not
be described as the only one. What the two share: recording, overdub,
wear by the pass, putting the tape back as it was (its splice, MEND here),
a trigger each time round. What is Brosnian's and not in that manual: the
damage is in fixed places and is the same every time for the same
recording; FIRST; SPREAD and holes that grow, so that it holds and then
collapses; the SHED outputs; an overdub that takes only where there is
oxide; KEEP; LEFT, HEAD, GAP and GONE; LENGTH at KEPT; the loop and its
wear saved with the patch. What tabes has and Brosnian has not: the second
head, the send and return, polyphony. Both now have wow that grows as the
loop ages: tabes had it first, and the user asked for it here without my
having described tabes's to them beyond naming it in a list. Brosnian's
was already in this draft's Later list before tabes was found, and its law
is its own (see Wow and flutter). Nothing of tabes
was taken: no code, no name, nothing of its panel. Brosnian's design was
drafted before tabes was found and was not changed by it.

**In this plugin.** Snæd's WEAR wears a sample where it is played, into
dullness and then gaps that stay where they are; Blandan's wear is tape
dulling, hiss and dropouts on a strip. Brosnian's worn sound is of that
family, and should be: they are the same tape. What is Brosnian's own:

- it records, and overdubs; the others play or pass sound;
- damage that spreads from a hole, which is what makes it hold and then
  collapse;
- FIRST: the choice of what the loop dies down to;
- the SHED outputs: what is lost is kept, and can go somewhere else;
- an overdub takes only where there is tape;
- the dying as LEFT, HEAD, GAP, END and GONE, and MEND and KEEP as inputs,
  so that it can be patched round on itself.

No other maker's code, names or panel are used.

## Engine and tests

In `src/brosnian/`, with no Rack code, in three parts:

- **The tape.** The memory for 60 seconds of stereo at the engine's rate,
  got when the module is made or the rate changes and not in the audio
  path. Recording, with its fades; adding to it under DUB; reading it at
  any speed in either direction by four-point interpolation; the join at
  the seam. A tape recorded at one rate plays at the right pitch at
  another.
- **The oxide.** The flakes; the grain, made from the sound in each flake
  when the tape is closed; each flake's weakness from the grain, the
  flake's loudness and FIRST; the wearing law with SPREAD; MEND; the oxide
  under the head, read smoothly; LEFT, GAP and GONE.
- **The looper.** REC, LENGTH, DUB, KEEP, THRU; what a worn flake does to
  the sound (level, the low-pass, DUST); OUT and SHED; HEAD and END.

The cost is small: two reads of the tape and a low-pass a sample.

Tests, in `test/test_brosnian.cpp`:

- a recorded loop plays back as it went in, sample for sample, at SPEED's
  middle with WEAR at nothing; its length is what was recorded; the seam
  does not click;
- LENGTH at KEPT: a second recording is exactly as long as the first;
- at 60 seconds a recording closes itself; one under a tenth of a second is
  not kept;
- WEAR's law: with SPREAD at nothing an ordinary flake is gone in the
  passes it names, and at nothing never;
- KEEP: no flake changes while it is on;
- FIRST: at the left the quietest flakes of a made-up loop are gone before
  the loudest, at the right the other way, and in the middle the same
  recording dies in the same order twice;
- SPREAD: at nothing all flakes go together; at full the holes start at the
  weakest tenth and grow from their edges; and the count of passes to lose
  the first tenth and to lose the rest, printed, to show the hold and the
  collapse;
- with DUST at nothing OUT and SHED together are the tape, at every sample
  and every state of wear;
- a worn flake is duller and quieter by the law; a hole's edge has no jump;
- DUB: on whole tape the input is added whole, on a hole not at all;
- MEND makes every flake whole and the passes nothing; the order of dying
  after it is the same as before;
- SPEED at double is an octave up and half as long; REVERSE is the mirror;
  wear is by the pass at any speed;
- LEFT, HEAD, GAP and its two thresholds, END once a pass, GONE and what
  lets it fall;
- GONE into MEND, and GONE into REC at KEPT, run for a hundred lives
  without going wrong;
- every knob all the way up with 10 V at every jack: every output still a
  number;
- the cost of a sample.

And in Rack, as for the other modules: the panel's jacks and buttons do
what they say, and a loop saved with a patch comes back as worn as it was.

## Wow and flutter (2026-12-26)

Asked for by the user (see Decided). A sixth knob, WOW, with a CV jack; the
knob row is now six across (WEAR, FIRST, SPREAD, WOW, SPEED, DUST) with a
jack under each but DUST. The panel is still 26 HP.

**What it is.** The head reads a little before or after where it should,
and how far wanders: two slow turns (0.5 and 1.3 Hz) are the wow and two
quick ones (6.3 and 10.9 Hz) the flutter. Because it is the place that
wanders and not the speed, the loop is exactly as long as it was, END
comes when it did, and the wearing is the same as with WOW at nothing.
The turns go faster as SPEED does, as a machine's would.

**How it grows.** It follows the oxide, which is this module's whole
account of how old the tape is, so it needs no state of its own: it grows
at the pace WEAR sets, stops under KEEP, goes back with MEND, and is right
when a patch is opened.

- Wow follows the whole loop: the knob squared, times 2% of pitch at the
  most, times (a quarter, plus three quarters of the oxide that has gone
  from the loop).
- Flutter follows the place: the knob squared, times 0.8% at the most,
  times (0.15, plus 0.85 of the oxide missing under the head). So thin
  places shake and whole ones between them do not, and the shaking is in
  the same places every pass, which is Brosnian's way and, as far as its
  manual says, not tabes's.

With SPREAD up this means the wow holds while the loop holds and comes on
as it collapses.

**Measured** (a 1 kHz tone, the most any one cycle is out by): WOW at
full, 0.60% on new tape, 1.65% with half the oxide gone, 2.66% with a
fiftieth left. WOW half way on tape half gone: 0.41%. In a thin stretch
the pitch moves more than two and a half times as much from cycle to
cycle as on the whole tape beside it.

**My choices here.**

- It follows lost oxide, not a count of passes. The user's words were "as
  the tape stretches", with each loop; this does grow with each pass while
  the tape is wearing, but with WEAR at nothing the tape never ages and the
  wow stays at its new-tape quarter. A wow that grew by the pass whatever
  WEAR said would need its own clock, and KEEP and MEND would have to be
  taught about it.
- New tape has a quarter of the wow, so the knob does something from the
  first pass.
- The tape is not made longer. Real stretched tape plays longer and lower;
  here the loop keeps its length, so END stays a steady clock.
- The default is the middle: about 0.15% on new tape, 0.7% at the last.
- WOW has a CV jack. DUST still has none.
- Recording runs true. A DUB is written where the wavering head is.
- "Save the loop as it sounds" leaves the wow out, since a file with one
  pass's wow in it would not meet itself at the seam.
- With WOW at nothing nothing is changed: the tape is read at whole
  samples as before, and OUT and SHED are still exactly the tape.

**Tested.** Eleven more checks in the engine (the laws above, the loop's
length, the wearing unchanged, no step in the sound when WOW is turned or
the tape mended, exactly true again a second after it is turned off) and
two in Rack (the knob and the jack).

## The rest of the list (2026-12-26)

Asked for by the user (see Decided): the five things this draft had put off.
The panel is now 30 HP (450 by 380). Everything new is at rest by default,
and at rest the engine gives, sample for sample, what the engine before it
gave: 15,995,655 samples of recording, wearing, dubbing, mending and
replacing compared, all the same.

**1. A clock for REC.** A CLOCK jack. With a cable in it a press of REC (or
a trigger at REC's jack) waits for the next beat, to start the tape and to
close it, so the loop is whole beats long and its END falls on the beat.
REC stays two triggers, as the user decided. A second press before the beat
takes the first back. REC's light blinks while a press waits, and the
screen says REC ON THE BEAT. A press within a millisecond after a beat is
that beat's and is done at once: in Rack a trigger made from the same clock
arrives a sample later for every module it has been through, and without
this it would wait a whole beat. A tape started late like that is closed
the same number of samples after its own beat, so it is still whole beats
long. A tape that closes itself (60 seconds, or LENGTH at KEPT) drops a
press that was waiting to close it. With the cable pulled, a press that was
waiting is done at once. The tape is not stretched to the clock afterwards.

**2. Mending by degrees**, both ways the draft named.
- *A trigger that gives back a part.* A PART knob beside MEND: how much of
  what is gone a press gives back, to every flake alike (a flake with 20%
  of its oxide and PART at the middle has 60%). At full it is the MEND
  there was, and only then are the passes counted from nothing. Default:
  full, so MEND does what it did.
- *A WEAR that runs backwards.* WEAR's knob is as it was (nothing to full);
  it is the jack that takes it below nothing. Knob plus CV under zero heals
  at the rate that much WEAR above zero wears. Each pass a flake gains
  `shed / factor x ((1 - SPREAD) + SPREAD x (1/root 3 + 16 x whole))`,
  the mirror of the wearing: the strong flakes come back soonest, and a
  flake beside whole tape (over three quarters of its oxide) sixteen times
  as fast, so holes close from their edges. With SPREAD at full the
  strongest flake away from any whole tape gains at exactly the rate named,
  so a tape with nothing left still comes back. KEEP holds the tape either
  way. A negative voltage at WEAR's jack used to be the same as nothing.

**3. More heads than one.** HEADS (1 to 4, in steps) and APART. Each head is
behind the one before by the same distance: `nearest x (even / nearest) ^
APART`, where even is the loop over the number of heads and nearest is
20 ms. So at full they are a round, and turned down they are echoes. Every
head reads the tape and its oxide where it is, with its own top rolled off;
they are summed, each at one over the root of how many. Only the first head
wears the tape, records at DUB, and is what HEAD and GAP tell of, so WEAR
means what it did whatever HEADS says. Heads coming and going fade over
5 ms. A head moved under a quarter of a second of tape slides there (at no
more than half as fast again, or half as slow, as the tape) and the pitch
bends; further, the heads after the first are faded out, moved and faded
in. A new tape has its heads set out afresh. The screen draws the other
heads as fainter red lines. No CV for either, and no outputs of their own:
there was no room without another row.

**4. Sticking and slowing.** A DRAG knob with a CV jack, the seventh in the
knob row. Tied to the wear, as the user decided for WOW: new tape does
neither.
- *Slowing* is real: the tape's speed is multiplied by `1 - DRAG x 0.4 x
  (1 - left)`, moving over a tenth of a second, so tape half gone at full
  DRAG is a fifth slow (3.9 semitones) and the loop takes a quarter longer
  to come round. It is linear in the knob, where WOW goes by its square,
  so that the middle of the knob can be heard.
- *Sticking* is in where the head reads, as wow is, so it does not change
  when the loop comes round. A catch is a matter of chance each sample, at
  `DRAG squared x 12 a second x (1 - the lesser of what is left on the
  loop and under the head)`. The tape is held for 15 to 90 ms (taking hold
  and letting go over 2 ms), and a held tape is not heard at all, at OUT
  or at SHED: a head gives nothing from tape that is not moving. Let go,
  it makes up what it lost with a time of 40 ms, running up to about three
  times as fast: a short squeal upward. Measured on a 1 kHz tone, at full:
  1.1 catches a second on tape a tenth gone (held 6% of the time), 4.9 on
  tape half gone (26%), 7.1 with a tenth left (37%); at the middle, 0.2,
  1.3 and 2.5. The catches come from a count of their own, started the
  same each time the module is made, so they are the same every time but
  no two passes are alike. Default: nothing.

**5. Another grain.** Eight grains, chosen in the menu and kept with the
patch (`grain` in the module's JSON). The first is the tape's own, a hash
of the sound on each flake. Each of the others is a hash of that, the
flake's number and the grain's number, so the same recording with the same
number dies the same way every time. The grain kept in `oxide.bin` is
always the tape's own; the choice is applied when the weak places are
worked out. A grain changed mid-wear moves no oxide: the holes there stay,
and new ones start at the new grain's weak places. The screen names a
grain that is not the tape's own, in red. With FIRST at either end the
grain hardly counts, as before.

**Panel.** Knob row: WEAR, FIRST, SPREAD, WOW, DRAG, SPEED, DUST, a jack
under each but DUST. Buttons: REC, DUB, KEEP, REVERSE, MEND, each with its
jack, then PART (MEND was third and is now fifth, to stand beside PART).
Below: IN L, IN R, CLOCK, LENGTH, THRU, HEADS, APART, the mark. The plate
is as it was. New params, inputs and the JSON key are added at the ends, so
a patch from before opens as it was, with the new controls at rest.

**Tested.** 60 more checks in the engine: mending by parts (7), the wear
run backwards (8), grains (8), drag (11), heads (13), the clock (12), and
the cost of it all (1). 17 more in Rack: the clock by the jack, PART, WEAR
below nothing, DRAG by knob and jack, two heads cancelling a loop of 55
cycles and combing it at 20 ms, what APART's tooltip says, the grain and
its keeping. With four heads, DRAG at full and another grain the engine
takes 106 ns a sample (0.51% of a core at 48 kHz) against 59.

## As built (2026-12-26)

30 HP (26 until the rest of the list was built). `src/brosnian/` (`Tape`, `Oxide`, `Looper`), `src/Brosnian.cpp`,
`res/Brosnian.svg`, `test/test_brosnian.cpp`.

**Tested.** The engine: 156 checks, none failed (`make -C test brosnian`).
In Rack, driven a sample at a time by the module's own self-test: 64
checks, none failed. (85 and 45 before WOW was added; 96 and 47 before the
rest of the list.) The panel was rendered and looked at. Not checked: by
ear, at all; under Rack's running engine with cables; the file dialogs;
Windows and Linux.

**The laws as they are now.**

- WEAR: an ordinary flake lasts 4 x 500^(1 - k) passes for the knob at k:
  about 1,900 just above nothing, 89 half way, 4 at full; never at nothing.
- FIRST: a flake's weakness is its grain in the middle, its quietness at
  the left and its loudness at the right, mixed between. Loudness is in dB
  under the loop's loudest flake, over 40 dB. The weakest flake wears three
  times as fast as the strongest. The grain is a hash of the flake's
  samples, so it is the same for the same recording and different for one
  that differs by a sample.
- SPREAD (b): what a flake sheds in a pass is
  `rate x weakness x ((1 - b) + b x (seed / sqrt 3 + 16 x bare))`, where
  `seed` is 1 for the weakest tenth of the flakes and `bare` is how bare
  the barer of its two neighbours is: nothing until the neighbour is under
  a quarter of its oxide, then rising to 1 when it has none. A flake is
  worn by what its neighbours were before this pass reached them, so a hole
  grows alike at both edges whichever way the tape runs.
- The sound of a flake with oxide o: level sin(o x 90 degrees), so half the
  oxide is 3 dB down; a one-pole low-pass at 20 kHz x (1/64)^(1 - o), so
  2.5 kHz at half and 312 Hz at the last, mixed in fully from an eighth
  gone; whole tape is not filtered at all. SHED is the tape less that.
- The oxide under the head goes evenly from the middle of one flake to the
  middle of the next, and never faster than all to none in 2.5 ms, so MEND
  and a new tape do not click either.
- DUST: hiss in proportion to the missing oxide (0.07 V rms on bare tape
  at full) and a crackle where the oxide under the head is changing.
- DUB: what comes in, times the oxide under the head, is added. Sound on
  sound is untouched to 10 V and squeezed so as never to pass 12 V.
- GAP: high under a fifth of the oxide under the head, until back over
  three tenths. GONE: under a fiftieth left on the whole loop.

**How it dies, measured** (noise, 400 flakes, FIRST in the middle, WEAR
naming twenty passes; passes to lose a tenth, half, nine tenths, all):

| SPREAD | a tenth | half | nine tenths | all |
|---|---|---|---|---|
| nothing | 2 | 10 | 21 | 28 |
| half way | 4 | 15 | 24 | 27 |
| full | 18 | 23 | 35 | 44 |

At full, 71% of the flakes had not been touched when the first tenth was
gone. With FIRST at an end the weak places lie together and the holes have
further to go: a made-up loop of five plucked notes over a pad (2.5 s,
WEAR naming ten passes, SPREAD at full) was gone after 23 passes with
FIRST in the middle and after 54 with it at the left; with SPREAD at
nothing, after 13. Backwards it dies as it does forwards. At WEAR full (four passes) a
hole can grow no faster than a flake a pass at each edge, so the collapse
there is slower than these figures in proportion.

**Cost.** 31 ns a sample playing, wearing and dubbing, 55 ns with WOW up:
0.15% and 0.27% of a core at 48 kHz. The dearest moment is working out again which flakes are weak (when
FIRST is moved, or after a DUB): 0.2 to 0.3 ms for a 60-second loop, a
quarter of the time 64 samples have.

**Memory.** The tape is 60 seconds of stereo at the engine's rate: 23 MB at
48 kHz, 92 MB at 192 kHz, for each Brosnian in the patch.

**Threads.** The tape's memory is got, and a loop remade for a new rate,
where Rack says the rate has changed (the engine is held still then). A
loop from a file is made ready on the menu's thread and handed over whole;
the audio thread swaps it in and leaves the old tape to be freed elsewhere.
A save reads the tape while the audio thread may be writing to it: a save
made while recording or dubbing can hold a mixture, and the tape is marked
to be written again at the next save.

**Saved with the patch.** `tape.wav` (32-bit float, the engine's rate) and
`oxide.bin` (each flake's oxide, grain and loudness, and the passes) in the
module's patch storage folder. The grain is saved and not made again, so a
loop that comes back dies as it would have. Where the head was is not
saved: the loop starts from its start.

## My choices

Where the build is not the draft, or the draft left it to me.

1. **The subtitle** is DYING LOOPER.
2. **SPREAD's law was changed**, because the draft's did not do what the
   draft said. As drafted (a flake wearing faster in proportion to its
   neighbours' missing oxide, up to eight times), the tape beside a weak
   place began to wear as soon as the weak place did, and the loop lost its
   first tenth in 4 passes of twenty: no hold. Now only tape that is nearly
   bare (under a quarter of its oxide) eats its neighbour, and it does so
   sixteen times as fast, not eight. That gives the hold (18 passes of
   twenty) and brings the rest in about as many passes again, which is
   what the draft promised. The very weakest flake is through in exactly
   the passes WEAR names.
3. **Defaults**: WEAR, FIRST and SPREAD at the middle, DUST at a quarter,
   SPEED as recorded, LENGTH at FREE, THRU on (so that with nothing
   recorded the module passes its input, as an effect in line does).
4. **The join does the fades' work.** The draft had a recording start and
   end over 5 ms and its ends joined over 10 ms. As built, the 10 ms of
   input after the loop is closed is laid over the loop's start, going out
   as the start comes in; that is the join and both fades. A loop being
   replaced goes out over 2.5 ms.
5. **While recording** LEFT and HEAD read 10 V (the tape going on is
   whole) and GAP and GONE are low. With no tape everything is at nothing.
6. **A jack found high** when the patch opens is not taken for a press of
   REC or MEND.
7. **A recording under way when the patch is saved is not kept**, and
   since REC threw the old loop away, nothing is.
8. **Files.** A loop loaded from a file is taken as it is: no join is made,
   so a file that is not a clean loop clicks at its seam. A sample of 1 in
   a file is 10 V, as in Stilk's files. Loops are saved as 32-bit float
   WAV. A file longer than 60 seconds gives its first 60.
9. **Randomize** leaves the buttons and switches alone: a random press of
   REC would be the end of a loop.
10. **Initialize** clears the tape, gives it its own grain back, and drops
    a press of REC that was waiting.
11. **The rest of the list**: that WEAR runs backwards by its jack and not
    by a wider knob (the knob's range is in patches already); that MEND's
    part is a knob and not a menu; that the heads are set by a distance
    between them and share one output; that only the first head wears;
    that DRAG is one knob for both slowing and sticking, and is at nothing
    by default while WOW is at the middle; that a held tape is silent;
    that the grain is in the menu; the millisecond of grace after a beat;
    and every number in that section.

## Limits to say plainly

- The wearing is a model. Real oxide does not come off to a law, and a real
  worn tape does other things too (it sticks, it slows, it prints through).
- OUT and SHED make the tape between them only with DUST at nothing.
- SPEED above the middle can fold the top of the sound back down, as any
  plain resampling does.
- The loop is saved when the patch is saved. A loop recorded and not saved
  is lost with the patch, as any unsaved change is.
- 60 seconds is the longest loop.
- A loop recorded to CLOCK is whole beats long, but the tape is not
  stretched to fit afterwards: a clock that changes pace leaves it behind,
  and so do SPEED and DRAG. A clock whose beats are not a whole number of
  samples apart drifts from the loop by under a sample a pass.
- A loop saved as it sounds is saved as one head hears it, without wow or
  drag.
- HEADS and APART have no CV, and the heads no outputs of their own.
- The catches of DRAG are chance: the same each time the patch is opened,
  not the same from pass to pass, and not in time with anything.

## Later, not in the first version

Nothing is left here. The five things that were (a clock, mending by
degrees, more heads, sticking and slowing, another grain) are built: see
The rest of the list.

Not asked for and not built, noted so they are not lost: CV for HEADS and
APART; an output for each head; a clock that the tape is stretched to;
print-through.

## Open

1. **The SHED outputs.** I think they are the best thing in it. They cost
   two jacks and one sentence of explaining. In or out.
2. **An overdub that takes only where there is tape.** It is true to the
   idea and may annoy in use. It could be a choice in the menu, or DUB
   could always take whole.
3. **FIRST.** Whether quiet-first and loud-first are the right two ends,
   and whether the middle (the tape's own grain) earns its place.
4. **GAP as a gate.** I first described a trigger at each dropout. A gate
   says more (when the hole ends, too) and its rise does a trigger's work.
   Or both, at the cost of a jack.
5. **SPEED and REVERSE.** They are a tape looper's ordinary things, not
   Brosnian's own. They could wait.
6. **THRU and DUST** could be left out to make it narrower: mix the input
   outside, and let a gap be silent.
7. **60 seconds**, and whether the loop should be saved with the patch at
   all (up to 23 MB beside the patch file).
8. **The subtitle.** DYING LOOPER, or LOOP THAT DIES, or another.
9. **The VCV Library** should be looked through for a looper that already
   tears in this way before it is built, so that this one is not a copy of
   something I have not seen. *Done 2026-12-26: there is one disintegration
   looper, tabes; see "Looked for before building". It degrades by
   re-recording and has none of FIRST, SPREAD, SHED or the dying as
   voltages, by its manual. Whether Brosnian is different enough to be
   worth having beside it is the user's to say.*
10. **By ear, all of it:** every law above is a first value, the sound of a
    worn flake most of all, and whether it should be made to match Snæd's.

Items 1 to 8 were settled by "Build as drafted" (see Decided). Still open:
10, and what the user makes of 9.

And of the rest of the list, by ear: how fast the tape comes back, how
often and how long it catches, how far it slows, whether a held tape
should be silent, whether DRAG should start above nothing, and whether
the heads want CV or outputs of their own. All of it was checked by
numbers only.
