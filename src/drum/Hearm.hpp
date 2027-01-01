// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Hearm's sound engine: four drum voices (kick, snare, hat, metal), each a
// simple source followed by damage (an overdrive, then a sample-rate and
// bit-depth reducer); a random loop per voice that varies it from hit to hit;
// the kick's ducking of the others; three faults (a sagging supply, misfiring
// triggers, bad contacts); and a step sequencer to play them. Plain C++11, no
// Rack code, so it can be tested on its own (see test/test_hearm.cpp). Voltages follow Rack: 1 V/oct, audio around
// +-5 V.
#pragma once
#include <cmath>
#include <cstdint>

namespace hearm {

enum VoiceKind { KICK, SNARE, HAT, METAL, NUM_VOICES };
const char* voiceName(int kind);

// What the three character controls (a, b, c) are on each voice:
//   kick   BEND   how far the pitch drops       SNAP   how fast it drops       SHAPE  sine to square
//   snare  NOISE  drum body to noise            TONE   where the noise sits    CLAP   splits the attack
//   hat    WARP   noise to a cluster of squares FILTER high-pass cutoff        RESO   its resonance
//   metal  RATIO  second oscillator's multiple  FM     how hard it bends the first   RING  ring modulation
const char* controlName(int kind, int control); // control 0 to 2

// What the RUST knob is: rust, or one of three swept effects in its place, or age.
enum Effect { RUSTS, CHORUS, FLANGE, PHASE, AGE, NUM_EFFECTS };
float ageHz(float age); // where AGE's low-pass sits: 20 kHz at nothing down to 1.5 kHz at full
const char* effectName(int effect);

struct Settings {
	float tune = 0.f;   // volts (1 V/oct) from the voice's own base pitch
	float decay = 0.5f; // 0 to 1
	float a = 0.5f, b = 0.5f, c = 0.f; // 0 to 1, see above
	float drive = 0.f;  // 0 to 1; 0 is clean
	float rust = 0.f;   // 0 to 1; 0 is clean
	float level = 0.8f; // 0 to 1
	// Each of these does nothing where it rests here, and the voice then sounds as it always did.
	float fm = 0.f;     // 0 to 1: how far a neighbour's sound bends the voice's oscillators (see fmCycles)
	float filter = 1.f; // 0 to 1: where the voice's low-pass rests; 1 is out of the path
	float click = 0.f;  // 0 to 1: how far each hit throws that filter open
	int effect = RUSTS; // what the RUST knob is
	bool hold = false;  // the voice sounds for as long as its trigger is high
	bool own = true;    // its own sound is heard; false leaves only what comes in from outside
};

// What reaches a voice from outside it, sample by sample.
struct Feed {
	float in = 0.f;       // a sound from outside, with +-1 as loud as the voice's own
	bool plugged = false; // there is one
	float bend = 0.f;     // a neighbour's sound, around +-1, for FM
	bool gate = false;    // the trigger that started the hit is still high
};

// The pitch each voice plays with TUNE at rest (for the hat, the lowest of its six squares).
float baseHz(int kind);
// The time a hit takes to fall by 60 dB.
float decaySeconds(int kind, float decay);
float kickBendOctaves(float bend);
float kickSnapSeconds(float snap);  // the time the pitch drop takes to fall by 60 dB
float snareToneHz(float tone);
float hatFilterHz(float filter);
float metalRatio(float ratio);
// What RUST holds the sample rate down to, in Hz, and how many bits it keeps.
float rustRate(float rust);
float rustBits(float rust);
float levelVolts(float level);      // the peak of a clean, full-accent hit
float voiceFilterHz(float filter);  // 0 to 1: 60 Hz to 20 kHz
float clickSeconds(float click);    // the time the filter takes to come 90% of the way back to rest
const float CHOKE_SECONDS = 0.005f; // a choked voice is silent after this
// FM: how far a neighbour at +-1 pushes the voice's oscillators round, in cycles
// either way. It moves their phase, as an FM synth's operator moves another's,
// so its strength does not depend on how the two pitches lie, and the voice
// keeps its own pitch. 0 to 1 gives 0 to 2 cycles, slowly at first.
float fmCycles(float fm);

struct Rng {
	uint32_t s = 0x9e3779b9u;
	void seed(uint32_t v) { s = v ? v : 0x9e3779b9u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float bipolar() { return (next() >> 8) * (2.f / 16777216.f) - 1.f; } // -1 to 1
	float unipolar() { return (next() >> 8) * (1.f / 16777216.f); }      // 0 up to, not reaching, 1
};

// A state-variable filter that stays stable when its cutoff is swept quickly.
struct Svf {
	float ic1 = 0.f, ic2 = 0.f;
	float g = 0.f, k = 1.f, a1 = 0.f, a2 = 0.f, a3 = 0.f;
	float setHz = -1.f, setQ = -1.f, setRate = -1.f;
	float low = 0.f, band = 0.f, high = 0.f;
	void reset() { ic1 = ic2 = low = band = high = 0.f; }
	void set(float hz, float q, float sampleRate);
	void process(float x);
};

// The damage at the end of each voice. Signals here are around +-1.
struct Damage {
	float hold = 0.f, phase = 1.f;
	// The effects that can stand in RUST's place share a delay line and four
	// all-pass stages. Each is swept, and the sweep starts again at each hit.
	static const int LINE = 8192;
	static const int EVERY = 16; // the sweep is worked out this often, and ramped between
	float line[LINE] = {};
	int at = 0;
	bool used = false;        // something has been through them since they were last cleared
	float sweep = 0.f;        // seconds since the hit
	int count = 0;
	float tap[2] = {}, tapStep[2] = {}; // the delays, in samples, and how they move each sample
	float turn = 0.f, turnStep = 0.f;   // the all-pass stages' coefficient
	float was[4] = {}, gave[4] = {};    // their last input and output
	float fed = 0.f;                    // what is fed back
	// AGE: a tape's ceiling, a waver in its speed, the top filtered off, and hiss.
	float dull[2] = {};                 // the two low-pass stages
	float drift = 0.f;                  // seconds the tape has run: where its waver has got to
	float loud = 0.f;                   // how loud the sound is, which is what the hiss follows
	float agedAt = -1.f, agedRate = -1.f, dullKeep = 0.f, loudUp = 0.f, loudDown = 0.f;
	uint32_t hiss = 0x2545f491u;

