# Stilk: spec (Blandan's stem recorder; first version built 2026-12-24, no real take made yet)

An expander for Blandan that records every strip in use to its own file, with
the effect returns and the mix beside them, so that a whole piece can be taken
down as stems without a DAW running. The name is the user's: Norwegian for a
stalk or stem.

What the user asked for is under **Decided**. Everything else is a proposal
of mine. What is unsettled is under **Open**.

## Decided

On 2026-12-24, in the user's words:

> I'm interested to know if we could add an expander to the mixer to make it
> work like the ALM stem ripper where we can record each channel as a stem?
> Would be really useful to be able to cut out the need to run a daw.

and, asking for this draft:

> just thinking about how we handle the dry/wet sounds from the effect
> returns etc. I think we make the stems all wet with an option to record
> them dry?

So: an expander to Blandan, a file for each channel, wet as it starts, dry as
an option. All twenty-four strips; a smaller mixer is not needed for it.

Then, on the draft, the same day: "Build it, call it stilk, subtitle stem
recorder if it fits". So the name is Stilk, the subtitle is Stem Recorder,
and the draft was to be built as it stood, with every proposal under
**Open** taken as written.

## Wet and dry, and the effects

The effects are outside the mixer. Each one is sent the sum of every strip's
send and gives back one stereo sound, so **a strip's own share of a reverb
cannot be taken out of the return**: no mixer can do that, in a rack or in a
DAW. What a DAW does instead is print each return as a stem of its own, and
that is what is proposed here.

**Wet** (as it starts) is everything the desk does that can be given to one
strip exactly:

| File | What is in it |
|---|---|
| A strip | The strip as it goes into the mix: after LOW CUT and HIGH CUT, its wear (WOW, HEAT, DIRT, and what BLEED leaks in from the strips either side), LEVEL, its VCA, DRIFT, MUTE and SOLO, and PAN. Always stereo |
| Return A, Return B | What comes back from each effect, after its RETURN level. This is where every strip's reverb and delay are |
| Mix | OUT L and OUT R, as heard |

DUCK, SAG and MASTER are plain changes of level, so in wet they are applied to
the stems and the returns as they are to the mix. OVERLOAD and the hard stop
at 12 V bend the sum of everything and cannot be shared out, so they are in
the mix file only. **With OVERLOAD at nothing, the strips and the two returns
add up to the mix file, sample for sample.** That is also how it will be
tested.

A muted strip's wet file is silence, as it is in the mix; with a SOLO on, so
are the files of the strips not soloed.

**Dry** is each strip as it arrives at its input, before anything: no cuts,
no wear, no fader, no pan, and MUTE and SOLO ignored. A strip with one cable
is a mono file, with two a stereo one. The returns are taken before their
RETURN level. The mix is still the mix.

**Both** writes the two beside each other, at twice the disk.

## What is recorded

- Every strip with a cable in it when the take starts. A strip patched during
  a take gets its file then, with silence written for the time before, so
  that every file in a take starts at the same sample.
- The two returns, if anything is patched to them, and the mix. Each can be
  left out in the menu.
- There is no arming of strips one by one in the first version.

## Files

- A folder for each take, named for when it started
  (`2026-12-24 14.05.33`), inside a folder chosen in the menu.
- In it: `strip 01.wav` to `strip 24.wav` (only those in use), `return A.wav`,
  `return B.wav`, `mix.wav`; with **Both**, `strip 01 dry.wav` and so on.
- `take.txt`: the sample rate, the bit depth, when it started, how long it
  ran, which strips, wet or dry, and anything that went wrong.
- WAV at the sample rate Rack is running at. 24 bits as it starts; 16 (with
  dither) or 32-bit float in the menu. 10 V is full scale, as Rack's own
  audio modules have it, so a 5 V sound sits 6 dB under the top. Blandan can
  put out 12 V; in 16 and 24 bits anything over 10 V is clipped in the file,
  in 32-bit float it is kept.
- Size: a stereo file at 48 kHz and 24 bits is 17 MB a minute. Twenty-four
  strips, two returns and the mix are 470 MB a minute, 28 GB an hour. The
  screen shows how long the disk has left.

## How it records

- **The sound never waits for the disk.** Blandan hands the recorder each
  sample as it makes it; the recorder puts it in a buffer in memory (about
  two seconds of everything, some 20 MB), and a separate writer empties the
  buffer to the files.
- **If the disk falls behind** and the buffer fills, the samples that could
  not be kept are written as silence, so the files stay in line with each
  other; a red light stays on and `take.txt` says where. The mixer's own
  sound is never touched.
- **If Rack stops badly,** the files are still good: each file's header is
  brought up to date every two seconds, so at most the last two seconds are
  lost.
- **If the disk is nearly full** (under 500 MB), the take is stopped and
  closed, and the screen says so.
- **If the sample rate is changed** during a take, the take is closed.
- A WAV file cannot pass 4 GB (4 hours 8 minutes of stereo at 48 kHz and 24
  bits). At that point the take is closed and another begun on the next
  sample.
