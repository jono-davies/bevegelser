# Snæd: spec (first version built, not yet listened to)

A sample player and chopper for the Raskeld Modular plugin. The name is Old
English: a piece cut off, a slice. One sample is
loaded. A trigger plays a chosen stretch of it; the same stretch can be read
as grains instead, or as both at once. What makes it a Raskeld module: the
order the grains come in is random but repeats, their rate can be locked to a
clock or to a note, and the sample wears away where it is played.

A first version is built, tested and in the plugin; nobody has listened to it
yet. What the user asked for is under **Decided**; the rest was a proposal,
built as written except where **As built** says otherwise. Numbers marked
*(start)* are first values to tune by ear. What is unsettled is under
**Open**.

## Decided

On 2026-12-23, in the user's words:

> I'd like to introduce more samples into my tracks and I like modules like
> the Intellijel Multigrain for that. I'm envisaging something where I can
> load a single sample in and they chop it up, play it back etc. The
> Multigrain interface for that makes sense just with a single sample. Once a
> sample is loaded you can trigger it's playback, you have control over the
> length of the sample that gets played, the start position of the playback
> and like the multigrain you can make it granular (choppped up, options for
> order of grains, shape of grains etc. and a dry/wet mix).

So:

- **One sample,** loaded from a file.
- **A trigger plays it,** from a START, for a LENGTH.
- **It can be made granular:** chopped up, with a choice of the order the
  grains come in and of their shape.
- **A mix** between the plain playback and the grains.

The user then asked for this draft to be written from a set of three ideas put
to them the same day: random that repeats, grains in time or in tune, and a
sample that wears. Finding the hits in the sample comes with the first of
those. They are in the draft as proposals, not as settled design.

- **QUALITY, a filter, and eight selections** (2026-12-23, after the first
  version): "Lets do quality control, a filter and I'd like to be able to
  select up to 8 different cv addressable start/finish/length points to pick
  out different parts of the same sample. I'm envisaging 8 buttons and
  selecting one starts from the initialised values if it hasn't been used
  before or restores the selection made for that button (a bit like
  Multigrain)." How each was built is under **As built**; the choices made in
  building them are under **Open**.
- **A selection keeps the whole panel** (2026-12-23, after the first build of
  the selections kept only START and LENGTH): "change it so the pitch, filter
  etc. is also saved per selection".
- **MODE is the module's, not a key's** (2026-12-24). The user found "snaed
  was in shot mode but kept triggering even with no trigger inputs as if it
  was looping": SELECT was playing keys saved in LOOP while the panel showed
  the chosen key's SHOT. MODE was taken out of what a key keeps; this fix was
  my choice, not something the user asked for in those words.
- **The subtitle is Sample Mangler,** and the draft was to be built as it
  stood ("subtitle: Sample Mangler, build it", 2026-12-23).
- **The name is Snæd,** chosen by the user the same day. Where a file name or
  an identifier cannot take the æ it is written `Snaed`.

Multigrain is the reference for how the thing is worked, from what its maker
says it does. The design here, its names, its controls and how each is made
are this plugin's own; see **Notes**.

## What it rests on

| What is wanted | How it is met here |
|---|---|
| Samples in a track without a computer's worth of menus | One file, one screen that shows all of it, and every control on the panel |
| A chop that can be played, not just heard once | The random order of grains is a short pattern that loops; it changes only when NEW is pressed |
| Grains that belong to the music | Their rate can be free, a division of a clock, or a note at 1 V/oct, so a cloud is in time or sings in tune |
| Chopping a loop where its hits are | The hits are found when the file is loaded, and START and the grains can snap to them |
| A sound of its own | The sample wears where it is played: the parts hit most go dull and rough first |
| Plain playback that is exactly the file | With nothing turned up, what comes out is the sample, to the sample |

## Signal path

```
                  ┌─► the player: START, LENGTH, PITCH, the play mode ──────────┐
the sample ─► wear ┤                                                            ├─► MIX ─► FILTER ─► LEVEL ─► OUT L, R
                  └─► the grains: SIZE, RATE, SHAPE, TRAVEL, SCATTER, the pattern ┘

TRIG starts both. V/OCT moves the pitch of both. CLOCK is for RATE.
Whatever is read, by either, wears that part of the sample a little (WEAR).
QUALITY is how the sample is kept, so it comes before the wear, for both.
Which stretch is played, and with what setting of every knob and switch, is
one of eight selections, chosen by a key or by SELECT.
```

