# Tíd: spec

A module for the Raskeld Modular plugin: a clock that keeps time as a
person does. It hears a click, its own or one patched in, and plays
along with it: a little ahead or behind, wandering and coming back,
rushing when the music is loud, easing at the end of a phrase. The
click and the player both come out, so part of a patch can stay on the
grid while the rest pushes and pulls against it.

*Tíd* is Old English for time, an hour, a season: the word that is in
"eventide". That is from my memory of the dictionary; I have not
opened its entry. Its files and its slug are plain `tid` and `Tid`; the
mark is on the panel and in the manual. Its subtitle is HUMAN CLOCK.

The questions the draft ended with were put to the user and answered
(see **Decided**), and on 2026-12-28 the user said "Build it". It is
built. What follows is the draft as it stood; where the module came
out otherwise, **As built** at the end says so.

## Decided

On 2026-12-26 I proposed, among ideas for further modules, "a clock
that keeps time like a person (Tid): pushes and drags with memory, and
can lean on the mix's loudness; the plugin has no clock". The user
said of all of them:

> All sound good, lets remember those.

On 2026-12-28, shown the list again:

> lets work on tid

Then, the draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| The name on the panel: Tíd or Tíd? | **Tíd** |
| The subtitle: HUMAN CLOCK, TIMEKEEPER or LOOSE CLOCK? | **HUMAN CLOCK** |
| The same from RESET every time, or by chance? | **Same every time** (a choice of player in the menu, and a tick for a new take each time) |
| As it comes, steady or a little human? | **A little human** |
| Which outputs beside CLICK? | **Five fixed**: BAR, BEAT, 8TH, TRIPLET, 16TH |
| Swing? | **Straightens with tempo** (a tick in the menu makes it plain) |
| A TAP button? | **Yes** |
| When a patched clock stops or has not begun? | **Wait; a tick in the menu to carry on** alone at TEMPO |

I had recommended steady as it comes; the user chose a little human.
The other seven were as I recommended.

Everything else here, every control and every number, is mine.

## What a person's time is like

What I found (see **What was looked at**), in short:

- **It is not a metronome with dice.** A study of drummers and of
  people tapping to a click found that how far each beat falls from
  the click is not independent of the beats before: the errors hang
  together over long stretches. Listeners preferred a song whose beats
  were moved that way over one moved by plain chance. The same paper
  says the "humanize" of the audio programs it looked at is plain
  chance.
- **People are early.** Tapping to a steady click, people come a
  little before it, by some tens of milliseconds, and do not know it.
- **Two kinds of mending.** A player hears how far off the last beat
  was and takes some of that off the next one, without knowing it.
  Changing the tempo held in the head is slower and is done knowingly.
- **Swing straightens as the tempo climbs.** Measured on jazz
  drummers' ride cymbals: as long as 3.5 to 1 when slow, down to even
  at fast tempos (from an abstract and from others citing it; whether
  it falls in a straight line is disputed).
- **Loud and fast go together** in how music is shaped and heard. I
  did not find a study that measures players speeding up because they
  are loud, so LEAN below rests on what every band knows and not on a
  figure.

From my memory and not from a page read: an older model of tapping
(Wing and Kristofferson) in which each beat is a timekeeper's interval
plus a delay in the hand, so that a late beat tends to be followed by
a short gap; and that a practised player's beats spread by about ten
milliseconds and anyone else's by a few hundredths of the beat.

## What it does

**There is always a click, and a player who hears it.** The click is
steady. With no cable at CLOCK it is Tíd's own, at **TEMPO**, 20 to
300 beats a minute. With a cable there it is that clock, and the
player takes its tempo from it. The click comes out at **CLICK** as it
is. Everything else that comes out is the player.

The player has a beat of its own in its head: a place in the beat and
a tempo. Each beat it plays, it hears how far it was from the click
and mends some of that. What pulls it off the click is the rest of the
panel.

