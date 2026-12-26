# Stefn: spec

A speaking machine for the Raskeld Modular plugin. Text is typed on its
panel and spoken by a formant synthesiser when it is triggered: a buzz and a
hiss through a mouth of four resonators that move from sound to sound. It is
meant to sound like a machine. It can speak in time, a syllable to a
trigger; it can be pitched from 1 V/oct; and any other sound can be put
through its mouth in place of the buzz, which makes it a vocoder that needs
no microphone. (Old English *stefn*: voice.)

What the user asked for is under **Decided**. Everything else is a proposal
of mine, which the user said to build. What was built is under **As
built**.

## Decided

On 2026-12-26, in the user's words:

> The other thing on my mind is vocal synthesis, vocoder, robotic speech
> etc. For some of my more industrial tinged work I'm interested in the idea
> of being able to write text and trigger it's synthesis, how doable is
> that? I don't want it to sound human necessarily.

I said it was very doable as the plugin's own formant synthesiser, with
letter-to-sound rules of its own and a phonetic spelling to correct them,
and put these twists: it speaks in time, pitch for each syllable from
V/oct, a carrier input, character controls and faults, gates for syllables
and words, and several phrases chosen by CV. The answer:

> Draft it

To the draft, which asked four things (the name, whether to write the
reading rules afresh, how digits are read, and whether a step is a syllable
or a word), the answer was:

> Stefn, build it

So the name is Stefn, and the other three are as I had them: the rules are
written afresh, digits are named one at a time, and a step is a syllable,
with a switch for a word.

## What it is its own, and what was looked at

Everything in it is to be written for this plugin: the rules that read
English, the table of sounds, and the synthesiser. None of the following is
to be copied:

- **SAM** (Software Automatic Mouth, 1982) and its C port. The port has no
  licence and its author says the copyright is unresolved, so it could not
  go in a GPL plugin in any case.
- **eSpeak NG**, **Klatt's synthesiser** as code, and the speech modes of
  other makers' modules.
- **NYSTHI S.A.M.**, **docB SpeakerPro** and **Frozen Wasteland Vox
  Inhumana**, which are the speech modules already in the VCV Library. None
  was looked at beyond its description.

