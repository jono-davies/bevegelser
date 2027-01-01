// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sweng's row: five filters whose cutoffs are weights on a line, each tied by
// a spring to the one before. The first is led; the rest follow, late, and
// swing past. No Rack dependencies.
#pragma once
#include <cstdint>

namespace sweng {

const int FILTERS = 5;
const int SETS = 9;
const int PEAKS = 0, LOW = 1, HIGH = 2;
const float C4 = 261.6256f;

struct Knobs {
	float lead = -1.f;    // where the first filter is led to, octaves from C4
	float shift = 0.f;    // octaves by which the whole row is moved at once, with no ripple
	float span = 0.35f;   // 0..1: how far apart they rest
	float res = 0.5f;     // 0..1
	float pace = 0.5f;    // 0..1: how fast the row swings
	float damp = 0.5f;    // 0..1: swinging on, to dead
	float strike = 0.33f; // -1..1: how far a blow throws the row, and which way
	float push = 0.f;     // -1..1: how far the sound's loudness moves the lead
	float level = 0.5f;   // 0..1
	int kind = PEAKS;     // PEAKS, LOW or HIGH
	bool notes = true;    // the filters rest on notes
	float beat = 0.f;     // seconds between clock pulses; 0 with no clock
};

struct Heard {
	float l = 0.f, r = 0.f;
	float out[FILTERS] = {};
	float pos[FILTERS] = {};  // each filter's cutoff, octaves from C4
	float from[FILTERS] = {}; // how far each is from where it would rest, octaves
};

// The rest spacings of a set of notes, in semitones from one filter to the next, and its name.
const float* setOf(int which);
const char* setName(int which);
int setFor(float span);
// How many swings of the whole row a second.
float swingHz(const Knobs& k);
// How much of the row's critical damping DAMP is.
float dampOf(float damp);

class Chain {
public:
	void setRate(float rate);
	void reset();
	// side is the sound whose loudness pushes the first filter: the input itself, or another
	void process(float in, float side, const Knobs& k, bool strike, Heard& heard);
	float rest[FILTERS] = {};  // where each would rest, octaves from C4
	float level[FILTERS] = {}; // how loud each is, for the screen

private:
	float rate = 48000.f;
	float x[FILTERS] = {}, v[FILTERS] = {};
	bool placed = false;
	float g[FILTERS] = {}, s1[FILTERS] = {}, s2[FILTERS] = {};
	float env = 0.f;
	int tick = 0;
};

} // namespace sweng
