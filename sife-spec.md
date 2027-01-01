# Sife: spec

A module for the Raskeld Modular plugin: a stereo effect that can
afford only so many of a sound's partials. The loudest get through and
the rest do not, and the two come out at separate outputs that add
back to the sound.

The name is Old English for a sieve (the gloss is from my memory and
was not checked in a dictionary). It is said "see-veh". It was the
user's choice from three. Its subtitle is PARTIAL SIEVE, also the
user's choice. The slug and the file names are `Sife`.

This one was not drafted first. It came from the list of ideas as "the
lossy link": a module that treats the cable as a bad line. On a closer
look the line was the weaker half of the idea and the coder the
stronger, so it was built as a rough trial on 2027-01-01, under the
placeholder name "Trial: coder", so that the user could hear it before
anything was decided. The user heard it and said to take it further,
answered the questions below, and the module was finished the same
day. So this page was written after the build and describes what is
there. Every range is a first value.

## Decided

The user answered eight questions on 2027-01-01.

| Question | Answer |
|---|---|
| The name | **Sife** |
| The subtitle | PARTIAL SIEVE |
| The lost part back in | A knob, SPARE, which mixes what did not get through back into KEPT in time |
| CV jacks | BUDGET, WEIGH, EDGE and GRAIN |
| A held moment | A FADE knob, from a blink to never |
| An output for SIDE's share | No; LOSS is enough (I had recommended a TAKEN output) |
| Sieving again | An AGAIN knob (I had recommended leaving it to patching) |
| WEIGH, EDGE and GRAIN | All three kept |

## The idea, and what is like it

A perceptual coder spends a budget of bits on the parts of a sound
that matter most and throws the rest away. Starve it and the sound
thins to a few wavering partials. Sife is that one step and nothing
else of a coder: a transform, a ranking of partials by loudness, and a
line drawn across the ranking. It keeps no bit stream and models no
ear. What it adds is that the part thrown away is kept and given a
pair of jacks, so that the module is a splitter by loudness as well as
an effect; that a second sound can bid for the same budget; and that
the loss is a voltage.

What I found like it, in searches on 2027-01-01: as plugins and a
pedal, Goodhertz Lossy and the Chase Bliss pedal made from it, and
Lese Codec, which runs a sound through a real voice codec; splitting
by loudness in Bitwig's Loud Split; ducking by spectrum in several
plugins. In the VCV Library, searches for lossy, codec, mp3, packet,
spectral and dropout turned up spectral freezes and blurs, a tape
module with a loss control and CV sent over a network, and no module
that thins a sound to what a budget affords. That is a handful of
searches and not a survey, and it is not a claim that there is none.

Sife uses none of those makers' names for its controls.

## What it is like to play

Said before the build (I cannot listen; every check is by numbers):

- With BUDGET low it is the plain sound of too few partials: glassy
  and wavering on held sounds, watery on busy ones. It is not subtle.
- It suits pads, choirs, drones and long tails. It is hard on drums:
  a long moment smears a hit and puts a faint copy of it early.
- It is late by a SIZE, which is why SPARE is there.
- LOST alone is often quiet and noisy.
- A loud, wide sound at SIDE takes nearly everything until BUDGET is
  well up.
- AGAIN at short sizes is a ring at a pitch set by SIZE and not an
  echo, and the pitch is in no key.

## The sieve

The sound is taken in overlapping moments, a quarter of a SIZE apart,
each under a Hann window before and after. A moment is 256, 512, 1024,
2048 or 4096 samples at 44.1 and 48 kHz, twice that from 85 kHz and
four times from 170 kHz. The two sides go through one transform, left
as the real part and right as the imaginary.

Every partial of both sides is given a rank: its size times a weight
that tilts with pitch, `((b + 1) / bins) ^ (-0.5 + 2 WEIGH)`. The
budget affords `all ^ BUDGET` of them, where `all` is the number of
partials of the two sides together: one at the bottom of the knob and
all at the top. The rank of the last one afforded is the bar. A
partial at or over the bar gets through whole. One under it gets
nothing with EDGE at the bottom, and otherwise
`(rank / bar) ^ (1 + 11 (1 - EDGE)^2)` of itself. GRAIN then writes
the size of each partial that got through as the step at or under it,
in steps of `24 GRAIN^2` dB.

