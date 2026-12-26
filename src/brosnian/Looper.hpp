// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brosnian's looper: a tape that is recorded, played round, and worn. What
// the oxide still holds of the tape goes to one pair of outputs and what it
// has let go to another; the two together are the tape. The state of the
// wearing comes out as numbers and gates.
//
// Plain C++, no Rack: tested in test/test_brosnian.cpp.
#pragma once
#include "Oxide.hpp"
#include "Tape.hpp"
#include <cstdint>
#include <vector>

namespace brosnian {

const float GAP_UNDER = 0.2f, GAP_OVER = 0.3f; // a hole: under the first, until back over the second
const float GONE_UNDER = 0.02f;                // nothing left
const float EDGE = 0.0025f;                    // seconds: the least time the oxide under the head takes to go from all to none
const float BRIGHT = 20000.f;                  // Hz: the top of whole tape
const float DULL = 312.5f;                     // Hz: of tape with nothing left


// Wow and flutter: the tape not running true under the head, more as it
// wears. Wow is slow and follows how much of the whole loop has gone;
// flutter is quick and follows how much has gone under the head, so the
// thin places shake. Each is the most the pitch is ever out by, as a share,
// with WOW at full on tape with nothing left; new tape has a part of it.
// The head's place wanders either side of where it should be, so the loop
// is as long as it was and comes round when it did.
const float WOW_MOST = 0.02f, WOW_NEW = 0.25f;
const float FLUTTER_MOST = 0.008f, FLUTTER_NEW = 0.15f;
const float WOW_HZ[2] = {0.5f, 1.3f};      // at the speed it was recorded; faster tape, faster wow
const float FLUTTER_HZ[2] = {6.3f, 10.9f};

float topOf(float oxide);   // Hz: where the top is rolled off from, for this much oxide
float levelOf(float oxide); // how loud, 0 to 1

struct Controls {
	float wear = 0.3f, first = 0.5f, spread = 0.5f, dust = 0.f; // each 0 to 1
	float wow = 0.f;      // 0 to 1: at nothing the tape runs true
	float speed = 0.f;    // octaves, -1 to 1
	bool reverse = false; // the tape the other way
	bool dub = false;     // what comes in is added to the tape
	bool keep = false;    // nothing sheds
	bool thru = false;    // what comes in is also heard
	bool kept = false;    // LENGTH: a new recording is as long as the loop that is there
};

struct Sound {
	float outL = 0.f, outR = 0.f;   // what the oxide holds (with DUST, and the input at THRU)
	float shedL = 0.f, shedR = 0.f; // what it has let go
	float left = 0.f;               // 0 to 1: the oxide left on the whole loop
	float head = 0.f;               // 0 to 1: the oxide under the head
	bool gap = false;               // the head is over a hole
	bool end = false;               // the loop has just come round
	bool gone = false;              // nothing is left
	bool recording = false;
};

// A tape made somewhere else (a file, a saved patch), to be put on.
struct Reel {
	std::vector<float> l, r; // with room for LONGEST at `rate`
	int length = 0;
	float rate = 48000.f;
	int count = 0;                       // flakes; 0 if the wear is not known
	std::vector<float> oxide, grain, level;
	long passes = 0;
};
// A reel from sound at any rate, made for `rate`: new tape, all its oxide.
// It gets memory: not for where the sound is made.
Reel reelOf(const float* l, const float* r, int frames, float fromRate, float rate);
// A loop as it sounds with its oxide as it is: once round, with no DUST and
// nothing worn by it. `count` flakes of oxide; with none, new tape. It gets
// memory, a good deal of it: not for where the sound is made.
void heard(const float* l, const float* r, int length, float rate, int count, const float* oxide, std::vector<float>& outL, std::vector<float>& outR);

class Looper {
public:
	Looper();
	// Gets the tape's memory, and makes what is on it again for the rate.
	// Not for where the sound is made.
	void setRate(float rate);
	float rate() const { return tape.rate; }
	bool ready() const { return tape.capacity > 0; } // it has its memory

	void rec(const Controls& c); // a press of REC
	void mend();                 // the oxide whole, the passes none
	void clear();                // no tape
	// Puts a reel on. What was on comes back in the reel, for whoever made
	// it to free. The reel must be for this looper's rate.
	void put(Reel& reel);

	void process(const Controls& c, float inL, float inR, Sound& out);

	// ---- for the screen and for saving
	bool recording() const { return state == RECORDING; }
	bool playing() const { return state == PLAYING; }
	int length() const { return state == RECORDING ? written : tape.length; } // samples
	double position() const { return pos; }
	long passes() const { return rounds; }
	uint32_t edits() const { return changed; } // goes up whenever the sound on the tape is changed
	const Tape& theTape() const { return tape; }
	const Oxide& theOxide() const { return oxide; }

private:
	enum State { EMPTY, RECORDING, PLAYING };
	void closeTape();
	float dustOf(float amount, float o, float moving);

	Tape tape;
	Oxide oxide;
	State state = EMPTY;
	int written = 0, target = 0; // recording
	int fold = 0, folds = 0;     // the join at the seam, made from what comes in after the tape is closed
	double pos = 0.0;
	long rounds = 0;
	uint32_t changed = 0;
	float under = 0.f; // the oxide under the head, as heard
	float low[2] = {};
	bool hole = false;
	int dubbed = -1; // the flake sound is being added to
	// the loop that was there, played out for a moment under a new recording
	int oldLength = 0, tail = 0, tails = 0;
	double oldPos = 0.0, oldStep = 1.0;
	float oldUnder = 0.f;
	uint32_t noise = 22222u;
	float crackle = 0.f;
	float wander(float amount, double ratio, float left, float head);
	float wowDepth = 0.f, flutterDepth = 0.f;
	double turn[4] = {0.0, 0.25, 0.6, 0.1}; // where each of the four wobbles is in its turn
};

} // namespace brosnian