**FOLLOW** is how hard it holds to the click. At nothing it does not
listen at all: it takes the click's tempo when it starts and from then
is a band with no click, free to end up anywhere. Half way, it takes
half of each beat's error off the next. At full it is on the click
every beat and nothing can move it far. Past full, the last sixth of
the knob, it mends more than the error and overshoots: a nervous
player. A change of the click's tempo is followed more slowly than an
error in place, over a few beats.

**FEEL** is where it likes to sit: from behind the beat, through on
it, to ahead of it, up to an eighth of a beat either way (62 ms at
120). Because the player has its own beat it can be ahead of the
click, which something that only delays a clock cannot be. With FOLLOW
at nothing there is no click to sit against, and FEEL is instead a
tempo that creeps: up when ahead, down when behind.

**WANDER** is how far the tempo in its head drifts by itself. Each
beat the tempo moves a little from where it was the beat before, so it
goes somewhere and stays a while, and is drawn back toward the
click's tempo slowly. At full it can be a fifth faster or slower. How
far that takes the beats from the click depends on FOLLOW: held hard,
wander is a lean of a few milliseconds that comes and goes over bars;
held loosely, whole bars run fast.

**LOOSE** is the hand. Each pulse lands a little off where the player
meant it, by chance, each one apart from the last, and what the hand
got wrong is not carried on. Nothing to a tenth of a beat.

**LEAN** is what loudness does. Tíd listens at **IN L** and **IN R**,
over about a beat. Turned right, a loud mix makes the player rush;
turned left, a loud mix makes it heavy and it drags. At full, 5 V of
sound moves the tempo by a quarter. Held by FOLLOW, that shows as
getting ahead of the click in the loud parts and falling back in the
quiet ones.

**SHAPE** and **PHRASE.** PHRASE is a length in bars: 1, 2, 4, 8 or
16. SHAPE is how much the player eases toward the end of each phrase
and picks up at the start of the next, as a player breathes. At full
the last beat of the phrase is nearly a third longer. BAR counts
**BEATS** to the bar, 2 to 8, 4 as it comes.

**SWING** moves the off-beat eighths late, from even to three to one,
and the sixteenths with them. A choice in the menu, on as it comes,
has swing straighten as the tempo climbs, as drummers' swing does:
what the knob says is the swing at 120, and by 300 it is even.

**What comes out.** **BEAT** is a pulse a beat, **BAR** one a bar,
and **8TH**, **TRIPLET** and **16TH** two, three and four to the beat.
The pulses inside a beat are laid out by the player's tempo at that
moment and each has the hand's looseness, so they speed and slow with
the beat and do not bunch at its end. **RESET** gives a trigger when
Tíd is reset or starts, for sequencers down the line. **TEMPO** is a
voltage: how far the player's tempo is from the click's, at 1 V a
doubling, 0 V when they agree; into an oscillator's or a delay's
V/OCT, the pitch rises as the band rushes. **OFF** is how far the last
beat fell from the click, 5 V for half a beat late and -5 V for half a
beat early.

**RUN** is a button and a gate. While it is not running every output
is at 0 V. **RESET** in puts the player back on the click at the head
of a bar and a phrase. **TAP** is a button: tap it twice or more and
TEMPO is what was tapped.

**One Tíd is one player.** Everything clocked from it moves together.
Two of them on one click are two players, each with its own habits.

## What goes in and what comes out

In: CLOCK, RESET, RUN, IN L, IN R; CV for TEMPO (1 V a doubling),
FOLLOW, FEEL, WANDER, LOOSE, LEAN and SWING (added to the knob, 10 V
across it; 5 V either way for FEEL and LEAN).

Out: CLICK, BAR, BEAT, 8TH, TRIPLET, 16TH, RESET, TEMPO, OFF.

Menu: pulses to the beat at CLOCK (1, 2, 4, 8, 12, 24; 1 as it
comes); swing straightens with tempo (ticked as it comes); the player,
1 to 8, each with habits of its own and each the same from RESET every
time; a new take each time (not ticked); carry on alone at TEMPO when
the click is silent (not ticked: as it comes it stops and waits);
pulse length (1 ms, 5 ms, or half the step).

