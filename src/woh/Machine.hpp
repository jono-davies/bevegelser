// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wóh's machine: a small stereo memory that goes wrong in time and in tune.
// A writer goes once round the memory every span; a reader follows a cell
// behind it, so a machine in order passes what comes in. The reader's
// address is the span counted in halves, and five of its lines can stick:
// a stuck line can only repeat or skip a half, a quarter, an eighth, a
// sixteenth or a thirty-second of the span. The clock can fall by fifths
// and octaves, the bits can thin, and loudness drains a supply that sets
// all of that off by itself. No Rack code.
#pragma once
#include <cstdint>
#include <vector>

namespace woh {

const int LINES = 5, SLICES = 32, STEPS = 5, PEAKS = 128;
const float MOST_SECONDS = 16.f;     // the longest the memory can be
const float SPAN_LEAST = 0.1f, SPAN_MOST = 4.f;       // seconds, with no clock
const float RECOVER_LEAST = 0.05f, RECOVER_MOST = 5.f; // seconds
const float DRIFT_MOST = 1.f;        // semitones
const float BITS_LEAST = 2.f, BITS_MOST = 16.f;
const float LOUD = 5.f;              // volts: a sound this loud, with STARVE at two thirds, empties the supply
// Where the supply has to sink to for each thing to go wrong (1 is full). Each mends a little above its mark.
const float THIN_FROM = 0.8f, THIN_TO = 0.3f;         // bits thin between these
const float FALL_AT[3] = {0.6f, 0.45f, 0.3f};         // the clock falls a step at each
const float WEAK_AT[LINES] = {0.18f, 0.26f, 0.34f, 0.42f, 0.5f}; // 1/2 ... 1/32: the shortest slice first
const float CRASH_AT = 0.08f, MEND_AT = 0.25f;
const int CRASH_LINES = 3;           // a crash shuts the reader in an eighth of the span

float stepRatio(int step);           // 0 full, 1 a fifth down, 2 an octave, 3 an octave and a fifth, 4 two octaves
float stepOctaves(int step);         // the same, in octaves below full
int nearestStep(float octaves);      // the step nearest so many octaves (0 to -2)
const char* stepName(int step);
float spanOf(float knob);            // 0..1 to seconds
int pulsesOf(float knob);            // 0..1 to 1, 2, 4, 8 or 16 pulses
float recoverOf(float knob);         // 0..1 to seconds
float leakAt(int line);              // LEAK above this, and the two sides stick unlike on this line
// The slice the reader is in, given the slice the writer is in (0 to 31), which lines are stuck (bit 0 the 1/2
// line ... bit 4 the 1/32 line) and what they are stuck at.
int mapSlice(int slice, int stuck, int values);
float soft(float volts);             // as it is up to 6 V, bent over above, never past 10 V
float squeeze(float volts, float bits); // the sound as the memory keeps it in so many bits

struct Controls {
	bool clocked = false;   // whether there is a clock: the span is then so many pulses
	int pulses = 4;
	float seconds = 2.f;    // the span with no clock
	bool stuck[LINES] = {}; // held by hand or by a gate; [0] is the 1/2 line
	bool weak[LINES] = {};  // sticks when the supply is low
	bool hold = false;      // nothing is written
	float loop = 0.f;       // 0 to 1
	float leak = 0.25f;     // 0 to 1
	float rate = 0.f;       // the clock, in octaves below full: 0 to -2
	bool free = false;      // the clock anywhere, not in steps
	float starve = 0.f;     // 0 to 1
	float recover = 0.5f;   // seconds
	float drift = 0.15f;    // semitones
	float bits = 16.f;
	float window = 0.25f;   // 0 to 1
	float tone = 0.f;       // 0 filtered to 1 raw
	float mix = 1.f;
	bool side = false;      // whether the supply listens to the side input
	float supply = 0.f;     // volts of supply taken away, 10 V all of it
	bool block = true;      // take what is under 15 Hz out of the wet sound
};

struct Input {
	float left = 0.f, right = 0.f, side = 0.f;
	bool clock = false, reset = false; // true for the one sample
};

struct Output {
	float left = 0.f, right = 0.f;
	bool slice = false;  // true for the one sample a slice that is not the one coming in begins
	bool fault = false;  // while any line is stuck
	bool crash = false;  // true for the one sample it locks up
	float supply = 10.f; // 0 to 10 V
	float pitch = 0.f;   // how far the clock is below full, 1 V/oct
};

class Machine {
public:
	Machine();
	void setRate(float sampleRate);
	void reset(uint32_t seed); // the memory empty, the supply full, nothing stuck
	void process(const Controls& c, const Input& in, Output& out);

	int length() const { return cells; }                 // once round, in cells
	float writerAt() const { return (float) (base / (double) cells); }
	float readerAt() const;                              // the left side's reader, 0 to 1
	bool stuckNow(int line) const { return line >= 0 && line < LINES && active[line]; }
	int stuckMask() const;
	int valueMask() const;
	uint32_t reach() const;                              // a bit for each slice the left reader can be in
	float supplyNow() const { return supply; }
	float ratioNow() const { return ratio; }
	int stepNow() const { return step; }
	float bitsNow() const { return bitsNowV; }
	bool crashed() const { return down; }
	float driftDepth() const { return depth; }
	const float* peaks() const { return peak; }          // what is in the memory, PEAKS loudest values, 0 to 1

private:
	struct Filter {
		float s1[2] = {}, s2[2] = {};
		float run(float x, const float* a1, const float* a2, const float* a3);
		void clear() { s1[0] = s1[1] = s2[0] = s2[1] = 0.f; }
	};
	struct Side {
		std::vector<float> cell;
		float prevIn = 0.f, lastWet = 0.f, hp = 0.f, hpIn = 0.f, msIn = 0.f, msKept = 0.f, inPeak = 0.f;
		double prevPm = 0.0, prevRead = 0.0, oldHead = 0.0;
		bool fading = false, replaying = false;
		float fade = 0.f;
		float wobFrom = 0.f, wobTo = 0.f, wobAt = 0.f, wobTime = 0.7f, wobRef = 0.f;
		Filter pre, post;
	};

	float rate = 48000.f;
	int capacity = 0, cells = 96000;
	uint32_t rng = 0x2545F491u;
	Side sides[2];
	double base = 0.0, prevBase = 0.0;
	// the clock that comes in
	bool started = false;
	long sinceClock = 0, sinceReset = 1 << 30;
	float period = 24000.f;
	int count = 0;
	// the machine's own clock
	float ratio = 1.f, wanted = 1.f, ratioSmooth = 1.f;
	int step = 0;
	// the lines
	bool active[LINES] = {}, tripped[LINES] = {}, byCrash[LINES] = {};
	int value[LINES] = {};
	long lineIdx[LINES] = {};
	bool invert[LINES] = {};
	// the supply
	float env = 0.f, supply = 1.f, depth = 1.f, bitsNowV = 16.f, writeGain = 1.f;
	int fallen = 0;
	bool down = false, mending = false, crashNow = false, sliceNow = false;
	// what changes slowly
	int tick = 0;
	float fadeStep = 1.f, wobCells = 0.f, tone = 0.f;
	bool filtering = false;
	float fa1[2] = {}, fa2[2] = {}, fa3[2] = {};
	float peak[PEAKS] = {};
	int peakBin = -1;

	float chance();
	void control(const Controls& c);
	void edges(const Controls& c);
	float read(const Side& s, double at) const;
	void resize(int to);
};

} // namespace woh
