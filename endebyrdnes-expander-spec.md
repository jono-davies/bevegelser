# Endebyrdnes Expander: spec

A module for the Raskeld Modular plugin: an expander that gives
Endebyrdnes eight patterns where it has one. The patterns can be chosen
by hand, by a voltage or by triggers, or chained into one sequence of up
to 128 steps.

The questions the draft ended with were put to the user and answered
(see **Decided**), and the module is built: see **As built**, which says
where it differs from the rest of this page. The rest is the draft as it
stood, written to those answers.

## Decided

The user answered the draft's nine questions on 2026-12-31, by question
cards. Eight answers were the ones I had recommended; the fourth was not.

| Question | Answer |
|---|---|
| The name | **Endebyrdnes Expander** |
| The subtitle | **PATTERNS** |
| How many patterns | **Eight** |
| When a change of pattern lands | **At the end of the pattern playing, with the menu for now** (I had recommended the other way about, as Hearm has it) |
| Length | **One STEPS for all** |
| Scale and root | **Shared by all** |
| RESET | **Back to pattern 1** |
| Where a chain ends | **A LAST knob** |
| The outputs | **PATTERN, END, CHAIN END** |

## Where it comes from

The user asked, on 2026-12-31:

> Can we build an extender for bevegelser which would allow adding either
> longer sequences or patterns which can be switched between?

and then:

> sorry, I mistyped, I meant endebyrdnes

I put a proposal and five choices, and the user said:

> Draft it

and, of the draft:

> Go through questions

and, the questions answered:

> Build it

Beyond the nine answers, every control and every number here is mine.

## What Endebyrdnes is now

One pattern of sixteen steps (`Step steps[16]` in `src/Endebyrdnes.cpp`),
drawn as a grid. Each step has a note, a velocity, a gate share, a chance,
ratchets and accumulator notes. STEPS is its length, 1 to 16. PLAY is
forward, reverse, ping-pong, random or random walk. ROOT and SCALE hold
every note to a scale. The panel is 28 HP, and the grid takes its width.

Hearm, the plugin's drum machine, has four patterns with a CHAIN switch,
PREV, NEXT and PATTERN jacks, and a RESET that goes back to the first
pattern. Where this draft has a choice to make, it does what Hearm does,
so that the two are played the same way, but for one thing the user
chose otherwise: when a change of pattern lands.

## What it does

### Eight patterns

Endebyrdnes holds eight patterns. Each is a whole pattern as it is now:
sixteen steps, with every step's note, velocity, gate, chance, ratchets
and accumulator notes. The grid and the bars under it show one of them,
the pattern **on show**, and every edit goes into that one.

The patterns live in Endebyrdnes, not in the expander. The patch keeps
all eight whether the expander is there or not; undo works as it does
now; and a patch made before this loads with its sequence as the first
pattern and seven empty ones. With no expander, Endebyrdnes plays the
pattern that was on show when the expander was taken away, and its menu
has **Pattern** (1 to 8) so that nothing is out of reach.

The expander sits touching Endebyrdnes's right side. It is the controls
for the patterns, and the jacks.

### Choosing a pattern

- **Eight buttons**, 1 to 8. Pressing one puts that pattern on show and
  makes it the one that plays. The one on show is bright; others with
  notes in them are faint; empty ones are dark.
- **PATTERN**, a jack: 0 to 10 V in eight equal parts, so under 1.25 V
  is the first and 8.75 V or more the eighth. While a cable is in it,
  the voltage decides, and the buttons only choose what is on show.
- **PREV** and **NEXT**, jacks: a trigger chooses the pattern before or
  after, round the ends.

A newly chosen pattern waits until the pattern playing ends, and takes
over on its first step; its button is red until its turn. Choosing
another while one waits replaces the one waiting, and choosing the
pattern that is playing takes the wait back. Stopped, or before the
first clock, there is nothing to wait for and the change is at once.
The module's menu can make a change land at the next step instead,
carrying on from the same step number, so that a change in the middle
of a bar stays in time. (Hearm has these two the other way about.)

A pattern ends when STEPS steps of it have played, whichever way PLAY
goes: in random and random walk there is no last step, so it is counted.

### CHAIN

CHAIN is a latching button with a light. With it on, the patterns play
one after another as a single sequence. **LAST**, a knob from 2 to 8,
says where the chain ends: at 4 the chain is patterns 1 to 4. With STEPS
at 16 and LAST at 8 that is 128 steps.