## Controls

| Control | Range | As it comes |
|---|---|---|
| TEMPO | 20 to 300 beats a minute | 120 |
| FOLLOW | deaf, to on the click, to overshooting | half |
| FEEL | an eighth of a beat behind to an eighth ahead | a third of the way ahead: about 20 ms at 120 |
| WANDER | none to a fifth of the tempo | a fifth of the knob |
| LOOSE | none to a tenth of a beat | a fifth of the knob: 10 ms at 120 |
| LEAN | a quarter slower to a quarter faster at 5 V of sound | none |
| SHAPE | none to a last beat nearly a third longer | none |
| PHRASE | 1, 2, 4, 8, 16 bars | 4 |
| SWING | even to 3:1 | even |
| BEATS | 2 to 8 to the bar | 4 |
| RUN, RESET, TAP | buttons | running |

As it comes it is a little human, at the user's choice: a player a
touch ahead of the click, with a little wander and a little looseness
in the hand, held half way by FOLLOW. LEAN, SHAPE and SWING are at
nothing. The three figures are mine and are first values. CLICK is
steady whatever the knobs say.

## Screen

The last two bars as a strip. The click's beats are ruled lines. The
player's beats are marks that fall before or behind them, the newest
at the right, so pushing and dragging can be seen as marks leaning one
way. Under it a line for the tempo in the player's head against the
click's. Figures: the tempo now, the click's tempo, how far off the
last beat was in milliseconds, the bar and the phrase.

## Panel

About 26 HP, black with a bone plate for the outputs, as the others
are. Ten knobs in a row and a short second row with the buttons; the
screen above.

## What is its own, and what was looked at

Looked at, 2026-12-28, by searches and three pages read through:

- **In VCV Rack** I found no clock that keeps time like this: a forum
  thread asking for one names MSCHack's Clock X4, whose HUMANIZE knob
  a poster found was commented out in its code, and a "Wonky Clock"
  that is not in the Library. Others patch it from a delay and noise.
  A few searches only; I cannot say none exists.
- **In hardware**: Shakmat's Clock O'Pawn has a humanize that is
  chance on each pulse; ADDAC's 406 Clock Bender ramps two clocks
  toward tempos that are set; 4ms's Shuffling Clock Multiplier has
  shuffle and slip.
- **In software**: James Holden's Group Humanizer, a free Max for Live
  device, makes several tracks adapt to one another's timing after
  Holger Hennig's work; Mixed In Key sells plugins built on the same
  work.

Tíd is not to be described as the only or the first of its kind.

**How its time is made.** Tíd does not draw a series of offsets and
add them to beats. It is a player with causes: a tempo that takes a
step each beat and is drawn home, a hand that errs afresh each pulse,
loudness, the phrase, and mending toward a click. The mending toward a
click is the textbook account of tapping to a metronome, as far as I
remember it. There is one player and one click; a band is left out of
this draft because it is more module.

Sources:

- Hennig and others, "The nature and perception of fluctuations in
  human musical rhythms", PLoS ONE 2011:
  https://pmc.ncbi.nlm.nih.gov/articles/PMC3202537/ (open access, CC
  BY; the figures in it could not be read out, only the words)
- Hennig, "Synchronization in human musical rhythms and mutually
  interacting complex systems", PNAS 2014 (a search's showing):
  https://pmc.ncbi.nlm.nih.gov/articles/PMC4246955
- Ableton, "James Holden: On Human Timing":
  https://www.ableton.com/en/blog/james-holden-human-timing
- Max Planck Society, "Electronic music with a human rhythm":
  https://www.mpg.de/21479985/electronic-music-with-a-human-rhythm
