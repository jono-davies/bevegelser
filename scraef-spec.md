# Scræf: spec

A module for the Raskeld Modular plugin: a spring tank. Three springs in a
case, made in code and not from a recording, so that the things a real tank
does when it is mistreated can be played: the springs can be struck, they
can go slack, they can hit the case, and a hand can be laid on them. It is
a reverb for Blandan's sends, and with nothing coming in it is an
instrument. (*Scræf* is Old English for a cave or a hollow, as far as I
know.) Its subtitle is SPRING TANK.

It is built: 34 HP, slug `Scraef`. What the user asked for is under
**Decided**; everything else is a choice of mine. What was built, and where
it differs from the draft that follows, is under **As built**. The sections
from **What it does** to **Panel** are the draft as it was written before
building, left as the record of what was proposed. What is left is under
**Open**.

## Decided

On 2026-12-26 the user asked for ideas for further modules, "particularly
any gaps in what I've built so far which we could put a twist on". Among
those I gave:

> A spring tank for Blandan's sends: the plugin has no reverb or delay of
> its own. Twist: the springs can be struck by a trigger and go slack, so
> it is an instrument as well as a reverb.

The user: "All sound good, lets remember those." Later that day, shown the
list again:

> Spec out the spring tank

So what is asked for is a spec for that idea: a spring tank, struck by a
trigger, whose springs go slack. Since then the plugin has gained a reverb
(Stede, a convolution of real rooms) and a delay (Eft), so the gap is
narrower than when I named it: what is missing now is a reverb that is
made and not recorded, and so can be bent while it rings.

The draft ended with eight questions. Asked whether to go through them or
build it as drafted, the user said:

> build all of it

So the first-listed answer to each question was taken: the name Scræf and
the subtitle SPRING TANK; all of it in the first version; a jack to strike
each spring and an output for each; GIVE listening to the springs' own
motion, with no MIX IN jack; MIX at rest all tank; and TENSION's jack at
1 V/oct. The seventh question, the patent, was put to the user in the
draft and is theirs; what I read of it since, and what I did about it, is
under **What is its own, and what was looked at**.

How it is done, every control and every number is mine.

## As built

Built on 2026-12-26. Engine in `src/scraef/` (`Tank.hpp`, `Tank.cpp`),
module in `src/Scraef.cpp`, panel `res/Scraef.svg`, tests in
`test/test_scraef.cpp` and an in-Rack self-test in the module.

The panel, 34 HP, eight columns. Large knobs with a jack under each:
TENSION (its jack 1 V/oct), GIVE, DECAY, DRIVE, FEED, MIX; then SPREAD and
WIDTH. Under them: SWAY, RECOVER, DAMP, CASE, the SPRINGS switch, WHERE,
HAND (a button and a gate jack) and GRIP. Then IN L, IN R, STRIKE (a
button and a jack) and STRIKE 1, 2, 3. On the plate: OUT L, OUT R, SPRING
1, 2, 3 under their strike jacks, MOTION, and CLASH with a red light. The
menu has one thing, how hard the STRIKE button strikes (a quarter, half,
three quarters, full; half as it comes).

Where it differs from the draft:

- **The trips** come from one centre, 42 ms, and SPREAD: as it comes
  (SPREAD at 0.48) they are about 32, 40 and 55 ms, not the 33, 41 and 56
  written. SPREAD at nothing makes all three 42 ms; at full the longest is
  three times the shortest.
- **The first arrival** is half a trip after the sound goes in, since the
  pickup is at the far end, and has half the chirp.
- **TENSION by voltage** can tighten to three octaves (an eighth of the
  trip); the knob alone goes to 1.585 octaves (a third). The slack end is
  two octaves for both. The top moves 1.16 octaves for each octave of
  tension: 800 Hz at the slack end, about 14 kHz at the knob's tight end,
  and never over 16 kHz or 0.42 of the sample rate.
- **Each spring** has 48 two-pole all-passes, half on the way out and
  half on the way back, tuned as Eft's rising chirp is. They are retuned
  when the top has moved by a five-hundredth, one spring every 32 samples.
  Nothing much over the top gets in or out: a two-pole low-pass at 1.15
  times the top before the spring and two after it.
- **DECAY** is the time for the bottom of the sound. The top is slower
  round, so with DAMP at nothing it rings longer than DECAY says (3 to
  4 s at 2.5 s). DAMP takes up to 60% a trip from what is over a third of
  the top: in the middle the top rings a little under DECAY, at full well
  under a second.
