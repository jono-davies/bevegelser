# Brecan: spec (first version built, not yet tuned by ear)

A distortion for the Raskeld Modular plugin. The name is Old English: to
break. The sound is split into three bands and each band is driven by a
circuit of its own choosing, so the lows can stay whole while the middle
burns. Round the three sits what makes it a Raskeld module: a supply that can
be starved, a feedback loop that howls at a pitch and follows 1 V/oct, and a
follower that lets the playing, or another signal, move the drive.

The first version is built and tested (129 checks of the engine, 50 in Rack),
on the branch `brecan`. Nobody has listened to it yet: every amount here is a
first value, to be tuned by ear. What the user chose is under **Decided**;
where the build differs from the first draft is under **As built**; what is
unsettled is under **Open**.

## Decided

All on 2026-12-23, from the user's answers.

- **A few voiced circuits,** chosen with a switch, not one morphing knob: each
  is tuned by ear, with its own filtering before and after the clipping.
- **Large, with bands:** 24 HP or more; the sound is split into three bands and
  each is driven separately.
- **All four twists:** feedback in tune, a dying supply, a clean low end, and
  dynamics.
- **Aimed at everything:** the widest gain range, from a little warmth to a
  wall of fuzz, with an input gain to suit anything from a quiet oscillator to
  a hot mix.
- **The name is Brecan.**
- **The subtitle is "Three-Band Distortion",** chosen the same day once the
  first version was built. It sits beside the name on the panel.

The user's reason for the module, from when it was first noted: "there's a
real lack of good sounding distortion and overdrive effects".

## What "good sounding" rests on

A plain waveshaper sounds thin and fizzy for reasons that are known, and each
has an answer here:

| The trouble | The answer |
|---|---|
| Aliasing: clipping makes harmonics above what the sample rate can hold, and they fold back as fizz that is not in tune with anything | Every circuit runs at 4 times the sample rate, with 2 and 8 times in the menu, and each curve is worked out from the area under it between one sample and the next, not point by point |
| The same curve at every frequency: lows turn to mud and push everything else about | Three bands, and inside each circuit a filter before the clipping and one after, which is most of a circuit's voice |
| Symmetrical clipping gives odd harmonics only | Circuits clip unevenly, top and bottom, and what that leaves at 0 Hz is taken out after |
| Nothing moves: the same curve whatever was played | A supply that sags under load, and a follower that moves the drive |
| More drive is only louder, so louder always seems better | Each circuit's output is brought down as its DRIVE goes up, to hold the loudness about level |
| A dry and wet blend that sounds hollow | The dry side goes through the same split and the same delay as the wet |

## Signal path

```
                                 ┌─ LOW ──► circuit ─► LEVEL ─┐
IN ─► INPUT ─► (+) ─► the split ─┼─ MID ──► circuit ─► LEVEL ─┼─► (+) ─┬─► MIX ─► OUTPUT ─► OUT
                ▲                └─ HIGH ─► circuit ─► LEVEL ─┘        │    ▲
                │                                                      │    └── the split's own sum, undriven (dry)
                └── FEEDBACK ◄── DAMP ◄── a delay that makes the whole loop one cycle of TUNE + V/OCT ◄──┘

the supply (STARVE, SAG) feeds all three circuits
the follower (IN, or SIDECHAIN when patched) ─► ENV ─► every band's drive, and ENV OUT
```

Stereo throughout. With one cable, in IN L, it is a mono module and both
outputs carry the same. A polyphonic cable is added up into one.

## The three bands

Two crossovers divide the sound: SPLIT LOW between the low and middle bands,
40 to 800 Hz, 150 Hz as it starts; SPLIT HIGH between the middle and high,
800 Hz to 10 kHz, 2 kHz as it starts. Each falls away at 48 dB an octave, and
the three bands added together are level at every frequency (within 0.1 dB in
the tests).

Each band has:

| Control | What it does |
|---|---|
| CIRCUIT | A button that steps through the four circuits; the one chosen is named in red under it |
| DRIVE | How hard the band meets its circuit. At 0 the band is not touched at all: what goes in comes out. A CV jack under it, 10 V the whole knob; a negative voltage takes away from the DRIVE for all |
| LEVEL | The band's share of the sum, from nothing to +6 dB |
| SOLO | Hear this band alone, driven sound only, for setting it up |
| A light | How hard the band is clipping |

**The clean low end** is this and nothing more: leave LOW's DRIVE at 0, and
kicks and basses pass whole while the other two bands are driven. Nothing has
to be switched on for it. In the tests, with the other two bands at full, a
40 Hz sine comes through within half a dB and with nothing added above
-45 dB.

Above the three sits one **DRIVE** for all of them, with a CV jack: it is
added to each band's own, so one hand, or one voltage, can push the whole
thing. A new module starts with it at 30%, so that it does something as soon
as it is patched.

## The four circuits

The plugin's own, described by what they do. None is a model of a named pedal.