A stereo file stays stereo; a mono file goes to both outputs.

## The sample

- **Loading.** From the module's menu, or by dropping a file on the panel.
  WAV and AIFF, 8 to 32 bits and floating point, mono or stereo, at any
  sample rate. Up to 5 minutes *(start)*; a longer file is cut there and the
  screen says so.
- **Where it lives.** The patch remembers the file's path. A menu choice
  keeps a copy of the file with the patch, so the patch can be moved to
  another computer. If the file is not found the screen shows its name and
  the module is silent.
- **The file is never written to.** Wear, slices and everything else are kept
  beside it.
- **The screen.** A screen across the top of the panel, in the style of the
  note screen on Brecan, shows the whole waveform. The stretch that will be
  played is bright and the rest dim; the hits found are ticks along the top;
  a red line shows where the player is and short red marks where each grain
  is reading; wear shows as a shadow under the waveform. Dragging across the
  screen sets START and LENGTH.

## The stretch that is played

| Control | What it does |
|---|---|
| START | Where playback begins, anywhere in the sample. A CV jack |
| LENGTH | How much is played from there, from 10 ms to the whole sample *(start)*. A CV jack |
| SNAP | A switch: OFF, START and the end go anywhere; HITS, they go to the nearest hit found in the sample; GRID, to equal divisions of it (8, 16 or 32, chosen in the menu) |
| PITCH | Speed and pitch together, as on tape, ±2 octaves *(start)*, with the middle the sample as recorded |
| V/OCT | Added to PITCH, 1 V an octave. 0 V is the sample as recorded |
| REVERSE | A lit button, and a gate jack: plays the stretch backwards |

With SNAP on, a voltage at START's jack steps through the hits or divisions,
so a sequencer picks slices. A menu choice makes that one semitone a slice,
for playing slices from a keyboard.

**Finding the hits.** When a file is loaded it is listened to for sudden
rises in level, up to 64 of them *(start)*, with a SENSITIVITY in the menu.
The aim: in a drum loop, every hit a listener would count, within 5 ms
*(start)*.

## The player

The plain side of MIX. A trigger at TRIG plays the stretch.

| Mode | What a trigger does |
|---|---|
| SHOT | Plays the stretch once. Another trigger starts it again |
| GATE | Plays while the gate is high, and stops when it falls |
| LOOP | Plays the stretch round and round; PLAY starts and stops it by hand |

One button steps through the three, named in red under it as Brecan's
circuits are. A second button, PLAY, is the trigger by hand: in SHOT it
starts the stretch, in GATE it plays while held, in LOOP it starts the loop
and stops it. A trigger at TRIG while a loop runs starts it again from its
start. A loop follows START and LENGTH as they are turned.

Nothing clicks: a start is faded in over 0.5 ms *(start)*, and what was
playing is faded out over 2 ms *(start)* when the stretch ends, a new trigger
arrives, a gate falls or a loop joins. Two cases are left alone so that the
file comes out exactly: a start at the very start of the file is not faded,
and a loop over the whole file is not faded at its join, so a loop cut to
join still joins.

With PITCH in the middle, the file at Rack's sample rate, no wear and MIX
fully to the player, the output is the file to the sample.

## The grains

The other side of MIX: the same stretch, read as short overlapping pieces.

| Control | What it does |
|---|---|
| SIZE | How long each grain is, 5 ms to 2 s *(start)*. A CV jack |
| RATE | How often a grain starts. A CV jack. A button beside it chooses what RATE means: FREE, 0.5 to 200 grains a second *(start)*; CLOCK, a division or multiple of the clock, from one every 8 beats to 16 a beat; NOTE, the pitch at V/OCT, so the grains come at the note's own frequency and the cloud sounds that note |
| SHAPE | Where a grain is loudest: at its start (a pluck), in its middle (a swell and fall), or at its end (a swell that is cut off) |
| EDGE | How hard its edges are: from a soft bell to a box that clicks |
| TRAVEL | How fast the place the grains read from moves through the stretch, from twice the sample's speed backwards, through standing still, to twice forwards. This is separate from PITCH, so a sound can be slowed without falling in pitch, or frozen |
| SCATTER | How far each grain is thrown from that place. A CV jack |