A sound at SIDE goes through the same transform and its partials,
times the SIDE knob, are ranked with the others. They take places and
are not heard.

What got through is transformed back and overlapped. LOST is the
sound that came in a moment ago less what got through, so the two add
back to it exactly. LOSS is the share of the moment's power that did
not get through.

DROP is latched for each moment: high at any time in a moment, and
that moment does not get through. With FILL at HOLD the last moment
that did get through is kept, and each of its partials turns on, each
hop, by as much as it turned between the last two moments, and is
made smaller each hop by FADE. Nothing cleverer is done to fill a gap.

SPARE moves a share of LOST across to KEPT. AGAIN adds what got
through, bent at 12 V and times up to 0.95, to what comes in, which
makes a loop a SIZE long.

A turn of SIZE fades the outputs out over 4 ms, changes the moment,
waits for the new moments to fill and fades in again.

## Controls

Knobs: BUDGET, WEIGH, EDGE, GRAIN (each with a jack under it, 10 V
the whole knob), SIZE, SIDE, SPARE, AGAIN, FADE. A switch, FILL, at
GAP or HOLD. A button, DROP, with a gate jack.

Inputs: IN L, IN R (IN L goes to both with no cable at IN R), SIDE.

Outputs: KEPT L, KEPT R, LOST L, LOST R (a left output carries both
sides with no cable at its right), LOSS, 0 to 10 V. The sound outputs
are straight to 9 V and bent from there to 12 V.

Bypass: IN to KEPT.

As it comes: BUDGET half (32 of 1026), WEIGH half, EDGE hard, GRAIN
none, SIZE 21 ms, SIDE as it is, SPARE none, AGAIN none, FILL at GAP,
FADE never.

## Screen

64 bands, evenly spaced in pitch. The loudest partial that got
through in each band stands up from a line in bone, and the loudest
that did not hangs down in red, over 60 dB. Under it: how many
partials get through, of how many; the share of power lost; how late
the outputs are. While dropped it says so in red.

## Panel

28 HP. Eight knobs in a row under the screen. Under the first four,
their jacks; to the right of those, FILL, FADE and DROP, with DROP's
jack under its button. At the foot, three inputs, and five outputs on
a bone plate.

## Engine and tests

`src/sife/Sieve.hpp` and `.cpp`, with no Rack dependencies, and a
transform of its own. `test/test_sife.cpp` has 81 checks: that KEPT
and LOST add back to the sound at every size (to within a few
ten-millionths of a volt); what BUDGET affords along the knob and that
LOSS is the share of power lost; that the loud partial gets through
and the quiet one does not; WEIGH, EDGE and GRAIN; that a sound at
SIDE takes budget, takes none at nothing, and is never heard; that the
two sides share; a drop, a drop of one sample, a held moment and
FADE's times; SPARE; AGAIN, that it dies away and cannot run away; a
turn of SIZE without a click; the four sample rates; every knob thrown
about with sound past all bounds; the same outputs every time; the
screen; and the cost, about 0.6% of a core at every size.

An in-Rack self-test of 22 checks covers what the knobs say, the
jacks, the outputs with and without cables, and everything at its
ends.

## Limits to say plainly

- I cannot listen. Every check is by numbers.
- Every range is a first value.
- The outputs are late by a SIZE, up to 85 ms.
- A mono sound goes to both sides and each partial is counted twice.
- A held moment is added to KEPT and is not part of the sum.
- With SPARE at the top a drop drops nothing.
- A trigger shorter than a SIZE at DROP is a dip, not a gap.
- LOSS moves in steps a quarter of a SIZE long.

## Later

Not built and not asked for:

- An output for how much of the budget SIDE took (offered; the user
  chose LOSS alone).
- CV for SIZE, SIDE, SPARE, AGAIN and FADE.
- AGAIN's time apart from SIZE.
- DROP by trigger for a set length.
- A budget for each of several bands.
- The bad line the idea began as: loss that comes in bursts by rule.

## Open

- Whether the Old English gloss is right.
- Whether AGAIN earns its knob at the short sizes.
