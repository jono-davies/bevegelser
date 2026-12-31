// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Endebyrdnes's sequencer: sixteen steps of one note each, with velocity,
// gate length, probability and ratchets per step, and eight such patterns
// that can be played one at a time or one after another. Plain C++11, no Rack
// code, so it can be tested on its own (see test/test_endebyrdnes.cpp).
#pragma once
#include <cstdint>

namespace endeb {

const int MAX_STEPS = 16;
const int MAX_PATTERNS = 8;
const int NOTE_C4 = 48;          // note numbers: 12 per octave, C4 (0 V) is 48
const int MIN_OCTAVE = 0, MAX_OCTAVE = 8;
const int MAX_NOTE = 131;        // the highest the grid can reach: root B, top octave, top row of a chromatic grid
const int GRID_ROWS = 12;
const float TRIGGER_SECONDS = 0.001f;
const int MAX_RATCHET = 8;
const float START_WINDOW = 0.15f;
const int MAX_ACC = 16;   // accumulator notes a step can have besides its own
const int MAX_EVERY = 16;

struct Step {
	bool active = false;
	int note = NOTE_C4;
	float vel = 0.8f;   // 0 to 1: 0 to 10 V at VEL
	float gate = 1.f;   // 0 to 1: this step's share of the GATE knob's length
	float prob = 1.f;   // 0 to 1: chance that it plays
	int ratchet = 1;    // 1 to MAX_RATCHET: how many times it sounds, evenly spaced, within its step
	float ratchetProb = 1.f; // 0 to 1: chance that the step ratchets at all; otherwise it sounds once
	int ratchetEvery = 1;    // 1: ratchets every pass; N: only on every Nth pass of the sequence over this step
	// Accumulator: further notes for this step. Each pass plays the next one,
	// and after the last it is back to `note`. See stepNote() for the order.
	int acc[MAX_ACC] = {};
	int accCount = 0;
};

enum Mode { MODE_FORWARD, MODE_REVERSE, MODE_PINGPONG, MODE_RANDOM, MODE_WALK, NUM_MODES };
const char* modeName(int mode);
const char* modeShort(int mode);

enum Scale {
	SCALE_CHROMATIC, SCALE_MAJOR, SCALE_MINOR, SCALE_HARMONIC_MINOR, SCALE_DORIAN, SCALE_PHRYGIAN, SCALE_LYDIAN,
	SCALE_MIXOLYDIAN, SCALE_MAJOR_PENTATONIC, SCALE_MINOR_PENTATONIC, SCALE_BLUES, SCALE_WHOLE_TONE,
	SCALE_LOCRIAN, SCALE_MELODIC_MINOR, SCALE_PHRYGIAN_DOMINANT, SCALE_DOUBLE_HARMONIC, SCALE_HUNGARIAN_MINOR,
	SCALE_UKRAINIAN_DORIAN, SCALE_NEAPOLITAN_MINOR, SCALE_PERSIAN, SCALE_ENIGMATIC, SCALE_LYDIAN_DOMINANT,
	SCALE_ALTERED, SCALE_BEBOP_DOMINANT, SCALE_DIMINISHED_WH, SCALE_DIMINISHED_HW, SCALE_MESSIAEN_3,
	SCALE_AUGMENTED, SCALE_PROMETHEUS, SCALE_TRITONE, SCALE_HIRAJOSHI, SCALE_IN_SEN, SCALE_IWATO, SCALE_YO,
	SCALE_PELOG, SCALE_EGYPTIAN, NUM_SCALES
};
const char* scaleName(int scale);
const char* scaleShort(int scale);
const char* noteName(int note); // "C", "C#", ...

bool inScale(int note, int scale, int root);
// The nearest note of the scale; half-way between two, the lower.
int snapToScale(int note, int scale, int root);
// The grid's rows are the notes of the scale, one after another, upwards from
// the root in the octave on show. The note of row `row` (0 at the bottom):
int scaleNoteAt(int row, int octave, int scale, int root);
// and the row of a note (off the scale, of the nearest note in it). Below 0 or
// from GRID_ROWS up, the note is out of view.
int scaleRow(int note, int octave, int scale, int root);
inline float noteVolts(int note) { return (note - NOTE_C4) / 12.f; }

// The note a step plays on its `pass`th pass (from 0): its own note first, then
// its accumulator notes above it going up, then those below it going down.
int stepNote(const Step& step, int pass);
// Adds `note` to a step's accumulator, or takes it out if it is there.
// False if it is the step's own note or there is no room.
bool toggleAcc(Step& step, int note);
void removeAcc(Step& step, int note);
// Moves a step's note and its accumulator notes onto the scale, dropping any that land on another.
void snapStep(Step& step, int scale, int root);

struct Rng {
	uint32_t s = 0x2545f491u;
	void seed(uint32_t v) { s = v ? v : 0x2545f491u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float uniform() { return (next() >> 8) * (1.f / 16777216.f); }
};

// The clock rates: the sequencer can step on every 16th clock up to 16 times per clock.
const int NUM_RATES = 13, RATE_STRAIGHT = 6;
int rateRatio(int rate);          // below 0: one step per that many clocks; above: that many steps per clock
const char* rateName(int rate);   // "÷4", "×1", "×3"...

// Divides or multiplies a clock. Call clock() on each pulse in and process()
// every sample; either returning true means the sequencer should step now.
struct ClockScaler {
	float since = 0.f, period = 0.f;
	bool seen = false;
	bool afterGap = false;        // the last wait was far longer than the one known, and was taken for a stop
	int skip = 0;                 // dividing: clocks still to pass over before the next step
	int pending = 0;              // multiplying: steps still to come before the next clock
	float wait = 0.f, gap = 0.f;
	float stallEndAge = 1e9f;     // seconds since the clock came back after being stopped
	void reset() { skip = 0; pending = 0; } // the next clock steps
	bool clock(int rate);
	// Starts a division or multiplication as a clock pulse would, without counting it as one.
	bool begin(int rate);
	// The clock has stopped: no pulse for two and a half of its periods (half a second if unknown).
	bool stalled() const;
	// Stopped, or back for less than START_WINDOW: a run or reset pulse now belongs to the clock starting.
	bool justStarted() const { return stalled() || stallEndAge < START_WINDOW; }
	bool process(float dt);
};

// Plays the steps. Call clock() on each clock pulse and process() every sample.
struct Player {
	int current = -1;         // the step last played; -1 before the first
	int pingDir = 1;
	bool restart = true;      // the next clock plays the first step
	int passes[MAX_PATTERNS][MAX_STEPS] = {}; // how many times each step of each pattern has come round since the last reset
	// patterns
	int pattern = 0;          // the pattern that step is in
	int waiting = -1;         // a pattern waiting for the one playing to end; -1 if none
	int played = 0;           // steps played since the pattern began
	int chainPlayed = 0;      // and since the chain began
	bool ended = false;       // the last clock began a pattern: the one before it had ended
	bool chainEnded = false;  // and likewise the whole chain (with no chain, the same as `ended`)
	Rng rng;
	// outputs
	float pitch = 0.f;        // volts, held from the last note that played
	float vel = 0.f;          // volts, likewise
	bool gate = false;
	bool held = false;        // the gate lasts until the next clock (full length)
	float gateLeft = 0.f, trigLeft = 0.f;
	// clock timing
	float sinceClock = 0.f;
	float period = 0.125f;    // seconds between the last two clocks
	bool seenClock = false;
	// ratchets still to come in the current step
	int ratchetsLeft = 0;
	float ratchetWait = 0.f, ratchetGap = 0.f, ratchetGate = 0.f;
	bool ratchetFull = false; // the last one holds until the next clock

	void reset();                           // start again from the first step at the next clock
	void stop();                            // drop the gate now
	int nextStep(int length, int mode);     // which step the next clock plays
	// `gateLength` is the GATE knob, 0 to 1 of the time between clocks.
	void clock(const Step* steps, int length, int mode, int scale, int root, float gateLength);
	// The same for eight patterns. With `chain`, the first `last` of them are
	// one sequence of `last` times `length` steps, and `mode` acts on all of it.
	void clockPatterns(const Step (*patterns)[MAX_STEPS], int length, int mode, int scale, int root, float gateLength, bool chain, int last);
	// Chooses the pattern to play. It waits for the pattern playing to end and
	// takes over on its first step; with `now`, or with nothing played yet, it
	// takes over at once, at the step the other had reached.
	void choose(int which, bool now);
	void process(float dt);
	bool trigger() const { return trigLeft > 0.f; }

private:
	int advance(int at, int length, int mode); // the place after `at` in a round of `length`
	void move(int length, int mode, bool chain, int last);
	void sound(const Step& st, int scale, int root, float gateLength);
};

} // namespace endeb
