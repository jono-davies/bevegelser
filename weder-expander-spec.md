# Weder Expander: spec

A module for the Raskeld Modular plugin: one wide expander that stands at
Weder's right and makes the sound of the weather Weder is replaying, in a
place of your choosing: the wind, the trees it moves, the rain and what
it falls on, the thunder, the water, the birds and the insects. All of it
is made in code. None of it is a recording.

This is a draft. Nothing here is built. Its ten questions were put to
the user and answered (see **Decided**), and the page is written to those
answers. Every number is a first proposal.

## Decided

The user answered the draft's questions on 2026-12-31, by question
cards. Seven answers were the ones I had recommended; three were not.

| Question | Answer |
|---|---|
| The name | **Weder Expander** |
| The subtitle | **NATURE SOUNDS** |
| The places | **Six, with MACHAIR** |
| The layers | **All seven** in the first build |
| The birds | **All twenty-one** (I had recommended beginning with fewer) |
| How the birds' figures are got | **Measure recordings**: a few of each bird for pitch and timing, leave asked before each download, none shipped or kept in the repo |
| Dice | **By chance** (I had recommended the same every time) |
| A slower Weder | **Yes, on Weder's menu** |
| In key | **TUNE alone** (I had recommended IN KEY and V/OCT as well) |
| The layers' outputs | **One mono jack each**, leaving the mix when plugged |

## Where it comes from

The user said, on 2026-12-31:

> I'd like to be able to synthesise british nature sounds, wind, rain,
> wildlife, trees etc.

I answered with how each is made and what exists, and put forward a
family of voices fed by Weder. The user asked:

> Could we make it an expander for weder? Are there any other nature
> sounds we could add to it that would be uk appropriate?

I said yes, listed more sounds, and offered either narrow expanders with
one sound chosen on each or one wide one. The user chose:

> One wide expander

and, of the draft:

> Go through questions

So: an expander for Weder, one module, wide, with British sounds.
Beyond that and the ten answers, everything here is mine.

## What Weder knows

Weder replays the Met Office's daily record of central England from 1772
and reckons the rest. Its jacks carry fourteen voltages and gates. Inside
it holds more than the jacks carry, and an expander can read all of it
with no cable:

| What | As Weder holds it | What it is for here |
|---|---|---|
| The date | days from 1 January 1772 | the season: leaves or none, who is here to sing |
| The hour, and the sun's height | a share of the day, and 0 to 1 | dawn, day, dusk and night |
| The temperature | degrees C | rain, sleet or snow; whether bees fly; how fast a grasshopper sings |
| The wind | speed in m/s and the quarter it blows from, gusts and all | everything that moves |
| The rain | how hard, 0 to 1; each drop Weder gives out | the rain's sound, the burn in spate |
| Thunder | each strike, how far off, and the rumble's shape | the crack and the roll |
| Frost, gale, fair or foul | gates | ice, breaking boughs, who sings |
| The length of a day | 0.1 s to 10 minutes | see **Two paces** |

Weder's panel, jacks and weather are not changed. It writes these down
for its neighbour once a sample, and only while an expander is there.
Its one change is a menu entry for longer days (see **Two paces**).

## Two paces

Weder's weather runs fast: a day in four seconds as it comes, ten
minutes at the most. The sounds cannot. A blackbird's verse takes two or
three seconds whatever the day's length, and a wave on a shore takes
eight. So there are two paces, and the rule between them is the heart of
the design.

- **What is made, is made at its own pace.** A verse, a gust in the
  leaves, a wave, a roll of thunder each take the time they take. Once
  begun they are finished.
- **What may begin, is read from Weder at that moment.** The wind's
  strength, the rain, the season and the hour decide who starts and how
  loud.
- **When the hours pass too fast to hear**, the hour is no longer
  followed. Under a day of two minutes an hour lasts less than five
  seconds, and a dawn chorus would be over in one breath. Below that the
  birds sing as the whole day's cast, thinned, with the night's birds in
  for the share of the day that is dark. The wind, the rain and the
  thunder still follow Weder as they are, since Weder already makes its
  gusts, drops and rumbles in seconds a person can hear.
- **At ten minutes a day** an hour lasts 25 seconds and the dawn chorus,
  two hours of it, about 50. That is the slowest Weder's knob goes. A
  day led by a clock can be as slow as the clock.
