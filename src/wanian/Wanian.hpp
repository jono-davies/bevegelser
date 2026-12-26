// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wanian's engine: triggers that are passed or dropped by a supply which the
// loudness of a mix draws down. No Rack code. Voltages are read and written
// by the module; here a trigger is a boolean and the supply a number.
#pragma once
#include <cstdint>

namespace wanian {

const int LANES = 4;
const int MAX_CHANNELS = 16;
const float TRIP_AT = 0.95f;   // the droop at which the breaker trips
const float FALL_SECONDS = 0.2f; // the supply's time constant on the way down
const float TRIGGER_COST = 0.3f; // with no mix: the share of what is left that a passed trigger takes, at SAG full

struct Rng {
	uint32_t s = 0x9e3779b9u;
	void seed(uint32_t v) { s = v ? v : 0x9e3779b9u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float unipolar() { return (next() >> 8) * (1.f / 16777216.f); } // 0 up to, not reaching, 1
};

// The droop (0 a full supply, 1 an empty one) at which half of a lane's
// triggers go. `rank` 0: all four at 0.5. `rank` 1: 0.8, 0.6, 0.4, 0.2, so
// the last lane goes first.
float mark(int lane, float rank);
// The droops between which a lane is left to chance: below `lo` all pass,
// from `hi` up none do. `chance` 0: lo and hi are both the mark.
void span(int lane, float rank, float chance, float& lo, float& hi);
// The share of a lane's triggers dropped at a droop: 0 to 1.
float dropShare(int lane, float droop, float rank, float chance);

float recoverSeconds(float knob); // 0.25 s to 16 s, 2 s at the middle
float tripSeconds(float knob);    // 0 (never trips) at nothing; otherwise 0.25 s to 16 s
// What a loudness (a mix's size as a share of 5 V) asks of the supply, 0 to 1.
// Turned round (`quiet`), it is quiet that asks.
float asked(float loudness, float sag, bool quiet);

struct Controls {
	float sag = 0.f;      // how much the loudness asks, 0 to 1
	float recover = 0.5f; // the knob, 0 to 1
	float chance = 0.5f;
	float rank = 0.5f;
	float trip = 0.f;     // the knob, 0 to 1; 0 never trips
	bool quiet = false;   // quiet draws the supply, not loud
	bool listening = false; // there is a mix to listen to; without one (and not `quiet`) the triggers draw the supply
};

struct Input {
	float left = 0.f, right = 0.f; // the mix, in volts
	int channels[LANES] = {};      // how many of each lane's gates are in use
	bool gate[LANES][MAX_CHANNELS] = {};
	bool refill = false; // true for the one sample a refill is asked for
	bool keep = false;   // while true everything passes
};

// Only the first `channels` of each lane are written.
struct Output {
	bool pass[LANES][MAX_CHANNELS] = {};
	bool dropped[LANES][MAX_CHANNELS] = {};
	float supply = 1.f;   // 1 full to 0 empty, smoothed over a few milliseconds
	bool tripped = false;
	bool back = false;    // true for the one sample a trip ends
};

struct Starver {
	Rng rng;
	// Doubles: at a high sample rate and a long RECOVER a step is too small
	// for a float to hold, and the supply would stop short of where it is going.
	double loud = 0.0;  // the mix's loudness as it is followed
	double drawn = 0.0; // the droop
	double felt = 0.0;  // the droop as it is given out
	bool tripped = false;
	double left = 0.0, tripLength = 0.0; // seconds of the trip to go, and what it began with (doubles, so that a long trip is timed to the sample)
	bool was[LANES][MAX_CHANNELS] = {};
	bool passing[LANES][MAX_CHANNELS] = {};
	int had[LANES] = {};
	float setRate = -1.f, setRecover = -1.f;
	double up = 0.0, down = 0.0, fall = 0.0, slew = 0.0, fill = 0.0;

	void seed(uint32_t v) { rng.seed(v); }
	void reset();
	void refill();
	float droop() const { return tripped ? 1.f : (float) drawn; }
	float tripLeft() const { return tripped && tripLength > 0.0 ? (float) (left / tripLength) : 0.f; } // the share of a trip still to go
	void process(const Controls& c, const Input& in, float sampleRate, Output& out);
};

} // namespace wanian
