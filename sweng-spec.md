# Sweng: spec

A module for the Raskeld Modular plugin: five filters in a row whose
cutoffs are tied to one another by springs. The first is led, by a
knob, a voltage or the loudness of a sound; the rest follow late and
swing past, so one move becomes a ripple that runs down the row and
dies away.

The name is Old English for a stroke or a blow, and kin to "swing"
(the gloss is from my memory and was not checked in a dictionary). It
was the user's choice from three. Its subtitle is SPRUNG FILTERS.

This one was not drafted first. It was built as a rough trial on
2027-01-01 so that the user could hear it before anything was decided,
under the placeholder name "Trial: filters on springs". The user heard
it and said to take it further, answered the questions below, and the
module was finished the same day. So this page was written after the
build and describes what is there. Every range is a first value.

## Decided

The user answered eight questions on 2027-01-01. Every answer was the
one I had recommended.

| Question | Answer |
|---|---|
| The name | **Sweng** |
| The subtitle | SPRUNG FILTERS |
| A note at V/OCT | A switch: it leads the first filter and ripples, or it moves the whole row at once |
| What pushes | The sound at IN, or the sound at a SIDE jack when one is patched |
| The kinds of filter | Three: peaks, low-pass, high-pass |
| The POS outputs | Where each filter is at 1 V/oct; a menu choice makes them how far from rest |
| CV jacks | For SPAN, RES, PACE and DAMP, as well as CUTOFF's |
| The far end of the row | Free, as in the trial. A second lead is left for later |

## The idea, and what is like it

A filter's cutoff is usually set: by a knob, by a voltage. Here a
cutoff is a weight with mass, on a line of pitch measured in octaves,
and it is joined to its neighbours by springs. Only the first is set.
What the others do is the motion of a chain hung from a moving hand.

What I found when I looked (web searches on 2027-01-01, not a full
survey, and nothing here is a claim that no such module exists):

- Filter banks whose cutoffs move together rigidly, by a spread or
  span control, with no lag or swing between them.
- Filters whose peaks are spread around a centre by one control.
- A mesh of balls and springs that sound is passed through, where the
  springs are in the sound's path and not in the filters' control.
- Fixed filter banks with an envelope follower for each band.
- Patches in which a single lagging, overshooting voltage is made from
  a filter with feedback and sent to a cutoff.

None of those I found ties one filter's cutoff to the next by a
spring. The plugin's own Wrixl ties filters' energy together through a
bridge: its filters stay at their pitches and trade their ringing.
Sweng's filters do not trade anything; they move.

## What it is like to play

Said before the trial, and kept here because it is the reason the
trial came first:

- Its gain over a filter with an LFO is that the motion is caused by
  what is played. A note, a turn of the knob, a drum hit or a trigger
  starts it, and it dies by itself.
- **It is subtle at low resonance.** The row needs resonant peaks with
  room between them before the ripple is heard. So RES comes half way
  up and the filters a major third apart.
- **It can be seasick** if the swing is out of time with the music.
  So the swing can be held to a clock.
- **It can be out of tune.** A resonant peak sings where it is. So the
  filters can rest on notes, and DAMP goes all the way to no swing.
  While the row swings the peaks are between notes: that cannot be
  helped and is said in the manual.

## The row

Five weights, x[0] to x[4], in octaves from C4. Each has a place it
would rest, rest[i]:

- rest[0] is the lead: CUTOFF (-4 to 5 octaves), plus BY times the
  CUTOFF jack (an octave a volt either way), plus V/OCT with the
  switch at LEADS. With REST at NOTES it is put on the nearest
  semitone. Then PUSH times 4 octaves times the loudness is added,
  after the rounding, so loudness slides it freely.