- Repp and Su, a review of tapping in time, 2013 (a search's showing):
  https://link.springer.com/article/10.3758/s13423-012-0371-2
- Friberg and Sundström on swing, 1999 summary (a search's showing):
  https://acoustics.org/pressroom/httpdocs/137th/friberg.html
- VCV forum, "MSCHack Clock X4 Humanize":
  https://community.vcvrack.com/t/mschack-clock-x4-humanize-is-there-another-clock-humanizer/22490
- Shakmat Clock O'Pawn Mk2:
  https://www.signalsounds.com/shakmat-modular-clock-o-pawn-mk2-eurorack-clock-source-module
- ADDAC 406 Clock Bender:
  https://mixdownmag.com.au/news/addac-systems-clock-bender-wants-to-break-your-four-on-the-floor-habit/

## Engine and tests

`src/tid/Player.hpp/.cpp`, no Rack code: the click (its own, or timed
from pulses), the player (place, tempo, the mending), the causes, and
the laying out of pulses inside a beat. Each next pulse is reckoned
when the one before is given, so a pulse can be early as well as late.

Tests would hold it to: with everything at nothing, pulse for pulse
on the click, to the sample; BAR, 8TH, TRIPLET and 16TH counted
against BEAT over an hour with none lost or doubled; what the beats'
distances from the click come to as a spectrum, set down as it is
found; FEEL's standing
lead and lag in milliseconds; FOLLOW half taking half an error off in
a beat, and full FOLLOW never more than a set distance off; FOLLOW at
nothing free to leave; a jump in the click's tempo caught in so many
beats; LEAN's quarter at 5 V; SHAPE's last beat; SWING's ratios and
their straightening; the same from RESET every time if that is chosen;
a click that stops; what it costs.

## Limits to say plainly

- It moves clocks, not notes. A sequencer clocked from it is moved
  whole; Tíd cannot make the snare late and the hat early. Two Tíds
  can.
- Following a patched clock, it knows no tempo until two pulses have
  come, and is on the click until then.
- With FOLLOW low it will part from the click and not come back. That
  is what the knob is for, and CLICK is there to hold the rest of the
  patch.
- A clock patched in that itself swings or stutters is heard as a
  click that is hard to follow.

## Later, not built

- A pair: two Tíds, each patched to the other's BEAT as its click, so
  each hears one other player. It needs a Tíd whose click has not
  begun to set out on its own TEMPO, which the menu's "carry on
  alone" gives.
- Tiring over minutes, and resting.
- STUMBLE: a trigger that throws the player off, to hear it find its
  place again.
- A second hand with its own outputs.
- The beat's own habits: always late on two and four.

## As built

Built 2026-12-28: `src/tid/Player` (the engine, no Rack code),
`src/Tid.cpp`, `res/Tid.svg`, `test/test_tid.cpp`. 26 HP.

**How the player is made.** Each beat, when it is given, the next is
reckoned. The player has a tempo in its head, `base`, a beat's length.
The next beat's length is `base` made faster or slower by what the
panel asks (wander, lean, shape, and creep when deaf), less FOLLOW's
share of how far this beat fell from where FEEL wants it against the
click. `base` itself is drawn to the click's beat by three quarters of
FOLLOW's share each beat (FOLLOW's share counted to 1 at most). No
beat is under half the one before or over twice it. The pulses inside
the beat are then laid at their fractions of that length, each moved
by the hand, and held in order with a gap between.

Nothing is drawn as an offset and added to a beat's time but LOOSE,
which is chance with no memory from pulse to pulse, and a fixed habit
for each stroke. Everything slower comes of a tempo that moves and a
player that mends.

**Where it came out otherwise than the draft.**

- **FOLLOW half way is six tenths of an error, not half.** The knob
  runs straight from nothing to all of it at five sixths, so half an
  error is at five twelfths. The last sixth goes to 1.6 times the
  error.
- **WANDER** is a tempo that remembers: each beat it keeps all but a
  part of where it was and takes a step by chance, the part being one
  in 16 to one in 48 by the player. It is bounded smoothly at a fifth.
  With FOLLOW half way and WANDER full the beats were measured up to
  0.29 of a beat from the click over 4,000 beats; with FOLLOW at a
  quarter the player slips whole beats.
- **TEMPO out** is the played beat's length against the click's. A
  player held to the click cannot keep another tempo, so with FOLLOW
  half way TEMPO stayed within about 0.1 V with WANDER full. It goes
  far only with FOLLOW low. The manual says so.
- **FEEL when deaf** creeps 0.0072 of an octave a beat at the ends of
  the knob, about half a percent, to an octave at most either way.
- **LOOSE** is 35 parts habit and 65 chance: each player has a lean
  for each of six strokes of the beat. The draft said only chance.
- **SHAPE** eases through the second half of the phrase by a square
  law, and the beats before are a little quicker so that the phrase
  is about as long as it would have been. The last beat is three
  tenths longer at full.
- **SWING, easing**, lengthens below 120 as well as straightening
  above it, and is held to three and a half to one. TRIPLET is not
  swung.
- **CLICK** gives one pulse for each beat of the click. With more
  than one pulse to the beat at CLOCK it is every so-many-th pulse,
  not every pulse.
- **A player more than half a beat from the click** takes the nearest
  beat of the click as its own. Its bar line can then be a beat from
  where it set out against the click, and stays so until RESET. In
  the manual under "To know".
- **A patched clock that stops** is taken as stopped after two and a
  half pulses' length with none. Tíd plays the beat it had already
  laid out and waits.
- **With a cable at RUN** the gate decides and the button's presses
  are not heard.
- **TAP** takes the mean of the last gaps, up to four; a gap under a
  fifth of a second is not a tap and one over three seconds starts
  again.
- **The screen** shows eight beats, not two bars, and the tempo line
  sixteen.
- **The panel** is six large knobs, each with its jack under it, then
  four small knobs and the three buttons, not ten knobs in a row.
- **A patch does not keep the place.** It opens at the head of a bar.

**As it comes, measured** (4,000 beats at 120, each of the eight
players): the beat is 16 to 24 ms ahead of the click on average,
spread 12 to 13 ms about that, and never further than about a tenth
of a beat (56 ms) from it.

**The spectrum, as found.** The test reckons the spectrum of the
beats' distances from the click (sixteen stretches of 8,192 beats,
Hann window, power by octave) and prints the slope from each octave
to the next; 0 is flat and -1 is 1/f.

