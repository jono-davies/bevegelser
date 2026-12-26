# Bede: spec

A source of rhythms for the Raskeld Modular plugin. Each day has its own set
of four related rhythms, worked out from the calendar by arithmetic and not
by dice: the day of the week, the day of the moon, the month of the old
English year and the length of the day. Tomorrow's are different, and
anyone with the module has the same ones on the same day. It makes gates for
other modules to sound; it makes no sound of its own.

What the user asked for is under **Decided**. Everything else was a proposal
of mine, which the user said to build as drafted. It is built; what was
built, and where it departs from the draft, is under **As built**. What is
unsettled is under **Open**.

## Decided

On 2026-12-25, in the user's words:

> the next idea I have which is based on the Pet Rock eurorack module which
> I use loads, I'd love a similar source of related, unique rhythmns,
> perhaps based off some sort of pagan calendar or something where we can
> get a source of unique mathematical outputs which can give us different
> rhythmns.

And, after I had looked at how Pet Rock works and put first thoughts:

> Draft the rhythm spec, call it bede

And to the draft, the same day: "Build it".

So: the name is **Bede**; it is a source of rhythms that are related to one
another and unlike any other day's; and they come from a calendar's own
arithmetic. Two things I asked were not answered and are still open: what
the user values most in Pet Rock in use, and whether a patch should keep its
day or always play today's (Open 1 and 2).

## What it is modelled on, and what is its own

