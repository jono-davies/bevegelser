# MOVEMENTS — arrangement automation for VCV Rack

Build spec, draft 1. The module's name is Bevegelser (working title: Movements, still used as the internal identifier and in this document). Panel mockup: `movements-panel-mockup.svg`.

## 1. What it is

A clocked timeline module. You describe a song as a chain of **parts** (intro, verse, chorus…), and for each part you say what each of 8 **lanes** should do: hold a gate, fire a trigger, ramp a CV, jump to a value. Patch a clock in, press RUN, and the module plays the arrangement: fading volumes, unmuting voices, stepping sequential switches, at the right bar.

It does not make notes or audio. It is the conductor, not a player.

### Design principles

1. **Position in, voltages out.** Every lane's output is a function of song position. Jumping, looping and scrubbing therefore always give the right values, with no "it depends what played before".
2. **Parts first.** You edit a part once; every place it appears in the song follows.
3. **Readable at a glance.** The whole arrangement fits on the display; each lane lines up with its output jack.
4. **Edit with the mouse, perform with the panel.** Editing is direct manipulation on the display. Buttons and jacks are for transport and live control only.

### Related modules (for reference, not to copy)

Entrian Timeline (DAW-style timeline in Rack), MindMeld ShapeMaster (long shaped CV), Impromptu Foundry (song/phrase chaining). Movements differs by being about arrangement control signals only, with a part-based model and a small fixed panel.

## 2. Concepts

| Term | Meaning |
|---|---|
| **Lane** | One of 8 output channels. Has a kind (CV or Gate), a name, a voltage range. |
| **Part** | A reusable block of N bars (A, B, C… up to 16). Holds events for each lane. |
| **Section** | One entry in the song chain: a part × a repeat count. |
| **Song** | Ordered list of sections, plus time signature and end behaviour. |
| **Event** | One action in one lane: gate, trigger, set, ramp or wave. |
| **Scope** | Where an event lives: in a part (moves with it) or on the song (absolute bar position). |

Example song: `A Intro ×1 (8 bars) → B Verse ×2 (8) → C Chorus ×1 (8) → D Break ×1 (4) → B ×1 → C ×2 → E Outro ×1 (4)`.

## 3. Timing

- **Clock input**, resolution chosen in the menu: 1, 2, 4 (default), 8, 12, 24, 48 or 96 pulses per quarter note.
- **Time signature** per song: beats per bar 1–16, beat unit 4 or 8. Default 4/4. (Per-part time signature: later.)
- **Internal resolution**: positions are stored as integer ticks at 96 per quarter note. Edit grid snaps to bar, beat or 1/16 (menu).
- **Between pulses**: measure the period of the last clock interval and advance a fractional phase each sample so ramps are smooth. Never run past the next expected pulse; hold there until it arrives. On each pulse, snap to the exact tick.
- **Before the second pulse** there is no period: hold at tick 0 and treat ramps as stepped until a period is known.
- **RUN**: gate or toggle (menu). When stopped, clock pulses are ignored and every output is at 0 V (menu option: hold). Changed 2026-12-28 at the user's asking: before, outputs held unless the menu said otherwise, and the menu's other way went to rest values, which were not always 0 V. Not running now also means run with a clock that has stopped ticking. END still fires as the song stops. Patches saved before the change open at 0 V whatever they had chosen.
- **RESET**: position to song start, cue cleared. Ignore clock pulses for 1 ms after reset (Rack convention). Events at tick 0 fire on the first clock after reset.
- **No clock patched**: run from an internal tempo (20–300 BPM, set in the menu, default 120) so the module works standalone.

## 4. Lanes

Per-lane settings (right-click the lane label):

| Setting | Options | Default |
|---|---|---|
| Kind | CV / Gate | lanes 1–4 CV, 5–8 Gate |
| Name | up to 5 characters | `1`…`8` |
| Range (CV) | 0–10 V, 0–5 V, 0–1 V, ±5 V, ±10 V, custom min/max | 0–10 V |
| Rest value (CV) | value output before any event has occurred | range minimum |
| Slew (CV) | 0–2 s, applied after evaluation | 0 |
| Gate level | 5 V / 10 V | 10 V |
| Invert (Gate) | high when idle, low during gates | off |
| Mute | lane outputs rest value / 0 V | off |

Double-clicking the lane label edits the name in place.