- Everything reaches the recorder one sample after Blandan makes it, as
  Rack's expanders work. It is the same for every file, so nothing is out of
  line with anything else.

## Panel

About 8 HP, in the plugin's manner, standing against either side of Blandan.

- A screen: READY, REC with the time run, SAVED with how many files; how long
  the disk has left; the sample rate and bit depth; and what is wrong when
  something is (NO MIXER, NO FOLDER, DISK FULL, DROPPED).
- **REC:** a latching button with a red light.
- **REC** jack: a trigger starts a take and the next stops it; in the menu,
  a gate instead, recording while it is high. Either can come from
  Bevegelser, so a take starts with the song and ends with it.
- **RUNNING** out: high while a take is being recorded.
- Menu: the folder (and "Open the folder"), wet / dry / both, bit depth,
  whether the returns and the mix are recorded, trigger or gate.

## What changes in Blandan

- The mixer's engine (`src/mixer`) gives out each strip's signal as it goes
  into the mix, and the levels DUCK, SAG and MASTER put on it. Only while a
  recorder is beside it; otherwise it costs nothing.
- The module passes those, its inputs and its returns to the recorder each
  sample. Nothing on Blandan's panel changes, and patches are unaffected.

## Engine and tests

The recorder's own code (the buffer, the WAV writer, the takes) in
`src/recorder`, with no Rack code, tested in `test/test_recorder.cpp`:

- A written file read back (with Snæd's reader) is what was put in, at 16, 24
  and 32 bits, mono and stereo; the header is right at every length.
- With OVERLOAD off, the strips and returns of a take add up to its mix.
- Every file of a take has the same number of samples, and a click put into
  every strip at once is at the same sample in every file.
- A writer made slow on purpose: the gap is silence, the files stay in line,
  and it is reported.
- A take cut off without being closed still opens, less its last two seconds.
- Dry is the input exactly; a muted strip is silent wet and sounding dry.

And inside Rack, in the throwaway profile: a take made from a real Blandan
and read back.

Not something I can check: that it holds up for an hour on the user's own
disk with a full patch, and how the stems sound.

## As built (2026-12-24)

**MIX ONLY (added later the same day).** The user: "can we extend it to have
a button you can press to only record the mix? Sometimes I just want that
and not all the stems." A latching button beside REC, with a bone light.
Lit, a take is `mix.wav` and `take.txt` and nothing else, whatever the menu
says of stems, returns and the mix. It is read when a take begins: pressed
during a take it is for the next. It is kept with the patch, and a trigger
at the REC jack starts whichever kind of take the button says. The screen's
last line reads MIX in place of WET, DRY or BOTH. That it is a setting and
not a second record button is my reading of the request (see Open).

**ARM (added after that).** The user: "Lets add an arm button too so I can
leave it hooked up but only arm it to record when I want to record a
session". A latching button under REC, with a red light, off in a new
module and kept with the patch. The REC jack can start a take only while it
is lit. The rest is mine (see Open): the jack can always *stop* a take, so
letting ARM go during a take cannot leave one running; the REC button works
whether armed or not; ARM stays lit after a take, for the next; armed while
a gate is already high, nothing starts until the gate next rises. While
armed, idle, and with a cable in REC, the screen's first line says ARMED in
red. The lights moved to the right of it to make room.

**STOP (added after that).** The user: "A trigger to stop recording would
also be useful". A jack between REC and RUN. A trigger there ends the take
on that sample, however it was begun, armed or not; with nothing running it
does nothing. Mine (see Open): with a cable in STOP, a trigger at REC only
starts a take and no longer ends one; with no cable there REC still starts
and stops by turns, as before. STOP wins over a REC trigger on the same
sample. With REC as a gate, STOP ends the take while the gate is still
high, and nothing starts until the gate next rises.

Built as above, except where this says otherwise. Nobody has yet made a real
take with it: see the end.

- **The module** is 8 HP. "STEM RECORDER" did not fit beside the name, so it
  is under it, and the rule below the title is lower than on the other
  panels to make room. The output is lettered RUN.
- **The screen** has five lines: the state (READY, REC, SAVED, or the
  trouble), the time, the number of files, the room on the disk, and the
  rate, depth and kind of stem. As well as the troubles listed it says
  CAN'T WRITE, when the folder or a file cannot be made. When samples have
  been lost the files line says how much (`LOST 0.3s`), in red. Room is
  given as time while a take runs (free space, less the 500 MB kept back,
  over what the take's files use a second) and as GB when idle.
- **DROPPED** stays lit until the next take starts.
- **An empty strip between two in use.** BLEED carries a little of each
  strip into its neighbours, an empty one included, and from there into the
  mix. An empty strip has no file, so that sound is given to the nearest
  strip in use (the one on its left first). The stems still add up to the
  mix.
- **Samples.** 24-bit and 16-bit files clip at 10 V; 32-bit files keep what
  is over. 16-bit is dithered. A sample of 1.0 is two to the 23rd (or 15th),
  as programs that read these files take it.
- **The buffer** is 96 000 samples of everything, whatever the rate: two
  seconds at 48 kHz, one at 96. It is 22 MB for wet or dry, 42 MB for both.
- **A dry file keeps the number of channels it began with.** A strip that
  had one cable when its file was begun and is given a second during the
  take stays a one-channel file, of its left side.
- **A strip unpatched during a take** goes on as silence to the end.
- **A take also ends** when Stilk is bypassed, when Blandan is bypassed or
  moved away, and when the patch is closed; in each case it is closed whole.
  REC pressed with no mixer beside it comes straight back up.
- **Two takes begun in the same second** go to `… (2)`.
- **Settings** in the menu are greyed while a take runs.

### What was measured

- `test/test_stilk.cpp`, 74 checks (five of them for MIX ONLY): files of each depth read back by Snæd's
  reader as what was written (within one step, or exactly for 32-bit); a
  take's files, names, lengths and `take.txt`; dry and both; a strip patched
  and one unpatched during a take; a disk made too slow (the files are the
  full length, silent exactly where samples were lost and right everywhere
  else); a take cut off without being closed (every file opens, all one
  length, at most two seconds short); a file at its size limit (three
  folders, no sample lost between them); a disk made to look full; a folder
  that cannot be made; the recorder destroyed during a take.
- The audio thread's share, all 24 strips and both returns, wet and dry:
  about 18 ns a sample on this machine, under 0.1% of one core at 48 kHz.
- `test/test_blandan.cpp`, 5 new checks: with DUCK, SAG and MASTER at work
  and OVERLOAD at nothing, the stems and returns add up to the mix to within
  0.0002 V; turning the tap on changes nothing that comes out of the mixer.
- In Rack (a throwaway copy, a real Blandan and Stilk side by side, run by
  the self-test and not by the engine), 35 checks (two of them for MIX
  ONLY, five for ARM, four for STOP): a take's mix file is what
  came out of OUT L and OUT R (to 0.000001 V); the strip and return files
  add up to it (to 0.000003 V, in a 7 V mix); dry files are what went in at
  the jacks; a muted strip's wet file is silent and its dry file is not; the
  REC jack as trigger and as gate; takes closed by a change of sample rate,
  by the mixer going, by bypass; the patch keeping the settings.

### Not checked

- A real take: sound through an audio device, for minutes or hours, on a
  real disk. The copy of Rack used for tests has no audio device, so its
  engine does not run; the hand-over between the two modules was run the
  way the engine runs it, but by the test.
- The screen and the menu by eye and mouse while a take runs; the folder
  chooser.
- The 4 GB roll-over at its real size (it was tested at a small limit), and
  a disk that is truly full or truly slow.
- Windows and Linux: the code for making folders and asking for free space
  has a Windows branch that has never been compiled.

## Later, not in the first version

- Names for the strips, used for the files.
- Arming strips one by one.
- The two sends as files.
- Longer files than 4 GB in one piece (RF64).
- A recorder with jacks of its own, for use without Blandan.

## Open

1. **The name:** settled, Stilk.
2. **DUCK, SAG and MASTER in the wet stems.** Proposed above so that the
   stems add up to the mix. The other way is to take the stems before the
   desk, leaving those three in the mix file only: then a MASTER fade or a
   DUCK does not print into the stems.
3. **Wet stems are after PAN,** so every one is stereo and sits where it sat.
   Taken before PAN, a mono strip would be a mono file at half the disk, and
   the stems would no longer add up to the mix.
4. **Both** as a third choice is mine; the user asked for wet, with dry as an
   option.
5. **Where takes go** when no folder has been chosen: proposed, a
   `recordings` folder inside Rack's own user folder, until one is chosen in
   the menu.
6. **Which side** the recorder stands on. Either is proposed; Blandan's desk
   is at its right end, so the right is the natural one.
7. **The RUNNING output** and `take.txt` are extras of mine.
8. **24 bits** as the starting depth, and no choice of sample rate other than
   Rack's own.
9. **An empty strip's bleed** going to its neighbour's file (see As built):
   mine, to keep the stems adding up to the mix.
10. **The subtitle under the name,** and the lower rule that makes room for
    it.
11. **The buffer is a count of samples,** so it is one second at 96 kHz.
    It could be made two seconds at any rate.
12. **MIX ONLY is a setting, not a second record button:** press it, then
    REC. The other way would be a button that starts a mix-only take at
    one press, leaving REC for stems; then the REC jack could only ever
    start one kind.
13. **What ARM governs:** the REC jack's starting of takes, and nothing
    else. The REC button is not held back by it, the jack can stop a take
    unarmed, and it does not let itself go after a take. It starts off, so
    a REC cable does nothing in a new module until ARM is pressed.
14. **A cable in STOP changes what REC does:** REC then only starts takes.
    The other way is to leave REC starting and stopping by turns even with
    STOP patched.
