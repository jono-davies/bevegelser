// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stede's convolver: a sound put through a room's response, with no delay.
//
// The response is cut into parts of growing size, after Gardner ("Efficient
// Convolution without Input/Output Delay", 1995). Its first 64 samples are
// done directly, as a sum. The rest is done in blocks, by way of a Fourier
// transform: from 64 to 1,024 in blocks of 64, from 1,024 to 8,192 in blocks
// of 512, and the rest in blocks of 4,096. A block's answer is not ready
// until the block is in, which is why each stage starts as far into the
// response as it is late: the lateness is the response's own. The two larger
// stages start two blocks in, and spread their work over the block between.
//
// Plain C++, no Rack: tested in test/test_stede.cpp.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

namespace stede {

// A Fourier transform of complex numbers, for sizes that are powers of two.
// The real and imaginary parts are in arrays of their own.
class Fft {
public:
	explicit Fft(int size);
	int size() const { return n; }
	void forward(float* re, float* im) const;
	void inverse(float* re, float* im) const; // and divides by the size
private:
	void run(float* re, float* im, bool back) const;
	int n;
	std::vector<int> swaps; // pairs to change places before the passes
	std::vector<float> cs, sn;
};

const int DIRECT = 64; // samples of the response done as a plain sum
const int STAGES = 3;
const int BLOCK[STAGES] = {64, 512, 4096};
const int FROM[STAGES] = {64, 1024, 8192}; // where in the response each stage begins
const int OUTLINE = 96;                    // points in the picture of a response
const int PIECES = 1 + STAGES;             // the direct sum and the stages, as process() can weigh them

// A response made ready: cut up and transformed. It is not changed once
// made, so any number of convolvers can share one.
struct Kernel {
	uint64_t key = 0;   // whatever its maker calls it
	int length = 0;     // samples
	float direct[2][DIRECT] = {}; // the first samples, last first
	int parts[STAGES] = {};
	std::vector<float> re[2][STAGES], im[2][STAGES]; // parts x (block + 1)
	// for the screen
	float seconds = 0.f;          // its length
	float decay = 0.f;            // seconds to fall 60 dB, or 0 if not known
	float outline[OUTLINE] = {};  // its loudness over its length, 0 (72 dB down) to 1
};

// Makes a kernel from a response's two sides. A response of no length makes
// a kernel that gives silence.
std::shared_ptr<Kernel> makeKernel(const float* left, const float* right, int length, uint64_t key = 0);

// One sound in one room. It holds what has gone in for as long as the room
// rings. Everything it needs is got when it is made; process() gets nothing.
class Convolver {
public:
	explicit Convolver(std::shared_ptr<const Kernel> kernel);
	// `weight`, if given, is PIECES numbers: how much of the direct sum and
	// of each stage's answer is in the output.
	void process(float inL, float inR, float& outL, float& outR, const float* weight = NULL);

	// Takes over what has gone into another: the sound it still holds is
	// from then on in this room. For a convolver not yet used; the other is
	// not changed. It copies and gets nothing, so it may be done where the
	// sound is made. What the other no longer held (it keeps only as much as
	// its own room rings for) is not there to be taken.
	//
	// A stage's answers are made a block or two ahead, so after this the
	// direct sum is right at once, but each stage's answer is silent until
	// the first it has made itself: at most 64, 1,024 and 8,192 samples
	// later. live() says when a piece's answer is of everything it holds.
	void inherit(const Convolver& from);
	bool live(int piece) const;
	// False once nothing has gone in for longer than the room rings: it is
	// then silent, and costs nothing, until something goes in again.
	bool ringing() const { return quiet <= rest; }
	const Kernel& kernel() const { return *k; }
	uint64_t key() const { return k->key; }

private:
	struct Stage {
		int block = 0, parts = 0, pos = 0, head = 0, done = 0;
		int late = 0; // blocks to go before what it plays is its own answer to what it holds
		bool spread = false, job = false;
		std::vector<float> in, before, now, next; // the block coming in, the one before; the answer being played, the one being made
		std::vector<float> hre, him;               // what has gone in, transformed, a block to a slot
		std::vector<float> are, aim, sre, sim;     // the sum being made; scratch
		const float* kre = NULL;
		const float* kim = NULL;
		const Fft* fft = NULL;
		void set(int block, int parts, bool spread, const float* kre, const float* kim);
		float step(float x);
		void sum(int part);
		void transform();
		void answer(std::vector<float>& into);
	};
	struct Side {
		float recent[2 * DIRECT] = {};
		int at = 0;
		Stage stage[STAGES];
	};
	std::shared_ptr<const Kernel> k;
	Side side[2];
	long quiet = 0, rest = 0;
};

} // namespace stede
