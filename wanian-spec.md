# Wanian: spec

A module for the Raskeld Modular plugin that passes triggers through and lets
some of them go. What decides it is a supply, as in Hearm's SAG, that the
loudness of the mix draws down: the mix is passed through the module and
listened to on the way. A loud mix drops triggers, which makes the mix
quieter, which lets the supply fill and the triggers come back, so a patch
breathes. It makes no sound of its own. (Old English *wanian*: to lessen, to
wane.)

What the user asked for is under **Decided**. Everything else is a proposal
of mine, which the user said to draft and build. Where I had to choose
without being told, it is under **My choices**. What was built is under **As built**, and what is unsettled under
**Open**.

## Decided

On 2026-12-25, in the user's words:

> Another module idea I have, a module that passes through triggers but
> drops them occasionally to introduce an element of random-ness but using
> the sag concept we've used elsewhere to do it based on the loudness of the
> mix (which would have to be passed through it). I'm interested in any
> other ideas you have too for it.

I put the core and six further ideas (ranked lanes, a DROPPED output, the
supply as a voltage, TRIP, REFILL and KEEP inputs, and a way to turn it
round), said I would leave out sagging the audio itself and late, doubled or
weak triggers, and offered the names Wanian and Trucian. The answer, the
same day:

> Wanian sounds good, draft and build

So: the name is Wanian, and the core and all six ideas are in.

## What it does

Four lanes of triggers or gates, each with an input, an output and a second
output for what was dropped. A stereo mix goes in at IN and out again at
THRU, unchanged.

### The supply

One supply for the whole module, between full and empty. Its **droop** is
how far down it is: 0 full, 1 empty.

- The mix is listened to as a loudness: the larger of the two sides'
  size, taken as a share of 5 V, followed with a rise of 5 ms and a fall of
  150 ms.
- **SAG** is how much that loudness asks of the supply. What it asks is the
  loudness times 4·SAG², kept between 0 and 1: nothing at zero; at the
  middle a mix peaking at 5 V asks for all of it; at full, one peaking at
  1.25 V does.
- The supply falls towards what is asked with a time constant of 0.2 s, so
  a loud passage is felt within a beat and one hit does not empty it. When
  less is asked it fills again with the time constant **RECOVER**, 0.25 s to
  16 s (2 s at the middle).
- **REFILL** (a button and a trigger input) fills it at once.

### Which triggers go

Each trigger is decided once, as it rises, and is passed whole or dropped
whole: a gate is never cut short. A dropped one comes out of the lane's
DROPPED output instead, at its full length, so OUT and DROPPED together are
always exactly what came in.

Each lane has a **mark**, the droop at which half its triggers go:

    mark = 0.5 + RANK × (+0.3, +0.1, −0.1, −0.3 for lanes 1 to 4)

With RANK at nothing all four share a mark and are thinned alike. With RANK
full, lane 4 goes first (mark 0.2), then 3, then 2, and lane 1 holds on
longest (0.8), so a starved patch sheds what is in the last lanes and keeps
what is in the first.

**CHANCE** is how much is left to dice. It is the half-width of a ramp about
the mark, 0.5 × CHANCE, kept inside 0 to 1:

    lo = max(0, mark − 0.5·CHANCE),  hi = min(1, mark + 0.5·CHANCE)
    share dropped = 0 below lo, 1 above hi, and rising evenly between

With CHANCE at nothing there are no dice at all: a lane passes everything
until the droop reaches its mark and then passes nothing. With CHANCE full
and RANK at nothing the share dropped is the droop itself. Whatever the
knobs, nothing is dropped from a full supply and nothing passes an empty
one.

### TRIP

A breaker. With **TRIP** above nothing, a supply that falls to its last
twentieth (droop 0.95) trips: every trigger is dropped, the supply is held
empty, and after the time on the knob (0.25 s to 16 s) it comes back full,
with a trigger at BACK. A pulse at REFILL brings it back at once, so a bar
clock at REFILL makes a trip last until the next bar. TRIP's output is a
gate, high while it is out. With TRIP at nothing it never trips.

### KEEP

While KEEP is high every trigger passes, whatever the supply, a trip
included.

### QUIET

With QUIET on, quiet draws the supply and loud leaves it alone. What is
asked is then SAG × (1 − the loudness as a share of 2.5 V): in silence the
supply falls as far as SAG says, and a mix peaking at 2.5 V or more keeps it
full. Parts fall away in the quiet passages and crowd back in when it is
loud.

### With nothing at IN

With no cable at IN L or IN R there is no mix to listen to, and the triggers
draw the supply themselves: each one that passes takes 0.3 × SAG of what is
left. A busy pattern then starves itself and a sparse one is left alone.
(With QUIET on and no mix, the supply simply sits as far down as SAG says: a
steady share is dropped.)

### Polyphony

A lane with a polyphonic cable decides each channel on its own, and its two
outputs have as many channels. A lane with no cable is fed by the lane to
its left, so one stream of triggers at lane 1 can be taken from all four
lanes, thinned differently.

## What goes in and what comes out

