# Stede: spec

A module for the Raskeld Modular plugin that puts a sound in a real place:
the sheds, ships, rooms and shelter of Chatham Historic Dockyard, as they
were measured by the Sonic Palimpsest project. The places are built in. It
is a convolution reverb, and what is its own is what it does with the
places: it moves between them by voltage, puts one inside another, and lets
them fall into ruin.

What the user asked for is under **Decided**. Everything else was a proposal
of mine. It is built: **As built** says what the module is where it differs
from the draft below it, and what was measured; **My choices** lists what I
settled without being asked. What is unsettled is under **Open**. It was
checked by numbers, not by ear.

## Decided

On 2026-12-26, in the user's words:

> I'd like to look at a reverb module, I've found this free source of IRs
> from historic buildings, can you look at the possibility of making a
> module that uses these?
> https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/

I read the page and said it was possible, and put five ideas for what would
make it the plugin's own (rooms switched by CV; a room inside a room; RUIN;
SIZE, DECAY and REVERSE; sag). Asked whether I should fetch the files, the
user said "Download it"; I measured them and sent an audition of six rooms.
Then, asked whether to draft the spec: "Draft it".

So: a reverb that uses these responses is wanted, and a draft. Which of my
ideas are in has not been said; this draft has all five, and says under
**Open** which could wait.

Then, shown the draft with its open questions, and told that unless told
otherwise I would ship all 44 at 24 bits, binaural included, with WITHIN and
RUIN in: "Build as Stede". So the name is Stede, and it is built as drafted
with those defaults. The other open questions were not answered.

## As built (2026-12-26)

22 HP. Subtitle DOCKYARD REVERB. Built, tested and installed; in no commit.

**Where it differs from the draft below:**

- **A change of shape is a change of place.** The draft had a turned
  shaping knob replace the response under the sound still ringing, in 30 ms.
  As built, SIZE, DECAY, RUIN and REVERSE make a new response which takes
  the new sound, and what was ringing is treated as TAILS says: at RING it
  rings on in the old shape, at CUT it is faded out. One rule for every
  change, and no tail suddenly changing length. The cost is that sweeping
  SIZE under a long tail at RING is a run of handovers, each fading out the
  one before last; the manual says these knobs are for setting and for slow
  movement.
- **The convolver's layout** is three stages, not two: the first 64 samples
  directly, then blocks of 64 up to 1,024 samples, blocks of 512 up to
  8,192, and blocks of 4,096 after. The work of the two larger stages is
  spread over the block that follows.
- **RUIN's law.** The draft judged each moment only against the loudness
  around it. On the real rooms that kept scraps of the quiet end, which
  holding the level then lifted by 20 to 65 dB (found when an audition
  peaked at 18 V). As built a moment's strength is its energy over the
  loudness around it to the power three quarters. Measured on six rooms:
  the lift to hold the level is under 1 dB at a quarter, 0.3 to 3.3 dB at
  half, 2 to 8 dB at three quarters and 5 to 13 dB at full; at full the
  dozen echoes fall in the room's first 40 to 700 ms. The power was chosen
  from those numbers, not by ear.
- **The knobs are followed in 128 steps**, looked at every 32 samples, with
  a little hold at each edge so a voltage at an edge does not chatter. SITE's
  knob stands at the middle of its site's share, so 10 V at SITE CV from the
  first site reaches the last.
- **TONE** is exactly flat at the middle (the high-pass is out of the path
  until past it).
- **The screen** shows the decay of the response as shaped, not as measured,
  and goes red from the moment something else is asked for until it sounds.

**Measured:**

- The engine, `make -C test stede`: 129 checks. The convolver equals a plain
  sum at every length tried from 1 to 50,001 samples; an impulse gives the
  response from the same sample (no delay).
- Cost at 48 kHz on this machine: the longest room 182 ns a sample, 0.9% of
  one core, its worst block of 256 samples 3% of the block's time; two of
  the longest ringing with everything around them, 1.9%.
- In Rack, 36 checks: all 44 files found and read with the length and decay
  the table says; SITE and SPOT reach every one; an impulse gives the Tarred
  Yarn Store's response to within 6e-8 V; rates of 44.1 and 96 kHz; the
  thread that makes rooms ready does it in 3 to 7 ms for one room, about
  85 ms for one within another, about 37 ms for that reshaped.