- **Longer days, in Weder's menu.** A new entry on Weder, *A day lasts*:
  what the knob says (as it comes), ten times that, or a true day of 24
  hours. At ten times, the knob reaches a hundred minutes a day and an
  hour a little over four minutes. At a true day the knob does nothing
  and the place keeps the hours a real one does. Weder's knob, panel
  and saved patches are as they were; a patch saved before this opens
  at what the knob says.
- **Weder stopped** holds the weather where it is, and the expander
  plays on: you sit in that afternoon for as long as you like.

## The place

One knob, PLACE, says what stands around you. It sets what the wind
moves, what the rain falls on, what water is near and who lives there.
Each layer can then be taken off the place's choice by its own knob or
the menu.

| PLACE | Trees and ground | Rain falls on | Water | Who |
|---|---|---|---|---|
| WOOD | oak, with birch at the edge | leaves, then earth in winter | a burn | woodland birds, an owl at night |
| GARDEN | birch and a hedge | slate and glass | a gutter's drip | garden birds, bees, swifts over |
| FIELD | a hedge, long grass | earth | a ditch's drip | skylark, rooks, pigeons, grasshoppers |
| MOOR | heather, no trees | heather and earth | a burn | curlew, skylark, cuckoo, midges |
| SHORE | marram grass | shingle and water | the sea on shingle | gulls, waders |
| MACHAIR | grass and flowers, no trees | grass | the sea on sand | corncrake, lapwing, oystercatcher, skylark |

The weather is central England's in every place, since that is the
record Weder has. The place is what the weather meets, not where the
weather is from.

## The layers

Seven, each with a LEVEL, one knob of its own, a light and an output.

### WIND: the air itself

What is heard in the open with nothing to move: a rush, buffets in a
gale, and whistles where it meets something thin.

- The rush is noise through two band-passes whose middles rise with the
  wind's speed, from 200 Hz in a breeze to 800 Hz in a gale. Its
  loudness goes as the square of the speed.
- Above force 6 a low buffeting comes in, 20 to 80 Hz, in beats of its
  own.
- A whistle sings at a fifth of the wind's speed over the thing's
  thickness: a wire of 3 mm in a wind of 10 m/s sings near 670 Hz. Its
  pitch slides with every gust. This is the rule Windhearpe's strings
  go by.
- **OPEN** is its knob: from in the lee, where there is only a far-off
  rush, to out on the top with the whistles and the buffets.

### TREES: what the wind moves

Three sounds in one, each by the wind's strength. The Beaufort scale's
signs on land give the order: leaves rustle at force 2, small branches
move at 4, large branches at 6.

- **Leaves** are a fall of very small taps, each a burst of one to three
  milliseconds. They begin at force 2 and their rate climbs steeply with
  the wind. Small stiff leaves tap high (3 to 9 kHz) and large soft ones
  lower (1.5 to 5 kHz).
- **Twigs and needles** hiss: a band of noise at the whistle's pitch for
  their thickness, so a needle of 1 mm sighs near 1 kHz in a wind of
  5 m/s and a twig of 5 mm murmurs near 200 Hz.
- **Boughs** creak above force 6, a rough low tone in fits, and in a
  gale one may crack and fall: rare, and marked by a trigger.

The leaves follow the date: none from December to March, opening
through April to the middle of May, full until September, dry and loud
in October, falling through November. In winter a broadleaved tree is
its twigs and nothing else.

**KIND** is its knob: as the place has it, or OAK (large leaves, a deep
rush, boughs that creak), BIRCH (small leaves on long stalks, a bright
patter), PINE (no leaves, a sigh, the same all year), REED (a dry rattle
of stems, all year), HEATHER (a thin hiss close to the ground), GRASS (a
soft hiss in waves).

How one kind of tree differs from another in sound was not found
measured; only described. These six are my reading of the descriptions
and of the rule above.

### RAIN: and what it falls on

- How hard it rains is Weder's. The fall is 5 drops a second in drizzle
  to 3,000 in a downpour: the near ones each made, the far ones a bed of
  shaped noise.
- **Weder's own drops are the nearest drops.** Each trigger Weder gives
  out at DROPS is a drop heard close, so a patch that plays a note on
  DROPS plays it on a drop you can hear.
- A drop is a tap, and on water a bubble after it: a short tone that
  rises as it dies. A bubble's pitch goes by its size: one a millimetre
  in radius rings near 3.3 kHz, and a larger one lower.