- **The sound put in is scaled** by the root of one less the square of
  what a trip keeps, so the tank is about as loud whatever DECAY is. The
  price: a steady tone on one of a spring's own notes builds up, and can
  meet the case as it comes.
- **The case is always there.** CASE runs from 60 V (far) through 15 V
  (as it comes) to 1.5 V, and a slack spring is nearer: half as far at two
  octaves slack. What passes the wall comes back at half its size, never
  under a fifth of the wall. A spring is free again once it has been clear
  for 3 ms, and CLASH fires when a free spring touches.
- **A blow** is a raised cosine, 1 ms long when soft and 0.25 ms at full,
  24 V at full. With WHERE along the spring it is two, one each way.
- **The driver** gives way by a tanh at 12 V.
- **GIVE** uses Eft's supply, fed by the loudest spring's level: at the
  middle 5 V gives all of it, at full 1.25 V does. It slackens by up to
  two octaves and never past the slack end.
- **SWAY** is two slow sines a spring (0.23 and 0.71 Hz, a little
  different for each spring), 0.6% of the length on a spring as it comes
  and tighter, 4% at the slack end, with the knob at full.
- **The hand** also damps what is on its way down the springs and what is
  in the filters, so a tail under a firm hand is gone and does not come
  back when it lifts. The knob for how firmly is named GRIP, since HAND is
  the button: 30 ms at full, 200 ms in the middle, hardly at all at the
  bottom.
- **FEED** is the knob squared. HOLDS ITSELF UP on the screen is worked
  out from FEED and DECAY; it is not a reading of the sound.
- **The outputs** have a soft limit from 6 V to 10 V. A spring taken out
  with SPRINGS fades in 20 ms and is emptied.
- **One wave in each spring.** No second series of chirps above the top;
  see the patent, below.

What was checked, by numbers and not by ear: `test/test_scraef.cpp`, 169
checks, none failing, covers the knobs' laws; a burst coming back at each
spring's trip with the high part later each time; what a spring passes;
DECAY's time for each spring and DAMP's effect on the top; TENSION's
trips and tops, the slide and the bend; GIVE and its recovery; blows, all
and each alone, harder and softer, at the end and along; the case far,
as it comes and near, and one trigger a clash; the hand, firm, middling
and barely; FEED short of and past holding itself up; SPRINGS, SPREAD,
SWAY, WIDTH, MIX and MOTION; 44.1, 96 and 192 kHz; every control thrown
about with 10 V of noise and things that are not numbers; and the cost.
The in-Rack self-test, 44 checks, none failing, covers the knobs' read-outs,
every jack and button, the menu's choice kept with the patch, and all the
controls at their ends. The cost measured: about 190 ns a sample, which is
0.9% of a core at 48 kHz and 3.7% at 192 kHz; a little more (1.1% at
48 kHz) with a hand on and FEED up.

## What it does

Sound goes in at one end of three springs and is picked up at the other.
Each spring is a little longer than the last, so their echoes do not fall
together. What comes out is the sound of a spring tank: a quick metallic
splash, a flutter of echoes, each echo a small rising chirp, and a tail.

Four things make it more than a tank.

**The springs can be struck.** A trigger knocks the tank: the springs are
thrown, and ring with nothing coming in. How high the trigger is, is how
hard. Each spring can also be struck alone, so three triggers play three
different sounds.

**The springs can go slack.** TENSION is how tight they are, and it can be
turned and driven by a voltage while they ring. A slack spring is slower:
its echoes come further apart, its chirps are longer and lower, it is
darker, and it sways. Everything ringing in the spring bends as the
tension moves, down as it loosens and up as it tightens. And GIVE lets the
springs slacken themselves: driven hard they stretch, and come back as
they are left alone.

**The springs can hit the case.** A spring thrown far enough meets the
wall of the tank. That is the crash a real tank makes when it is kicked or
fed a loud square wave. Here it is part of the sound, it happens sooner
the slacker the springs are, and each time it happens there is a trigger
at a jack.

**A hand can be laid on them.** While HAND's gate is high the springs are
damped, as firmly as its knob says, and what is ringing dies in a
fraction of a second. So a tail can be cut, a struck spring can be choked,
and a reverb can be gated by what is playing.

### One spring

