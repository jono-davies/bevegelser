// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sife's sieve: a coder that can only afford so many partials. Each moment
// of the sound is parted into partials; the loudest the budget affords get
// through and the rest do not, and the two come out apart. No Rack
// dependencies.
#pragma once
#include <complex>
#include <vector>

namespace sife {

const int SIZES = 5;      // frames of 256, 512, 1024, 2048 and 4096 samples at 44.1 or 48 kHz
const int MOST = 16384;   // the longest frame, at 176.4 or 192 kHz
const int BANDS = 64;     // for the screen

struct Knobs {
	float budget = 0.5f;  // 0..1: one partial, up to all of them
	int size = 2;         // 0..SIZES-1
	float weigh = 0.5f;   // 0..1: which partials count for most, the low or the high
	float edge = 0.f;     // 0..1: hard, a partial is kept or it is not, to soft
	float grain = 0.f;    // 0..1: how coarsely the loudness of a kept partial is written down
	float side = 1.f;     // 0..2: how loud the rival is reckoned
	bool hold = false;    // what fills a dropped moment: nothing, or the last moment ringing on
	float fade = 1.f;     // 0..1: how long a held moment takes to die, a blink to never
	float spare = 0.f;    // 0..1: how much of what did not get through is let through after all
	float again = 0.f;    // 0..1: how much of what got through goes round to be sieved again
};

const float NEVER = 0.98f;          // FADE from here up: a held moment does not die
const float MOST_AGAIN = 0.95f;     // what goes round at AGAIN's top
// How long a held moment takes to fall to a tenth, in seconds; under NEVER.
float fadeTime(float fade);

struct Heard {
	float keptL = 0.f, keptR = 0.f; // what got through
	float lostL = 0.f, lostR = 0.f; // what did not
	float loss = 0.f;               // 0..1: how much of the sound's power did not
};

class Sieve {
public:
	Sieve();
	void setRate(float rate);
	void reset();
	// One sample. `drop` high at any time in a moment and that moment does not get through.
	void process(float inL, float inR, float side, bool sideThere, bool drop, const Knobs& k, Heard& out);
	// How late the outputs are, in samples.
	int latency() const { return n; }
	// For the screen: the loudness of what was kept and lost in each of BANDS bands, low to high.
	float shownKept[BANDS] = {};
	float shownLost[BANDS] = {};
	// How many partials a moment has, the two sides together, and how many the budget affords.
	int partials = 1026, afforded = 32;

private:
	typedef std::complex<float> Cx;
	void resize(int frame);
	int wanted(const Knobs& k) const;
	void transform(Cx* a, bool back);
	void frame(bool sideThere, const Knobs& k);

	float rate = 48000.f;
	int mult = 1;
	int n = 1024, hop = 256;
	int pos = 0, count = 0;
	bool dropAsk = false, dropped = false;
	float loss = 0.f;
	int frames = 0;
	int change = 0, wait = 0;  // a change of frame: 1 fading out, 2 waiting for the new frames, 3 fading in
	float level = 1.f;
	std::vector<float> window, weight;
	std::vector<int> swap;
	std::vector<Cx> twiddle;
	std::vector<float> inL, inR, inS;      // the last n samples that came in
	std::vector<float> outL, outR;         // what got through, being added up
	std::vector<float> heldL, heldR;       // a held moment ringing on, being added up
	std::vector<Cx> z, zs, y;
	std::vector<Cx> xL, xR, lastL, lastR;  // this moment's partials, and the moment before's
	std::vector<Cx> hL, hR, turnL, turnR;  // a held moment, and how far each partial turns in a hop
	std::vector<float> gL, gR, keptGL, keptGR, rank;
	float weighWas = -1.f;
};

} // namespace sife