- **ON** is its knob: as the place has it, or LEAF (a soft pat), EARTH
  (dull), WATER (taps and bubbles), SLATE (a hard tick with a low body),
  TIN (a sheet that rings), GLASS (a bright tick).
- **By the temperature.** Under 1 °C it snows: no drops, and while it
  falls the whole module is hushed, its top turned down and its birds
  fewer. From 1 to 3 °C it is sleet, half of each. In a thunderstorm's
  core there is hail: hard taps that bounce.
- **After rain** the leaves and eaves drip on, slowing over two minutes.

### THUNDER

Weder already decides each strike, how far off it is and when its rumble
comes. The sound follows Weder's, so the THUNDER jack and the thunder
heard agree.

- Near, under a kilometre: a crack, then a tearing, then the roll.
- Far: the roll alone, low and long (20 to 120 Hz, 4 to 15 seconds), in
  the shape Weder gives it.
- **FAR** is its knob: nearer or farther than Weder says, to twice
  either way.

### WATER

Which water is the place's; the menu can say otherwise.

- **A burn** is a crowd of bubbles, 20 to 2,000 a second, each a short
  rising tone between 400 Hz and 6 kHz, over a wash of noise where the
  water is white. It swells with the rain of the last three days, read
  from the record, and in a third day of hard frost it stills to the
  ticking of ice.
- **A drip** is a ditch, a gutter or a cave: single drops into water, at
  a pace that follows the last day's rain.
- **The sea on shingle** is a wave every 6 to 12 seconds, taller in a
  wind. Each is a rush up the beach and then the drag back: thousands of
  pebbles knocking, thinning as the water leaves.
- **The sea on sand** is the same wave with no pebbles: a hiss that
  fades.
- **FLOW** is its knob: a trickle to a spate, a flat calm to a heavy
  sea, on top of what the weather has done.

### BIRDS

One voice, many singers. The voice is a tone led along a line of pitch
and a line of loudness, note by note, with a second partial above it;
for the harsh birds (the rook, the gull, the corncrake) it is a train of
pulses through two band-passes. A species is a row of figures for that
voice and the rules of its song.

A species' row holds: the span of its pitch; its kinds of note (a
whistle, a slur up or down, a warble, a trill, a rattle, a coo); how
long a verse is, how long the wait, and whether a verse is said again;
its hours, counted from sunrise and sunset; its months; its places.

A **singer** is one bird with a seat: somewhere from left to right, and
near or far. **MANY** is the layer's knob, one singer to twelve.

What the birds do, from what was read:

- **The dawn chorus comes in order.** Robins and blackbirds begin before
  light, the song thrush about three quarters of an hour before sunrise,
  the wren early, and the chaffinch and the blue tit as much as a
  hundred minutes after the first.
- **The song thrush says each phrase two or three times**; the
  blackbird, low and fluting, does not repeat. The great tit swings
  between two notes. The chiffchaff says its two notes over and over.
  The wren is a loud fast burst. The cuckoo has two notes.
- **The robin sings in winter**, from January in the early morning. The
  chiffchaff comes in March, the cuckoo in the middle of April, the
  swift at the end of April, leaving by September.

And what is mine:

- A singer answers another of its kind in the gap between verses.
- Heavy rain and a wind over force 6 silence most of them; the song
  thrush and the blackbird sing on in light rain.
- **HUSH**, a jack: a trigger makes every bird fall silent, as when a
  hawk goes over, and come back one by one over half a minute.

The cast, twenty-one:

| Bird | Places | Hours | Months | Its song, in brief |
|---|---|---|---|---|
| Blackbird | wood, garden | from before light; again at dusk | February to July | low fluting verses, not repeated |
| Robin | wood, garden | first of all; and at night | all but high summer | thin, silvery, wistful in winter |
| Song thrush | wood, garden | early | January to July | each phrase two or three times |
| Wren | wood, garden, moor | early | all year | a loud fast burst with a trill in it |
| Great tit | wood, garden | morning | January to June | two notes, see-saw |
| Chiffchaff | wood | morning | mid-March to September | two notes, over and over |
| Wood pigeon | wood, garden, field | all day | all year | a five-beat coo |
| Cuckoo | wood, field, moor | all day | mid-April to June | two notes, the second lower |
| Tawny owl | wood, garden | night | autumn and winter most | a hoot and a quaver |
| Great spotted woodpecker | wood | morning | January to May | no song: a drum roll of under a second on dead wood |
| House sparrow | garden | all day | all year | one chirp, over and over, several birds at once |
| Swift | garden | evening most | May to August | thin screams from a party going over |
| Rook | field, wood | all day, loudest going to roost | all year | a flat caw, many together |
| Yellowhammer | field | all day | March to August | a run of quick notes and one long one |
| Skylark | field, moor, machair | from first light, all day | February to July | a stream without a stop, from overhead |
| Curlew | moor, shore | all day | moor in spring, shore in winter | a rising bubbling |
| Lapwing | moor, field, machair | day and dusk | March to June | a wheezing cry in two parts, tumbling |
| Red grouse | moor | dawn most | all year, most in spring | a cackle that slows to single barks |
| Herring gull | shore, garden | all day | all year | a long laughing call |
| Oystercatcher | shore, machair | day and night | all year | loud piping that quickens to a trill |
| Corncrake | machair | night most | May to July | two rasps, over and over, for hours |

The chaffinch and the blue tit, which the dawn's order names, are not in
the cast; the latest of these to begin at dawn stand in their place.

Most of that table is from memory and the descriptions on the wildlife
trusts' pages. The pitch of each bird, the length of its notes and its
exact months are not in it, because they were not found by search.