	void reset();
	void restart() { sweep = 0.f; count = 0; }
	static float overdrive(float x, float drive);
	float process(float x, float drive, float rust, float sampleRate, int effect = RUSTS);
	// Seconds an effect goes on sounding after what fed it has stopped.
	static float tail(int effect) { return effect == RUSTS ? 0.f : 0.1f; }

private:
	float read(float samples) const;
};

struct Voice {
	int kind = KICK;
	Rng rng;
	// the hit
	float env = 0.f;       // loudness, 0 to 1
	bool rising = false;
	float accent = 1.f;
	float age = 0.f;       // seconds since the trigger
	float bend = 0.f;      // the pitch drop, 1 falling to 0
	float bodyEnv = 0.f;   // snare: the drum body, which dies sooner than the noise
	float clapGap = 0.f;   // snare: seconds between the split attack's hits; 0 is a single hit
	float phase[8] = {};
	float held = 0.f, holdPhase = 0.f; // hat: the clocked noise
	Svf filter, filter2;   // snare: the two in a row; hat: the first alone
	Svf inFilter, inFilter2; // snare: the same pair again for a sound from outside, so NOISE does not set its level
	Damage damage;
	// the decay's per-sample factor, worked out again only when it changes
	float setDecay = -1.f, setRate = -1.f, fall = 0.f;
	// HOLD and CHOKE
	bool holding = false;  // kept up for as long as the trigger that started it is high
	bool choking = false;  // being shut
	float shut = 0.f, shutRate = -1.f;
	// FILTER and CLICK: a low-pass that each hit throws open
	Svf clickFilter;
	bool filtering = false;
	float clickEnv = 0.f;  // 1 at the hit, falling to 0
	float clickFall = 0.f, setClick = -1.f, clickRate = -1.f;
	int clickCount = 0;
	float raw = 0.f;       // the last sample as it went into the damage: what a neighbour's FM hears
	float tail = 0.f;      // seconds an effect still has to ring after the hit is over