**Pet Rock** (Jonah Senzel; [the maker's site](https://www.petrock.site/),
[the repository](https://github.com/jsenzel1/petrock)) is where the wish
comes from. As far as I could read it: a clock chip gives the date, the date
seeds an ordinary random generator at midnight, and so every unit has the
same two rhythms, A and B, for the day. A table of the moon's phases sets
how long the patterns are and how A and B stand to each other, and one of
four ways of making a pattern is in force from each new moon to the next.
It has no controls. The site gives its licence as CC BY-NC-SA.

What is taken from it is only what the user asked for: a rhythm for the day,
the same for everyone, parts that are related, the moon and the month
shaping them, and next to nothing to set. Nothing of its code, its tables,
its four ways of making a pattern, its name or its panel is used. There is
no random generator in Bede at all.

**Bede** (died 735) wrote *De temporum ratione*, The Reckoning of Time, at
Jarrow. Its fifteenth chapter is the only account there is of the months the
English kept before they were Christian. What follows is from that chapter
as it is given in translation on the pages I read
([Pearse on Giuli](https://roger-pearse.com/weblog/2012/01/20/bede-on-yule),
[Pearse on Eostre](https://tertullian.org/rpearse/bede_on_eostre.htm),
[Wikipedia on the Germanic calendars](https://en.wikipedia.org/wiki/Germanic_calendar)):

- The months went by the moon. The year began on 25 December, on a night
  called Modranecht.
- There were twelve, and two pairs shared a name: Giuli (December and
  January, one before the day the sun turns back and one after) and Litha
  (June and July). In a year of thirteen moons the extra one was put in
  summer, three months were then Litha, and the year was called Thrilithi.
  Bede does not say how they knew when to add it.
- The year had two seasons, summer and winter, and winter began at the full
  moon of Winterfilleth.
- What he says the names mean:

| Bede's name | Old English, as usually written | Roman month | Why, by Bede |
|---|---|---|---|
| Giuli | Æfterra Geola | January | After the day the sun turns back |
| Solmonath | Solmonað | February | The month of cakes, offered to the gods (doubted since; perhaps mud) |
| Hrethmonath | Hreðmonað | March | For the goddess Hretha |
| Eosturmonath | Eosturmonað | April | For the goddess Eostre |
| Thrimilchi | Þrimilce | May | The cattle were milked three times a day |
| Litha | Ærra Liða | June | Gentle, navigable: calm breezes and a smooth sea |
| (Thrilithi) | Þriliða | the thirteenth | The third Litha |
| Litha | Æftera Liða | July | As June |
| Weodmonath | Weodmonað | August | The month of weeds |
| Halegmonath | Haligmonað | September | The month of sacred rites |
| Winterfilleth | Winterfylleð | October | Winter's full moon |
| Blodmonath | Blotmonað | November | The month of sacrifices: cattle for slaughter were consecrated |
| Giuli | Ærra Geola | December | Before the day the sun turns back |

The rest of the book is how to reckon: the week, the moon's age, full months
of thirty days and hollow ones of twenty-nine, the cycle of nineteen years
in which seven have a thirteenth moon, and how long the day is at each
latitude. Those are the numbers Bede the module uses.

**The evenest spread** of so many hits over so many steps is an old piece of
arithmetic, in music since
[Toussaint's paper of 2005](https://cgm.cs.mcgill.ca/~godfried/publications/banff.pdf)
on what are called Euclidean rhythms. It is the one rule of pattern-making
here.

**What is its own:** that the patterns are the calendar's numbers and not
dice seeded by them; four wheels, one for each cycle, each turned by the
cycle above it; the customs of the months; the meetings of the wheels as
outputs; the day as voltages; and that the day can be stepped through.

## The reckoning

Everything is worked out from the civil date alone (the computer's own, by
its own time zone): no time of day, no place, nothing random. So it is the
same for everyone whose calendar shows the same date.

| Number | What it is | How |
|---|---|---|
| **The day of the week** | 1 Sunday to 7 Saturday, as Bede counts them | From the date |
| **The day of the moon** | 1 on the day of the new moon, to 29 or 30 | From the mean moon: a new moon every 29.530588853 days, counted from the one of 6 January 2000 (18:14 by Greenwich). The first day of a moon is the day, by Greenwich, that its new moon falls on |
| **The moon's length** | 30 (full) or 29 (hollow) | The days from this moon's first to the next one's |
| **The month** | 1 to 12 or 13 | The first month, Æfterra Geola, is the first moon whose first day is after 21 December; the moon before it, which the solstice falls in, is Ærra Geola, the last. A year with thirteen has Þriliða as its seventh |
| **The year's moons** | 12 or 13 | Counted |
| **The golden number** | 1 to 19 | The year's place in the cycle of nineteen: the year's number, divided by 19, the remainder and one. The year takes the number of the January it begins in or just before |
| **The hours of light** | 7 to 17 | From sunrise to sunset at Jarrow (54.98° north), by the sun's height in the year, to the nearest hour |

The moon is the mean moon, so its day can be one out from an almanac's; the
true moon is a few more terms and is under Later. The rule for the first
month is mine: Bede gives the names and the season of the extra month but
not the rule. By this reckoning seven years in every nineteen have thirteen
moons (2028, 2031, 2033 and 2036 are the next), which is as the cycle has
it.

**The day this was drafted and built,** by the engine: Friday 25 December
2026 is the sixth day of the week, the seventeenth day of a hollow moon of
twenty-nine (new on 9 December), in Ærra Geola, the twelfth month of a year
of twelve; the golden number is 13; there are seven hours of light at
Jarrow. By Bede it is also the night the old year ended.

## The four wheels

Each lane is a wheel: a ring of steps, some of them hits. A clock pulse
moves it one step; on a hit the pulse goes through to the lane's output, as
long as the clock's own pulse.

A wheel has three numbers, and one rule. **Steps**: how long it is.
**Hits**: how many of the steps sound, spread as evenly as they will go,
the first on the first step (step *i*, counting from nothing, is a hit when
*i* × hits, divided by steps, leaves a remainder less than hits). **Turn**:
how many steps on from the first it is read from.

Each wheel is one of the calendar's cycles. Its steps are the cycle's
length, its hits are what that cycle has to say about today, and it is
turned by the cycle above it:

| Lane | Steps | Hits | Turned by |
|---|---|---|---|
| **DAY** | 24, the hours | The hours of light: 7 at midwinter to 17 at midsummer | The day of the week |
| **WEEK** | 7, the days | The day's number in the week: 1 on Sunday to 7 on Saturday | The day of the moon |
| **MOON** | 30 or 29, this moon's days | As full as the moon: none on the day of the new moon, one more each day to 15 at the full (14 in a hollow moon), and back | The month, and then by the day of the moon as well (see As built) |
| **YEAR** | 12 or 13, this year's moons | The light of the year: 1 in the Geola months, one more each month to 6 or 7 in the Litha months, and back | The golden number |

(Each turn is the number less one, and goes round the wheel as often as it
must.)

So today: DAY has 7 hits in 24, turned 5, which is
`..x...x..x...x..x..x...x`; WEEK has 6 in 7, turned 2, which is `xxxxxx.`;
MOON has 13 in 29, turned 27; YEAR has one hit in 12.

What this gives:

- **Every day differs from the last** in at least WEEK and MOON, and in how
  DAY is turned. The four together do not come round again for years.
- **A lane is also something that can be learnt:** Sunday's WEEK is always
  one hit in seven, the full moon's MOON is always every other step. What
  differs is how they are turned and what they are heard against.
- **The lanes are related** by being turned by one another, and by their
  lengths: 7 against 24 against 29 or 30 against 12 or 13 never line up for
  long, and each can be clocked at its own rate.
- **The seasons can be heard.** Midwinter is sparse and midsummer full, in
  DAY and YEAR; MOON is silent at the new moon and fullest at the full.
- **A year of thirteen moons sounds it:** YEAR is thirteen steps long all
  that year.

## The customs of the months

The month names the manner the wheels are read in. Where Bede gives a
reason for a month's name that can be made into a rule, it has a custom of
its own; the others are read plainly. A "pass" is once round a wheel, and
each wheel counts its own.

| Month | Custom | What it does |
|---|---|---|
| Ærra Geola, Æfterra Geola | **TURN** | The sun is turning. Each time a wheel comes round it is turned one step further: backwards before the solstice, forwards after. The four drift against each other, each at its own pace |
| Þrimilce | **THRICE** | Three milkings a day. Every hit of DAY is three short ones in the step, timed from the clock |
| Weodmonað | **GROW** | Weeds. Each pass a wheel gains a hit, in the middle of its widest gap, until it has half as many again as its own; then it is cut back |
| Blotmonað | **CULL** | The slaughter. Each pass a wheel loses a hit, the last first, down to one; then all are back |
| Ærra Liða, Þriliða, Æftera Liða | **CALM** | A smooth sea. Nothing changes from pass to pass |
| Solmonað, Hreðmonað, Eosturmonað, Haligmonað, Winterfylleð | plain | As CALM. I found no rule in a goddess, a cake or a rite that was worth having, and would sooner leave a month plain than force one |

GROW is a build-up, and one of Pet Rock's ways of making a pattern builds
up too, in its own way; the rule here (a hit into the widest gap, by
arithmetic) is not its rule.

## What goes in and what comes out

In:

| Jack | Takes |
|---|---|
| CLOCK, one for each lane | A pulse moves that wheel a step. Each is fed by the one to its left when it has no cable, so one clock moves all four, and each can have its own |
| RESET | Every wheel back to its first step, and every custom to its start |
| PREV, NEXT | A trigger at each does what its button does |

Out:

| Jack | Gives |
|---|---|
| DAY, WEEK, MOON, YEAR | Each lane's gates |
| ANY | High when any lane's gate is |
| MEET | High when two or more are at once: where the cycles meet, as Easter is where the week, the moon and the sun do |
| MOON CV | 0 V at the new moon to 10 V at the full |
| SUN CV | 0 V at midwinter to 10 V at midsummer, by the hours of light |
| NEW DAY | A trigger when the day changes |

## The day

- **It follows today.** At midnight by the computer's clock the day
  changes. A wheel takes up the new day when it next comes round to its
  first step, so no pattern is cut short; NEW DAY fires at midnight itself.
- **PREV and NEXT** step to the day before and the day after, and the
  module then stays on that day: the screen says HELD and gives the date. A
  slow clock at NEXT walks through the calendar, a new set of rhythms each
  time.
- **TODAY** goes back to today and follows it again.
- **The patch keeps** whether it is held and, if it is, which day. A patch
  that follows today sounds different tomorrow; that is the point of it,
  and holding is there for a piece that must stay as it was made.

There is nothing else to set: no knobs.

## Screen

Drawn as the wheels in a medieval reckoner's book are: four rings, one
inside another, MOON outermost, then DAY, YEAR and WEEK, each with a mark
for every step, the hits filled, and the step now sounding in red. Beside
it, in words: the month in Old English, the day of the moon, the day of the
week by its Old English name (Sunnandæg to Sæternesdæg; these are not from
Bede), the golden number in Roman numerals, the custom in force, the civil
date, and HELD when it is.

## Panel

About 16 HP *(a guess)*, in the house style: the screen across the top;
PREV, TODAY and NEXT under it with their two jacks; a row of the four
clocks and RESET; the nine outputs on a bone plate. No picture behind it
unless the user has one. The subtitle is to choose: "Rhythm Reckoner" is my
offer.

## Engine and tests

The engine in `src/bede/` with no Rack code, in two parts. The reckoning:
given a date it gives the numbers above. The wheels: given those numbers,
the clocks and RESET, it gives each lane's gate, to the sample. The module
reads the computer's date away from the audio thread and hands it over.

To test:

- the day of the week for dates that are known;
- the day of the moon against an almanac's new moons, for a list of dates
  across a century, never more than a day out;
- that every moon is 29 or 30 days and every year 12 or 13 moons, that
  seven years in each nineteen have thirteen, and that the solstice always
  falls in Ærra Geola;
- the hours of light at the solstices and equinoxes;
- that a wheel has exactly its hits, evenly spread, and that a turn only
  turns it;
- each lane's steps, hits and turn for a list of days worked by hand;
- each custom, pass by pass, and that it comes back to where it began;
- the clocks, each fed from its left; RESET; ANY and MEET;
- that a new day is taken up at a wheel's first step and not before;
- the same date in, the same gates out, every time; and no date, however
  silly, that gives anything but a pattern;
- then a self-test in Rack, as the others have.

## As built (2026-12-25)

Built as drafted, in `src/bede/` (the reckoning and the wheels),
`src/Bede.cpp` (the module) and `res/Bede.svg`. 16 HP (240 px); the subtitle
is "Rhythm Reckoner". Tags: Clock modulator, Sequencer.

**Where it departs from the draft, and why.** All of these are mine.

- **The first day of a moon is the day its new moon falls on.** The draft
  took the moon at noon, which made the first day the day *after* a new moon
  that fell in the afternoon. Tried against fifteen new moons nobody doubts
  (fourteen eclipses of the sun from 1999 to 2027, and the new moon the
  count starts from), the rule as built puts nine on the first day of the
  moon and the rest one day either side; that is as near as a mean moon
  gets. It moves some of the draft's dates a day: this moon began on
  9 December and is hollow, and the years begin on 30 December 2024,
  18 January 2026, 7 January 2027, 28 December 2027 and 15 January 2029.
- **MOON is turned by the day of the moon as well as by the month.** By the
  draft the third day of a moon and the twenty-ninth had the same wheel,
  since both have two hits and the month is the same: the waning moon was
  the waxing one over again. Now it is turned by the month's number and the
  day's together (each less one), so no two days of a moon have the same
  MOON, and through 2027 no two days have the same four wheels.
- **NEW DAY fires whenever the day changes,** at midnight and also at PREV,
  NEXT and TODAY, so that a clock at NEXT gives a trigger with each new set.
  It does not fire when a patch is loaded.
- **The reckoning is kept to 1600 to 2399.** A day outside that is the
  nearest day inside it.

**What the draft left to the building.**

- **THRICE** needs the clock's pace, so it starts at the second pulse: each
  hit of DAY is then three gates, each a sixth of the time between the
  clock's last two pulses, with a sixth between them. Before the pace is
  known, or with a clock slower than ten seconds a pulse, a hit is one gate.
- **GROW** lets in half as many hits again as the wheel has, rounded down
  but one at least, and no more than there is room for. Each goes in the
  middle of the widest gap, the earliest such gap, and the later of two
  middles. A silent wheel stays silent.
- **CULL** takes the last hit in the wheel first, one more each pass, and
  never the last one left.
- **TURN** comes back to where it began after as many passes as the wheel
  has steps.
- **RESET** also gives every wheel the day at once. A clock pulse that
  comes within a millisecond before a reset is taken as the first step, so
  a clock and a reset sent together do not lose it.
- **SUN CV** runs from 6.90 hours of light (0 V) to 17.10 (10 V), the least
  and most this reckoning gives at Jarrow. **MOON CV** is 0 V on the first
  day and climbs evenly to the middle of the moon and back.
- **The computer's date** is asked for by the panel as it is drawn (twice a
  second or so) and when the module is made, never in the audio thread. So
  a Rack run with no window keeps the day it started on.
- **The screen** has the moon itself in the middle of the rings, lit from
  the right as it waxes and the left as it wanes, and a small red mark over
  a wheel that has a new day waiting for its first step. The words are the
  month, the weekday, the day of the moon and its length, the month's
  number in the year's moons, the golden number, the custom and the date.
  In the module browser it shows 25 December 2026, the day it was made.
- **The panel** has the outputs on two plates: the four lanes, ANY and MEET
  on one, and MOON CV, SUN CV and NEW DAY on another under it, beside the
  mark.

**A light for each output that fires** (asked for on 2026-12-25, after the
first build: "show a light when a trigger is sent for each of the 5 trigger
outputs"). Seven outputs fire, not five (the four lanes, ANY, MEET and NEW
DAY), so each of the seven has a red light at its shoulder; the two
voltages have none. A light comes on at once and fades over a twentieth of
a second or so, so NEW DAY's millisecond is seen. Which five were meant was
asked and is not yet answered.

**What was checked.** The engine's tests (`make -C test bede`, 78 checks):
the days of the week for known dates; the new moons above; every moon 29 or
30 days and every year 12 or 13 moons across 1900 to 2100, 74 of those 201
years with thirteen and any nineteen together with seven, give or take one;
21 December always in Ærra Geola and the year beginning between 22 December
and 20 January; the months in their order in a year of twelve (2026) and of
thirteen (2028); the hours of light (6.90 at midwinter, 17.10 at midsummer,
12 at the equinoxes); that a wheel of any size has exactly its hits, no gap
more than a step longer than another, and that a turn only turns it; the
wheels of this day and others; each custom pass by pass; clocks, RESET, ANY
and MEET to the sample; a new day taken up at the first step; and three
thousand rounds of clocks, resets and days from anywhere. In Rack, the
module's self-test (24 checks): following today, one clock feeding all four,
a clock of a lane's own, RESET, the buttons and their jacks, midnight, the
voltages, THRICE and TURN, and a held day saved and loaded.

**What was not.** How it plays: the checks are by numbers. The mean moon was
tried against fifteen new moons, not a full almanac. Nothing was tried on
Windows or Linux, where the date is read the same way but was not run.

## Later, not in the first version

- The true moon, so that the day of the moon is the almanac's.
- The light at another latitude than Jarrow's.
- A date typed in from the menu.
- The hour of the day turning the DAY wheel.
- Customs for the plain months, if any are found worth having.
- The tides, which Bede tied to the moon before anyone.

## Open

All of this is mine and unconfirmed, apart from what is under Decided.

1. **What matters most in Pet Rock in use.** If it is two parts and no
   more, four lanes and two meetings are too many; if it is not knowing
   what the day will bring, a lane that can be learnt is the wrong thing.
2. **Following today, with HELD for keeping a day,** and that a patch that
   follows sounds different tomorrow.
3. **No dice at all.** The patterns are the evenest spread and nothing
   else, so they are tidy where Pet Rock's are rough. A rule that pushes
   hits off their even places, by the date, would roughen them.
4. **Four lanes and what each takes from the calendar:** the lengths (24,
   7, 29 or 30, 12 or 13), what sets the hits, and the chain of turns
   (MOON's by the day of the moon as well as the month).
   WEEK is all seven on a Saturday; DAY is seventeen in twenty-four at
   midsummer.
5. **The customs:** five, for seven months, and five months plain.
6. **The reckoning's own rules:** the mean moon, its first day, 21 December for the
   solstice, where Þriliða goes, the hours of light at Jarrow and nowhere
   else, and a year that begins at a new moon and not on Modranecht.
7. **The civil date and no time zone in the arithmetic,** so two people
   either side of midnight are a day apart.
8. **A new day is taken up at a wheel's first step.**
9. **PREV, NEXT and TODAY,** and no knobs.
10. **ANY and MEET; MOON CV, SUN CV and NEW DAY** (which fires at PREV,
    NEXT and TODAY as well as at midnight).
11. **The screen as four rings,** and the words in Old English.
12. **The subtitle,** and the size.
