// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// The parts Eft's echoes are made of: a delay line that keeps, beside the
// sound, the note and the gate that go with it; the chain of all-passes that
// smears an echo into a chirp; the pair of all-pass chains a quarter turn
// apart that moves a sound by a number of Hz; and the supply that the
// loudness of a mix draws down. Plain C++11, no Rack code (see
// test/test_eft.cpp).
#pragma once
#include <vector>

namespace eft {

// What goes beside the sound in a line.
struct Mark {
	float note = 0.f;   // volts: the note the sound is
	float origin = 0.f; // volts: the note it began as, before any echo
	float flat = 0.f;   // volts: how far under its note a starved supply has put it
	unsigned char gate = 0;
};
const unsigned char SOUNDING = 1; // there is sound here
const unsigned char KEEP = 2;     // this is part of a phrase: WAIT does not skip it
const int GRAIN = 64;             // samples to one mark

struct Line {
	std::vector<float> sound;
	std::vector<Mark> marks;
	int size = 0;
	int w = 0; // where the last sample was written

	void resize(int samples);
	void clear();
	void write(float x, const Mark& m);
	// The sound `delay` samples back from the last written, between samples
	// by a cubic. `delay` is kept from 2 to four short of the line's length.
	float read(double delay) const;
	// The sample a whole number back, for looking over a stretch of the line.
	float at(int back) const {
		int i = w - back;
		if (i < 0)
			i += size;
		return sound[(size_t) i];
	}
	const Mark& mark(double delay) const;
};

// The smear. To the right (amount over 0) the highs come first and the lows
// after: 64 one-pole all-passes with one corner, which comes down from high
// to 800 Hz as it is turned. To the left the lows come first: 32 two-pole
// all-passes (the same order) set out so that the wait grows with frequency
// up to a top, which comes down to 2.5 kHz. At 0 it passes the sound as it is.
struct Chirp {
	static const int ONES = 64, TWOS = 32;
	float amount = 0.f, rate = 0.f;
	int way = 0; // 0 out of the path, 1 falling, -1 rising
	float c = 0.f;
	float s[ONES];
	double a1[TWOS], a2[TWOS], z1[TWOS], z2[TWOS];

	Chirp() { clear(); }
	void clear();
	void set(float amount, float sampleRate);
	float process(float x);
};
const float CHIRP_FALL_FROM = 12000.f, CHIRP_FALL_TO = 800.f; // Hz: the corner
const float CHIRP_RISE_FROM = 20000.f, CHIRP_RISE_TO = 2500.f; // Hz: the top

// A sound moved by a number of Hz: every part of it by the same amount.
struct Turn {
	static const int SECTIONS = 6;
	float sa[SECTIONS], sb[SECTIONS];
	double angle = 0.0; // turns

	Turn() { clear(); }
	void clear();
	float process(float x, double turnsAStep); // Hz over the sample rate; below 0 moves it down
};

// The supply, by Wanian's law: the mix's loudness is followed (up in 5 ms,
// down in 150 ms), asks for a droop, and the droop goes there with a time
// of 0.2 s and comes back with RECOVER's.
struct Supply {
	double loud = 0.0, drawn = 0.0, felt = 0.0;
	float setRate = -1.f, setRecover = -1.f;
	double up = 0.0, down = 0.0, fall = 0.0, slew = 0.0, fill = 0.0;

	void reset() { loud = drawn = felt = 0.0; }
	void process(float left, float right, float sag, float recover, float sampleRate);
	float droop() const { return (float) felt; }        // 0 full to 1 empty
	float supply() const { return 1.f - (float) felt; } // 1 full to 0 empty
};

} // namespace eft
