# Bevegelser

Bevegelser is arrangement automation for VCV Rack 2. A song is a row of sections (A, B, C…). For each section, each of the 8 lanes does exactly one thing: holds a voltage, ramps between two voltages, or fires a trigger as the section starts. Patch a clock in and press RUN.

## Build and install

Needs the Rack 2 SDK (defaults to `~/Rack-SDK`; override with `RACK_DIR=...`).

| Command | What it does |
|---|---|
| `make` | Build the plugin |
| `make install` | Build and copy it into your Rack plugins folder (restart Rack afterwards) |
| `make -C test` | Run the engine and JSON unit tests |
| `make clean && make SELFTEST=1` | Debug build that runs a scripted UI test when the module is on screen, writes `selftest.log` and pictures to the Rack user folder, then quits Rack. Not for release. |

## Quick start

1. Add Bevegelser to a patch. It opens with five 8-bar sections, A to E, and eight lanes labelled 1 to 8, all flat at 0 V.
2. Patch a lane output (right-hand column, level with its lane) to something, e.g. a VCA's level input.
3. Double-click the lane in the sections where you want it on. It jumps to max; double-click again to drop it back to min.
4. Press RUN. With nothing patched into CLOCK it plays at its internal tempo (120 BPM; module menu to change). For sync, patch a clock into CLOCK and set its resolution in the module menu (default: 4 pulses per quarter note).

The module menu has "Load the example song" if you want to see a filled-in arrangement.

## Editing

The grid is sections across, lanes down. Each square is a cell: what that lane does during that section.

| A cell can be | What it does |
|---|---|
| **Gate** | Holds one voltage for the whole section. Min and Max are the quick settings. |
| **Ramp** | Slides from a start voltage to an end voltage over the section. The shape can be linear, exponential (slow start, fast finish), logarithmic (fast start, slow finish) or an S-curve (slow at both ends). |
| **Trigger** | Sits at 0 V and fires a short pulse to the top of the lane's range as the section starts (on every repeat). |

| **Random** | A new random voltage on the clock: on every clock pulse, or every 2, 3, 4 ... 64 pulses. Set the lowest and highest voltage, whether it steps or glides to each new value, and optionally quantise to semitones, a scale, or octaves (1 V per octave, C at 0 V). |

Cells don't carry over: each section starts at its own value.

A ramp chosen from a cell's menu is set to join the sections either side of it. It starts on the voltage the section before ends on. If the section after begins on a voltage, the ramp ends there. If it begins at 0 V, a ramp that starts on a voltage comes back to 0 V, and one that starts at 0 V goes up to the top of the lane's range. In the first section, or after a random cell, it starts from the cell's own voltage. The start and end are then the ramp's own to drag or type: changing a neighbour afterwards does not move them.

A random cell plays new values each time the song starts, loops or jumps, and the display shows the values it is about to play. Turn on "Same values every time" in its menu to fix them. Quantising a smooth one gives a run of notes rather than a glide.

| Do this | To |
|---|---|
| Double-click a cell | Switch it between min and max (quick mute / unmute) |
| Drag a cell up or down | Set its voltage. On a ramp, the left half sets the start and the right half the end; on a random cell, the lowest and the highest. Hold Shift for fine steps. |
| Alt-drag a ramp up or down | Bend it: down towards exponential, up towards logarithmic |
| Right-click a cell | Min, Max, a typed voltage; Gate / Ramp / Trigger / Random; ramp start, end and curve; random range, rate, stepped or smooth, quantise; copy, paste; use the same setting in every section |
| Delete | Reset the selected cell to 0 V |
| Cmd/Ctrl-C, Cmd/Ctrl-V | Copy the selected cell; paste into the cell under the mouse |
| Right-click a lane label | Label, voltage range, slew, mute; set every section to min or max |
| Double-click a lane label | Rename it |
| Right-click a section | Optional name, length (a quarter of a bar, half a bar, or whole bars up to 64), colour, repeats; insert a new section before or after; move, delete; copy settings from another section |
| Double-click a section | Name it |
| Drag a section | Reorder the song |
| Click the bar ruler | Move the playhead (stopped) or cue that section (playing) |
| Cmd/Ctrl-scroll, scroll | Zoom, then scroll when zoomed in |

Delete, copy and paste are the grid's while the mouse is over it and a cell or a section is selected. Anywhere else on the module they are Rack's own: copy and paste are the whole module's settings, and Delete removes the module.

Everything is undoable with Rack's normal undo.

A new section always gets a letter of its own and starts blank. While no section has a custom name, the letters are kept in order from left to right (A, B, C…) whenever sections are inserted, moved or deleted; a section's settings and colour go with it, only its letter changes. Once any section has a custom name, letters are left alone and a new section takes the next unused letter. A song can have up to sixty-four sections. After Z the letters go on as AA, AB and so on, to BL. With many sections each is a narrow tab with no room for its letter: the line above the tabs names the one playing, and ZOOM shows one section at a time.

A section can be shorter than a bar. Its Length menu offers 1/4 bar and 1/2 bar above the whole numbers, and the box under them takes any length in quarters of a bar, typed as `0.5`, `1/2` or `1 1/2`. Bars are then counted from the start of each section, and of each repeat of it: after half a bar the next section starts on a bar line, the ruler numbers it as the next bar, and BAR fires there. A cue set to wait for the next bar waits for that line too. In a song of whole bars nothing is different. A short section is a narrow block in a long song; ZOOM shows it at full width.

Sections never share settings. "Copy settings from" in the section menu copies what each lane does in another section into this one, once; the section keeps its own letter, name and length, and the two can be changed separately afterwards.

## Playing

| Control | Does |
|---|---|
| RUN | Start / stop. The RUN input takes a clock module's run output as it comes: a pulse on start, pulses on start and stop, or a gate held while running. A rising edge starts playback, or stops it if the clock has been ticking steadily; an edge that arrives while the clock is stopped, or within 150 ms of it starting again, always starts. While the clock is stopped the RUN light is dim. The module menu can force one behaviour: trigger toggles, gate, or start pulse (always starts). |
| RST | Back to the start |
| LOOP | Hold the current section, repeating it until pressed again |
| PART ◂ ▸ | Cue the previous / next section. It starts when the current one finishes (or at the next bar, or at once: module menu). The CUE input does the same as ▸, or selects a section by voltage. |
| ZOOM | Show just one section (the one playing; when stopped, the selected one) instead of the whole song |
| BAR, PART, END | Triggers on each bar (counted from the start of each section), each section start, and the end of the song |
| INDEX | A voltage identifying the current section letter (1/12 V or 1 V per letter) |
| PHASE | 0–10 V ramp across the current section (or the whole song) |
| POLY | All 8 lanes on one polyphonic cable |

Lane lights show the lane's level in white and flash red on a trigger.

While it is not running every output is at 0 V: stopped, or run with a clock that has stopped ticking. END alone still fires as the song stops. "Outputs when stopped" in the module menu can have them hold where they were instead.

## Expander: more lanes

Bevegelser Expander adds eight more lanes. Place it so it touches the right-hand side of Bevegelser and it links by itself (the LINK light comes on); a second and third expander can follow, for 32 lanes in all.

| Position | Lanes |
|---|---|
| Bevegelser | 1–8 |
| First expander | 9–16 |
| Second expander | 17–24 |
| Third expander | 25–32 |

- Each expander shows the same sections and playhead as the main module, with its own eight lanes, outputs and lights, and a POLY output for those eight.
- Editing works exactly as on the main module. The sections are shared: insert, move or rename one on any panel and all of them follow.
- Every lane's settings are stored in the main module's song. An expander holds nothing itself, so taking one away and putting it back loses nothing, and one undo history covers everything.
- An expander that is not touching Bevegelser (or a linked expander) outputs 0 V and says so on its display. Rack only links modules side by side in the same row.
- Expander outputs are one audio sample behind the main module's (about 0.02 ms).

## Times

Once the module knows the tempo, the display shows clock times as well as bars:

