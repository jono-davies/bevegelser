// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stede's reverb: the sound in a room, and what happens when the room
// changes. It holds up to two rooms at once, the one new sound goes to and
// one still ringing from before; and around them a delay before the room, a
// tone knob on what comes back, a duck under what is played, and the mix.
//
// When the room changes, what is still ringing does one of three things, as
// TAILS says. RING: it rings on in the room it was in, and only new sound
// goes to the new one. CUT: it is faded out. MOVE: it goes with the sound
// to the new room, which takes over everything the old one held; each piece
// of the room's answer (see the convolver) crosses to the new room as soon
// as the new room has made that piece for itself, its first 21 ms within
// 6 ms and the last of it within 8,192 samples and the fade.
//
// It is given its rooms as convolvers made elsewhere and gives them back
// when it has finished with them, so nothing is got or freed in process().
//
// Plain C++, no Rack: tested in test/test_stede.cpp.
#pragma once
#include "Convolver.hpp"
#include <vector>

namespace stede {

const float PRE_LONGEST = 0.25f; // seconds
const float CHANGE = 0.005f;     // seconds for new sound to move from one room to the next
const float CUT = 0.03f;         // seconds for a tail to be faded out

float preSeconds(float knob); // 0 to PRE_LONGEST

enum Tails { TAILS_CUT = 0, TAILS_RING = 1, TAILS_MOVE = 2 };

struct Controls {
	float pre = 0.f;   // every knob 0 to 1
	float tone = 0.5f; // darker below the middle, thinner above
	float duck = 0.f;
	float mix = 0.35f;
	int tails = TAILS_RING; // what becomes of what is ringing when the room changes
};

class Reverb {
public:
	~Reverb();
	// Gets the delay's memory for this rate: not for the audio path.
	void setRate(float rate);
	// Forgets the sound in the delay and the followers. The rooms it holds
	// are let go, to be had back through spent().
	void reset();

	// A room made ready, with nothing in it yet. Only when canTake().
	bool canTake() const { return !incoming && nSpent < MOST_SPENT - 3; }
	void give(Convolver* room);
	// A room it has finished with, for whoever made it to free; NULL if none.
	Convolver* spent();

	void process(const Controls& c, float inL, float inR, float& outL, float& outR, float& ring);

	uint64_t placed() const { return incoming ? incoming->key() : now ? now->key() : 0; } // the room asked for
	uint64_t sounding() const { return now ? now->key() : 0; }                          // the room new sound goes to
	bool two() const { return before != NULL; }                                          // an older room still rings
	bool moving() const { return before != NULL && crossing; }                           // and its sound is on its way to the new one

private:
	static const int MOST_SPENT = 8;
	void letGo(Convolver*& room);
	void dropBefore();

	Convolver* now = NULL;      // new sound goes here
	Convolver* before = NULL;   // still ringing
	Convolver* incoming = NULL; // waiting for room to be made for it
	Convolver* done[MOST_SPENT] = {};
	int nSpent = 0;
	float nowIn = 0.f, beforeIn = 0.f, beforeOut = 1.f;
	bool fading = false;
	// How much of each piece of each room's answer is heard. All of it,
	// but for a room that took over another's sound, until it has made the
	// piece itself; and the room it took over from, which gives each up as
	// the new one takes it.
	float nowPiece[PIECES] = {1.f, 1.f, 1.f, 1.f}, beforePiece[PIECES] = {1.f, 1.f, 1.f, 1.f};
	bool crossing = false;

	float rate = 48000.f;
	std::vector<float> line[2];
	int mask = 0, write = 0;
	double delay = 0.0; // in samples; a double, so that it can creep the last of the way
	float low[2] = {}, high[2] = {};
	float loud = 0.f, rung = 0.f;
};

} // namespace stede