- rest[i] = rest[i-1] + a step. With REST at NOTES the steps are one
  of nine sets, in semitones: minor thirds (3 3 3 3), a minor chord
  (3 4 5 3), a major chord (4 3 5 4), major thirds (4 4 4 4), fourths
  (5 5 5 5), fifths and octaves (7 5 7 5), the harmonics first to
  fifth (12, 7.02, 4.98, 3.86), fifths (7 7 7 7), octaves (12 12 12
  12). With REST at FREE every step is 2 × SPAN octaves.

x[0] is the lead exactly, always. Each of the others is pulled toward
its rest distance from the one before it, and pulled back by the one
after it; the fifth has nothing after it:

    pull[i] = (x[i-1] + rest[i] - rest[i-1]) - x[i]
            - ((x[i] + rest[i+1] - rest[i]) - x[i+1])     (not for the fifth)
    v[i] += (w0² × pull[i] - drag × v[i]) × dt
    x[i] += v[i] × dt

Four equal weights on four equal springs, fixed at one end and free at
the other, swing in four ways, at 2 w0 sin((2m - 1) π / 18) for m = 1
to 4. PACE names the slowest, w1, so w0 = w1 / 0.3473. The others are
2.88, 4.41 and 5.41 times as fast. The drag is the same on every
weight, so all four ways die in the same time.

**PACE**, free: 0.1 × 500^PACE swings a second, 0.1 to 50; 2.24 in
the middle. With a clock: a swing is 8, 4, 2, 1, 1/2, 1/3, 1/4 or 1/8
of the time between the clock's last two pulses. Pulses under 10 ms
or over 8 s apart are not counted. The row is not started or set back
by the clock; only the length of its swing is taken from it.

**DAMP**: the drag is 2 × ζ × w1 with ζ = 0.01 × 150^DAMP, from 0.01
to 1.5. Measured on the far filter after a blow: down to a tenth after
38 swings at the bottom, 11 at a quarter, 3.3 in the middle, 1 at
three quarters; at the top it does not cross its rest.

**STRIKE**: a blow gives weight i a speed of STRIKE × 3 × 1.176 × w1
× i / 4. The 1.176 was set by measuring, so that with DAMP at the
bottom the far filter is thrown 3.0 octaves at the top of the knob.
With DAMP in the middle it is thrown 2.6, and at the top 0.9.

**PUSH**: the loudness is the size of the pushing sound in volts
times 0.2, held to 1.5, followed up in 5 ms and down in 150 ms. A
sound that reaches 5 V is 1, which is 4 octaves at the end of the
knob.

**V/OCT at ALL**: the note is not added to the lead. It is added to
every filter's cutoff after the row has been reckoned, and to the POS
outputs, so nothing ripples.

A weight that is ever more than 40 octaves out is put back at its
rest and stopped. The checks never saw it happen.

## The filters

Five state-variable filters (the trapezoidal kind that is stable at
any cutoff and resonance), each at C4 × 2^x[i], held between 16 Hz
and 18 kHz (or 0.45 of the sample rate), with its coefficient worked
out every eight samples. Q is 0.6 × 130^RES, 0.6 to 78.

- PEAKS takes the band-pass output, times (0.5 × √Q) / Q, so that a
  tone on a peak falls as RES rises less than the peak narrows.
- LOW takes the low-pass output and HIGH the high-pass, each times a
  fifth, since five are added.

LEVEL is (2 × LEVEL)², once in the middle and four times at the top.
Each filter's own output is bent by 10 tanh(y / 10). LEFT and RIGHT
add the five, placed at 0, -0.7, 0.7, -0.35 and 0.35 across, and are
bent by 11 tanh(y / 11).

## Controls

Eight knobs in a row: CUTOFF, SPAN, RES, PACE, DAMP, STRIKE, PUSH,
LEVEL. Under them a row of jacks: CUTOFF's, SPAN's, RES's, PACE's and
DAMP's, then STRIKE, SIDE and the HIT button. Under that: BY, the
KIND switch of three, the REST switch, the V/OCT switch, CLOCK, and
the logo. Then IN and V/OCT, and on bone plates LEFT and RIGHT, OUT 1
to 5 and POS 1 to 5.