A spring carries sound along it as a wave, and not every part of the sound
at the same speed. Below a frequency that depends on the spring (a few
kHz), the low parts travel fastest and the parts just under that frequency
slowest, so a click put in at one end arrives at the other as a short
rising chirp. It is reflected, goes back, is reflected again, and each
time through it is chirped once more, so the echoes smear as they die.
Above that frequency little gets through, which is why a tank is dark.

Each spring here is that and no more: a delay as long as the trip there
and back, a chain of all-pass filters that makes the chirp, a filter for
what the spring loses each trip, and a limit on how far it can be thrown.
The chirp is the kind Eft's CHIRP makes when it is turned to the left, set
in a loop.

This is a likeness, made to behave well under the controls. It is not a
measurement of any tank, and not the physics of a helix.

### TENSION, and going slack

TENSION at the middle is an ordinary tank. As it comes, the three springs
take about 33, 41 and 56 ms for the trip there and back, and pass sound up
to about 4 kHz.

- **Tighter** (to the right): the trips shorten, to a third of that at
  full, and the top rises. Short, bright and hard: at full the echoes are
  close enough to be a pitch, a metallic buzz between 50 and 90 Hz with a
  chirp on the front of it.
- **Slacker** (to the left): the trips lengthen, to four times at full,
  and the top comes down to about 800 Hz. The chirps become long, low
  "pews" an eighth to a quarter of a second apart, the tail is dark, and
  the spring
  sways: its length wanders slowly, more the slacker it is, so nothing
  stays quite in tune. It also reaches the case sooner.

The jack under TENSION is 1 V/oct in the sense that a volt up halves the
trips. A change slides, it does not jump, and the sound in the spring is
bent as it does: an LFO at TENSION wobbles the tail, an envelope makes it
dive or rise after each note, a sequencer gives each strike its own
tension.

**GIVE** is how much the springs stretch when they are worked. What is
followed is how hard the springs are moving. As it comes, they do not give
at all. Turned up, loud passages slacken them, by up to two octaves at
full (and never past the slack end of TENSION), and they tighten again in
the time RECOVER says. So a tank that is
tight and bright under a quiet part sinks and darkens under a loud one,
and a hard strike falls in pitch as it rings and climbs back as it dies.

### STRIKE

The STRIKE button, or a trigger at its jack, throws all three springs. The
trigger's height is how hard (10 V is full), as with Resonans. A soft
strike is a tick and a short flutter. A hard one sends the springs into
the case.

STRIKE 1, 2 and 3 strike one spring each. With the springs at different
lengths, and with SPREAD to pull them further apart, they are three
sounds: three triggers from Bede or Hearm's sequencer play the tank as a
spring drum.

WHERE is where on the spring the blow lands. At the end, the whole
spring is thrown and the sound is full. Towards the middle, some of the
spring's echoes cancel, and the sound is hollower and more of a knock.

A strike and a sound coming in are added: the tank can be played while it
is reverberating something else.

### The case

Each spring can be thrown only so far. Short of that it moves freely. At
that distance it meets the case: it is stopped, some of what it had is
lost, and the stop puts a clatter into the spring that rings on with
everything else. CASE is how near the wall is: at one end the springs
never reach it, at the other a moderately loud sound does.

DRIVE is how hard the sound is put into the springs. The driver itself
gives way gently as it is pushed, as a coil does, and that is a soft
distortion before the springs. The case is the hard one after it.

CLASH gives a trigger each time any spring meets the case. A loud snare
through the tank then makes its own rattle of triggers, which can strike
something else.

### HAND

While the gate at HAND is high, or its button is held, the springs are
damped. With the knob at full what is ringing is gone in about 30 ms; at
the middle, in about 200 ms. Sound and strikes still go in while the hand
is on, and are heard as dull thuds. When the hand is lifted the springs
are free again, and whatever is still in them rings at DECAY.

### FEED

FEED sends what the pickups hear back to the driver. A little lengthens
the tail and thickens it. More, and the tank holds itself up and howls, at
the notes its springs make, held from running away by the driver and the
case. Then TENSION plays the howl, and HAND stops it.

### DECAY, DAMP and the rest

- **DECAY** is how long the springs ring, from half a second to about ten.
- **DAMP** is how fast the top dies beside the bottom: to the left the
  tail keeps its brightness, to the right the highs are gone at once and a
  dark tail is left.
- **SPRINGS** is how many are in the tank, one to three. One spring is the
  plainest and most like a toy; three is the smoothest.
