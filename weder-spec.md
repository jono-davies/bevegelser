# Weder: spec

A module for the Raskeld Modular plugin: weather as modulation. Its
subtitle is STORM MODULATION. It holds a real record of the weather of
England, a value for every day back to 1772, and plays through it at
whatever speed is wanted. The record gives each day what was measured: how
warm, how cold the night and how hot the afternoon, how much rain fell.
From those the module reckons what was not kept, the wind and the glass,
and inside each day it makes the fast weather that no record holds, the
gusts, the drops of rain, the thunder, to fit. So its outputs move
together the way weather does, because they come from the same day.
(*Weder* is Old English for weather, and also for wind, storm, breeze and
air, by Bosworth-Toller's entry as a search showed it; I did not open the
full entry.)

It is built, as this spec stood after the user's answers (see
**Decided**), on 2026-12-27, and installed. Where the build differs from
what the sections below say, **As built** says how and is the one to go
by. What is left is under **Open**.

## Decided

On 2026-12-26 I proposed, among ideas for gaps in the plugin, "Weather as
modulation (Weder), and a wind harp voice (Windhearpe) it could blow". The
user: "All sound good, lets remember those."

On 2026-12-27 the user said:

> I'm interested in the weather related modulation source, do some
> thinking and research for that

I put three directions: live weather over the network; a real archive
replayed; weather made in code. Asked which, the user chose:

> Archive plus made weather

Asked whether to download the record files:

> Download them

And then, the first draft's questions, by question cards:

