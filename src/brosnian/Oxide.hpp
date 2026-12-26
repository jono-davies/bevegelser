// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brosnian's oxide: how much of the tape is still there to be heard. The
// loop is in flakes of about 5 ms, each with its oxide from all (1) to none
// (0). Each time the head has gone by a flake, the flake sheds some.
//
// How much is three things. WEAR is how fast, in passes. FIRST is which
// flakes are weak: the quiet ones, the loud ones, or by the tape's own
// grain, which is made from the sound in the flake and so is the same every
// time for the same recording. SPREAD is whether each flake wears on its
// own, or the weakest tenth start holes and a hole eats the tape beside it.
//
// With SPREAD at full a flake that is not one of the weakest tenth does not
// wear at all until the flake beside it is nearly bare (under BARE of its
// oxide), and then wears SPREADS times as fast. So the loop holds while the
// weak places go through, and then the holes run into the rest. A flake is
// worn by what its neighbours were before this pass reached them, so a hole
// grows the same way at both edges whichever way the tape is going.
//
// The wear can run backwards. Then a flake gains each pass what it would
// have shed, the strong ones soonest; with SPREAD at full a flake beside
// whole tape gains SPREADS times as fast, so the holes close from their
// edges, back to the weak places they began at.
//
// Plain C++, no Rack: tested in test/test_brosnian.cpp.
#pragma once
#include <cstdint>
#include <vector>

namespace brosnian {

const float FLAKE = 0.005f;   // seconds, about: a loop is a whole number of them
const int MOST_FLAKES = 12008; // 60 s of them, and a little
const float SPREADS = 16.f;   // a flake beside bare tape wears this many times as fast
const float BARE = 0.25f;     // tape is bare, for its neighbours, from under this much oxide (wholly at none)
const float SEEDS = 0.1f;     // the share of the flakes that start holes
const float UNEVEN = 3.f;     // how many times as fast the weakest flake wears as the strongest
const float QUIET = 40.f;     // dB under the loudest flake at which a flake is as quiet as counts
const int GRAINS = 8;         // the grains a tape can have: its own, and seven others

float passesOf(float wear); // how many passes WEAR (0 to 1) names for an ordinary flake; 0 is never
float shedOf(float wear);   // what such a flake sheds in a pass

class Oxide {
public:
	Oxide(); // gets its memory: everything after gets none

	// ---- a tape being recorded: every sample as it goes on, then its length
	void begin(float rate);
	void take(float l, float r);
	void close(int length); // the flakes are set out, all whole
	void clear();           // no tape

	// ---- a tape from elsewhere, with its wear (count flakes of each)
	void set(int length, int count, const float* oxide, const float* grain, const float* level);
	// the tape is now this long, the flakes as they were (it was made again for another rate)
	void stretch(int length);
	// a flake's loudness, measured again after sound was added to it
	void relevel(int flake, const float* l, const float* r, int length);

	// Every flake whole; or, for a part under 1, each given back that much of what it has lost.
	void mend(float part = 1.f);

	// Another grain for the same tape. 0 is its own, made from the sound on
	// it; each of the others is made from that and its number, so the same
	// recording with the same number has the same grain every time.
	void setGrain(int choice);
	int grainChoice() const { return choice; }
	float grainOf(int flake) const; // a flake's grain as chosen, 0 to 1

	// ---- playing
	// The oxide at a place on the tape, in samples: between the middles of
	// two flakes it goes evenly from one to the other.
	float at(double pos) const;
	// The head is now here, without wearing anything (the start, or while kept).
	void seek(double pos);
	// The head has moved here. A flake it has finished with (it no longer
	// counts in at()) sheds, so nothing under the head ever jumps. With any
	// `heal` (0 to 1, a rate as WEAR is) it gains instead, and `wear` is not used.
	void passed(double pos, bool forward, float wear, float first, float spread, float heal = 0.f);

	float left() const { return n ? (float) (sum / n) : 0.f; }
	int count() const { return n; }
	int recorded() const { return made; } // flakes so far, of a tape being recorded: their loudness is in level()
	double flakeLength() const { return flake; } // samples
	int flakeAt(double pos) const;
	const float* oxide() const { return o.data(); }
	const float* grain() const { return g.data(); }
	const float* level() const { return lv.data(); }
	bool seed(int i) const { return i >= 0 && i < n && seeded[i]; }
	float factor(int i) const { return i >= 0 && i < n ? fac[i] : 1.f; }
	// Works out which flakes are weak for this FIRST. passed() does it when
	// it must; it is here for the tests and for a tape just loaded.
	void settle(float first);

private:
	void wearOne(int i, bool forward, float wear, float spread, float heal);
	int choice = 0;
	std::vector<float> o, before, g, lv, weak, fac, scratch;
	std::vector<char> seeded;
	int n = 0;
	double flake = 240.0, sum = 0.0;
	int last = 0;
	bool stale = true;
	float settledFor = -1.f;
	int since = 0;
	// recording
	int nominal = 240, got = 0, made = 0;
	double squares = 0.0;
	uint32_t hash = 2166136261u;
};

} // namespace brosnian