| Circuit | Its clipping | Before and after | Gain at full |
|---|---|---|---|
| WARM | Soft, and softer on one side than the other: rounds a peak long before it flattens it | Lows held back ahead of the clipping, more as DRIVE rises, so it thickens without flubbing; a gentle roll-off after | +30 dB |
| HARD | Hard and even: a flat top, reached at once | Tighter still ahead; a steeper roll-off after, to take the edge off the edges | +50 dB |
| FUZZ | Two uneven stages, one into the other, and a bias that moves with the level: nearly square, with a width that changes as a note dies, and it lets go of a quiet note altogether | Nothing held back ahead, so it is thick; a roll-off after, lower than the others' | +70 dB |
| FOLD | Does not clip: past its limit the wave turns back on itself, again and again as DRIVE rises | None ahead; a roll-off after that opens as DRIVE rises | 12 times past its limit |

FOLD is there for single oscillators, where the other three have little to
bite on; the other three are for full sounds.

Each circuit's output is brought down as its DRIVE rises: for a 5 V sine in
the middle band the loudness stays within half a dB of what went in, from one
end of DRIVE to the other, in all four, whether one band is driven or all
three. That holds for a sound of that size. A quieter one is brought up
towards it as it is driven, as anything that clips does: a 1 V sine comes out
up to 13 dB louder at full DRIVE (16 dB in FOLD).

## The supply

All three circuits run from one supply, and it can be in a bad way.

| Control | What it does |
|---|---|
| STARVE | Lowers the supply. The circuits' headroom comes down with it and their bias drifts off centre: first a softer, squashed sound, then sputter, then quiet passages cut out and notes choke off before they have finished. A CV jack |
| SAG | Lets loud playing pull the supply down. A hard hit squeezes itself and the sound blooms back after, over a few hundred milliseconds |
| A meter | Where the supply stands: a bar that empties, red once under half |

At STARVE and SAG both 0 the supply is steady and neither is heard. A band
with no drive does not know the supply is there. STARVE at full leaves a
quarter of the supply.

## Feedback in tune

What comes out of the three bands is sent back to the input through a delay.
With FEEDBACK low it colours the sound, ringing at a chosen pitch (about
+11 dB for a note at the pitch with FEEDBACK at 60% and no drive, and nothing
for a note between). Higher, the loop holds itself up: it howls at the pitch,
the circuits clip the howl, and it can be played from a keyboard like a
voice, with no input at all.

| Control | What it does |
|---|---|
| AMOUNT (FEEDBACK) | How much comes back, and so where the loop starts to hold itself up: from 85% with no drive; with DRIVE at 30%, from 65% in WARM and FOLD and 30% in HARD and FUZZ; with more drive, from less. A CV jack |
| TUNE | The pitch, ±3 octaves around C4. It starts at C3 |
| V/OCT | Added to TUNE, 1 V an octave. 0 V is C4 with TUNE at its middle, as on Guthan and Resonans |
| DAMP | How closely the loop is held to its note, by a band-pass in the loop centred on it: open, wide, with more of what the circuits add going round again; closed, narrow, nearer a hum |
| INVERT | Which way up it comes back. Turned over, the loop sounds an octave lower and hollow |
| The screen | A small screen under the knobs with the note the loop sounds, how many cents it is from that note, and its frequency. Lit red while the loop is on, a dim ghost while it is not |

Staying in tune is the hard part and the point of it. The split, the circuits
and their filters each turn the phase of the note by an amount that changes
with the pitch, the settings and how hard the circuits are clipping. Two
things answer it:

1. **Working it out.** Every 16 samples the phase the whole loop gives a sine
   at the pitch is worked out from the filters as they are set, and the delay
   is made what is left of one cycle. By itself this lands within 7 cents in
   WARM and about 25 in HARD.
2. **Listening.** The loop picks its own note out of what goes into the bands
   and what comes out of them, over three cycles or more, and the difference
   from what was worked out corrects the delay. A new note is corrected after
   one such stretch (about 25 ms at C3, 90 ms at C1).

Measured, with the loop sounding by itself at DRIVE 50% and FEEDBACK 80%:
every C from C1 to C6, and A3, within 1.2 cents in all four circuits, and
within 0.2 cents in three of them. At 96 kHz, checked in WARM at C3: the
same.

FUZZ lets go of anything quiet, the loop's own hiss included, so in FUZZ the
loop does not start by itself: it wants a note to wake it, and then holds.
STARVE does the same to any circuit. What comes back is never more than 5 V,
so the loop cannot run away.

## Dynamics

A follower listens to the input, or to SIDECHAIN when a cable is in it.

| Control | What it does |
|---|---|
| ENV | How far the follower moves every band's drive, either way. To the right, loud playing drives harder: quiet notes are clean and hard ones break up. To the left, loud playing backs the drive off: the hit stays clean and the tail is driven up |
| SPEED | How quickly the follower lets go, 10 ms to 2 s. It takes hold in 2 ms. A light under it shows the follower |
| SIDECHAIN | Another signal for the follower to listen to in place of the input: a kick can clean up a bass for a moment, or drive it |
| ENV OUT | The follower's own voltage, 0 to 10 V, for patching to anything: a band's DRIVE jack alone, STARVE, FEEDBACK |

## In and out