What is used is what is public knowledge about speech: that a voice is a
source through resonances; the usual names for the sounds of English (the
ARPAbet's two-letter codes); measured formant frequencies of English vowels,
which are facts and have been published since the 1950s; and the idea,
published by the US Naval Research Laboratory in 1976, of reading English by
a table of letter-to-sound rules with a context either side. The rules
themselves are to be written afresh (see **Open**, 2).

## From text to sounds

### The text

One text field, of several lines. **Each line is a phrase.** Up to sixteen
lines are used; a blank line is skipped. The text is kept with the patch.

Within a line:

| Written | Read as |
|---|---|
| Words | By the rules below |
| `,` `;` `:` `-` between words | A short rest: one syllable's time in free speech, one step when stepped |
| `.` `!` `?` | A longer rest, of two; `?` also turns the pitch up at the end when INTONE is up |
| Digits | Named one at a time: `101` is "one zero one" |
| A letter on its own, or letters with dots (`S.O.S`) | Named: "ess oh ess" |
| `[ ... ]` | Sounds spelt out, by their codes, with spaces between: `[R AE S K EH L D]`. A `/` inside divides syllables where the machine would not; without one it divides them itself |
| Anything else | Ignored |

The spelt-out form is how a word the rules get wrong is put right, and how
names and words that are not English are said.

### The sounds

Thirty-nine, by their usual codes:

- Vowels: IY IH EH AE AA AO AH UH UW ER, and the unstressed AX
- Diphthongs, which move from one place to another: EY AY OY AW OW
- Stops: P B T D K G. Affricates: CH JH
- Fricatives: F V TH DH S Z SH ZH HH
- Nasals: M N NG. Liquids and glides: L R W Y

### Reading English

Two steps, both in a table that can be read and corrected in one place:

1. **A list of exceptions**, about two hundred of the commonest words whose
   spelling does not say how they sound (the, of, one, two, was, said, are,
   you, do, who, their, ...). A word found there is done.
2. **Letter-to-sound rules.** Each rule is: these letters, with this before
   them and this after, are these sounds. The contexts can name a letter, a
   vowel, a consonant, one or more consonants, a word's start or end, and a
   few common endings (-e, -ed, -es, -ing, -ly). The word is read left to
   right; at each place the first rule that fits is used and reading moves
   on past the letters it took. A few hundred rules.

It will get some words wrong, perhaps one in ten. That is expected, and the
spelt-out form is the remedy. The panel shows what it made of the phrase
(see **Screen**), so a wrong word is seen as well as heard.

### Syllables

Each vowel or diphthong is the heart of a syllable. The consonants between
two vowels go to the second syllable as far as they make a cluster English
begins words with (`str`, `pl`, `kw` ...), and the rest stay with the first.
Words do not share syllables.

Worked example: `Raskeld is here.` is read `R AE S K EH L D`, `IH Z`,
`HH IY R`, then a long rest: four syllables (RAS, KELD, IS, HERE), three
words.

## The voice

### Source

- **Buzz:** a band-limited pulse at the pitch, with a soft roll-off, for
  every voiced sound.
- **Hiss:** noise, for the fricatives, the breath after a stop, and for
  everything when whispering. Voiced fricatives (V, Z, ZH, DH) use both.
- **CARRIER:** with a cable here, what comes in takes the place of the
  buzz. The hiss is still the machine's own, so that S and T can be heard
  whatever the carrier is.

### Mouth

Four resonators side by side, each with a frequency, a width and a level,
summed. Every sound has a target for each (two for a diphthong, which moves
between them over its length), how much buzz and how much hiss it takes, and
a usual length. Nasals add a low murmur and take the first resonator down.
A stop is a silence, then a burst of hiss shaped by where in the mouth it is
made, then for P, T and K a little breath.

Between one sound's targets and the next the resonators glide; how fast is
SLUR. The table of targets is written for this module from published
measurements of English vowels and from the usual descriptions of the
consonants, and the spec will record which figures came from where.

### Controls

Each knob has a CV jack under it (0 to 10 V covers the knob, added to it).

| Knob | What it does |
|---|---|
| RATE | How fast it speaks when it is left to itself: a quarter of usual to four times. Stepped, it is how long a syllable's consonants take |
| PITCH | The buzz's pitch, 40 Hz to 400 Hz. V/OCT is added to it and followed all the time, so a sequencer gives each syllable a note and a slew gives a slide |
| THROAT | Moves every resonance up or down together, 0.6 to 1.6 times: a giant at one end and something small at the other |
| BREATH | From all buzz to all hiss: a whisper at full |
| INTONE | At nothing, a monotone. Turned up, the pitch falls through a phrase, drops at a full stop and rises at a question mark |
| SLUR | How the mouth moves between sounds: at nothing it jumps, hard and mechanical; at full it never quite arrives |
| STUTTER | The chance that a syllable catches: its first sound is said two to four times before it gets out |
| GRIT | The mouth moves in fewer and coarser steps, as the speech chips of the 1980s did, and the output loses rate and depth with it |

## Playing it

Two ways, which can be mixed:

- **SPEAK** (a trigger): says the whole phrase from its start, at RATE. A
  trigger while it is speaking starts it again.
- **STEP** (a gate): says the next syllable. The syllable's first
  consonants are said at once, its vowel is **held for as long as the gate
  is high**, and its last consonants follow when the gate falls. A short
  trigger gives the vowel its usual length. So a sequencer's gate lengths
  are the phrasing. A rest in the text takes a step and says nothing.
  - A switch, **SYLLABLE / WORD**, makes a step a whole word instead, said
    at RATE.
- **RESET** (a trigger): back to the phrase's first syllable.
- **LOOP** (a latch): at the end of the phrase, start again at the next
  step; off, it stays silent until RESET, SPEAK or a new phrase.
- **PHRASE** (a knob with a CV jack, and a **NEXT** trigger input): which
  line. A new phrase is taken up at the next SPEAK, or at the next step
  after the one in hand has ended, so no word is cut.

| Output | |
|---|---|
| OUT | The voice, mono |
| SYL | A gate, high while a syllable's vowel sounds |
| WORD | A gate, high while a word is being said |
| END | A trigger when the phrase's last sound has finished |
| MOUTH | How open the mouth is, 0 to 10 V, from the first resonance: closed on M, wide on AA. To open a filter somewhere else along with the words |

The lights: one at each of SYL, WORD and END.

## Screen

The text field takes most of it, in the plugin's lettering, with the line
that is the phrase marked and typed into directly. Under it, one line of
**what it read**: the phrase as sounds, divided into syllables, with the
syllable being said in red. This is where a misread word is noticed and
where the codes for spelling one out are learnt.

## Panel

About 24 HP, in the house style: the screen across the top; the eight knobs
in a row with their CV jacks under them; PHRASE with its CV, NEXT, SPEAK,
STEP, RESET, V/OCT and CARRIER; the SYLLABLE / WORD switch and LOOP; and on
the bone plate OUT, SYL, WORD, END and MOUTH. Subtitle: SPEAKING MACHINE.
The size is a guess until it is laid out.

## Engine and tests

No Rack code in either part:

- `src/stefn/Text.hpp`, `.cpp`: the exceptions, the rules, digits and
  letters, the spelt-out form, and the division into syllables. Text in, a
  list of phrases out, each a list of syllables of sounds.
- `src/stefn/Voice.hpp`, `.cpp`: the table of sounds, the source, the mouth,
  and the player that is given SPEAK, STEP and RESET and the knobs each
  sample.

The text is read on the panel's thread whenever it changes and handed to the
audio thread whole, as Snæd hands over a sample, so typing never makes the
audio wait.

`test/test_stefn.cpp`:

- **Reading:** a list of a few hundred common words with the sounds each
  should be, written by hand; the share the rules and exceptions get right
  is reported, and must not fall once it is set. Every exception is read as
  listed. Digits, single letters, rests, and the spelt-out form with and
  without `/`. Unknown characters and a line of nothing but punctuation do
  no harm.
- **Syllables:** counts for a list of words, and where the consonants fall.
- **The mouth:** each vowel held gives peaks where its table says, moved by
  THROAT in proportion; the pitch is PITCH plus V/OCT to within a cent or
  two; BREATH at full has no pitch in it; silence when it is not speaking,
  exactly.
- **Playing:** SPEAK says every syllable once and END fires once; a held
  gate at STEP holds the vowel and the last consonants follow its fall;
  WORD steps; rests take a step; RESET; LOOP; a new phrase waits for the one
  in hand; SYL and WORD are right at every sample.
- **CARRIER:** a carrier comes out shaped by the mouth and silent between
  words; with none patched the buzz is used.
- **Abuse:** knobs and voltages that are not numbers, text of any bytes at
  all, sixteen lines of a thousand characters, triggers at audio rate.

In Rack (`make SELFTEST=1`): the same through the jacks, text set and
changed while it speaks, saved and loaded with a patch.

## Limits to say plainly

- It is understood about as well as an early speech chip: vowels well, P, T
  and K roughly. Knowing what it is meant to say helps a great deal.
- English only. Other languages can be spelt out in sounds, as far as
  English's sounds reach.
- One voice. No choir.
- When stepped, a syllable's opening consonants come after the trigger, so
  its vowel lands a little late; a singer puts the consonants before the
  beat, which a module cannot do without knowing when the next trigger
  will come.

## Later, not in the first version

- A second module that takes a live voice and does the same to a carrier (a
  vocoder with a microphone).
- Stress: louder, longer, higher syllables where English puts them.
- More than one voice from a polyphonic V/OCT.
- Reading a phrase from a text file.
- Choosing the sound of a single vowel by CV, with no text, as a formant
  filter for anything.

## As built (2026-12-26)

Built as drafted, with these differences and particulars.

- **Size:** 26 HP, not 24. PHRASE became a ninth knob in the row with its CV
  under it like the rest, which left room for a SPEAK button beside the
  SPEAK jack and for the logo.
- **Reading:** 325 exceptions and 416 rules, all written for this module.
  The rules are read top to bottom and the first that fits is used; a rule
  is some letters with what must come before and after. The signs in the
  contexts are listed at the head of the table in `src/stefn/Text.cpp`.
- **How well it reads.** Two lists are in the tests. One, of 234 common
  words, was read 90% rightly when first tried; its misreadings were then
  put among the exceptions or mended in the rules, so it now reads all of
  them and says nothing about a word it has not met. The other, of 60 words
  written down before they were tried and kept out of the exceptions, was
  read 72% rightly at first and 87% after some general rules were mended
  because of it (which makes it no longer quite unseen). A fair guess for a
  word it has no note of is four in five. Most misreadings are a full vowel
  where a weak one belongs ("production" with the O of "hot"), which can
  still be understood.
- **The table of sounds:** the eleven steady vowels' resonances are the
  averages for men from Peterson and Barney (1952); the schwa is a middling
  500, 1500, 2500 Hz; the five moving vowels go from near one of those to
  near another. The consonants' figures are mine from the usual
  descriptions: where the resonances point for lips, teeth and the back of
  the mouth, and where each hiss lies (S at 6.5 kHz, SH at 2.9 kHz, the
  burst of T at 4.5 kHz, of K at 2 kHz, of P at 900 Hz). None was tuned by
  ear.
- **The mouth:** four two-pole resonators side by side, with alternate ones
  turned over so that they do not cancel between resonances. Widths 70,
  100, 150 and 250 Hz; the fourth is fixed at 3.3 kHz. With a carrier
  plugged in the widths are two and a half times as much, so that more of
  the carrier gets through.
- **Lengths** at RATE's middle: steady vowels 0.12 s or 0.16 s, the schwa
  0.07 s, moving vowels 0.2 s, and a phrase's last vowel 1.4 times as long;
  fricatives 0.1 s (voiced 0.06 to 0.07 s); nasals, L, R, W and Y 0.07 s;
  a stop is 0.04 to 0.055 s shut, a 12 ms burst and, for P, T and K (not
  after S), 30 ms of breath. A short rest is 0.15 s and a long one 0.35 s.
- **INTONE at full:** two semitones up at the phrase's start to three down
  at its end, four more down through the last syllable at a full stop, and
  from two up to nine up through it at a question mark.
- **SLUR:** nothing, then 2 ms to 0.12 s. **GRIT at full:** the mouth is
  told where to go every 30 ms, in places a tenth apart, and the output is
  held to 5 kHz and six bits.
- **STUTTER** uses dice, seeded afresh for each module.
- **OUT** is level up to 5 V and bent over above it, so that a loud carrier
  never passes 10 V.
- **The text** is kept to 4,000 characters and saved with the patch. It is
  read on the panel's thread and handed over with two atomic pointers, with
  no lock.
- **Tests:** 120 checks in `test/test_stefn.cpp`, 21 in Rack.

## My choices, which were not asked for

- **RESET** goes back to the first syllable only. It does not put NEXT back
  to the knob's line; the module's menu does that.
- **A rest at the very end of a phrase takes no step.** A full stop is
  needed for the tune to fall, and I did not want it to cost a silent step
  each time round. Going round under SPEAK it is the pause before the
  phrase starts again.
- **A new phrase is taken up at the next step that would begin a word**, so
  with one word to a line, PHRASE's CV chooses the word for each step.
- **LOOP with SPEAK** says the phrase over and over until LOOP is off.
- **WORD stays high between the stepped syllables of one word**, and both
  gates drop for a millisecond between one word or syllable and the next so
  that each is a gate of its own.
- **Typing while it speaks** sends it back to the start of the phrase.
- **PHRASE past the last line goes round** rather than staying on the last.
- **The default text** is "I am Stefn. / Type what I should say."; "stefn"
  is among the exceptions as S T EH V AX N.

## Open

1. **The name** is settled: Stefn.
2. **The rules.** They are written afresh, as the user left it. The 1976 Naval Research
   Laboratory report gives 329, released by the US government without
   restriction as far as I could find, though I found nothing that calls
   them public domain in so many words. Using that table would be quicker
   and probably more accurate than mine at first; it would also be the one
   part of the plugin not written for it. The user's to choose.
3. **Digits** are named one at a time, as the user left it.
4. **A step is a syllable** unless the switch is at WORD, as the user left it.
5. **Whether GRIT and SLUR are one idea or two**, to be settled by ear.
6. **Everything about how it sounds.** It was checked by numbers only. The levels of
   the hiss against the buzz, the lengths, and whether P, T and K can be
   told apart are the first things to listen for.
7. **Stress.** Every syllable is as loud and as long as its sounds make it;
   English puts weight on some. Left for later, as drafted.
