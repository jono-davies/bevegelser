# Windhearpe: spec

A module for the Raskeld Modular plugin: a wind harp. A row of strings
that nobody plays. A wind blows across them, and each string sings
whichever of its own harmonics the wind's speed picks out. As the wind
rises the notes climb the harmonic series in steps; as it gusts they
swell, let go and jump. It needs a wind, and Weder has one to give it,
but it has a wind of its own too.

*Hearpe* is Old English for a harp, by Bosworth-Toller's entry as a
search showed it; I did not open the full entry. *Windhearpe* is my own
joining of the two words: a search of that dictionary's site found no
such word, so it is not a word anyone is known to have used. Its
subtitle is AEOLIAN HARP.

The questions the first draft ended with were put to the user and
answered (see **Decided**), and the user then said "Build it". It was
built on 2026-12-27: see **As built**, which is to be believed over the
sections before it wherever the two differ.

## Decided

On 2026-12-26 I proposed, among ideas for further modules, "weather as
modulation (Weder), and a wind harp voice (Windhearpe) it could blow".
The user said of all of them:

> All sound good, lets remember those.

Weder was built on 2026-12-27. The same day, shown the list again, the
user said:

> Windhearpe, lets work on that

And then, the first draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| What should it be called: Windhearpe or Hearpe? | **Windhearpe** |
| The subtitle: WIND HARP, AEOLIAN HARP or STRINGS IN WIND? | **AEOLIAN HARP** |
| A wind of its own: gusts by chance, gusts the same every time, or none? | **Gusts by chance** |
| As it comes, a breeze blowing or silent? | **Silent** |
| Should the harp face a way and hear only the wind across it? | **Keep it** |
| Should strings break: off until asked, on in a gale, or not at all? | **Off until asked** |
| Tunings: five on a knob, unison only, or a V/OCT for each string? | **Five on a knob** |
| Should it give out the note the wind chose (NOTE and JUMP)? | **Leave them out** |
| How many strings: eight, twelve or six? | **Eight** |

I had recommended a breeze as it comes, the subtitle WIND HARP, and
keeping NOTE and JUMP; the user chose otherwise on those three. NOTE and
JUMP are out, and are not on the list for later.

Everything else here, every control and every number, is mine.

## What a wind harp does

What I found (see **What was looked at**), in short:

- A wire in a wind sheds a little whirl of air first from one side and
  then the other, and that pushes it to and fro. How often goes by the
  wind and the wire: about a fifth of the wind's speed divided by the
  wire's thickness. A 1 mm wire in a wind of 5 m/s is pushed about a
  thousand times a second.
- A string has notes of its own: its lowest, and twice, three times,
  four times that, and so on. When the wind's pushing comes near one of
  those, that one builds up until it sings.
- So a wind harp plays only its strings' harmonics, hardly ever the
  lowest. A stronger wind picks a higher one. Strings of different
  thickness tuned to the same note sing different harmonics in the same
  wind, which is why a harp in unison plays chords.
- It has no attack. Notes swell and die away.

## What it does

### The strings

Up to eight strings. TUNE and V/OCT set the note they are tuned to,
which is low: the harp sings above it. TUNING is how they are tuned
beside each other: all to the one note, as the old harps were, or in
octaves, in fifths, or to a pentatonic scale. STRAY puts each string a
few cents off where it should be, so that two strings on the same
harmonic beat slowly against each other.

WIRE is how thick the strings are. It is given as what it does: how many
harmonics up the series a volt of wind takes a string. Thick wire sings
low harmonics, the octave and the twelfth, in any wind; thin wire is up
among the seventh, eleventh and thirteenth in a breeze, which are the
notes that belong to no scale and make the sound eerie. GAUGE is how
unlike the strings are in thickness: at nothing all the same, at full
the thinnest a third as thick as the thickest, so that in one wind the
strings are spread over the series and the harp plays a chord.

A string's harmonics stop at the twenty-fourth.

### The wind

WIND is how hard it blows, 0 to 10 V, by the knob and the jack added
together: 2 m/s to a volt, so 10 V is 20 m/s. That is near enough
Weder's own scale for its WIND output to be patched straight in, and
then a middling day is a wind of about 7 m/s and a gale is 17.

GUST is the harp's own gusts, put on whatever wind there is, so that
with nothing patched and WIND turned up it plays by itself. They are
drawn by chance: no two performances are the same. At nothing the wind
is as steady as what is patched in.

WEST and SOUTH take the wind's two parts, as Weder gives them. With
either patched, the harp feels only the wind that blows across its
strings: FACING turns the harp round the compass, and a wind along the
strings does nothing. So when the wind goes round ahead of rain the harp
falls quiet or wakes, though the wind is no stronger. With neither
patched, FACING does nothing and all the wind is felt.

