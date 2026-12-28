# Blandan: spec (as built, first version)

A large mixer for the Raskeld Modular plugin: twenty-four strips in one place,
each stereo or mono as it is patched, on a desk that is in a condition. Every
strip has its own knobs for how it is worn (wandering levels, tape wobble,
heat, dirt), and one knob ages the whole desk. The name is Old English: to
blend, to mix.

This describes what is built. Numbers marked *(start)* are first values that
have not been tuned by ear. What was chosen along the way is under
**Decided**; what is still to settle is under **Open**.

## Decided

All on 2026-12-23.

- **One wide module,** with every strip in it and no expanders.
- **Faders for LEVEL.**
- **More stereo strips than mono.** Built as every strip stereo, each serving
  as a mono strip when only one of its inputs is used; see **Open**.
- **Nothing polyphonic:** no polyphonic CV inputs, no polyphonic direct
  outputs, no spilling of a cable across strips.
- **A knob for each effect on every strip:** DRIFT, WOW, HEAT and DIRT, in
  place of one WEAR knob.
- **Voltage control for every strip:** a CV jack for the level on each.
- **Twenty-four strips,** first 84 HP with the desk section; widened to 112 HP
  when the user asked for more room between things.
- **A line between every strip,** the house knobs in place of small ones, and
  a fader that stands out from the black: of three caps shown, the user chose
  bone with a red line.
- **A SOLO button on every strip,** beside the fader.
- **LOW CUT and HIGH CUT on every strip.**
- **A second CV jack on every strip, assignable** in the jack's own menu.
- **Scenes are in the first version.**
- **Its subtitle is "Ultrawide Mix Degrader",** written beside the name on the
  panel.
- **The name is Blandan.**

## What is already there

From a quick look at the VCV Library on 2026-12-23, not a full survey:

| Mixer | Channels | Of note |
|---|---|---|
| MindMeld MixMaster | 16 stereo tracks, 4 groups | 4 aux buses with its AuxSpander |
| NYSTHI 16mix | 16 stereo | First input takes a polyphonic cable |
| Hora StereoMixer 16 | 16 | 2 loops |
| Strum MentalMixer | 12 stereo | 2 aux |
| GPaudio Chained Mixer | Up to 16 channel modules in a chain | Built from separate modules |
| VCV Console | 8 | 3 sends, soft saturation at the output |
| Ormer Modular Harbour | 4 stereo, 24 HP | Each channel's volume and pan can wander; tape on the master bus |

So sixteen is the most found in one mixer, and it is common. The gap is past
sixteen, and in character: nothing found puts tape or wear on each channel
separately.

## Signal path

```
strip:  IN ─► LOW CUT, HIGH CUT ─► WOW (tape) ─► HEAT ─► DIRT ─┬─► (+) ─► LEVEL × VCA × DRIFT ─► MUTE, SOLO ─► PAN × DRIFT ─┬─► the mix
                                                              │    ▲                                                     └─► SEND A, SEND B
                                             BLEED: its top ──┘    └── the top of the strips either side
desk:   the mix + returns ─► DUCK ─► SAG ─► OVERLOAD ─► MASTER ─► OUT L, OUT R
```

## Panel

112 HP, 1680 pixels at Rack's normal zoom. From the left: the names of the
rows, the twenty-four strips, the names again, then the desk section. The
strips are 4 HP (60 pixels) wide and all alike, with a line between each and a
stronger one every four. In a strip things sit two abreast.

The background is drawn in code (`BlandanPanel`), not kept as an SVG. Rack
holds an SVG panel as one image at the size shown, and at this width that image
passes the largest the graphics card will make (16384 pixels) at about 490%
zoom on a screen of double density, where the background vanished.

### A strip, top to bottom

| Row | What is there |
|---|---|
| 1 | IN L and IN R. With one cable, in either jack, the strip is a mono one |
| 2 | VCA and CV. VCA is CV for the level, 0 to 10 V, read every sample with no smoothing, so that an envelope keeps its edge; empty, the fader alone. CV is a second input, pointed at one other control of the strip: what it is pointed at is written under it, in red when a cable is in it |
| 3 | LOW CUT and HIGH CUT |
| 4 | DRIFT and WOW |
| 5 | HEAT and DIRT |
| 6 | SEND A and SEND B |
| 7 | On the left LEVEL, a fader 110 pixels tall with marks beside its slot at +6, 0, -6, -12, -24 and -48 dB, and a bone cap whose line across it is lit red by what is passing it. On the right, top to bottom, PAN (balance, when both inputs are in use), MUTE and SOLO |

The knobs are the small round black ones the other modules use.