**Changing a lane's kind** keeps its events but hides the ones that don't belong to the new kind (a CV lane's ramps are not shown or played while it is a Gate lane). Switching back restores them. Nothing is deleted or converted.

Event values are stored normalised (0–1) and mapped through the lane range, so changing the range rescales everything.

## 5. Events

Common fields: `start` (ticks from scope start), `length` (ticks), `anchor`, `repeatEvery`, `passCondition`.

- **Anchor**: `start` (default) or `end`. End-anchored events are positioned back from the end of the part, e.g. "riser over the last 2 bars" stays correct if the part length changes.
- **Length** may be `whole part` (stretches with the part).
- **Repeat every N bars**: the event recurs every N bars until the end of its scope. Shown as dimmed copies.
- **Pass condition** (part-scoped only): `always`, `first pass`, `last pass`, `every Nth pass`, `not first`. Applies when a section repeats a part, e.g. a fill trigger only on the last repeat.

### Gate lanes

| Type | Behaviour |
|---|---|
| **Gate** | High from start for length. |
| **Trigger** | 1 ms pulse at start (menu: 1 / 5 / 10 ms). |
| **Burst** | N triggers evenly spaced over length (N = 2–16). For stepping a sequential switch several positions. |

Overlapping gates in one lane are OR-ed. A gate that would run straight into another is retriggered with a 1 ms gap (menu option, off by default).

### CV lanes

| Type | Parameters | Behaviour |
|---|---|---|
| **Set** | value | Jump to value and hold. |
| **Ramp** | from, to, curve | Move from → to over length, then hold `to`. `from` may be `previous` (whatever the lane held just before). |
| **Wave** | shape, cycles, low, high, phase | Sine / triangle / saw / square / random-step, N cycles over length. Holds final value after. |

**Curve** is one bipolar parameter, −1…+1: 0 linear, negative logarithmic (fast then slow), positive exponential (slow then fast), plus a separate `S-curve` option. Shaping: `y = x^(2^(4·curve))` for the exp/log family, smoothstep for S.

**Evaluation rule**: the lane's value at position *p* is given by the event with the latest start ≤ *p*. If that event has finished, its end value is held. If there is none, the search continues back through earlier sections, then falls to the rest value. Song-scoped and part-scoped events are merged by the same rule (latest start wins).

`previous` is resolved by evaluating the lane one tick before the event's start, which keeps everything a pure function of position.

## 6. Song

- Up to 64 parts, up to 64 sections. Sixteen parts until 2026-12-31, when the user reached P, could add no more, and asked for the limit to be raised: since every new section takes a letter of its own, sixteen letters was sixteen sections, and the cap of 64 sections could not be reached. `MAX_PARTS` is now 64 as `MAX_SECTIONS` is. Letters past Z are AA, AB ... BL (`partLetter`; before, the 27th would have been A again). Mine, unconfirmed: 64 and not more, and the lettering past Z. A song saved with more than sixteen letters loses those past the sixteenth if opened in an older build. INDEX at 1/12 V a letter reaches 5.25 V at the 64th; at 1 V a letter it is over 10 V from the 12th on, as it was before.
- Part: name (8 chars), colour (from a fixed palette of 8), length 1–64 bars.
- Section: part, repeats 1–32.
- Name, colour and length belong to the **part**, not the section. Renaming a block in the song strip renames that part everywhere it appears. To give one appearance its own name or content, use "duplicate as new part" first.
- **End behaviour**: stop (default), loop song, loop last section.
- **Song-scoped events** sit on an absolute bar position and ignore part boundaries: a 32-bar master fade, a trigger every 16 bars throughout.

## 7. Panel

38 HP (193 mm, 570 × 380 px at Rack's 75 dpi). Coordinates below are px in the mockup; multiply by 0.3387 for mm.

**Style**: off-white matte panel (`#e9e7e1`), near-black ink, one geometric sans typeface, all-caps letterspaced labels. Outputs sit on dark rounded capsules; inputs sit directly on the panel. No gradients, no skeuomorphic shading beyond the stock jacks and buttons. The display is the only colourful element.

| Zone | Position | Contents |
|---|---|---|
| Header | y 0–30 | Name, subtitle |
| Display | x 14–492, y 30–300 | Status line, song strip, bar ruler, 8 lanes |
| Lane outputs | x 536, y 93.5 + 27·n | 8 jacks on a vertical capsule, each level with its lane; LED at x 504 |
| Inputs | y 346, x 30 / 64 / 98 / 132 | CLOCK, RESET, RUN, CUE |
| Buttons | y 346, x 176–316 | RUN, RST, LOOP, PART ◀ ▶, VIEW |
| Utility outputs | y 346, x 362–532 | BAR, PART, END, INDEX, PHASE, POLY on a horizontal capsule |

### Inputs

| Jack | Function |
|---|---|
| CLOCK | Clock pulses at the chosen resolution. |
| RESET | Trigger: back to song start. |
| RUN | Gate or toggle (menu). |
| CUE | Trigger: cue the next section, same as PART ▶. Menu alternative: **address mode**, where 0–10 V selects a section and the jump happens at the next boundary. |

### Buttons

| Button | Function |
|---|---|
| RUN | Start / stop. Lit when running. |
| RST | Reset to song start. |
| LOOP | Hold the current section, repeating it (all of its passes) until released. Lit when active. |
| PART ◀ ▶ | Cue the previous / next section. Takes effect at the cue boundary (menu: end of the current play-through of the part (default), next bar, immediately). The cued section blinks in the song strip. |
| VIEW | Toggle the display between SONG and PART view. |

### Utility outputs

| Jack | Signal |
|---|---|
| BAR | Trigger on every bar. |
| PART | Trigger on every section start (including repeats; menu: section changes only). |
| END | Trigger when the song ends or wraps. |
| INDEX | Stepped CV identifying the current part: part A = 0 V, B = 1/12 V… (menu: 1 V per part). For addressing switches and sequencer pattern selects directly. |
| PHASE | 0–10 V ramp across the current section (menu: across the whole song). |
| POLY | All 8 lanes on one polyphonic cable. |

### Lane LEDs

CV lanes: brightness follows value (two-colour for bipolar ranges). Gate lanes: lit while high, flash on triggers (held 50 ms so they are visible).

## 8. Display

Dark screen (`#15181b`). CV content is drawn teal (`#6fd3c0`), gate content amber (`#f0b35a`), so lane kind is obvious without reading labels.

Top to bottom:

1. **Status line**: play state, current part and name, bar.beat, pass n/N on the left; view name, song length, time signature on the right.
2. **Song strip**: sections as coloured blocks with part letter and name; repeats shown as `×2`.
3. **Bar ruler**: bar numbers, playhead marker.
4. **Lanes**: label gutter (number + name) on the left; CV lanes as a curve with a faint fill, gates as blocks, triggers as ticks. Faint dashed lines at section boundaries.

### Views

- **SONG view**: the whole arrangement. Shows the result of all parts and song-scoped events. Edits here create song-scoped events. The song strip is editable.
- **PART view**: one part stretched across the display, grid at beat level. Edits here create part-scoped events. The song strip becomes a part picker (A–P), with the edited part highlighted.

Both views scroll horizontally (mouse wheel / drag on ruler) and zoom (Ctrl/Cmd + wheel). **Follow** (menu, on by default) keeps the playhead in view while running.

### Mouse

| Action | Result |
|---|---|
| Double-click empty lane | New event at that position, default type for the lane kind (Gate / Ramp), one bar long. |
| Drag event body | Move in time, snapped to grid. Shift: no snap. |
| Drag event left / right edge | Change start / length. |
| Drag vertically on a CV event's start or end handle | Change `from` / `to` value. Value shown as a tooltip in volts. |
| Alt-drag vertically on a ramp body | Change curve. |
| Right-click event | Menu: type, exact values (text entry), anchor, repeat, pass condition, duplicate, delete. |
| Right-click lane label | Lane settings (section 4). |
| Right-click song strip block | Part, repeats, rename, colour, length, insert before/after, duplicate as new part, delete. |
| Drag song strip block | Reorder sections. |
| Double-click song strip block | Open that part in PART view. |
| Click ruler | Move the playhead there (when stopped) or cue a jump (when running). |
| Delete / Backspace, Ctrl/Cmd-C/V/D | Delete, copy, paste, duplicate the selected event(s). |

All edits go through Rack's undo history.

### Module context menu

Clock resolution · time signature · edit grid · internal tempo · run input mode · cue boundary · end behaviour · outputs when stopped · trigger length · INDEX scaling · PHASE scope · follow playhead · clear song · copy / paste song as JSON.

## 9. Behaviour details

- **Before the first clock** (after a reset, or after moving the playhead while stopped): while the clock is ticking, or with "Outputs when stopped" at Hold, CV lanes already show their value at the playhead; gate lanes stay low and nothing fires until the first clock. Stopped, or with the clock stopped, every output is at 0 V.
- **A new ramp joins its neighbours** (asked for on 2026-12-31: "when I add a ramp it tries to match the starting voltage of the previous block by default, so make it a downward ramp if theres a positive voltage in the previous one or the opposite if there isn't. If there's a voltage in a neighbouring block make it start/end with the voltages either side"). Choosing Ramp in a cell's menu sets its start to the value the section before ends on (a gate's value, a ramp's end, a trigger's rest) and its end to the value the section after begins on, if that is not 0 V and not the same as the start. Otherwise the end is 0 V, or from 0 V the top of the range. It is done once, when the ramp is made: later changes to a neighbour do not move it. `setCellRampBetween` and `cellNeighbours` in `core/SongEdit.hpp`; `setCellType` is as it was. Mine, unconfirmed: that the cell's own held voltage is no longer carried into the ramp when there is a section before it (before, the ramp started from it); that with no section before it, or a random cell there, it still is; that the same voltage either side gives a ramp down to 0 V and not a flat one; that under 0 V it comes up to 0 V; and that neighbours are the sections to the left and right on the grid, with no wrapping round a looped song and no thought for repeats.
- **Copy, paste and Delete** are taken in `onSelectKey`, while the mouse is over the display. Found on 2026-12-31, when the user said the shortcuts did not seem to work: Rack's module widget acts on those keys before the widgets on it are asked, so from `onHoverKey` the display never saw them (copy copied the whole module, Delete would have removed it). The widget last clicked is asked before the module, which is where they are taken now; a key taken is taken until it is let go, so a held Delete does not go on to the module. The self-test had sent keys straight to the display and so had not shown this; it now sends them through Rack's own routing as well.
- **Part edges**: a gate or burst in a part never runs past the end of that play-through. A ramp may; it carries on until a later event in the lane takes over.
- **Repeat every N bars** applies to start-anchored events only.
- **Jump or loop**: after any position change, gate lanes take their state at the new position at once; triggers whose start equals the new position fire; triggers that were skipped do not.
- **Editing while running**: allowed. Edits are applied to a copy of the song on the UI thread and swapped in at the next audio block, so the audio thread never sees a half-edited song.
- **Shortening a part** below an event's position hides the event (dimmed past the end) rather than deleting it.
- **Bypass**: all outputs 0 V.
- **Polyphony**: lane outputs are mono; only POLY is polyphonic (8 channels).

## 10. Data model (saved in the patch)

```json
{
  "version": 1,
  "beatsPerBar": 4, "beatUnit": 4, "ppqn": 4,
  "endMode": "stop",
  "lanes": [
    { "kind": "cv", "name": "VOL", "min": 0, "max": 10, "rest": 0, "slew": 0, "mute": false,
      "gateLevel": 10, "invert": false }
  ],
  "parts": [
    { "name": "INTRO", "colour": 0, "bars": 8,
      "events": [
        { "lane": 0, "type": "ramp", "start": 0, "length": -1, "anchor": "start",
          "from": 0.0, "to": 0.8, "curve": 0.5, "repeatBars": 0, "pass": "always" }
      ] }
  ],
  "sections": [ { "part": 0, "repeats": 1 } ],
  "songEvents": []
}
```

Sections refer to parts by their index in `parts`. Song-scoped events are one list, each carrying its lane. `length: -1` means whole part. `from: null` means `previous`. Playback position (section, pass, tick) and run state are also saved so a patch reopens where it was left.

## 11. Implementation notes (Rack 2 SDK, C++)

- **Plugin layout**: standard `rack-plugin` template; one module `Movements`, one `ModuleWidget`, one custom `TimelineDisplay` widget.
- **Panel**: `res/Movements.svg` holds the panel shapes only. Lettering is drawn in code with Rack's bundled Nunito Bold, and components are placed in code using the coordinates in section 7.
- **Audio thread** (`process()`): Schmitt triggers on CLOCK / RESET / RUN / CUE; phase accumulator; per-lane evaluation; `dsp::PulseGenerator` for triggers; slew. No allocation, no locks.
- **Cost control**: after each edit, the whole song is compiled into one flat, start-sorted list per lane on an absolute timeline, with repeats and pass conditions already expanded and `previous` values resolved. Per sample, each lane keeps an index into its list and only evaluates the one active event. If CPU ever matters, CV evaluation can drop to every 8 samples with interpolation; it is per-sample for now.
- **Song swap**: UI thread builds a new immutable song object; pointer handed to the audio thread through an atomic; old one freed on the UI thread.
- **Display**: NanoVG, drawn in `drawLayer(args, 1)` so it stays lit when room brightness is lowered. Later, cache the lane geometry in a `FramebufferWidget` and redraw only on edit, zoom or scroll; draw the playhead on top each frame.
- **Persistence**: `dataToJson` / `dataFromJson` using the schema in section 10; migrate by `version`.
- **Undo**: push a `history::ModuleChange` holding before/after JSON for each edit gesture (one entry per drag, not per mouse move).
- **Tests**: keep the evaluator (song + position → 8 values + gate states) free of Rack dependencies so it can be unit-tested on its own.

## 12. Build status

**Expander (added after this spec):** a second module, Bevegelser Expander, adds lanes in blocks of eight (up to three expanders, 32 lanes). The song holds all 32 lanes; expanders are views and outputs only. See `README.md`.

**Editing model (supersedes sections 4, 5, 8 and 9 where they differ; `README.md` describes the current behaviour):** editing was simplified to one setting per lane per section. Each cell is a Gate (hold one voltage, with Min and Max as quick settings), a Ramp (start, end, curve) or a Trigger (a pulse as the section starts). There are no events part-way through a section, no waves or bursts, no song-wide events, no separate gate lanes and no SONG/PART views. A new module starts with five 8-bar sections A to E (names optional) and eight lanes labelled 1 to 8 at 0 V. Cells do not carry over between sections. The VIEW button became ZOOM (show one section). The engine still supports the fuller event model internally; songs saved by earlier builds are converted on load.

**Look (supersedes the colours in sections 7 and 8 and in the mockup):** the module is released under the brand Raskeld Modular with a black metal look. Black panel, bone-white lettering, the Raskeld logo top right, bone capsules behind the outputs, twig-shaped dividers. In the display, CV is bone white and gates are blood red; lane lights and button lights follow. Part colours are bone, ash, blood, slate, parchment, lichen, dried rose and steel.

All five stages of the original build order are implemented in a first working version: engine, panel and display, mouse editing with undo, performance controls, and the module menu. See `README.md` for how to build, install and use it.

Checked so far:

- Engine and JSON: unit tests in `test/` (`make -C test`).
- Display, editing, menus, transport and save/load: a scripted self-test that runs inside Rack (`make SELFTEST=1`), 101 checks.

Added since the original spec: clock times. The engine reports seconds per tick (measured clock period, lightly smoothed, or the internal tempo), and the display shows time left in the song, total length, tempo, and the length of each section and part.

Not yet checked or built:

- Playing under a real audio device and clock, with the audio thread running alongside editing.
- Alt-drag curve bending and Cmd/Ctrl-scroll zoom (they need real modifier keys).
- Selecting several cells at once; only one cell can be selected.
- The display redraws every frame; the cached-geometry optimisation in section 11 is not done.
- Lane rename opens a small text box at the label rather than editing in place.
- A dark panel variant, factory presets and a manual.

## 13. Ideas beyond v1

Ranked roughly by value for the effort.

1. **Parameter mapping without cables**: map a lane straight to any knob in the patch (Rack's `ParamHandle`, as MIDI-Map does). Removes the need for a CV input on the target.
2. **Record a lane**: a CV input plus ARM; records a knob or external CV into the selected lane as you perform, thinned to ramp segments.
3. **Expander**: +8 lanes in a narrow module on the right.
4. **Markers and notes** on the ruler ("drop", "bring in pads"), shown in the status line as they approach.
5. **Per-part time signature and tempo-independent lengths** (a part lasting N seconds rather than N bars).
6. **Event probability and variation**: chance per event; random-walk Set values within a range.
7. **Scenes**: an event type that sets all 8 lanes at once from a stored snapshot, with a crossfade time.
8. **Clock and reset pass-through outputs** gated by RUN, so Movements can be the master transport for the patch.
9. **Count-in**: N bars before the song starts, with BAR triggers only.
10. **Part chaining rules**: "after C, go to A or B at random", for generative arrangements.
11. **Import/export** an arrangement as a text file, e.g. `A8 B8x2 C8 D4`.
12. **Compact companion module** (8 HP, no display) that plays an arrangement made in the full module, for small performance patches.

## 14. Open decisions

- **Width**: 38 HP is large. A 28 HP version is possible by shrinking the display, at the cost of seeing fewer bars at once.
- **Lane count**: 8 is assumed. 6 would allow taller lanes and easier value editing; 12 would need the expander approach.
- **Editing style**: this spec uses direct mouse editing on the display. The alternative is a hardware-style approach (select with buttons, turn encoders), which looks more like a physical module but is slower to use.