### Which note sings

For each string, the wind's speed and the string's thickness say how
often it is pushed. If that is near one of the string's harmonics, that
harmonic begins to swell. Once it is singing it holds on: the string's
own motion keeps the pushing in step with it over a range of wind either
side. When the wind goes beyond that, it lets go and rings away, and the
next harmonic takes up. So a rising wind and a falling wind do not play
the same notes at the same speeds, and a gusting wind flickers between
neighbours.

HOLD is how tightly a harmonic holds on. At nothing a string sings only
when the wind is exactly right for it, so the harp is sparse and comes
and goes. At full every harmonic holds until the next has it, and there
is always something sounding.

SWELL is how long a harmonic takes to build, 0.2 s to 8 s. RING is how
long it rings once let go, 0.5 s to 20 s.

Louder as the wind is stronger: a string's loudness goes as the square
of the wind's speed, up to a limit. Under about half a volt of wind
nothing sings.

### What else is heard

- **The wind itself.** A wire whistles faintly at the rate it is pushed
  whether or not the string takes it up. AIR is how much of that is
  heard: a thin hiss that slides with the wind, under and between the
  notes.
- **The box.** The strings are on a wooden box, which colours them. BOX
  is how much.
- **Where they are.** The strings are set out from left to right. WIDTH
  is how far.

### Breaking

A string that is singing hard in a strong wind can break. SNAP is the
wind at which that begins to be likely, from 4 V up to never; the
thinnest strings go first. A string that breaks cracks, gives a trigger
at SNAPPED, and is gone: the harp plays on with what it has left. MEND
(a button and a trigger jack) puts every broken string back.

This is the plugin's wear, in strings. As the module comes SNAP is at
never: no string breaks until it is turned down.

### What it gives the rest of a patch

- **SINGS**: how loud the harp is, 0 to 10 V.
- **FELT**: the wind the harp feels, 0 to 10 V, with its own gusts and
  after FACING.
- **SNAPPED**: a trigger when a string breaks.

## What goes in and what comes out

| In | What it is |
|---|---|
| V/OCT | The strings' note, 1 V/oct, added to TUNE |
| WIND | The wind's strength, 0 to 10 V, added to the knob |
| WEST, SOUTH | The wind's two parts, 5 V either way. With either patched the harp feels only what blows across it |
| MEND | A trigger: broken strings are put back |
| Jacks under WIRE, HOLD and GUST | CV, added to the knob: 10 V covers the knob |

| Out | What it is |
|---|---|
| OUT L, OUT R | The harp |
| SINGS | How loud the harp is, 0 to 10 V |
| FELT | The wind the harp feels, 0 to 10 V |
| SNAPPED | A trigger when a string breaks |

## Controls

| Knob | What it does | As it comes |
|---|---|---|
| TUNE | The note the strings are tuned to, three octaves either way | C2 |
| STRINGS | How many, 1 to 8 | 6 |
| TUNING | Unison, octaves, fifths, major pentatonic, minor pentatonic | Unison |
| STRAY | How far off each string is, 0 to 30 cents | 4 cents |
| WIRE | Harmonics to a volt of wind, 0.5 (thick) to 4 (thin) | 1.5 |
| GAUGE | How unlike in thickness the strings are | Half |
| WIND | The wind, 0 to 10 V | 0 |
| GUST | The harp's own gusts | A third |
| FACING | Which way the harp faces, round the compass | South-west |
| HOLD | How tightly a harmonic holds on | Half |
| SWELL | How long a harmonic takes to build, 0.2 s to 8 s | 1.5 s |
| RING | How long it rings when let go, 0.5 s to 20 s | 4 s |
| AIR | How much of the wind's own whistle is heard | A little |
| BOX | How much the box colours the strings | Half |
| WIDTH | How far apart the strings are set | Three quarters |
| SNAP | The wind at which strings begin to break, 4 V to never | Never |

MEND is a button with a jack beside it.

With WIND at nothing and no cable, the harp is silent. That is how it
comes: the first thing to do is to turn WIND up or patch a wind in.

## Screen

The harp, seen from the front: the strings side by side, each drawn
moving in the shape of the harmonic it is singing, so a string on its
fifth harmonic shows five loops, and one that is letting go of one
harmonic for the next shows both. Thicker strings are drawn thicker. A
broken string hangs. Streaks of wind cross the strings, faster and
closer the stronger it is, and at the slant FACING gives them. Under
each string, the number of its harmonic and that note's name. At the
right: the wind in m/s.

## Panel