In NOTE, V/OCT moves the note only: how often the grains come. What is
inside each grain stays at the pitch PITCH gives it, so the sample's own
colour stays put while the note moves (as a voice's vowel does). The RATE
knob moves the note by whole octaves, two either way; 0 V with the knob where
it starts is C4. Everywhere else V/OCT is added to PITCH, for the player and
the grains alike. A new module starts in FREE.

Up to 32 grains sound at once *(start)*; SIZE is cut short where more than
30 would. Where they overlap, the level is held (by the root of how many,
since scattered grains do not line up), so a thicker cloud is not simply
louder. The grains run while the player does: when the stretch has been
played, or the gate falls, no more come and those still sounding are faded
out over 20 ms *(start)*.

### The pattern: random that repeats

Everything about a grain that is left to chance is read from a pattern of
steps that loops, as Hearm's random loop does, so a chop that is liked stays.

| Control | What it does |
|---|---|
| STEPS | How long the pattern is, 2 to 32 grains, and at the top, never repeating |
| NEW | A button, and a trigger jack: a new pattern |
| SKIP | The chance a step is left out, for gaps |
| FLIP | The chance a grain plays backwards |
| SPREAD | How far left and right grains are thrown |

Each step holds where SCATTER throws the grain, whether SKIP leaves it out,
whether FLIP turns it round and where SPREAD puts it. The knobs set how much
of each is used; the pattern underneath does not change until NEW.

**Chopping is the same thing with long grains.** SIZE long, RATE in CLOCK at
four a beat, SNAP at HITS and SCATTER up: each grain is a whole hit of the
loop, thrown to another hit, in an order that repeats every STEPS. With
SCATTER at nothing it is the loop as it was.

## Wear

| Control | What it does |
|---|---|
| WEAR | How fast playing wears the sample. At nothing, no more wear is added; what is there stays. A CV jack |
| RESTORE | A button, and a trigger jack: the sample as it was loaded |

The sample is divided along its length into 1024 parts *(start)*, each with
its own wear. Whenever the player or a grain reads a part, that part wears a
little, by an amount WEAR sets. A worn part plays duller (its top rolled off,
down to about 1.5 kHz at the worst *(start)*), rougher (hiss and crackle), a
little unsteady in pitch, and at the worst it crumbles: short gaps. A loop
left running wears evenly; a chop that keeps hitting three slices wears those
three and leaves the rest clean.

To keep a state of wear that is liked, turn WEAR to nothing. The wear is
saved with the patch. The file is not changed.

## In and out

| Control | What it does |
|---|---|
| MIX | From the player to the grains, with a CV jack |
| LEVEL | The level out, from nothing to +6 dB |

Outputs are held within ±12 V.

Jacks: TRIG, V/OCT, CLOCK, REVERSE, SELECT; CV for START, LENGTH, SIZE, RATE,
SCATTER, WEAR, QUALITY, FILTER and MIX; NEW and RESTORE as triggers; OUT L and R; and two
outputs for patching: END, a trigger when the stretch finishes, and GRAIN, a
trigger as each grain starts.

## Panel

36 HP (30 until QUALITY, the filter and the selections were added). The
screen across the top, with the eight keys in a row under it. Under them,
from the left: the stretch
(START, LENGTH, SNAP, PITCH, REVERSE and the play mode); the grains (SIZE,
RATE and its button, SHAPE, EDGE, TRAVEL, SCATTER); the pattern (STEPS, NEW,
SKIP, FLIP, SPREAD); wear (WEAR, RESTORE, QUALITY); then FILTER and RES,
MIX and LEVEL. A row of CV
jacks under the knobs they move, as on Brecan, and the outputs on a bone
plate. House style throughout: black, bone and ash, red for what moves. The
user's print of two ears of corn is behind it.

## Engine and tests

The sound is made in `src/` in a folder of its own with no Rack code, as for
the other modules, and unit-tested there. Reading files is part of that
folder and is the plugin's own code. Files are read away from the audio
thread and handed over whole, as Bevegelser hands over a song.

To be shown by test:

- **Exact:** with nothing turned up, the output is the file to the sample.
- **Pitch:** 1 V an octave within a cent across ±2 octaves; a file at another
  sample rate plays at its own pitch.
- **Clean when pitched up:** a sine raised two octaves leaves nothing that is
  not the sine above −60 dB *(start)*.
- **Triggers:** playback starts on the sample the trigger arrives; no start,
  stop or retrigger clicks; each mode does what it says.
- **Grains:** in NOTE the cloud's pitch is within a cent of the note; in
  CLOCK the grains fall on the divisions; overlapping grains hold their
  level; TRAVEL at half speed doubles the length and leaves the pitch alone.
- **The pattern:** it repeats exactly after STEPS; NEW changes it; the same
  seed gives the same sound.
- **Hits:** every hit in a made-up drum loop is found within 5 ms, and
  nothing is found in a steady tone.
- **Wear:** it gathers only where the sample was read; WEAR at nothing adds
  none; RESTORE clears it; a worn part measures duller than a fresh one.
- **Files:** every kind of WAV and AIFF listed is read right; a broken,
  empty or enormous file is refused without harm.
- Nothing fed in breaks it, and what it costs with 32 grains sounding.

And an in-Rack self-test of the jacks, the menu, loading and saving, as for
the others.

Already in the plugin and worth starting from: Hearm's random loop and its
SKIP, Endebyrdnes's clock divider and multiplier, Resonans's pitch tracking,
Blandan's wear (its tape dulling, hiss and dropouts), Brecan's screen,
Bevegelser's display and its hand-over between threads.

## As built

Built on 2026-12-23: the engine in `src/sampler/` (`SampleFile` reads files
and finds hits, `Snaed` plays), the module in `src/Snaed.cpp`, the panel's
shapes in `res/Snaed.svg`.

**Reading the sample.** Between frames it is read with a windowed sinc, 16
points for the player and 12 for each grain. Read faster than it was
recorded, the top that would fold over is taken off first, up to 8 times the
speed. Measured in the tests: a sine raised two octaves, a fifth, or dropped
one or two octaves comes out within 0.1 dB with everything that is not the
sine below -60 dB; a 15 kHz sine raised two octaves, which would fold, is
below -50 dB.

**Exact.** With PITCH in the middle, a file at Rack's sample rate, no wear
and MIX on the player, the output is the file to the sample (times 5 V),
forwards, backwards and looped, from the sample the trigger arrives on. Once
the player has been through a worn part its place is no longer on whole
frames, and it is then exact to the reading above, not to the bit.

**Pitch.** 1 V/oct within a cent over ±2 octaves; files at 22.05, 44.1 and
96 kHz play at their own pitch and length in a 48 kHz patch.

**Hits.** The level is taken every 1.5 ms and compared with the 12 ms before
it; a rise of 12, 8 or 5 dB (the menu's three choices) that is the sharpest
for 30 ms either way is a hit, walked back to where the rise begins. No two
are nearer than 45 ms, none is within 20 ms of either end, and the sharpest
64 are kept. In the tests every hit of a made-up drum loop is found within
5 ms, at 44.1 and 48 kHz, with none made up; a steady tone, a steady hiss, a
slow swell and silence have none.

**The pattern.** A number from which each step's four chances are worked out;
it is saved with the patch. A trigger starts it from its first step.

**The clock.** In CLOCK the choices are one grain in 8, 4 or 2 beats, and 1,
2, 3, 4, 6, 8, 12 or 16 to the beat. A beat is cut into equal parts to the
sample. A grain comes with the trigger; a beat arriving with the trigger is
that same grain, not another. When the clock stops, the grains stop at the
end of the beat.

**Wear.** At full WEAR, eight passes over a part wear it out; half way, 64
*(start)*. A worn-out part is dulled to 1.5 kHz at 12 dB an octave, a
quarter of its level is noise, its speed strays by up to 1.5%, it hisses at
-50 dB and crackles about 40 times a second, and from 60% worn it has gaps:
the sample is divided into pieces 8 ms long, and which of them fall out, and
at what wear, is fixed when the sample is loaded and saved with the patch, so
the gaps stay where they are. Wear is saved as one byte for each of the 1024
parts. What is not heard does not wear: the player under MIX turned to the
grains, or the grains under MIX turned to the player.

**Files.** WAV: 8, 16, 24 and 32 bits, 32- and 64-bit floating point, with
the short or the longer header. AIFF: 8 to 32 bits. AIFF-C: uncompressed
either way round, and 32- and 64-bit floating point. Of more than two
channels the first two are used. Compressed files are refused with a reason,
as is anything over 1 GB; a file longer than 5 minutes is cut there. In the
tests 4000 damaged files are each refused or read as sound. A file that is
refused leaves the one already loaded where it was. A patch whose file has
gone says so on the screen and is silent.

**The eight selections.** Each key under the screen keeps a setting of the
whole panel but MODE: 22 knobs and switches (START, LENGTH, PITCH, SNAP,
REVERSE; SIZE, RATE, SCATTER, SHAPE, EDGE, TRAVEL and what RATE is; STEPS,
SKIP, FLIP, SPREAD; WEAR, QUALITY, FILTER, RES; MIX and LEVEL). Pressing a
key makes its selection the chosen one: the panel goes to what was last set
under it, which for a key not used before is the panel as a new module has
it (the whole sample, plain, clean, no filter). Turning anything, or dragging
on the screen, sets the chosen one. With nothing in SELECT the chosen one is
the one that plays. With a cable in
SELECT its voltage says which plays: 0 V the first, and each 1.25 V the next
(so 10 V covers the eight; under 0 V is the first, 8.75 V and over the
eighth), moving on only when the voltage is a tenth of a step past an edge.
The keys then still choose which one the panel sets, so one can be changed
while a sequence runs through all of them; the panel, with its lettering
under MODE, SNAP and RATE and the light in REVERSE, shows the chosen one,
and the screen and the keys' numbers show the one that plays. Every CV is
added to whichever plays. As with the knobs, SHOT and GATE take the selection
at the trigger and a loop follows it at once. A key's number is red while its
selection plays and pale once something has been set under it; its edge is
pale while it is the chosen one. On the screen each used selection has its
number where it begins, and the ones not playing a faint line there and a
corner where they end. A key counts as used once any of its 22 is off where
a new module has it. What is not kept under a key, and so is the same for all
eight: MODE (what a trigger does is what the panel says, whichever plays),
the sample and its wear, the pattern (NEW), and the menu's choices.
The selections are saved with the patch; the menu copies the chosen one to
another key, and clears all eight. Loading another sample leaves them where
they are. A patch saved when a key kept only START and LENGTH loads with the
rest of its panel under every key, so it sounds as it did.

**QUALITY.** At the top the sample is read as before. Below that it is kept
as an old sampler would keep it: at fewer frames a second, each held until
the next with no smoothing between, and in fewer bits. From just under the
top to the bottom: 48 kHz and 14 bits; 24 kHz and 12 bits at 0.8; 6 kHz and
8 bits at 0.4; 1.5 kHz and 4 bits *(start)*. The rate is in hertz, so a file
at any rate sounds the same. Each of the machine's frames is the mean of the
sample's frames it covers. The steps belong to the sample and not to what
comes out, which is what gives old samplers their sound when played low:
an octave down, each step lasts twice as long and its grit comes down with
the note. Over the top twentieth of the knob the clean reading fades into the
machine's, so there is no jump. It is applied where the sample is read, for
the player and the grains alike, before the wear. Its CV is added to the
knob, 10 V the whole of it. It does not stretch time; TRAVEL does that.
Measured: at 0.4 a 440 Hz note is held for 8 samples at a time in 256
levels, with the note still at its level within 0.1 V in 2.5; an octave down,
16 samples; backwards, the same frames in the other order.

**The filter.** After the mix (and so after the hiss and crackle of wear),
before LEVEL. FILTER in the middle is none, and the sound is not touched: to
the left a low-pass closing from 20 kHz to 30 Hz, to the right a high-pass
opening from 20 Hz to 8 kHz *(start)*, each 12 dB an octave. RES is how sharp
the corner is, from flat to a Q of 12 *(start)*. For a little way either side
of the middle there is none, and it then fades in. Its CV is 5 V for all the
way to one side. Measured: a low-pass at 1 kHz leaves 100 Hz alone, has 1 kHz
3 dB down and 8 kHz 38 dB down; a high-pass at 1 kHz has 100 Hz 40 dB down;
RES at full lifts the corner 21.6 dB. At full RES a loud sound at the corner
reaches the ±12 V ceiling and is clipped there.

**Cost,** stereo at 48 kHz on the machine it was built on: the player alone
0.1% of one core; 28 grains at once 2.4%; the same two octaves up 5.7%; the
same with the player, worn, 2.9%; 28 grains with QUALITY half way down and
the filter on, 1.1% (the machine's reading is cheaper than the clean one).

**Tested.** `make -C test snaed`: 280 checks. In Rack, by the module's own
self-test: 104 checks, of loading, each jack and button, the three modes,
SNAP, the eight selections (every knob and switch kept, given back, copied,
saved and loaded, and heard through SELECT), QUALITY and the filter and their
jacks, the menu's choices, saving and loading with the wear and the
selections, a missing file, and another file loaded while one plays.

**Not tested by anyone or anything:** clicking the keys with the mouse (the
self-test presses them as Rack's own buttons are pressed, by their values);
dragging on the screen; dropping a file
on the panel; the menu's file chooser; and the making of the copy kept with
the patch, which happens when the patch is saved from Rack's File menu (not
on its autosave). That a copy already there is loaded when the file itself
has moved was checked in Rack. The screen has been seen only as the module
browser draws it, with a made-up sound; a patch with a real file and saved
wear was opened and ran, but was not looked at.

## Later, not in the first version

- Polyphony: a voice for each channel at V/OCT and TRIG.
- Recording: sampling what comes in at an input, in place of a file.
- Old-machine time-stretch (QUALITY as built does the old machines' rate,
  bits and stepped pitch, not their stretch).
- Two scenes of every knob and a fader between them, as Blandan has scenes.
- More than one sample, chosen by voltage.
- FLAC and MP3.

## Open

1. **A subtitle:** settled, Sample Mangler.
2. **When the grains stop:** built as proposed, with the player. Whether that
   is right is for the ear: with TRAVEL slow, SHOT plays only the first part
   of the stretch as grains, and LOOP or GATE is needed for more.
3. **How many knobs.** Sixteen as drafted. EDGE, FLIP and SPREAD are the
   first to go if that is too many; TRAVEL and SCATTER are the last.
4. **Whether the player needs an envelope.** As drafted it has only short
   fades. An ATTACK and a DECAY would add two knobs.
5. **What worn sounds like.** Dull, rough, unsteady and crumbling, as
   drafted, which is tape. It could instead be digital: bits lost and memory
   failing.
6. **Whether wear should also come with time,** not only with playing, so a
   sample left alone in a patch for an hour has aged.
7. **How SNAP treats LENGTH.** As drafted the end snaps as START does. It
   could instead be counted in slices.
8. **File kinds.** WAV and AIFF with the plugin's own reader, as drafted.
   FLAC and MP3 would need either much more code or someone else's.
10. **Choices made in building the selections,** each easy to change:
    SELECT's voltage replaces the keys for what plays (it could add to the
    chosen key instead); 1.25 V a selection (it could be 1 V, or a semitone);
    loading another sample keeps the selections (it could clear them). "Pitch,
    filter etc." was taken to mean every knob and switch but MODE, LEVEL and
    WEAR among them (some could be shared by all eight instead; SNAP and what
    RATE is are still a key's own, and the panel shows only the chosen key's); a key not used
    before starts from a new module's panel, not from a copy of the one left
    (the menu's copy is there for that, and is an addition nobody asked for).
11. **Choices made in QUALITY and the filter:** QUALITY's CV adds, so a
    voltage makes it cleaner (to crush on a hit, turn the knob up and send a
    negative voltage, or it could be turned over); the filter is one knob
    with a low-pass one way and a high-pass the other (it could be a corner
    knob with a choice of kind); 12 dB an octave; RES has no CV.
12. **The panel is 6 HP wider,** at 36, with a gap under QUALITY.
13. **Nobody has listened to it.** Every amount is a first value, the wear's
   most of all. And the things under "Not tested" above want trying by hand.

## Notes

- 2026-12-23: first draft, written from the user's description and the three
  ideas they asked it to be drafted from; then named Snæd by the user.
  Nothing built or listened to.
- Multigrain is another maker's module. What is taken from it is only what
  its maker's public description says it does: a sample, a window on it,
  grains with a rate, a size and a shape. The design here, its names, its
  knobs and how each is made are this plugin's own, and nothing of
  Multigrain's panel, names or code is used.
- House style as on the other modules: black panel, the logo, the same
  lettering, knobs and jacks.
- 2026-12-23, later: subtitle chosen and the first version built.
- 2026-12-23, later still: the user's print of two ears of corn is behind the
  panel (`res/snaed-corn.png`), from under the keys to just above
  the rule over the row of ins and outs (it reached the foot until
  2026-12-24, when the user asked for it to "sit above the line"), at a tenth
  of its strength (`PRINT_STRENGTH` in `src/Snaed.cpp`).
