// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// What Stede does to a room's response before it is used: one room put
// inside another, the building made larger or smaller, its ring cut short,
// its fall into ruin, and its turning backwards. Plain functions on arrays,
// none of them for the audio path: they take as long as they take.
//
// Plain C++, no Rack: tested in test/test_stede.cpp.
#pragma once
#include "Convolver.hpp"
#include <vector>

namespace stede {

struct Response {
	std::vector<float> l, r; // the two sides, the same length
	double rate = 48000.0;
	int size() const { return (int) l.size(); }
	double seconds() const { return rate > 0.0 ? size() / rate : 0.0; }
};

const double LONGEST = 12.0;  // seconds: a response is faded out here
const int MOST = 1152000;     // and never has more samples than this (12 s at 96 kHz)
const int MOMENTS_LEFT = 12;  // what RUIN at full leaves

// The knobs' laws. Each knob is 0 to 1.
float sizeOf(float knob);   // 0.5 to 2 times, 1 at the middle
float decayOf(float knob);  // 0.1 to 1 times the measured decay; 1 at full
int momentsKept(float ruin, int moments); // all of them at nothing, MOMENTS_LEFT at full

// The sound of `inner` heard in `outer`: each side through the same side.
// Both must be at the same rate. As long as the two together.
Response together(const Response& inner, const Response& outer);

// The same response with `factor` times as many samples: played at the same
// rate it is a building that much larger; said to be at a rate that much
// higher it is the same building.
Response stretched(const Response& a, double factor);

// Seconds for the response to fall 60 dB, judged from its fall between 5 and
// 25 dB down; 0 if it does not fall that far.
double decayOf(const Response& a);

// A response that falls 60 dB in `from` seconds made to fall in `to`. Only
// ever shortens.
void fall(Response& a, double from, double to);

// Only the strongest moments are kept, each a millisecond long and judged
// against the loudness around it; the rest is silence. The energy is held.
void ruin(Response& a, float amount, double* share = NULL); // `share`: how much of the energy the kept moments had

void backwards(Response& a);
void cap(Response& a, int samples); // faded out to end there, if it is longer
void level(Response& a);            // scaled so that its energy, a side, is 1

struct Shape {
	float size = 0.5f, decay = 1.f, ruin = 0.f; // the knobs
	bool reverse = false;
};

// All of it, in order: stretched by SIZE and to `rate`, DECAY, RUIN, REVERSE,
// levelled; and made into a kernel that knows its length and its decay.
Response shaped(const Response& base, const Shape& shape, double rate, float* decay = NULL);
std::shared_ptr<Kernel> kernelOf(const Response& a, uint64_t key, float decay);

} // namespace stede