| | |
|---|---|
| Knobs | SAG, RECOVER, CHANCE, RANK, TRIP, each with a CV input under it (0 to 10 V covers the knob's range, added to the knob) |
| Switch | QUIET |
| Button | REFILL |
| Inputs | IN L, IN R (R takes L when it has no cable), REFILL, KEEP, and triggers 1 to 4 |
| Outputs | THRU L, THRU R; OUT 1 to 4; DROPPED 1 to 4; SUPPLY (10 V full to 0 V empty); TRIP (gate); BACK (trigger) |
| Lights | One at each OUT, DROPPED, TRIP and BACK; one in QUIET |

Triggers are high at 1 V and low again at 0.1 V. Gates out are 10 V.

## Screen

A small screen under the title: the supply as a bar of segments that
empties from the right, the last sixth of it red; under it a row for each
lane, with a line across the part of the bar where that lane is left to
chance and a tick at its mark, so that as the bar draws back past a lane's
line the lane goes. A lane's number is red while all of it is being dropped.
While tripped the screen says TRIPPED and shows how much of the time is
left.

## Panel

14 HP (210 by 380), in the house style: black, bone lettering drawn in
code, outputs on a bone plate. From the top: the screen; the five knobs with
their CV jacks under them; IN L, IN R, QUIET, REFILL and its jack; the four
trigger inputs and KEEP; and on the plate OUT 1 to 4 with SUPPLY, DROPPED
1 to 4 with TRIP, and THRU L, THRU R and BACK, with the mark at the bottom
left. Subtitle: TRIGGER STARVER.

## Engine and tests

`src/wanian/Wanian.hpp` and `.cpp`, namespace `wanian`, no Rack code:
`mark()`, `span()`, `dropShare()`, `recoverSeconds()`, `tripSeconds()` and a
`Starver` that is given the controls, the two sides of the mix and each
lane's gates as booleans every sample and says which are passed and which
dropped. Its dice are its own generator, seeded by the module when it is
made, so a test can fix them.

`test/test_wanian.cpp` (`make -C test wanian`): the marks and ramps; SAG at
nothing drops nothing; a mix of a known size draws the supply to a known
place and RECOVER fills it in its time, at 44.1, 48 and 96 kHz; the share
dropped at a steady droop; no dice at CHANCE nothing; OUT and DROPPED are
the input at every sample and no gate is cut; KEEP; REFILL; TRIP and BACK;
QUIET; triggers drawing the supply with no mix; channels decided apart; the
same seed gives the same result; and abuse.

In Rack (`make SELFTEST=1`), `wanian-selftest.log`: the same through the
module's jacks and knobs, the CV inputs, THRU, the lanes fed from their
left, the lights and the voltages.

## As built (2026-12-25)

Built as drafted above, the same day, with these differences and findings:

- **Names on the panel.** The mix inputs are lettered MIX L and MIX R (not
  IN), so that they are not taken for the trigger inputs, which are TRIG 1
  to 4. The dropped outputs are DROP 1 to 4: four DROPPEDs side by side ran
  into each other.
- **The supply is kept in double precision.** In floats, at 96 kHz, a
  supply filling towards a place that was not full stopped short of it
  (0.2529 for 0.25 after 14 s), because a step was smaller than a float
  could hold; at a long RECOVER it would have been worse. A trip's time is
  a double too: counted in floats, 2 s came out 2 ms short.
- **Full is exactly full.** Once what is asked and what is drawn are both
  under a millionth the supply is set to full, so that with SAG at nothing
  no share, however small, is ever dropped.
- **Bypass** passes the mix and every trigger.
- **The plate** is one L-shaped piece, with the mark in the corner it
  leaves.

Checked: `make -C test wanian`, 81 checks in 16 tests, none failing; in
Rack (`make SELFTEST=1`), 26 checks, none failing: among them SUPPLY at
5.00 V under a 2.5 V mix with SAG at the middle, a trip after 0.60 s that
lasts 2.000 s, BACK a millisecond long, and 991 and 979 of 2000 triggers
passed by two lanes at CHANCE full with the supply half down. The panel was
rendered and looked at. The release build has no self-test in it.

Not checked: how it sounds or feels in a patch, and any build but the
Mac's.

## My choices

Things nobody asked for or settled, which I decided so that it could be
built. Any of them can be changed.

- **Triggers draw the supply when there is no mix.** Not in what I put to
  the user. Without it the module does nothing until a mix is patched; with
  it, it is a density limiter on its own, as Hearm's sag is.
- **RANK as a knob**, not a fixed order, so four lanes can also be thinned
  alike.
- **CHANCE as the width of the ramp**, so that at nothing the module has no
  dice in it and the same mix always drops the same triggers.
- **Fixed numbers:** the loudness follower's 5 ms and 150 ms; the 0.2 s
  fall; 4·SAG²; the marks' ±0.3 and ±0.1; the trip at 0.95; 0.3 × SAG a
  trigger; 2.5 V as loud for QUIET. None is tuned by ear.
- **KEEP beats TRIP.**
- **A trip ends full**, so it does not trip again at once; if the mix is
  still as loud (a drone, say) it will trip again about 0.6 s later.
- **Both TRIP (a gate) and BACK (a trigger)**, since many inputs only take a
  rising edge.
- **REFILL has a button**, and **each lane is fed from its left**.
- **Polyphonic lanes.**
- **14 HP**, not the 10 to 12 I guessed: thirteen outputs and ten inputs do
  not fit in less.
- **The subtitle**, TRIGGER STARVER.

## Later, not in the first version

- A setting for whether a trip also silences THRU.
- A trigger's level passed through (a velocity kept), and weak triggers.
- The supply saved with the patch.
- A side input to listen to that is not the one passed through.

## Open

1. By ear, all of it: every amount is a first value.
2. Whether the loudness should be an average and not a peak: a peak makes a
   sparse loud kick weigh as much as a dense pad.
3. Whether the fall (0.2 s) should move with RECOVER.
4. Whether QUIET's 2.5 V suits a real mix.