	void reset();
	// `accent` 0 to 1 scales the hit: its loudness, and how hard it meets the overdrive.
	void trigger(float accent, const Settings& s);
	// Shuts the voice in CHOKE_SECONDS, whatever its decay.
	void choke();
	bool sounding() const { return rising || env > 0.f || tail > 0.f; }
	// One sample, in volts.
	float process(const Settings& s, float sampleRate, const Feed& f);
	float process(const Settings& s, float sampleRate) { return process(s, sampleRate, Feed()); }

private:
	float source(const Settings& s, float sampleRate, const Feed& f); // with the hit's envelope already applied
};

// ---------------------------------------------------------------- the random loop
//
// Each voice has one. Every hit takes the next step of the loop, and a step
// holds two numbers drawn at random: one pushes a chosen setting up or down
// for that hit, the other decides whether the hit is skipped. With a length
// set, the same steps come round again; with none, every hit is a new draw.

// What the loop can push about.
enum Target { TO_TUNE, TO_DECAY, TO_A, TO_B, TO_C, TO_DRIVE, TO_RUST, TO_LEVEL, NUM_TARGETS };
const char* targetName(int kind, int target); // "Tune", "Decay", the voice's own three, "Drive", "Rust", "Level"

// The lengths on offer. The first is 0: no loop, every hit a new draw.
const int NUM_LOOP_LENGTHS = 13;
int loopLength(int choice);

struct Loop {
	static const int MAX_STEPS = 32;
	float value[MAX_STEPS];  // -1 to 1: the push
	float chance[MAX_STEPS]; // 0 to 1: the step is skipped when this is below SKIP
	int position = -1;       // the step last taken; -1 before the first
	int length = 0;          // as it was at the last hit
	float held = 0.f;        // the push of the last hit that sounded
	Rng rng;