| Setting | Slope by octave, from 1 cycle in 4,096 beats up to 1 in 2 |
|---|---|
| As it comes | 0.04, -0.16, -0.07, -0.93, -1.39, -1.62, -2.06, -1.92, -1.61, -0.59 |
| WANDER full, no LOOSE | 0.04, -0.18, -0.06, -0.93, -1.39, -1.63, -2.14, -2.16, -2.61, -2.58 |
| LOOSE full, no WANDER | -0.37, -0.01, 0.01, 0.07, 0.13, -0.06, 0.04, 0.03, -0.02, 0.02 |

In words: flat below about one cycle in 500 beats; falling above
that, at -2 and steeper by one cycle in 30 beats; and with LOOSE,
flat again at the top where the hand's chance is all there is. It is
not one power law. It is a bend, and a bend from flat to -2 passes
through every slope between: over about two octaves, around one cycle
in 100 to 400 beats, the slope here is between -0.9 and -1.6.

**Checks.** `make -C test tid`: 117 checks, none failed. In Rack
(`make SELFTEST=1`, a throwaway profile): 35 checks, none failed. All
26 suites pass. 300 beats a minute with everything turned up costs
0.03% of one core at 48 kHz on this machine. All of it is by numbers.

## Open

- **By ear, all of it.** I cannot listen.
- **Every figure for how far people stray** is from memory or is
  mine; the paper's own figures could not be read out of its page.
- **Every range is at its first value.**
- **The dictionary's entry** for the name has not been opened.