About 28 HP. Title WINDHEARPE, subtitle AEOLIAN HARP. The screen across
the top. The strings and their tuning (TUNE, STRINGS, TUNING, STRAY,
WIRE, GAUGE), the wind (WIND, GUST, FACING), how they sing (HOLD, SWELL,
RING), and the sound (AIR, BOX, WIDTH), with SNAP and MEND. The jacks in
a row; on the bone plate the five outputs. To be laid out at build.

## What is its own, and what was looked at

Looked at, on 2026-12-27, by search and not by ear:

- **The physics:** the rate a wire is pushed is about 0.2 times the
  wind's speed over its thickness (Strouhal's finding); a string sings
  when that comes near one of its own notes, and its sound then has its
  peak there. One page says the 0.2 varies somewhat. That a wind harp
  plays only overtones, most often low ones, is said by an encyclopedia
  page, which marks part of that as wanting a citation. That the force
  on a wire goes as the square of the wind's speed is from general
  physics and I did not look it up.
- **A paper on making one in code:** Selfridge, Moffat, Reiss and Avital,
  "Real-time physical model of an Aeolian harp" (2017), made in Pure
  Data, from semi-empirical fluid dynamics; by its abstract, listeners
  found it as good as another synthesis and not as real as a recording.
  **I could not open the paper** at any of four addresses, so nothing
  here is taken from it, and I do not know how like or unlike this is.