	Loop() { scramble(); }
	void seed(uint32_t v) { rng.seed(v); scramble(); }
	void scramble();                  // a whole new pattern
	void restart() { position = -1; } // the next hit takes the first step
	// A hit arrives: move on a step. False if this step is skipped (`skip` 0
	// never skips, 1 always does). Shortening the loop throws away the steps
	// beyond its new end, so lengthening it again brings new ones; going to no
	// loop at all throws the whole pattern away.
	bool hit(int steps, float skip);
};

// The settings with the loop's push added: `amount` 0 to 1, `value` -1 to 1.
// At full amount the push can cross a knob's whole range, or two octaves of TUNE.
Settings pushed(const Settings& s, int target, float amount, float value);

// ---------------------------------------------------------------- ducking
//
// Each kick pushes the other voices down, and they come back up after it.
float duckSeconds(float recover); // 0 to 1: the time they take to come 90% of the way back

struct Duck {
	float env = 0.f, target = 0.f; // 0 is untouched, 1 is pushed all the way
	bool rising = false;
	float setSeconds = -1.f, setRate = -1.f, fall = 0.f;
	void reset() { env = target = 0.f; rising = false; }
	void hit(float accent); // a softer kick pushes less
	// One sample: what to multiply the other voices by. `depth` 0 leaves them alone, 1 silences them at the hit.
	float process(float depth, float seconds, float sampleRate);
};

// ---------------------------------------------------------------- faults
//
// Three ways for the machine to go wrong. Each has an `amount`, 0 to 1, and at
// 0 each is exactly out of the way.

// Sag: every hit draws on a supply the four voices share, and the supply fills
// again slowly. While it is low the voices play lower, shorter and quieter, so
// a busy pattern starves itself and a sparse one stays healthy.
float sagCost(int kind); // the share of what is left that a full hit draws

struct Sag {
	float drawn = 0.f; // how far down the supply is: 0 full, 1 empty
	float felt = 0.f;  // the same, smoothed so that a hit's draw does not click
	float setRate = -1.f, keep = 0.f, slew = 0.f;
	void reset() { drawn = felt = 0.f; }
	void refill() { drawn = 0.f; }    // full again, felt over the same few milliseconds as a draw, so it does not click
	void hit(int kind, float accent); // a voice sounds, and draws its share
	void draw(float share);           // the same, for a voice that is not one of the four: `share` of what is left
	// One sample: the droop, 0 (a full supply, or no `amount`) to 1.
	float process(float amount, float sampleRate);
};
// What a droop does to a voice: at 1 it plays an octave down with a third of
// DECAY's range gone, at 0.4 of its loudness.
Settings sagged(const Settings& s, float droop);
float sagGain(float droop);

// Misfire: a share of the triggers go wrong, each in one of three ways: late,
// twice (a second, softer hit close behind), or weak.
struct Misfire {
	Rng rng;
	bool pending = false; // a hit is being kept for later
	float wait = 0.f;     // seconds until it plays
	float strength = 1.f; // what it will multiply the accent by
	void reset() { pending = false; }
	// A trigger arrives. True if the voice plays now, at `now` times its accent.
	// False if the hit is late: process() says when. `amount` is the share that go wrong.
	bool hit(float amount, float& now);
	// Every sample: true when a kept hit's time has come, at `then` times its accent.
	bool process(float dt, float& then);
};

// Dropout: a bad contact on a voice's output. It cuts out for a moment and
// comes back, chattering for a few milliseconds each time it lets go or
// catches. More `amount` is more often, and for longer.
float dropoutEvery(float amount); // the usual time between dropouts, in seconds

struct Dropout {
	Rng rng;
	bool open = false;    // the contact has let go
	float left = -1.f;    // closed: what is left of the wait, as a share of the usual one (below 0: not drawn yet); open: seconds
	float chatter = 0.f;  // seconds of chatter left
	float flick = 0.f;    // seconds until the chatter's next flick
	bool touching = true;
	void reset() { open = false; left = -1.f; chatter = flick = 0.f; touching = true; }
	// One sample: 1 while the contact holds, 0 while it does not.
	float process(float amount, float sampleRate);
};

// ---------------------------------------------------------------- the sequencer
//
// Four patterns of eight steps, a lane for each voice. One pattern plays at a
// time; each clock moves it on a step and says which voices to hit. Chained,
// the four play one after another as a single pattern of 32 steps.
const int NUM_PATTERNS = 4, NUM_STEPS = 8;

// A pattern chosen by voltage: 0 to 10 V in four equal parts, the first under 2.5 V.
int patternFromVolts(float volts);

struct Sequencer {
	bool on[NUM_PATTERNS][NUM_VOICES][NUM_STEPS];
	int pattern = 0;         // the one playing, which is also the one on show
	int queued = -1;         // the one waiting for this one to end; -1 is none
	int step = -1;           // the step last played; -1 before the first
	bool waitForEnd = false; // a newly chosen pattern starts when this one ends, not at the next step
	bool chain = false;      // the four play in turn; choosing a pattern then only puts it on show
	int view = 0;            // in a chain, the pattern on show
	// Each lane can go round fewer than the eight steps, and can take only
	// every second, third or fourth clock. A lane then keeps a place of its
	// own, read from whichever pattern is playing.
	static const int ROUND = 10080; // every lane, whatever its length and division, is back at its start after this many clocks
	static const int MOST_DIVIDE = 4;
	int count = -1;                 // clocks since the restart, round ROUND; -1 before the first
	int length[NUM_VOICES];         // 1 to NUM_STEPS
	int divide[NUM_VOICES];         // 1 to MOST_DIVIDE
	int laneStep[NUM_VOICES];       // the step each lane last took; -1 before its first
	bool skipNext[NUM_VOICES];      // a hit played by hand, and heard, was put on the lane's next step
	// Ratchets: a set step can sound more than once. A step keeps its number
	// while it is off, and has it again when it is set.
	static const int MOST_HITS = 8;
	unsigned char hits[NUM_PATTERNS][NUM_VOICES][NUM_STEPS]; // 1 to MOST_HITS
	// After clock(): how many times each lane's step is to sound. 0 if the
	// step is not set, or was played by hand a moment ago; -1 if the clock was
	// not one of the lane's.
	int struck[NUM_VOICES];