**How the figures are got** (the user's answer): before the build I
measure a few recordings of each bird for its pitch, the length of its
notes, its verses and its waits. I ask leave before each download, say
where each is from and under what licence, keep them out of the repo
and ship none. What goes into the module is the figures: a row of
numbers for each bird, not a sound. The months and hours are read from
the bird trusts' pages and the sources named.

Twenty-one birds on one voice is a wide cast to get right by numbers,
and I cannot listen. Each will be as true as its figures and no truer
until it is tuned by ear.

### INSECTS

- **Bees** pass: a buzz at the beat of their wings, a bumblebee near
  190 Hz and a honeybee near 230 Hz, rising and falling as they go by.
  By day from April to September, over 12 °C, dry, the wind under
  force 4.
- **Grasshoppers** sing in sun from June to September in FIELD, MOOR and
  MACHAIR: a rattle of up to seventeen scrapes in a burst of up to three
  seconds, and at half that pace when cold.
- **Midges** on MOOR and MACHAIR on still damp evenings from June to
  August: a thin whine, very close.
- **MANY** is its knob.

The midges' pitch and the months of all three are from memory.

## TUNE

One knob moves everything that has a pitch (the birds, the bubbles, the
whistles, the bees) an octave either way. It has no jack. Pulling the
place onto a scale was offered and turned down.

## What goes in and what comes out

| Jack | What it is |
|---|---|
| WIND, RAIN, LIGHT, TEMP (inputs) | In Weder's own volts. A cable here is used in place of what Weder says, so one thing can be taken out of Weder's hands |
| PLACE | A voltage that moves the PLACE knob, 10 V the whole of it |
| MANY | A voltage added to the birds' MANY |
| HUSH | A trigger: the birds fall silent and come back one by one |
| LEFT, RIGHT | The whole place, in stereo |
| WIND, TREES, RAIN, THUNDER, WATER, BIRDS, INSECTS (outputs) | Each layer alone. A layer with a cable here leaves LEFT and RIGHT |
| SONG | A trigger for each note of the nearest bird |
| PITCH | That note's pitch at 1 V/oct, three octaves down as it comes (the menu sets how many) |
| ENV | How loud the whole place is, 0 to 10 V |
| BROKE | A trigger when a bough breaks |

## Controls

| Control | What it does |
|---|---|
| PLACE | WOOD, GARDEN, FIELD, MOOR, SHORE, MACHAIR |
| TUNE | Everything pitched, an octave either way |
| WIDTH | One point to the whole width |
| LEVEL | The whole place |
| Seven LEVELs | One for each layer |
| OPEN, KIND, ON, FAR, FLOW, MANY, MANY | Each layer's own knob, as above |

In the menu: which water; how many octaves PITCH comes down; and, away
from Weder, the month and the hour.

## Screen

Three lines in the plugin's screen style: the place, with Weder's date
and hour; the weather in words ("RAIN ON LEAVES, FORCE 4 IN OAK"); and
who is singing ("BLACKBIRD ROBIN WREN").

## Panel

About 32 HP (480 px), dark, with the plugin's title and rule, drawn like
Weder so that the two read as one instrument. The screen is across the
top. Under it, the seven layers in seven columns of 3 HP, each with its
name, its light, its two knobs and its output at the foot on the bone
plate. At the right, a column for the place (PLACE, TUNE, WIDTH, LEVEL), the
seven inputs, and LEFT, RIGHT, SONG, PITCH, ENV and BROKE. A light by the title is lit while Weder is at its left.

## Away from Weder

With no Weder at its left it still plays. The four inputs are its
weather: nothing plugged is a still, dry day. The month and the hour are
in the menu (May and the morning, as it comes). So Weder's jacks can be
patched to it from across the rack, or an LFO can be its wind.

## By chance

Weder throws no dice: the same date gives the same weather, the same
drops and the same thunder. What this module adds to that is by chance
(the user's answer): which verse a bird sings and when it begins, where
each singer sits, the far drops of the rain, each leaf's tap, each
bubble in the burn, when a bee goes by. So the weather of a date is
always that date's, and the place under it is never twice the same.
Weder's own drops, heard as the nearest drops, and its thunder fall
where Weder puts them every time.

## What is its own, and what was looked at

Looked at, by searches only; no paper was opened:

- Rain as a tap and a ringing bubble, and streams as crowds of bubbles:
  Minnaert (1933), van den Doel (2005), Miklavcic and others (2004),
  Liu, Cheng and Tong. The idea is theirs; the figures here are not
  taken from them.
- The whistle of wind past a thin thing: the rule Windhearpe already
  uses.
- The Beaufort scale's signs on land.
- Birdsong from a model of the bird's voice box with two controls
  (Mindlin's group). Not used here: this draft's voice is a plain tone
  on two lines. It is a way to go further.
- The dawn chorus's order and the descriptions of the songs: the RSPB,
  the Woodland Trust, the Wildlife Trusts, the British Trust for
  Ornithology.
- Bees' wingbeats and the meadow grasshopper's song: as searches gave
  them.

What exists: a rain bed for VCV Rack (Ambivalent Instruments Rain), a
sweep (Bogaudio CHIRP), a plugin suite outside Rack of wind, rain,
thunder, a songbird and insects (xoxos Sounds of Nature), and patches. A
few searches found no module that plays a place from a weather record.
That is not to say none exists.

Its own: the place; the two paces; the cast by date, hour and weather;
Weder's drops as the nearest drops; the burn that swells with the
record's rain; the trees by kind and season; HUSH.

## Engine and tests

In `src/weder/`, beside Weder's own engine, with no Rack in it, and
tested as the others are:

- Each layer silent when it should be (no wind, no rain, the wrong
  month, the wrong hour, snow) and within its level at every corner of
  its knobs, at 44.1 and 96 kHz.
- The wind's rush rising in pitch and by the square in loudness; a
  whistle at its reckoned pitch; leaves beginning at force 2 and none in
  January; pine the same in January and July.
- Drops counted against Weder's rain; a near drop on every one of
  Weder's triggers; a bubble's pitch by its size; snow silent.
- Thunder's sound in step with Weder's THUNDER voltage.
- The burn swelling after three wet days and still after three of frost.
- Each bird inside its pitch span, its months, its hours and its places;
  the dawn order; the thrush's repeats; HUSH and the coming back.
- TUNE moving every pitched thing by the same interval.
- Chance: two runs differing, and a run from a fixed seed, which only
  the tests can set, coming out the same twice.
- Weder's longer days: ten times the knob, and a true day, against the
  clock; an old patch opening at what the knob says.
- In Rack: beside Weder with no cables; a cable overriding Weder; away
  from Weder; Weder stopped; a day of four seconds and one of ten
  minutes; each output leaving the mix.

## Limits to say plainly

- The weather is central England's whatever the place.
- At a short day the hours are not followed.
- None of it is a recording, and it will not fool a birdwatcher. It is a
  drawing of a place, not a photograph.
- The wind and the glass in Weder are reckoned, not recorded, and so
  then is the wind heard here.
- I cannot listen. Every range is a first value set by reckoning, and
  the birds above all will want an ear.

## Later, not in this draft

- More birds: the chaffinch, the blue tit, the swallow, the geese of
  winter.
- Frogs in a spring pond; bats as a detector hears them; the red deer's
  rut; a fox; seals.
- The tide by the moon, which Bede's arithmetic already has.
- Snow that lies, and muffles the days after.
- A second expander beside the first, for two places at once.
- More places: a marsh, a loch, a churchyard.
- The voice box model for the birds.

## Open

Nothing is left open from the ten questions (see **Decided**). One
bird, the tawny owl, is not measured (see **As built**).

## As built

Built on 2026-12-31 as drafted, with these differences and details.

**Where it is.** The module is `WederExpander` in `src/Weder.cpp`, beside
Weder, so the two can be tested together. Its engine is
`src/weder/Outdoors.hpp` and `.cpp` (the seven layers and the mix),
`src/weder/Birds.cpp` (the cast and the singers) and
`src/weder/Link.hpp` (what Weder tells it). Unit tests are
`test/test_outdoors.cpp`; Weder's own gained a test of the true day.

**What Weder gained.** Each flash now carries how far off its stroke is.
A day can last up to 86400 s; the menu's *A day lasts* is saved in the
patch as `dayScale`, a reset puts it back to what DAY says, and with a
clock patched it is not used. Once a sample, and only while the
expander is at its right, Weder writes down the wind in m/s (twice
WIND's own figure, so 8.5 V is a gale of 17 m/s), the rain, the
temperature, the light, the day of the year, the hour, each drop, each
stroke and its distance, the thunder's shape, the rain of the last
three days (times STORM's scale for rain) and whether all three had a
mean under -1 C. Weder's panel, jacks and voltages are unchanged.

**The panel** is 32 HP. The seven layers are in columns 42 px apart;
the place's four knobs are at the right with PLACE's jack under its
knob, MANY and HUSH beside it, and WIND, RAIN, LIGHT and TEMP under
those. The plate is one row under the layers and two at the right. The
link light is left of the title.

**The screen** gained a trace: the notes of the nearest bird over the
last twelve seconds, 300 Hz to 9 kHz, which is what SONG and PITCH give
out. The words line has the temperature. With the hours not followed it
says ALL ITS HOURS in place of the hour.

**Jacks.** A layer's output is mono, the mean of its two sides. With no
cable at RIGHT, LEFT is the mean of the two. RAIN's input is how hard it
rains, 0 to 10 V; Weder has no such output, and its RAINING gate there
is a downpour. With a cable at RAIN, Weder's own drops are not used.
WIND's input is read up to 12 V, 24 m/s. PITCH holds between notes.

**Away from Weder.** The menu has six hours: before dawn (45 minutes
before sunrise), dawn (20 after), morning (9), afternoon (14:30), dusk
(15 minutes before sunset) and night (two and a half hours after). The
temperature is the month's usual one, a little warmer by day; the light
is by the hour. There is no thunder. A Weder that sends nothing for
4096 samples (bypassed) is taken as not there.

**The place, where it differs from the table.** A garden's trees are
birch alone. A moor's rain falls on earth. A machair's falls on grass,
which has the leaves' figures. The shore's grass is the same grass as
the field's.

**The layers.** Wind: two band-passed rushes at 200 to 800 Hz, loudness
as the wind to the power 1.5, buffets over 10.8 m/s, three whistles for
3, 5 and 8 mm at a fifth of the speed over the thickness. Trees: leaves
are taps into four resonators a side, at a rate that goes as the square
of the wind over 1.6 m/s; twigs and needles are a band of noise at the
same reckoned pitch (5 mm for oak, 2.5 for birch, 1 for pine); a creak
over 10.8 m/s; a break over 17.2 m/s, about once in 45 s. Leaves open
from day 91 to 135, are full to 305, fall to 335, and are dry from 274.
Rain: far drops by chance up to 400 a second a side, near drops 3 to 43
a second, Weder's own drop in the middle; snow from 3 C down to 1 C;
hail within 20 s of thunder in rain over 0.55; drips for about a minute
after. Thunder: the roll is low-passed noise shaped by Weder's THUNDER;
a crack when the stroke, by FAR, is nearer than 0.35. Water: the burn's
bubbles are 20 a second at nothing to 3000 in spate; the sea's waves
are 6 to 12 s apart. Insects: bees at 190 and 230 Hz; grasshoppers at
5.5 scrapes a second at 18 C and half that at 13 C; midges at dusk.

**The birds.** MANY is seats. A seat is taken by a kind in proportion to
how much that kind sings now and how few of it are already seated, and
kept for one to four minutes. Sparrows, swifts, rooks and gulls are
several birds to a seat. Two of a kind that are not a flock wait for
each other. The nearest bird is the first seat. HUSH silences each for 5
to 30 s. Falling snow takes six tenths of them. The dawn order, in
minutes before sunrise: robin 75, blackbird 60, skylark 50, song thrush
47, wren and red grouse 40, cuckoo and curlew 30, wood pigeon 25, great
tit, lapwing, gull and oystercatcher 20, chiffchaff 15, yellowhammer
and rook 10; the sparrow 10 after and the swift 30 after.

**Which birds were measured.** Leave was given to download forty
recordings from Wikimedia Commons. Eighteen came before Commons began
to refuse, and a slower fetch brought the other twenty-two. The recordings
are not in the repository and nothing of them is in the module: only
figures taken from them, which are the 10th, 50th and 90th percentile
of the loudest pitch, the lengths of notes and gaps, the notes in a
verse and the wait between verses.

| Bird | Measured from | Figures used |
|---|---|---|
| Blackbird | *Common blackbird singing denoised.flac* (tinga, CC0) | 1.8 to 6.2 kHz, middle 2.2; notes 35 to 200 ms; 11 to a verse; verse 2.1 s; wait from 1.6 s |
| Robin | *European Robin XC503644* (Jochem Verweij, CC BY-SA 4.0), a noisy one | middle 2.7 kHz, top 6.0; notes 23 to 170 ms |
| Song thrush | *Song Thrush XC503633* (Jochem Verweij, CC BY-SA 4.0) | 2.8 to 3.2 kHz at its loudest; notes 46 to 180 ms; gap 52 ms |
| Wren | *Troglodytes troglodytes song.ogg* (Grantus4504, CC BY-SA 3.0) | 3.8 to 7.4 kHz; notes 23 to 70 ms; gap 35 ms; wait 4.7 s |
| Great tit | *Parus major song.ogg* (Vladi, CC BY-SA 3.0) | 3.5 and 4.7 kHz; notes 70 to 140 ms; gap 110 ms |
| Chiffchaff | *Common Chiffchaff XC571974* (Nikita Panfilov, CC BY-SA 4.0) | 3.9 and 5.2 kHz; notes 87 to 128 ms; gap 186 ms |
| Wood pigeon | *Columba palumbus birdsong.ogg* (Oona Räisänen, public domain) and *Ringeltaube (ruft).ogg* (Sleepytomcat, public domain) | 400 to 560 Hz; notes 100 to 330 ms |
| Cuckoo | *Common Cuckoo XC542432* (Benoît Van Hecke, CC BY-SA 4.0) | lower note 520 Hz; notes 100 to 190 ms; a second between calls |
| Woodpecker's drum | *Great Spotted Woodpecker drum.ogg* (CC BY-SA 3.0; its author is on its Commons page) | a roll of 0.53 to 0.6 s; 3 s and more between |
| House sparrow | *Passer domesticus tschilp call.oga* (Joseph Sardin, CC0) | 2.9 to 4.2 kHz; chirps of 170 ms |
| Swift | *Common Swift XC554033* (Luis Alvarez Menendez, CC BY-SA 4.0) | 5.5 to 6.4 kHz |
| Rook | *Грач в Лаздинае.ogg* (CC BY-SA 4.0; its author is on its Commons page) | 1.2 to 1.5 kHz; caws of 310 ms |
| Yellowhammer | *Yellowhammer XC481630* (Alexander Kürthy, CC BY-SA 4.0) and *Emberiza citrinella 514.ogg* (Barracuda1983, CC BY-SA 4.0) | 4.3 to 5.5 kHz, middle 4.8; notes 50 to 80 ms; gaps 30 to 46 ms; 8 and 13 to a verse |
| Skylark | *XN Alauda arvensis.ogg* (Guido Gerding, CC BY-SA 3.0) | 2.7 to 4.8 kHz, middle 3.8; gaps about 40 ms |
| Curlew | *Eurasian Curlew XC466469* (Pascal Christe, CC BY-SA 4.0) and *XN Numenius arquata.ogg* (Guido Gerding, CC BY-SA 3.0) | 1.5 to 2.2 kHz, middles 1.7 and 1.8 |
| Lapwing | *Northern Lapwing XC436942* (Joost van Bruggen, CC BY-SA 4.0) and *Northern Lapwing XC247886* (Horsto, CC BY-SA 4.0) | one at 2.8 to 3.8 kHz, the other at 1.3 to 2.4: between them what the row had, which is kept |
| Red grouse | *Red Grouse (Lagopus lagopus) (W1CDR0001407 BD28).ogg* (CC BY-SA 4.0; its author is on its Commons page) | 400 Hz to 1.4 kHz, middle 650 Hz; notes 30 to 100 ms; gap 41 ms |
| Herring gull | *BioAcoustica Lyme Gulls.flac* (CC BY 3.0; its author is on its Commons page) and *European Herring Gull XC488995* (Marie-Lan Taÿ Pamart, CC BY-SA 4.0) | 0.9 to 1.6 kHz, middles 1.2 and 1.3; notes about 160 ms; gaps 100 to 220 ms |
| Oystercatcher | *Eurasian Oystercatcher XC503632* (Jochem Verweij, CC BY-SA 4.0) and *Oystercatcher.ogg* (public domain) | 2.7 to 3.5 kHz, middles 3.0 and 3.3 |
| Corncrake | *Corn Crake XC562718* (Robert Petersen, CC BY-SA 4.0) | 4.4 to 6.3 kHz, middle 5.4; rasps of 180 to 220 ms; gaps 320 to 450 ms |

Four more were measured and set aside, because the analyser found
little song in their first ninety seconds: *Common Blackbird XC436361*,
*European Robin XC436940*, *Song Thrush XC432917* and *Great Tit
XC568273*.

A second recording of three birds already measured agrees with the
first and changed nothing: the wren (*Eurasian Wren XC513761*, Yann
Geshors, CC BY-SA 4.0) at 5.9 to 7.8 kHz, the swift (*Mauersegler.ogg*,
Jugrü, CC BY-SA 3.0) at 5.1 to 6.4 kHz and the rook (*Corvus
frugilegus.ogg*, Vladi, CC BY-SA 3.0) at 1.3 to 1.8 kHz. Four more were
of no use: *Cuculus canorus song.ogg*, *Great Spotted Woodpecker
XC542957*, *House Sparrow XC433158* and *Eurasian Skylark XC528350*
had too little of the bird's own sound for the analyser to find.

How each of these birds' verses is built was not changed by the
measuring, only the pitches and lengths that the verse is made from.
For the curlew, gull and oystercatcher the row's low and high are set
so that the notes the verse makes from them land where the recordings'
pitches are, which is not the same as the measured span.

**Not measured:** the tawny owl. Its two recordings (*Tawny Owl
XC493358*, Alvaro Ortiz Troncoso, and *Tawny Owl XC534183*, Antonio,
both CC BY-SA 4.0) have their loudest sound at 2.4 to 3.3 kHz, which is
not a hoot's pitch, and too little under 1 kHz to measure. Its hoot is
from written descriptions and from memory, and is the least sure figure
among the birds. For every bird, how a verse is built, its months, its
hours and what weather silences it are from descriptions, not
measurements.

**Levels.** A layer's LEVEL and the place's are (knob / 0.7) squared, so
0.7 is as made and full is twice that. Every output is held inside
12 V. By the unit test's figures at the knobs as they come, in volts
rms at LEFT with the peak after: a wood on a May dawn 0.66 and 4.2; a
wood in a breeze at a July noon 0.77 and 4.7; a wood in an October gale
2.3 and 11.6; heavy rain in a June wood 1.2 and 6.7; a garden under a
thunderstorm 1.6 and 12; a shore in a fresh wind 0.9 and 5.8; a moor
after three wet days 1.4 and 7.2; a field at a hot July noon 0.5 and
4.4; a machair at a June dusk 0.4 and 3.0.

**Chance.** The dice are seeded from Rack's own when the module is made
and when it is initialised. Only the tests set a seed.

**Checks.** 153 unit checks of the engine and 229 of Weder's (which
include the true day and the stroke's distance); in Rack, 43 checks of
the expander with a Weder at its left and away from it, and 58 of
Weder. Ten seconds of the place take 70 ms to make on this machine,
0.7 per cent of a processor.

**Not done.** TUNE does not move the leaves, the rain's taps or the
thunder, which have no pitch to speak of. There is no thunder away
from Weder. I cannot listen: every check above is by numbers, and
every range is a first value.
