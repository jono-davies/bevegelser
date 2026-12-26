// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brosnian's tape: the sound that was recorded, as it went in. It is never
// worn; what wears is the oxide (Oxide.hpp). It is a loop: reading goes
// round its ends.
//
// Plain C++, no Rack: tested in test/test_brosnian.cpp.
#pragma once
#include <vector>

namespace brosnian {

const float LONGEST = 60.f;  // seconds: the longest loop
const float SHORTEST = 0.1f; // a shorter recording is not kept
const float SEAM = 0.010f;   // seconds over which the loop's ends are joined
const float HELD = 10.f;     // volts: sound on sound is squeezed above this
const float MOST = 12.f;     // and never passes this

struct Tape {
	std::vector<float> l, r;
	int capacity = 0; // samples it has room for
	int length = 0;   // of the loop; nothing on it at 0
	float rate = 48000.f;

	// Room for LONGEST at this rate. What was on it is gone. Not for where
	// the sound is made: it gets memory.
	void get(float rate);
	// What is on it made again for another rate, so that it plays at the
	// pitch it had. Not for where the sound is made.
	void remake(float rate);

	// The sound at a place on the loop, in samples and parts of one, read
	// through four samples. At a whole sample it is that sample exactly.
	// `round` is the length of the loop to go round (the tape's own, unless
	// an older loop is being played out).
	void read(double pos, float& outL, float& outR) const { read(pos, length, outL, outR); }
	void read(double pos, int round, float& outL, float& outR) const;
	// Sound added at a place, as the head goes by `step` samples at a time.
	void add(double pos, double step, float inL, float inR);

	static float held(float v); // unchanged up to HELD, squeezed above it
};

// A whole number of samples for a time at a rate, at least one.
int samplesOf(float seconds, float rate);

} // namespace brosnian