| Asked | The user's answer |
|---|---|
| The Climatic Research Unit's wind and pressure record is under the Open Database License (credit, and share-alike). Include it? | **Leave it out** |
| Where should the source text files live? | **In the repo too** |
| Which years should YEAR offer? | **All from 1772** |
| The made weather the same every time a day is visited, or new each time? | **Same every time** |
| With that record left out, how should wind, pressure and direction be had: look for a freer record, reckon them from what is real, or drop them? | **Reckon it from what is real** |
| Keep all fourteen outputs? | **All of them** |
| The subtitle? | **storm modulation** (the user's own words; none of mine) |

So: only the Met Office's records are used. The wind and the glass are
reckoned from temperature and rain and are never a record. Every year
from 1772 is offered. Nothing is left to chance. Fourteen outputs. The
keepers' files are kept in the repo.

Asked "Build Weder as the spec now stands?":

> Build it

How it is done, every control and every number is mine.

## What it does

1. **It replays real days.** Pick a year and a date, and the module is in
   that day's weather: 14 March 1894, or today's date in 1816. Time then
   passes, a day in as many seconds as DAY says, and the weather of the
   days that followed goes by.
2. **It reckons the wind and the glass.** No record of them is held. They
   are worked out from what is: a wet spell is low and windy, a dry one
   high and still; a mild winter's day blows from the west and a bitter
   one from the east.
3. **It makes the weather inside the day.** A record has one line a day.
   Wind is not one number: it gusts. Rain is not a total: it is drops.
   The module makes these, sized by what the record says of that day.
4. **Nothing is left to chance.** All of it is worked out from the days
   themselves, with no dice, so a day is the same every time it is
   visited: the same gusts, the same drops, at the same moments. A week
   played round and round is the same week each time. That is Bede's rule
   kept here, and it makes the weather something a piece can be written
   to.

It is a modulation source and makes no sound. Its outputs are for other
things: the wind at Scræf's TENSION or Dræn's filter, the drops at
Scræf's STRIKE jacks or a drum, the glass at Wanian's SAG, the light as a
slow envelope with a different length every day of the year.

### The record

Two records, both the Met Office Hadley Centre's, both daily. Their pages
say they are "freely available for use under Open Government License",
with the source acknowledged.

| What | From | To, as fetched |
|---|---|---|
| The mean temperature of the day, central England (HadCET) | 1 January 1772 | 25 December 2026 |
| The day's lowest and highest temperature (HadCET) | 1 January 1878 | 25 December 2026 |
| Rain over England and Wales, the day's total (HadUKP) | 1 January 1931 | 24 December 2026 |

The four files were fetched on 2026-12-27 and read by a script of mine.
None has a missing day or a mark for one. They are in `data/weder/` with
a note of whose they are and on what terms. The last whole year is 2026
once its last week is in; YEAR would end at the last whole year in the
files when a release is built.

What the figures are, and how far they spread:

- **Temperature**, in degrees C to a tenth. The mean runs from -11.9
  (20 January 1838) to 28.1 (19 July 2022); nine days in ten lie between
  0.7 and 17.6. The lowest runs down to -16.1 and the highest up to 37.3.
  The mean is exactly half way between the day's lowest and highest. The
  earliest years are given to a tenth like the rest; the files do not say
  how good they are.
- **The day's swing**, highest less lowest: about 5 degrees in December
  and January and 8 to 9 from May to July, and anything from 2 to 14.
- **Frost**: the lowest is under freezing on 44 nights a year.
- **Rain**, in millimetres. It is an average over the whole of England
  and Wales, so there is hardly a day without some: over 0.05 mm on 84
  days in 100, over 1 mm on 52, over 5 mm on 18, over 10 mm on 5. The
  most is 43.2 mm (25 August 1986).

So what is on record depends on the year. From 1931, all three. From 1878,
the temperatures. Before 1878, the mean temperature alone.

### What can be reckoned, and how well

This was measured on the files, and it should be said plainly, because it
is the price of leaving the wind record out.

- **From 1931, settled and unsettled spells are real.** Taking the rain
  over three days (yesterday, today, tomorrow) and calling the weather
  unsettled when it is over about 1.6 mm a day and settled again when it
  is under about 0.7, spells last 10 days on average, 7 as often as not,
  one in ten over three weeks, and the longest 94: about 37 turns a
  year. That is what the glass and the wind's strength are reckoned from.
- **From 1878 to 1930 there is only a hint.** A small swing between night
  and afternoon means cloud, and cloud goes with rain, but weakly: over
  1931 to 2026 the two agree with a correlation of 0.30. Days with a
  swing of half the usual are wet 63 times in 100; days with half as much
  again, 41.
- **Before 1878 there is nothing to go on.** How much the mean jumps from
  day to day says nothing about rain (a correlation of 0.04). For those
  years settled and unsettled spells are made, of the same lengths and
  leaning the way the seasons lean, from the days' own numbers.
- **The direction of the wind is a likelihood at best, in every year.**
  It is reckoned from how warm the day is for its season. That is how
  the country's weather usually goes and not what happened on the day.
- **Real storms are not in it.** The night of 15 October 1987 shows in
  the record as 22 mm of rain and an ordinary temperature. The module
  would make that a rough day. It would not know it was the storm it was.

The screen says, for the day it is on, what is on record. Wind and glass
never are.

### The place in the record: YEAR, DATE and TODAY

- **YEAR** chooses the year, from 1772 to the last whole year on record.
- **DATE** chooses the day of the year, 1 January to 31 December.
- **TODAY**, lit as it comes, puts DATE at today's date by the computer's
  clock, so the module starts on this day in the chosen year, as Bede
  follows today. Turning DATE puts TODAY out.

Together they are the place the weather starts from. As it comes: today's
date in 1947, a year with everything on record and a hard winter in it.
29 February in a year without one is 1 March.

### Time: DAY, CLOCK, SPAN, RUN and RESET

- **DAY** is how long a day lasts: 0.1 s to 10 minutes. As it comes, 4 s,
  so the day's warming and cooling is a slow wave and a year takes 24
  minutes. At 0.1 s a year goes by in 36 seconds and the seasons are the
  wave.
- **CLOCK.** With a cable there, DAY is a count of pulses to a day: 1, 2,
  3, 4, 6, 8, 12, 16, 24, 32 or 64. At 24 each pulse is an hour.
- **SPAN** is how many days pass before the weather goes back to the
  start: 1, 2, 3, 7, 14, 30, 90, 365, or all the way round, never. A span
  is the same each time round. With SPAN at never the weather runs on
  through the years to the end of the record and begins again at 1772.
- **RUN**, and its gate, lets time pass. Stopped, every output holds.
- **RESET**, and its trigger, goes back to the start.

The jacks under YEAR and DATE add to the knobs (10 V across each), so the
place can be chosen by a voltage, and with RUN off a slow voltage at DATE
walks through the year by hand.

### The slow weather

The record's figures are for a day. Between them the module draws a
smooth line, each figure sitting at the hour it belongs to: the lowest
temperature at sunrise, the highest in mid-afternoon.

- **TEMP**, 0 to 10 V from -6 to 29 degrees, pressed in gently beyond
  those. The day's curve: coldest at dawn, warmest after noon. So an
  ordinary day is a swing of about 2 V and the year one of about 4 V.
  Where only the mean is on record (before 1878) the day's swing is the
  month's usual one, a little less in unsettled weather.
- **GLASS**, 0 to 10 V: the pressure, reckoned. High and steady through a
  settled spell, low through an unsettled one, deeper the wetter it is.
  The record is all there at once, so the glass can do what a real one
  does and a reckoning from today alone could not: it starts to fall the
  day before the rain arrives.
- **LIGHT**, 0 to 10 V: the height of the sun over central England for
  that date and hour, dimmed by cloud. One rise and fall a day, long in
  June and short in December, never twice the same shape. The cloud is
  reckoned: more while rain is falling and on days whose swing is small.
- **CHANGE**, a trigger when the weather turns from settled to unsettled
  or back. About 37 a year from 1931, with spells of a week or so and now
  and then a month: a slow, uneven pulse that is the record's own. Before
  1931 the turns are reckoned or made, as above.
- **NEW DAY**, a trigger at each midnight.
- **FROST**, a gate while TEMP is under freezing: 44 nights a year where
  the night's lowest is on record.

### The fast weather

- **WIND**, 0 to 10 V: the wind's speed, with its gusts. Its strength for
  the day is reckoned: more in unsettled weather, more the faster the
  glass is moving, more in winter than in summer. The gusts are made on
  top, deeper the stronger the wind, and the top is pressed in gently. A
  middling day sits near 3.5 V before its gusts.
- **WEST** and **SOUTH**, each 5 V either side of nothing: the wind as two
  parts, from the west (or, below zero, the east) and from the south (or
  the north), gusts and all. Where it blows from is reckoned from how
  warm the day is for its season: in winter a mild day is from the west
  and south-west and a bitter one from the east and north; in summer a
  hot day is from the south and east and a cool one from the north and
  west. And it turns as rain passes, as wind does at a front: round to
  the south ahead of the rain, round to the north-west behind it. A pair
  of voltages that swing round one another: for panning, or for two
  things that should move together and not alike.
- **GALE**, a gate while the wind with its gusts is over gale strength.
  On a rough day it flickers with the gusts. The mark is to be set so
  that some tens of days a year have a gale in them.
- **DROPS**, a trigger for each drop of rain. In drizzle, about one a
  second; in a downpour, thirty. The day's total is on record from 1931;
  how it falls through the day is made: long steady spells in deep
  unsettled weather, sharp showers with gaps otherwise. Since the record
  is an average over the whole country and is hardly ever nothing, a day
  under half a millimetre is dry here; a day of 1 mm rains for about a
  sixth of its length and one of 10 mm for most of it. Before 1931 the
  day's total is itself reckoned or made.
- **RAINING**, a gate while rain is falling.
- **FLASH** and **THUNDER.** On a thundery day, FLASH is a trigger at
  each strike, and THUNDER is its rumble, a rough swell from 0 toward
  10 V that comes after the flash by as long as the storm is far off and
  is bigger the nearer it is. A storm comes over, so the gap closes and
  opens again. No record of thunder is held: a thundery day is one whose
  highest temperature is over 19 degrees with over 4 mm of rain. On the
  record from 1931 that is 10 days a year, most of them in July and
  August, up to 22 in a year, and no year with none.

**How gusts are made with no dice.** Real wind is rough at every scale: a
long swell has shorter gusts inside it and those have flutters inside
them, each layer a fixed step weaker than the one above. (That is the
known law of turbulence, Kolmogorov's, and wind engineers' gust spectra
follow it.) The module builds the wind the same way, as layers of smooth
bumps, each layer twice as quick and about a fifth weaker than the last.
Where each bump goes is worked out from the number of the day and its
place in the layer, by arithmetic that scatters them, so it looks like
chance and is the same every time. Because the layers go on down, there
are gusts a second or so long whatever DAY is set to: a longer day simply
shows more layers.

Drops, showers, cloud, thunder, and the spells of the years with no rain
on record are placed by the same arithmetic. One thing follows from it: a
day is the same each time *at the same DAY length*. Change DAY and the
long shapes stay (the same squalls at the same hours) while the finest
detail is new.

**GUST** is how deep the gusts are, from none (WIND, WEST and SOUTH are
the reckoning's smooth line) to twice what is natural. **STORM** is how
readily rain and thunder come: in the middle, as the record has it; right
down, the sky is dry whatever the record says; right up, a shower is a
downpour and most warm wet days have thunder in them. The subtitle is the
user's, and it says where the weight should lie: the storm, which is the
made weather, is what this module is for, and the record is what keeps it
from being dice.

## What goes in and what comes out

In:

| Jack | Takes |
|---|---|
| CLOCK | Pulses; DAY becomes a count of them |
| RUN | A gate: time passes while it is high |
| RESET | A trigger: back to the start |
| YEAR, DATE | Voltages added to the knobs, 10 V across each |
| GUST, STORM | The same |

Out:

| Jack | Gives | Where it comes from |
|---|---|---|
| TEMP | Temperature, 0 to 10 V | the record |
| LIGHT | The sun's height dimmed by cloud, 0 to 10 V | the date, and reckoned cloud |
| GLASS | Pressure, 0 to 10 V | reckoned |
| WIND | The wind's speed with gusts, 0 to 10 V | reckoned, gusts made |
| WEST, SOUTH | The wind's two parts, -5 to +5 V | reckoned, gusts made |
| DROPS | A trigger for each drop of rain | the record's total from 1931, the drops made |
| RAINING | A gate while rain falls | the same |
| FLASH | A trigger for each strike of lightning | made, on days the record marks out |
| THUNDER | The rumble after it, 0 to 10 V | the same |
| GALE | A gate over gale strength | reckoned |
| FROST | A gate under freezing | the record |
| CHANGE | A trigger when the weather turns | the record from 1931, reckoned before |
| NEW DAY | A trigger at midnight | the date |

Fourteen outputs. Every scale is to use its range: 0 V and 10 V sit near
where one day in a hundred falls, not at the rarest day ever, and what
lies beyond is pressed in and not cut off. The user has said of another
module that its effect was too subtle; these are to err the other way.

## Controls

| Control | Range | As it comes |
|---|---|---|
| YEAR | 1772 to the last whole year on record | 1947 |
| DATE | 1 January to 31 December | today's date (TODAY lit) |
| TODAY | button | lit |
| DAY | 0.1 s to 10 min; with a clock, 1 to 64 pulses | 4 s |
| SPAN | 1, 2, 3, 7, 14, 30, 90, 365 days, or never | never |
| RUN | latch | on |
| RESET | button | |
| GUST | none to twice natural | natural |
| STORM | dry, as recorded, heavy | as recorded |

The patch keeps where the weather had got to as well as where it starts,
so a piece comes back where it was left.

## Screen

A barograph's chart, the last few days going by from right to left:

- the temperature as a line, the glass as a fainter one;
- the wind as a ragged band along the bottom, taller the harder it blows;
- rain as short strokes falling from the top while it rains, and the
  whole screen flashing once at a strike;
- at one side a vane: an arrow for where the wind is from;
- above, the date in full ("14 MARCH 1894"), SETTLED or UNSETTLED, and
  the readings: degrees, the glass, the wind by its Beaufort name;
- and what is on record for this day, by name (MEAN, LOW, HIGH, RAIN),
  those that are not left dim, so a reckoning is never passed off as a
  record.

## Panel

About 22 HP. Title WEDER, subtitle STORM MODULATION. The screen across
the top. YEAR, DATE and DAY as large knobs, with the jacks under YEAR and
DATE and CLOCK under DAY; SPAN, GUST and STORM as small knobs; TODAY, RUN
and RESET as buttons with their jacks. The fourteen outputs in two rows
of seven on the bone plate, the slow weather above and the fast below. To
be laid out at build.

## What is its own, and what was looked at

Looked at on 2026-12-27 by search and by makers' and shops' pages, not by
code, and none of it is taken.

- **Live weather in hardware.** The Earth Module fetches the weather
  where it stands over Wi-Fi, with an account at a weather service, and
  gives two voltages and two gates. Quintron's Weather Warlock is a drone
  synth driven by sensors outdoors. Klima compares a signal with sensors
  for temperature, humidity and pressure.
- **The sky.** Boye Toyes' The Almanac gives the positions of sun, moon
  and planets as ten voltages, from GPS.
- **In the VCV Library** I found no module that gives weather as
  modulation. That is from a few searches and I cannot say there is none.
  The nearest: Aura Audio's Modular Forecast, which draws sound as
  weather; storm patches made of noise and envelopes; and many modules of
  chaos (wiqid's Lorenz, Sapphire's Zoo, Frolic and Glee, Nohmad's
  Strange Attractors), whose equations began as a model of weather but
  which give three unnamed curves, not a day.
- **A record that was read and left out.** The Climatic Research Unit's
  daily weather types for the British Isles (pressure, the flow of air
  and its direction for every day from 1871) would have given a real
  wind. It is under the Open Database License, and the user's answer was
  to leave it out. Nothing of it is in the module or the repo, and the
  reckoning here is not fitted to it. Its file was fetched with the
  others and stays in a scratch folder that is not kept.

So, plainly: weather driving a synth is not new, and nor is weather-like
chaos. What I think is this module's own:

- a real record, held in the module, that is played and not fetched, so a
  patch is the same tomorrow and nothing leaves the computer;
- the date as the thing that is set, back to 1772;
- weather inside the day that is made to fit the record and is the same
  every time, so it can be looped and written to;
- the outputs being the named parts of one day's weather, moving together
  for that reason.

It must not be described as the only weather module, or the first.

**Why not live weather.** It would send where the user is to an outside
service; a patch would never play the same twice; real weather hardly
moves in the length of a session; and the free weather services read
were for non-commercial use, with terms that can change. VCV's pages on
plugins say nothing for or against using the network.

## Engine and tests

`src/weder/`, plain C++ with no Rack code, tested in
`test/test_weder.cpp`:

- `Record`: the tables and, for any day, what is on record and what is
  not.
- `Reckon`: settled and unsettled spells, the glass, the wind's strength
  and where it is from, cloud, for any day, from the record around it.
- `Made`: the scattering arithmetic, the layers of gusts, showers, drops
  and thunder, each a function of the day and the time in it.
- `Weather`: the place, time passing, SPAN, and the fourteen outputs.

A script, `tools/build-weder.py`, reads the four text files in
`data/weder/` and writes the tables as one data file under `res/weder/`,
loaded when the module is made (as Stede loads its rooms), with the same
note beside it of whose the data is and on what terms. Packed as whole
numbers, the temperatures in tenths and the rain in hundredths, it is
about half a megabyte. The credit to the Met Office is to stay in every
place the data goes: the data folder, the packed file's notice, the
manual and the plugin's description.

To test: every day from 1772 has a temperature; the tables agree with the
keepers' files at days chosen across the span; what the screen calls on
record is exactly what the files hold; a day is the same sample for
sample on a second visit; a span comes round the same; the lines between
days are smooth and pass through the record's figures; TEMP's low is at
dawn and its high after noon; the glass falls before rain and is low
through wet spells; the wind is stronger in them; WEST and SOUTH follow
the rule written for them; no drops on a dry day and more on a wetter
one, and a day's drops add up in keeping with its total; GALE is high
only over gale strength; FROST only under freezing; FLASH comes before
THUNDER and only on thundery days; CHANGE fires where the weather turns
and about as often as measured; LIGHT is nothing at night and its length
follows the season; GUST at none leaves the smooth line; every output is
a number whatever comes in, at 44.1, 48, 96 and 192 kHz; what it costs.

## As built

Built 2026-12-27. 22 HP. Files: `src/weder/Record.hpp/.cpp`,
`src/weder/Weather.hpp/.cpp`, `src/Weder.cpp`, `res/Weder.svg`,
`res/weder/weder.bin` and `res/weder/NOTICE.txt`, `tools/build-weder.py`,
`test/test_weder.cpp`, `data/weder/` (the four files and a README), a
section of the README, `docs/modules/weder.html`, `screenshots/weder.png`.

**The table.** `tools/build-weder.py` packs the four files into
`res/weder/weder.bin`, 474,068 bytes: the mean of 93,131 days, the lowest
and highest of 54,415, the rain of 35,057, as whole numbers (tenths of a
degree, hundredths of a millimetre). It stops if a day is missing. The
record plays to the end of its last whole year, 2025, and then round to
1772. It is read once for every Weder in the patch (7 ms). If it is
missing the screen says NO RECORD and every output is 0 V.

**Two engine files, not four.** `Record` reads the table and reckons, once,
for every day: the made rain, how wet three days are, the settled and
unsettled spells, the lowest and highest where they are not on record, the
glass at noon and the wind at noon. `Weather` is the sky at any moment (a
function of the time and nothing else) and the thing that moves through
it.

**What was fitted, and to what.** All by the tests' printouts, none by
ear:

- Made rain before 1931: each day gets a mark (spells about a week long,
  a part of its own, a lean to the wet end of the year, and from 1878 a
  hint from the day's swing), the days are put in the order of their
  marks, and the real rain's own figures are dealt out in that order. So
  its spread is the record's exactly; it turns 39 times a year to 1877
  and 42 from 1878 to 1930, where the record turns 37, and is settled on
  44% of days where the record is on 43%.
- The glass: 1016 mb, up or down 34 mb by how unsettled today and
  tomorrow are, less for today's and tomorrow's rain, with a wander of 9
  mb of its own. Over the record: 1% at 983 mb, median 1015, 99% at 1033.
  On a dry day with rain to come it is already falling.
- The wind's strength: more in unsettled weather, on wet days, when the
  glass is moving, in winter. Median 3.5, 5% at 0.9, 95% at 7.0, most
  11.8. 15 October 1987 comes out at 7.1 and 25 August 1986 at 7.4.
- Where it is from: the country's usual west-south-west, pushed by how
  warm the day is for the season and by rain coming and going, with a
  wander of its own. From the west half on 80% of days.
- Gusts: seven layers whose bumps last 16 s down to 0.25 s whatever a day
  lasts, each about a fifth weaker than the one before, and squalls of 3
  and 8 to a day under them. At natural they are about a third of the
  wind.
- GALE is high over 8.5 V and low again under 8 (the draft had no number).
  That gives 42 to 90 days a year with a gale, by the year and by how long
  a day lasts.
- Rain: a day of about 1 mm rains for 16% of it, 2.5 mm for 29%, 6 mm for
  47%, 13 mm for 71%.
- Thunder: 0.6 strokes a second of storm, at least 3 and at most 40; the
  storm is overhead for about an eighth of the day. The rumble comes 0.15
  to 2.65 s after the flash.
- STORM: rain from none through as recorded to four times; wind from six
  tenths to fourteen tenths; a thundery day needs a highest of 39 C at
  the bottom (so there are none), 19 C in the middle, 11 C at the top.

**The place and the days gone.** The time is the place (YEAR, DATE or
TODAY, and their jacks) plus how many days it has run. Turning YEAR or
DATE moves the weather by as much and does not go back to midnight; RESET
does. The patch keeps the days gone. The draft did not say which.

**A clock.** With a cable at CLOCK the weather waits for it: it needs two
pulses to know the length of a day, each pulse puts the time on the
nearest share of the day, and a late pulse is waited for.

**NEW DAY** also fires at RESET, when SPAN goes back, and when a turn of
YEAR or DATE lands on another day. No drop, flash or CHANGE fires for days
passed over.

**The voltages.** The weather is worked out about 6000 times a second and
the seven voltages go in a straight line between. TEMP and GLASS are
straight from 1 V to 9 V and pressed in beyond. WEST and SOUTH are 0.75 V
for each volt of WIND, pressed in to 5 V.

**The panel.** Six large knobs in a row (the draft had three large and
three small): YEAR, DATE, DAY, SPAN, GUST, STORM, with jacks under all but
SPAN. TODAY, RUN and its jack, RESET and its jack, and the logo under
them. The plate is taller than the other modules', for two rows of seven.
No menu.

**The screen.** As drafted, with the wind as a band along the bottom, a
dotted line at freezing, the vane in a ring at the right, and DRIZZLE,
RAIN or DOWNPOUR in red when it rains.

**Checks run.** `test/test_weder.cpp`: 220 checks, 0 failed. All 21 suites
by `make -C test`: 0 failed. In Rack, the self-test built with
`SELFTEST=1` and run in a throwaway profile: 50 checks, 0 failed. The
panel and the screen were rendered and looked at, as it comes, in a
thunderstorm of July 1975 and on a day of January 1800. The engine costs
0.10% of one core at 48 kHz. The plain build has no self-test in it and is
installed. I cannot listen: none of this says how it feels to play.

## Limits to say plainly

- It is the weather of one country. There is no choosing the place.
- Temperature and, from 1931, rain are real. The wind and the glass are
  never real: they are a reckoning of what would likely go with them.
- What happens inside a day is made to fit it and did not happen. The
  gusts of 14 March 1894 are this module's.
- The further back, the more is made: before 1931 the rain, and before
  1878 the swing of the day and the turns of the weather too.
- Thunder is always made.
- Real storms that the temperature and the rain do not show are not in
  it.
- It is not today's weather. The record stops where it stopped when the
  release was built.

## Later, not built

- Taking its day from a Bede beside it, so one date turns both.
- Windhearpe, the wind harp it could blow.
- A real wind, should a pressure record on terms the user is happy with
  be found.
- Other countries' records.
- Snow, fog and the sea.

## Open

1. **By ear and by eye, all of it.** TEMP's scale is fitted to the
   record. The reckoning's numbers (how low the glass goes for how wet a
   spell, how strong a wind that makes, how far the wind turns with the
   warmth) are first values of mine, and how the made weather feels is
   not something numbers settle. I cannot listen.
2. **The credit.** The Met Office asks that the source be acknowledged.
   The wording is mine in each place it stands, and should be read once
   by the user before it is published: `data/weder/README.md`,
   `res/weder/NOTICE.txt`, the README's Weder section (**The record**) and
   its Licence section, and the description in `plugin.json`.
3. **The name.** The manual says only that *weder* is Old English for
   weather. The dictionary's full entry has still not been opened.