- The package is 23 MB (it was under 3).

**Not checked:** by ear, any of it. Under Rack's live engine with cables
(the test profile's engine does not run, so the checks drive the module
directly). Windows and Linux builds.

## My choices

Settled by me without being asked; any can be changed.

- The subtitle, DOCKYARD REVERB.
- The module starts in the Tarred Yarn Store's first spot, MIX at 35%,
  TAILS at RING.
- The spots' names in words ("mezzanine, cardioid pair, distant"), from the
  library's file names and notes.
- The order of the sites: Ropery, Tarred Yarn Store, No. 3 Covered Slip,
  HMS Cavalier, HM Submarine Ocelot, Commissioner's House, Air Raid Shelter.
- Where each response is cut: start 1 ms before the first sample within
  26 dB of the peak, end at the last hundredth of a second within 70 dB.
- Every place levelled to the same energy on each side.
- RUIN's law, above.
- DUCK measured against 5 V; its times (5 ms up, 250 ms down); RING's
  (5 ms, 100 ms) and its scale (twice the wet level, to 10 V).
- PRE's law (a quarter of a second at full, squared so the short end is
  fine).
- The eight most recent rooms kept ready.
- WITHIN as a button that holds or lets go, the outer place saved with the
  patch by its file's name.
- No picture on the panel.
- The credit: in the manual and site page, the README's licence section,
  `res/rooms/README.md`, the module's menu and its description in
  `plugin.json`.

## Gates and MOVE (2026-12-26)

Asked what was left unbuilt, I listed the spec's "later" items and the
small gaps, and said gate inputs for WITHIN and REVERSE and the MOVE
setting would add most to playing it from a sequencer. The user:

> Add gate inputs for WITHIN and REVERSE and the MOVE setting, add the move
> setting for that.

So: a gate input each for WITHIN and REVERSE, and MOVE as a setting of
TAILS. How each behaves is mine.

**As built:**

- **TAILS is a switch of three:** MOVE at the top, RING in the middle (as
  it starts), CUT at the bottom. Its values are 2, 1 and 0, so a patch
  saved with the switch of two opens as it was.
- **MOVE.** The new room takes over what the old one held (the convolver's
  `inherit`: a copy of what has gone in, as far back as both rooms keep).
  The old room and the new are both given the sound, and each piece of the
  answer (the direct sum, and the three stages) is faded from the old room
  to the new over 5 ms as soon as the new room has made that piece itself:
  the direct sum at once, the stages at most 64, 1,024 and 8,192 samples
  later. Then the old room is given back. The sum of the two weights is
  one throughout, so between two rooms that sound alike it cannot be told
  from no change at any sample (tested).
- **A change during a move:** the older room is faded out in 30 ms, as a
  third room always was, and the newest takes over from the one between.
  Asked to go back to the room it is leaving, the move turns round. At MOVE
  a room still ringing from an earlier RING makes way first.
- **What is lost:** a room holds the past for as long as it rings, so a
  move from a short room to a long one carries only that much. And while
  moves come faster than the last piece can cross (171 ms at 48 kHz), the
  late part of the tail is not heard until they stop.
- **The shaping knobs at MOVE** reshape the tail as it rings, which is
  what the draft first had them do.
- **The WITHIN gate** acts on its edges only: its rise holds the place then
  chosen as the outer one, its fall lets go. The button still toggles
  between them. A gate found already high (a cable put in, a patch opened)
  does nothing until it next rises, so a saved outer place is kept.
- **The REVERSE gate** is a level: while high the response is the other way
  round from the button.
- Both gates are high from 1 V and low again at 0.1 V, as Folm's are, and
  are looked at every 32 samples.
- **The panel:** each button has its jack beside it under the one name.