- PLAY acts on the whole chain. Forward runs from the first step of the
  first pattern to the last step of the last; reverse runs the other
  way; ping-pong turns at the two ends of the chain; random and random
  walk move over every step of it.
- STEPS is the length of each pattern in the chain, so the chain is
  STEPS times LAST steps long.
- The buttons choose which pattern is on show, for editing. The one
  playing is red. PREV, NEXT and PATTERN are not read.
- **FOLLOW**, in the menu: the pattern on show follows the one playing.
  Off as it comes, since a grid that changes under the mouse is hard to
  draw on.

### What stays shared

RATE, STEPS, GATE, PLAY, ROOT, SCALE and OCTAVE are Endebyrdnes's own
knobs and stay one setting for all eight patterns. Changing ROOT or
SCALE moves the notes of all eight patterns onto the new scale, as it
moves the one pattern's now, so that no pattern can play outside the
scale when its turn comes.

A step's passes are counted for each pattern, so an accumulator note or
a ratchet "on every third pass" in one pattern is not moved on by the
others playing.

### RESET

Endebyrdnes's RESET goes back to the first pattern: the next clock plays
its first step, and a pattern waiting its turn is forgotten. With a
cable at PATTERN the voltage still chooses the pattern. This is Hearm's
rule, which the user asked for there.

### Copying and clearing

A right click on a pattern button has:

- **Copy from**, a list of the other seven: lays that pattern into this
  one, after which the two are separate.
- **Clear this pattern**.

Endebyrdnes's own **Clear sequence** and Rack's **Randomize** act on the
pattern on show. The menu gains **Clear every pattern**.

## What goes in and what comes out

All on the expander.

| Jack | What it does |
|---|---|
| PATTERN (in) | Chooses a pattern by voltage, 0 to 10 V in eight equal parts. While plugged in, it decides. Not read in CHAIN |
| PREV, NEXT (in) | A trigger chooses the pattern before or after, round the ends. Not read in CHAIN |
| CHAIN (in) | A gate: high turns the chain on, as the button does. With a cable here the button is not read |
| PATTERN (out) | Which pattern is playing: 0 V for the first, 1 V for the second, to 7 V for the eighth |
| END (out) | A 1 ms trigger as a pattern ends: on the clock that follows the last of its STEPS steps, whichever way PLAY goes |
| CHAIN END (out) | The same, as the whole chain ends. With CHAIN off it is the same as END |

Every gate and trigger jack is high from 1 V and low again at 0.1 V, as
everywhere in the plugin.

## Controls

| Control | What it does | As it comes |
|---|---|---|
| 1 to 8 | Put a pattern on show and, out of CHAIN, play it | 1 |
| CHAIN | The patterns play one after another | off |
| LAST | The last pattern of the chain, 2 to 8 | 8 |

Menu, on Endebyrdnes: Pattern (1 to 8); A new pattern takes over at the
next step (off as it comes: it waits for the end of the one playing);
Follow the pattern playing (in CHAIN); Clear every pattern.

## Panel

8 HP, in the plugin's dark style: the name down or across the top, with
PATTERNS as its subtitle. The eight buttons in two columns of four, each
with its number. CHAIN and LAST under them. Then the three inputs
(PATTERN, PREV, NEXT) and CHAIN's jack, and on a bone plate at the foot
the three outputs. A light by the name is on while an Endebyrdnes is on
its left.

Endebyrdnes's own panel does not change. Its screen gains one thing: the
number of the pattern on show, small, in a corner of the grid, and the
number of the one playing when that is another.

## Engine and tests

- `Step steps[16]` becomes `Step patterns[8][16]`, with `shown` (the
  pattern on show) and `playing`. `Player` gains the pattern it is in,
  the pattern waiting, and a pass count for each pattern's steps. The
  chain is a matter of `nextStep` working over `LAST × STEPS` places and
  turning a place into a pattern and a step.
- The patch: `"patterns"`, an array of eight arrays of steps, with
  `"shown"` and `"playing"`. A patch with `"steps"` and no `"patterns"`
  loads as the first pattern.
- Across to the expander: as the Bevegelser and Folm expanders do it,
  through the expander messages, a sample behind each way. The expander
  sends its buttons, knob and jacks; Endebyrdnes sends back which
  pattern is playing, which is on show, which have notes in them, and
  the two triggers.