| Control | What it does |
|---|---|
| INPUT | Gain ahead of everything, −12 to +36 dB |
| MIX | From the undriven sound to the driven, with a CV jack. The undriven side has been through the same split and the same delay, so a blend does not turn hollow |
| OUTPUT | The level out, from nothing to +6 dB |

The outputs are held within ±12 V, and anything that is not a number is
dropped at the input, as on Blandan. With every DRIVE at 0 the output is the
input at every pitch, within 0.1 dB, wherever MIX is.

## Panel

30 HP, in ten columns. From the left: INPUT and the DRIVE for all, with the
two splits under them; the three bands side by side, low to high, each with
its DRIVE, clip light, LEVEL, CIRCUIT button and SOLO; the supply with its
meter; the feedback; the follower; MIX and OUTPUT. A row of CV jacks runs
under all of it, each under the knob it moves, and under that the inputs on
the left and the outputs on bone plates on the right. House style throughout:
black, bone and ash, red for what moves. A drawing by the user, hills and a
farm under a turning sky, lies behind the panel, pale and very faint
(`res/brecan-farm.png`, added 2026-12-23).

Jacks: IN L and R, SIDECHAIN, V/OCT; CV for the three bands' DRIVE, the DRIVE
for all, STARVE, FEEDBACK and MIX; ENV OUT; OUT L and R.

The module's menu sets the oversampling: 2, 4 or 8 times.

## As built

The engine is in `src/drive/`, with no Rack code, and tested by
`test/test_brecan.cpp` (`make -C test brecan`); the module is
`src/Brecan.cpp`, with an in-Rack self-test of the jacks, the menu and saving.

Where it differs from the first draft:

- **The splits are 48 dB an octave,** not 24. At 24 the driven bands on
  either side of a clean one still had enough of its sound to add harmonics
  to it.
- **Feedback is held in tune by listening** as well as by working the delay
  out, which is how it got from tens of cents to about one.
- **TUNE is ±3 octaves around C4** and starts at C3; the draft said around C3.
- **DAMP is the width of a band-pass** round the loop's note, not a low-pass.
  A low-pass let the loop jump to a harmonic.
- **INVERT is a lit button,** and the circuit is named in red under its
  button, where the draft had a switch and four lights.
- **No light on INPUT.** The bands' own lights show what is clipping.
- **FOLD goes 12 times past its limit** at full, where the draft said 6 folds.

What it costs, and what it does to time:

- Stereo, at 4 times: 0.3% of one core with no drive, 2.5% with all three
  bands in WARM, 3.2% with all three in FUZZ and everything else on.
- It holds the sound back by 16 samples (a third of a millisecond at 48 kHz),
  whatever the oversampling, and the split turns the phase as any crossover
  does. The undriven side of MIX is held back and turned the same, so a blend
  does not comb.

Aliasing, measured: a sine at full DRIVE into all three bands, and how far
under the note everything is that is neither the note nor a harmonic of it.

| Circuit | 1 kHz at 2 / 4 / 8 times | 5 kHz at 4 times |
|---|---|---|
| WARM | −76 / −75 / −75 dB | −59 dB |
| HARD | −52 / −63 / −66 dB | −53 dB |
| FUZZ | −47 / −61 / −69 dB | −38 dB |
| FOLD | −104 / −104 / −104 dB | −44 dB |

The draft's aim of −60 dB for a 5 kHz sine at full drive is met by none of
them at 4 times; at 1 kHz all four are under it. FUZZ at full is 70 dB of
gain into two stages, which is all but a square wave, the hardest thing there
is to keep clean. 8 times in the menu is there for high, hard-driven sounds.

## Later, not in the first version

- A fifth circuit: a rectifier, for the octave-up sound.
- An output for each band, and a return, to put other modules between the
  split and the sum.
- A feedback amount for each band in place of one for all.
- Polyphony at V/OCT.

## Open

1. **Every amount.** The four circuits' gains, how uneven they are, their
   filtering before and after, what STARVE and SAG do and how fast, the
   follower's times: all first values that pass their tests and have not been
   heard.
2. **The four circuits.** WARM, HARD, FUZZ and FOLD are a proposal, and so
   are their names. A tape or transformer saturation could take FOLD's place
   if single oscillators matter less than mixes.
3. **What ENV moves.** Drive, as built. It could move the bias or the supply
   instead, or be assignable as Blandan's second CV jack is.
4. **Controls for each band.** CIRCUIT, DRIVE, LEVEL and SOLO, as built. A
   TONE for each band would add three knobs.
5. **One supply or three.** One for all three bands, as built, so a loud kick
   in the low band sags the others too.
6. **Quiet sounds get louder as they are driven.** Loudness is held for a
   sound at 5 V. Whether a quieter one should be held too, which would take a
   measure of the level coming in, is a choice to make by ear.
7. **Artwork:** settled, the user's drawing is behind the panel. How strongly
   it shows (10%) and where it sits are still to judge by eye.

## Notes

- 2026-12-23: first draft, written from the user's four answers; then named
  Brecan by the user. Nothing built or listened to.
- 2026-12-23: first version built on the branch `brecan`: engine, tests,
  module, panel. Not listened to, not committed.