	Sequencer() {
		clearAll();
		for (int k = 0; k < NUM_VOICES; k++) {
			length[k] = NUM_STEPS;
			divide[k] = 1;
			laneStep[k] = -1;
			skipNext[k] = false;
			struck[k] = -1;
		}
	}
	// How many times a step of the pattern on show sounds. More than once sets the step.
	void setHits(int lane, int s, int n);
	int hitsAt(int lane, int s) const;
	void setLength(int lane, int steps);
	void setDivide(int lane, int by);
	// The pattern the next clock will play.
	int upcoming() const;
	// REC: a hit played by hand on `lane` is put on the lane's nearest step.
	// `later` says the hit came more than halfway from the last clock to the
	// next. Returns the step set.
	int record(int lane, bool later);
	void clearAll();
	void clear(int p);
	void copy(int from, int to);
	// Moves every step of a pattern `by` steps later (earlier, below 0), each lane round its own length.
	// A step takes its number of hits with it. Steps past a lane's length stay where they are.
	void shift(int p, int by);
	bool isEmpty(int p) const;
	int nextEmpty(int from) const;    // the first empty pattern after `from`, round the end; -1 if there is none
	int shown() const { return chain ? view : pattern; }
	void toggle(int lane, int s);     // in the pattern on show
	void restart();                   // the next clock plays the first step of the first pattern
	// Into a chain, the pattern playing stays on show. Out of one, the pattern on show is the one that plays.
	void setChain(bool on);
	int wanted() const { return chain ? view : (queued >= 0 ? queued : pattern); } // what next and previous count from
	void choose(int p);
	void next() { choose((wanted() + 1) % NUM_PATTERNS); }
	void previous() { choose((wanted() + NUM_PATTERNS - 1) % NUM_PATTERNS); }
	// A clock: moves on a step. Bit k of the answer is set when voice k plays.
	unsigned clock();
};

// One lane on its own, for a voice that stands outside the four: it holds its
// own steps for each pattern and is told, at each of the sequencer's clocks,
// how far the count has got and which pattern is playing. It then plays what
// a lane of the sequencer's would.
struct Lane {
	bool on[NUM_PATTERNS][NUM_STEPS];
	unsigned char hits[NUM_PATTERNS][NUM_STEPS]; // 1 to Sequencer::MOST_HITS
	int length = NUM_STEPS;  // 1 to NUM_STEPS
	int divide = 1;          // 1 to Sequencer::MOST_DIVIDE
	int laneStep = -1;       // the step last taken; -1 before the first
	bool skipNext = false;   // a hit played by hand, and heard, was put on the next step