**Measured:** engine 147 checks (`make -C test stede`), in Rack 40. After a
move the output is the plain sum of everything that went in, before and
after, in the new room (worst difference 2e-4 of the sound's size in the
engine test; 3e-9 V in Rack, the slip's tail moved to the billiard room).
The sample that takes over costs 0.19 ms at worst between two of the
longest rooms (3.6% of a block of 256), and a move in progress 1.7% of a
core, about what two rooms ringing cost.

**Not checked:** by ear. Nor whether the thinning of the late tail under a
turning knob, or under changes faster than a fifth of a second, is
acceptable or wants the stages' crossing made quicker.

## The responses

### What they are

The Sonic Palimpsest Impulse Response Library: 44 stereo impulse responses
of seven sites at the dockyard, made for an AHRC-funded project of the
Universities of Kent and Greenwich with the Historic Dockyard Chatham. As
downloaded on 2026-12-26 (one zip, 31 MB, from the link on the page) every
file is a 24-bit stereo WAV at 48 kHz, 0.8 to 7.1 s long.

The page says the big sheds were measured with sine sweeps and the ships,
the house and the shelter with a bang (a note in the zip says a balloon, for
the shelter). Up to three microphone sets were used: a spaced pair of
omnidirectional DPA 4061s, a pair of cardioid Neumann KM184s, and a
Soundfield ST450 decoded to stereo and to binaural.

| Site | Built | Spots | What they are | Decay, as I measured it |
|---|---|---|---|---|
| Ropery | 1786 | 3 | one position, three microphone versions | about 1 s |
| Tarred Yarn Store | 1786 | 6 | two positions, four microphone versions | 1.2 s |
| No. 3 Covered Slip | 1838 | 11 | mezzanine (eight: five placements of the cardioid pair, and three others) and ground floor (three) | 2.7 to 3.5 s above, 4.6 to 5.8 s below |
| HMS Cavalier | 1944 | 4 | rear mess and front mess, two each | 0.5 to 0.75 s |
| HM Submarine Ocelot | 1962 | 2 | front and rear | 0.9 s |
| Commissioner's House | 1703 | 12 | cellar, billiard room, drawing room, landing, large bedroom, Admiral's dressing room, each with two microphone pairs | 0.4 to 1.1 s |
| Air Raid Shelter | 1939 | 6 | balloon at the centre, rear and front, each with two microphone pairs | 1.2 to 3.1 s |

The decay is the time to fall 60 dB, taken from the first 20 dB of the
fall. These are my figures, not the project's.

### The licence, and the credit owed

The page says:

> Sonic Palimpsest Impulse Response library © 2022 by Sonic Palimpsest team
> is licensed under CC BY 4.0

CC BY 4.0 allows copying, changing and passing on, in a plugin too, given
credit, a link to the licence and a note of what was changed. The responses
stay under that licence; the plugin's code stays under the GPL. The credit
goes:

- in the module's section of the README and so on its page of the site,
  with the link to the project and to the licence;
- in a `README.md` beside the files in `res/rooms/`, which also says what
  was done to them (trimmed, levelled, renamed);
- in the module's menu, as "About the rooms".

This credit is part of the manual, not a note left from building, so it
belongs in the user docs. The photographs in the zip are not used.

### What is done to them before they ship

A tool, `tools/build-rooms`, makes the shipped files from the zip, so that
it can be done again and what was done is on record. The zip itself is not
committed. For each response:

- **Start:** cut to 1 ms before the first arrival. In some files the
  loudest arrival is up to 150 ms after the first; nothing between them is
  cut.
- **End:** cut where it has fallen 70 dB below its peak or met its own
  noise, with the last twentieth faded.
- **Level:** scaled so that every response has the same energy. As
  downloaded their peaks differ by 30 dB.
- **Table:** its site, its spot's name and its measured decay go into a
  table in the code.

Trimmed like this the 44 come to 95 s of stereo: 27 MB as 24-bit files,
about 21 MB once packed into the plugin, which is 2.7 MB today.

## What it does

Stereo in, stereo out. The left input goes through the response's left
side and the right through its right, so the picture of what went in is
kept; with nothing at IN R, the left feeds both, which is what was
measured: one source heard by two microphones.

There is no delay: what goes in is in the output on the same sample.

### Choosing a place

- **SITE** chooses among the seven, in the order of the table.
- **SPOT** chooses among that site's spots: the knob's travel is shared out
  among however many the site has. The screen names the spot in words
  ("mezzanine, cardioid pair, distant").
- Each has a CV input, 0 to 10 V across its range, added to the knob.

A place is made ready away from the audio the first time it is asked for,
which should take a few hundredths of a second; the eight used most
recently are kept, so moving among a handful of places by CV is immediate
once each has been visited.

### Moving between places

**TAILS** is a switch, for what becomes of the sound still ringing when the
place changes:

- **RING:** it rings on in the place it was in, and new sound goes to the
  new place. Two places can ring at once. If the place changes a third time
  while both ring, the older is faded out over 30 ms.
- **CUT:** it is faded out over 30 ms. A long tail chopped by a gate
  sequencer, a gated reverb.

So a sequencer's voltage at SPOT CV can give each note a room of its own.

### One place within another

**WITHIN** is a button. Pressed, the place now chosen becomes the **outer**
place, and SITE and SPOT go on to choose the **inner**: the sound is in the
inner place, and that is heard in the outer one. A drum in the submarine,
and the submarine in the covered slip. Pressed again, the outer place is
let go.

The two responses are run together into one when the place is made ready,
so it costs what one long place costs. The response is as long as both
together. Making it ready may take a few tenths of a second.

### Shaping the place

These work on the response itself. When one is changed the response is made
again and takes the place of the old one under the sound, crossfaded over
30 ms, so what is ringing takes the new shape. A turning knob is followed
in steps, up to about twenty a second; none of these is for modulation at
audio rate.

| Control | What it does | Law |
|---|---|---|
| SIZE | The building larger or smaller: the response is stretched, so it rings longer and its colour drops, or the reverse | 0.5 to 2 times, as measured at the middle |
| DECAY | How long it rings: the response is made to die away sooner | 0.1 to 1 times the measured decay; fully up is as measured |
| RUIN | The building falls down. Of the response's moments, each a millisecond long, only the strongest are kept, each judged against how loud the response is around it so that late ones stand a chance. The level is held | from every moment at nothing to the twelve strongest at full: a room, then a room with holes in it, then a dozen echoes where its walls were |
| REVERSE | The response backwards, so the room swells up to each sound's echo | a button |

The order they are done in: the two places run together (if WITHIN),
stretched by SIZE and to the engine's sample rate in one go, DECAY, RUIN,
REVERSE, levelled. A response longer than 12 s after all this is faded out
at 12 s.

### Around the place

These do not touch the response and move smoothly.

- **PRE:** a delay before the place, 0 to 250 ms.
- **TONE:** one knob on what comes back. Left of the middle it is darker (a
  low-pass coming down to 500 Hz), right of it thinner (a high-pass going
  up to 1 kHz), flat at the middle.
- **DUCK:** the room gives way to what is played into it. The loudness of
  the input (the larger side, as a share of 5 V, rising in 5 ms and falling
  in 250 ms) turns the wet down by DUCK times that, so a loud dry sound is
  heard clean and the room comes up in the gaps. At full, a sound at 5 V
  silences the room while it lasts.
- **MIX:** dry to wet, equal power. Fully up is the room alone, for one of
  Blandan's sends.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| IN L, IN R | The sound. The right takes the left when it has no cable |
| CV under SITE, SPOT, SIZE, DECAY, RUIN, MIX | 0 to 10 V across the knob's range, added to the knob |
| OUT L, OUT R | Dry and wet as MIX has them |
| RING | How loudly the place is ringing, 0 to 10 V (10 V for a wet signal peaking at 5 V; rise 5 ms, fall 100 ms), to move something else with the tail |

Not polyphonic. Bypassed, the inputs go straight to the outputs.

## Screen

- The site and its year: `NO. 3 COVERED SLIP  1838`.
- The spot in words, and under it, when WITHIN is on, `within` and the
  outer place.
- The decay as it now is, after SIZE and DECAY, in seconds.
- The response drawn as its loudness over time, so that RUIN's holes,
  DECAY's slope and REVERSE can be seen. It is drawn in red while a new one
  is being made ready.

## Panel

About 22 HP, in the house style. The screen across the top. A row of five
knobs, SITE, SPOT, SIZE, DECAY and RUIN, with their CV jacks under them. A
second row: PRE, TONE, DUCK and MIX with MIX's CV, the WITHIN and REVERSE
buttons with their lights, and the TAILS switch. At the bottom IN L and IN
R, and on the bone plate RING, OUT L and OUT R. The size is a guess until
it is laid out.

## What is its own, and what was looked at

Convolution with the response cut into parts of growing size, so that there
is no delay and the cost stays low, is textbook (Gardner, "Efficient
Convolution without Input/Output Delay", 1995). It is written afresh here
from that description. No other maker's code, panels or names are used.

Rack's own `dsp::RealTimeConvolver` was looked at and is not used: it has
one block size, so it either delays by a block or, with a block small
enough not to, costs many times more for a response five seconds long.

## Engine and tests

In `src/stede/`, with no Rack code, in three parts:

- **The convolver.** Its own FFT. A response is laid out as: its first 64
  samples done directly; from there to 8,192 samples in blocks of 64; the
  rest in blocks of 4,096, whose work is spread over the samples of the
  block that follows. Two kernels can be run over the same history for a
  crossfade.
- **The room.** Everything done to a response before it is used: running
  two together, stretching, DECAY, RUIN, REVERSE, levelling. Plain
  functions on arrays, done away from the audio.
- **The reverb.** Two convolvers for RING, the changes of place, PRE, TONE,
  DUCK, MIX and the RING output.

For the longest place this layout is about 190 complex multiply-and-adds a
sample for each side. My guess is one to two per cent of one core at
48 kHz for one place, twice that with two ringing; it will be measured, as
the other engines' costs are. At 96 kHz a response has twice the samples
and there are twice as many a second, so about four times the cost.

The module file reads the WAVs with the reader Snæd has, makes places ready
on a thread of its own, and hands them to the audio thread as Stefn hands
over its text: by a pointer, with no lock.

Tests, in `test/test_stede.cpp`:

- the convolver against a plain sum, for random responses of awkward
  lengths: the same to within rounding, and nothing on the output before
  its sample;
- an impulse in gives the response out, whole, at 44.1, 48 and 96 kHz;
- a kernel replaced under a ringing sound: no jump larger than the
  crossfade allows;
- RING: the old place's tail is all there after a change; CUT: it is gone
  in 30 ms; a third change fades the older;
- SIZE at 2 doubles the measured decay and at 0.5 halves it; DECAY's law;
- RUIN at nothing changes nothing, at full leaves twelve moments, and
  holds the energy throughout;
- REVERSE is the mirror; twice is the original;
- WITHIN equals the sound put through one place and then the other;
- PRE, TONE, DUCK and MIX's laws, and the RING output;
- every knob all the way up with 10 V at every jack: every output still a
  number;
- the cost of a sample, for the longest place and for two.

And in Rack, as for the other modules: every shipped file is found and
read, has the length and decay the table says, and each can be chosen.

## Limits to say plainly

- A response is one source heard from one spot. The module cannot move the
  listener about the room; it can only change to another spot that was
  measured.
- SIZE, DECAY and RUIN are things done to a recording. A building twice the
  size would not sound exactly like its response slowed to half speed.
- The places measured with a bang carry something of the bang.
- DECAY only shortens. The measured tail ends where the measurement's noise
  begins, and stretching it would bring that noise up.
- Changing a place or a shaping knob is quick, not instant: a few
  hundredths of a second the first time, and steps while a knob turns.
- The plugin grows from under 3 MB to about 24 MB.

## Later, not in the first version

- Loading a response of the user's own.
- (Built 2026-12-26, see Gates and MOVE.) A third setting of TAILS, MOVE:
  the place changes under the sound still ringing, so the tail is suddenly
  heard in the new place.
- CV for PRE, TONE and DUCK.
- A way to ring longer than was measured, by feeding the output back.
- The Soundfield's four channels, should the project publish them, for a
  width control that is true to the room.

## Open

1. **The name.** Settled: Stede.
2. **How much to ship.** All 44 at 24 bits are in, by my default, which the
   user let stand. At 16 bits the package would be about 10 MB smaller.
3. **The binaural versions** (six of the 44) are in, by the same default.
   They are made for headphones; whether they belong among the spots is
   still a question for the ear.
4. **How much is in the first version.** All of it, WITHIN and RUIN
   included.
5. **By ear, all of it:** where each response should start, whether equal
   energy makes the places equally loud, RUIN's law (see As built), DUCK's
   times, whether RUIN at full in the small rooms is echoes or only a slap
   (its dozen moments there fall within 40 to 60 ms).
6. **The panel's picture.** The other panels carry the user's prints. The
   dockyard might suit one.
7. **The VCV Library** and a plugin of 23 MB. Checked 2026-12-26: VCV's
   pages state no limit. The largest Library packages I could measure were
   12 to 15 MB (Surge XT, Substation), so this is larger than those; say
   the size and why when submitting. At 16 bits it would be about 13 MB.
8. **Telling the Sonic Palimpsest team.** The licence does not ask it. It
   would be a courtesy, and is the user's to send.
