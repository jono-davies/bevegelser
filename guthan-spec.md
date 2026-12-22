# Guthan: voice module spec (as built, first version)

A polyphonic synth voice for the Raskeld Modular plugin, built from the patch
`new-voice-idea.vcv`. A master oscillator hard-syncs a wavetable oscillator;
both, plus noise, go through a low-pass filter and a pinged low-pass gate.
Three internal LFOs animate the sound.

Numbers marked *(start)* are starting values to tune by ear. The engine is in
`src/voice`, the module in `src/Guthan.cpp`, its tests in `test/test_guthan.cpp`.

## Signal path

```
V/OCT ─► quantiser ─► + TUNE ─► MASTER osc ──sine──► sync ─┐
                                    │                      ▼
                                    │      fixed / ratio ► WAVETABLE osc ─► 100% ─┐
                                    └──saw ────────────────────────────────► 76% ─┤
                                                   NOISE (colour, level) ───────┤
                                                                                  ▼
                                              FILTER (low-pass, driven) ─► LOW-PASS GATE ─► OUT
TRIG ──► pings the gate
CLOCK ─► LFO tempo, when SYNC is on
LFO 1 ─► wavetable position     LFO 2 ─► filter cutoff     LFO 3 ─► filter drive
```

## Panel

### Knobs with a CV input

| Knob | Does | Default (the patch) | CV *(start)* |
|---|---|---|---|
| TUNE | Master oscillator pitch, ±3 octaves around C4 | G1, about 49 Hz | 1 V/oct, added after the quantiser. See OPEN 1 |
| POSITION | Where in the wavetable (sine, triangle, saw, square) | 0.59 | 10 V sweeps the whole table |
| CUTOFF | Filter cutoff, 20 Hz to 20 kHz | about 450 Hz | 1 V per octave |
| RESONANCE | Filter resonance | 28% | 10 V = full range |
| DRIVE | How hard the filter is driven | near zero | 10 V = full drive |
| ATTACK | How quickly the gate opens after a trigger, 1 ms to 1 s | 3 ms | 10 V = full range |
| DECAY | How long the gate rings after a ping: its fast part runs from 5 ms to 1.3 s | 0.36 (about 37 ms, then a slower tail) | 10 V = full range |

CV is added to the knob's position, with no attenuators on the panel.

### Other controls

| Control | Type | Choices | Default |
|---|---|---|---|
| SCALE | stepped knob | Off (unquantised), Chromatic, Major, Natural minor, Harmonic minor, Dorian, Phrygian, Major pentatonic, Minor pentatonic | Natural minor |
| ROOT | stepped knob | C to B | C |
| WT MODE | 2-way switch | Fixed, Ratio | Fixed |
| WT PITCH | knob, no CV | Fixed: C1 to C6. Ratio: 1× to 8× the master *(start)* | C3 |
| NOISE | knob, no CV | How much noise is mixed in, 0 to 100% | 68% |
| COLOUR | stepped knob | White, Pink, Red, Violet, Blue, Gray, Black (Black is the patch's: evenly spread random values, a harsh hiss) | Black |
| WAVE LFO, CUT LFO, DRIVE LFO | three stepped knobs | Off, Slow, Medium, Fast | Medium |
| SYNC | 2-way switch | Free, Clock | Free |

### Jacks

Inputs: V/OCT, TRIG, CLOCK and the seven CV inputs above. POS, CUT and DRIVE
are the three LFO destinations, so with an LFO switched off an outside source can
take its place, or add to it when it is on. Outputs: OUT L
and R, at full level (no volume control).

Eighteen controls and thirteen jacks, 18 HP. Small lights show the three LFOs
and the gate. The stepped controls show their setting in words underneath.

## Fixed inside the module

- Levels into the filter: wavetable 100%, master saw 76%. (Noise has its own knob.)
- LFO destinations, shapes and depths: LFO 1 sine to wavetable position
  (0.48), LFO 2 triangle to cutoff (19%), LFO 3 sine to drive (52%). All
  one-directional (they add to the knob, never subtract). Each can be
  switched off.
- Wavetable: the Basic table, built in; no loading.
- Filter is low-pass only. TRIG only pings the gate; it never sets tempo.
- Gate: the patch's 4ms LPG had Level at 1.0 and Color at 0.56. Guthan's gate
  has a fixed colour to match: mostly a low-pass that closes as it falls, with
  a little unfiltered sound when wide open.

## Behaviour

### Pitch

V/OCT is quantised first (or passed straight through with SCALE off), 1 V/oct
with C at 0 V; ROOT moves the scale. TUNE and its CV are then added, so they
are not quantised.

### Wavetable oscillator

Always hard-synced to the master.

- **Fixed:** WT PITCH sets its pitch and V/OCT does not move it. Playing
  different notes changes the timbre.
- **Ratio:** WT PITCH sets how many times the master's pitch it runs at,
  continuously. The timbre stays the same across the keyboard, and turning the
  knob is the classic sync sweep.

### LFOs *(start)*

| | Free: Slow / Medium / Fast | Clock: Slow / Medium / Fast (cycles per clock pulse) |
|---|---|---|
| LFO 1, wavetable position | 0.05 Hz / 0.3 Hz / 2 Hz | 1 per 16 / 1 per 4 / 1 |
| LFO 2, filter cutoff | 0.2 Hz / 1.5 Hz / 6 Hz | 1 per 4 / 1 / 3 |
| LFO 3, filter drive | 0.13 Hz / 1.1 Hz / 5 Hz | 1 per 3 / 1 / 4 |

Free rates are deliberately unrelated so the three drift against each other.
With SYNC on Clock and nothing in CLOCK, the free rates are used.

### Gate

A trigger lifts the gate over the ATTACK time; it then falls, fast at first and more
slowly in the tail, and its low-pass closes from about 15 kHz to 140 Hz as it
does. With nothing plugged into TRIG the gate stands open and the voice
drones, which is useful for setting up a sound; with a cable in TRIG it is
silent until triggered.

### Stereo

OUT L alone (or R alone) carries the mono voice. With both plugged in the
voice plays in stereo, and SPREAD (0 to 100%, default 50%) sets how wide. At
zero both sides are exactly the mono sound. As it rises:

- the wavetable oscillator leans left and the master's saw leans right (up to
  about 70% of the way at full spread);
- each side reads the wavetable at a slightly different position (0.06 either
  way at full), so the two sides differ a little in timbre;
- the noise becomes independent in each ear;
- the filter sits a little lower on the left and higher on the right (0.15
  octave either way at full), each side with its own filter and gate tone;
- with several voices, they fan out across the field, the first voice to the
  left and the last to the right.

These amounts are *(start)* values. The gate's envelope is shared by both sides.

### Polyphony

Up to 16 voices, set by the number of channels at V/OCT; OUT L and R each
carry one channel per voice. TRIG and the CV inputs are per voice when polyphonic, and a
single-channel cable is shared by all voices. The LFOs and CLOCK are shared:
one set for the whole module.

## Settled while building

- TUNE CV is 1 V/oct, added after the quantiser, so it is not quantised.
- Each voice has its own noise source.
- Gray noise is an approximation of an equal-loudness curve, not a standard one.

## Notes

- The patch's port and knob meanings were checked against the published
  source of Fundamental and of the 4ms modules. Only facts were taken (which
  knob is which, ranges, levels); Guthan's sound engine is written fresh.
- House style as on Bevegelser: black panel, the logo, the same lettering,
  knobs and jacks.