- top right: time left in the song and its total length (`-0:47 of 1:04`), and the tempo;
- on each section in the song strip: how long it lasts, when the block is wide enough (the section's right-click menu always shows it).

With a clock patched in, the tempo is measured from the clock, so times read `--:--` until two pulses have arrived, and they follow tempo changes. With no clock, the internal tempo is used.

## Guthan: a voice for driven, dirty and percussive sounds

Guthan is a polyphonic synth voice. A master oscillator hard-syncs a wavetable oscillator (sine, triangle, saw, square); both, with noise, go through a driven low-pass filter and a low-pass gate. Three LFOs move the wavetable position, the filter cutoff and the filter drive.

| Control | Does |
|---|---|
| TUNE | Pitch of the master oscillator. Its CV input is 1 V/oct and is not quantised |
| SCALE, ROOT | V/OCT is snapped to this scale before anything else: chromatic, major, minor, harmonic minor, Dorian, Phrygian or either pentatonic. Off passes it straight through |
| NOISE, COLOUR | How much noise is mixed in, and its colour: white, pink, red, violet, blue, gray or black |
| WT MODE, WT PITCH | Fixed: the wavetable oscillator stays at one pitch (C1 to C6), so playing notes changes the timbre. Ratio: it runs at 1 to 8 times the master's pitch, so the timbre follows the keyboard |
| POSITION | Where in the wavetable |
| CUTOFF, RESONANCE, DRIVE | The filter, and how hard it is driven |
| ATTACK, DECAY | How quickly the gate opens after a trigger (1 ms to 1 s), and how long it rings |
| WAVE, CUT and DRIVE LFO | Off, slow, medium or fast for each of the three LFOs. The POS, CUT and DRIVE inputs reach the same three places from outside |
| LFO SYNC | Free-running rates, or rates locked to CLOCK |

Plug into OUT L alone for the mono voice. With R plugged in as well it plays in stereo, and SPREAD sets how wide: the two oscillators lean apart, the noise is different in each ear, the filter differs slightly between the sides, and several voices fan out left to right.

TRIG pings the gate; with nothing plugged into it the gate stands open and the voice drones. CLOCK only sets the LFOs' tempo. The number of channels at V/OCT sets the number of voices, up to 16.

## Endebyrdnes: a note sequencer drawn as a grid, with ratchets and chance

Endebyrdnes is a sixteen-step note sequencer drawn as a grid: steps run left to right, the twelve notes of one octave bottom to top, and each step holds one note or a rest. (The name is Old English for order or sequence.)

| Where | What it does |
|---|---|
| The grid | Steps run left to right; the rows are the notes of the scale, climbing from the root at the bottom (twelve semitones in chromatic, nearly two and a half octaves in a pentatonic). Click a square to put that step's note there; click a note to remove it. Drag to draw several steps |
| PLAY | Forward, reverse, ping-pong, random, or random walk (to a neighbouring step each time) |
| ROOT, SCALE | The rows where the root falls are lighter. Changing the scale or root moves every note to the nearest note of the new scale (the lower of two equally near), and the notes stay where they land. There are 36 scales: the usual modes and pentatonics, then Locrian, melodic minor, Phrygian dominant, double harmonic, Hungarian minor, Ukrainian Dorian, Neapolitan minor, Persian, enigmatic, Lydian dominant, altered, bebop dominant, both diminished scales, Messiaen's third mode, augmented, Prometheus, tritone, Hirajoshi, In-sen, Iwato, Yo, Pelog (as near as twelve notes get) and Egyptian |
| OCTAVE | Moves the grid up or down an octave, and shows the note of the bottom row. Notes out of view show as arrows at the top or bottom edge |
| VEL, GATE, PROB, RATCHET, RATCHET PROB | Choose what the bars under the grid show and set, one per step: velocity, the step's share of the gate length, the chance that it plays, ratchets, and the chance that the step ratchets at all (otherwise it sounds as one note). Drag across them; right-click puts one back. A step that may not play is drawn hollow |
| Ratchets | A step can sound up to eight times, evenly spaced, within its own step; each gets its own gate and trigger. A ratcheted note is drawn cut into that many pieces. With a ratchet probability below 100%, the pieces after the first are red, darker the less likely the ratchet |
| Right-click a note | A menu for that step: ratchet, which passes it ratchets on (every pass, or only every 2nd, 3rd, 4th… up to 16th), ratchet probability, velocity, gate, probability, reset, clear accumulator notes, and remove note |
| Accumulator | Right-click another square in a column that has a note and it becomes an accumulator note (right-click it again to take it out). Each time the sequence comes round to that step it plays the next one: the step's own note, then the accumulator notes above it going up, then any below it going down, then its own again. Accumulator notes are drawn smaller and dimmer; the one due next is bright. A reset starts every step from its own note |
| RATE | Divides or multiplies the clock: one step every 16, 8, 6, 4, 3 or 2 clocks, one per clock, or 2, 3, 4, 6, 8 or 16 steps per clock. Multiplied steps are spread across the time the last clock took, so they need two clocks to get going |
| STEPS | Sequence length, 1 to 16 |
| GATE | Gate length as a share of the time between steps. At 100% a note runs into the next one (tied), though TRIG still fires |
| RUN | Stops and starts it; stopped, clocks are ignored |

RUN, RATE, STEPS and GATE each have a CV input straight below them, and the small figure between shows what the setting comes to with the CV added. RATE covers its whole range over 10 V (so ±5 V from the middle reaches both ends), STEPS 15 steps over 10 V, GATE 100% over 10 V.

The RUN input takes a clock module's run output as it comes: a pulse on start, pulses on start and stop, or a gate held while running. A rising edge starts it, or stops it if the clock has been ticking steadily; an edge that arrives while the clock is stopped, or within 150 ms of it starting again, always starts. While the clock is stopped the RUN light is dim. A clock module's first clock, reset and run pulses can arrive in any order and the first clock still plays step one. The module menu can force one behaviour: trigger toggles, gate, or start pulse.

Other inputs: CLOCK (each pulse plays the next step, at the RATE) and RESET (the next step played is the first, and the clock division starts again). Outputs: V/OCT, GATE, TRIG and VEL (0 to 10 V). Edits can be undone with Rack's undo. The module's menu has Clear sequence and Reset every step's settings; Rack's Randomize makes a pattern in the scale and octave on show.

Endebyrdnes holds eight such patterns. The grid and the bars under it show one of them, and every edit, Clear sequence and Randomize go into that one. The module's menu has Pattern, which puts one of the eight on show and chooses it to play, and Clear every pattern. ROOT, SCALE, STEPS, RATE, GATE and PLAY are one setting for all eight, and a change of root or scale moves the notes of all eight. When more than the first pattern is in use, the top corner of the grid names the pattern on show, and in red the one playing when that is another. The expander below gives the patterns buttons and jacks, and chains them.

### Expander: eight patterns

Endebyrdnes Expander is the buttons and jacks for Endebyrdnes's eight patterns: choose one by hand, by a voltage or by triggers, or chain them into one sequence of up to 128 steps. It is 8 HP wide. Place it so it touches the right-hand side of Endebyrdnes and it links by itself (the light by its name comes on). The patterns are kept by Endebyrdnes, so they stay in the patch if the expander is taken away.

| Control | What it does |
|---|---|
| 1 to 8 | Puts that pattern on show in the grid and chooses it to play. The button of the pattern on show is bright, others with notes in them are faint, and empty ones are dark. A red button is the pattern playing, when that is not the one on show; a blinking red one is waiting its turn. Right-click a button for Copy from, which lays another pattern into this one, and Clear this pattern |
| CHAIN | On, the patterns play one after another as a single sequence, from the first to LAST. PLAY acts on the whole of it: reverse runs it backwards, ping-pong turns at its two ends, and random and random walk move over every step of it. The buttons then only choose what is on show, the pattern playing is red, and PATTERN, PREV and NEXT are not read |
| LAST | The last pattern of the chain, 2 to 8, written under the knob. Each pattern in the chain is STEPS long, so with STEPS at 16 and LAST at 8 the chain is 128 steps |

| Jack | What it does |
|---|---|
| CHAIN | A gate: high is on. While a cable is in it the button is not read |
| PATTERN (input) | Chooses a pattern by voltage: 0 to 10 V in eight equal parts, so under 1.25 V is the first and 8.75 V or more the eighth. While plugged in, it decides, and the buttons only choose what is on show |
| PREV, NEXT | A trigger chooses the pattern before or after, round the ends, as a press of its button would |
| PATTERN (output) | The pattern playing: 0 V for the first and 1 V more for each after it, to 7 V for the eighth |
| END | A trigger as a pattern ends, on the clock that begins the next |
| CHAIN END | A trigger as the whole chain ends. With CHAIN off it fires with END |

A newly chosen pattern waits for the pattern playing to end, and takes over on its first step. Choosing another while one waits replaces it, and choosing the pattern that is playing takes the wait back. While Endebyrdnes is stopped, or before its first step, there is nothing to wait for and the change is at once. Endebyrdnes's menu has A new pattern takes over at the next step: with that on, a change is at once and carries on from the same step number, so a change in the middle of a bar stays in time.

- Forward and in reverse, a pattern ends where it comes round. Ping-pong, random and random walk have no such place, so there a pattern is STEPS steps played, and END fires every STEPS steps; CHAIN END likewise counts the steps of the whole chain.
- With the expander in place, RESET goes back to the first pattern as well as the first step, and a pattern waiting its turn is forgotten. With a cable at PATTERN the voltage still chooses the pattern. What is on show stays as it is.
- Follow the pattern playing, in Endebyrdnes's menu, moves the grid to each pattern as it starts to play.
- Each pattern counts its own passes, so its accumulator notes and its ratchets on every Nth pass are not moved on while another pattern plays.
- Turning LAST down past the pattern playing starts the chain again at the next clock. Switching CHAIN off leaves the pattern playing to finish, and the pattern on show then takes over.
- The expander is one audio sample behind Endebyrdnes, each way (about 0.02 ms).
- Without the expander, or with it bypassed, Endebyrdnes plays the pattern last chosen, there is no chain, and RESET leaves the pattern where it is.

## Hearm: industrial drums

Hearm is four drum voices side by side (a kick, a snare, a hat and a metal voice) with a step sequencer to play them on the left. (The name is Old English for harm.) Each is a simple source followed by damage, after the way industrial drum sounds were made: plain drum machine and sampler sounds, overdriven and played back at low sample rates.

| Voice | What makes the sound | Its three own controls |
|---|---|---|
| KICK | A sine oscillator whose pitch drops after the hit | BEND: how far it drops (up to five octaves). SNAP: how long the drop takes. SHAPE: sine to square |
| SNARE | A drum body (two tuned modes) and band-passed noise | NOISE: body to noise. TONE: where the noise sits. CLAP: splits the attack into three bursts |
| HAT | Noise that is renewed only so many times a second, and a cluster of six squares, through a resonant high-pass filter | WARP: noise to squares. FILTER: the cutoff. RESO: its resonance |
| METAL | Two pairs of sine oscillators, the second of each pair bending and ring-modulating the first | RATIO: the second oscillator's multiple of the first (0.5 to 8). FM: how hard it bends the first, most at the strike. RING: ring modulation |

Every voice also has:

| Control | What it does |
|---|---|
| TUNE | Two octaves either way. On the hat, tuning down makes the noise coarse and pitched |
| DECAY | How long the hit rings, from a tick to several seconds |
| DRIVE | A lopsided overdrive after the envelope, so the tail cleans up as it dies away |
| RUST | Holds the sound to a low sample rate (32 kHz down to about 350 Hz) and a few bits (14 down to 5), with nothing smoothing the steps. Right-click the knob to make it a chorus, a flanger, a phaser or a worn tape instead (see below) |
| LEVEL | The voice's loudness, in the mix and at its own output |
| PAN | Where the voice sits in the stereo mix. A new module has them spread a little, as a kit is seen from the front: kick in the middle, snare just right of it, hat to the right, metal to the left |
| SOLO | With any solo on, only the soloed voices are heard, at the mix and at their own outputs. The others keep playing underneath, so they come back mid-hit |

Each voice also has a random loop, in the third column of its knobs, which makes one voice sound like several instruments taking turns. Every hit takes the next step of the loop, and each step holds two numbers drawn at random: one pushes a setting up or down for that hit, the other decides whether the hit is left out.

| Control | What it does |
|---|---|
| RANDOM | How far each step pushes the chosen setting. At 0 the loop changes nothing; at full it can cross the setting's whole range (two octaves either way on TUNE) |
| The knob under RANDOM | What is pushed: TUNE, DECAY, any of the voice's three own controls, DRIVE, RUST or LEVEL. Its name above the knob, in red, is the one chosen |
| The knob under that | How many hits before the loop comes round: 2 to 8, 10, 12, 16, 24 or 32 steps, or FREE, where every hit is a new draw. Shortening the loop throws away the steps beyond its new end, so lengthening it again brings new ones and keeps the start; going to FREE throws all of it away |
| SKIP | The share of triggers left out. In a loop the same steps are left out each time round, and turning it up only takes more away. The HIT button always sounds |
| NEW | Draws a whole new pattern for the voice |

The loops count hits, not time, so a loop as long as the number of hits in a bar repeats with the bar. A trigger at RESET (with the sequencer's jacks) sends every voice's loop back to its first step. The patterns are saved with the patch.

The fourth column of a voice's knobs is what bends it, filters it and holds it. Each of these does nothing where a new module has it.

| Control | What it does |
|---|---|
| FM | How hard the voice to the left bends this one, at audio rate, the way one operator of an FM synth bends another: it pushes the voice's oscillators forward and back, up to two cycles either way at full, which fills the sound with new partials and leaves its pitch where it was. The knob moves slowly at first, so the first quarter is a roughening and the top half is a different instrument. The kick, with nothing to its left, is bent by the metal. The neighbour is heard after its envelope and before its DRIVE, so the bending dies away as the neighbour does, and a neighbour with its LEVEL at zero still bends. It is the oscillators that are bent: the snare's noise and the hat's noise are left as they are |
| CUTOFF | A low-pass filter on the voice, a little resonant, after its envelope and before its DRIVE. The knob is where it rests, from 60 Hz up; at the top the filter is out of the path |
| CLICK | How far each hit throws that filter open, up to the top, and how long it takes to fall back: 5 ms for a small click, 150 ms at full. A harder hit (by ACC) opens it further. With CUTOFF low, every hit is a bright click on a dark body. It does nothing while CUTOFF is at the top |
| HOLD | On, the voice sounds for as long as its TRIG jack or HIT button is held, and dies away by DECAY when let go. A short trigger still plays a plain hit. The sequencer's steps are short and are never held |

What is held is the voice after its attack. The kick's pitch has dropped and it stays at the bottom: a sine or square at the pitch TUNE says, so with a keyboard's pitch at its TUNE jack and its gate at TRIG it is a bass voice. The snare's noise goes on after its drum body has rung once. The hat stays open and closes when let go. The metal's two pairs go on ringing against each other. A held voice still goes through DRIVE, RUST, the faults and DUCK. It draws on the sag's supply once, at its start, and its TRIG output sends one pulse.

RUST's knob can be something else. Right-click it, or use the voice's entry in the module's menu, to choose RUST, CHORUS (two short delays wandering a few milliseconds apart), FLANGE (one very short delay, swept and fed back on itself), PHASE (four all-pass stages, swept and fed back) or AGE (a worn tape). The knob is then how much, and its name on the panel changes, in red. CHORUS, FLANGE and PHASE sweep slowly and start their sweep again at every hit, so hits match. A voice has one of the five at a time, and the random loop's RUST setting pushes whichever is chosen.

AGE is the dull, soft damage where RUST is the bright, hard one. The top is filtered off, from 20 kHz with the knob just open down to 1.5 kHz at full. The sound leans on a tape's soft ceiling, which rounds its peaks and brings its quiet parts up, by as much as twice at full. Its pitch wavers, slowly and with a quicker flutter on top, by up to half a semitone either way at full; the tape runs only while there is sound on it, so each hit meets the waver somewhere new and no two are quite alike. And there is hiss, which comes up with the hit and dies with it. A voice through AGE is a few milliseconds late at full (4 on average), as it is a moment's length of tape.

Jacks, per voice: TRIG, ACC (0 to 10 V, read at each hit: how hard it lands, which sets both its loudness and how hard it meets the overdrive; full with nothing plugged in), CHOKE, CV for TUNE (1 V/oct), DECAY and the first of the voice's own controls (10 V covers the whole knob), IN, and three outputs on the plate at the bottom of its column.

A trigger at CHOKE shuts the voice within 5 ms, whatever its DECAY, without starting a new hit: a long open hat shut by a pedal, or a held voice cut dead. Patched from another voice's TRIG output, one voice silences another. It shuts what is already ringing; a hit that arrives together with the choke still plays.

IN takes a sound from outside and puts it through the voice. It joins the voice's own sound ahead of the envelope, so nothing is heard until the voice is hit, and then it meets everything the voice has: CUTOFF and CLICK, DRIVE, RUST and the faults. On the snare it goes through the same band as the noise, so TONE tunes it; on the hat through the high-pass, so FILTER and RESO shape it. 5 V is as loud as the voice's own sound. Right-click the jack to leave the voice's own sound out while a cable is there: the voice is then a drum-shaped burst of whatever is patched in, and with HOLD on it is a gate that sags and drops out.

Of the outputs, OUT is the voice alone (mono); plugging in takes it out of the mix. TRIG sends a 10 V pulse of a millisecond each time the voice is hit, whether by its TRIG jack, the sequencer or its button, and only for hits that sound: SKIP, the mutes and MISFIRE (its late and doubled hits included) have all had their say. So it carries the pattern as it is actually played, for driving other modules. A voice silenced by another's solo still sends its triggers. RND is the random loop as a voltage: the number the loop drew for the last hit that sounded, -5 to 5 V, whatever RANDOM is set to. It steps at each hit and comes round with the loop, for moving something outside in step with the voice. The HIT button plays the voice by hand and lights with each hit.

The mix carries every voice whose own output is not in use, so a voice can be taken out for separate treatment. Plug into L/MONO alone for the mix in mono; with R plugged in as well it is in stereo and the PAN knobs apply. FILTER and WIDTH are a band-pass filter on the mix, before the overload. FILTER is the middle of the band, 20 Hz to about 20 kHz; the CV jack beside it is 1 V/oct. WIDTH is how much either side of that is let through, from half an octave to everything: at full, which is where a new module has it, the filter is off. Its CV jack adds to the knob (10 V is its whole range), so with the knob at full a negative voltage brings the filter in. The band grows resonant as it narrows, and its level is brought back so the middle of the band comes out about as loud as it went in. The voices' own outputs are not filtered.

OVERLOAD overdrives the whole mix, and the mix outputs lean towards a ceiling of 10 V instead of going past it. The CV jack beside it adds to the knob: 10 V is its whole range.

DUCK makes each kick push the other three voices down, in the mix and at their own outputs: at full they are silent at the moment of the kick. RECOVER is how long they take to come back (20 ms to 2 s). A softer kick (by ACC) pushes less, and a kick left out by SKIP pushes nothing. The push follows the kick's trigger, not its sound, so it still works with the kick's LEVEL at zero.

### Faults

Three ways for the machine to go wrong, each with a knob that does nothing at zero. They act on the voices, so they are heard at the voices' own outputs as well as in the mix. The column reads from the top: SAG with its SUPPLY meter and REFILL under it, then MISFIRE and DROPOUT, then the AMOUNT jack and the ACTIVE light, which shows when any fault is at work.

| Control | What it does |
|---|---|
| SAG | Every hit draws on a supply the four voices share (the kick most, the hat least), and the supply fills again in about a second. While it is low the voices play lower, shorter and quieter, so a busy pattern starves itself and a sparse one stays healthy. At full, an empty supply is an octave down |
| SUPPLY (meter) | The sag's supply as the voices feel it: every segment lit is full, it empties from the top, and the last two segments are red |
| REFILL | With this on, the sag's supply is full again at the start of every bar (the sequencer's eight steps; in a chain, each of the four patterns), so every bar starts the same. The first step's own hits then draw on it as usual. Off, it fills only with time |
| MISFIRE | The share of triggers that go wrong, each in one of three ways: late (by 5 to 45 ms), twice (a second, softer hit 20 to 70 ms behind), or weak. It never repeats, unlike SKIP. The HIT buttons always play true |
| DROPOUT | A bad contact on each voice's output: it cuts out for a moment and comes back, crackling as it goes and as it catches. Further round is more often and for longer; at full a voice is out about half the time |
| AMOUNT (jack) | While plugged in, 0 to 10 V scales the three knobs together, so a gate turns the faults on and off and an envelope or LFO fades them in. At 0 V nothing goes wrong |

### The sequencer

On the left of the panel: four patterns of eight steps, with a lane of eight buttons for each voice. Press a button to set a step, and again to take it off. A set step is lit; the step playing is red. Right-click a button to give the step a ratchet (see below).

| Control | What it does |
|---|---|
| PATTERN (four buttons) | Chooses which pattern plays. The lanes show that pattern, and presses go into it. The one on show is bright, others with steps in them are faint, empty ones are dark. Right-click a button for Copy to the next empty pattern |
| CHAIN | On, the four patterns play one after another as a single pattern of 32 steps. The pattern buttons then choose which eight steps are on show for pressing (the one playing is red), and PREV, NEXT and PATTERN are not read. Switched off, the pattern on show is the one that plays |
| RUN | Starts and stops the sequencer. It is dim while running with its clock stopped |
| RATE | Divides or multiplies the clock, from one step every 16 clocks to 16 steps per clock. Its setting, with the CV added, is written above it |
| SWING | Holds back every second step (2, 4, 6 and 8), counted as drum machines count it: 50% is even, about 66% is a triplet feel, 75% is half a step late. The delay is a share of the time between the clock's steps, so it follows the tempo and the RATE. Triggers at the TRIG jacks are not swung |
| REC | On, while the sequencer runs, hits played by hand are kept: a press of a voice's HIT button, or a trigger at its TRIG jack, sets the nearest step of the pattern playing, and is heard as it is played. A hit up to halfway to the next step belongs to the step playing, and after that to the next one, which then does not play it a second time. With SWING on, halfway moves with the swung steps. Steps are only added; taking one off is a press of its button. The light is dim while the sequencer is stopped, when nothing is taken down |
| SHIFT (two buttons) | Moves the pattern on show a step earlier, by the left button, or a step later, by the right. Every step of every lane moves one place with its ratchet, and the step that falls off one end comes round to the other. A lane with a length of its own goes round that length, and any steps set past its end stay where they are. Only the steps move: the sequencer plays on from where it is. The module's menu has the same two as entries |

| Jack | What it does |
|---|---|
| CLOCK | Each pulse plays the next step, at the RATE. The sequencer has no clock of its own |
| RESET | Goes back to the first pattern: the next clock plays its first step, and a pattern waiting its turn is forgotten. The random loops go back to their first steps too. With a cable at PATTERN, the voltage still chooses the pattern |
| RUN | A clock module's run output, as it comes: a start pulse, start and stop pulses, or a gate. The module's menu can force one behaviour: trigger toggles, gate, or start pulse |
| RATE | CV for the rate: 10 V is the knob's whole range |
| PREV, NEXT | A trigger chooses the pattern before or after, round the ends |
| PATTERN | Chooses a pattern by voltage: 0 to 10 V in four equal parts, so under 2.5 V is the first and 7.5 V or more the fourth. While plugged in, it decides |
| MUTE (one per voice) | While high, the sequencer's steps for that voice are left out. Its lane dims. The voice's own TRIG jack and HIT button still play it |

A newly chosen pattern takes over at the next step, carrying on from the same place in the bar; the module's menu can make it wait until the pattern playing ends, and then the waiting pattern's button is red. The menu also has Copy this pattern to, Clear this pattern and the two shifts that the SHIFT buttons do, and an entry for each voice with its lane's settings, what its RUST knob is and what its IN does. Rack's Randomize fills the pattern on show.

Each lane can go round on its own. Right-click a lane's name, at the left of its buttons, for two settings:

| Setting | What it does |
|---|---|
| Length | 1 to 8 steps. The lane comes round after that many while the others carry on, so the lanes drift against each other and meet again: lanes of three, five and eight steps meet every 120. The steps past a lane's length are kept, and shown faint |
| Takes | Every step, or every second, third or fourth. A kick lane taking every fourth step makes its eight steps a pattern four times as long, under hats that go round four times |

A step can sound more than once: a ratchet. Right-click a step's button and choose how many times it sounds, from once to eight times. Choosing more than once sets the step. The hits fall evenly through the step's own time, the first where the step would have been, so a step set to four is four hits a quarter of a step apart and the next step comes in time after them. The number is shown as pips over the button, in rows of four.

- Every hit of a ratchet is a hit like any other. It takes the next step of the voice's random loop, so RANDOM can push each one differently and SKIP can leave some out; MISFIRE can spoil it; it draws on the sag's supply; on the kick it ducks the other voices; and each sends its pulse at TRIG. ACC is read at each, so an envelope there gives a roll its shape.
- With SWING, the step that is held back is shorter and the one before it longer, and each fits its hits into the time it has.
- In a lane that takes every second, third or fourth step, a step lasts that many of the clock's, and its hits are spread through all of it.
- A step keeps its number while it is off, with its pips dim, and has it again when it is set. Clearing a pattern puts every step back to once, copying a pattern takes the numbers along, and the module's menu has Take the ratchets off this pattern. REC and Rack's Randomize set steps and leave the numbers as they are.
- A MUTE, a stop or a RESET part way through a step leaves the rest of its hits out. The spacing comes from the time between the clock's last two steps, so the very first step after the clock starts sounds once. Hits are never closer than 2 ms: at a pace where they would be, fewer are played.

A lane with either set has its settings written under its name in red (1-5 for a length of five, /2 for every second step), and each lane's red light shows its own place. RESET brings every lane back to its first step. Such a lane keeps its own place whichever pattern is playing, so in a chain it reads its next step from the pattern the chain has reached. REC puts a hit on the lane's own nearest step.

The voices' TRIG jacks work alongside the sequencer, so triggers from elsewhere can be added to a pattern or used instead of it. Sequenced hits go through the random loops, SKIP and ACC like any other hit. The patterns, and each lane's length and division, are saved with the patch.

### Expander: one more drum voice

Hearm Expander is a fifth drum voice for Hearm, and a sixth, and so on up to twelve: each expander is one voice, of a choice of eight, with a lane of its own in Hearm's sequencer. It is 7 HP wide. Place it so it touches the right-hand side of Hearm, or of another expander that does, and it links by itself (the light by its name comes on). Up to eight stand in a row.

The voice's name is on the small screen at the top. Click the screen for the next voice, or right-click it for the list. Three of the knobs are the voice's own, and their names on the panel change with it.

| Voice | What makes the sound | Its three own controls |
|---|---|---|
| STRUCK | A thing hit: eight modes, each a sine dying away at its own rate. 110 Hz with TUNE at rest; DECAY is 40 ms to 12 s | STUFF: what it is made of. In wood the higher modes are gone within milliseconds; in metal they ring nearly as long as the lowest. SHAPE: where the modes lie, from a bar through a skin to a plate. BLOW: what it is hit with, felt to a hammer. Felt hardly starts the higher modes. Past the middle the blow is hard enough to bend it: the pitch starts up to five semitones sharp and settles, and the strength moves up into the higher modes after the strike |
| GRIT | Many small things: from 3 to about 400 grains scattered through the hit, each a short burst through a filter near 1.2 kHz. DECAY is how long the scatter lasts, 10 ms to 6 s | THICK: how many grains. GRAIN: what each is, from a click through a tick of noise to a ping. FALL: how they are spread. To the left they thin out from the start, as gravel settles; in the middle they are even; to the right they gather towards the end. The first grain is always on the trigger |
| ARC | A fault in the mains: a hum at 50 Hz with sparks on it. DECAY is 20 ms to 5 s | BUZZ: the hum's edge, from a sine through a rectifier's rasp (which sounds an octave up) to a hard buzz. SPARK: crackle, each spark a click ringing high up; they jump where the hum is at its height. FLICK: the arc lets go and catches again, a ragged stutter at full |
| MOTOR | A sound made of its own rhythm: a run of pulses, 40 a second with TUNE at rest and from 4 to 400 across the knob. Slow, it is a rhythm inside the hit; fast, a pitch. DECAY is how long it runs, 30 ms to 8 s | RUN: which way its speed goes. To the left it runs down to a stop, in the middle it holds, to the right it spins up from a standstill. AIR: what each pulse is, from a hard tick through a dull knock to a breath. TEETH: some pulses weak and some missing, as a wheel with worn teeth, the same ones each time round |
| BOX | The small sounds of a rhythm box. DECAY is 10 ms to 2 s | KIND: rim, clave, cowbell, tambourine, guiro or maracas (the knob's tooltip says which). TONE: a low-pass filter, dull to bright. BODY: how much is the ringing part and how much the click at its front |
| DUST | A click, and the noise under a record. The click goes through a filter at 2 kHz | RING: how much the filter rings, from a bare click to a ping at TUNE whose length is DECAY (up to 1.5 s). DUST: a bed of crackle and hiss under it, from none to thick. OPEN: what a hit does to the bed. Left of the middle each hit pushes the bed down for a moment; right of it the bed is shut and only a hit lets it through, for as long as DECAY |
| THUD | A blow heard from far off: a low boom, about 50 Hz with TUNE and WEIGHT at rest. DECAY is 60 ms to 6 s | FAR: distance. Near, it has a knock and some top; far, its front is slow (up to 60 ms), its top is gone (down to 150 Hz) and it arrives late (up to 60 ms). ROOM: the space it is in, a few early echoes and a short tail, none to a large hard room. WEIGHT: how low it sits, from a knock on a door (84 Hz) down to something felt more than heard (34 Hz) |
| SAMPLE | One sound of your own, from a WAV or AIFF file. TUNE is the speed it plays at, two octaves either way. DECAY fades it, 10 ms to 30 s, and at the top does not fade it at all | START: where in the file the hit begins. SPAN: how much of the file from there is played. DROP: the speed falls through the hit, to a stop at full, as a tape does when it is stopped |

Beside those three, every voice has TUNE, DECAY, DRIVE, RUST and LEVEL, which are the same as on a voice of Hearm's, and a PAN knob and HIT and SOLO buttons.

- Changing the voice leaves the knobs where they are. The module's menu has Put the knobs where this voice rests, which sets TUNE, DECAY and the voice's three to a plain version of it.
- RUST's knob is RUST, CHORUS, FLANGE, PHASE or AGE, by right-click, as on Hearm. BOX, DUST, THUD and SAMPLE start with it as AGE and the other four as RUST; once it has been chosen by hand, changing the voice leaves it alone.
- DUST's bed is not a hit. It sounds while Hearm's sequencer runs and is silent while it is stopped, so it starts and stops with the pattern. CHOKE shuts the click and leaves the bed.
- SAMPLE is mono: the two sides of a stereo file are added. Load a sample is in the module's menu while SAMPLE is chosen, and on the screen's right-click. The patch keeps where the file is and not the sound itself, so a file that has been moved is named in the menu as missing and the voice is silent until it is back. With no file the voice's name on the screen is dim.

| Jack | What it does |
|---|---|
| TRIG | Plays the voice |
| ACC | How hard the hit lands, 0 to 10 V, read at each hit; full with nothing plugged in |
| CHOKE | A trigger shuts the voice within 5 ms |
| TUNE | 1 V/oct, added to the knob |
| MOD | 0 to 10 V is the whole of a knob's range, added to it. It goes to the first of the voice's own knobs. MOD goes to, in the module's menu, sends it to any of the eight instead, and the jack then has that knob's name over it, in red |
| MUTE | While high, the lane's steps are left out. TRIG and HIT still play the voice |
| OUT | The voice alone. Plugging in takes it out of Hearm's mix |
| TRIG (output) | A 10 V pulse of a millisecond for each hit that sounds |

The lane is the column of eight buttons, the first step at the top. It is one more lane of Hearm's sequencer and does what Hearm's lanes do:

- It has eight steps in each of Hearm's four patterns. The buttons show and set the pattern Hearm has on show; a set step is lit, and the step playing is red.
- Right-click a step for a ratchet, once to eight times. The number is shown as pips beside the button.
- Length and Takes are in the module's menu, and are written beside the voice's name on the screen when either is set (1-5, /2).
- Hearm's clock, RATE, RUN, RESET, SWING and CHAIN, and a pattern waiting its turn, are all followed.
- With Hearm's REC on, a hit played at the expander's HIT button or TRIG jack is put on the lane's nearest step.
- Copy this pattern to, Clear this pattern and Take the ratchets off this pattern, in Hearm's menu, act on the expanders' lanes too, and so does Copy to the next empty pattern on Hearm's pattern buttons. Hearm's SHIFT buttons move the expanders' lanes with its own, each round its own length; an expander that is bypassed is not moved. A pattern with steps only in an expander's lane counts as one with steps in it.
- The lane, its ratchets, its length and its division are the expander's own and are saved with it. Duplicating an expander duplicates its part, and moving it along the row moves its part with it. Clear the lane is in its menu.

The voice has its place in everything of Hearm's that the four voices share:

| Of Hearm's | What the expander's voice does |
|---|---|
| The mix | It is in it, placed by its PAN, unless a cable is at its OUT. So the mix's FILTER, WIDTH and OVERLOAD act on it |
| SOLO | There is one solo across all twelve voices: with any on, on Hearm or on an expander, only the soloed voices are heard |
| DUCK | Each kick pushes it down, in the mix and at its OUT. Stands outside the duck, in the expander's menu, leaves it alone: for a second kick, say |
| SAG | Every hit draws on Hearm's supply (THUD most, DUST least), and a low supply plays it lower, shorter and quieter |
| MISFIRE | Its triggers go wrong by Hearm's knob, each expander by its own dice. Its HIT button plays true |
| DROPOUT | Its output has the bad contact, by Hearm's knob |
| AMOUNT, REFILL and the ACTIVE light | As for Hearm's own voices |

- An expander is one audio sample behind Hearm, and its sound reaches Hearm's mix one sample after that (about 0.02 ms each way), whatever its place in the row. Expanders play on the same sample as each other.
- What a voice of Hearm's has and this has not: FM, CUTOFF and CLICK, HOLD, the IN jack and the random loop. Hearm's FM stays a ring of its own four voices.
- Rack's Randomize and Initialize act on the module they are chosen from. Hearm's leave the expanders alone. An expander's Randomize fills its lane in the pattern on show; its Initialize empties the lane, takes the sample out and puts the voice back to STRUCK.
- A ninth expander in the row, or one with no Hearm at the left end of its row, or with Hearm bypassed, is a drum voice on its own: its light is dark, its lane is dark and does nothing, and it is played from TRIG, ACC and HIT and heard at OUT, with no faults and no duck. DUST's bed then sounds all the time. A bypassed expander in the row is silent, and those beyond it still reach Hearm.

## Resonans: a resonator that plays in tune

Resonans is a resonator: three tuned strings that sound takes on the pitch of when it is played through them, and that can be struck to play as a voice. (The name is Norwegian for resonance.) It follows 1 V/oct: in its tests every C from C0 to C8 is within 0.04 cents of the pitch asked for, and its harmonics are within half a cent of the note's own multiples.

Each knob in the three rows has its jack directly underneath it.

| Control | Does |
|---|---|
| TUNE, and V/OCT under it | The pitch of the first string, ±3 octaves around C4; 0 V at V/OCT is C4 |
| CHORD | Where the second and third strings sit above the first: Unison, Octaves, Fifths, Fourths, Major, Minor, Sus 2, Sus 4, Seventh, Minor 7th, Diminished or Cluster. The name is shown in red; 10 V at its jack steps through the whole list |
| NOTES | Off, a note at V/OCT is three strings in the chord, and every string moves to each new note. On, it plays single notes as a piano or a guitar does: each strike takes a string of its own (there are eight), which keeps the note it was struck at, so a line rings over itself. A note still ringing is struck again on its own string; otherwise the next silent string is taken, or the quietest if all eight are ringing. A gate at TRIG held for more than 20 ms damps its string when it ends, in about a seventh of a second; a short trigger leaves it to ring for as long as DECAY says. CHORD is then not used, and the panel shows `8 STRINGS` in its place |
| DETUNE | Pulls the second string sharp and the third flat, up to 50 cents |
| DECAY | How long a ring lasts: the time to fall by 60 dB, from 50 ms to 30 s, the same for low notes and high. At full it never dies |
| DAMP | Which part of the ring dies first. In the middle, none. To the left the top dies first: bright and wiry to dull and soft. To the right the note itself dies first and leaves its fourth harmonic, two octaves up, ringing in tune |
| DRIVE | An overdrive inside the loop, so it bites again on every trip round. A driven ring still falls at the rate DECAY sets, and under HOLD it stays |
| RUST | Keeps only so many steps of each period (64 down to 3) and so many bits (14 down to 6). The steps are tied to the pitch, so what they add is in tune |
| MIX | Dry to wet |
| STRIKE, and TRIG and VEL under it | A trigger at TRIG strikes the strings; its height is how hard (10 V is full). With a cable at VEL, that says how hard instead, 0 to 10 V, read as the trigger rises, and the trigger's height no longer counts: so a gate and a velocity from a keyboard, a sequencer or Folm play it. A softer strike is duller as well as quieter, as a hammer that meets the string slowly stays on it longer: the note itself is as loud as the strike is hard, and what lies above it falls further (at half strength the eighth harmonic is some 9 dB further down than the note). A full strike is not dulled at all, and a thump, being as dull as a strike gets, is only quieter. The knob is the sound of the strike: a dull thump, through a click, to a period of noise (a pluck) |
| PLACE | Where on the string it is struck, from a sixteenth of the way along to the middle. A string struck part-way along has none of the harmonics that are still at that place: a quarter of the way along, no fourth or eighth; in the middle, no even ones at all, which is hollow and round; near the end, thin and bright. Fully left it is nowhere in particular, and no harmonic is missing; the first eighth of the knob brings the place in |
| BOW | Keeps the strings sounding, this loud, with no strike and nothing coming in: it swells in a fraction of a second, holds, and when it is turned down the ring dies as DECAY says. STRIKE sets its sound: a thump is flute-like, a click reedy, noise breathy. An envelope at its jack plays swells |
| PREPARE | Puts something on the strings. To the left, a bridge they buzz against: the louder the ring, the higher the buzz, and it falls as the ring dies until the strings no longer reach. To the right, something loose lying on them, which the strings throw off and which knocks them where it lands: a rattle that only speaks when the ring is loud enough. What it is doing is shown in red |
| HOLD, and GATE under it | Keeps what is ringing and shuts the way in, strikes included |
| SPREAD | With both outputs in use, how far apart the strings sit: the first in the middle, the others either side |
| The row of lights | One for each string, the first on the left |

With two or more channels at V/OCT there is one string for each (up to eight), at that channel's own pitch, so a chord from a sequencer or keyboard is heard exactly; CHORD is then not used, and the panel shows the number of notes in its place. A polyphonic TRIG cable strikes each string by its own channel, and a polyphonic VEL cable says how hard for each by its own; one channel at VEL is for all of them. Folm's V/OCT, GATE and VEL into V/OCT, TRIG and VEL play the strings as a hand would, each note as hard as it was struck.

With NOTES on and a chord at V/OCT the strings are one for each channel as before, and each is damped when its own gate ends (or all of them, with one gate for all): so Folm's GATE holds each note for as long as its finger does. With NOTES on and nothing at TRIG, the one string follows V/OCT, for sound played through it and for the bow; the bow, and what comes in, go only to the string last struck. A pitch that arrives up to 2 ms after its trigger still belongs to that note.

A bowed string is at exactly the pitch asked for, like a struck one. The buzz and the rattle wear a ring down while they sound, as they would a real string; the bow, or HOLD, keeps it up.

Plug into L / MONO alone for everything in mono. Nothing far under a string's note is let into it, so the wet sound is only what rings; the dry sound is untouched. Each string is held under 6 V by a soft ceiling in its loop, and nothing but the bow makes a ring larger.

## Blandan: ultrawide mix degrader

Blandan is a mixer of twenty-four strips, each stereo or mono as it is patched, 112 HP wide. (The name is Old English: to blend, to mix.) Clean, it changes nothing it was not asked to: in its tests what goes into a strip comes out to the sample. Its difference is that every strip can be worn in four ways of its own, and the desk has faults of its own.

Every strip is the same. From the top:

| Control | Does |
|---|---|
| IN L, IN R | The strip's inputs. One cable, in either, makes it a mono strip |
| VCA | CV for the level, 0 to 10 V |
| CV | A second CV input. Right-click it to point it at PAN, a send, a cut, or one of the four wear knobs; what it is pointed at is written under it. 10 V is the whole of the knob |
| LOW CUT, HIGH CUT | A high-pass up to 1 kHz and a low-pass down to 1 kHz, each off when fully down |
| DRIFT | The strip's level and place wander, slowly and at random |
| WOW | Its pitch wobbles as tape does, up to 25 cents either way |
| HEAT | Tape pushed hard: fuller, duller at the top, and hissing a little |
| DIRT | Scratchy controls, which crackle when the fader, pan or sends are moved, and bad contacts, which cut the strip out for a moment now and then |
| SEND A, SEND B | How much of the strip goes to each send |
| PAN | Where it sits, or the balance of a stereo strip |
| The fader, MUTE, SOLO | Level from nothing to +6 dB (0 dB three quarters of the way up); the fader's light shows what is passing it |

On the right, the desk:

| Control | Does |
|---|---|
| WEAR, and its CV | How much of every strip's drift, wow, heat and dirt is let through. At nothing the desk is clean whatever the strips say |
| BLEED | The top of each strip's sound leaks into the strips either side, so a muted strip is not quite silent |
| SAG | The desk's supply gives way under a loud mix, and comes back when it is quiet. The bar under the knob shows it |
| SEND A, SEND B, RETURN A, RETURN B | Two stereo sends and their returns. A return's left jack alone goes to both sides. Each return has a LEVEL, and a CV jack beside it that works as a VCA over the knob: 0 V shuts the return, 10 V is all the knob gives, so a loop that is feeding back can be closed with a gate or an envelope |
| SCENE, STORE, GLIDE, and CV | Eight stored mixes. STORE writes the desk to the scene shown; turning SCENE, or a voltage at its jack (1 V a scene), moves the faders and knobs themselves to the mix there over the GLIDE time. A voltage between two scenes gives the mix between them |
| DUCK | Everything else dips under one strip, chosen in the module's menu |
| OVERLOAD | The mix driven into a soft limit |
| MASTER, and MASTER CV | The output level, with a meter for each side. The CV jack works as a VCA over the fader: 0 V shuts the mix, 10 V lets through all the fader gives, and with no cable the fader alone sets it |

While any strip's WOW is up, every strip is held back by the same 6 ms so that they stay in step. The module's menu also sets each send to be taken before or after the fader.

With a Stilk standing against either side, every strip, both returns and the mix can be recorded to files of their own: see [Stilk](#stilk-a-stem-recorder-that-stands-beside-blandan).

## Brecan: three-band distortion that starves, sags and feeds back in tune

Brecan is a distortion, 30 HP wide. (The name is Old English: to break.) The sound is split into three bands and each is driven by a circuit of its own choosing; a band with no drive comes through untouched, so the low end can stay whole under a wrecked top. Round the three: a supply that can be starved, a feedback loop that sounds a note and follows 1 V/oct, and a follower that lets the playing, or another signal, move the drive.

| Control | Does |
|---|---|
| INPUT | Gain ahead of everything, -12 to +36 dB |
| DRIVE | Drive for all three bands at once, added to each band's own. A new module starts with it at 30% |
| SPLIT LOW, SPLIT HIGH | Where the bands divide: 40 to 800 Hz, and 800 Hz to 10 kHz. Each split falls at 48 dB an octave, and the three bands add up level |
| LOW, MID, HIGH | Each band's own drive. At nothing (and with DRIVE at nothing) the band is not touched. The light beside it shows it clipping |
| LEVEL | The band's share of the sum, from nothing to +6 dB |
| The button under LEVEL | Steps through the band's circuit, named in red: WARM (soft and uneven, lows held back), HARD (flat-topped and tight), FUZZ (two stages, gated, spitting as a note dies) or FOLD (the wave turned back on itself, for single oscillators) |
| SOLO | The band alone, driven sound only |
| STARVE | Runs the supply down: squashed, then sputtering, then quiet passages cut out |
| SAG | Loud playing pulls the supply down, and it blooms back after. The bar shows what is left of the supply |
| AMOUNT | Feedback round the circuits. Low, it rings at a note; higher, it holds itself up and can be played with nothing coming in (from about 65% at the DRIVE a new module starts with, and from less with more drive) |
| TUNE, and V/OCT | The loop's note, ±3 octaves around C4 (it starts at C3); 0 V at V/OCT is C4 with TUNE in the middle. The small screen under the knobs shows the note the loop sounds, how many cents it is from that note, and its frequency: lit while the loop is on, dim while it is not |
| DAMP | How closely the loop is held to its note: open, a scream; closed, nearer a hum |
| INVERT | Turns the loop over: an octave lower, and hollow |
| ENV | How far the follower moves the drive. Right: loud playing drives harder. Left: it backs off, so a hit is clean and its tail is driven |
| SPEED | How slowly the follower falls, 10 ms to 2 s |
| SIDECHAIN | Another signal for the follower to listen to in place of the input |
| MIX, OUTPUT | From the undriven sound to the driven, and the level out |
| The row of CV jacks | Each is the CV for the knob at the top of its column, 10 V the whole knob. A negative voltage at a band's jack takes away from the DRIVE for all |
| ENV (output) | The follower's own voltage, 0 to 10 V |

The loop is held in tune by listening to itself: in its tests every C from C1 to C6 is within 1.2 cents in all four circuits. In FUZZ, which lets go of anything quiet, the loop wants a note to wake it.

Every circuit runs at 4 times the sample rate; the module's menu has 2 times (lighter) and 8 times (cleanest, for high sounds driven hard). The module holds the sound back by 16 samples. One cable, in IN L, makes it mono and both outputs carry the same.

## Snæd: sample mangler

Snæd plays and chops one sample, 36 HP wide. (The name is Old English: a piece cut off.) A trigger plays a stretch of the sample; the same stretch can be read as grains, whose order is a random pattern that repeats until you ask for another, and whose rate can be free, a division of a clock, or a note. Whatever is played wears the sample where it was played. Eight stretches of the sample can be kept, each under a key, and chosen by hand or by a voltage.

Load a WAV or AIFF file from the module's menu, or drop one on the panel. The screen shows the whole of it: bright where it will be played, ticks along the top at the hits found in it, a red line where it is playing and short red marks where each grain is reading, a red stain where it is worn, and a number where each selection begins. Dragging across the screen sets START and LENGTH. With every other knob where it starts, and a file at Rack's own sample rate, what comes out is the file, to the sample.

| Control | Does |
|---|---|
| START, LENGTH | Where playing begins and how much is played, each with a CV jack |
| The eight keys under the screen | Eight selections, each its own setting of every knob and switch on the panel but MODE: the stretch, PITCH, the grains, the pattern, WEAR, QUALITY, the filter, MIX and LEVEL. Pressing a key brings the panel to what was last set under it; a key not used before starts as a new module does. The menu copies the chosen selection to another key. A key's number is red while its selection plays, and pale once something has been set under it |
| SELECT | A voltage that says which selection plays: 0 V the first, and each 1.25 V the next, so 10 V covers the eight. The keys then choose only which one the panel sets and shows, so one can be changed while a sequence runs through them all |
| PITCH, and V/OCT | Speed and pitch together, two octaves either way; V/OCT is added, 0 V being the sample as recorded |
| MODE | Steps through what a trigger does, named in red: SHOT (plays the stretch once), GATE (plays while the gate is high) or LOOP (round and round) |
| SNAP | OFF, the stretch begins and ends anywhere; HITS, at the hits found in the sample; GRID, at equal divisions of it (8, 16 or 32, in the menu). With SNAP on, a voltage at START steps through the slices; the menu can make that a semitone a slice, for a keyboard |
| REVERSE | Plays backwards. A gate at REV turns the button's choice round |
| PLAY | The trigger by hand. In LOOP it starts the loop and stops it |
| SIZE | How long each grain is, 5 ms to 2 s |
| RATE, and RATE IS | How often a grain starts. The button under it sets what that means: FREE, 0.5 to 200 a second; CLOCK, from one in eight beats of the clock to sixteen a beat; NOTE, the pitch at V/OCT, so the grains sound that note whatever the sample is (the knob then moves it by octaves) |
| SCATTER | How far each grain is thrown from where it would be |
| SHAPE, EDGE | Where a grain is loudest, from its start to its end, and how hard its edges are, from a bell to a box that clicks |
| TRAVEL | How fast the place the grains read from moves through the stretch, from twice the sample's speed backwards, through standing still, to twice forwards. It is not the pitch: a sound can be slowed without falling, or held still |
| STEPS | How many grains before the pattern repeats, 2 to 32, and at the top never |
| SKIP, FLIP, SPREAD | How many steps are left out, how many grains play backwards, and how far left and right they are thrown. The pattern decides which; the knobs decide how much |
| NEW | Another pattern (a button and a trigger jack) |
| WEAR | How fast playing wears the sample. A worn part is duller, rougher and unsteady, and at the worst it crumbles into gaps that stay where they are. At nothing no more is added, and what is there stays. The file itself is never changed |
| RESTORE | The sample as it was loaded (a button and a trigger jack) |
| QUALITY | The machine the sample is kept in. At the top, none. Turned down, an old sampler's: fewer frames a second, each held until the next, in fewer bits (24 kHz and 12 bits at 0.8, 6 kHz and 8 bits at 0.4, 1.5 kHz and 4 bits at the bottom). The steps belong to the sample, so played low they are longer and rougher. A voltage at its jack makes it cleaner |
| FILTER, RES | After the mix. In the middle, none; to the left a low-pass closing to 30 Hz; to the right a high-pass opening to 8 kHz; 12 dB an octave. RES sharpens the corner. 5 V at its jack is all the way to one side |
| MIX, LEVEL | From the plain sample to the grains, and the level out |
| END, GRAIN | A trigger when the stretch finishes or goes round, and one as each grain starts |

Chopping a loop is the same thing with long grains: SIZE up, RATE IS at CLOCK, SNAP at HITS and SCATTER up, and each grain is a whole hit of the loop thrown to another, in an order that repeats every STEPS.

The patch remembers where the file is, and the wear, the pattern and the eight selections with it; the menu can keep a copy of the file with the patch as well.

## Swearm: seven saws that swarm, gather and beat in time

Swearm is a supersaw voice, 33 HP wide: seven saws round one pitch, then a filter, an ADSR and three LFOs, a whole voice in one module. (The name is Old English: a swarm.) Four things are its own. The saws' beating can be held to a clock, so that the swell of the sound comes round once a beat or once a bar. A gate can gather the saws into one and let them bloom apart. SPREAD goes on past detune into a chord in the chosen scale. And each saw wanders on a random pattern that repeats.

The screen shows the seven saws as lines where they sit in pitch, the note in red in the middle, a few cents and an octave both in view; they brighten as they come into line. With nothing patched it sounds: the envelope stands open until there is a cable in GATE.

| Control | Does |
|---|---|
| TUNE, SCALE, ROOT, and V/OCT | V/OCT goes through a quantiser (chromatic, major, minor, harmonic minor, Dorian, Phrygian or either pentatonic; or OFF), then TUNE is added: three octaves either way, C3 with nothing patched. A polyphonic cable at V/OCT gives a swarm for each channel, up to sixteen, each with its own gate and CVs |
| SPREAD | How far apart the saws are. In its first half, detune: fine at first and wide at the end, a semitone at half way. In its second half the pairs leave for a chord, the outer pair to octaves, then the next to fifths, then the inner pair to thirds, the third and fifth being the ones the scale has over that note |
| WIDTH | How far left and right the pairs are placed. At nothing the module is mono |
| WANDER, NEW | How far each saw is pushed off its place, up to 40 cents, on a path that goes round every sixteen steps (a step is a beat of the clock, or half a second without one). NEW makes another path; the patch keeps it |
| BLOOM, GATHER | With GATHER on, every gate pulls the saws together, so every note begins the same way, a single saw, and not at whatever point the swarm had reached. BLOOM is how long SPREAD then takes to open, from at once to 8 s |
| MIX | From the middle saw alone to the six round it alone |
| SUB | A sine an octave down, in the middle, after the filter and the drive |
| IN TIME | FREE, or 1 BEAT, 2 BEATS, 1 BAR, 2 BARS, 4 BARS (a bar being four beats of the clock). Each saw is then held a whole number of cycles away from the note in that time, so the beating repeats exactly. The detune is moved to the nearest that fits, which at low notes and short times is a wide one. The screen says so if there is no clock |
| DRIVE | The swarm into a soft clipper, up to 30 dB, held to the same loudness |
| GRIT | In its first half the saws lose their smoothing and fold back, as a plain digital saw does. In its second the whole swarm is held, as an old machine with a slow clock would hold it, down to a twelfth of the sample rate |
| CUTOFF, RES, ENV | A low-pass at 24 dB an octave, 20 Hz to 20 kHz, 1 V/oct at its jack; ENV is how far the envelope opens it, up to five octaves |
| ATTACK, DECAY, SUSTAIN, RELEASE | The envelope: 1 ms to 5 s, and 5 ms to 10 s for the other two times |
| The LFOs: SPREAD, CUTOFF, WIDTH | One for each, OFF, SLOW, MEDIUM or FAST, named in red. Each only ever adds to its knob: a fifth of SPREAD, two octaves of CUTOFF, half of WIDTH |
| SYNC | FREE or CLOCK: with CLOCK each LFO's cycle is a whole number of beats and begins on one |
| The row of CV jacks | Each is the CV for the knob at the top of its column, 10 V the whole knob (CUTOFF's is 1 V/oct) |
| GATE, CLOCK | The gate for the envelope, GATHER and BLOOM; and a pulse a beat, for IN TIME, WANDER's steps and SYNC |
| ENV, OUT L, OUT R | The envelope, 0 to 10 V, and the sound. With a cable in only one of the two outs it carries both sides |

## Stilk: a stem recorder that stands beside Blandan

Stilk stands beside the Blandan mixer and records it, 8 HP wide: every strip with a cable in it, the two effect returns and the mix, each to a WAV file of its own, all starting on the same sample. (The name is Norwegian: a stalk, a stem.) Put it against either side of the mixer; the MIXER light comes on when the two are joined. It needs no cables for the sound. Press REC and a take begins; press it again and the files are there to be dropped into a DAW, or kept as they are.

| Control | Does |
|---|---|
| The screen | READY, ARMED, REC or SAVED, and the time the take has run; how many files; how long the disk has left at the rate the take is using it (how much room, when nothing is being recorded); and the sample rate, bit depth and kind of stem. In place of those it says what is wrong: NO MIXER, NO FOLDER, DISK FULL, CAN'T WRITE |
| REC, and its jack | The button starts a take and stops it. At the jack a trigger does the same; or, by the module's menu, a gate records while it is high. Either can come from the module that runs the song (Bevegelser, for one), so that a take begins with the song and ends with it. The jack starts a take only while ARM is lit |
| STOP | A trigger here ends the take, however it was begun and whether ARM is lit or not. With a cable in STOP, a trigger at REC only starts a take and no longer ends one, so a second trigger there cannot cut a take short |
| ARM | Lit, the REC jack can start a take; unlit, it cannot, so a cable can be left in the jack and the patch played without anything being recorded. The jack can always stop a take, armed or not. The REC button needs no arming. While it is armed and waiting on the jack the screen says ARMED |
| MIX ONLY | Lit, a take is `mix.wav` and nothing else: no strips, no returns, whatever the menu says. It is read as a take begins, so pressing it during a take is for the next one. The screen's last line then says MIX |
| MIXER, DROPPED | MIXER: a Blandan is beside it. DROPPED: the disk could not keep up for a moment, and that part of the take is silence in every file (see below) |
| RUN | 10 V while a take is being recorded |

**Wet, dry, or both** (the module's menu). Wet is the usual one: each strip as it goes into the mix, after its cuts, its wear, its fader, VCA, mute, solo and pan, and with DUCK, SAG and MASTER as the desk applied them; each return after its LEVEL. Every wet file is stereo. Laid back together at unity they are the mix: with OVERLOAD at nothing, to the sample. What a strip sent to an effect is in that effect's return file, not in the strip's own. Dry is each strip as it arrives at its jacks, before anything, in a file with `dry` in its name: one channel for a strip with one cable. Both records the two side by side.

**The files.** Each take has a folder of its own, named for when it began (`2026-12-24 14.05.33`), inside the folder chosen in the menu; until one is chosen, that is `recordings` in Rack's user folder. In it are `strip 01.wav` to `strip 24.wav` for the strips in use, `return A.wav`, `return B.wav`, `mix.wav`, and `take.txt`, which says what the take is. Files are at Rack's own sample rate, 24 bits unless the menu says 16 or 32 (floating point), with 10 V as full scale. A strip patched part of the way through a take gets a file with silence before it, so that every file starts together. All of it at 48 kHz and 24 bits, every strip in use, is about 470 MB a minute.

**What it does when things go wrong.** The sound never waits for the disk: the mixer hands over each sample, and a separate writer puts it in the files. If the disk falls behind for longer than the two seconds that can be held in memory, what could not be kept is written as silence, so that the files stay in line; DROPPED lights and `take.txt` says where. Each file is brought up to date every two seconds, so a take cut off by a crash still opens, less its last moments. A take is closed, whole, when the disk has under 500 MB left, when Rack's sample rate changes, and when the mixer is taken away. A WAV file cannot pass 4 GB (about four hours of stereo at 48 kHz and 24 bits); there the take goes on, with no sample lost, in another folder.

## Dræn: a drone of five saws that can be played in chords

Dræn is a drone, 41 HP wide: five saws, each tuned on a knob of its own over one root, then a rough filter on each side and three LFOs. (The name is Old English: the drone, the male bee.) It has no envelope: it sounds until it is told not to. Unlike the drones it takes after, the root follows 1 V/oct, so the whole chord can be played; and eight chords sit under eight buttons.

The screen shows the five saws as lines where they sit over the root, from two octaves under it to three over, each as tall as it is loud, saw 1 in red; the root, the tuning and the chord above them, and each saw's note beneath. Beside the root, in red, is what the saws make together, if it is a chord: `Cmaj7`, `Dm`, `G5`, and `Fm/C` when the lowest saw is not the chord's root. It goes by the saws that are on and up, follows the root, IN KEY and a polyphonic V/OCT, and is left out while a chord is on its way, and when the saws are all one note or make nothing with a name.

| Control | Does |
|---|---|
| TUNE, SCALE, ROOT, and V/OCT | V/OCT goes through a quantiser (chromatic, major, minor, harmonic minor, Dorian, Phrygian or either pentatonic; or OFF), then TUNE is added: three octaves either way, C2 with nothing patched. A polyphonic cable at V/OCT gives each saw a note of its own, the first five channels, and the saws' TUNE knobs are then left out; with fewer than five channels the saws left over take them round again an octave up |
| The five saws: TUNE, LEVEL, ON, and a jack | TUNE is where the saw sits over the root, from two octaves under to three over. LEVEL and ON are its own; the jack is its level too, 0 to 10 V, all the way up with nothing in it. Saw 1 is the root's own and red |
| TUNING | How the TUNE knobs are read. EQUAL: in semitones. PURE: in semitones, each made its exact ratio over the root (a fifth 3:2, a major third 5:4), so a chord stands still and does not beat. FREE: as they are, and the screen then gives the cents |
| IN KEY | Each saw is moved to the scale's own note for its place in the chord: a third stays a third and a seventh a seventh, major or minor as the scale has it over that root. So one chord, played up a scale, is the right chord on every note. In a scale of five notes each saw goes to the nearest note of it; in FREE, and with SCALE off, it does nothing |
| The eight CHORD buttons, STORE | A chord is where the five TUNE knobs are, with the LEVELs and ONs. Pressing a button moves the knobs themselves there, over the GLIDE time, the saws sliding and not stepping; pressing the lit one again brings it back after the knobs have been moved by hand. STORE keeps the knobs as the lit chord. A new module has Octaves, Fifths, Sus 2, Sus 4, Triad, Seventh, Ninth and Harmonics. A right click on a button has a list of twenty chords: choosing one lays it into that button, and the knobs go to it if that is the chord they are at; if it is another, it waits there until its button is pressed. Above that list, **Copy from** lays another button's chord into this one, its TUNEs, LEVELs and ONs, as a place to start from; the two are then separate. The module's menu has the list of twenty for the lit button, and can put the eight back |
| CHORD (the jack) | 1 V a chord, added to the lit button. Between two chords the saws are between them |
| PREV CHORD, NEXT CHORD | Two buttons, each with a jack beside it for a trigger: the chord before the lit one, or the one after it, as if its button had been pressed. They go round: NEXT from the eighth is the first, PREV from the first the eighth. A clock at NEXT's jack walks through the eight |
| RESET | A trigger lights the first chord, as if its button had been pressed, so the knobs go there over the GLIDE time and CHORD's jack is still added. With the first chord lit already it does nothing, and knobs turned by hand stay where they are. A trigger at PREV or NEXT that comes with it, or within a millisecond after, is not counted, so a clock and a reset sent together land on the first chord. With a clock at NEXT, a reset every few beats makes the round shorter than eight |
| GLIDE | How long a chord takes to arrive, and how long the root takes to move: at once, to 20 s |
| BEAT | Saws 2 and 3 are moved a step above and below their notes, 4 and 5 two steps, a step being from nothing to 4 Hz. It is in Hz and not in cents, so the beating is as fast on a low root as on a high one |
| IN TIME | FREE, or 1 BEAT, 1 BAR, 4 BARS. With a clock each saw is then a whole number of cycles from its note in that time, so the beating repeats exactly |
| DRIFT | How far saws 2 to 5 wander, up to 20 cents, each in its own slow time. Saw 1 keeps still |
| TANGLE | Each saw pushes the pitch of the next, round in a ring, as hard as it is loud: turn a saw down and the one after it clears |
| STARVE | The supply is starved: the more saws are sounding the further everything droops, the higher saws further, with the filter closing and losing its edge; and it flinches when a saw is brought in. It bends the tuning on purpose |
| FADE | How long a saw takes to come and go when its ON is pressed or a chord turns it on: 5 ms to 20 s |
| CUTOFF, RES, DRIVE | A filter of 12 dB an octave on each side, 20 Hz to 20 kHz, 1 V/oct at its jack. From four fifths of the way up RES it sings by itself, in tune. DRIVE pushes the saws into it, up to 30 dB, made up in level after |
| SPLIT, MODE, KEY | SPLIT moves the left side's cutoff down and the right side's up, as far as an octave each. MODE is LOW or BAND. With KEY lit the cutoff follows the root (it is where the knob says at C2) |
| The LFOs: RATE, TO, SHAPE, DEPTH | Three, from a cycle in five minutes to 20 Hz. SHAPE: sine, triangle, ramp, square, steps (a new level each cycle) or wander (the same, smoothed). TO is where it goes: OFF, CUTOFF, RES, SPLIT, DRIVE, TANGLE, BEAT, WIDTH, STARVE, PITCH, TIDE or NEXT, as far as DEPTH says. TIDE lets each saw fall away and come back once a cycle, each a fifth of a cycle after the one before; NEXT moves the rate of the LFO after it |
| SYNC | Lit, with a clock, each LFO's RATE is counted in beats, from sixteen bars to a quarter of a beat, and its cycle begins on one |
| LEVEL, WIDTH | The level of the whole voice, with a jack (0 to 10 V); and how far left and right the saws are placed, saw 1 in the middle |
| The row of CV jacks | Each is the CV for the knob at the top of its column, 10 V the whole knob (CUTOFF's is 1 V/oct); DRIVE's is on the row beneath |
| CLOCK | A pulse a beat, for IN TIME and SYNC |
| LFO 1, 2, 3, OUT L, OUT R | The three LFOs, -5 to 5 V whatever DEPTH is; and the sound. With a cable in only one of the two outs it carries both sides |

## Folm: playing hand

Folm makes no sound. It is a hand, 23 HP wide: it takes a chord, or a line of single notes, and plays it as a hand would for other modules to sound, with a pitch, a gate and a velocity for each note on polyphonic cables. (The name is Old English: the hand, the palm.) A chord sent straight to a voice sounds all at once and all alike; through Folm it is rolled or strummed, one note brought out over the rest, the soft notes speaking a little later than the loud ones as they do on a piano, each finger with its own small habits, and no two chords quite the same.

Patch a chord into V/OCT, up to eight channels, and a gate or a trigger into GATE; take V/OCT, GATE and VEL to any polyphonic voice (Guthan and Swearm are two; Dræn takes the pitches alone, at its V/OCT). With one note at V/OCT, CHORD builds the chord over it from a list of twenty; with CHORD off, a single line is played, and gets the same touch.

The screen shows the last chord as it was played: time from left to right with a tick every 50 ms (every half second in a long roll), a mark for each note where it was struck, the lowest at the bottom, each as tall as it was loud, the loudest in red, and each ringing on to the right. Above: the chord's name in red (`Cmaj7`, `Dm/F`; the note itself for a single note), what is asked for (`TRIAD OF 5`, `4 AT V/OCT`, `LINE`), and how long the roll took. A line crosses with the hand while a roll is on its way.

| Control | Does |
|---|---|
| V/OCT, GATE | The notes, and when to play them. One channel at GATE plays every note; the notes are waited for 1 ms after it rises, and a trigger is enough. A channel of GATE for each note plays each on its own gate, and those that rise together are rolled as a chord. If the notes change while the gate is held, the new chord is played. No note sounds before its gate |
| CHORD, NOTES | For one note at V/OCT. CHORD is OFF (a single line) or one of twenty chords built over the note; NOTES is how many of its notes are played, 2 to 8, going on upward in octaves past the chord's own. CHORD's jack is 1 V a chord, added to the knob. With a chord at V/OCT these two do nothing |
| SCALE, ROOT, IN KEY | The notes at V/OCT are held to the scale (chromatic, major, minor, harmonic minor, Dorian, Phrygian or either pentatonic; or OFF). IN KEY makes each note of a built chord the scale's own, so that one chord is right on every root |
| SPAN | The roll, from its first note to its last: nothing to 1 s, most of the knob under 200 ms |
| CURVE | In the middle the notes are evenly apart. To the left the roll gathers speed; to the right it settles |
| DIR | RISE (lowest first), FALL, ALT (the other way each chord), IN (the lowest, the highest, and so inward), OUT (from the middle), PLAYED (the order of the channels) |
| BASS | The lowest note apart from the rest: to the right before them, by up to 200 ms, and to the left as long after they begin. In the middle it is one of the roll |
| MODE | HAND is keys: each note is late by what its own softness costs it. STRUM is strings: TOUCH bends the whole stroke instead, a hard stroke crossing quicker than a soft one, the strings staying evenly apart |
| BACK (the jack), BACK (the knob) | A gate or trigger at BACK plays the notes the other way round. In STRUM that is the back stroke, and the knob is how much lighter it is and how many of the lower strings it misses: all the way up it has half the force and catches only the top two. ALT in STRUM is a down stroke and a back stroke by turns |
| FORCE, VEL | How hard: FORCE for everything, and VEL, 0 to 10 V, for all the notes or a channel for each |
| VOICE | The note brought out: to the right the highest, to the left the lowest, the others up to 45% softer |
| SWELL | To the right the roll grows louder to its last note; to the left it fades from its first |
| TOUCH | How far loudness bends time. All the way up it is a whole piano's key: the softest note 135 ms behind the hardest. With TOUCH and VOICE both all the way up the note brought out leads the others by about 20 ms, as a pianist's melody does |
| FINGERS | How much of each finger's own habits. The notes are given to fingers, one hand for a chord within a tenth and two for more, parted at the widest gap; each finger is a little late or weak or unsteady in its own way, the ring and little fingers the more so. In a single line the fingers walk up and down the hand, and the note where the thumb passes under is a little late |
| LOOSE | How far the playing strays, in time and loudness: all the way up a note wanders by about 10 ms, and is some 20 ms late on the whole, since none may be early; a roll is as much as a fifth longer or shorter. It strays slowly, so that one chord is like the last and unlike one long before, and not as dice would have it |
| LENGTH | The least a note sounds, 10 ms to 4 s, however short the gate. A gate held longer holds the notes, and they are let go a little raggedly when FINGERS and LOOSE are up |
| TIE | A note still sounding from the last chord is not struck again, only the notes that change. The same chord played again is struck again |
| PEDAL | Down, by its button or a gate at its jack: nothing is let go until it lifts |
| The CV jacks | SPAN, FORCE, VOICE and LOOSE: 10 V the whole knob |
| V/OCT, GATE, VEL (out) | A channel for each note: its pitch, held from when it is struck; its gate; and how hard, 0 to 10 V. A note takes the channel that has been silent longest, so the last chord rings on while there is room |
| TRIG, HAND | A trigger for every note; and where the hand has got to in the roll, 0 V at its first note to 10 V at its last |

The module's menu sets how many channels the notes are given, 1 to 8 (with 1 everything is on one channel, a note at a time, for a voice that plays one); and **A different player** deals a new hand, with other habits. The player is kept with the patch.

### Expander: a jack for each note

Folm Expander gives each note of a roll jacks of its own: eight pairs, a trigger and a pitch, for voices that take one note each, or for drums. It is 6 HP wide. Place it so it touches the right-hand side of Folm and it links by itself (the light by its name comes on).

The pairs are numbered in the order the notes are played. The first note struck in each roll or strum fires TRIG 1 and sets V/OCT 1, the second TRIG 2 and V/OCT 2, and so on up to eight, whichever way the roll goes: on a rising roll pair 1 is the lowest note, and on a falling one or a back stroke it is the highest. Where notes are struck together they keep the order the roll would give them.

- Each trigger is 10 V for a millisecond, and the light between the pair comes on with it.
- Each V/OCT holds its note until a later roll has a note for that pair, so a chord of three leaves pairs 4 to 8 as they were.
- A single line plays every note at pair 1.
- With TIE on, only the notes that are struck again have a turn.
- The expander's outputs are one audio sample behind Folm's (about 0.02 ms).
- While Folm is bypassed no trigger fires and the pitches are held.

## Bede: rhythm reckoner

Bede is a source of rhythms, 16 HP wide, with no knobs. Each day has its own set of four related rhythms, worked out from the calendar by arithmetic and not by dice: tomorrow's are different, and anyone with the module has the same ones on the same day. It makes gates for other modules to sound and no sound of its own. (Bede himself, who died in 735, wrote *The Reckoning of Time* at Jarrow; its fifteenth chapter is the only account there is of the months the English kept before they were Christian, and the rest of it is how to reckon the week, the moon and the year. Those are the numbers used here.)

Patch a clock into the first CLOCK jack and take DAY, WEEK, MOON and YEAR to four drums.

Each lane is a wheel: a ring of steps, some of them hits, the hits spread as evenly as they will go. A clock pulse moves the wheel a step, and on a hit the pulse goes through to the lane's output, as long as the clock's own pulse. Each wheel is one of the calendar's cycles, and is turned (read from so many steps on) by the cycle above it:

| Lane | Steps | Hits | Turned by |
|---|---|---|---|
| DAY | 24, the hours | The hours of light at Jarrow: 7 at midwinter to 17 at midsummer | The day of the week |
| WEEK | 7, the days | The day's number in the week: 1 on Sunday to all 7 on Saturday | The day of the moon |
| MOON | 30 or 29, this moon's days | As full as the moon: none on the day it is new, one more each day to 15 at the full (14 in a moon of 29), and back | The month, and the day of the moon |
| YEAR | 12 or 13, this year's moons | The light of the year: 1 in the months of Yule, one more each month to 6 or 7 at midsummer, and back | The year's place in the cycle of nineteen |

So midwinter is sparse and midsummer full, the lane for the moon is silent when it is new, and the four lengths (24 against 7 against 29 or 30 against 12 or 13) never line up for long. The moon is the mean moon, a new one every 29.530588853 days, so its day can be one out from an almanac's. The months are those Bede gives, by the moon: the year begins with the first new moon after 21 December, and seven years in nineteen have a thirteenth moon, Þriliða, at midsummer (2028 is the next).

Some months have a custom, from what Bede says their names mean, which changes the wheels each time they come round:

| Month | Custom | What it does |
|---|---|---|
| Ærra Geola and Æfterra Geola (about December and January) | TURN | The sun is turning. Each time a wheel comes round it is turned a step further: backwards before the solstice, forwards after, so the four drift against each other |
| Þrimilce (about May) | THRICE | The cattle were milked three times a day. Every hit of DAY is three short ones in the step, timed from the clock |
| Weodmonað (about August) | GROW | Weeds. Each time round a wheel gains a hit, in the middle of its widest gap, until it has half as many again; then it is cut back |
| Blotmonað (about November) | CULL | The slaughter. Each time round a wheel loses a hit, the last first, down to one; then all are back |
| The Liða months (about June and July) | CALM | A smooth sea. Nothing changes |

The other five months are read plainly.

The screen draws the wheels as a reckoner's book does, one ring inside another: MOON outermost, then DAY, YEAR and WEEK, the first step at the top, each hit a bone dot and the step now sounding in red, with the moon as it stands in the middle. Beside them: the month in Old English, in red; the day of the week by its Old English name; the day of the moon and the moon's length; the month's number in the year's moons; the golden number (the year's place in the nineteen); the custom in force; and the date.

| Control | What it does |
|---|---|
| CLOCKS: DAY, WEEK, MOON, YEAR | A pulse moves that lane's wheel a step. Each is fed by the jack to its left when it has no cable, so one clock at DAY moves all four, and any lane can have a clock of its own |
| RESET | A trigger puts every wheel at its first step |
| TODAY | Follows today (its light is on): at midnight by the computer's clock the day changes. A wheel takes up a new day when it next comes round to its first step, so no pattern is cut short; a small red mark over a ring means it has one waiting |
| PREV, NEXT, and the jack beside each | The day before and the day after, by the button or a trigger; the module then stays on that day, and the screen says HELD. A slow clock at NEXT walks through the calendar, a new set of rhythms each time |
| DAY, WEEK, MOON, YEAR (outputs) | Each lane's gates, 10 V |
| ANY, MEET | High when any lane's gate is; and when two or more are at once |
| MOON CV, SUN CV | The day as two voltages: 0 V at the new moon to 10 V at the full, and 0 V at midwinter to 10 V at midsummer |
| NEW DAY | A trigger when the day changes, at midnight or by PREV, NEXT or TODAY |
| The red lights | One at the shoulder of each output that fires (the four lanes, ANY, MEET and NEW DAY): it comes on when the output does and fades, so that even a millisecond is seen |

A patch keeps whether a day is held and which. A patch that follows today sounds different tomorrow, which is the point of it; hold the day for a piece that must stay as it was made.

## Wanian: triggers that starve as the mix gets loud

Wanian passes triggers through and lets some of them go. It is 14 HP wide, with four lanes. What decides it is a supply, which the loudness of your mix draws down: the mix is passed through the module and listened to on the way. A loud mix drops triggers, which makes the mix quieter, which lets the supply fill and the triggers come back, so a patch thins itself out and fills in again without anyone touching it. It makes no sound of its own. (The name is Old English for to lessen, or to wane.)

Patch your mix through MIX L and MIX R to THRU L and THRU R, put the triggers for four voices through TRIG 1 to 4 and OUT 1 to 4, and turn SAG up.

**The supply.** The screen shows it as a bar that empties from the right, its last sixth in red. SAG is how much the mix's loudness asks of it: nothing at zero; at the middle, a mix peaking at 5 V asks for all of it; at full, one peaking at 1.25 V does. It falls within a beat or so, and when the mix asks for less it fills again in the time RECOVER says.

**Which triggers go.** Each trigger is decided once, as it rises, and is passed whole or dropped whole: a gate is never cut short. A dropped one comes out of the lane's DROP output instead, so what falls from one voice can land on another, and OUT and DROP together are always exactly what went in.

Each lane has a mark, a place on the supply, shown on the screen as a tick in the lane's row. With RANK at nothing all four marks are in the middle and the lanes are thinned alike. Turning RANK up spreads them, so that lane 4 goes first and lane 1 holds on longest: put what the piece can lose in the last lanes and what it cannot in the first. CHANCE is how much is left to dice, and is the line either side of each tick: where the end of the bar is inside a lane's line, some of that lane's triggers go, more the further the bar has drawn back. With CHANCE at nothing there are no dice at all: a lane passes everything until the bar reaches its tick, and then nothing. A lane's number turns red while all of it is being dropped. Nothing is ever dropped from a full supply.

| Control | What it does |
|---|---|
| SAG | How much the mix's loudness draws on the supply. At nothing every trigger passes |
| RECOVER | How long the supply takes to fill again when the mix asks for less: 0.25 s to 16 s |
| CHANCE | How much is left to dice: the width of the stretch of supply over which a lane goes from passing everything to passing nothing |
| RANK | How far apart the lanes' marks are. At nothing all four are treated alike; at full lane 4 starts to go when the supply is a fifth down and lane 1 only when it is four fifths down |
| TRIP | A breaker. Above nothing, a supply that runs right down trips: every trigger is dropped, and after the time on the knob (0.25 s to 16 s) the supply comes back full. The screen says TRIPPED and shows the time running down. At nothing it never trips |
| The jack under each knob | CV for it: 0 to 10 V covers the knob's range, added to the knob |
| MIX L, MIX R | The mix to listen to; the louder side is what counts. The right takes the left when it has no cable |
| QUIET | Turns it round: quiet draws the supply and loud leaves it alone. In silence the supply falls as far as SAG says, and a mix peaking at 2.5 V or more keeps it full, so parts fall away in the quiet passages and crowd back in when it is loud |
| REFILL, and the jack beside it | Fills the supply at once, by the button or a trigger, and ends a trip. A pulse at the start of each bar makes every bar start whole, and makes a trip last until the next bar |
| TRIG 1 to 4 | Triggers or gates in. A lane with no cable takes the lane to its left, so one stream at TRIG 1 can be taken from all four outputs, thinned differently |
| KEEP | While this is high every trigger passes, whatever the supply, a trip included |
| OUT 1 to 4 | What passed, 10 V and as long as it went in |
| DROP 1 to 4 | What was dropped, the same |
| SUPPLY | The supply as a voltage, 10 V full to 0 V empty, to droop something else along with it |
| TRIP (output), BACK | A gate, high while the breaker is out; and a trigger when it comes back |
| THRU L, THRU R | The mix, unchanged |
| The red lights | One at the shoulder of each OUT and DROP, and at TRIP and BACK: it comes on when the output does and fades |

With no cable at MIX L or MIX R there is no mix to listen to, and the triggers draw the supply themselves: each one that passes takes a share of what is left, up to three tenths with SAG at full. A busy pattern then starves itself and a sparse one is left alone. (With QUIET on and no mix, the supply sits as far down as SAG says and a steady share is dropped.)

A lane with a polyphonic cable decides each channel on its own, and its OUT and DROP have as many channels. Bypassed, the module passes the mix and every trigger.

## Stefn: typed text, spoken by a machine

Stefn says what you type. It is 26 HP wide, and is a voice of its own making: a buzz and a hiss through four resonances that move as a mouth does, with no recording in it anywhere. It is not trying to pass for a person. It can be played like an instrument, one syllable to a note, or made to shape any other sound into words. (The name is Old English for voice.)

Click on the screen and type. Each line is a phrase. Press SPEAK and it says the line with the red mark beside it.

**Two ways to play it.** A trigger at SPEAK, or the button, says the whole phrase from its start, at the speed RATE says. A gate at STEP says the next syllable: its first consonants at once, then its vowel for **as long as the gate is high**, then its last consonants when the gate falls. So a sequencer's gate lengths are the phrasing, and with the same sequencer's pitch at V/OCT each syllable has its note and the thing sings. A short trigger gives the vowel its usual length. With the switch at WORD a step is a whole word instead, said at RATE. A comma or a full stop in the middle of a phrase is a rest, which takes a step and says nothing; one at the very end takes none.

**What it read.** Under the text the screen shows the phrase as the sounds it will make, divided into syllables, with the one being said in red and those already said dimmed. English spelling being what it is, it will sometimes read a word wrongly, a name most of all, and this line is where you see it. Any word can be spelt out in sounds instead, between square brackets, with a slash wherever a syllable should begin: `[R AE S / K EH L D]`. A phrase can be nothing but brackets, which is also how to make it say things that are not words.

| Sound | As in | Sound | As in | Sound | As in | Sound | As in |
|---|---|---|---|---|---|---|---|
| IY | s**ee** | AX | **a**bout | P | **p**it | S | **s**it |
| IH | s**i**t | EY | d**ay** | B | **b**it | Z | **z**oo |
| EH | s**e**t | AY | m**y** | T | **t**op | SH | **sh**e |
| AE | c**a**t | OY | b**oy** | D | **d**og | ZH | mea**s**ure |
| AA | f**a**ther, h**o**t | AW | n**ow** | K | **c**at | HH | **h**at |
| AO | l**aw** | OW | g**o** | G | **g**o | M | **m**an |
| AH | c**u**t | | | CH | **ch**in | N | **n**o |
| UH | b**oo**k | | | JH | **j**oy | NG | si**ng** |
| UW | bl**ue** | | | F | **f**at | L | **l**et |
| ER | b**ir**d | | | V | **v**an | R | **r**ed |
| | | | | TH | **th**in | W | **w**et |
| | | | | DH | **th**is | Y | **y**es |

Digits are named one at a time, so 101 is "one zero one". A letter on its own, and letters with full stops between them, are named as letters, except A and I, which are the words. Punctuation it does not know is passed over.

| Control | What it does |
|---|---|
| The screen | Click to type; each line is a phrase, and the first sixteen lines that say anything are used. The arrow keys, copy and paste work as usual, and the wheel scrolls. The line in hand is brighter, with a red mark |
| RATE | How fast it speaks when left to itself, from a quarter of its usual speed to four times. When stepped, it is how long a syllable's consonants take |
| PITCH | The pitch of the buzz, 40 Hz to 400 Hz |
| THROAT | Moves every resonance up or down together, from 0.6 to 1.6 times: a giant at one end, something small at the other |
| BREATH | From all buzz to all hiss. At full it whispers, and has no pitch |
| INTONE | At nothing, a monotone. Turned up, the pitch falls through a phrase, drops at a full stop and rises at a question mark |
| SLUR | How the mouth moves from one sound to the next. At nothing it jumps, hard and mechanical; at full it never quite arrives |
| STUTTER | The chance that a syllable catches: its first sound is said two to four times before the rest gets out |
| GRIT | The mouth is told where to go less often and has fewer places to be, and the output loses sample rate and depth with it, down to 5 kHz and six bits |
| PHRASE | Which line is said, 1 to 16. Past the last line it goes round, so every position says something |
| The jack under each knob | CV for it: 0 to 10 V covers the knob's range, added to the knob |
| SPEAK, and the jack beside it | Says the whole phrase from its start. Again while it is speaking starts it again |
| STEP | A gate: says the next syllable, or the next word |
| RESET | Back to the phrase's first syllable; while it is speaking, stops it |
| WORD / SYLLABLE | What a step is |
| LOOP | At the end of the phrase, go round. Stepped, the step after the last syllable is the first again; spoken, it says the phrase over and over, and a full stop at its end is the pause between. Off, it falls silent at the end until SPEAK, RESET or a new phrase |
| V/OCT | Added to PITCH and followed all the time, so a slew gives a slide |
| CARRIER | With a cable here, what comes in takes the place of the buzz and is shaped into the words. The hiss stays the machine's own, so that S and T are heard whatever the carrier is |
| NEXT | A trigger moves on to the next line, and round to the first. How far it has moved is kept with the patch; the module's menu puts it back to the knob's line |
| OUT | The voice, mono, about 5 V at its peaks and never past 10 V |
| SYL | A gate, high while a syllable's vowel sounds |
| WORD | A gate, high while a word is being said. When stepped it stays high between the syllables of one word |
| END | A trigger when the phrase's last sound has finished |
| MOUTH | How open the mouth is, 0 to 10 V: shut on M, wide on the A of father, and 0 V when it says nothing. To open a filter somewhere else along with the words |
| The red lights | At SYL, WORD and END |

A new line chosen at PHRASE or by NEXT is taken up at the next SPEAK, or at the next step that would begin a word, so no word is cut in half. Typing while it speaks does no harm: it carries on from the start of the phrase as it now reads.

**As a vocoder.** Patch something rich into CARRIER, a chord of saws or noise or a whole drum loop, and STEP or SPEAK it. What is heard is the carrier with the words pressed into it, and silence between them. A carrier with little in it where a vowel's resonances lie comes out faint, so bright and dense ones speak most clearly. BREATH mixes hiss into the carrier as it does into the buzz.

**What to expect.** It is understood about as well as the speech chips of the early 1980s: vowels well, P, T and K roughly, and it helps a great deal to know what it is meant to say. It reads the commonest English words rightly and about four in five of the rest, and any it gets wrong can be spelt out. It speaks English only, though other languages can be spelt in English's sounds as far as they reach. There is one voice. When stepped, a syllable's opening consonants come after the trigger, so its vowel lands a little after the beat.

## Stede: a sound put in a real place

Stede is a reverb whose rooms are real ones: the sheds, ships, rooms and shelter of Chatham Historic Dockyard, 44 of them, each measured where it stands. It is 22 HP wide. A sound played into it is heard as it would be in that place, with no delay: what goes in is in the output on the same sample. What it adds to the places is what can be done with them: moving from one to another by voltage, putting one inside another, making the building larger, and letting it fall into ruin.

Patch a sound into IN L (and IN R, if it is stereo), take OUT L and OUT R, and turn SITE and SPOT. The screen names the place and its year, says how long it rings, and draws its response as it dies away.

| Site | Built | Spots | Rings for |
|---|---|---|---|
| Ropery | 1786 | 3 | about 1 s |
| Tarred Yarn Store | 1786 | 6 | 1.2 s |
| No. 3 Covered Slip | 1838 | 11: eight on the mezzanine, three on the ground floor | 2.7 to 3.5 s above, 4.6 to 5.8 s below |
| HMS Cavalier, a destroyer | 1944 | 4: the rear mess and the front mess | 0.5 to 0.75 s |
| HM Submarine Ocelot | 1962 | 2: front and rear | 0.9 s |
| Commissioner's House | 1703 | 12: cellar, billiard room, drawing room, landing, large bedroom, the Admiral's dressing room | 0.4 to 1.1 s |
| Air Raid Shelter | 1939 | 6: a balloon burst at its centre, rear and front | 1.2 to 3.1 s |

A spot is a place in the site and the microphones that heard it: a spaced pair of omnidirectional microphones, a pair of cardioids, or a Soundfield microphone decoded to stereo or to binaural (which is meant for headphones). The screen and the SPOT knob's tooltip say which.

**Moving between places.** SITE and SPOT each have a CV input, so a sequencer can give each note a room of its own. TAILS says what becomes of the sound still ringing when the place changes. At RING it rings on in the place it was in while new sound goes to the new one; two places can ring at once, and if the place changes again while both ring, the older is faded out. Going back to a place that is still ringing takes it up again with nothing lost. At CUT the old tail is faded out in 30 ms, so a long room chopped by a sequencer becomes a gated reverb. At MOVE the sound goes with the change: what was ringing is from then on heard in the new place, as if it had been played there all along. The start of the place's answer crosses in about 6 ms, the rest follows in pieces, and the last of it is across within a fifth of a second, each piece faded from the old place to the new. If the place changes again before that is done, the older place is faded out and the sound goes on to the newest. A place holds the past only for as long as it rings, so moving from a short place to a long one takes that much of the past and no more.

**One place within another.** Press WITHIN and the place now chosen is held as the outer place; SITE and SPOT then choose the inner one. The sound is in the inner place and that is heard in the outer: a drum in the submarine, and the submarine in the covered slip. The screen says which is within which. Press WITHIN again to let the outer place go. The jack beside the button is a gate for doing this from a sequencer: the place chosen when the gate rises is held as the outer place until the gate falls. So raise it while on the place that is to be the outer one, and then move SITE and SPOT.

**Shaping the place.** SIZE, DECAY, RUIN and REVERSE change the response itself. Each change makes a new response, which takes the new sound; what was already ringing is treated as TAILS says. At RING it rings on in the old shape and at CUT it is gone, so there these are for setting, and for slow movement, not for sweeping while a long tail rings. At MOVE the tail takes the new shape as it rings, and a knob can be turned under it; while the knob is moving the late part of the tail has no time to cross and thins, and it comes back when the knob stops.

| Control | What it does |
|---|---|
| SITE | Which of the seven sites |
| SPOT | Which of the site's spots: the knob's travel is shared among however many the site has |
| SIZE | The building from half its size to twice it, as measured at the middle. Larger rings longer and sounds deeper |
| DECAY | How long it rings, from a tenth of what was measured up to all of it. It cannot ring longer than it did |
| RUIN | The building falls down. Of the response's moments, each a millisecond long, only the strongest are kept: a room, then a room with holes in it, then at full a dozen echoes where its walls were. The level is held |
| The jack under each of those | CV for it: 0 to 10 V covers the knob's range, added to the knob |
| PRE | A delay before the place, up to a quarter of a second |
| TONE | What comes back made darker, to the left, or thinner, to the right. Flat at the middle |
| DUCK | The place gives way to what is played into it and comes up in the gaps. At full, a sound at 5 V silences the room while it lasts |
| MIX, and MIX CV | From the dry sound to the place alone |
| WITHIN, and the gate beside it | The button holds the place now chosen as the outer place, or lets it go. The gate holds it from its rise to its fall |
| REVERSE, and the gate beside it | The response backwards, so the room swells up to each sound. While the gate is high it is the other way round from the button: backwards, or forwards if the button has it backwards |
| TAILS | MOVE, RING or CUT, as above |
| IN L, IN R | The sound. The right takes the left when it has no cable, which is how the places were measured: one source, two microphones |
| OUT L, OUT R | The sound and the place, as MIX has them |
| RING | How loudly the place is ringing, 0 to 10 V, to move something else with the tail |

**What to expect.** A response is one source heard from one spot, so the module cannot move you about a room, only to another spot that was measured. SIZE, DECAY and RUIN are things done to a recording: a building twice the size would not sound exactly like this. The places measured with a bang (the ships, the house and the shelter) carry something of the bang. A place is ready a few hundredths of a second after it is first asked for, one within another after about a tenth, and the eight most recent are kept ready. The longest place takes about one per cent of a processor core at 48 kHz on a recent machine, and twice that while two ring; at 96 kHz it is about four times as much. No response is longer than twelve seconds.

**The rooms** are the [Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/), © 2022 Sonic Palimpsest team, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), from a project of the Universities of Kent and Greenwich with the Historic Dockyard Chatham. They have been trimmed and levelled for the module.

## Brosnian: a looper whose loop dies

Brosnian records a loop and plays it round, and each time round the tape sheds a little of its oxide. It is 30 HP wide. The loop does not fade evenly. It is weak in particular places, the same places every time for the same recording, and there holes open and grow until nothing is left. What the tape still holds comes out of one pair of jacks and what it has let go out of another, so a loop need not vanish as it dies: it can move from one place in the mix to another. And the dying is voltages and gates for the rest of the patch: how much is left, what is under the head, a hole going by, the loop coming round, and gone. (The name is Old English for to crumble, to decay.)

Patch a sound into IN L (and IN R, if it is stereo), take OUT L and OUT R, press REC, and press it again to close the loop. Then turn WEAR up and leave it.

**The screen** is the tape from its start to its end: the outline of the sound, bright where the oxide is whole, dim where it is thin and absent where it is gone, so the holes are seen growing. The red line is the head. With more HEADS than one, the others are fainter red lines behind it. Above the strip are the loop's length, the passes it has made, and how much is left; in red beside them, a grain that is not the tape's own, and a press of REC that is waiting for its beat. While recording, the strip is red and grows.

**Recording.** A press of REC starts a new tape, and whatever was there is thrown away. A second press closes the loop, which plays at once from its start. A loop is from a tenth of a second to 60 seconds long, and at 60 it closes itself. The loop's end is joined to its start over 10 ms, with what comes in just after the loop is closed, so a sound that carries on past the press goes round without a click. With LENGTH at KEPT, a press records for exactly as long as the loop that is there and closes by itself: one trigger replaces the loop with what is playing now, and its length does not drift. A new recording is new tape, with all its oxide.

With a cable at CLOCK, a press of REC waits for the next beat, both to start the tape and to close it, so the loop is a whole number of beats long and comes round on the beat. REC's light blinks while a press is waiting, and a second press before the beat takes the first back. A trigger that comes within a millisecond after a beat is that beat's and is done at once, so a REC trigger made from the same clock does not wait a beat for being a cable later; a tape started late like that is closed as late, and is still whole beats long.

DUB adds what comes in to the tape as the head passes. It takes only where there is oxide to take it: on tape half gone it takes half, and into a hole not at all. A sound laid on a dying loop is born with the loop's holes in it.

**Wearing.** The tape is in flakes of about 5 ms. Each time the head has passed a flake, the flake sheds some of its oxide; how much is WEAR, FIRST and SPREAD. Wear is by the pass, not by the clock: at half SPEED a loop lasts twice as long.

With SPREAD at nothing the whole loop thins together, quieter and duller from the first pass. Turned up, it holds and then collapses. With SPREAD at full, for nine tenths of the passes WEAR names only the weak places are going, and seven tenths of the loop has not been touched. Then the holes run out into the rest: half the oxide is gone by a little over the passes WEAR names, nine tenths by about twice as many, and the last islands hold on a while longer. That is with FIRST in the middle, where the weak places are scattered. With FIRST at either end they lie together, in the quiet stretches or the loud ones, so the holes have further to go and the loop can last several times as long.

A worn flake is quieter, and duller before it is quieter: with half its oxide it is 3 dB down and its top is rolled off from about 2.5 kHz, and with none it is silent. The edges of a hole are a few milliseconds wide and do not click.

**Coming back.** The wear can run backwards. A voltage at WEAR's jack that takes it below nothing gives the tape back oxide each pass, as fast as that much WEAR above nothing would take it: with the knob at nothing, -5 V mends as fast as the knob at the middle wears. The strong flakes come back soonest, and with SPREAD up the holes close from their edges, back to the weak places they began at. So a slow LFO at WEAR's jack that swings either side of nothing is a tide: the loop goes out and comes in again. MEND does it at a stroke, by as much as PART says: a clock into MEND with PART low brings a loop back a step at a time.

**More heads than one.** HEADS puts up to four heads on the one tape, each behind the one before by the distance APART names. With APART at full they are set evenly round the loop, and the loop is heard against itself as a round: two heads half a loop apart, four a quarter. Turned down they close up, to 20 ms at nothing, and the loop is heard with its own echoes. Each head hears the tape as it is where it is, so a hole goes by each in turn. They share the level, each 3 dB down for two and 6 dB for four. Only the first head wears the tape, and it is the first that DUB records at and that HEAD and GAP tell of. A head moved a little way slides along the tape and bends the pitch as it goes; moved a long way, it is faded out and in.

| Control | What it does |
|---|---|
| WEAR | How fast, told in passes: how many times round an ordinary flake lasts. Never at nothing, about 2,000 passes just above it, 90 at the middle, 4 at full |
| FIRST | Where the dying starts. To the left the quiet parts of the loop are weakest and go first, so the loop dies down to its loudest moments: its hits, a rhythm. To the right the loud parts go first, and what is left is what was under them. In the middle it is the tape's own grain, which is made from the sound itself. The weakest flake wears three times as fast as the strongest |
| SPREAD | Whether it thins or tears. At nothing every flake wears on its own. Turned up, the weakest tenth of the flakes start holes, and a hole eats the tape beside it: a flake beside bare tape wears sixteen times as fast, and at full a flake away from any hole does not wear at all |
| WOW | Wow and flutter: the tape not running true under the head, so the pitch wavers, and wavers more as the tape wears. Wow is the slow part, and follows how much of the whole loop has gone. Flutter is the quick part, and follows the oxide under the head, so the thin places shake. New tape has a quarter of the wow it will come to. At full the pitch is out by up to 0.6% on new tape, 1.7% with half the oxide gone and 2.7% at the last. The loop stays as long as it was and comes round when it did. At nothing the tape runs true |
| DRAG | Worn tape running slow, and catching on the head. The slowing follows how much of the whole loop has gone: at full, tape half gone runs a fifth slow, nearly four semitones down, and the loop takes that much longer to come round. A catch is likelier the more has gone: the tape is held for between 15 and 90 ms, nothing is heard, and when it lets go it runs fast and sharp until it is back where it should have been. New tape does neither. At nothing, none |
| DUST | The noise of the bare places: hiss where the oxide is thin and a crackle at the edges of holes, so that a gap is tape running with nothing on it. At nothing, none |
| SPEED | The tape from half speed to double, as recorded at the middle. Pitch and time go together |
| The jacks under WEAR, FIRST, SPREAD, WOW and DRAG | CV for each: 0 to 10 V covers the knob's range, added to the knob. WEAR taken below nothing runs backwards |
| The jack under SPEED | 1 V/oct, added to the knob |
| REC, and the jack beside it | Starts a new tape, or closes the loop. A trigger at the jack does what a press does |
| DUB, and the jack beside it | While it is on, what comes in is added to the tape, where there is oxide |
| KEEP, and the jack beside it | While it is on nothing sheds: the loop stays as worn as it is, and its wow as deep |
| REVERSE, and the jack beside it | The tape the other way |
| MEND, and the jack beside it | The oxide is given back, as much of it as PART says. With PART at full it is made whole: the same sound, on new tape, with its passes counted from nothing. The weak places are where they were, so it dies the same way again. A trigger at the jack does what a press does |
| PART | How much of what is gone a press of MEND gives back, to every flake alike: all of it at full, half at the middle, nothing at nothing |
| CLOCK | With a cable here, a press of REC waits for the next beat |
| LENGTH | FREE: a recording is as long as it is made. KEPT: it is as long as the loop that is there |
| THRU | Whether what comes in is also heard at OUT |
| HEADS | How many heads are on the tape, one to four |
| APART | How far it is from each head to the next: evenly round the loop at full, down to 20 ms at nothing. The knob says how far that is on the loop that is there |
| IN L, IN R | The sound to record. The right takes the left when it has no cable |
| OUT L, OUT R | What the tape still holds, with DUST, and the input if THRU is on |
| SHED L, SHED R | What the tape has let go. Silent while the tape is whole, and the whole loop once it is gone. With DUST and WOW at nothing, OUT and SHED added together are exactly the loop as it was recorded; with WOW up they waver together |
| LEFT | How much oxide is left on the whole loop, 10 V for all of it down to 0 V. It is the shape of the death, and moves slowly |
| HEAD | How much oxide is under the head, 0 to 10 V: it dips as each hole goes by |
| GAP | A gate, high while the head is over a hole: from under a fifth of the oxide until it is back over three tenths |
| END | A trigger each time the loop comes round |
| GONE | A gate, high once less than a fiftieth of the oxide is left, until the tape is mended or recorded again |

The jacks beside DUB, KEEP and REVERSE are gates: while one is high, it is the other way round from its button. Every jack is high from 1 V and low again at 0.1 V.

**Patched to itself.** GONE into MEND, and the loop dies and comes back for ever, the same way each time. END into MEND with PART low, and it is held at the edge: each pass takes a little and each mend gives a little back. GONE into REC with LENGTH at KEPT, and when the loop has died it takes a new one, of the same length, from whatever is playing then. SHED into a reverb and OUT to the mix, and the loop goes from dry into the room as it dies. HEAD or GAP to another voice, and the holes play it.

**Kept with the patch.** The tape, its wear and its passes are saved with the patch, so a patch opens with its loop as worn as it was left. The tape is kept in the patch's own folder (60 seconds at 48 kHz is 23 MB) and is written again only when it has been recorded on. A recording still under way when the patch is saved is not kept. The module's menu loads a loop from a WAV or AIFF file, as new tape; saves the loop to a file, as it was recorded or as it sounds now; and clears the tape.

**Another grain.** The tape's grain, which says where it is weak when FIRST is in the middle, is made from the sound on it, so the same recording always dies the same way. The menu's Grain gives the same recording one of seven other grains, each as fixed as the first: MEND the loop, choose another, and hear it die somewhere else. A grain changed while the tape is wearing leaves the holes that are there and starts the new ones in its own places. The choice is kept with the patch.

**What to expect.** The wearing is a model: real oxide does not come off to a law. Recording is always at the speed in the middle and runs true, whatever SPEED and WOW say; a DUB with WOW up is laid down where the wavering head is. A loop saved to a file as it sounds is saved as one head hears it, without its wow or its drag, so that the file's end still meets its start. SPEED above the middle can fold the top of a bright sound back down. A loop recorded to CLOCK is whole beats long, but the tape is not stretched to fit afterwards: a clock that changes its pace leaves the loop behind, and so do SPEED and DRAG, which change how long it takes to come round. The catches of DRAG are the same ones each time the patch is opened, but not the same from one pass to the next. A loop from a file is taken as it is, so a file that is not a clean loop clicks where its end meets its start, and a file longer than 60 seconds gives its first 60. A polyphonic cable at an input is summed. Each Brosnian holds a minute of tape in memory whether it is used or not. Bypassed, the module passes its input.

## Eft: a ladder of echoes, each at a jack of its own

Eft is a delay whose echoes are a row of four, each made from the one before and each a step further up or down a ladder of pitch. It is 40 HP wide. Every echo has three jacks of its own: its sound, a gate that is high while it sounds, and its note as a voltage, so the echoes can be had apart, and can play other voices. Told the note that is being played, the ladder stays in key. (The name is Old English for again, back, afterwards.)

Patch a sound into IN L and take OUT L and OUT R. As it comes out of the browser it is a delay in rising fifths, 375 ms apart: play one note and it comes back a fifth up, then a ninth, and on up out of hearing.

**A row.** The second echo is made from the first, the third from the second and the fourth from the third, and what is done to an echo on its way is done again to the next: its step of pitch, its tone, its chirp and its sag. So the fourth has had four of each. With ROUND on, the fourth goes back in at the first and the row is gone round again for as long as REPEATS lets it: the fifth echo comes out where the first did, the sixth where the second did. With ROUND off there are four echoes and no more.

**The screen** is a staff for the echoes: time from left to right, pitch up and down. The mark at the left is the sound, and each echo is a mark at its place in time and its height on the ladder, brighter the louder REPEATS leaves it and lit while it sounds, with a red bar beside it for its level. Beside each mark is how far it is from the sound, or the name of its note when the ladder is a scale or a chord. Above are what a step is and the first gap. Under the staff is a line for the supply, red as it empties. In red, the things that are not as they are at rest: a share of the beat when there is a clock, BACKWARDS, the choice for past two octaves, WAITING and how much is being kept.

**The ladder.** STEP is how far each echo is from the one before, and STEPS BY is what a step is.

- *Semitones.* -12 to +12, in whole semitones. Fifths that climb out of hearing, octaves that sink. The menu lets STEP move between semitones, for echoes that drift a few cents each.
- *Notes of a scale.* -7 to +7 notes of the scale that ROOT and SCALE name. For this the module has to know what note the sound is, and it does not listen for it: it is told, at V/OCT, by whatever is playing the voice. So one note in C major with STEP at two notes comes back a third above, then a fifth, a seventh, a ninth, and the thirds are major or minor as the scale has them, where a fixed interval would have left the key by the third echo. A note that is not in the scale is taken as the nearest that is. The scales are chromatic, major, minor, harmonic minor, dorian, phrygian, and the major and minor pentatonics.
- *Notes of a chord.* The rungs are the notes of one chord on ROOT, in every octave, and the SCALE knob chooses the chord, from twenty. Each echo goes to the next note of the chord above (or below, or STEP notes at a time). A note that is not in the chord goes to the nearest that is at its first echo, so whatever is played, its echoes resolve into the chord.
- *Hz.* Every echo is moved by the same number of Hz, -500 to +500, fine near the middle. This is a shift of frequency, not of pitch: every partial moves by the same amount, so a harmonic sound comes back clangorous, and more so each time. ROOT, SCALE and V/OCT are not used.

The note is taken as the sound goes in and travels with the sound from echo to echo, so a new note played while the old one's echoes are still sounding does not move them. With no cable at V/OCT the sound is taken to be the ROOT.

Past two octaves from the note it began as, an echo goes on, up out of hearing or down into the floor. The menu has two other ways: it stops there, or it comes back an octave and goes on, so that a ladder never ends.

**The echoes as notes.** PITCH 1 to 4 give each echo's note at 1 V/oct: the note that came in at V/OCT, moved as far as that echo has been moved. With GATE beside it an echo can be played by another voice altogether: a resonator struck at the second echo's note, a drone tuned by the fourth. A PITCH jack holds its note from one echo to the next, so a voice still ringing stays where it was put. It goes flat with SAG, as the echo does. With no cable at V/OCT the notes are counted from ROOT, with C at 0 V. In Hz there is no note to give, and PITCH passes what came in.

**Time, and LEAN.** TIME is the gap before the first echo, 20 ms to 4 s. With a cable at CLOCK it is a share of the beat: a quarter, a third, a half, two thirds, three quarters, one beat, one and a half, two, three or four. A gap that is changed slides to its new length, and the pitch bends as it does, as tape would.

LEAN makes the gaps unequal. In the middle every gap is the same. With the switch at FREE, each gap is the one before times a ratio: to the right the echoes close up, halving at full, like a ball coming to rest; to the left they spread out, doubling at full. At TIED the ratio is taken from the pitch: with LEAN full right an echo an octave up comes after half the gap and a fifth up after two thirds, as a tape played faster would have it, and echoes that step down spread out. Full left is the other way about. With no step of pitch TIED does nothing, and in Hz it is as FREE. A gap is never under 5 ms or over 8 s.

**SAG.** The module has a supply, which loudness draws down and which fills again in the time RECOVER says. SAG is how much the loudness asks of it: nothing at zero; at the middle, a mix peaking at 5 V asks for all of it; at full, one peaking at 1.25 V does. As the supply empties, every echo is made flatter, duller and quieter on its way: with it empty, 2 semitones flat, its top rolled off from 1 kHz, and 3 dB down, for each echo. So the fourth echo of a starved delay is 8 semitones flat and far away, and as the mix clears the echoes come back up into tune. What the supply listens to is MIX IN, so the whole mix can pull the echoes down. With no cable there it listens to the module's own sound and echoes. SAG takes a ladder that is in key out of key. That is what it is for.

**WAIT.** With WAIT on, the echoes are held while sound is coming in and let go when it stops: the delay answers and does not talk over. The sound has stopped when the input has been quiet (under 0.05 V) for as long as GAP says. Then the first echo comes one TIME later, with the whole phrase in it, in order, its rests as they were played. With a cable at CLOCK it is let go on a beat. While it waits it keeps up to 30 seconds, and past that the oldest is lost. Echoes already on their way when the waiting starts stop where they are and go on from there. Having spoken, the delay is behind the playing by as long as it waited; it makes that up in the next silence that is longer than the first gap, by passing over the silence, and the screen says how far behind it is until then. The jack beside WAIT is a gate: while it is high the echoes are held whatever is coming in, so a sequencer can say when the delay may speak. Turning WAIT off, with no cable in its jack, drops anything still kept.

**CHIRP.** Each echo is passed through a chain of all-pass filters, which leave every frequency at its own level but do not pass them all at the same time. To the right the highs come first and the lows after: a click becomes a short falling sound, and the next echo a longer one. To the left the lows come first and it rises. In the middle the chain is out of the path. At full, one echo's smear is about 25 ms and the fourth's four times that.

| Control | What it does |
|---|---|
| STEP | How far each echo is from the one before, up to the right and down to the left. As it comes, +7 semitones |
| STEPS BY | What a step is: semitones, notes of a scale, notes of a chord, or Hz |
| ROOT | The key's root, or the chord's |
| SCALE | The scale when STEPS BY is at the scale, and the chord when it is at the chord |
| REPEATS | How loud each echo is beside the one before, from nothing to a little over the same (110%). With ROUND on and REPEATS at the top the echoes never end; each is held under 10 V by a soft limit |
| ROUND, and the jack beside it | Whether the fourth echo goes back in at the first |
| TIME | The gap before the first echo, 20 ms to 4 s, or a share of the beat |
| FLIP, and the jack beside it | Each echo is the one before, backwards, in pieces as long as its gap. So the first echo is backwards, the second the right way round again, the third backwards |
| LEAN | The gaps unequal: closing up to the right, spreading out to the left |
| FREE / TIED | Whether LEAN's ratio is its own, or taken from the pitch |
| SAG | How much loudness draws on the supply. At nothing the echoes are left alone |
| RECOVER | How long the supply takes to fill again, 0.25 s to 16 s |
| CHIRP | Each echo smeared: falling to the right, rising to the left, none in the middle |
| TONE | Each echo darker than the last to the left (its top rolled off, down to 800 Hz at full), thinner to the right (its bottom, up to 800 Hz). In the middle, as it is |
| WAIT, and the jack beside it | The echoes held while sound comes in. The light blinks while they are held |
| GAP | How long a quiet has to be before WAIT lets the echoes go, 50 ms to 2 s |
| WALK | Where the echoes sit at OUT. To the right they step across from left to right, the first on the left and the fourth on the right; to the left they go from side to side. In the middle they are all in the middle |
| MIX | The sound alone at nothing, the echoes alone at full, and both whole in the middle |
| The jacks under STEP, REPEATS, LEAN, SAG and CHIRP | CV for each, added to the knob: 10 V covers the knob's whole range |
| The jack under TIME | 1 V/oct: a volt up halves the time, a volt down doubles it. With a clock it is added to the knob, 10 V across its range |
| IN L, IN R | The sound. The right takes the left when it has no cable. The two are added to make the echoes; the sound itself stays in stereo at OUT |
| V/OCT | The note being played, for steps of a scale or a chord |
| CLOCK | A pulse a beat. TIME becomes a share of the beat, and WAIT lets go on a beat |
| MIX IN | What the supply listens to. With no cable, the module's own sound |
| RETURN | What comes back from SEND, on its way round to the first echo |
| OUT L, OUT R | The sound and the echoes |
| SUPPLY | The supply as a voltage, 10 V full to 0 V empty |
| SEND | The fourth echo, on its way round |
| ECHO 1 to 4 | Each echo alone. Later times round come out where they fall: the fifth echo at 1, the sixth at 2 |
| GATE 1 to 4 | High while that echo is sounding. The gate is made from the sound as it comes in and travels with it |
| PITCH 1 to 4 | That echo's note, 1 V/oct, held until its next |

The jacks beside ROUND and FLIP are gates: while one is high, it is the other way round from its button. Every jack is high from 1 V and low again at 0.1 V.

**The way round.** SEND and RETURN are in the way from the fourth echo back to the first. With no cable at RETURN the fourth echo goes straight round. With one, what goes round is what comes back, so a distortion, a resonator or a reverb can sit there and every time round goes through it once more. With ROUND off nothing goes round, and SEND is still the fourth echo.

**The menu.** What an echo does past two octaves: goes on, stops there, or comes back an octave. Whether STEP moves between semitones. The window, which is how long the heads that move the pitch read before they cross: short (20 ms) is quick and flutters more, long (80 ms) is smoother and smears more, and it comes at the middle (40 ms). And whether a cable in an ECHO jack takes that echo out of OUT; it does not unless chosen, so that an echo can be sent somewhere else and still be heard in its place.

**Patched to other things.** GATE 1 to 4 into four drums, and one hit is answered by four others in a row, as close together as LEAN puts them. PITCH and GATE of each echo into a voice of its own, MIX IN from the mix and SAG up, and the answering voices go flat together when the piece is loud. A clock at CLOCK and WAIT on, and a phrase is answered on the beat after it ends. ECHO 2 and ECHO 4 to one side of a mixer and 1 and 3 to the other, with the menu's choice taking them out of OUT.

**What to expect.** It does not hear pitch. Steps of a scale and of a chord work from the note at V/OCT, one note at a time: a chord played in is moved whole, by the step its named note takes, and its other notes may leave the key. The pitch is moved by two heads on a short line, read faster or slower than it is written and crossed over as each runs out. It keeps the time and moves the pitch and it is not clean: there is a flutter at the rate of the crossing, most on sounds with no pitch of their own, and since every echo passes one more of them the fourth has four. Each head starts where its sound best matches the other's, so a held note stays in tune and at its level; an echo can begin up to half a window early. An echo that is moved up has its top taken off first, so that it does not fold back down. No one echo is moved more than two octaves. LEAN starts again each time round: the gaps are a row of four, gone round. The echoes are mono, and stereo is where WALK puts them. WAIT gives up keeping time unless there is a clock to let go on. A polyphonic cable at an input is added together. The lines are kept in memory, about 18 MB at 48 kHz and four times that at 192 kHz.

## Scræf: a spring tank to strike, slacken and lay a hand on

Scræf is a spring tank made in code, so that the things a real one does when it is mistreated can be played. Its three springs can be struck by triggers, together or each alone. They go slack and tighten under a knob and a voltage, and whatever is ringing in them bends as they do. Thrown far enough they meet the case, with a clatter and a trigger each time. A gate lays a hand on them. It is 34 HP wide. (The name is Old English for a cave, a hollow.)

Patch a sound into IN L and take OUT L and OUT R. As it comes out of the browser MIX is at the tank alone: three springs, 32, 40 and 55 ms there and back, ringing for two and a half seconds. Turn MIX to the middle to have the sound whole beside it. Or patch nothing in, and press STRIKE.

**A spring.** The sound is put in at one end by the driver and heard at the other by a pickup, half a trip later. It goes back and forth, so it is heard again each trip, a little quieter. The low part of a sound travels fastest and the high part comes after, so a click arrives as a short rising chirp, and each trip stretches it further: that is the drip of a spring. Nothing much above the spring's top gets through at all. As it comes the top is 4 kHz.

**The screen** shows the springs, from the driver at the left to the pickups at the right, between the two walls of the case. A tight spring is close wound and straight; a slack one opens out and hangs. They shake as far as they are being thrown, and a spring that is touching the case is red. A hand, when one is on them, is a bar across. Above are each spring's time there and back and the top of what it passes. In red, the things that are not as they are at rest: how far the springs have given, HELD while a hand is on them, and HOLDS ITSELF UP when FEED is far enough up for the tank to go on sounding by itself.

**TENSION** is how tight the springs are. Slack, a spring is slow, low and dark: at the knob's slack end the trips are four times as long and the top is down at 800 Hz. Tight, it is quick and bright: at the tight end the trips are a third as long and the top is up near 14 kHz. A change of tension is a change of length, and it slides: whatever is ringing is bent down as the springs go slack and up as they tighten. The jack under the knob is 1 V/oct, added to the knob: a volt up halves the trips. The springs go no slacker than the knob's slack end, and with a voltage they tighten as far as an eighth of their length.

**GIVE** makes the springs slacken under their own work. The harder they are moving, the more they give, up to two octaves at full; at the middle of the knob, a spring moving at 5 V gives all of that. Left alone they come back in the time RECOVER says, 0.25 s to 16 s. So a loud passage sinks and darkens and climbs back afterwards, and a hard blow falls in pitch as it rings.

**STRIKE.** A blow throws the springs with no sound coming in. The button strikes all three, and so does a trigger at STRIKE; STRIKE 1, 2 and 3 strike one spring each. The height of the trigger is how hard: 10 V is as hard as it goes, and a harder blow is shorter as well as bigger, so it is brighter. The button strikes at half strength, and the menu changes that. WHERE is where the blow lands: at the end, which gives one wave, heard once a trip; or towards the middle, which gives two, one each way, heard twice a trip at times that move with the knob.

**The case.** A spring thrown as far as the wall is stopped there, and what would have gone past is thrown back at half its size. That is heard as a clatter, and each time a spring that was clear meets the wall, CLASH gives a 1 ms trigger and its light blinks. CASE is how near the wall is. As it comes a spring has to be thrown 15 V to meet it: a sound at 5 V mostly does not, a blow at half strength (12 V) falls just short, and a blow at full strength (24 V) meets it. With CASE right up the wall is at 1.5 V and nearly everything clatters; right down it is at 60 V and nothing does. A slack spring hangs nearer the wall: at two octaves slack the wall is half as far. DRIVE is how hard the sound is put in, from a quarter to eight times, once as it comes. The driver gives way as it is pushed past about 12 V, so DRIVE far up is a distortion before the springs as well as a way into the case.

**HAND.** While the HAND button is held, or the gate beside it is high, a hand is on the springs. GRIP is how firmly. At full a ringing tank is gone in 30 ms; in the middle it takes 200 ms; at the bottom the hand hardly touches them. What the hand takes does not come back when it lifts, and a blow under the hand is a thud. A gate that is high for the length of a note and low after it gives a tail that is cut when the note ends.

**FEED** sends what the pickups hear back to the driver. A little lengthens the tail. Far enough up, the tank holds itself up: once started by a sound or a blow, it goes on howling at whichever of the springs' own notes is strongest. TENSION moves the howl up and down, GIVE makes it sag, the case and the driver hold its size, and HAND stops it.

| Control | What it does |
|---|---|
| TENSION | How tight the springs are, from two octaves slack to a little over an octave and a half tight. In the middle, as they come |
| GIVE | How much the springs slacken as they are worked. At nothing they do not |
| DECAY | How long the bottom of the sound rings, 0.5 s to 10 s. As it comes, 2.5 s |
| DRIVE | How hard the sound is put into the springs, a quarter to eight times |
| FEED | The pickups back to the driver |
| MIX | The sound alone at nothing, the tank alone at full, and both whole in the middle |
| SPREAD | How unlike the three springs are. At nothing all three are 42 ms there and back; at full the longest is three times the shortest |
| WIDTH | The springs set out at OUT: the first on the left, the second in the middle, the third on the right. At nothing, all in the middle |
| SWAY | The springs' lengths wander slowly, so that what rings in them drifts in pitch. Much more on slack springs than on tight ones |
| RECOVER | How long springs that have given take to come back, 0.25 s to 16 s |
| DAMP | How fast the top of the sound dies beside the bottom. The high part of a sound is slower round a spring, so with DAMP right down it rings longer than DECAY says; in the middle it is a little shorter, and right up it is gone in well under a second |
| CASE | How near the wall is: 60 V away at nothing, 15 V as it comes, 1.5 V at full |
| SPRINGS | One, two or three springs in the tank. With two, they are left and right; one is in the middle |
| WHERE | Where a blow lands, from the end of the spring to its middle |
| HAND, and the jack beside it | A hand on the springs while the button is held or the gate is high |
| GRIP | How firmly the hand damps |
| STRIKE, and the jack beside it | A blow on all three springs |
| STRIKE 1, 2, 3 | A blow on one spring |
| The jack under TENSION | 1 V/oct: a volt up halves the trips, a volt down doubles them |
| The jacks under GIVE, DECAY, DRIVE, FEED and MIX | CV for each, added to the knob: 10 V covers the knob's whole range |
| IN L, IN R | The sound. The right takes the left when it has no cable. The two are added to go into the springs; the sound itself stays in stereo at OUT |
| OUT L, OUT R | The sound and the tank |
| SPRING 1, 2, 3 | Each spring alone, as its pickup hears it, whatever MIX and WIDTH are |
| MOTION | How hard the springs are moving, 0 to 10 V: the loudest spring's level, quick to rise and falling in about a tenth of a second |
| CLASH | A 1 ms trigger each time a spring meets the case |

Every gate and trigger jack is high from 1 V and low again at 0.1 V. A STRIKE jack that is already high when its cable goes in is not a blow; its next rise is.

**The menu.** How hard the STRIKE button strikes: a quarter, half, three quarters, or as hard as it can.

**Patched to other things.** Three triggers into STRIKE 1, 2 and 3 with nothing at the inputs, and the tank is a three-note instrument, tuned by TENSION and SPREAD. CLASH into a drum, and the drum plays whenever the tank is overdriven. MOTION into a filter or a VCA elsewhere, and that follows the springs' tail and not the sound that made it. A sequencer's gate into HAND for a tail that stops dead on the beat. A slow voltage at TENSION and FEED far up, for a howl that can be led about. SPRING 1, 2 and 3 to three strips of a mixer, to place and treat each spring apart.

**What to expect.** The springs are made in code, from a delay, a chain of all-pass filters that makes the chirp, and a wall; it is not a recording of any tank, and there is one wave in each spring. The sound is put in at a size that keeps the tank about as loud whatever DECAY is, so a long DECAY is not a louder tank, and a steady tone that sits on one of a spring's own notes builds up and can meet the case even as it comes. The howl with FEED up moves with TENSION and is not in tune. HOLDS ITSELF UP on the screen is worked out from FEED and DECAY, not heard. Every output is held under 10 V by a soft limit that begins at 6 V. The tank is mono in and stereo out: its width is where the springs are set, and a spring by itself is in the middle. A spring taken out with SPRINGS fades in 20 ms and comes back empty. A polyphonic cable at an input is added together.

## Weder: storm modulation

Weder plays the weather of England as voltages, a day at a time, from 1 January 1772 to the end of 2025. Each day's temperature is the one that was measured, and from 1931 so is its rain. The pressure and the wind are reckoned from those. Inside each day the gusts, the drops of rain and the thunder are made to fit it, by arithmetic and not by dice, so that a day is the same every time it is played. It makes no sound: it is fourteen outputs to patch to other things. It is 22 HP wide. (The name is Old English for weather.)

As it comes out of the browser TODAY is lit and YEAR is at 1947, so it begins at midnight on today's date in 1947, and a day lasts four seconds. Take TEMP to a filter, WIND to a level, DROPS to something struck, and let it run.

**What is on record, and what is not.** The mean temperature of each day in central England is on record from 1772, and the lowest and highest of each day from 1878. The rain that fell on England and Wales each day is on record from 1931. Nothing else is. Before 1878 the lowest and highest are reckoned either side of the day's mean, by the swing that month usually has. Before 1931 the rain is made: it comes in spells as the real rain does, and its days are as dry and as wet as the real days are, as often, but which days are wet is the module's own doing. The pressure and the wind are reckoned for every day of every year, and are nobody's measurement. The screen says which is which for the day being played: MEAN, LOW, HIGH and RAIN are lit when that figure is on record and dim when it is not.

**The place.** YEAR and DATE name a day, and the weather starts from midnight on it. With TODAY lit, today's date is used in place of DATE, in whatever year YEAR says; turning DATE puts TODAY out. The 29th of February in a year without one is the 1st of March. From the place, time runs on: after forty days it is forty days past the place, and the screen has the date in full. Turning YEAR or DATE moves the weather by as much as the knob was moved, at the same hour and as many days on; RESET goes back to midnight at the place. The jack under YEAR adds to the knob, 10 V for the whole record; the jack under DATE adds days, 10 V for a year of them.

**Time.** DAY is how long a day lasts, from a tenth of a second to ten minutes. With a clock at the jack under it, DAY is how many of the clock's pulses make a day: 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 or 64. The weather then waits for the clock. It takes two pulses to know how long a day is, and if the clock stops, the weather stops at the next pulse's place in the day until it comes. SPAN is how many days go by before the weather goes back to the place and plays them again: 1, 2, 3, 7, 14, 30, 90 or 365, or never. At never it plays on to the end of 2025 and then begins again at 1772. RUN stops and starts it; a gate at RUN's jack does the opposite of the button, so with the button out the weather runs while the gate is high.

**Longer days.** *A day lasts*, in the menu, stretches what DAY's knob gives. *What DAY says* is the knob as it is. *Ten times what DAY says* takes the knob from one second to a hundred minutes. *A true day of 24 hours* is that, whatever the knob says, and the weather then moves as slowly as weather does. The knob's own reading says which is chosen. A clock at the jack still leads as before.

**The slow weather.** TEMP is the temperature: 0 V at -6 °C and 10 V at 29 °C, a volt for every three and a half degrees, pressed in gently at each end so that the coldest and hottest days on record still fit. Through a day it is lowest at sunrise and highest in the middle of the afternoon. GLASS is the pressure, as a barometer's glass has it: 0 V at 985 millibars and 10 V at 1035. It is high through settled weather and low through unsettled, lowest on the wettest days, and it starts to fall the day before rain. LIGHT is daylight: nothing at night, and by day the height of the sun over central England, dimmed by cloud when the weather is unsettled, when it rains, and on a day whose temperature hardly moved. A clear midsummer noon is 10 V, a clear midwinter noon under 3. FROST is a gate, high while it is under freezing. NEW DAY is a trigger at midnight.

**Settled and unsettled.** The weather is unsettled when three days running are wet enough and settled when they are dry enough, and it stays as it is in between. CHANGE is a trigger when it turns from one to the other, about 37 times a year, at an hour of its own each time. The screen says which it is.

**The wind** is reckoned. Its strength is greater in unsettled weather, on wet days, when the glass is moving fast, and in winter. Where it is from goes by how warm the day is for the time of year: a mild winter's day has it from the south-west and a bitter one from the north and east; a hot summer's day from the south and east, a cool one from the north-west. It goes round to the south ahead of rain and to the north-west behind it. WIND is its strength, 0 to 10 V; a middling day is near 3.5 V. WEST and SOUTH are the wind in its two parts, 5 V either way: WEST is up when it is from the west and down when it is from the east, SOUTH up from the south and down from the north. GALE is a gate, high while WIND is over 8.5 V; some tens of days in a year have one.

**GUST** puts gusts on the wind, in its strength and in where it is from: none at nothing, as a real wind has them in the middle, twice that at full. The gusts are rough at every scale, from sixteen seconds down to a quarter of a second, whatever DAY is, with squalls under them that belong to the hours of the day. So at four seconds a day WIND is a restless voltage, and at ten minutes a day it is a wind.

**Rain.** A day with under half a millimetre is dry. A day of one millimetre rains for about a sixth of it and a day of thirteen for most of it, in long falls when the weather is unsettled and in showers when it is not. RAINING is a gate, high while it rains. DROPS is a trigger for each drop: about one a second in drizzle, up to thirty a second in a downpour.

**Thunder.** A day whose highest was over 19 °C and which had more than 4 mm of rain is a thundery day: about ten a year as recorded, most of them in summer. Its storm is overhead at some time between one in the afternoon and eight at night, with a downpour under it. FLASH is a trigger for each stroke of lightning, at least three in a storm and more the longer a day lasts. THUNDER is the rumble that follows each one, 0 to 10 V: at once and large when the storm is overhead, as much as two and a half seconds after the flash and smaller when it is coming or going.

**STORM** is how much weather there is. In the middle it is as recorded. Turned down, the rain thins and the wind eases, to no rain at all and six tenths of the wind at the bottom. Turned up, the rain is up to four times what fell and the wind up to fourteen tenths, and it takes less heat and less rain to make a thundery day, so there are many more of them.

**The screen** is a chart of the last three days, the newest at the right, with a line at each midnight and a dotted one at freezing. The bright line is the temperature and the dim one the glass. The wind is the ragged band along the bottom. Rain hangs from the top in red, longer the harder it falls, and lightning lights the whole chart. Above are the date and the hour, and SETTLED or UNSETTLED. At the right a vane points the way the wind is going, with where it is from under it. Below are the temperature, the glass, the wind by name from CALM to STORM, and DRIZZLE, RAIN or DOWNPOUR when it is raining; and at the right the four figures, lit or dim.

| Control | What it does |
|---|---|
| YEAR | The year of the place, 1772 to 2025. As it comes, 1947 |
| DATE | The date of the place, 1 January to 31 December |
| TODAY | Lit: today's date is used in place of DATE. As it comes, lit |
| DAY | How long a day lasts, 0.1 s to 10 min; as it comes, 4 s. With a clock patched, how many pulses make a day |
| *A day lasts* (menu) | What DAY says, ten times what DAY says, or a true day of 24 hours |
| SPAN | How many days before it goes back to the place: 1, 2, 3, 7, 14, 30, 90, 365, or never. As it comes, never |
| GUST | Gusts on the wind: none, natural in the middle, twice natural at full |
| STORM | Dry at nothing, as recorded in the middle, heavy at full |
| RUN, and the jack beside it | Lit, the weather runs. A gate at the jack does the opposite |
| RESET, and the jack beside it | Back to midnight at the place |
| The jack under YEAR | Added to the knob: 10 V is the whole record |
| The jack under DATE | Days added to the date: 10 V is a year of them |
| CLOCK, the jack under DAY | A clock to lead the weather |
| The jacks under GUST and STORM | CV for each, added to the knob: 10 V covers the knob's whole range |
| TEMP | The temperature, 0 V at -6 °C to 10 V at 29 °C |
| LIGHT | Daylight, 0 to 10 V |
| GLASS | The pressure, reckoned: 0 V at 985 mb to 10 V at 1035 mb |
| WIND | The wind's strength, reckoned, with its gusts: 0 to 10 V |
| WEST, SOUTH | The wind in two parts, 5 V either way |
| GALE | A gate, high while WIND is over 8.5 V |
| DROPS | A trigger for each drop of rain |
| RAINING | A gate, high while it rains |
| FLASH | A trigger for each stroke of lightning |
| THUNDER | The rumble after each flash, 0 to 10 V |
| FROST | A gate, high under freezing |
| CHANGE | A trigger when the weather turns settled or unsettled |
| NEW DAY | A trigger at midnight |

Every trigger is 10 V for a millisecond and every gate is 10 V. Every gate and trigger jack is high from 1 V and low again at 0.1 V. A RESET or CLOCK jack that is already high when its cable goes in is not a trigger; its next rise is. NEW DAY also fires when RESET is pressed and when SPAN goes back, and when a turn of YEAR or DATE lands on another day; no drop, flash or CHANGE fires for days that were passed over. The patch keeps how far the weather had got.

**Patched to other things.** TEMP to a filter's cutoff, for a sound that opens through the day and closes at night, further in July than in January. DROPS to a struck voice and RAINING to its level, for rain that comes and goes as it did. FLASH to a drum and THUNDER to the size of a reverb. GLASS to a sequencer's transpose, slowly. WEST and SOUTH to the two sides of a pan or of a joystick's inputs. CHANGE to change a pattern, a few times a month. FROST to mute something. A slow voltage at YEAR, to hear the same week in one year after another. A clock at CLOCK with DAY at 16, for a day to a bar.

**What to expect.** The temperatures are those of central England and the rain is that of England and Wales as a whole, so it is nowhere's weather exactly. Because the wind and the glass are reckoned from temperature and rain, a day famous for its wind is only as windy here as its rain makes it: the night of 15 October 1987 is a near gale, not the storm it was. A day is the same every time it is played at the same length of day. At another length its figures are the same but its gusts and drops fall differently, because they are made to the second and not to the hour. The hours are by the sun: noon is when the sun is highest. The weather is worked out 6000 times a second or a little more, and the voltages go in a straight line from each working to the next. It costs about a tenth of one per cent of a processor.

**The record** is two of the Met Office Hadley Centre's datasets: HadCET, the Central England Temperature series, and HadUKP, England and Wales precipitation. Contains Met Office data, © Crown copyright, used under the [Open Government Licence](https://www.nationalarchives.gov.uk/doc/open-government-licence/); the source is [www.metoffice.gov.uk/hadobs](https://www.metoffice.gov.uk/hadobs/). The series are described in Parker, Legg and Folland (1992), *A new daily Central England Temperature series, 1772-1991*, Int. J. Clim. 12, 317-342; Legg et al. (2025), Geoscience Data Journal, doi:10.1002/gdj3.284; and Alexander and Jones (2001), Atmospheric Science Letters, doi:10.1006/asle.2001.0025. The figures are unchanged; they have been packed into one file for the module.

### Expander: nature sounds

Weder Expander is the place the weather falls on, as sound: wind, trees, rain, thunder, water, birds and insects, in a wood, a garden, a field, a moor, a shore or a machair. Every sound is made as it plays; nothing is a recording. It is 32 HP wide. Place it so it touches the right-hand side of Weder and it links by itself (the light by its name comes on). Weder then tells it the weather with no cable, and more of it than Weder's jacks carry: the date and the hour, every drop of rain, every stroke of lightning and how far off it was.

Take LEFT and RIGHT to a mixer. As the two come out of the browser a day lasts four seconds, which is weather at a gallop: the wind and the rain keep up, but the hours go by too fast for a dawn chorus. Turn Weder's DAY up to ten minutes, or choose a longer day in Weder's menu, and the place keeps its hours.

**Two paces.** The weather can run fast; the sounds cannot. A blackbird's verse takes two or three seconds however long a day is, and a wave on a shore takes eight. So each sound takes the time it takes, and what Weder says decides what may begin and how loud. A verse, a wave or a roll of thunder that has begun is finished. When a day lasts under two minutes the hour is no longer followed: the birds are then the whole day's cast together, thinned, with the night's birds in for the share of the day that is dark. From two minutes a day upward the dawn chorus comes at dawn. With Weder stopped the weather holds where it is and the place plays on, for as long as you like, in that afternoon.

**PLACE** says what stands around you: what the wind moves, what the rain falls on, what water is near and who lives there. Each layer can then be taken off the place's choice by its own knob or the menu.

| PLACE | The wind moves | Rain falls on | Water | Who |
|---|---|---|---|---|
| WOOD | oak, with birch at its edge | leaves, and earth when the trees are bare | a burn | blackbird, robin, song thrush, wren, great tit, chiffchaff, wood pigeon, cuckoo, tawny owl, woodpecker, rook |
| GARDEN | birch | slate | a drip | blackbird, robin, song thrush, wren, great tit, wood pigeon, tawny owl, house sparrow, swift, herring gull; bees |
| FIELD | long grass, with an oak in the hedge | earth | a drip | skylark, yellowhammer, lapwing, rook, wood pigeon, cuckoo; bees and grasshoppers |
| MOOR | heather | earth | a burn | curlew, lapwing, red grouse, skylark, cuckoo, wren; midges |
| SHORE | marram grass | water | the sea on shingle | herring gull, oystercatcher, curlew |
| MACHAIR | grass and flowers | grass | the sea on sand | corncrake, lapwing, oystercatcher, skylark; bees, grasshoppers and midges |

The weather is central England's in every place, since that is the record Weder has. The place is what the weather meets, not where the weather is from.

**The seven layers** stand in seven columns. Each has its LEVEL at the top, a knob of its own under that, a light that shows it sounding, and at the foot an output of its own. A layer with a cable at its output leaves LEFT and RIGHT, so one layer can go through an effect of its own, or be left out.

**WIND** is the rush of air past your ears: louder and higher as the wind rises, with nothing at all in a calm. Over force 6 it buffets. Thin things in the open whistle, each at a pitch that rises with the wind: a wire of 3 mm sings near 670 Hz in a fresh breeze of 10 m/s, and thicker ones lower. OPEN is how exposed you are, from the lee of a wall, where it is duller and quieter and nothing whistles, to out on the top.

**TREES** is what the wind moves. Leaves begin to rustle at force 2 and the rustle grows steeply from there. Oak and birch come into leaf through April, are in full leaf by the middle of May, and are bare by December; from October the leaves are dry, and louder and brighter for it. In winter a bare tree is its twigs, a low murmur. Birch leaves are small and bright, oak's larger and lower. Pine is needles, a sigh that is the same all year and rises in pitch with the wind. Reeds rattle; heather hisses; grass comes and goes in waves. Over force 6 the boughs of a tree creak, and in a gale, now and then, one breaks, with a crack, a thud and a shower of what it brings down: BROKE fires a trigger. KIND chooses what stands there: as the place has, OAK, BIRCH, PINE, REEDS, HEATHER or GRASS.

**RAIN** is made of drops. The far ones are a patter, thicker the harder it rains; the near ones are heard one by one, and each of Weder's own drops (its DROPS output) is the nearest of all, in the middle. ON is what it falls on: as the place has, or LEAVES, EARTH, WATER (where each drop leaves a bubble that rings and rises), SLATE, TIN (which rings at pitches of its own) or GLASS. Under 1 °C the rain is snow: it makes no sound, and while it falls it takes the top off every other sound in the place. Between 1 and 3 °C it is sleet, part of each. In the heavy rain under a thunderstorm there is hail, harder and bouncing. After rain the place drips on for a minute or two, slowing.

**THUNDER** takes each of Weder's strokes of lightning. A near one cracks and tears, after as long as Weder's own thunder waits; every one rolls, low, in the shape of Weder's THUNDER, darker and smaller the farther off it is. FAR puts the storm up to twice as far off as Weder says, where nothing cracks, or half as far, where most strokes do.

**WATER** is what is near. A burn is a stream of bubbles, each one ringing and rising: FLOW takes it from a trickle to a spate. The rain of the last three days swells it, and a third day of hard frost stills it to the ticking of ice. A drip is a drop or two a second with an echo of its own, more when the place is wet. The sea comes in waves, one every six to twelve seconds: each rises, breaks, and draws back, over pebbles that clatter on shingle or with a long hiss on sand. FLOW and the wind make the sea higher. The menu's *Water* chooses any of the four, whatever the place.

**BIRDS** are singers with seats. MANY is how many seats there are, 1 to 12, and each is taken by a bird of the place's cast, the likelier the more its kind sings at that date and hour. It sings its verses from there for a minute or a few, leaving a silence between them as its kind does, then moves on. Two of a kind take turns. Each verse is new: the blackbird never repeats one, the song thrush says each phrase two or three times, the great tit swings between two notes, the chiffchaff says its name, the wren is a fast burst with a trill in it, the wood pigeon coos in fives, the cuckoo has its two notes, the owl hoots and waits and hoots with a quaver. The woodpecker does not sing but drums.

- **By the date.** The robin sings all year but least in July. The blackbird sings from February to July and the song thrush from November. The chiffchaff comes in March, the cuckoo in the middle of April and is gone by the middle of July, the swifts scream over the garden from May to August, and the corncrake rasps from May to July. The owl is heard most in autumn and winter. The curlew is the moor's in spring and the shore's in winter.
- **By the hour.** Dawn has its order: the robin first, more than an hour before the sun, then the blackbird, the skylark, the song thrush, the wren, the pigeon, the great tit, the chiffchaff, and the sparrows not until the sun is up. The chorus is fullest until an hour and a half after sunrise and thinner through the day, and many sing again at dusk. The owl and the corncrake have the night.
- **By the weather.** Light rain silences most of them, and the blackbird and the song thrush sing on until it rains in earnest. A wind over force 6 silences them all. Falling snow thins them.

HUSH is a trigger: every bird falls silent at once, as when a hawk goes over, and they come back one by one over the next half minute. SONG fires a trigger for each note of the nearest bird, the one in the first seat, and PITCH is that note's pitch at 1 V/oct, brought down three octaves so that it lands where a voice can play it (the menu's *PITCH comes down by* sets how many, from none to five).

**INSECTS** are the summer's. Bees go by one at a time, each a buzz that swells and passes, from April to September when it is over 12 °C, dry, light and not blowing above force 4. Grasshoppers scrape in the grass from June to September in warm sun, in bursts, faster the warmer it is and at half the pace on a cool day. Midges are a thin whine on a still, mild dusk from June to August. MANY is how many, down to none.

**The four knobs at the right** are the place's own. PLACE is above. TUNE moves everything that has a pitch (the birds, the bubbles, the whistles, the bees) an octave either way. WIDTH takes the place from the whole width to one point. LEVEL is the whole place.

**The weather by cable.** WIND, RAIN, LIGHT and TEMP are inputs in Weder's own volts, and a cable at one is used in place of what Weder says. So Weder can keep the date and the rain while an LFO is the wind. WIND is 0 to 10 V as Weder's WIND output gives it, and 10 V is a gale. RAIN is none at 0 V and a downpour at 10 V. LIGHT is 0 to 10 V as Weder's LIGHT. TEMP is 0 V at -6 °C and 10 V at 29 °C, as Weder's TEMP.

**Away from Weder** it still plays, and the four inputs are all its weather: with nothing patched the day is still and dry. The month and the hour are in the menu, a May morning as it comes, with before dawn, dawn, afternoon, dusk and night to choose from. Weder's jacks can then be patched to it from across the rack.

**The screen** has the place at the top, with Weder's date and hour beside it, or the menu's month and hour when it is alone. Across the middle are the notes of the nearest bird over the last twelve seconds, low to high, the newest at the right: what SONG and PITCH give out. Under that is the weather in words, such as RAIN ON LEAVES, FORCE 4 IN OAK, with the temperature; and at the foot, who is singing.

| Control | What it does |
|---|---|
| The seven LEVELs | One for each layer, at the top of its column |
| OPEN | Wind: from the lee to out on the top |
| KIND | Trees: as the place has, OAK, BIRCH, PINE, REEDS, HEATHER or GRASS |
| ON | Rain: as the place has, LEAVES, EARTH, WATER, SLATE, TIN or GLASS |
| FAR | Thunder: half as far off as Weder says to twice as far |
| FLOW | Water: a trickle to a spate; a calm sea to a high one |
| MANY (birds) | How many singers, 1 to 12. As it comes, 6 |
| MANY (insects) | How many, down to none |
| PLACE, and the jack under it | WOOD, GARDEN, FIELD, MOOR, SHORE, MACHAIR. The jack adds to the knob: 10 V is all of it |
| TUNE | Everything that has a pitch, an octave either way |
| WIDTH | One point to the whole width |
| LEVEL | The whole place |
| MANY (jack) | Added to the birds' MANY: 10 V is the whole knob |
| HUSH | A trigger: the birds fall silent, and come back one by one |
| WIND, RAIN, LIGHT, TEMP (inputs) | The weather by cable, in place of what Weder says |
| WIND, TREES, RAIN, THUNDER, WATER, BIRDS, INSECTS (outputs) | Each layer alone, in mono. With a cable here the layer leaves LEFT and RIGHT |
| SONG | A trigger for each note of the nearest bird |
| PITCH | That note's pitch, 1 V/oct, three octaves down as it comes |
| BROKE | A trigger when a bough breaks |
| ENV | How loud the whole place is, 0 to 10 V |
| LEFT, RIGHT | The whole place in stereo. With no cable at RIGHT, LEFT is the two together |
| *Water* (menu) | As the place has, a burn, a drip, the sea on shingle or the sea on sand |
| *PITCH comes down by* (menu) | None to five octaves. As it comes, three |
| *The month*, *The hour* (menu) | The date and hour when no Weder is at the left. As it comes, May and the morning |

Every trigger is 10 V for a millisecond. HUSH is high from 1 V and low again at 0.1 V, and a HUSH jack that is already high when its cable goes in is not a trigger; its next rise is. The patch keeps the menu's choices.

**Patched to other things.** The place under a piece of music, quietly, with a year going by in it. BIRDS alone through a long reverb and the rest dry. SONG and PITCH to a voice of your own, so that a blackbird writes its line, or SONG alone to something struck. ENV to a filter or a level elsewhere, so that the music gives way when the storm is overhead. BROKE to a drum, a few times in a gale. A sequencer at PLACE to walk from the wood to the shore. A slow LFO at WIND with Weder keeping the date, for a wind that rises on the bar. A gate at HUSH each time the kick plays.

**What to expect.** The birds are likenesses made from a few figures each: how high and how low it sings, how long its notes and its silences are, and how its verse is built. They are not recordings and will not fool a birdwatcher. Weder throws no dice, and a date's weather, its drops and its thunder are the same every time; what this module adds is by chance, so the place under that weather is never twice the same: which verse, which leaf, which bubble. The temperature decides rain, sleet or snow at one moment and does not remember snow lying. Thunder is heard only beside Weder, which makes the strokes. It costs under one per cent of a processor.

## Æðm: breathing choir

Æðm is a choir of separate singers, made in code. There are four parts, each with a note and a gate of its own, and from one to sixteen singers to a part. Each singer is a little off the note, has a vibrato of their own, comes in a little early or late, and has lungs. They run out of breath, and breathe in turn or all together. Sung for long enough without rest they tire, and the whole choir sinks flat. It is 30 HP wide. (The name is Old English for breath.)

Patch a pitch into V/OCT 1 and a gate into GATE 1, and take OUT L and OUT R. As it comes that is eight singers on AH for as long as the gate is high. Patch the other three parts' gates and notes for a chord. A part with no cable at its gate is silent, and a part with no cable at its V/OCT takes the note of the part before it, so one pitch and four gates is four parts in unison, coming and going.

**A singer** is a buzz at the note's pitch put through a mouth. The mouth is five resonances, set by the vowel and by the size of the singer's throat. What makes many of them a choir and not one loud voice is how they differ, and each of these has a knob:

- **SCATTER** is how far apart in pitch the singers of a part are, from nothing to 60 cents; 15 as it comes. Each singer has a place of their own about the note and wanders slowly round it.
- **LISTEN** is how soon they close in on a new note. On each new note the singers land wider than SCATTER says, more often under the note than over, and then find each other: in 30 ms at one end of the knob, in ten seconds at the other, a third of a second as it comes.
- **VIBRATO** is how wide each singer's vibrato is, from none to a semitone either way. Each has their own, between 5 and 6.5 times a second, and it begins about a third of a second into a note.
- **ENTRY** is how ragged the starts and stops are: all on the gate, or spread over as much as 150 ms. A gate shorter than that is still sung by everyone.
- **THROAT** makes every throat larger or smaller, from 0.6 to 1.6 times: giants at one end, children at the other. Without it, low notes are sung by larger throats and high notes by smaller, and each singer's is a little unlike the next one's.
- **WIDTH** is how wide the choir stands. The first part is on the left and the fourth on the right, and each part's singers are spread over its place.

**TUNE** moves the whole choir up or down, three octaves either way. In the middle, 0 V at a V/OCT jack is middle C, and that is the note a part sings with no pitch patched at all; the knob says which note it has moved that to.

When a part's note moves while its gate stays high, the singers slide to it, each at their own speed. When the gate falls and rises they sing it afresh. What wanders is drawn by chance, so no two performances are the same, but each singer keeps a character: the one who is a little under the note is always that one.

**SINGERS** is how many there are to a part, and it has a jack. 10 V covers the knob, so two thirds of a volt is a singer, and a voltage under nothing takes singers away. The number can change while a part is singing. Those who step in come in on the note, each in their own time, as they do at a gate. Those who step out stop and rest, and have their breath back when they return. They leave in a fixed order, so the one voice left is always the same singer. A part is about as loud whatever its number, so what changes is how many voices are heard in it and not its level. A voltage that sits between two numbers holds the one it has, and does not flicker a singer in and out.

**VOWEL** goes from a closed-mouth HUM through OO, OH, AH and EH to EE, and anywhere between. Each mouth takes a moment to get there. On a note higher than a mouth's lowest resonance the singers open their mouths to the note, as real singers do, so near the top of the range the vowels come to sound alike.

**LOUD** is how hard they sing: soft is quiet, dull and breathy; loud is bright and uses breath faster. The height of a part's gate says how hard that part sings beside the others: 10 V is all that LOUD allows, 5 V is about half as loud, and 1 V is the softest.

**Breath.** Singing empties a singer's lungs. LUNGS is how long a full breath lasts at full voice, from 3 s to 40 s, 12 s as it comes; it is a little different for each singer, and longer when they sing softly. A breath in takes about half a second, and a singer who is breathing is not singing.

- With **TOGETHER** at nothing they breathe in turn. A singer who is getting low drops out, breathes and comes back in softly, and no more than a quarter of a part breathe at once. A held note never stops; it shimmers as singers leave and rejoin, and a part of two or three thins each time. As it comes each singer breathes about every ten seconds.
- With TOGETHER at full, when the first singer of a part needs a breath the whole part takes one. A long note is broken by gasps, about every ten seconds as it comes, and LUNGS sets how often.
- Between the two, singers follow their neighbours more or less, and the part breathes in clumps.
- When a part's gate is low its singers breathe. A rest of half a second fills them and a shorter one fills them partly, so music with rests in it never runs them out, and music without rests does.
- **BREATHE**, the button or a trigger at its jack, makes every singer who is singing breathe now. A trigger on the bar line is phrasing; triggers faster than they can sing are panting.
- A singer who cannot get a breath, because too many are already breathing, goes on to the end of their lungs: quieter, breathier and up to a quarter of a semitone flat, and then they stop and must breathe.
- **BREATH** is how much of this is heard: the air in the tone, and the breath in, which is a hiss through the open mouth. At nothing they breathe silently.

**AIR** is how full the singers' lungs are, taken together, 0 to 10 V. **GASP** is a 1 ms trigger whenever half or more of a part begin a breath together, and its light blinks.

**TIRE** is how fast the choir tires. As it comes it is at nothing and they never do. Turned up, tiredness builds while anyone is singing and goes, three times as fast, while nobody is. A tired choir sinks flat, all of it together; its singers scatter up to twice as wide, hold up to two fifths less breath and shake more. In the middle of the knob, two minutes of singing without rest puts them a semitone flat, slowly at first. At full it takes twenty seconds and goes two semitones, which is as far as they sink.

**NOTE**, the button or a trigger at its jack, gives them the note again: the pitch comes back up at once. It does not rest them, so a tired choir starts to sink again straight away.

**FLAT** is how far the choir has sunk, at 1 V/oct: 0 V in tune, -83 mV a semitone flat. Patched to the pitch of everything else in a patch, the whole patch sinks with the choir and nothing sounds out of tune. Patched to nothing, the choir goes flat against the band.

**The screen** shows the choir as it stands: four rows, one to a part, and a mouth for each singer. A mouth is open while its singer sings, rounder or wider with the vowel, and sits above or below its row by how sharp or flat that singer is, so SCATTER and LISTEN can be seen working. It is brighter the fuller the lungs behind it. A singer who is breathing or resting is shut; one at the end of their lungs is red. At the right are the vowel, how many singers there are, how flat the choir is, how tired, and the air in it.

| Control | What it does |
|---|---|
| SINGERS | Singers to a part, 1 to 16. As it comes, 8 |
| VOWEL | HUM, OO, OH, AH, EH, EE, and anywhere between. As it comes, AH |
| THROAT | Every throat larger or smaller, 0.6 to 1.6 times. In the middle, as they come |
| LOUD | How hard they sing |
| SCATTER | How far apart in pitch the singers of a part are, 0 to 60 cents |
| VIBRATO | How wide, none to a semitone either way. As it comes, a sixth of a semitone |
| TOGETHER | Breathing in turn at nothing, in clumps between, all at once at full |
| LUNGS | How long a breath lasts at full voice, 3 s to 40 s |
| WIDTH | How wide the choir stands. At nothing, all in the middle |
| ENTRY | How ragged the starts and stops are, 0 to 150 ms. As it comes, 40 ms |
| LISTEN | How soon they close in on a new note, 30 ms to 10 s |
| BREATH | How much breath is heard |
| BREATHE, and the jack beside it | Every singer who is singing breathes now |
| TIRE | How fast they tire and sink. At nothing they do not |
| NOTE, and the jack beside it | The pitch comes back up |
| TUNE | The whole choir up or down, three octaves either way. In the middle, 0 V is middle C |
| The jacks under SINGERS, VOWEL, THROAT, LOUD, SCATTER, VIBRATO and TOGETHER | CV for each, added to the knob: 10 V covers the knob's whole range |
| V/OCT 1 to 4 | Each part's note, 1 V/oct, added to TUNE. With no cable, the note of the part before |
| GATE 1 to 4 | Each part sings while its gate is high, as hard as the gate is high. With no cable the part is silent |
| OUT L, OUT R | The choir. With no cable at OUT R, OUT L is both sides |
| PART 1 to 4 | Each part alone, in mono |
| AIR | How full the lungs are, 0 to 10 V |
| GASP | A 1 ms trigger when half or more of a part begin a breath together |
| FLAT | How far the choir has sunk, at 1 V/oct |

Every gate and trigger jack is high from 1 V and low again at 0.1 V. A BREATHE or NOTE jack that is already high when its cable goes in is not a press; its next rise is.

**Patched to other things.** FLAT into the pitch of the other voices, and TIRE up: a piece that sinks as it goes and is given the note again at each section by a trigger at NOTE. A clock's bar into BREATHE with TOGETHER at nothing, for phrases. GASP into a drum or an envelope elsewhere, so that the patch catches its breath when the choir does. AIR into a filter or a level, which closes as a long note runs on. A slow voltage at VOWEL. An envelope at SINGERS with the knob at 1, so that each note begins as one voice and the rest join it; or a slow voltage there, which thins a chord to a voice a part and fills it again. The four PART outputs to four strips of a mixer. A sequencer's accents as the height of a gate.

**What to expect.** It sounds like a synthetic choir: held vowels, and not a recording of people. There are no words and no consonants. Each part sings one note at a time, so four notes is the most at once. Up to four singers of a part have a throat each; beyond that they share, so sharers differ in pitch, timing and breath but not in the shape of their mouth. A note that falls between a mouth's resonances would be quiet and one that falls on them loud; the singers even that out most of the way, so the parts stay about level over four octaves, and a hum is quieter than an open mouth. A part of eight is a little over 1 V rms. Every output is held under 10 V by a soft limit that begins at 6 V, which the whole choir at full voice reaches. The resonances of the vowels are measurements of sung voices, the bass's and the soprano's from the table of formant values in the Csound manual, with every throat between the two; the hum is the module's own. Only the first channel of a polyphonic cable is used. Initialize rests the choir and puts it in tune.

## Windhearpe: aeolian harp

Windhearpe is a harp for the wind to play. It has up to eight strings and nothing to pluck them with: the wind is a voltage, and how hard it blows picks which harmonic of each string sings. A rising wind takes a string up its harmonic series a step at a time, a falling one takes it back down, and a gusting one wanders among them. It is 28 HP wide. (The name joins wind to *hearpe*, the Old English for a harp; the joined word is the module's own.)

Turn WIND up and take OUT L and OUT R. As it comes WIND is at nothing and the harp is silent. With WIND at 4 V it is six strings tuned to C2, most of them on their fifth to seventh harmonics, moving as the harp's own gusts move the wind.

**What the wind does.** A wire in a wind is pushed to and fro, faster the harder it blows and the thinner the wire. When that rate comes near one of a string's harmonics, the string takes it up and that harmonic sings. So a wind harp never plays its strings' own note alone but the notes over it: the octave, the twelfth, the double octave, the third above that, and on up, closer together the higher they go. The harp stops at the twenty-fourth harmonic, and at 14 kHz.

- **WIND** is how hard it blows, 0 to 10 V, at 2 m/s to a volt. The jack is added to the knob. Under 0.4 V nothing sings. Loudness goes as the wind's square, so twice the wind is four times as loud, up to 5 V, past which a string is no louder.
- **WIRE** is how thin the strings are, as harmonics to a volt of wind: from half a harmonic to four. As it comes it is one and a half, so a wind of 2 V is the third harmonic, 4 V the sixth and 8 V the twelfth, and the next harmonic comes every two thirds of a volt. Thin wire sings high in a light wind and soon runs off the top; thick wire stays low and moves slowly.
- **HOLD** is how hard a string holds on to the harmonic it is singing as the wind moves away. At nothing a string sings only in the wind that is right for it and is silent between, about a seventh of the time in a steadily rising wind. In the middle it is singing four fifths of the time, and it holds on further above its harmonic than below: the sixth is taken at 3.8 V and not let go until 4.3 V as the wind rises, and taken at 4.2 V and kept down to 3.7 V as it falls, so the same wind sounds different coming and going. At full there is always a harmonic held, and each hands straight on to the next.
- **SWELL** is how long a harmonic takes to come up once the wind has hold of it, 0.2 s to 8 s. **RING** is how long it rings on once the wind has let go, half a second to 20 s. With RING long, the harmonics the wind has left hang behind the one it is on, and a gusting wind leaves a chord.

**The strings.** TUNE is the note they are tuned to, three octaves either way of middle C; as it comes it is C2, and the knob says the note. V/OCT is added to it. The wind's pushing moves with the tuning, so the same wind picks the same harmonic whatever the note: a pitch at V/OCT plays the whole harp up and down while the wind chooses within it.

- **STRINGS** is how many, one to eight.
- **TUNING** is how they are tuned to one another: all in unison, in octaves, in fifths and octaves, or to a major or a minor pentatonic scale. In unison every string draws on the same series; in the scales the series cross, and the harp is thicker and stranger.
- **GAUGE** is how unlike in thickness the strings are. At nothing they are all alike, and in a steady wind all sing the same harmonic. Turned up, the thinner ones are pushed faster and sing higher: at full the thickest is three times the thinnest, and eight strings in one wind are spread over an octave and a half of the series.
- **STRAY** is how far out of tune with one another the strings are, up to 30 cents. Two strings on the same harmonic then beat against each other, slowly or fast.
- **WIDTH** spreads the strings from left to right, the first on the left.

**GUST** is the harp's own gusts, put on whatever wind there is, so that with nothing patched it plays by itself. A gust is so many times the wind: at a third, a wind of 4 V goes about a volt either way; at full it goes from a quarter of itself to several times, and a middling wind touches a gale. The gusts are quick and slow at once and are drawn by chance, so no two performances are the same. At nothing the wind is as steady as what it is given.

**WEST and SOUTH** say where the wind is from: positive at WEST for a wind from the west and negative for one from the east, and the same at SOUTH for south and north. Only the direction they give is used. With a cable at either, the harp hears only the wind that blows across its strings. **FACING** turns the harp round the compass: a wind from the way it faces, or from behind it, is felt whole; one from the side runs along the strings and does nothing; and between the two it is felt in part. So a wind that goes round wakes the harp or quiets it though it blows no harder. With no cable at either, FACING does nothing and all the wind is felt.

**AIR** is the wind's own whistle across the wires: a band of noise at the rate each wire is being pushed, which rises and falls with the wind and is there whether or not a string has taken it up. At full it is about as loud as the strings. **BOX** is the harp's wooden box, three resonances at 170, 390 and 950 Hz: turned up, harmonics near them come forward and the rest sit back.

**Breaking.** SNAP is the wind in which strings begin to break, from 4 V up to never; as it comes it is at never. A string breaks only while it is singing, with a crack, and the thinnest go first: with GAUGE at full the thickest stands 3 V more wind than the thinnest. A string in a wind a volt or so over its mark lasts about five seconds, less the harder it blows. A broken string is silent, and the harp plays on with what it has left. **MEND**, the button or a trigger at its jack, puts them all back; the button glows while there is a string to mend. Broken strings are saved with the patch.

**SINGS** is how loud the harp is, 0 to 10 V. **FELT** is the wind the harp feels, 0 to 10 V: what it was given, with its own gusts, and only what is across the strings. **SNAPPED** is a 1 ms trigger when a string breaks, and its light blinks.

**The screen** shows the strings, the first at the top, each drawn in the shape of what it sings: a string on its fifth harmonic shows five loops, and one letting go of one harmonic for the next shows both. Thicker strings are drawn thicker, a silent one is a dim line, and a broken one hangs, in red. Streaks of wind cross them, more and faster the harder it blows, and slanted as the wind is to the strings. Beside each string are the number of its harmonic and the nearest note to it. At the right are the wind felt, in metres a second, the tuning, how much of the wind is across the strings when that is not all of it, and how many strings are broken.

| Control | What it does |
|---|---|
| WIND | How hard it blows, 0 to 10 V, 2 m/s to a volt. As it comes, none |
| GUST | The harp's own gusts on the wind. As it comes, a third |
| WIRE | How thin the strings are: half a harmonic to four for each volt of wind. As it comes, one and a half |
| HOLD | How hard a string holds on to its harmonic as the wind moves away |
| TUNE | The note the strings are tuned to, three octaves either way of middle C. As it comes, C2 |
| STRINGS | 1 to 8. As it comes, 6 |
| TUNING | Unison, octaves, fifths, major pentatonic, minor pentatonic |
| GAUGE | How unlike in thickness the strings are. At full the thickest is three times the thinnest |
| SWELL | How long a harmonic takes to come up, 0.2 s to 8 s. As it comes, 1.5 s |
| RING | How long it rings on once let go, 0.5 s to 20 s. As it comes, 4 s |
| AIR | The wind's whistle across the wires |
| BOX | How much of the wooden box is heard |
| STRAY | How far out of tune with one another the strings are, 0 to 30 cents. As it comes, 4 |
| WIDTH | How far apart the strings are, left to right. At nothing, all in the middle |
| FACING | Which way the harp faces, round the compass. As it comes, south-west. Only with a cable at WEST or SOUTH |
| SNAP | The wind in which strings begin to break, 4 V to never. As it comes, never |
| MEND, and the jack beside it | Broken strings are put back |
| The jacks under GUST, WIRE and HOLD | CV for each, added to the knob: 10 V covers the knob's whole range |
| WIND (jack) | The wind, 0 to 10 V, added to the knob |
| WEST, SOUTH | Where the wind is from |
| V/OCT | The harp's note, 1 V/oct, added to TUNE |
| OUT L, OUT R | The harp. With no cable at OUT R, OUT L is both sides |
| SINGS | How loud the harp is, 0 to 10 V |
| FELT | The wind the harp feels, 0 to 10 V |
| SNAPPED | A 1 ms trigger when a string breaks |

The MEND jack is high from 1 V and low again at 0.1 V. One that is already high when its cable goes in is not a press; its next rise is.

**Patched to other things.** Any slow voltage is a wind: an LFO, an envelope follower on the rest of the mix, a sequencer's CV stepping from harmonic to harmonic with HOLD at full. Weder's WIND, WEST and SOUTH outputs patch straight into the three jacks of the same names, and the harp is then played by that day's weather, falling quiet when the wind goes round. A melody at V/OCT with a steady wind is a tune in one harmonic; the same melody in a gusting wind is the tune broken across the series. FELT into a filter or a reverb's level elsewhere, so the rest of the patch is in the same wind. SINGS as an envelope for something else. SNAP turned down and SNAPPED into a drum, with a slow clock at MEND: a harp that is destroyed in each gale and restrung each bar.

**What to expect.** A drone that moves: pure tones in a harmonic series, coming and going slowly, with wind noise behind them. It has no attack and no gate, and cannot be made to play a note on time; what it plays is the wind's choice among the harmonics of the note it is given. The higher harmonics are not on the notes of a keyboard: the seventh is a third of a semitone flat of the nearest one, and the eleventh half a semitone, and the note names on the screen are the nearest. Each harmonic is a sine, quieter the higher it is. Six strings in a wind of 5 V are about 1 V rms; every output is held under 10 V by a soft limit that begins at 6 V. The wind's pushing is reckoned by the rule that it goes as the wind's speed over the wire's thickness; the rest, the holding on, the box and the breaking, is the module's own and is not a model of any one instrument. Only the first channel of a polyphonic cable is used. Initialize mends the strings and stills them.

## Wóh: bent memory

Wóh is a stereo effect: a small digital memory that goes wrong in ways that stay in time and in tune. It keeps one span of the clock, writes what comes in round and round it, and reads it back a moment behind. Five of the lines that tell the reader where to look can be made to stick, and each is a note value; the machine's clock can fall, and falls only by fifths and octaves; its bits can thin; and loudness can drain the supply that sets all of that off by itself. It is 30 HP wide. (*Wóh* is the Old English for bent or crooked, and for wrong.)

Patch a sound to IN L, or to IN L and IN R, a clock to CLOCK, and take OUT L and OUT R. As it comes nothing is wrong, and what goes in comes out a sample later with nothing done to it. Press the 1/8 button.

**The memory.** SPAN is how much it holds: 1, 2, 4, 8 or 16 pulses of the clock, or with no cable at CLOCK a time from a tenth of a second to four seconds. As it comes it is four pulses, or two seconds. The writer goes once round the memory in that time and then writes over what it wrote before; the reader follows a step behind it. RESET puts the writer at the start, so that the memory begins where the bar does. The memory is never longer than sixteen seconds.

**The lines.** The reader finds its place by counting the span in halves: which half, which quarter of that, which eighth, sixteenth and thirty-second. The five buttons, **1/2, 1/4, 1/8, 1/16** and **1/32**, are those five lines. Press one and its line sticks at whatever it was, so the reader can no longer tell the two slices of that length apart and plays one of them in the other's place.

- One line stuck: every second slice of that length is the slice before it, played again. With 1/8 stuck in a span of four beats, every other half beat is the one before it.
- Lines next to one another from the top shut the reader in: 1/2 and 1/4 leave it one quarter of the span, and all five leave it a single thirty-second, played thirty-two times.
- Lines apart make figures: with 1/4 and 1/16 stuck, every other sixteenth is played twice, and every other quarter is the quarter before it over again. There are thirty-two ways for five lines to be stuck or free, and every one is made of whole slices on the span's own grid.
- A line sticks, and lets go, only on the next edge of its own slice, so a press is never early or late. Pressed during the first of a pair of slices, it is the first that is played twice. Pressed during the second, each first slice plays the second as it was the last time round, and then the second comes round itself.
- The writer is never stuck. What repeats is what has just been played, not what was there when the button was pressed, so the repeats follow the music.

The jack under each button takes a gate, and the line is stuck while the gate is high. A button's light is full while its line is stuck, and a little lower while it waits for its edge.

**HOLD**, a button and a gate jack, stops the writer: the memory goes round as it is, and the lines pick among what is in it. **LOOP** writes what the reader plays back into the memory. With nothing stuck that is the sound of a span ago coming round again, quieter each time; with lines stuck, the repeats are written where they play and are still there when the line is let go. **LEAK** is how unlike the two sides stick. At nothing they stick alike. Turned up, the shortest lines first, a line that is stuck holds the first of each pair on one side and the second on the other, so one side plays what is coming in while the other repeats, turn about: the 1/32 line from a tenth of the way up, 1/16 from three tenths, 1/8 from half, 1/4 from seven tenths and 1/2 from nine.

**The clock.** RATE is the machine's own clock, the rate at which it steps through the memory. Turned down it lands on a fifth below full, an octave, an octave and a fifth, or two octaves, and nowhere between. Everything in the memory falls by that interval and takes as much longer to go round: half as long again at a fifth, twice at an octave, three times and four. So a span of four pulses takes six, eight, twelve or sixteen, and the slices are still note values. A new rate is taken up on the next edge of a thirty-second. Sound that comes in after the clock has fallen is written and read at the same rate, so it comes out at its own pitch, but with less treble: a low clock cannot carry it. The jack under RATE is 1 V/oct, added to the knob. **LAND** at FREE lets the clock rest anywhere down to two octaves, and slide there.

**TONE** is whether a filter follows the clock down. Filtered, what the low clock cannot carry is held back, before the memory and after it: at 48 kHz, nothing over about 11 kHz with the clock an octave down, and nothing over about 5 kHz at two octaves. Raw, it is left in and folds back, and each cell is held until the next.

**The supply.** STARVE is how hard loudness drains it. At nothing it is always full. Turned up, a loud sound takes the supply down within a few hundredths of a second, and it comes back in the time RECOVER says, 50 ms to 5 s. With STARVE at two thirds a sound of 5 V empties it; at full, one of 3.3 V. It listens to what comes in, or to SIDE when there is a cable there, so a kick drum can starve a machine that is working on something else. The SUPPLY jack takes supply away directly: each volt a tenth of it.

As the supply sinks, things go wrong in the same order every time. The figures are volts at the SUPPLY output, where 10 V is full:

- From the first, DRIFT deepens, to three times its setting when the supply is empty.
- From 8 V the bits thin, a bit at a time, down to two at 3 V.
- At 6 V the clock falls one step below RATE, at 4.5 V a second, and at 3 V a third.
- Weak lines stick, the shortest slice first: 1/32 at 5 V, 1/16 at 4.2 V, 1/8 at 3.4 V, 1/4 at 2.6 V and 1/2 at 1.8 V.
- At 0.8 V it crashes. The writer stops and the reader is shut in the eighth of the span it was in, which goes round until the supply is back over 2.5 V; then it starts again on the next edge of the span.

Each mends a little above the mark where it went. A line is **weak** when it is ticked in its button's right-click menu, or in the module's: it then sticks by itself when the supply is low, and holds when it is good. A weak line's light is low while it holds. Lines that are not weak never stick by the supply, short of a crash.

**DRIFT** is the one thing here that is by chance. It is how far the pitch of a repeat wanders, from nothing to a semitone either way, slowly, and not alike on the two sides. Only repeats wander: what is passing straight through does not, and the slices still begin where they should. **BITS** is how many bits the memory keeps of each sample, 16 down to 2. The sound is squeezed before its bits are taken and opened out after, so quiet sound keeps more of them than loud: a tone of 50 mV is still there in four bits, where four plain bits would have rounded it away. Thinned sound is turned down to the loudness it came in at. **WINDOW** is the fade where two slices meet, from none, which clicks, to a fifth of the shortest slice. **MIX** sets what comes in against what the memory gives back.

**SLICE** is a 1 ms trigger each time a repeat begins. **FAULT** is a gate, high while any line is stuck. **CRASH** is a 1 ms trigger when the machine locks up, and its light stays on until it starts again. **SUPPLY** is how much supply is left, 0 to 10 V. **PITCH** is how far the clock has fallen, at 1 V/oct: 0 V at full, -0.58 V a fifth down, -1 V an octave, -1.58 V and -2 V.

**The screen** shows the memory as a bar, once round from left to right, with what is in it drawn as a wave and the halves, quarters, eighths, sixteenths and thirty-seconds ruled above it. The thin line is the writer. The slices the reader can be in are lit and the rest are dim, and the bright line with the mark under it is the reader: with nothing stuck it rides on the writer, and with lines stuck it jumps among the lit slices. At the right are the supply, the interval the clock has fallen by (FULL, -5TH, -8VE, -12TH, -15TH), the bits, and which lines are stuck. A crash is in red.

| Control | What it does |
|---|---|
| SPAN | How much the memory holds: 1, 2, 4, 8 or 16 clock pulses, or 0.1 s to 4 s with no clock. As it comes, 4 pulses, or 2 s |
| RATE | The machine's clock: full, or a fifth, an octave, an octave and a fifth, or two octaves down. As it comes, full |
| STARVE | How hard loudness drains the supply. As it comes, none |
| RECOVER | How long the supply takes to come back, 50 ms to 5 s. As it comes, half a second |
| DRIFT | How far the pitch of a repeat wanders, 0 to 100 cents either way. As it comes, 15 |
| BITS | How many bits the memory keeps, 16 to 2. As it comes, 16 |
| LOOP | How much of what is read is written back. As it comes, none |
| LEAK | How unlike the two sides stick. As it comes, a quarter: the 1/32 line only |
| MIX | What comes in against what the memory gives back. As it comes, all memory |
| 1/2, 1/4, 1/8, 1/16, 1/32, and the jack under each | A line of the reader's address: press, or hold a gate high, and it sticks. Right-click a button to make its line weak |
| HOLD, and the jack under it | Nothing more is written |
| WINDOW | The fade where two slices meet, none to a fifth of the shortest slice. As it comes, a twentieth |
| TONE | Filtered to raw. As it comes, filtered |
| LAND | STEPS: the clock lands on fifths and octaves. FREE: anywhere |
| The jacks under RATE, STARVE, BITS, LOOP and MIX | CV for each, added to the knob. RATE's is 1 V/oct; for the others 10 V covers the knob's whole range |
| CLOCK | The clock that SPAN counts |
| RESET | A trigger, and the writer is at the start of the memory |
| SIDE | With a cable here it is this the supply listens to |
| SUPPLY (jack) | 0 to 10 V taken away from the supply |
| IN L, IN R | The sound. With no cable at IN R, IN L goes to both sides |
| OUT L, OUT R | The sound. With no cable at OUT R, OUT L is the two sides together |
| SLICE | A 1 ms trigger each time a repeat begins |
| FAULT | A gate while any line is stuck |
| CRASH | A 1 ms trigger when the machine locks up |
| SUPPLY (output) | How much supply is left, 0 to 10 V |
| PITCH | How far the clock has fallen, 1 V/oct |

The gate and trigger jacks are high from 1 V and low again at 0.1 V. A CLOCK or RESET that is already high when its cable goes in is not a pulse; its next rise is.

**Patched to other things.** A sequencer's gates at the line jacks play the faults as a pattern: 1/16 on the last beat of the bar is a fill, and 1/4 and 1/8 together play the first eighth of each half four times over. SLICE to a drum or an envelope lands on every repeat, in time. PITCH to an oscillator's V/OCT, and a voice elsewhere falls with the clock by the same interval. A kick at SIDE with STARVE up and the short lines weak: each kick thins the bits and, if it is hard enough, stutters the thirty-seconds. FAULT to a VCA or a filter, so that something else changes for as long as the machine is wrong. CRASH to a sequencer's reset. SUPPLY's output into another module's CV, so the rest of the patch sags with it. HOLD with a gate, and the lines by hand, is a memory to play.

**What to expect.** Nothing, until something is stuck, turned down or starved: it comes whole. Then repeats, skips and stutters that are always a half, a quarter, an eighth, a sixteenth or a thirty-second of the span, falls in pitch that are always a fifth or an octave from the last, and thinning that keeps its loudness. What it cannot do is go wrong out of time: for that, take the clock away and turn SPAN by hand, or set LAND to FREE and WINDOW to nothing. With RATE down, what comes in is a few samples late against the dry sound, so MIX between its ends combs a little. What is under 15 Hz is taken out of the repeats, so a slice going round leaves no standing voltage. Every output is held under 10 V by a soft limit that begins at 6 V. A patch keeps which lines are stuck, which are weak and whether HOLD is on, but not what was in the memory. Bypassed, each input goes to its output. Initialize frees the lines, empties the memory and fills the supply.

## Belhring: change ringer

Belhring is a sequencer that rings changes, as English church bells are rung. Four to eight bells are struck one after another in a row, and from each row to the next the bells change places by a ringers' method, so the order keeps moving and does not come back to where it began until the method brings it round. Nothing in what it rings is by chance. It gives pitch and gates and makes no sound itself.

What can be done to it is what a conductor does to a band: say go and stand, call a bob or a single, and with the method stopped call two bells to change over. Each of those is a button and a jack. A gate says whether what has been rung is true, the place of one bell in the row is a voltage, and every bell has a trigger of its own.

Patch V/OCT and GATE to a voice. As it comes, six bells stand in rounds, C major down from A to C, four blows a second. Turn METHOD to Plain Bob Minor and press GO.

**Rows and changes.** The bells are numbered from the highest, the treble, to the lowest, the tenor. A **row** is every bell struck once. **Rounds** is the row from treble to tenor, a falling scale. From one row to the next a bell keeps its place or changes over with the bell beside it, never more, so the scale comes apart a little at a time. A **method** is a rule for those changes, a lead of them long, rung lead after lead until the bells **come round** to rounds again. That is its **plain course**: twelve rows for Plain Hunt on six, sixty for Plain Bob Minor. The ringing is **true** if no row has been rung twice. There are 24 rows on four bells, 120 on five, 720 on six, 5,040 on seven and 40,320 on eight, and ringers call all of them, each once, the **extent**.

**A pulse is a blow.** Each pulse at CLOCK strikes the next bell in the row. With no cable there it keeps its own time at **PACE**, 30 to 1,200 blows a minute. **BELLS** is how many, four to eight; turning it puts them back in rounds. At four blows a second a row of six takes a second and a half, and the 720 rows of the extent take eighteen minutes.

**The notes.** **TUNE** is the tenor's note, C1 to C5 in semitones, and **SCALE** the scale the bells go up from it: major, minor, the two pentatonics, Dorian, whole tone, or fifths and octaves. Eight bells in a major scale are an octave, as a ring of bells is. A polyphonic cable at **RING** gives the bells its own notes in place of TUNE and SCALE, the first channel the treble's, so a chord from elsewhere can be the ring; with fewer notes than bells they come round again an octave down. **V/OCT** is added to every bell.

**The method.** **METHOD** chooses among the methods for that many bells, each with an equal share of the knob, and the screen names it. A new method is taken up at the next lead end, where ringers change from one method to another. The jack takes 0 to 10 V across the knob, added to it.

| Bells | Methods, and the rows in each one's plain course |
|---|---|
| 4 | Plain Hunt (8), Plain Bob Minimus (24, which is the extent) |
| 5 | Plain Hunt (10), Plain Bob Doubles (40), Grandsire Doubles (30), Stedman Doubles (60) |
| 6 | Plain Hunt (12), Plain Bob Minor (60), Little Bob Minor (40), St Clement's College Bob Minor (60), Kent Treble Bob Minor (120), Oxford Treble Bob Minor (120), Cambridge Surprise Minor (120) |
| 7 | Plain Hunt (14), Plain Bob Triples (84), Grandsire Triples (70), Stedman Triples (84) |
| 8 | Plain Hunt (16), Plain Bob Major (112), Little Bob Major (56), Double Norwich Court Bob Major (112), Kent Treble Bob Major (224), Cambridge, Yorkshire and Bristol Surprise Major (224 each) |

**COVER** keeps the tenor last in every row while the bells above it ring the method, as ringers do with methods for five and seven. So six bells with COVER ring the Doubles methods, eight the Triples, and four ring Plain Hunt on three.

**GO** is a button and a gate jack. While it is on the method is rung. While it is off the band stands: it rings the row it is in over and over, as ringers ring rounds before the conductor says go. Pressed in the middle of a method it stops there, and pressed again the method goes on from where it was. A change is only ever begun at the stroke it belongs to, so after GO the band may ring one more row as it was. **RESET** puts the bells back in rounds at the head of a lead with nothing rung.

**The conductor.** A plain course is short. To go further a conductor calls a **bob** or a **single**, which puts another change in place of the method's own at one point and sends the bells out in a new order. **BOB** and **SINGLE** are buttons with trigger jacks. A call waits, its light blinking, and is made at the next place the method takes one; while it is being made the light is steady. One call is made at a time, and a later call takes the place of one still waiting. A method that has no such call lets it go.

| Method | Where a call is made | Bob | Single |
|---|---|---|---|
| Plain Bob, Little Bob, St Clement's, Kent, Oxford, Cambridge, Yorkshire, Bristol, on six or eight | The lead end | `14` | `1234` |
| Plain Bob Doubles | The lead end | `145` | `123` |
| Plain Bob Triples | The lead end | `147` | `12347` |
| Double Norwich Court Bob Major | The lead end | `16` | `1678` |
| Grandsire Doubles and Triples | The last two changes of the lead | `3.1` | `3.123` |
| Stedman Triples | Between the sixes, where sevenths are made | `5` | `567` |
| Stedman Doubles | The middle change of a six | none | `345` in a slow six, `145` in a quick one |
| Plain Hunt, Plain Bob Minimus | None | | |

**A calling** can be typed in the module's menu: `p` for plain, `b` for a bob and `s` for a single, one letter for each place a call can be made, rung round and round. With a calling typed the buttons still work, and a press takes the place of that letter. These reach the extent, every row once:

- Grandsire Doubles, `pbpbps`: 120 rows.
- Plain Bob Doubles, `pppb`: 120 rows.
- Stedman Doubles, `sppppppppp`: 120 rows.
- Plain Bob Minor, `ppppbppsbb`: 720 rows.

**A method of your own** can be typed in the menu too, as ringers write one, in place notation: `x` or `-` where every pair changes over, figures for the places that are made while the rest change, a dot between two changes of figures, and a comma where each side is to be read forwards and then back. Plain Bob Minor is `x16x16x16,12`, and Grandsire Doubles `3,1.5.1.5.1`. Places at the two ends may be left out. Its bob and its single are the changes each puts at the end of the lead. When what is typed reads as a method for the bells there are, it is the last place on METHOD, and the menu says how long its lead is; when it does not, it is not offered.

**Call changes.** With GO off, **SWAP** changes the row by hand: the two bells in the pair of places **PLACE** picks change over at the next handstroke. PLACE is a knob and a jack, 0 to 10 V across the pairs, added to the knob. So a sequencer at PLACE and triggers at SWAP write a row by voltage, and GO then rings the method from that row. With GO on, SWAP does nothing.

**Truth.** Belhring remembers every row it has rung since it set out. **TRUE** is a gate, high until a row is rung a second time, and the light beside it burns red from then. When the bells come back to the row they set out from, **ROUNDS** gives a trigger, the count starts again and TRUE is high. That row is rounds, unless call changes made another. It rings what it is told, false or not: Plain Bob Minor called bob, single, bob, single rings a row twice at its forty-eighth.

**The band.** **GAP** open leaves one blow's rest after every two rows, as ringers do before each handstroke: thirteen pulses to two rows of six, seventeen to two of eight. Closed, row follows row and a row of eight is eight pulses. **STRIKE** is how unevenly the band strikes. At nothing every blow is on its pulse. Turned up, each blow is late by up to half a blow at the top, partly by a habit each ringer has at each stroke and partly by chance; so that some can fall early, all are held back. No blow is lost and none changes its place in the row. This is the only chance in the module.

**What comes out.** **V/OCT** is the note of the bell being struck and **GATE** its blow, for as much of the blow as the GATE knob says: a millisecond at nothing, and at the top the gate does not fall between blows. **1** to **8** are a trigger for each bell when it strikes, with a light by each. Every bell strikes once in each row and no two together, so drums or voices patched there each sound once a row in an order that keeps changing. **ROW** is a trigger as each row begins and **LEAD** one at each lead head. **HAND** is a gate, high through handstroke rows and low through backstroke. **PATH** is the place of one bell in the row, 0 V at the front to 10 V at the back, stepped once a row; **WATCH** picks the bell. For the treble in Plain Hunt it is a staircase up and down; in a method it is that with the dodges and the places in it.

**The screen** shows the rows as they are rung, written in figures, the row being rung at the bottom with the blow just struck brightest. A line runs through the treble from row to row, and a red one through the watched bell: the two lines a ringer draws to learn a method. Beside them are the method's name, the lead and the change it has reached, the rows rung against the extent, TRUE or FALSE, the call that is waiting or being made, and which stroke it is.

| Control | What it does |
|---|---|
| BELLS | How many bells, 4 to 8. As it comes, 6 |
| METHOD, and its jack | The method, taken up at the next lead end. As it comes, Plain Hunt |
| PACE | Blows a minute with no cable at CLOCK, 30 to 1,200. As it comes, 240 |
| TUNE | The tenor's note. As it comes, C3 |
| SCALE | The scale the bells go up. As it comes, major |
| GATE | How much of a blow the gate is high. As it comes, half |
| STRIKE | How unevenly the band strikes. As it comes, not at all |
| WATCH | The bell whose place is at PATH. As it comes, the treble |
| GO, and the jack under it | The method is rung. A press turns it on or off; a gate holds it on while high |
| BOB, SINGLE, and the jack under each | Calls one |
| SWAP, and the jack under it | With GO off, the pair PLACE picks change over |
| PLACE, and the jack under it | Which pair: places 1 and 2 up to the last two |
| COVER | The tenor stays last and the rest ring the method |
| GAP | Open: a blow's rest after every two rows |
| CLOCK | Each pulse is a blow |
| RESET | A trigger, and the bells are in rounds |
| V/OCT (jack) | Added to every bell's note |
| RING | A polyphonic cable of the bells' own notes |
| V/OCT, GATE | The bell being struck |
| 1 to 8 | A 1 ms trigger when that bell is struck |
| ROW, LEAD, ROUNDS | 1 ms triggers: each row, each lead head, and when it comes round |
| HAND | A gate through handstroke rows |
| TRUE | A gate until a row is rung twice |
| PATH | The watched bell's place, 0 to 10 V |

The gate and trigger jacks are high from 1 V and low again at 0.1 V. A jack that is already high when its cable goes in is not a pulse; its next rise is. Until two pulses of a clock have come the module cannot know how long a blow is, so the first gates are 5 ms and STRIKE waits.

**In the menu.** "Stand when it comes round" turns GO off as the bells come round, so a touch is rung once and the band stands in rounds. A patch keeps GO, the typed method, the calling and this choice. It does not keep where the ringing had reached: a patch opens in rounds.

**Patched to other things.** The eight bell jacks to eight drums make a pattern in which every drum sounds once a bar and the order never settles. A slow voice on V/OCT with GATE at the top is one line wandering through a chord given at RING. PATH to a filter follows one bell from the front to the back. LEAD to a sequencer's clock moves something else on once a lead, and ROUNDS can reset a whole patch when the touch is done. TRUE into a logic gate or a mute stops everything the moment the ringing goes false. A slow random voltage at METHOD changes method at lead ends only, so it is always in step.

## Tíd: human clock

Tíd is a clock that keeps time as a person does. Inside it there is a steady click and a player who hears that click and plays along with it: a little ahead of the beat or behind it, wandering and coming back, rushing when the mix is loud, easing at the end of a phrase. The click comes out as it is, and so does the player, as pulses on the bar, the beat, and two, three and four to the beat. It makes no sound itself.

Because both come out, part of a patch can stay on the grid while the rest pushes and pulls against it.

Patch BEAT or 16TH to whatever a clock would go to. As it comes it runs at 120 with a player a little ahead of the click, held half way to it, with a little wander and a little looseness in the hand.

**The click.** With no cable at CLOCK the click is Tíd's own, at **TEMPO**, 20 to 300 beats a minute. With a cable there it is that clock, and the player takes its tempo from it. **CLICK** gives a pulse on each of its beats, steady whatever the other knobs say. Everything else that comes out is the player.

**The player** has a beat of its own in its head: a place in the beat and a tempo. Each beat it plays, it hears how far it fell from the click and mends some of that on the next. What pulls it off the click is the rest of the panel.

**FOLLOW** is how hard it holds to the click. At nothing it is deaf: it takes the click's tempo as it sets out and does not hear it after, a band with no click, free to end up anywhere. Half way it takes six tenths of each beat's error off the next beat. Five sixths of the way up it is on the click every beat and nothing can move it far. In the last sixth it mends more than the error, up to 1.6 times it, and overshoots from side to side: a nervous player. A change in the click's tempo is taken up over a few beats, more slowly than an error of place.

**FEEL** is where the player likes to sit: behind the beat to the left, ahead of it to the right, up to an eighth of a beat either way, which is 62 ms at 120. Because the player has a beat of its own it can be ahead of the click, not only late. With FOLLOW at nothing there is no click to sit against, and FEEL is a tempo that creeps instead: faster when ahead, slower when behind, about half a percent a beat at the ends of the knob, to at most double or half.

**WANDER** is how far the tempo in the player's head drifts by itself. Each beat it moves a little from where it was the beat before, so it goes somewhere and stays a while, and it is drawn slowly back. At full it can be a fifth faster or slower. How far that takes the beats from the click depends on FOLLOW: held hard, wander is a lean of a few milliseconds that comes and goes over bars; with FOLLOW half way and WANDER full the beats get to about three tenths of a beat from the click; held more loosely than that, the player slips whole beats.

**LOOSE** is the hand. Each pulse lands a little off where the player meant it, up to a tenth of a beat early or late at full, partly by a habit that player has at each stroke of the beat and partly by chance. What the hand got wrong is not carried on to the next pulse, and no pulse changes places with another.

**LEAN** is what loudness does. Tíd listens to the sound at **IN L** and **IN R**, rising in a hundredth of a second and falling over about a beat. Turned right, a loud mix makes the player rush; turned left, a loud mix is heavy and it drags. At full, 5 V of sound moves its tempo by a quarter. Held by FOLLOW, that shows as getting ahead of the click through the loud parts and falling back onto it in the quiet ones. With nothing at IN L and IN R, LEAN does nothing. A cable at IN L alone is heard as both sides.

**SHAPE** and **PHRASE.** PHRASE is a length in bars: 1, 2, 4, 8 or 16. SHAPE is how much the player eases through the second half of each phrase and picks up at the start of the next, as a player breathes. At full the last beat of the phrase is three tenths longer, and the beats before the easing are a little quicker to make up for it. **BEATS** is how many beats BAR counts to the bar, 2 to 8.

**SWING** moves the off-beat eighths late, from even to three to one, and the sixteenths with them. TRIPLET is left even. As it comes, swing straightens as the tempo climbs, as drummers' swing does: what the knob says is the swing at 120, by 210 the knob's three to one is five to three, and at 300 it is even. Below 120 it lengthens, to three and a half to one at most. "Swing straightens as the tempo climbs" in the menu turns that off, and the knob then means the same at every tempo.

**What comes out.** **BEAT** is a pulse a beat, **BAR** one a bar, and **8TH**, **TRIPLET** and **16TH** two, three and four to the beat. The pulses inside a beat are laid out by the player's tempo at that moment, and each has the hand's looseness, so they speed and slow with the beat and do not bunch at its end. **RESET** gives a trigger when Tíd is reset or sets out, for sequencers down the line. **TEMPO** is a voltage for how far the player's tempo is from the click's, 1 V a doubling and 0 V when they agree: into the V/OCT of an oscillator or a delay, the pitch rises as the player rushes. A player held to the click cannot keep another tempo for long, so with FOLLOW half way or more TEMPO moves by tenths of a volt, and it is with FOLLOW low that it goes far. **OFF** is how far the last beat fell from the click, 5 V for half a beat late and -5 V for half a beat early. The lights on the plate show the click, in white, and the player's pulses, in red.

**RUN, RESET, TAP.** **RUN** is a button and a gate jack. A press starts or stops it; with a cable at the jack it runs while the gate is high. While it is not running every output is at 0 V. Setting out is always from the head of a bar and a phrase, with the player on the click. **RESET**, a button and a trigger jack, does the same without stopping. **TAP** sets TEMPO to what is tapped: the knob goes to the mean of the last gaps, up to four. Taps more than three seconds apart start again.

**A clock at CLOCK.** Each pulse is a beat of the click, or the menu's "Pulses to the beat at CLOCK" says how many make one: 1, 2, 4, 8, 12 or 24. The first pulse after setting out is beat one. If the pulses stop, Tíd plays what it expected and then waits, every output at 0 V, and the screen says so; when they come again the next beat falls on the first of them and the bar is counted on from where it was. With "Carry on alone at TEMPO when the click is silent" ticked it does not wait: it goes on to its own click at TEMPO, and takes the pulses up again when they come, without a beat lost or doubled.

**The same every time.** The player in the menu is one of eight, each with its own habits of hand and its own memory for tempo. From RESET, a player plays the same take every time, to the sample, so long as the knobs and what it hears are the same; a patch played twice is the same twice. "A new take each time" makes every setting out a new one.

**The screen** shows the last eight beats. The ruled lines are the click's beats, brighter at the head of a bar, and the mark by each is the player's: to the left of the line where it was early, to the right where it was late, the newest in red. Under them a line is the tempo in the player's head over the last sixteen beats, above the rule when it is faster than the click. Beside them are the player's tempo, the click's, how far the last beat fell in milliseconds, the bar and the beat, the player and the place in the phrase.

| Control | What it does |
|---|---|
| TEMPO, and its jack | The click's tempo with no cable at CLOCK, 20 to 300 beats a minute. The jack is 1 V a doubling, added to the knob. As it comes, 120 |
| FOLLOW, and its jack | How hard the player holds to the click: deaf, to on it every beat, to overshooting. As it comes, half: six tenths of each error |
| FEEL, and its jack | Where it sits: an eighth of a beat behind to an eighth ahead. As it comes, a third of the way ahead, 21 ms at 120 |
| WANDER, and its jack | How far its tempo drifts, to a fifth. As it comes, a fifth of the knob |
| LOOSE, and its jack | How far each pulse falls from where it was meant, to a tenth of a beat. As it comes, a fifth of the knob, 10 ms at 120 |
| LEAN, and its jack | What the loudness at IN does: drags to the left, rushes to the right, a quarter at 5 V. As it comes, nothing |
| SHAPE | How much it eases toward the end of a phrase. As it comes, nothing |
| PHRASE | 1, 2, 4, 8 or 16 bars. As it comes, 4 |
| BEATS | Beats to the bar, 2 to 8. As it comes, 4 |
| SWING, and the jack under it | Even to three to one. As it comes, even |
| RUN, and the jack under it | A press starts or stops it; a gate at the jack runs it while high |
| RESET, and the jack under it | The head of a bar and a phrase, on the click |
| TAP | Sets TEMPO |
| CLOCK | The click, in place of Tíd's own |
| IN L, IN R | The sound LEAN listens to |
| CLICK | A pulse on each beat of the click |
| BAR, BEAT, 8TH, TRIPLET, 16TH | The player's pulses |
| RESET (out) | A 1 ms trigger when it is reset or sets out |
| TEMPO (out) | The player's tempo against the click's, 1 V a doubling, to 5 V either way |
| OFF | Where the last beat fell: 5 V half a beat late, -5 V half a beat early |

The jacks for FOLLOW, WANDER, LOOSE and SWING take 0 to 10 V across the knob, and those for FEEL and LEAN 5 V either way, added to the knob. The gate and trigger jacks are high from 1 V and low again at 0.1 V. A jack that is already high when its cable goes in is not a pulse; its next rise is. Pulses are 10 V and 1 ms long; "Pulse length" in the menu makes them 5 ms, or half the step, which makes gates of them: BEAT high for half of each beat, BAR for half of each bar.

**To know.**

- Tíd moves clocks, not notes. A sequencer clocked from it is moved whole; it cannot make the snare late and the hat early. Two of them on one click are two players and can.
- With FOLLOW low the player parts from the click and may not come back: that is what the knob is for, and CLICK is there to hold the rest of the patch. A player more than half a beat from the click takes the nearest beat of the click as its own, so its bar line can end up a beat from where the click's would be. RESET puts it back.
- Following a patched clock, it knows no tempo until two pulses have come. Until then it gives the beat on the pulse and nothing between.
- A patched clock that itself swings or stutters is a click that is hard to follow, and the player will show it.
- When TEMPO moves, the click moves at once and the player catches it up over a few beats. A deaf player does not hear it move.

A patch keeps RUN and the menu's choices. It does not keep where the player had got to: a patch opens at the head of a bar.

## Wrixl: kindred filters

Wrixl is six notes of resonant filters, two filters to a note, and all twelve stand on one bridge. Each filter rings at its pitch when sound at that pitch reaches it or when it is struck. Because they share the bridge they are not alone: a filter that rings moves the bridge, and the bridge moves every other filter tuned near it. So a ring passes from one filter to its neighbour and comes back, or the two of a note pull to one pitch and die at two speeds, quickly at first and then hanging on, as the strings of one piano note do.

Patch sound to IN L, or press STRIKE, and listen at OUT L and OUT R. As it comes it is tuned to C3 and the five harmonics above it, each filter rings four seconds by itself, and the bridge is half springy and half lossy.

**The notes.** **TUNE** is the root, C1 to C6 in semitones, and **V/OCT** is added to it. **NOTES** is where the six stand over the root, one of eight sets: harmonics 1 to 6; the odd harmonics, 1 to 11; octaves and fifths; a major chord; a minor chord; fourths; a pentatonic scale; a cluster of semitones. A polyphonic cable at the **NOTES** jack gives the notes itself in place of the set, each channel a pitch in volts above the root; with fewer than six channels they are gone through again an octave higher. **SPREAD** draws the notes in or out: at nothing all twelve filters are on the root, half way they are as NOTES says, and at full each is twice as far from the root.

**The pair.** Each note's two filters are A and B. **NEAR** tunes B above A, from the same pitch to a semitone. **FEED** is how the sound and the blows are shared between them: to A alone, so that B has only what the bridge brings it, round to both alike.

**RING** is how long a filter rings by itself, 5 ms to a minute, as the time it takes to fall 60 dB. Short, the twelve are a bank of band-pass filters; long, they are strings.

**TIE** is how strongly each filter is joined to the bridge, and it is given as a rate: none, and then from once in twenty seconds to thirty times a second. With TIE at nothing there is no bridge and Wrixl is twelve separate filters. **BRIDGE** is what the bridge is made of, and it decides what the tie does.

- **Springy**, to the left. The bridge gives and springs back, and takes nothing. A pair tuned alike, with one of them struck, hands its whole ring to the other and has it handed back, and TIE is how often it goes over and returns. The pair's two pitches are never closer together than TIE's rate, however near NEAR tunes them, so the note beats at least that fast.
- **Lossy**, to the right. The bridge takes up what moves it. The part of a pair's ring in which both push the bridge the same way dies quickly, 60 dB in about one turn of TIE's rate, which is half a second at twice a second; the part in which they push against each other does not move the bridge, and rings on at RING's own length. Struck at A alone, a note is half of each: a prompt sound and then an aftersound. Struck at both alike it is all prompt sound. A pair tuned a little apart is pulled to one pitch and does not beat; tuned further apart than the tie can hold, it beats.

Between the two ends it does some of each. A lossy bridge shortens the ring, more for filters tuned far apart than the tie can hold: as it comes a blow to all six is 60 dB down in 3.7 seconds at the lowest note and in 2 at the highest. NEAR is in cents, so the two of a high note are more cycles apart than the two of a low one, and the high notes beat where the low ones hold together.

**A tie reaches only as far as its rate.** Two filters pass a ring between them when their pitches are within about TIE's rate of each other, a few cycles a second. That joins the two of a note, and it joins two notes that SPREAD or NOTES has brought close: with SPREAD low the whole bank is one knot of filters swapping their ring. It does not join a note to another a fifth away. Between notes that are far apart only CLIMB carries anything.

**CLIMB** makes the bridge give unevenly: the harder it is pushed, the more out of proportion it pushes back. A bridge like that turns a loud ring into motion at twice its pitch, and at the sum of two pitches that ring together, and the notes tuned there take it up. So on the harmonics, a low note struck hard is followed a moment later by the note an octave above it, which nothing struck. It needs loudness: at full, a tenth of a second after the hardest blow a sixth of the ring has gone up to the notes above, and after a blow a tenth as hard, less than a hundredth has. A quiet ring climbs too if it lasts, a tenth as loud at a tenth of the speed. A note struck its hardest is also sharp at first, by five to ten cents, and settles as it dies. At nothing, as it comes, the bridge is even and none of this happens.

**Sound in.** **IN L** and **IN R** are heard together by the filters. **IN** is how hard they are driven, nothing to four times. A tone at a filter's pitch comes out of it as loud as it went in when RING is half a second or less; a longer ring is driven harder, by the root of how much longer, so that noise and drums come out about as loud at any RING from half a second up, and a steady tone right on a filter's pitch comes out louder the longer the ring. **TILT** leans the sound and the blows toward the low notes or the high. **MIX** goes from the sound as it came to the filters alone. A steady voltage does not pass.

**Striking.** **STRIKE**, the button and the jack beside it, strikes all six notes; the jacks **1** to **6** strike one each. The height of the trigger is how hard: 10 V the hardest, 5 V half as hard. The button strikes its hardest. A blow is shared between A and B as FEED says. A gate at **DAMP** is a hand laid on all twelve: while it is high they stop within a few hundredths of a second.

**What comes out.** With cables at both **OUT L** and **OUT R**, the A filters are on the left and the B on the right, so a ring that goes to and fro in a pair goes from side to side. With a cable at OUT L alone it carries what **HEAR** chooses: the A filters, the B, or both. HEAR also chooses what the six **OUT** jacks carry, one for each note. Listening to A alone or B alone, a ring that has gone over to the other filter is gone until it comes back, and that is the beating at its plainest. A pair tuned to one pitch on a springy bridge, heard as both in mono, does not beat: the two swells fill each other's gaps. Hear it in stereo, at A or B, or with NEAR turned up.

**LEVEL**, for each note, is how much its pair is ringing, 0 to 10 V, without the wobble of the sound itself: an envelope for anything else. **SWAY** is which of the pair has the ring, 5 V when it is all in A and -5 V when it is all in B, so on a springy bridge it is a slow wave at TIE's rate that starts when the note is struck and stops when the ring has died. **BRIDGE** is how hard the bridge is moving, 0 to 10 V.

**The screen** is a line of pitch from low to high, with a mark at each octave. Each filter is a bar where it is tuned, as tall as it is ringing: A in white and B in red beside it. Under it a bar shows how hard the bridge is moving. At the side are the root, the set of notes, TIE's rate, what the bridge is and how much CLIMB there is.

| Control | What it does |
|---|---|
| TUNE, and V/OCT under it | The root, C1 to C6. The jack is 1 V an octave, added. As it comes, C3 |
| NOTES, and the jack under it | Where the six notes stand over the root, eight sets. A polyphonic cable at the jack gives the notes in its place. As it comes, harmonics 1 to 6 |
| SPREAD, and its jack | All twelve on the root, to as NOTES says, to twice as far. As it comes, as NOTES says |
| NEAR, and its jack | B above A: the same pitch to a semitone. As it comes, 4 cents |
| RING, and its jack | How long a filter rings by itself, 5 ms to a minute. As it comes, 4 seconds |
| TIE, and its jack | How strongly the filters are joined to the bridge: none, then once in 20 seconds to 30 times a second. As it comes, twice a second |
| BRIDGE, and its jack | Springy to lossy. As it comes, half way |
| CLIMB, and its jack | How unevenly the bridge gives. As it comes, nothing |
| FEED | The sound and the blows to A alone, round to both alike. As it comes, A alone |
| TILT | Toward the low notes or the high, 24 dB between the ends at full. As it comes, level |
| IN | Nothing to four times. As it comes, once |
| MIX | The sound as it came to the filters alone. As it comes, the filters alone |
| HEAR | A, both or B, at the six OUT jacks and at OUT L when it is alone. As it comes, both |
| STRIKE, and the jack beside it | Strikes all six |
| 1 to 6 | Strikes one note |
| DAMP | A gate: a hand on all twelve |
| IN L, IN R | The sound |
| OUT L, OUT R | All six notes: the A filters left and the B right, or with OUT L alone what HEAR chooses |
| OUT, six | Each note by itself |
| LEVEL, six | How much each note rings, 0 to 10 V |
| SWAY, six | Which of its pair has the ring, 5 V for A and -5 V for B |
| BRIDGE (out) | How hard the bridge is moving, 0 to 10 V |

The jacks under SPREAD, NEAR, RING, TIE, BRIDGE and CLIMB take 0 to 10 V across the knob, added to it. The trigger and gate jacks are high from 1 V and low again at 0.1 V; a jack that is already high when its cable goes in is not a blow. The sound outputs bend above 6 V and do not pass 10 V. Nothing in Wrixl is left to chance: the same blows and the same sound give the same ring. Each filter is one pure tone, so a note is two of them and the whole bank twelve; the richness is in how they move against each other, and in what is fed to them.

## Ryne: canon register

Ryne is a sequencer of rhythm and pitch made from one loop, with four voices that each listen to that loop at their own pace. The loop is the kind a shift register makes when its feedback takes it through every state it has, and such a loop has a property: read every second step, it is the same loop. So a voice that listens on every second clock, and holds what it hears, plays the first voice's line at half speed, and it hits only at moments when the first voice hits too. A voice that listens on every third clock plays a shorter loop that is kin to the first. One loop gives a canon whose voices lock. Nothing in it is left to chance, and it makes no sound itself.

Patch a clock to CLOCK, and the GATE and PITCH of each voice to something that plays notes or drums. As it comes the loop is 63 steps; the first voice reads it, the second and third have the same line at a half and a quarter of the speed, each an octave under the one before, and the fourth has a loop of 21.

**The loop.** **LENGTH** is 7, 15, 31, 63, 127 or 255 steps. **FORM** chooses which loop of that length: there are 2 of 7 and of 15, 6 of 31 and of 63, 18 of 127 and 16 of 255, fifty in all. **START** is the place in the loop that RESET goes to. Each pulse at **CLOCK** is a step. Before the first clock every output is at 0 V; the first clock after **RESET**, the button or a trigger at its jack, plays START's place. A gate at **BACK** makes each clock a step backwards while it is high, and every voice plays again what it played on the way there.

**Hits and notes.** At each place in the loop there is a hit or there is not, and there is a note. Both are made from the loop and its kin at that place, which is what lets a voice at half the pace keep the same melody and the same rhythm, not only the same ones and noughts.

The note is one of eight. The eight are the notes of **SCALE** going up from **ROOT**, on into the next octave where the scale has fewer than eight: major, minor, major and minor pentatonic, Dorian, whole tone, or fifths and octaves. **V/OCT** is added to ROOT. A polyphonic cable at **NOTES** gives the notes itself in place of ROOT and SCALE, the lowest first, and with fewer than eight channels they come round again an octave higher; V/OCT and OCT are still added. The last SCALE is eight even steps of voltage, 0 to 8.75 V, with nothing added, for when a voice is to move something other than a pitch.

**The four voices** are alike. Each listens to the loop every so many clocks, holds what it hears for that long, and has a **GATE** and a **PITCH**.

- **DIVIDE**, 1 to 16, is how many clocks it holds each step.
- **LAG**, 0 to 16, makes it listen to what the loop played that many of its own steps ago, so two voices at the same DIVIDE with different LAGs are a round.
- **DENSITY** is how many of its steps are hits, in eighths. At 4 it is the loop itself, a hit on about half the steps. Below that hits are taken away, to about one step in eight or ten on the longer loops (a short loop keeps more: 3 of 7, 4 of 15); above it they are added, to every step at 8. Each thinner rhythm is inside the fuller: turning DENSITY down removes hits and moves none. Two voices at the same DENSITY keep the canon.
- **OCT** puts its pitch an octave down, as it is, or an octave up.

PITCH is the note of the voice's last hit. It does not move on a step that is no hit, nor at RESET, and it is at 0 V until the voice first hits.

**What DIVIDE makes of a voice** depends on LENGTH. The screen says which it is for each voice, and so does the knob when the mouse is over it.

| LENGTH | The same line, slower | A shorter kin | Another loop of that length | The loop backwards | One note held |
|---|---|---|---|---|---|
| 7 | 2, 4, 8, 9, 11, 15, 16 | none | none | 3, 5, 6, 10, 12, 13 | 7, 14 |
| 15 | 2, 4, 8, 16 | 3, 6, 9, 12 (a loop of 5); 5, 10 (of 3) | none | 7, 11, 13, 14 | 15 |
| 31 | 2, 4, 8, 16 | none | 3, 5, 6, 7, 9 to 14 | 15 | none |
| 63 | 2, 4, 8, 16 | 3, 6, 12, 15 (of 21); 7, 14 (of 9); 9 (of 7) | 5, 10, 11, 13 | none | none |
| 127 | 2, 4, 8, 16 | none | all the rest | none | none |
| 255 | 2, 4, 8, 16 | 3, 6, 9, 12 (of 85); 5, 10 (of 51); 15 (of 17) | 7, 11, 13, 14 | none | none |

A voice that has the same line slower, with no LAG, hits only on clocks where a voice at DIVIDE 1 with no LAG and the same DENSITY hits, and sounds the same note there in its own octave. A shorter kin whose DIVIDE divides the length comes round with the loop: at 63, the voice at 3 plays 21 steps of three clocks, 63 clocks in all. A voice whose DIVIDE does not divide the length takes that many loops to come round: at 63, the voice at 2 takes 126 clocks. From a few STARTs a short kin is a single note: the loop of 7 in the 63 from START 0 and six other places, and the loop of 3 in the 15 from three.

**END** gives a trigger each time the loop comes round. **MEET** is high on a clock where all four voices are on a hit: the accents of the canon. **DIFFER** is high on a clock where one of the first two voices is on a hit and the other is not. With the first two voices both at DIVIDE 1 and DENSITY 4, and a LAG on the second, DIFFER is the same rhythm again at a third distance: another voice of the round.

**Gates.** "Gate length" in the menu is a trigger of 1 ms, half the step, or the whole step, where hits in a row run together into one long gate. As it comes it is half the step. MEET and DIFFER follow it, with one clock as their step. Until two clocks have come Ryne cannot know how long a step is, and gates are 5 ms.

**The screen** has a row for each voice, time running from left to right with a line at now. Each step is a block as long as the voice holds it and as high as its note, lit where it is a hit, and red where it is the hit sounding now. A voice at half speed shows as the first voice's shape at twice the width. Beside each row is what that voice is, and under them the length, the form, the place in the loop and the notes.

| Control | What it does |
|---|---|
| LENGTH, and its jack | 7, 15, 31, 63, 127 or 255 steps. As it comes, 63 |
| FORM, and its jack | Which loop of that length. As it comes, the first |
| START, and its jack | The place RESET goes to. A voltage at the jack moves the place as it plays. As it comes, step 0 |
| ROOT, and V/OCT under it | The lowest of the eight notes, C1 to C6. As it comes, C3 |
| SCALE, and NOTES under it | Seven scales, or eight even steps of voltage. A polyphonic cable at NOTES gives the notes in place of ROOT and SCALE. As it comes, minor pentatonic |
| RESET, and the jack under it | Back to START: the next clock plays it |
| CLOCK | A step of the loop for each pulse |
| BACK | A gate: steps backwards while it is high |
| DIVIDE, four | Clocks to a step, 1 to 16. As it comes, 1, 2, 4 and 3 |
| LAG, four | Steps behind, 0 to 16. As it comes, none |
| DENSITY, four | Hits, in eighths. As it comes, 4: the loop itself |
| OCT, four | An octave down, as it is, an octave up. As it comes, up, as it is, down, as it is |
| GATE, four | High for each hit |
| PITCH, four | The note of the last hit, 1 V/oct |
| END | A 1 ms trigger when the loop comes round |
| MEET | All four voices on a hit |
| DIFFER | One of the first two voices on a hit and the other not |

The jack under LENGTH takes 0 to 10 V across the six lengths, the one under FORM 0 to 10 V across the forms, and the one under START 10 V once round the loop, each added to its knob. A change to LENGTH, FORM, START, LAG or DENSITY is taken up by each voice at its next step; ROOT, SCALE and OCT move a held pitch at once. The clock, trigger and gate jacks are high from 1 V and low again at 0.1 V; a jack that is already high when its cable goes in is not a pulse. Gates are 10 V.

The lengths are what the arithmetic allows, and none of them fits a bar of four: against a pattern of 16 steps, a loop of 63 slips a step each time round. A trigger at RESET from a bar clock cuts a loop to fit, at the cost of its end. The loops cannot be written into. Short loops have few notes in them: three different in a loop of 7, four in 15 and seven in 31.

## Grund: kick-locked bass

Grund is a bass voice in two layers that knows where the kick is. Underneath is a clean sine, the sub, that nothing in the module does anything to but set its loudness. Over it is the top: two saws, a drive and a filter, with its lows cut away by the note being played, so that whatever is done to the top, the sub is the only thing at the bottom. A KICK input tells the voice when the kick lands: it gets out of the way, starts its wave at the same place every time, and comes back.

Patch a pitch to V/OCT and a gate to GATE, and L and R to a mixer. For the kick, patch the trigger that fires the kick drum, or the kick's own sound, to KICK. It plays one note at a time.

**The sub** is a sine at the note, the same in the left and the right. **SUB** is its level: 5 V high at full.

**The top** is made from the same count of phase as the sub, so the two cannot drift apart.

- **WAVE** goes from a saw to a square.
- **REESE** sets a second saw sharp of the note, by up to half a semitone. The first stays in step with the sub. The two beat. Both are in both sides, the first louder in the left and the second in the right, so the beat is heard on one speaker and moves across two. At nothing the second falls into step with the first.
- **SPLIT** is where the top begins, as a multiple of the note: from one and a half times it to four times. Under that the top is cut away, steeply, and the cut follows the note as it moves. The cut is made twice, before the drive and again after everything. At a setting of twice the note, with DRIVE and REESE at full, what the top leaves at the note itself is 66 dB under the sub; at one and a half times, 51 dB. So the top's beating and dirt are heard in the top and not in the bottom: with REESE at full the level at the note does not move at all.
- **DRIVE** overdrives the top, by up to 32 dB, and **KIND** is the circuit: warm, hard, or fold.
- **CUTOFF**, **RES** and **ENV** are a low-pass filter on the top, after the drive. The cutoff follows the note. The filter has an envelope of its own, started by each new note: it rises in **F.ATT** and falls to nothing in **F.DEC**, whether the gate is held or not. ENV is how far it opens the filter, up to six octaves.
- **TOP** is the top's level.

**For the lowest notes.**

- **IMPLY** moves the sub's weight from the note into its second and third harmonics, which stay in step with it. At nothing the sub is the pure note. At full there is nothing at the note at all, and the ear hears the note from the two above it: a bass that a small speaker can play. Half way, half of each. Not everybody hears an implied note alike, and the speaker must still be able to play twice the note.
- **FLOOR** is the lowest the sub will go, 20 to 80 Hz. A note under the floor has its sub an octave up, while the top goes on down; a note under half the floor, two octaves up. Over the three semitones above the floor the two octaves are crossfaded, so a line that crosses the floor has no jump in loudness. On speakers that go all the way down, the octave can be heard to change.
- **EVEN** leans the sub's level against the ear, which hears less of a note the lower it is. At nothing every note is the same voltage. At full a note of 30 Hz is 9 dB over one of 160 Hz: half of that up at the bottom, where the sub then reaches 8.4 V, and half down at the top.

**The kick.** KICK takes a trigger or the kick's own sound. Either is a kick when it rises past 1 V, and not again until it has fallen under half a volt, which after a trigger takes 30 ms; so the sound of one kick, however long its tail, is one kick. At each kick:

- **DUCK** is how far the voice drops, from not at all to silence. It drops in 2 ms.
- **RETURN** is how long it takes to come back, 20 ms to 1 s. A kick that comes while it is still on its way back takes it down from where it was.
- **PHASE** is where in its wave the sub is put at the kick, and the top with it, 0 to 360 degrees. So the sub meets every kick at the same place in its wave, and every kick with the bass under it has the same weight. Without this the two add on one bar and cancel on the next: with a kick of 50 Hz over a bass at 55 Hz, the height of the two together wanders by 6 dB from kick to kick. **LOCK** turns it off.
- **FALL** and **TIME**: at the kick the pitch starts above the note, by up to four octaves, and falls to it in 10 to 300 ms. With DUCK down and FALL up the voice is the kick's tail, or a kick and a bass in one.

PHASE is set by ear, or with a scope: a trigger says when the kick is, not what its wave is. Turn it with kick and bass both playing until the two are at their fullest. Lined up, they are louder together than apart, by up to 6 dB at the peak, and want the headroom. What is lined up is the moment of the kick; after it, a bass at one pitch and a kick's tail at another go their own ways.

Under a duck the wave's move to PHASE cannot be heard. With DUCK at nothing the old wave and the new are crossfaded over 4 ms: a dip, not a click.

With nothing at KICK none of this happens: nothing ducks, the wave is not moved, and FALL does nothing.

**ROOM** is the duck as a voltage: 10 V while the low end is free, down to 0 V at the bottom of a full duck, and back at RETURN's pace. It is for anything else that should make room for the kick.

**Notes.** **OCTAVE** says what 0 V at V/OCT is: C1, C2 or C3. **TUNE** is a semitone at a time, an octave either way, and **FINE** a semitone either way.

- A new gate starts a note: the envelopes start, and the wave starts from its beginning, so every note has the same attack. If a kick comes with it, PHASE decides.
- Pitch is read while the gate is high. A note that is dying away keeps its pitch, whatever V/OCT goes on to do.
- A pitch that changes while the gate is held is a slide: it glides in **GLIDE**'s time, up to half a second, and the wave is not restarted. A pitch that arrives within 2 ms of its gate is taken at once.
- A gate at **SLIDE** makes the next note a slide whatever GATE does: it glides from the last note's pitch and the wave is not restarted.
- **ACCENT**, 0 to 10 V, is read as a note starts: how hard it is played. A note at 0 V is 12 dB under one at 10 V, opens the filter less far, and meets the drive half as hard. With nothing plugged in every note is at full.
- **A**, **D**, **S**, **R** are the envelope of the loudness of both layers. It goes out at ENV.

**The screen** has two pictures. On the left, the kick's moment: a third of a second of the sub from a kick on, at the note being played. It shows the wave starting where PHASE puts it, the duck biting into it and RETURN letting it back, and FALL as the wave bunched up at the start; turning PHASE slides the wave against the line, which turns red at each kick. On the right, the split: the note's harmonics as bars up to the sixteenth, the sub's in bone and the top's in ash before the drive, with a red line where SPLIT cuts. Under them are the note and its pitch, where the sub is if FLOOR has moved it, and whether the low end is free or ducked.

| Control | What it does |
|---|---|
| TUNE, FINE | An octave either way by semitones; a semitone either way |
| GLIDE | How long a slide takes, none to 500 ms. As it comes, 60 ms |
| OCTAVE | 0 V is C1, C2 or C3. As it comes, C2 |
| SUB | The sub's level. As it comes, full |
| IMPLY, and its jack | The note, to its second and third harmonics alone. As it comes, the note |
| FLOOR | The lowest the sub will go, 20 to 80 Hz. As it comes, 30 Hz |
| EVEN | Low notes leaned up and high ones down, to 9 dB. As it comes, none |
| WAVE | Saw to square |
| REESE, and its jack | The second saw, 0 to 50 cents sharp. As it comes, 12 |
| SPLIT | Where the top begins, 1.5 to 4 times the note. As it comes, twice |
| TOP | The top's level. As it comes, half |
| DRIVE, and its jack | Clean to 32 dB over. As it comes, a third |
| KIND | Warm, hard or fold |
| CUTOFF, and its jack | The top's filter, from three octaves under the note's eighth harmonic to six over. As it comes, at the eighth harmonic |
| RES | None to the edge of ringing |
| ENV, F.ATT, F.DEC | How far the filter's envelope opens it, to six octaves; its rise, 1 to 500 ms; its fall, 5 ms to 5 s. As it comes, three octaves, 1 ms and 250 ms |
| DUCK, and its jack | How far a kick drops the voice. As it comes, three quarters |
| RETURN | 20 ms to 1 s. As it comes, 150 ms |
| PHASE, and its jack | Where the wave is put at a kick, 0 to 360 degrees |
| LOCK | Whether a kick moves the wave. As it comes, on |
| FALL, TIME | How far above the note the pitch starts at a kick, to four octaves, and how long it takes to fall, 10 to 300 ms. As it comes, none |
| A, D, S, R | 1 ms to 2 s; 5 ms to 5 s; a level; 5 ms to 5 s. As it comes, 2 ms, 300 ms, three quarters and 150 ms |
| V/OCT, GATE | Pitch at 1 V/oct, and a note for as long as the gate is high |
| SLIDE | A gate: the next note slides |
| ACCENT | 0 to 10 V: how hard a note is played |
| KICK | A trigger, or the kick's sound |
| L, R | The voice. L alone is the whole of it in mono |
| SUB | The sub alone. A cable here takes it out of L and R, which are then the top alone |
| ROOM | 10 V while free, falling at each kick |
| ENV | The loudness envelope, 0 to 10 V |

The jacks under IMPLY, DRIVE, REESE and DUCK add to their knobs, 10 V being the whole knob; the one under CUTOFF is 1 V/oct; the one under PHASE takes 10 V once round the wave. The gate jacks are high from 1 V and low again at 0.1 V. In the menu, "Duck the sub only" lets the top play through the kick, and "Start the wave at each note" can be turned off, so that the wave runs on from note to note.

As it comes, a held C2 has the sub 3.75 V high and the top about 1.2 V. L and R are held within 12 V, which takes EVEN at full, a low note and both levels at full to reach. The whole voice is twelve samples behind its inputs, a quarter of a millisecond at 48 kHz: the top is made at four times the sample rate to keep the drive clean, and the sub waits for it so that the two stay in step.

Everything Grund does can be patched from parts: two oscillators with sync, two filters that follow pitch either side of a distortion, an envelope for the duck and several VCAs. It would be some fifteen modules, and the cut would not follow the note as exactly.

## Salm: psalm precentor

Salm is taught a tune a line at a time, and then leads four parts through it the way a psalm is led where it is lined out: one voice gives a line out, and the rest sing it back, far slower, each at a pace of their own and each gracing it in their own way, until they all meet on the line's last note. It makes pitches and gates for a choir. It makes no sound.

The singing it is after is the Gaelic psalm singing of the Presbyterian churches of the Highlands and the Western Isles, Lewis above all. There a precentor chants each line and the congregation answers it slowly and freely, nobody quite together, every singer adding passing notes and grace notes of their own, so that one plain tune becomes a wide, moving sound. Salm is not a recording of that and was not measured from one. Its ornaments and the way its parts gather are its own reckoning of a living practice, with knobs so that it can be set by someone who knows the singing.

Patch each PART's V/OCT and GATE to one part of a choir that takes a pitch and a gate for each of four parts, and press SING. As it comes it has a tune, French, from the Scottish Psalter of 1615. PRECENTOR's V/OCT and GATE are the voice that gives out: patch them to a voice of their own, or leave them out and hear only the answers.

With Æðm as the choir: PART 1 to 4 into its four parts' V/OCT and GATE, and VOWEL into its VOWEL jack with its VOWEL knob at HUM. Its singers slide between notes while a gate stays up, which is what a part's long gate wants, and a gate's height is how hard they sing, which is what Salm's gates carry. Raise Æðm's SCATTER, and give it more singers to a part, for a fuller congregation.

**A tune** is up to eight lines of up to thirty-two notes.

- Turn **LEARN** on and play the tune in at V/OCT and GATE, a line at a time. Each rise of the gate is a note, and so is a pitch that moves while the gate is held. A line ends at a trigger at END, or when nothing has been played for **REST**'s time. Turn LEARN off when the tune is in.
- The notes are kept as they were played: their pitches, how long each lasted, and how long each was held. Nothing is put on a grid or a scale. What is played in goes on to PRECENTOR while it is taught.
- The first note played with LEARN newly on forgets the tune that was there. Turning LEARN on and off again, with nothing played, forgets nothing.
- The tune is kept with the patch. The menu has French, and **Clear the tune**.

French's keynote is at 0 V. It was put in at half a second a note, with the last note of each line a second.

**Singing.** **SING**, the button or a gate at its jack, sings the tune verse after verse. For each line:

- The precentor **gives it out** at PRECENTOR, as it was taught: the same notes, at the same pace, each gate as long as it was held.
- The four parts **answer**. Each sings the whole line, **STRETCH** times as slow as it was taught, on one long gate.
- **JOIN** is where they come in against him. At nothing, six tenths of a second after he has finished. In the middle, as he finishes. Turned up, under his last notes, as far back as the start of his last three, or six tenths of the line if that is less.
- They **gather** on the line's last note. Once the last of them has reached it, it is held for **HOLD**, and then the gates fall, not quite together.
- Eight tenths of a second later the next line is given out. **PRESS** brings that sooner. At full he gives out the next line as soon as all four are on the last note, over the top of it while they hold it.

However the knobs are set, a part's gate is down for at least four tenths of a second between lines, so that singers who need to breathe can.

**Each part is someone.** The four have characters, drawn when the module is made and kept with the patch: a pace, how soon they come in, how much they care for each ornament, and how loud they are. **NEW** draws four new ones.

- **DRIFT** is how far apart their paces are. The slow one is the slow one in every line. At full the slowest takes about twice as long as the quickest to reach a line's last note, and waits there for nobody: the others wait for it. A part's notes also vary among themselves, so no two are in step for long. At nothing all four keep one pace and come in together.
- **GRACE** is how much they add. There are four ornaments. A **pass**: on the way from one note to the next, the notes between. A **cut**: a short note from above at the start of a note. A **turn**: in the middle of a long note, to the note beside it and back. A **lean**: onto a note from the one below it, or arriving at it early. At nothing the parts sing the line plain. At full there is an ornament to most notes.
- Every note they add is one of the tune's own. A tune of five notes is graced with those five. A note the tune has only once is passed over, so that an accidental in one line does not turn up everywhere.
- Every note of the line is always sung, in order, whatever is added.
- No line is sung the same way twice: what each part adds, and where, is drawn afresh each time, by its character.

**The opening.** In the first verse the first two lines are not given out. The precentor starts the tune alone, at the slow pace, and the parts join him one at a time through the first line, each coming in where the tune has got to. The second line they sing with him from its start. From the third line on, and in every verse after, each line is given out. The menu turns the opening off, and then every line is given out from the first.

**Answering what is played.** With LEARN and SING both off, a line played in at V/OCT and GATE goes on to PRECENTOR as it is played, and when it ends the four parts answer it, once. It is not kept. So a keyboard, or a sequencer, can be the precentor.

**LOW** puts no part, part 1, or parts 1 and 2 an octave under the rest.

**A gate's height** is how hard a part is singing. It comes in at a little over half and is at its height a second and a half on. Each part has a height of its own, between 8.5 and 10 V.

**VOWEL.** Each note of the tune is given one of five vowels when it is taught, as a syllable would give it one. VOWEL is the vowel of the note the parts are on, 2, 4, 6, 8 or 10 V, changing as they move through the line. It follows one part in the middle of the four, and the precentor until two parts are in.

**LINE** is high while any part is singing. **DONE** is a trigger when a line is over, as the gates begin to fall. **VERSE** is a trigger when the tune begins again.

Turning SING off lets the line in hand be sung to its end, and stops there. A trigger at **RESET** drops every gate at once and, if SING is on, begins the tune again from its first line, opening and all.

There is no clock. Nothing here is in time with anything: the pace is the pace the tune was played in at, and STRETCH.

STRETCH, DRIFT, GRACE, JOIN, PRESS and HOLD are read as each line begins, and hold for that line.

**The screen** shows the line being sung as steps, one for each note. The four parts are four marks moving along it at their own paces, a low part hollow; a mark sits above or below its step while that part is on an ornament. The precentor's mark is red. Under it are what is happening (waiting, learning, giving out, singing, gathered) and which line of which verse.

| Control | What it does |
|---|---|
| STRETCH, and its jack | How much slower than taught the parts sing, 1 to 8 times. As it comes, 3 |
| DRIFT, and its jack | How far apart the parts' paces are, none to 40% either way. As it comes, 12% |
| GRACE, and its jack | How much each part adds. As it comes, a third |
| JOIN | Where the parts come in: after he has finished, as he finishes, under his last notes. As it comes, as he finishes |
| PRESS | How soon the next line is given out. As it comes, 0.8 s after the line is over |
| HOLD | How long the last note is held once all are on it, a quarter of a second to 6 s. As it comes, 1.5 s |
| REST | The silence that ends a line being played in, 0.2 to 4 s. As it comes, 0.8 s |
| LEARN | What is played in is kept as the tune |
| SING, and its jack | Sings the tune, verse after verse |
| NEW | Four new characters |
| LOW | No part, one or two an octave under. As it comes, two |
| V/OCT, GATE | The tune, or a line to be answered |
| END | A trigger ends the line being played in |
| RESET | A trigger: back to the first line of the first verse |
| PRECENTOR V/OCT, GATE | The line given out, and what is played in |
| PART 1 to 4 V/OCT, GATE | The four parts. A gate's height is how hard the part sings |
| VOWEL | The vowel of the note being sung, 2 to 10 V in five steps |
| LINE | High while the parts sing |
| DONE, VERSE | Triggers: a line is over; the tune begins |

The CV jacks add to their knobs, and 10 V is the whole of a knob.

Salm has no words. A psalm's line has its syllables, and here the vowels are dealt to the notes by chance when the tune is taught. And it has four parts, where a congregation has as many paces as people: the choir it drives has to make the many out of the four.

## Pìob: highland pipes

Pìob is a voice after the Highland pipes: a chanter of nine notes, three drones under it, and one bag of air that feeds all four reeds.

Three things about the pipes make them what they are, and the module is built on them. The chanter cannot stop: while there is air it sounds, so a gate's fall is nothing and there are no rests. It has one loudness: nothing can be played harder or softer. So the only way to part one note from the next, or to lean on a note, is **gracing**: very short notes of other pitches, flicked in between. And the bag is the tuning: all four reeds are blown by the one pressure and each answers it differently, so a piper who cannot hold it steady is out of tune with their own drones.

Patch a V/OCT and a gate in, and press PLAY. The drones come in first, flat, and climb to their note; the chanter joins them a second or so after.

**The chanter** has nine notes: low G, low A, B, C, D, E, F, high G and high A. They are written from the G above middle C to the A an octave and a tone over it, and the pipes' C and F are sharp, as they are on the instrument.

- **V/OCT** is read as the written note, with 0 V at middle C, so low A is the A above it, at 0.75 V. Whatever comes in goes to the nearest of the nine, and a note outside the chanter's range is brought into it by octaves. A note half way between two goes to the upper. With no cable, the chanter rests on low A.
- A rise at **GATE** is a new note. So is a pitch that moves while the gate is held. With no cable at GATE, every change of pitch is a note. A gate's fall is nothing: the note goes on.
- Notes change in a millisecond or two, as a finger opens a hole. Nothing slides.

**Gracing.** The module chooses the gracing, by rule, from the note left, the note come to, and whether the note is **accented**. **GRACE** is how much of it there is:

| GRACE | What parts the notes |
|---|---|
| Nothing | No gracing. A note played again is one long note |
| Up to a fifth | A gracenote on each accented note and a strike between a note and itself. Other notes change plainly |
| To two fifths | A gracenote to every note |
| To seven tenths | Doublings on accented notes, a gracenote to the rest |
| To 85% | The heavy movements on accented notes: a throw onto D, a birl onto low A, grips and taorluaths taking turns with doublings on the notes between |
| Above | And a doubling on every note that is not accented |

- With a cable at **ACCENT**, a note is accented if the jack is high as the note begins. With none, a note struck by a gate that had been down is accented, and a note made by moving the pitch under a held gate is not. So a line played with gaps between its gates is accented throughout, and a line played legato only where a gate rises.
- **CUT** is how long a gracenote is, 25 to 85 ms. As it comes it is 44 ms.
- **HAND** is how clean the fingers are. At full every gracenote is exactly CUT long. Turned down, their lengths vary, and now and then a false note sounds for an instant between two notes, as when fingers do not move as one. At nothing that is at about half the changes.
- Gracing begins when the note does.

The ornaments, and what each is made of:

| Ornament | The notes, before the note itself is settled on |
|---|---|
| Gracenote | One note, above both the note left and the note come to. High G on an accented note. Otherwise D, or E where D would not be above, and so on up. Where nothing is above, a strike |
| Strike | A touch down to a lower note: to low G from low A, B, C and D, to low A from E, and to the note below from F, high G and high A |
| Doubling | A high G gracenote, the note, the gracenote above it (D, for the notes under D), and the note. On high G: high A, high G, F. On high A: high A, high G |
| Half doubling | A doubling with no G gracenote, when the note left is high G or high A, where it would not be heard |
| Throw, onto D | Low G, a D gracenote, C, and D |
| Grip, onto E or F | Low G, a D gracenote, low G. From D the gracenote is a B |
| Taorluath, onto B, C or D | A grip, and an E gracenote |
| Birl, onto low A | Low A, low G, low A, low G, and low A |

The little D gracenote inside a throw, a grip or a taorluath is six tenths of CUT.

**The scale.** The pipes are tuned against their drones, not in equal temperament. **SCALE** has three places:

| | Low G | B | C | D | E | F | High G | High A |
|---|---|---|---|---|---|---|---|---|
| NOW | 7/8 | 9/8 | 5/4 | 4/3 | 3/2 | 5/3 | 7/4 | 2, 15 cents flat |
| OLD | 8/9 | 9/8 | 5/4 | 27/20 | 3/2 | 5/3 | 9/5 | 2, 15 cents flat |
| EQUAL | −200 cents | 200 | 400 | 500 | 700 | 900 | 1000 | 1200 |

NOW and OLD are each note's frequency over low A's, and EQUAL is in cents from it. NOW's high G is the seventh harmonic of the drones.

**TUNE** moves the whole instrument by semitones, an octave either way, and **FINE** by a semitone either way. As it comes low A is at 440 Hz, so that it sits with the rest of a patch. Pipes are higher than that: the menu sets low A to 459 Hz, where it was in the 1950s, and to 476 Hz, about where it is now.

**REED** takes the chanter from a mild reed to a hard one, and **BRIGHT** moves its resonances down or up. Neither changes its loudness. **CHANTER** is its level.

**The bag.** **PLAY**, the button or a gate at its jack, is the piper blowing.

- **Striking in**: the drones sound about a third of a second after PLAY, under their note and rising. The chanter comes in at about a second and a quarter.
- **Cutting off**: with PLAY off the chanter stops within a fifth of a second. The drones go on for half a second more, sagging.
- The pressure has a **mark**, where the piper means to hold it. On the mark the tenors are an octave under low A and the bass two, dead on.
- Off the mark each reed moves by its own amount. A tenth under it, the chanter is 6 cents flat and the drones are sharp: the tenors by a cent and a half, and not by the same amount as each other, and the bass by 3. Over it, the other way.
- **STEADY** is the piper's arm. At full the pressure stays on the mark. Turned down it swells as the piper blows and sinks as they breathe, about fourteen times a minute, and wanders besides. At nothing it goes a quarter of the mark either way, the chanter with it by 16 cents, and now and then it chokes, or the bass drone shuts off.
- **Choke**: under three quarters of the mark the chanter's reed stops. The drones go on. The **CHOKE** output is high while there is air and no chanter, which is also so while striking in.
- **Overblown**: a quarter over the mark the bass drone shuts off, and a little over that the tenors. The chanter goes on, sharp. They come back when the pressure is let down.
- **PRESSURE**, the input, is added to the bag: 5 V is the whole of the mark, so −1.5 V chokes the chanter, and 5 V with PLAY off blows the pipes by itself. The **PRESSURE** output is the pressure, with the mark at 8 V.

**WARM**: a chanter climbs in pitch as it is played and the drones do not, so pipes go out of tune with themselves. With WARM up the chanter climbs, by up to 30 cents at full, nearly all of it in the first five minutes of playing, and falls back while it is silent. As it comes WARM is at nothing.

**LOW A** is the chanter's low A as it stands, at 1 V/oct, with TUNE, the warming and the pressure in it, for tuning anything else to the pipes as they drift. While the chanter is silent it says where low A will be on the mark.

**The drones** are two tenors an octave under low A and a bass two octaves under. They follow TUNE and FINE and nothing else.

- **TENOR 1**, **TENOR 2** and **BASS**, the upper row, are their tuning slides, 50 cents either way. Two tenors a few cents apart beat against each other: 10 cents is about five beats in four seconds.
- **TENORS** and **BASS**, the lower row, are their levels.
- **DRONE** is their tone, from hollow, with the odd harmonics leading, to a buzz.

**Outputs.** With a cable at L alone, L is the whole instrument. With one at R too, the chanter and the bass are in the middle and a tenor is to each side. **CHANTER** and **DRONES** are each alone, in mono, and a cable there takes nothing out of L and R. **NOTE** is a trigger at each note of the tune, and **CUT** at each gracenote.

**The screen** has three parts. On the left, the bag: the pressure, with a line at the mark, one under it where the chanter chokes and one over it where the bass shuts off. In the middle, the last four seconds of the tune on nine lines, low G at the bottom: the notes in white, the gracing in red, with the note the chanter is on and the last ornament named under them. On the right, low A in Hz, and where each drone is against the chanter, 50 cents either way: white when it is in tune, red when it is not.

| Control | What it does |
|---|---|
| TUNE, FINE | The pitch of everything. As it comes, low A at 440 Hz |
| SCALE | NOW, OLD or EQUAL. As it comes, NOW |
| WARM | How far the chanter climbs as it is played. As it comes, not at all |
| REED, BRIGHT | The chanter's tone. As they come, in the middle |
| CHANTER | The chanter's level. As it comes, full |
| GRACE, and its jack | How much gracing. As it comes, a third: a gracenote to every note |
| CUT | A gracenote's length, 25 to 85 ms. As it comes, 44 ms |
| HAND | How clean the fingers are. As it comes, full |
| STEADY | How well the pressure is held. As it comes, full |
| PLAY, and its jack | The piper blows |
| TENOR 1, TENOR 2, BASS (upper row) | The drones' tuning slides. As they come, dead on |
| TENORS, BASS (lower row) | The drones' levels. As they come, a little over half |
| DRONE | The drones' tone. As it comes, in the middle |
| V/OCT, GATE | The tune |
| ACCENT | High as a note begins: that note is accented |
| PRESS, the input | Added to the bag's pressure, 5 V the whole of the mark |
| L, R | The instrument, in mono at L alone |
| CHANTER, DRONES | Each alone |
| LOW A | Low A as it stands, 1 V/oct |
| PRESS, the output | The pressure, 8 V at the mark |
| CHOKE | High while there is air and the chanter is silent |
| NOTE, CUT | A trigger at each note, and at each gracenote |

The GRACE jack adds to its knob, and 10 V is the whole of it.

What a piper will find wrong with it: the gracing is chosen by a rule from the notes, where a piper chooses it by the tune and its tradition, and it starts on the beat, where a grip or a taorluath is played ahead of it. Strikes, throws, birls and the doublings on the top notes are made as the table says, and there is more than one way to play each. There is no crunluath. The tone of the chanter and the drones, how far each reed moves with pressure, that the drones move against the chanter, and the warming's rate are set by reasoning and not from measurements of an instrument.

## Skiddaw: musical stones

Skiddaw is a frame of sixty-one tuned slabs of rock, struck by mallets, after the musical stones of Skiddaw: the great lithophones made in Keswick from the hornfels of the fell. Every sound is made as it plays; nothing is a recording.

Four things make such an instrument what it is, and the module is built on them. Each note is a different object: a slab's overtones sit where its shape puts them, so the stone next along is not the same stone a semitone higher. The set changes from one end of the frame to the other, because every stone is the same thickness: the low ones are long and thin, the high ones short and stubby. Nothing stops a stone: there are no dampers, and a tune leaves every stone it has touched ringing. And some stones are poor: a set made of what the fell gave has dull notes in it.

Patch a V/OCT and a gate in and take LEFT and RIGHT to a mixer. Each gate is a stroke.

**The set.** There are sixty-one stones, a semitone apart: five octaves, from C3 to C8 as it comes, with 0 V at V/OCT as C4. A note under the frame or over it is played on the nearest stone of the same name. The screen shows the frame from the player's side, the naturals in the lower row and the sharps above, each stone drawn to its length. A stone lights when it is struck and fades as its ring dies, a red mark is under the one last struck, and under the frame are the rock, that stone's note, pitch and length, and how many stones are ringing.

- **TUNE** moves the whole set two octaves either way, and does it by the stones' size. Turned down, every slab is larger in every way: an octave down they are twice as long and ring twice as long. The menu has a fine tune of a semitone either way.
- **FOUND** is how the set was come by. At nothing every stone is sawn true and chosen: all sixty-one alike, dead on their notes. Turned up they are more and more as the fell left them. Each stone's overtones move off where a true bar's would be, by up to a quarter at the top of the knob. Each stone's note is a little out, by up to 35 cents. Each rings for longer or shorter than its neighbours, from half as long to twice. From the middle of the knob upward some stones are **dull**: five of them at the middle, fifteen at the top. A dull stone has a hairline crack. It rings a tenth as long as it should, and struck with any force it rattles.
- **Which set of stones**, in the menu, is one of eight. A set is the same every time: the same stones are dull and the same one is sharp, so a tune has the same unevenness tomorrow. Turning FOUND up adds dull stones and takes none back.
- **ROCK** has four places.

| ROCK | A slab is | It rings, at C4 | Character |
|---|---|---|---|
| HORNFELS | 2.75 cm thick | 4.9 s | The stone of Skiddaw: bright, clear, the longest ring |
| LIMESTONE | 3 cm | 2.9 s | Softer at the top, a rounder note |
| GRANITE | 3.5 cm | 2.0 s | Hard at the stroke and soon gone; the stubbiest stones at the top |
| SLATE | 1.2 cm | 1.5 s | Thin slabs, shorter for their note: a clack with a note in it |

**The stone.** Each stone rings in seven ways at once, each a pitch of its own that dies at its own pace: five of bending and two of twisting.

- **Bending.** A bar free at both ends rings at 1, 2.76, 5.40, 8.93 and 13.3 times its note, which is no chord: the second is an octave and a sharp fourth over the first. A long thin stone is such a bar. A short stubby one bends less freely and its overtones come lower: in hornfels the stone at C8 has its second at 2.46 times its note.
- **Twisting.** A slab also twists along its length, and the twist is heard when it is struck off its middle line. The bending note goes as one over the length squared and the twisting note as one over the length, so the two do not keep step along the frame. In hornfels the twist is 6.7 times the note on the lowest stone, 4.9 at C4, 2.7 at C6 and 1.5 at C8. So the low stones have a high bright ring over them, and the top stones have a second pitch close to the note: a clang.
- **CHIP** is how the set was tuned. A stone brought down to its note by taking stone from its middle has its overtones left high; one brought up by chipping its ends has them left low. Fully left, every stone's second overtone is two octaves over its note, which is the sweet tuning of a marimba. Fully right it is 2.2 times, and clangorous. In the middle the stones are as a plain bar. The higher overtones go with it, less far, and the twist stays where it was.
- **RING** is how long the stones ring, from a tenth of what the rock gives to three times it. A pitch rings for a time that goes as one over that pitch, so low stones ring longest and every stone's overtones die before its note. As it comes, in hornfels, C3 rings for ten seconds, C4 for five, C6 for one and C8 for a fifth of a second.
- **REST** is what the stones lie on. At nothing they are on ropes under the two places where a bar's note does not move, and lose nothing. Turned up they lie flatter and flatter on a bench: the note is damped most, the ring is short, and near the top a hard stroke makes the stone chatter.

**The stroke.**

- **HARD** is the mallet's head, from felt through wood to steel. Felt stays on the stone at C4 for three thousandths of a second and wakes little but the note; steel is off it in a fifth of one thousandth and wakes everything the stone has. A harder stroke is also a shorter one, so velocity brightens. A small stone throws the head back sooner than a great one, so one mallet serves the whole frame, though felt is still dull at the top. The head itself is heard, as a thud or a tick.
- **WHERE** is the place along the stone, from its middle to its end. The middle gives the note with none of the second overtone. A fifth of the way in from the end is where the note itself does not move: struck there, a stone gives almost no note and all overtone. The end gives everything. As it comes it is a fifth of the way out from the middle.
- **EDGE** is how far from the middle line, and so how much of the twist is heard. At the middle of the stone's length the first twist is not woken wherever EDGE is.
- **VEL** is how hard, 0 to 10 V, and with no cable every stroke is at 7 V. From 1 V to 10 V is a wide span of loudness, and tone goes with it.

**The players.**

- **GATE** strikes the stone that V/OCT names, at each rise. V/OCT, GATE and VEL take polyphonic cables of up to sixteen channels, a mallet to each channel. One gate with several channels at V/OCT strikes them all together; several gates with one channel at V/OCT each strike that stone.
- **Stones ring on.** As it comes a gate's length means nothing. A stone struck again while it rings is added to, as a real one is: the second stroke may come with its swing or against it, and be louder or softer for it. All sixty-one can ring; above thirty-two at once the quietest is let go.
- **GATES** is a switch. At RING, stones ring on. At DAMP, a stone is stopped when its gate falls, as by the player's other hand, and the frame plays as a damped keyboard does.
- **DAMP** is a gate jack: while it is high a hand is laid over the whole frame and everything dies in a few hundredths of a second. A stroke made under the hand is a dead knock.
- **ROLL** is a gate jack and a knob. While the gate is high the stone at V/OCT is rolled with two mallets, hand to hand, at the knob's pace of 6 to 24 strokes a second: how a player holds a note on a thing that only dies away. The second hand is a little softer and a little late, the same each time. A louder roll is a faster one: VEL moves the pace by a fifth either way. With GATES at DAMP the stone is stopped when the roll ends.

**DULL** fires a trigger each time a dull stone is struck. It is the hole in the tune as a rhythm: a sequence that crosses the dull stones fires it at the same notes every time round, and it moves when the tune is transposed. As it comes FOUND is under the middle and no stone is dull.

| Control | What it does |
|---|---|
| TUNE | The whole set, two octaves either way, by the stones' size. As it comes, C3 to C8 |
| FOUND | Sawn and chosen, to as the fell left them. As it comes, a third |
| ROCK | HORNFELS, LIMESTONE, GRANITE or SLATE |
| CHIP, and its jack | Tuned from the middle (sweet) to from the ends (clangorous). As it comes, a plain bar |
| RING, and its jack | A tenth to three times the rock's ring. As it comes, the rock's own |
| REST | On ropes, to flat on a bench. As it comes, on ropes |
| WIDTH | One point, to the frame from left to right with the low stones at the left |
| LEVEL | The whole frame |
| HARD, and its jack | Felt, wood, steel. As it comes, wood |
| WHERE, and its jack | The middle of the stone to its end |
| EDGE | On the middle line to the stone's edge. As it comes, a little off the line |
| ROLL (knob) | The roll's pace, 6 to 24 a second. As it comes, 12 |
| GATES | RING: stones ring on. DAMP: a gate's fall stops its stone |
| V/OCT | Which stone. 0 V is C4. Polyphonic |
| GATE | A stroke at each rise. Polyphonic |
| VEL | How hard, 0 to 10 V. Polyphonic. With no cable, 7 V |
| ROLL (jack) | A gate: the stone at V/OCT is rolled while it is high |
| DAMP (jack) | A gate: a hand on the whole frame while it is high |
| LEFT, RIGHT | The frame in stereo. With no cable at RIGHT, LEFT is the two together |
| ENV | How loud the frame is, 0 to 10 V |
| DULL | A trigger when a dull stone is struck |
| *Which set of stones* (menu) | One of eight |
| *Fine tune* (menu) | A semitone either way |

The four CV jacks add to their knobs, and 10 V is the whole knob. Every gate jack is high from 1 V and low again at 0.1 V, and the trigger at DULL is 10 V for a millisecond. A gate that is already high when its cable goes in is not a stroke; its next rise is. The patch keeps the set and the fine tune.

**Patched to other things.** A slow sequence with RING up, so that each note is laid over what is left of the last five. The same sequence with GATES at DAMP and felt, for something near a marimba. A chord from a polyphonic cable, struck with one gate and rolled with another. An envelope or an LFO at WHERE, so that the mallet walks along the stone and the tone opens and closes. A slow voltage at CHIP, which bends the overtones of stones that are already ringing. DULL to a drum with FOUND at the top, for a rhythm that only that tune on that set has. A gate at DAMP on the last beat of the bar, to clear the frame. ENV to a filter elsewhere.

**What to expect.** The stones are reckoned from their sizes and from the physics of a bar, and the sizes are those of the stones at Keswick: the stone at C#3 is about as long as the longest there, and the one at C8 as the shortest. It is a likeness made by reckoning, not the Keswick stones sampled, and it will not match a recording of them stone for stone. The speed of sound in each rock, how long each rings and how a crack sounds are estimates. A real set is one set of one rock; eight sets and four rocks are the module's own. A single stroke at 7 V reaches about 4.5 V and a full one about 9 V; many stones together are bent in at 12 V. It costs under one per cent of a processor with thirty-two stones ringing.

## Sweng: sprung filters

Sweng is five filters in a row whose cutoffs are tied to one another by springs. Think of each cutoff as a weight on a line of pitch. The first weight is held: it goes where CUTOFF, its voltage or the loudness of a sound puts it. The second hangs from the first by a spring, the third from the second, and so on to the fifth, whose far side is free. Move the first and the others do not come at once. Each starts late, overshoots, swings back, and settles, so one move of one filter becomes a ripple that runs down the row and dies away.

Patch a sound to IN and listen at LEFT and RIGHT, then turn CUTOFF or press HIT. As it comes the filters are five resonant peaks a major third apart from C3, the row swings a little over twice a second, and a ripple is gone in about a second and a half.

**Where the filters rest.** **CUTOFF** is where the first filter is led, C0 to C9. **SPAN** is how far apart the five rest, and **REST** is a switch that says how it is read. At NOTES the first filter is put on the nearest semitone and SPAN chooses one of nine sets of steps for the rest: minor thirds; a minor chord; a major chord; major thirds; fourths; fifths and octaves; the harmonics, first to fifth; fifths; octaves. At FREE the first filter is wherever it is led and SPAN is the gap from each filter to the next, from none, with all five on one pitch, to two octaves. Where they rest is only where they come back to: once the row is moving each filter is wherever its weight is, on a note or between.

**The swing.** **PACE** is how fast the row swings, from one swing in ten seconds to fifty a second. With a cable at **CLOCK** it is counted in beats instead, and the knob has eight places: a swing every 8, 4, 2 or 1 beats, or every half, third, quarter or eighth of a beat. The clock sets how long a swing is, from the time between its last two pulses; when a swing begins is when the row is moved. **DAMP** is how soon it dies, counted in swings. At the bottom a ripple lasts nearly forty swings before it is down to a tenth. In the middle it takes about three, three quarters of the way up in one, and at the top the filters follow the first without once swinging past it.

PACE names the slowest swing of the row, the one in which all four hanging filters go the same way. A row of springs has quicker ways to move as well, and a sharp move sets them off: a shiver about three to five times as fast rides on the main swing and dies in the same time.

**What moves the row.** Anything that moves the first filter.

- **CUTOFF**, turned by hand, and the **CUTOFF** jack under it, by as much as the **BY** knob says: up to an octave a volt, either way.
- A note at **V/OCT**, which is added to CUTOFF. The **V/OCT** switch says how. At LEADS the note leads the first filter, so every new note sends a ripple down the row. At ALL the note moves all five at once by the same amount, with no ripple, and ripples are left to the other things in this list.
- A blow. A trigger at **STRIKE**, or the **HIT** button, knocks the four hanging filters, the far one hardest. The **STRIKE** knob is how far and which way: up to three octaves up or down for the far filter with DAMP at the bottom, less as DAMP rises, and nothing in the middle.
- Loudness. **PUSH** is how far the loudness of the sound at IN moves the first filter, up or down: four octaves for a sound that reaches 5 V, and more for a louder one. It rises in a few thousandths of a second and falls back in a few tenths. With a cable at **SIDE** it is that sound's loudness that pushes, so a kick drum can throw the filters on a pad.

**The filters.** **KIND** is what the five are: PEAKS, five band-pass filters; LOW, five low-pass filters; HIGH, five high-pass filters. **RES** is how resonant, from broad to nearly singing; in LOW and HIGH it is a peak at the edge. In PEAKS the row is a chord of five formants that sway. In LOW and HIGH the five edges open and close one after another. **LEVEL** is how loud.

**What comes out.** **LEFT** and **RIGHT** carry all five: the first filter in the middle, the second and fourth to the left, the third and fifth to the right, so a ripple crosses from side to side as it goes up the row. With no cable at RIGHT, LEFT is the two together. **OUT 1** to **OUT 5** are each filter by itself. **POS 1** to **POS 5** are where each filter is, at 1 V an octave with 0 V at C4: five voltages that move together but not alike, to play five oscillators, or to take the ripple anywhere else in a patch. In the menu, *POS outputs give* changes them to how far each filter is from where it would rest, at 1 V an octave: 0 V when the row is still, swinging either way when it is not, and ready as modulation.

**The screen** is a line of pitch from 15 Hz to 19 kHz with a mark at each C. Each filter is a post where its cutoff is, brighter the louder it is; the first, which is led, is red. A tick under the line shows where each would rest, and a line across the tops joins them. Under it are the set of steps or the gap, and how fast the row swings.

| Control | What it does |
|---|---|
| CUTOFF, and the jack under it | Where the first filter is led, C0 to C9. As it comes, C3 |
| BY | How far the CUTOFF jack moves it: an octave a volt either way. As it comes, nothing |
| SPAN, and its jack | How far apart the filters rest: nine sets of steps at NOTES, none to two octaves each at FREE. As it comes, major thirds |
| RES, and its jack | Broad to nearly singing. As it comes, half way |
| PACE, and its jack | One swing in ten seconds to fifty a second; with a clock, 8 beats to an eighth of a beat. As it comes, 2.2 a second |
| DAMP, and its jack | Swinging on and on, to no swing at all. As it comes, about three swings |
| STRIKE (knob) | How far a blow throws the row, down or up: three octaves either way. As it comes, an octave up |
| STRIKE (jack), HIT | A trigger or the button: a blow |
| PUSH | How far loudness moves the first filter, down or up: four octaves at 5 V. As it comes, nothing |
| SIDE | The sound whose loudness pushes, in place of the one at IN |
| LEVEL | How loud. As it comes, half way |
| KIND | PEAKS, LOW or HIGH. As it comes, PEAKS |
| REST | NOTES or FREE. As it comes, NOTES |
| V/OCT (switch) | LEADS: a note leads the first filter and ripples. ALL: it moves the whole row at once. As it comes, LEADS |
| CLOCK | Holds the swing to a count of beats |
| IN | The sound |
| V/OCT (jack) | 1 V an octave, added to CUTOFF |
| LEFT, RIGHT | All five filters in stereo. With no cable at RIGHT, LEFT is the two together |
| OUT 1 to 5 | Each filter by itself |
| POS 1 to 5 | Where each filter is, 1 V an octave, 0 V at C4; or by the menu how far from rest |
| *POS outputs give* (menu) | Where each filter is, or how far each is from rest |

The jacks under SPAN, RES, PACE and DAMP add to their knobs, and 10 V is the whole knob. The trigger and clock jacks are high from 1 V and low again at 0.1 V. The clock's time is kept if the clock stops and dropped when its cable is taken out. Bypassed, the sound at IN goes to LEFT and RIGHT. Nothing in Sweng is left to chance: the same sound and the same moves give the same ripples.

**Patched to other things.** A held chord or a drone at IN with RES well up, and a hand on CUTOFF. A sequence at V/OCT with the switch at LEADS and a clock, PACE at a beat, so that each note's ripple is in time with the next note. The same with the switch at ALL and a kick drum at STRIKE, so that the filters follow the tune and ring only when the drum hits. A drum loop at IN with PUSH up and PACE quick, where each hit throws the filters that shape it. A pad at IN and a kick at SIDE. The five POS outputs to five oscillators at REST NOTES: a chord that comes apart and back together each time it is moved. POS 5, by the menu as far from rest, to anything that wants a wobble that starts when you play and stops by itself. PACE near the top, where the swing is fast enough to be heard as a growl in the filters.

**What to expect.** With RES low and the filters close together the motion is hard to hear; it wants resonance and some room between the peaks. With REST at NOTES the filters come to rest on notes, but a resonant peak that is swinging sings wherever it is, so a long swing with DAMP low and RES high is out of tune until it settles: turn DAMP up, or RES down, where that matters. Without a clock the swing keeps its own time and not the music's. As it comes, a big move carries the far filter most of the way again past where it is going before it comes back. A 5 V saw comes out at about 5 V with the knobs as they come; each filter's own output bends toward 10 V and does not pass it, and LEFT and RIGHT do not pass 11 V. It costs about a quarter of one per cent of a processor.

## Síð: melody round

Síð is a sequencer that makes its own tune. Give it some notes, a scale or a chord, and it plays a melody in which every move from one note to another is made once, and once only, before the whole thing comes round and begins again. C to D is one move and D to C is another; a round of seven notes with every move allowed has all forty-two of them, and is forty-two notes long. Because no move comes twice, the tune never falls into going over the same few notes, and because every move comes once, nothing the notes can do is left out.

Patch a clock to CLOCK, and V/OCT and GATE to a voice. As it comes it plays C major from C4, seven notes, by steps and thirds: a round of twenty-two notes in two phrases, with a rest before each return to C.

**The notes.** **ROOT** and **SCALE** choose them, **NOTES** is how many, from 2 to 12, and **OCTAVE** moves them all. The scales are major, minor, dorian, major pentatonic, minor pentatonic, harmonic minor, whole tone, and two chords, a major seventh and a minor seventh; past the top of a scale the notes go on into the next octave. **HOME** is which of the notes is the root, the note the round starts from and comes back to. At 1 it is the lowest and the tune lies above it. At 4, with seven notes, three of them lie under the root and three over.

A polyphonic cable at the **NOTES** jack, with two or more pitches on it, takes the place of all five knobs. The pitches are put in order, lowest first, and the cable's first channel is home. So a chord from a keyboard or another sequencer becomes an arpeggio that makes every move between the chord's notes once. Up to twelve channels are read.

**The moves.** **REACH** is the furthest a move may go, counted in notes and not in semitones. At 1 only steps are allowed, and the round is the scale up and down. At 2 it is steps and thirds, and so on; at or past the number of notes every move is allowed. It is the knob that takes the tune from smooth to angular, and it sets how long the round is:

| Seven notes, REACH at | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Notes in the round | 12 | 22 | 30 | 36 | 40 | 42 |

With every move allowed, a round of five notes is 20 long, of eight 56, and of twelve 132.

**FIRST** is the size of move that is spent first, with the others following, nearest in size first. At 1 the round opens by steps and its wide leaps come late; at 4 it opens in fifths and its steps come late. **WAY** says which of two moves the same size goes first, the one up or the one down. **REPEATS** makes a note to itself a move too, so that each note is played twice running once in the round, which is then longer by the number of notes.

**Phrases.** Each time the tune reaches home a phrase ends and another begins. **PHRASE** is about how many notes a phrase runs before it turns for home: once that many have gone by, it goes home from the first note that still has its way home to spend. At 0 it never turns: the round opens with a long wander, and later has stubs of two notes that go out from home and straight back. How many phrases there are is not PHRASE's to say. There is one for each way into home, so with home at the bottom and REACH at 2 there are two, from the note above and the one above that, and a wider REACH or a home in the middle gives more. Each note keeps its step toward home until the last, which is how the round is sure to come out whole, and it is why a round tends to end by walking home by steps.

**BREATH** puts a rest before each return home: for one clock there is no gate, and home comes on the next. A round then takes a clock more for each phrase. As it comes that is 22 notes and 2 rests, 24 clocks; seven notes with every move allowed is 42 and 6, 48 clocks.

**ONCE** chooses what it is that comes once. At MOVES it is every move. At THREES it is every run of three notes, so that each move is made once after each note that can come before it: 252 notes for seven, and 343 with REPEATS. At THREES every move is allowed, and REACH, PHRASE and BREATH are not read.

**Playing it.** A note at each rise of **CLOCK**. **RESET**, the button or a trigger at the jack, has the next clock start the round again from home. **V/OCT** (the input) is added to every note. **GATE** (the knob) is how long the gate is, from a twentieth of the step to nearly all of it, reckoned from the time between the last two clocks; at the top the notes are tied, and the gate stays high from note to note, falling only at a rest and dipping for an instant before a note that is played again.

Turning NOTES, HOME, REACH, FIRST, PHRASE, WAY, REPEATS or ONCE makes another round, which starts from home at the next clock. ROOT, SCALE and OCTAVE do not: the round goes on from where it is, on the new notes. Nor does a new chord at the NOTES jack, so long as it has as many notes and the same one of them, counted from the lowest, is home. In the menu, *A change starts a new round* can be set to *When the round playing ends*, and *When the round ends* can be set to stop there and wait for RESET.

**What comes out.** **V/OCT**, at 1 V an octave with C4 at 0 V, and **GATE**. **HOME** is a trigger each time the note is home, and **END** is a trigger as the round ends, with the first note of the next. **LEFT** is how much of the round is still to come, from 10 V at its first note down toward 0 V at its last. **LEAP** is how big the move to this note was: 0 V for the same note again and 10 V for a leap from one end of the notes to the other.

**The screen.** On the left is a square of all the moves: the note left is the row, lowest at the bottom, and the note arrived at is the column. A move not yet made is dim, one made is lit, and the last made is red; a mark at the side and underneath shows which note is home. In the middle are the note sounding, the notes, the moves allowed, and where in the round it is. On the right is the whole round as a line of notes, lit as far as it has been played.

| Control | What it does |
|---|---|
| ROOT, SCALE | The notes. As they come, C and major |
| NOTES | How many, 2 to 12. As it comes, 7 |
| HOME | Which of the notes is the root. As it comes, the lowest |
| OCTAVE | Two octaves down to two up |
| REACH, and its jack | The furthest a move may go, in notes. As it comes, 2: steps and thirds |
| FIRST | The size of move spent first. As it comes, steps |
| PHRASE | About how many notes before it turns for home, or never. As it comes, 6 |
| WAY | Of two moves the same size, the one UP or the one DOWN first. As it comes, UP |
| REPEATS | A note to itself is a move. As it comes, NO |
| ONCE | Every move once, or every run of three notes. As it comes, MOVES |
| BREATH | A rest before each return home. As it comes, YES |
| GATE (knob) | How long the gate is; at the top, tied. As it comes, half the step |
| RESET (button and jack) | The next clock starts the round again |
| CLOCK | A note at each rise |
| V/OCT (input) | 1 V an octave, added to every note |
| NOTES (jack) | A polyphonic cable of pitches in place of ROOT, SCALE, NOTES, HOME and OCTAVE; its first channel is home |
| V/OCT, GATE | The tune |
| HOME | A trigger on each home note |
| END | A trigger as the round ends |
| LEFT | How much of the round is to come, 10 V to 0 V |
| LEAP | How big the last move was, 0 to 10 V |
| *A change starts a new round* (menu) | At the next clock, or when the round playing ends |
| *When the round ends* (menu) | It goes round again, or it stops and waits for RESET |

REACH's jack adds to its knob, and 10 V is the whole knob; a voltage that changes REACH starts a new round like a turn of the knob, so a stepped or slow one suits it. The clock and trigger jacks are high from 1 V and low again at 0.1 V, and the triggers that come out are 10 V for a thousandth of a second. Until a second clock has come the gate is as long as the clock's own pulse. A cable at the NOTES jack with one channel is not read. Nothing in Síð is left to chance: the same settings give the same round, every time.

**Patched to other things.** HOME to an accent, a bass note or a drum, so that the root is marked each time the tune comes back to it. END to the reset of something longer, or to a switch that changes REACH or the chord for the next round. LEAP to a filter or to loudness, so that the wide moves are played harder than the steps, or the other way. LEFT to anything that should open slowly over the round and shut at its end. A chord at the NOTES jack that changes every bar or two: the round carries on across the changes. Two of them on one clock with REACH at 2 and 3: the rounds are 22 and 30 notes and come back together only after a long while. GATE at the top into a voice with glide. A slow clock and ONCE at THREES for a line of some minutes that never says the same thing twice.

**What to expect.** The tune is in key and it does not repeat itself inside a round, and that it has used every move is not something the ear counts. Síð has no leaning toward home beyond where its phrases begin and end. No note comes more often for being home; the notes in the middle of the set come most, having the most moves. So the sense of a key comes from HOME's trigger, from BREATH, and from what is played under it. With REACH wide it leaps, and a round of every move has as many sevenths as seconds; keep REACH at 2 or 3 for a tune that sings. Round lengths seldom fit bars of four. As it comes a round is 24 clocks, and seven notes with every move and BREATH is 48, which do; most others do not, and RESET from a bar clock, or the drift against the bar, is the way to live with them. With REACH at 1 there is only the scale, up and down. It costs next to nothing to run.

## Sife: partial sieve

Sife is a stereo effect that can afford only so much of a sound. It takes the sound a moment at a time, parts each moment into its partials, and lets through the loudest of them, as many as its budget affords. The rest do not get through. What got through comes out at KEPT and what did not comes out at LOST, and the two added together are the sound that went in. So it is a way of thinning a sound to its loudest partials, and also a way of parting a sound in two by loudness: the strong partials at one pair of jacks and everything under them at another.

Patch a sound to IN L, or to IN L and IN R, and listen at KEPT L and KEPT R. As it comes, 32 partials of 1026 get through. Turn BUDGET down and the sound thins to a few wavering tones; turn it up and it fills in, and at the top all of it gets through and nothing is changed.

**The budget.** **BUDGET** is how many partials get through, from one at the bottom to every one at the top. The two sides are reckoned together and share the one budget, so a loud left takes partials from a quiet right. Each tenth of the knob is about twice as many:

| BUDGET at | the bottom | a quarter | half | three quarters | the top |
|---|---|---|---|---|---|
| Partials that get through, of 1026 | 1 | 6 | 32 | 181 | 1026 |

**SIZE** is how long a moment is: 5, 11, 21, 43 or 85 ms. A long moment has more partials, closer together in pitch, and holds a steady sound well, but it blurs anything sudden, and a drum hit is smeared over the length of it. A short moment keeps time and loses pitch: its partials are far apart, and a thinned sound turns rough and garbled. SIZE is also how late the outputs are, since a whole moment has to come in before it can be parted. A turn of SIZE empties the sieve, with a short gap.

**Which partials.** The loudest get through, and three knobs bend what loudest means and what getting through means. **WEIGH** says which partials count for most. At the bottom the low ones do, and a thinned sound keeps its body and loses its top. At the top the high ones do, and what gets through is the air and edge of the sound without its body. A quarter of the way up every partial counts as it is; in the middle, as it comes, a partial counts for a little more with each octave it is higher, which suits the many sounds whose highs are quieter than their lows. **EDGE** is how sharp the line is. At the bottom a partial gets through whole or not at all. Turned up, a partial just under the line gets through in part, by as much as it is near the line, and the sound wavers less as partials cross it. **GRAIN** is how coarsely the loudness of each partial that gets through is written down: at the bottom exactly, and at the top in steps of 24 dB, always the step at or under what it was. Coarse steps are a roughness of their own, and they lose some of the sound even when every partial gets through.

**SIDE.** A sound at the **SIDE** jack bids for the same budget and is not heard. Its partials are ranked with the input's, and each one that is loud enough takes a place that one of the input's would have had. The places it takes are the input's weakest, so the sound at IN is thinned while the other sound is loud and fills in again when it stops, with no pumping of its loudness. The **SIDE** knob is how loud the other sound is reckoned: at nothing it takes no places, in the middle it is reckoned as it is, and at the top as twice that.

**SPARE** lets what did not get through back in. At the bottom none of it; at the top all of it, and KEPT is then the whole sound again. Since the outputs are late by a SIZE, mixing KEPT with the sound that went in would not line up, and SPARE is the way to have less of the effect: it mixes the two in time. What SPARE lets through is no longer at LOST.

**AGAIN** sends what got through round to be sieved again with what comes in, a SIZE later. Each time round it is thinned once more, so what goes round wears away to its strongest partials and then to nothing. With SIZE long it is an echo every 43 or 85 ms. With SIZE short the echoes run together into a ring at a pitch of their own, which falls an octave with each step of SIZE. At the top of the knob a sound takes forty-five times round to fall to a tenth when BUDGET lets all of it through, and fewer when it does not.

**DROP.** While the **DROP** button is held, or a gate at the **DROP** jack is high, nothing gets through: KEPT is silent and all of the sound is at LOST. **FILL** chooses what is heard instead. At GAP, nothing. At HOLD, the last moment that got through rings on, each of its partials at the loudness and pitch it had, for as long as the drop lasts. **FADE** is how long a held moment takes to die away, from a twentieth of a second to twenty seconds, and at the top it never does. A drop comes and goes over about a SIZE, without a click. A trigger shorter than a SIZE is a dip and not a gap.

**What comes out.** **KEPT L** and **KEPT R** are what got through, and **LOST L** and **LOST R** are what did not. With no cable at a right output, the left one carries the two sides together. **LOSS** is how much of the sound's power did not get through, 0 V when nothing is lost and 10 V when everything is.

**The screen.** The sound from low on the left to high on the right, in 64 bands. What got through stands up from the line in bone, and what did not hangs down from it in red. Under it are how many partials get through and how much of the power was lost, and how late the outputs are.

| Control | What it does |
|---|---|
| BUDGET, and its jack | How many of the loudest partials get through, one to all. As it comes, 32 of 1026 |
| WEIGH, and its jack | Which partials count for most, the low or the high. As it comes, the middle |
| EDGE, and its jack | Hard, where a partial gets through or does not, to soft. As it comes, hard |
| GRAIN, and its jack | How coarsely a partial's loudness is written down. As it comes, exactly |
| SIZE | How long a moment is, and how late the outputs are: 5, 11, 21, 43 or 85 ms. As it comes, 21 ms |
| SIDE (knob) | How loud the sound at SIDE is reckoned, nothing to twice. As it comes, as it is |
| SPARE | How much of what did not get through is let through after all. As it comes, none |
| AGAIN | How much of what got through goes round to be sieved again. As it comes, none |
| FILL | What fills a drop: a GAP, or the last moment on HOLD. As it comes, GAP |
| FADE | How long a held moment takes to die, or never. As it comes, never |
| DROP (button and jack) | While held or high, nothing gets through |
| IN L, IN R | The sound. With no cable at IN R, IN L goes to both sides |
| SIDE (jack) | A sound that bids for the budget and is not heard |
| KEPT L, KEPT R | What got through |
| LOST L, LOST R | What did not |
| LOSS | How much of the sound's power did not get through, 0 to 10 V |

The four jacks under the knobs add to them, and 10 V is the whole knob. DROP's jack is high from 1 V and low again at 0.1 V. The sizes are as given at 44.1 and 48 kHz, and are kept about the same at higher rates. A moment starts every quarter of a SIZE, so BUDGET and the other knobs are read that often, and LOSS moves in steps that long. The partials counted are both sides' together, 513 a side at 21 ms; a sound at IN L alone goes to both sides, and each of its partials is then counted twice. KEPT and LOST add back to the sound exactly so long as neither is over 9 V, where the outputs begin to bend; they do not pass 12 V. A held moment is sound added to KEPT and is not part of that sum. With SPARE at the top a drop drops nothing. What goes round by AGAIN is bent at 12 V and is always less than what came out, so it cannot run away. Bypassed, IN goes to KEPT with no lateness. Nothing in Sife is left to chance: the same sound and the same settings give the same outputs.

**Patched to other things.** KEPT to the mix and LOST to a reverb or a delay, so that the strong partials stay dry and only what lies under them is sent away; or the other way about. KEPT and LOST panned apart. LOST alone: the sound with its loudest partials taken out, which is what is left of a chord when its notes are gone. A pad at IN and the drums at SIDE, so that the pad thins where the drums are and makes room for them. An envelope at BUDGET's jack, so that a note opens whole and thins as it dies, or the other way. A clock or a pattern of gates at DROP with FILL at HOLD, for freezes that land where they are put; FADE turned down makes each one a tail. LOSS to a filter, a level or a send on something else, which then moves with how hard the sieve is working. AGAIN with SIZE at 85 ms for an echo that loses a little more of itself each time. Two in a row, the first with SIZE long and the second short.

**What to expect.** With BUDGET low the sound is a handful of pure tones that waver and flicker as partials cross the line, glassy on held sounds and watery on busy ones; it is the sound of too few numbers, and it is not subtle. It suits pads, choirs, drones and long reverb tails, which it turns into a wash. It is hard on drums and on anything with a sharp front: at the longer sizes a hit is smeared, and a faint copy of it comes a moment early. Use SIZE at 5 or 11 ms for those, or keep them out of it. Bass loses its weight when WEIGH is high and keeps it when WEIGH is low. LOST by itself is often quiet and noisy, since it is what was weakest in the sound. The outputs are late by a SIZE, up to 85 ms, which matters when Sife sits beside the same sound untreated: use SPARE, or mix KEPT with LOST, and not the dry sound. A loud, wide sound at SIDE, a snare or noise, takes nearly every place until BUDGET is well up, so SIDE wants BUDGET at three quarters or more. AGAIN at the shorter sizes is a ring at a fixed pitch and not an echo, and that pitch is not in any key. It costs little to run, about the same at every SIZE.

## Layout

| Path | Contents |
|---|---|
| `src/core/` | Song model, cell helpers (`SongEdit.hpp`), compiler, playback engine, JSON. No Rack dependencies; unit-tested in `test/`. |
| `src/core/DefaultSong.hpp` | The blank starting song and the example song |
| `src/Movements.*` | The Rack module: I/O, transport, hand-off between UI and audio threads, save/load |
| `src/TimelineDisplay.*`, `src/TimelineMenus.cpp` | The display: drawing, mouse editing, right-click menus |
| `src/MovementsWidget.cpp` | Panel, jacks, buttons, lettering, module menu |
| `src/Expander.*` | The expander module and its panel |
| `src/voice/` | Guthan's sound engine. No Rack dependencies; unit-tested in `test/test_guthan.cpp` |
| `src/Guthan.cpp` | The Guthan module: panel, jacks, polyphony |
| `src/seq/` | Endebyrdnes's sequencer. No Rack dependencies; unit-tested in `test/test_endebyrdnes.cpp` |
| `src/Endebyrdnes.cpp` | The Endebyrdnes module: grid, lanes, panel; and Endebyrdnes Expander, the buttons and jacks for its eight patterns |
| `src/drum/` | Hearm's sound engine, and the Hearm Expander's eight voices (`HearmVoices`). No Rack dependencies; unit-tested in `test/test_hearm.cpp` and `test/test_hearmvoices.cpp` |
| `src/Hearm.cpp` | The Hearm and Hearm Expander modules: panels and jacks |
| `src/resonator/` | Resonans's sound engine. No Rack dependencies; unit-tested in `test/test_resonans.cpp` |
| `src/Resonans.cpp` | The Resonans module: panel and jacks |
| `src/mixer/` | Blandan's mixer. No Rack dependencies; unit-tested in `test/test_blandan.cpp` |
| `src/Blandan.cpp` | The Blandan module: panel, jacks, scenes, menus |
| `src/drive/` | Brecan's distortion. No Rack dependencies; unit-tested in `test/test_brecan.cpp` |
| `src/Brecan.cpp` | The Brecan module: panel, jacks, menu |
| `src/sampler/` | Snæd's sampler: its own reader for WAV and AIFF files, the finding of hits, and the player, grains and wear. No Rack dependencies; unit-tested in `test/test_snaed.cpp` |
| `src/Snaed.cpp` | The Snæd module: panel, screen, jacks, menu, loading of files |
| `src/swarm/` | Swearm's sound engine: the saws, the clock, the drive, the filter and the envelope. No Rack dependencies; unit-tested in `test/test_swearm.cpp` |
| `src/Swearm.cpp` | The Swearm module: panel, screen, jacks, polyphony |
| `src/recorder/` | Stilk's recorder: its own writer of WAV files, the buffer between the audio thread and the disk, and the writer that empties it. No Rack dependencies; unit-tested in `test/test_stilk.cpp` |
| `src/Stilk.cpp`, `src/StilkLink.hpp` | The Stilk module: panel, screen, menu; and what Blandan hands it each sample |
| `src/drone/` | Dræn's sound engine: the saws, the chords, the clock, the filter and the LFOs. No Rack dependencies; unit-tested in `test/test_draen.cpp` |
| `src/Draen.cpp` | The Dræn module: panel, screen, jacks, the chord buttons and their menu |
| `src/folm/` | Folm's player: the roll, the touch, the fingers and their habits, and which channel a note takes. It uses Dræn's chords, scales and chord names. No Rack dependencies; unit-tested in `test/test_folm.cpp` |
| `src/Folm.cpp` | The Folm module: panel, screen, jacks, menu; and Folm Expander, the jacks for each note in the order played |
| `src/bede/` | Bede's reckoning and wheels: the day of the week, the moon, the month and the hours of light from a date, the four wheels, the customs of the months, and the clocks that play them. No Rack dependencies; unit-tested in `test/test_bede.cpp` |
| `src/Bede.cpp` | The Bede module: panel, screen, jacks, and the day it is on |
| `src/wanian/` | Wanian's engine: the supply and what draws it, the lanes' marks, the breaker, and which triggers pass. No Rack dependencies; unit-tested in `test/test_wanian.cpp` |
| `src/Wanian.cpp` | The Wanian module: panel, screen and jacks |
| `src/stefn/` | Stefn's engine: the reading of English into sounds and syllables (`Text`), and the voice and its player (`Voice`). No Rack dependencies; unit-tested in `test/test_stefn.cpp` |
| `src/Stefn.cpp` | The Stefn module: panel, the screen that is typed into, and jacks |
| `src/stede/` | Stede's engine: the convolver with no delay (`Convolver`), what is done to a room's response before it is used (`Room`), and the reverb around them (`Reverb`). No Rack dependencies; unit-tested in `test/test_stede.cpp` |
| `src/Stede.cpp` | The Stede module: it reads the rooms, makes them ready on a thread of its own, and is the panel, screen and jacks |
| `res/rooms/` | Stede's rooms: 44 impulse responses from the Sonic Palimpsest library (CC BY 4.0, not the plugin's licence), with a `README.md` saying what they are and what was changed. `src/StedePlaces.inc` lists them |
| `tools/build-rooms.py` | Makes `res/rooms/` and `src/StedePlaces.inc` from the library as downloaded, which is not kept here |
| `src/brosnian/` | Brosnian's engine: the tape (`Tape`), the oxide that wears (`Oxide`), and the looper around them (`Looper`). No Rack dependencies; unit-tested in `test/test_brosnian.cpp` |
| `src/Brosnian.cpp` | The Brosnian module: panel, screen and jacks, and the keeping of the tape with the patch |
| `src/eft/` | Eft's engine: the ladder of pitch (`Ladder`), the delay line that carries each sound's note beside it, the chirp, the shift by Hz and the supply (`Parts`), and the row of four echoes (`Echoes`). No Rack dependencies; unit-tested in `test/test_eft.cpp` |
| `src/Eft.cpp` | The Eft module: panel, screen and jacks |
| `src/scraef/` | Scræf's engine: the three springs, each a delay there and back with a chain of all-passes for its chirp, the driver, the case, the hand and the feedback (`Tank`). No Rack dependencies; unit-tested in `test/test_scraef.cpp` |
| `src/Scraef.cpp` | The Scræf module: panel, screen and jacks |
| `src/weder/` | Weder's engine: the record and what is reckoned from it for every day (`Record`), and the weather through each day and the thing that plays it (`Weather`). No Rack dependencies; unit-tested in `test/test_weder.cpp` |
| `src/weder/Outdoors.*`, `src/weder/Birds.cpp`, `src/weder/Link.hpp` | Weder Expander's engine: the seven layers of a place (`Outdoors`), the birds (`Birds`), and what Weder tells its neighbour (`Link`). No Rack dependencies; unit-tested in `test/test_outdoors.cpp` |
| `src/Weder.cpp` | The Weder and Weder Expander modules: panels, screens and jacks |
| `res/weder/` | Weder's record, packed into one file (`weder.bin`), with a `NOTICE.txt` saying whose it is. Met Office data under the Open Government Licence, not the plugin's licence |
| `data/weder/` | The Met Office's four files as they were fetched, with a `README.md` saying what each is and where it is from |
| `tools/build-weder.py` | Makes `res/weder/` from `data/weder/` |
| `src/aethm/` | Æðm's engine: the singers, their throats, their breath and their tiring (`Choir`). No Rack dependencies; unit-tested in `test/test_aethm.cpp` |
| `src/Aethm.cpp` | The Æðm module: panel, screen and jacks |
| `src/windhearpe/` | Windhearpe's engine: the strings, the wind, which harmonic it picks, the box and the breaking (`Harp`). No Rack dependencies; unit-tested in `test/test_windhearpe.cpp` |
| `src/Windhearpe.cpp` | The Windhearpe module: panel, screen and jacks |
| `src/woh/` | Wóh's engine: the memory, its lines, its clock, its bits and its supply (`Machine`). No Rack dependencies; unit-tested in `test/test_woh.cpp` |
| `src/Woh.cpp` | The Wóh module: panel, screen and jacks |
| `src/belhring/` | Belhring's engine: place notation, the methods and their calls, the ringer and its record of rows, and the band that strikes (`Ring`). No Rack dependencies; unit-tested in `test/test_belhring.cpp` |
| `src/Belhring.cpp` | The Belhring module: panel, screen and jacks |
| `src/tid/` | Tíd's engine: the click, its own or timed from pulses, the player that follows it, and the laying out of pulses inside a beat (`Player`). No Rack dependencies; unit-tested in `test/test_tid.cpp` |
| `src/Tid.cpp` | The Tíd module: panel, screen and jacks |
| `src/wrixl/` | Wrixl's engine: twelve resonant filters in six pairs, the bridge they share and what it gives back (`Bank`). No Rack dependencies; unit-tested in `test/test_wrixl.cpp` |
| `src/Wrixl.cpp` | The Wrixl module: panel, screen and jacks |
| `src/ryne/` | Ryne's engine: the shift-register loops, the notes and hits made from them, and the four voices that listen (`Canon`). No Rack dependencies; unit-tested in `test/test_ryne.cpp` |
| `src/Ryne.cpp` | The Ryne module: panel, screen and jacks |
| `src/grund/` | Grund's engine: the sub, the top with its cut, drive and filter, the kick's duck and the wave's restart (`Voice`). No Rack dependencies; unit-tested in `test/test_grund.cpp` |
| `src/Grund.cpp` | The Grund module: panel, screen and jacks |
| `src/salm/` | Salm's engine: the ear that keeps a tune, the tune's own scale, each part's plan for a line with its ornaments, and the giving out and gathering (`Lining`). No Rack dependencies; unit-tested in `test/test_salm.cpp` |
| `src/Salm.cpp` | The Salm module: panel, screen and jacks |
| `src/piob/` | Pìob's engine: the nine notes and their scales, the rule that chooses the gracing, the bag and its pressure, and the four reeds (`Pipes`). No Rack dependencies; unit-tested in `test/test_piob.cpp` |
| `src/Piob.cpp` | The Pìob module: panel, screen and jacks |
| `src/skiddaw/` | Skiddaw's engine: the eight sets, each stone's modes from its size and rock, the mallet, the roll and the frame that rings them (`Stones`). No Rack dependencies; unit-tested in `test/test_skiddaw.cpp` |
| `src/Skiddaw.cpp` | The Skiddaw module: panel, screen and jacks |
| `src/sweng/` | Sweng's engine: the row of weights and springs, and the five filters that sit where the weights are (`Chain`). No Rack dependencies; unit-tested in `test/test_sweng.cpp` |
| `src/Sweng.cpp` | The Sweng module: panel, screen and jacks |
| `src/sith/` | Síð's engine: the round in which every move is made once, and the scales (`Round`). No Rack dependencies; unit-tested in `test/test_sith.cpp` |
| `src/Sith.cpp` | The Síð module: panel, screen and jacks |
| `src/sife/` | Sife's engine: the sieve that parts a sound's partials into those that get through and those that do not (`Sieve`). No Rack dependencies; unit-tested in `test/test_sife.cpp` |
| `src/Sife.cpp` | The Sife module: panel, screen and jacks |
| `res/Movements.svg`, `res/Expander.svg`, `res/Guthan.svg`, `res/Endebyrdnes.svg`, `res/EndebyrdnesExpander.svg`, `res/Hearm.svg`, `res/Resonans.svg`, `res/Brecan.svg`, `res/Snaed.svg`, `res/Swearm.svg`, `res/Stilk.svg`, `res/Draen.svg`, `res/Folm.svg`, `res/FolmExpander.svg`, `res/Bede.svg`, `res/Wanian.svg`, `res/Stefn.svg`, `res/Stede.svg`, `res/Brosnian.svg`, `res/Eft.svg`, `res/Scraef.svg`, `res/Weder.svg`, `res/WederExpander.svg`, `res/Aethm.svg`, `res/Windhearpe.svg`, `res/Woh.svg`, `res/Belhring.svg`, `res/Tid.svg`, `res/Wrixl.svg`, `res/Ryne.svg`, `res/Grund.svg`, `res/Salm.svg`, `res/Piob.svg`, `res/Skiddaw.svg`, `res/Sweng.svg`, `res/Sith.svg`, `res/Sife.svg` | Panel artwork (shapes only; lettering is drawn in code). Blandan's panel is drawn in code, being too wide for Rack to keep as one image when zoomed in; `res/blandan-*.svg` are its faders |
| `res/bevegelser-tree.png` | The linoprint behind Bevegelser's lanes (by Jonathan Davies), prepared and drawn the same way |
| `res/endebyrdnes-landscape.png` | The linoprint behind Endebyrdnes's grid (by Jonathan Davies), prepared and drawn the same way |
| `res/hearm-bird.png` | The linoprint behind Hearm's panel (by Jonathan Davies), prepared and drawn the same way |
| `res/resonans-owl.png` | The linoprint behind Resonans's panel (by Jonathan Davies), prepared and drawn the same way |
| `res/blandan-hills.png` | The linoprint behind Blandan's twenty-four strips (by Jonathan Davies), prepared and drawn the same way |
| `res/brecan-farm.png` | The drawing behind Brecan's panel (by Jonathan Davies), prepared and drawn the same way, with the dots of the paper it was drawn on taken out |
| `res/snaed-corn.png` | The print behind Snæd's panel (by Jonathan Davies), prepared and drawn the same way |
| `res/swearm-bees.png` | The picture behind Swearm's panel: a skep and seven bees. Unlike the others it is not a print: it was drawn by a program, `tools/swearm-bees.py`, in the manner of the prints, and is drawn on the panel the same way |
| `res/guthan-figure.png` | The linoprint behind Guthan's panel (by Jonathan Davies), pale on transparent, drawn faintly in code |
| `res/raskeld-logo.png` | The Raskeld logo, white on transparent, drawn on the panel in code |
| `*-spec.md` | Design notes, one for each module (`movements-spec.md` is Bevegelser's): the design in full, what it is modelled on, what was measured, and what is still open or untuned |

Bevegelser was called Movements while it was being built, which is why some source files still carry that name. The plugin's identifier is `RaskeldModular`; Bevegelser's two modules are `Bevegelser` and `BevegelserExpander`.

The engine underneath still understands the older, freer event model (it is what the unit tests in `test/` exercise, via `DemoSong.hpp`); the module only ever gives it one whole-section event per lane per part. Builds from before the first release allowed several events anywhere inside a part, song-wide events, gate lanes and waves. Those songs are converted when loaded: each lane keeps the first thing it did in each part, stretched to the whole section; everything else is dropped. Gate lanes become ordinary lanes (a gate becomes "max"). Such songs may also contain sections that share a letter; "Copy to a new letter" in the section menu separates one.

Endebyrdnes is a rebuild, in the Raskeld style, of an earlier module of the author's called MonoGrid.

The website is in `docs/`. Its module pages are made from this file: after changing it, run `python3 tools/build-site.py`, which writes `docs/modules/` and copies the panel pictures from `screenshots/` into `docs/img/`. The front page (`docs/index.html`) and the stylesheet (`docs/style.css`) are written by hand. To look at it before it goes up, run `python3 -m http.server --directory docs` and open `http://localhost:8000`.

## Licence

Copyright © 2026 Jonathan Davies (Raskeld Modular).

Bevegelser is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It comes with no warranty. See [LICENSE](LICENSE) for the full text.

The Raskeld Modular name and logo are not covered by that licence and may not be used for derived works without permission.

Stede's rooms, the files in `res/rooms/`, are not covered by it either. They are from the Sonic Palimpsest Impulse Response Library, © 2022 Sonic Palimpsest team, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), and were trimmed and levelled for this plugin; [res/rooms/README.md](res/rooms/README.md) says what was done.

Weder's record, the files in `res/weder/` and `data/weder/`, is not covered by it either. It contains Met Office data, © Crown copyright (HadCET and HadUKP, from [www.metoffice.gov.uk/hadobs](https://www.metoffice.gov.uk/hadobs/)), used under the [Open Government Licence](https://www.nationalarchives.gov.uk/doc/open-government-licence/); [data/weder/README.md](data/weder/README.md) says what each file is.