	Lane() { clearAll(); }
	void clearAll();
	void clear(int p);
	void copy(int from, int to);
	void plain(int p);       // every step of the pattern sounds once
	void shift(int p, int by); // as Sequencer::shift(), round the lane's length
	bool isEmpty(int p) const;
	void toggle(int p, int s);
	void setHits(int p, int s, int n);
	int hitsAt(int p, int s) const;
	void setLength(int steps);
	void setDivide(int by);
	void restart() { laneStep = -1; skipNext = false; }
	// The sequencer has moved on: `count` is its count of clocks and `pattern`
	// the one it is playing. How many times the lane's step sounds: 0 if the
	// step is not set, or was played by hand a moment ago; -1 if the clock was
	// not one of the lane's.
	int clock(int count, int pattern);
	// REC, as Sequencer::record(): `upcoming` is the pattern the next clock will play.
	int record(int count, int pattern, int upcoming, bool later);
};

// Swing holds back every second step of the sequencer. It times the clock's
// steps as they come, and a step it holds is played a share of that time late.
// `amount` 0 to 1: at 0 the steps fall evenly; at 1 the second of each pair
// comes half a step late, three quarters of the way through the pair.
float swingPercent(float amount); // where the second step of a pair falls, as drum machines count it: 50 to 75
// For REC: whether a hit `since` seconds after a step is nearer the step that
// follows. `period` is the clock's even step; `first` says the step just
// played is the first of its pair, so the swung one follows it.
bool nearerNext(float since, float period, bool first, float amount);

// Ratchets: a step that sounds more than once has its hits spread evenly
// through its own time, the first on the step.
//
// How long a lane's step lasts: from when it plays to when the lane's next
// one does. `period` is the clock's even step, `divide` how many of them the
// lane's step takes, `second` whether it was the held-back one of its pair.
// A swung step starts late and so is short, and the one before it is long.
float stepSeconds(float period, int divide, bool second, float amount);

struct Ratchets {
	static constexpr float LEAST_GAP = 0.002f; // hits are never closer than this: fewer are played
	int left[NUM_VOICES];   // hits still to come in each lane's step
	float wait[NUM_VOICES]; // seconds until the next
	float gap[NUM_VOICES];  // seconds between them
	Ratchets() { reset(); }
	void reset();
	// A lane's step has come, and sounds `hits` times in `seconds`: the first
	// now, which is the sequencer's, and the rest from here. Anything left of
	// the lane's last step is dropped, so 0 or 1 hits only clears it.
	void start(int lane, int hits, float seconds);
	// Every sample: bit k is set when a hit of lane k is due.
	unsigned process(float dt);
};

struct Swing {
	float since = 0.f;      // seconds since the clock's last step
	float period = 0.f;     // seconds between its last two; 0 until two have come
	bool seen = false;      // a step has come, so there is something to time the next one from
	bool afterGap = false;  // the last wait was far longer than the one before: the clock had stopped
	bool pending = false;   // a step is being held
	float wait = 0.f;       // seconds until it plays

	void reset() { since = period = wait = 0.f; seen = afterGap = pending = false; }
	void drop() { pending = false; } // forget a held step (stopped, or reset)
	// The clock calls for a step: note the time, whether or not the step will be played.
	void mark();
	// After mark(): should this step wait? `second` says it is the second of its pair. True means it is now held.
	bool hold(bool second, float amount);
	// A held step the clock has caught up with: true if there was one, and it should play now.
	bool flush();
	// Every sample: true when a held step's time has come.
	bool process(float dt);
};

// Where a voice sits between the two mix outputs: `pan` is -1 (left) to 1
// (right). In the middle it is as loud on each side as it is in mono, and the
// two sides' power always adds up to the same.
void panGains(float pan, float& left, float& right);

// The mix's band-pass filter: a high-pass and a low-pass either side of a
// centre, both growing resonant as the band narrows, with the level brought
// back so that the middle of the band comes out about as loud as it went in.
float bandCentreHz(float filter); // 0 to 1: 20 Hz to 20.48 kHz. That is ten octaves, so 10 V of CV across it is 1 V/oct
float bandOctaves(float width);   // 0 to 1: how wide the band is, from half an octave to twelve

struct BandPass {
	Svf highPass, lowPass;
	float setFilter = -1.f, setWidth = -1.f, lowHz = 0.f, highHz = 0.f, q = 0.707f, level = 1.f;
	void reset() { highPass.reset(); lowPass.reset(); }
	// One sample. With `width` at 1 everything passes exactly as it came; the
	// last tenth of the knob fades the filter out, so reaching 1 makes no jump.
	float process(float x, float filter, float width, float sampleRate);
};

// The mix output: a parallel overdrive on the sum, then a soft ceiling near 10 V.
float overload(float volts, float amount);

} // namespace hearm