As it comes: CUTOFF C3, SPAN major thirds, RES half, PACE 2.24 a
second, DAMP half, STRIKE an octave up, PUSH nothing, LEVEL half, BY
nothing, PEAKS, NOTES, LEADS.

In the menu: *POS outputs give* where each filter is, or how far each
is from rest. The patch keeps it.

## Screen

A line of pitch, 15 Hz to 19 kHz, with a mark at each C. A post for
each filter where its cutoff is, lit by how loud the filter is; the
first is red. A tick under the line where each would rest. A line
joining the tops. Under it, left, the set of steps or the gap in
octaves; right, how fast the row swings, in swings a second, seconds
a swing, or beats.

## Panel

30 HP, 450 by 380. Shapes only in `res/Sweng.svg`; the lettering is
drawn in code. No picture behind it yet.

## Engine and tests

`src/sweng/Chain.hpp` and `Chain.cpp`, with no Rack in them.
`test/test_sweng.cpp`, 66 checks:

- Each of the nine sets rests on its steps from a lead put on a note;
  FREE gives SPAN's gap; left alone the row is still.
- The first filter is exactly where it is led, whatever the row does.
- After a step of the lead each filter reaches half way later than
  the one before, each swings past, and the row settles.
- The row swings at PACE's rate within 4%, at five settings and at
  44.1, 48, 96 and 192 kHz; PACE's ends are 0.1 and 50 a second.
- The eight places with a clock, and a measured swing of one beat.
- DAMP at the bottom, middle and top, and no crossing at the top.
- STRIKE's throw: 3 octaves at the top, as far down at the bottom, a
  third for a third, nothing in the middle, each filter further than
  the last and the first not at all.
- PUSH: 4 octaves at 5 V, both ways; silence pushes nothing; the side
  sound pushes and not the input; a thump sends the far filter after.
- A shift moves all five alike with no ripple, and the sound with it.
- A sine on each filter's note comes loudest from that filter; a
  filter thrown an octave off no longer sings at its rest.
- LOW, HIGH and PEAKS pass and hold back what they should.
- RES narrows the peaks and keeps a tone on a peak between 1 and 10 V.
- LEVEL, and the places of the first three filters between the sides.
- Every knob past its ends with noise, infinity and not-a-number in:
  every output a number, within its volts.
- The same twice. The cost: 0.22% of a processor.

In Rack, a self-test of 19 checks when built with `SELFTEST=1`: the
knobs' read-outs, silence, sound through every output, HIT and the
STRIKE jack, the clock, V/OCT both ways of the switch, PUSH and SIDE,
LOW against HIGH, the CUTOFF and SPAN jacks, the menu's choice saved,
and everything at its ends.

## Limits to say plainly

- With RES low and the filters close, the motion is hard to hear.
- A swinging resonant peak is between notes until it settles.
- Without a clock the swing is not in the music's time. With one, the
  length of the swing is the clock's but its start is not.
- The quicker ways the row can move are there whether wanted or not;
  a sharp move sets them off.
- I cannot listen. Every range is a first value.

## Later

- The far end led too, by a knob and a jack of its own: two hands on
  the rope.
- Weights that are not alike, or springs that are not, so that the
  row's swings are not the fixed four.
- A spring that stiffens as it stretches.
- A swing that starts on the clock's beat as well as lasting it.
- More or fewer than five filters.
- A picture behind the panel.

## Open

- **By ear, all of it.** The user has heard the trial and chose to go
  on; the finished module has three kinds, a SIDE jack, the V/OCT
  switch and four more CV jacks that the trial did not.
- **The ranges.** PACE's top, DAMP's bottom, how far STRIKE and PUSH
  reach, and how resonant RES gets are all first values.
- **Whether STRIKE should be made to throw the same distance at any
  DAMP.** As built the throw shrinks as DAMP rises.