**The fader** goes from nothing to +6 dB, with 0 dB three quarters of the way
up, where it starts *(start)*. It shows and takes decibels when typed into.

**Pan.** A mono strip is placed at constant power, at full size on both sides
in the middle and 3 dB up hard over. A stereo strip is balanced: one side is
turned down and the other left alone.

**The second CV jack.** Right-click it to point it at PAN (as it starts),
SEND A, SEND B, LOW CUT, HIGH CUT, DRIFT, WOW, HEAT or DIRT. Its voltage is
added to that knob: 10 V is the whole of the knob's travel, so ±5 V takes PAN
from one side to the other.

**LOW CUT and HIGH CUT.** A high-pass from 20 Hz up to 1 kHz and a low-pass
from 20 kHz down to 1 kHz, each 12 dB an octave, each off with its knob fully
down. They come before the wear, so the tape's hiss is not cut with the top of
the sound.

**SOLO.** With any strip soloed, every strip that is not is silent, in the mix
and in the sends. Several can be soloed at once.

Mutes, solos, faders, pans and sends take 5 ms to get where they are sent, so
nothing clicks; having got there they are exactly there.

### The desk section

| Group | Controls |
|---|---|
| Condition | WEAR with a CV input, BLEED, SAG with its meter (see below) |
| Sends | SEND A and SEND B, left and right, as outputs; RETURN A and RETURN B, left and right (left alone goes to both sides), each with a LEVEL and a CV jack for it: a VCA over the knob, 0 V shut and 10 V all the knob gives, read every sample |
| Scenes | SCENE (1 to 8, its number shown in red), STORE, GLIDE, and a CV input |
| Master | DUCK, OVERLOAD, MASTER (a fader) with a CV jack for it (a VCA over the fader, as the returns have: 0 V shut, 10 V all the fader gives, read every sample; added 2026-12-28 at the user's asking), meters for left and right, OUT L and R |

The module's menu has what DUCK follows, and whether each send is taken
before or after the fader.

A linoprint by the user, a line of hills, lies behind all twenty-four strips,
pale and very faint (`res/blandan-hills.png`, added 2026-12-23).

## The desk's condition

This is the twist. Each strip has four knobs for how that channel is worn.
The desk has one knob, WEAR, that turns all of them down together, and two
faults of its own. With a strip's four knobs at nothing, or the desk's WEAR at
nothing, that channel is clean: what goes in comes out, at the level and place
set, and nothing else. That is tested to the sample.

Every channel wears in its own way. Each has its own slow random motion and
its own tape transport, so two worn channels never move together.

On each strip:

| Knob | What it does to that channel |
|---|---|
| DRIFT | Its level and its place wander, slowly and at random: somewhere new to head for every one to four seconds, and never a corner turned. At full, up to 3 dB either way and a fifth of the way across *(start)* |
| WOW | Its pitch wobbles as tape does: a slow wow (0.5 to 2 Hz, each strip its own) and a faster flutter (6 to 12 Hz), together 25 cents either way at full *(start)* |
| HEAT | Tape pushed hard: 5 V stays 5 V however hot, and everything under it is pushed up towards it (a quiet sound by up to 9.5 dB). It loses some of its top, and hisses a little, even with nothing on it |
| DIRT | Scratchy controls: when its fader, pan, sends or VCA are moved, by hand or by voltage, the wiper loses its track for a moment, the more often the further they are moved. And bad contacts: now and then it is gone for between 5 and 80 ms, whatever is done (at full, about 4% of the time) *(start)* |

On the desk:

| Knob | What it does |
|---|---|
| WEAR | How much of every strip's wear is let through: at full, what the strips' knobs say; at nothing, a clean desk. With a CV input, so one voltage ages the whole desk or cleans it |
| BLEED | The top of each strip's sound leaks into the strips either side, ahead of their faders. So a muted strip is not quite silent: at full it is 21 dB down through its two neighbours, and gone if their faders are down *(start)* |
| SAG | The desk's supply gives way under a loud mix: the mix starts whole, dips over a thirtieth of a second, and comes back over about half a second when it is quiet again. At full, two strips at 5 V dip to about half. A meter shows it *(start)* |

DIRT's bad contacts and SAG are Hearm's DROPOUT and SAG faults, moved to a
mixer. BLEED and the scratchy controls are new.

One consequence to know about: tape needs a short delay. When any strip's
WOW is above nothing, every channel is held back by the same 6 ms, so that
they stay in step with each other; a strip with no WOW of its own comes out
untouched, 6 ms late. With every WOW at nothing there is no delay. Going from
one state to the other is a fade of a fiftieth of a second.

## The rest

### Scenes

A scene is the whole mix: every strip's level, pan, sends, mute, cuts and its
four wear knobs. Solo is not part of a scene, nor is where a CV jack is
pointed. Eight are kept, and saved with the patch.

STORE writes the desk as it stands to the scene SCENE is at. Turning SCENE, or
a voltage at its jack (1 V a scene), moves the desk to the mix there: the
faders and knobs themselves move, every one together, and arrive when GLIDE
says (at once, up to ten seconds). Mutes change half way. A voltage between
two scenes gives the mix between them, so one ramp from a Bevegelser lane
fades one mix into another, and a voltage that keeps moving is followed a
little behind. Once the desk has arrived it is the player's again: a control
moved by hand stays where it is put until SCENE next moves.

### Duck and overload

DUCK dips everything else under the strip chosen in the menu, as Hearm's mix
ducks under its kick: at full, the rest is gone while that strip is at 5 V,
and is back within a fraction of a second. The strip itself is not ducked.
OVERLOAD is Hearm's: the mix driven into a soft limit that never passes 10 V.

### Sends

Two, each stereo, and placed as the strip is. After the fader as they start;
before it by the menu, for each send. A send before the fader is still
silenced by MUTE and SOLO.

### What comes out

With no SAG, DUCK or OVERLOAD the mix is the sum of the strips and returns,
and nothing else is done to it but a hard stop at 12 V either way.

A polyphonic cable plugged into any input is summed to one signal, as Rack
asks of every mono input. Nothing else about the mixer is polyphonic.

## Engine and tests

The mixer itself is in `src/mixer/`, with no Rack code, and is tested in
`test/test_blandan.cpp` (117 checks):

- The laws: the fader, the pan, the cuts' ranges, HEAT's shape, OVERLOAD.
- Clean, at three sample rates: one cable comes out of both sides to the
  sample from the first sample; a stereo strip; twenty-four strips at once,
  each at its own level and place; the VCA jack sample by sample.
- No clicks: the largest step when a strip is muted, a fader, pan or the
  master is thrown, and that each arrives exactly.
- Solo, mute, sends before and after the fader, returns.
- The cuts: 3 dB down where the knob says, 24 dB two octaves on, nothing
  further away; brought in while sound is passing.
- DRIFT stays in its range over two minutes and uses it; two strips do not
  move together; the level in the mix is where the drift says.
- WOW's depth in cents, measured from a steady note, at full and at half;
  every channel held back alike, and on time again when the tape stops.
- HEAT's ceiling, fullness, hiss and loss of top; DIRT's cut-outs with nothing
  moved, and its scratches with a fader moved.
- BLEED's level through two neighbours and through one; SAG's dip and
  recovery; DUCK; OVERLOAD.
- Scenes: stored and read back exactly; half way is half way; the glide's
  time; mutes at half way; a control moved by hand left alone.
- The same seed wears the same way; reset starts over exactly.
- With every control past its ends and anything coming in, numbers under the
  ceiling.
- Cost: twenty-four stereo strips took about 1% of one core clean, and 3% with
  every wear and fault on, on the machine they were built on.

And an in-Rack self-test of the jacks, the menus, the scenes moving the
controls, and saving and loading (45 checks), as for the other modules.

## Later, not in the first version

- An expander for more strips, if twenty-four are not enough.
- A direct output for each strip.
- Groups, as on MixMaster.
- A cue or headphone bus.

## Open

1. **Every strip stereo.** With a CV jack wanted on every strip, a mono strip
   would differ from a stereo one only by lacking IN R, and save nothing. So
   all twenty-four are alike. Some could instead be mono only, with something
   else where IN R is.
2. **How far the wear goes.** Every amount above marked *(start)* is a first
   value. Whether each knob at full should be subtle and usable on
   everything, or able to wreck a channel, is to settle by ear.
3. **A linoprint for the panel:** settled, the user's print of hills is behind
   the strips. How strongly it shows (11%) is still to judge by eye.
4. **How the rows are named.** Once at each end of the strips, twelve strips
   from the middle. The names could be repeated between the groups.
5. **Scenes and the CV jacks.** A scene moves the knobs; a voltage at a
   strip's CV jack is added on top of wherever the knob is.

## Notes

- Harbour is another maker's module, and paid. What is taken from it is only
  what its public description says it does: channels that wander, and tape.
  The design here, its names, its knobs and how each is made are this
  plugin's own, and nothing of Harbour's panel, names or code is used.
- House style as on the other modules: black panel, the logo, the same
  lettering, knobs and jacks.