- **SPREAD** is how unlike the springs are. At nothing all three are the
  same length and the tank is one spring three times as loud, a hard
  flutter. As it comes they are as far apart as written above. At full
  the longest is three times the shortest.
- **SWAY** is how much a spring's length wanders: a little on a tight
  spring, more on a slack one. At nothing they are still.
- **WIDTH** places the springs at OUT: at nothing all in the middle; at
  full, spring 1 on the left, 2 in the middle and 3 on the right.
- **MIX** is from the sound alone to the tank alone.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| IN L, IN R | The sound. The two are added for the springs, as a tank has one way in; the sound itself stays in stereo at OUT. The right takes the left when it has no cable |
| STRIKE | A trigger that throws all three springs; its height is how hard |
| STRIKE 1, 2, 3 | A trigger for each spring alone |
| HAND | A gate: while it is high the springs are damped |
| The jack under TENSION | 1 V/oct: a volt up halves the trips |
| CV for DECAY, DRIVE, FEED, GIVE and MIX | 0 to 10 V across the knob, added to it |
| OUT L, OUT R | The sound and the tank, by MIX, the springs set out by WIDTH |
| SPRING 1, 2, 3 | Each spring alone, mono |
| MOTION | How hard the springs are moving, 0 to 10 V: the tail as a voltage |
| CLASH | A trigger each time a spring meets the case |

Every jack is high from 1 V and low again at 0.1 V; one found high when
the patch opens is not a press.

## Controls

| Control | What it does | At rest |
|---|---|---|
| TENSION | How tight the springs are | the middle |
| GIVE, RECOVER | How much hard work slackens them; how long they take to come back | nothing, 2 s |
| DECAY | How long they ring | 2.5 s |
| DAMP | How fast the top dies | the middle |
| DRIVE | How hard the sound is put in | so that 5 V is clean |
| CASE | How near the wall is | far enough that 5 V does not reach it |
| FEED | The pickups back to the driver | nothing |
| STRIKE, WHERE | The blow, and where it lands | the end |
| HAND | How firmly the hand damps | full |
| SPRINGS | One, two or three | three |
| SPREAD | How unlike the springs are | a third |
| SWAY | How much their length wanders | a little |
| WIDTH | Where the springs sit at OUT | full |
| MIX | The sound alone to the tank alone | see **Open** |

So as it comes out of the browser it is a plain three-spring tank, and
STRIKE, TENSION, GIVE, CASE, FEED and HAND are each one control away.

Menu: whether GIVE listens to the springs or to a sound at a jack (see
**Open**); how hard the STRIKE button strikes.

## Screen

A wide strip under the title with the three springs drawn across it as
coils, from the driver at the left to the pickups at the right. Each is
drawn as it is: closer wound and straight when tight, opened out and
hanging in the middle when slack, shaking as it moves. The two lines
above and below are the case, and a spring is red where it touches. A
spring that is not in the tank (SPRINGS at one or two) is not drawn. A
hand on the springs is a bar across them. In red, the things that are not
as they are at rest: how far GIVE has let them go, HAND, and FEED when the
tank is holding itself up.

## Panel

About 34 HP, in the house's black, bone and red, the screen across the
top. The title is the name and the subtitle SPRING TANK. A row of the
large knobs with a jack under each (TENSION, DECAY, DRIVE, FEED, GIVE,
MIX); a row of the small ones (RECOVER, DAMP, CASE, WHERE, SPREAD, SWAY,
WIDTH, and the SPRINGS switch); STRIKE and HAND each a button with its
jack, and HAND's knob; the inputs and the three STRIKE jacks; and on the
bone plate the seven outputs.

## What is its own, and what was looked at

Looked at on 2026-12-26 by shop pages, reviews and the VCV Library's own
listing, not by code, and none of it is taken.

Hardware:

- **A crash by trigger.** The Vermona Retroverb Lancet has a crash
  function with a trigger input: it knocks its real springs. So striking a
  tank from a trigger is not new.
- **Springs to touch.** The Knas Ekdahl Moisturizer has its three springs
  in the open, to be played with the fingers, with a filter and an LFO.
- **Feedback.** Intellijel's Springray 2 and Stoel's Spring Reverb send
  the tank back to its input, with a limiter.
- **Keeping the springs from crashing.** Erica Synths' Black Spring
  Reverb has a compressor before the tank for that. Here the crash is
  wanted.
- Softube's Spring Reverb, a plugin, has the number of springs and their
  tension as controls.