- **In modular:** a search found no module that is a wind harp, in VCV
  Rack or in hardware. It found one patch (Electrum Modular's) that
  imitates one with an eight-band resonating filter bank, a comparator
  and a sequential switch. That is from one search and is not a finding
  that there is none: it must not be described as the only wind harp
  module or the first.
- **Real ones:** household harps of ten or twelve gut strings on a box a
  metre long, set in a window; and large outdoor ones of metal, seven
  metres and more.

What would be its own: the note chosen by a wind's speed and a string's
thickness, with holding on and letting go; a harp that faces a way and
hears only the wind across it; strings that break in a gale; the
screen.

No code, name or panel of another maker's is to be used.

## Engine and tests

`src/windhearpe/`, plain C++ with no Rack code, tested in
`test/test_windhearpe.cpp`. Each string is a set of harmonics, each a
sine that swells and rings away; which swells is decided a few thousand
times a second from the wind, the string's thickness and what it is
already singing. The whistle is a band of noise that follows the rate
the wire is pushed. The box is a few fixed resonances. Eight strings of
twenty-four harmonics is 192 sines at most, and only those sounding are
worked out. My guess is under 2% of a core; to be measured.

To test: in a steady wind a string sings the harmonic its thickness and
the wind say, at that harmonic's pitch to within a cent; a slowly rising
wind steps up the series one harmonic at a time; a rising and a falling
wind change at different speeds, further apart the higher HOLD is; with
HOLD at nothing there are silences between harmonics and at full there
are none; SWELL and RING take the times they say; strings of unlike
thickness in unison sing different harmonics at once and with GAUGE at
nothing the same one; each TUNING is the notes it says; a wind along the
strings is silence and FELT is 0 V; the same wind across them is as
without WEST and SOUTH; nothing sings in a calm; loudness goes as the
wind's square up to its limit; strings
break at the wind SNAP says, the thinnest first, and never with SNAP at
never; MEND puts them back; every output is a number whatever comes in,
at 44.1, 48, 96 and 192 kHz; what it costs.

## Limits to say plainly

- It is a harp made in code from two facts, not a model of the air. It
  will not be mistaken for a recording of one.
- It cannot be played. No note can be asked for: the wind chooses, from
  what the tuning allows.
- The higher harmonics (the seventh, eleventh, thirteenth) are not in
  tune with any keyboard. That is the sound of the thing.
- With no wind it is silent.

## Later, not in this draft

- Each string at a jack of its own.
- The weather on the strings: Weder's TEMP slackening or tightening
  them, rain damping them.
- A hand: a gate that damps the strings, or touches them at a point to
  force one harmonic.
- Plucking, for the lowest note the wind never plays.
- Stiff strings, whose harmonics are a little sharp.
- More than eight strings.

## As built

Built 2026-12-27 on the user's "Build it". 28 HP, slug `Windhearpe`,
tags Synth voice, Oscillator, Drone. Engine `windhearpe::Harp` in
`src/windhearpe/`, module `src/Windhearpe.cpp`, panel
`res/Windhearpe.svg`.

**Where it differs from the draft above, or says more**

- **WIRE is in harmonics, not hertz.** The rate the wire is pushed at is
  wind (volts) x WIRE x the harp's note, so the same wind picks the same
  harmonic whatever TUNE and V/OCT say. A string tuned away from the
  harp's note by TUNING or STRAY is pushed at the same rate as the
  others, so its harmonic number differs. That is what makes the scales
  cross.
- **GAUGE**: each string's place between thickest and thinnest is fixed
  (the first is the middle one; the rest go out either side). At full
  the thinnest is pushed 3 times as fast as the thickest.
- **HOLD**: a harmonic is taken when the pushing is within 0.06 to 0.5
  of a harmonic of it, and let go 0.08 to 0.75 below or 0.08 to 0.95
  above. Loudest right on it, half as loud at the edge of letting go.
- **Loudness** goes as the wind's square up to 5 V and no further. Each
  harmonic is a sine of 1/sqrt(n) the size of the first. `GAIN` 7 V for
  one string alone on its first harmonic, shared as 1/sqrt(strings).
- **GUST** multiplies the wind: exp(1.6 x GUST x g), g a sum of four
  eased random walks at 8, 2.7, 0.9 and 0.3 s. It is not added, so no
  wind is still no sound.
- **FACING**: what is felt is the wind times |cos| of the angle between
  where it is from and the way the harp faces. Only the direction of
  WEST and SOUTH is used, not their size.
- **AIR** is a band of noise for each string at the rate it is pushed, a
  fifth of that wide, half as loud while the string has taken it up.
- **BOX** is three resonances at 170, 390 and 950 Hz, the same for both
  sides. They do not move with TUNE.
- **SNAP**: a string can break only while it is singing at a third of
  full or more. With GAUGE at full the thickest breaks 3 V later than
  the thinnest. The chance is 0.3 x (volts over, plus a quarter) a
  second. Never is the top 3% of the knob.
- **Broken strings are saved with the patch.** Not in the draft.
- **MEND's light** glows while a string is broken.
- **No NOTE or JUMP**, as decided.
- **Harmonics begin at a phase drawn by chance**, and the gusts are
  seeded from Rack's random source at each load and Initialize.

**As it comes**: WIND none, GUST a third, WIRE 1.5, HOLD half, TUNE C2,
STRINGS 6, TUNING unison, GAUGE half, SWELL 1.5 s, RING 4 s, AIR 20%,
BOX half, STRAY 4 cents, WIDTH three quarters, FACING south-west, SNAP
never.

**Panel**: eight columns at `col(i) = 35 + 50 i`. Large knobs WIND,
GUST, WIRE, HOLD, TUNE, STRINGS, TUNING, GAUGE, with CV jacks under
GUST, WIRE and HOLD; small knobs SWELL, RING, AIR, BOX, STRAY, WIDTH,
with the logo to their right; then the jacks WIND, WEST, SOUTH, the
knob FACING, V/OCT under TUNE, the knob SNAP, and MEND as a button with
its jack. Five outputs on the plate.

**Checked by numbers** (I cannot listen):

- `test/test_windhearpe.cpp`: 140 checks, 0 failed. All 23 suites, 0
  failed.
- In Rack (a throwaway profile): 27 checks, 0 failed.
- Measured: a steady wind of 2, 4, 6, 8 V holds the 3rd, 6th, 9th, 12th
  harmonic within a cent, neighbours silent. A wind rising from 0.5 V
  to 9 V climbs from the 1st to the 13th one at a time. HOLD in the
  middle: the 6th taken at 3.81 V and let go at 4.34 V rising, taken at
  4.19 V and let go at 3.72 V falling; a harmonic is held 14% of the
  time at nothing, 81% in the middle, always at full. Twice the wind is
  four times as loud. GUST at a third on 4 V: 4.2 V give or take 0.8;
  at full, from 1.1 V to 10 V. The whistle alone at full AIR: 0.92 V
  rms against a string's 0.91. BOX at full: 2.1 times at 392 Hz, 0.68
  times at 654 Hz. A string 1.3 V over SNAP lasts 5.4 s on average. As
  it comes in a wind of 5 V: about 1.05 V rms a side, peaks 4.5 V.
  Eight strings with long rings in a gusting wind: 0.5% of one core at
  48 kHz; with no wind 0.08%.
- The panel was rendered and looked at as it comes and with broken
  strings and a slanting wind.

## Open

1. **By ear, all of it.** Every range here is a first value of mine. I
   cannot listen. The likeliest to want changing: how loud AIR is, the
   gusts at full, how fast strings break, and whether 1/sqrt(n) leaves
   the high harmonics loud enough.
2. **The paper not read.** Selfridge and others' paper on making a wind
   harp in code could not be opened. If the user can open it, it is
   worth a look before or after a build, to know how like this is.
3. **The name's entry.** The dictionary's full entry for *hearpe* has
   not been opened; what is said of it here is what a search showed.