- Tests in `test/test_endebyrdnes.cpp`: a waiting pattern takes over on
  the first step after the one playing ends, in every PLAY mode, is
  replaced by a later choice and is forgotten on a reset; with the menu
  set to the next step, a change of pattern keeps the step number; a chain of three patterns of five steps is
  fifteen steps forward, the same backwards, and turns at both ends in
  ping-pong; random in a chain reaches every pattern; accumulators and
  "every Nth pass" count by pattern; END and CHAIN END fire once each
  where they should, in every PLAY mode; an old patch loads as the first
  pattern and saves as eight.
- In Rack, by a self-test: the two side by side, with the keys and
  clicks sent through Rack's own routing where a check depends on it.

## As built

Built on 2026-12-31. Slug `EndebyrdnesExpander`, 8 HP, in
`src/Endebyrdnes.cpp` with Endebyrdnes, panel
`res/EndebyrdnesExpander.svg`. The engine's part is in `src/seq`.

As the draft has it, with these differences and choices of mine:

- **When a pattern ends.** Forward and in reverse it ends where it comes
  round, which is also where a shortened or lengthened STEPS puts it.
  Ping-pong, random and random walk are counted: a pattern is STEPS
  steps played, and a chain LAST times that. So in a ping-pong chain END
  and CHAIN END mark bars gone by, not the turns.
- **A pattern taking over** starts as after a reset: the first step
  forward, the last in reverse, the first with the direction upward in
  ping-pong, the first in random walk, any in random.
- **The buttons' lights** are two colours, as Hearm's are. Bone: bright
  for the pattern on show, faint for others with notes, dark for empty.
  Red: the pattern playing where that is not the one on show (and always
  in a chain); blinking red, three times a second, the one waiting. The
  draft had the waiting button plain red.
- **PREV and NEXT** act as a press of the neighbouring button: the
  pattern on show moves with them. They count from the pattern last
  chosen, so two triggers in a bar move two places. With a cable at
  PATTERN they are not read.
- **PATTERN's voltage** has a little give at each boundary (6% of a
  part), so a voltage sitting on one does not flicker.
- **FOLLOW** works out of a chain as well: the pattern on show moves to
  whichever pattern starts to play.
- **RESET goes to the first pattern only while the expander is there.**
  Endebyrdnes on its own (no expander, or the expander bypassed) plays
  the pattern last chosen and a RESET leaves it, since the draft says it
  "plays the pattern that was on show when the expander was taken away".
  A RESET does not move what is on show.
- **Stopped** includes running with the clock stopped: a change is at
  once then too.
- **LAST's number** is written under its knob.
- **The grid's corner** says `PATTERN n`, and `PLAYING m` in red when
  that is another, only while the expander is there or more than the
  first pattern is in use.
- **The patch** has `"patterns"`, `"shown"`, `"chosen"`, `"playing"`,
  `"played"`, `"takeNow"` and `"follow"`. It also still writes
  `"steps"`, the first pattern, so that release 2.4.0 opens the patch
  with that pattern and not an empty grid.
- **Undo** of Copy from and Clear this pattern is by the same means as
  the grid's edits.
- **A step's menu** edits the pattern on show at the time each entry is
  used: if the pattern on show changes while the menu is open, the
  entries act on the new one.

Checked: 34 new checks in `test/test_endebyrdnes.cpp` (140 in all,
0 failed), and 39 in Rack by the expander's self-test
(`endebyrdnesexpander-selftest.log`), with the two side by side and the
messages passed across as the engine would; one of them is a real click
on a pattern button through Rack's own routing. Endebyrdnes's own 27
in-Rack checks still pass. The right-click menu was not opened by the
test: its two actions were called directly. I cannot listen; the checks
are by numbers.

## Limits to say plainly

- Eight patterns of sixteen steps: 128 steps is the longest sequence.
- One length for all patterns. A chain of patterns of unlike lengths is
  not in this draft.
- One scale and root for all patterns.
- One expander, touching Endebyrdnes's right side.
- The expander is a sample behind, each way.

## Later, not in this draft

- A length for each pattern.
- A scale and root for each pattern, or a transpose for each.
- A repeat count for each pattern in the chain.
- A chain in any order, written as a list.
- Sixteen patterns.

## Open

Nothing is open. The nine questions are answered: see **Decided**.