In the VCV Library, 90 modules were tagged Reverb on that day. Read by
their names and one-line descriptions only, the near ones are: Autinn Coil
("Spring reverb"), Befaco Spring Reverb ("Spring reverb tank driver"),
Surge XT SpringReverb, PUNO MOLLA VERB ("Three-spring reverb with mono
input and stereo outputs"), Astravox Tape Echo (a convolved spring), and
CV funk Droplet (a resonator and plate reverb that is "strikeable").
Sapphire Elastika filters sound through a network of balls and springs,
which is a different thing.

Before building, the manuals of the nearest were read, as far as they
could be:

- **Surge XT SpringReverb.** By its manual an algorithm "based loosely
  on Parker's", with Size, Decay, Reflections, Damping, Spin, Chaos, Mix
  and **Knock, which is a switch**. So a knock is there. No trigger input
  for it, tension, gate that damps, output for each spring, feedback or
  case is described.
- **PUNO MOLLA VERB.** Three virtual springs; DWELL, TONE, DRY, WET; mono
  in and stereo out; no CV.
- **Autinn Coil.** Drive, Reflection, Mix, **Tension**, Inertia, Damp and
  Spacing, and "all knobs have CV inputs". So tension under a voltage is
  not new.
- **Befaco Spring Reverb.** Its manual could not be read.

None of them, by those pages, has a trigger that strikes, a strike and an
output for each spring, a gate that damps, an output that follows the
springs' level, feedback, or the case.

How springs are made in code is written about in the open: chains of
all-pass filters in a delay loop to make the chirps, in papers by
Välimäki, Parker and Abel and by Bilbao and Parker. I have read about
those and not their code, and the spring above is my own arrangement of
the same idea, begun from Eft's chirp.

There is also a United States patent, US 8,391,504 B1 (Abel and Berners,
Universal Audio; filed 2007, granted 2013, shown by Google Patents as
active until November 2031). I could not get the text of its claims: the
one page that opened was cut short and two other copies refused. What I
have are two machine summaries of the claims, which agree and which I have
not checked against the text: 26 claims, of which 1, 16 and 21 stand
alone, and each of those three is about modelling **more than one kind of
wave** in a spring (torsional and longitudinal or transverse, say), each
with its own dispersive delay. This module has one wave in each spring,
and I have kept it that way on purpose: no second series of chirps was
added above the top. That is a reading of summaries by someone who is not
a lawyer, not an opinion on whether the patent bears on this module. The
patent itself:
https://patentimages.storage.googleapis.com/55/cc/31/0a31c6aa7f27c1/US8391504.pdf

So, plainly: a spring reverb is not new, a three-spring one is not new,
striking one is not new, and tension under a voltage is not new. What I
think is this module's own:

- the sound in the springs bending as the tension moves, and springs that
  slacken under their own work and come back;
- the case as part of the sound, with a trigger at each clash;
- the hand;
- each spring struck alone and heard alone, so the tank is three voices;
- and the tank's motion as a voltage.

It must not be described as the only spring reverb, or the first that can
be struck.

## Engine and tests

`src/scraef/`, plain C++ with no Rack code, tested in
`test/test_scraef.cpp`. One class, `Tank`, holds the three `Spring`s, the
driver, the case, the hand, the feedback and Eft's `Supply` for GIVE. What
it does and what was checked are under **As built**.

## Limits to say plainly

- It is a likeness of a spring, not a model of one. A real slack spring
  does not do all that TENSION does here.
- The springs take one sound: IN L and IN R are added. Stereo is where the
  springs are put.
- It is not Stede: it cannot be a room, and it will not be clean.
- With TENSION tight the echoes are a pitch, but it is not tuned and does
  not follow a key. Resonans is the module for that.
- FEED howls. That is what it is for, and it is loud.
- A polyphonic cable at an input is added together.

## Later, not in this draft

- A second pickup part-way along each spring.
- Two tanks, for true stereo.
- TENSION for each spring by its own jack.
- A send and return inside the tank's feedback.
- Springs that tire for good, and are only mended by a button, as
  Brosnian's tape is.

## Open

1. **By ear, all of it.** Every number here is a first value, and I
   cannot listen: the checks are by numbers. The ones most likely to want
   moving: how loud a blow is beside a sound, where CASE sits as it comes,
   how much the top bends with TENSION, GRIP's times, and how far FEED has
   to go before the tank holds itself up.
2. **The patent** is the user's to weigh. What I read and did is above.
3. **The name** was not checked in a dictionary this session.
