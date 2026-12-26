// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Eft's engine: four echoes in a row, each made from the one before and each
// a step further on a ladder of pitch. The note a sound is goes down the row
// beside it, so that a step can be a step of a scale. The fourth can go back
// in at the first. A supply that the mix's loudness draws down flattens and
// dulls every echo; the echoes can be held while sound comes in; each can be
// smeared into a chirp, played backwards, darkened or thinned. Plain C++11,
// no Rack code (see test/test_eft.cpp). Voltages follow Rack: audio around
// +-5 V, notes 1 V/oct with C4 at 0 V.
#pragma once
#include "Ladder.hpp"
#include "Parts.hpp"

namespace eft {

const int ECHOES = 4;
const int BLOCK = 16;                              // how often the slow things are worked out, in samples
const float TIME_LEAST = 0.02f, TIME_MOST = 4.f;   // seconds: the TIME knob
const float GAP_LEAST = 0.005f, GAP_MOST = 8.f;    // seconds: any gap, after LEAN
const float KEEP_SECONDS = 30.f;                   // how much WAIT keeps
const float REPEATS_MOST = 1.1f;
const float SAG_SEMIS = 2.f;                       // an empty supply, for each echo: this much flat,
const float SAG_HZ = 1000.f;                       // its top rolled off from here,
const float SAG_DB = 3.f;                          // and this much quieter
const float TONE_HZ = 800.f;                       // TONE at either end
const float OPEN = 0.05f;                          // volts: sound is this or more (40 dB under 5 V)
const float FADE = 0.01f;                          // seconds: echoes held and let go
const float KNEE = 6.f, TOP = 10.f;                // volts: an echo is as it is to KNEE and never over TOP
const float SHIFT_MOST = 24.f;                     // semitones: the most one echo is moved
const int SKIP = 8;                                // how many times as fast a silence is gone through
const float STILL = 0.015f;                        // seconds under OPEN before a sound is taken to have stopped
const float FIT_REACH = 0.008f;                    // seconds: how far a head may start from where it would, to match the other
const float FIT_OVER = 0.012f;                     // seconds: the stretch they are matched over

const int NUM_WINDOWS = 3;
extern const float WINDOWS[NUM_WINDOWS];           // seconds: the heads' window
const char* windowName(int window);
const int NUM_RATIOS = 10;
extern const float RATIOS[NUM_RATIOS];             // of a beat, with a clock
const char* ratioName(int ratio);
int ratioAt(float knob);                           // which of them the TIME knob is at

float timeSeconds(float knob);                     // TIME_LEAST to TIME_MOST
float waitSeconds(float knob);                     // GAP: 50 ms to 2 s
float limit(float volts);

struct Controls {
	float time = 0.375f;   // seconds: the first gap
	float repeats = 0.7f;  // each echo beside the one before, 0 to REPEATS_MOST
	Key key;
	float lean = 0.f;      // -1 (the gaps spread) to 1 (they close)
	bool tied = false;     // the gaps follow the pitch
	float sag = 0.f;       // how much the loudness asks, 0 to 1
	float recover = 0.5f;  // the knob, 0 to 1
	float chirp = 0.f;     // -1 (rising) to 1 (falling)
	float tone = 0.f;      // -1 (darker) to 1 (thinner)
	bool wait = false;
	float gap = 0.25f;     // seconds: how long a quiet counts
	bool round = true;
	bool flip = false;
	float walk = 0.f;      // -1 (side to side) to 1 (across)
	float mix = 0.5f;
	int window = 1;
	bool listening = false;   // there is a mix to listen to; without one the supply listens to the module's own sound
	bool returned = false;    // there is a cable at RETURN
	bool clocked = false;     // there is a cable at CLOCK
	bool holdPatched = false; // there is a cable at WAIT's gate
	bool lift[ECHOES] = {};   // this echo is left out of OUT
};

struct Input {
	float left = 0.f, right = 0.f;
	float voct = 0.f;
	float mixLeft = 0.f, mixRight = 0.f;
	float back = 0.f;   // RETURN
	bool hold = false;  // WAIT's gate is high
	bool beat = false;  // true for the one sample a clock pulse rises
};

struct Output {
	float left = 0.f, right = 0.f;
	float echo[ECHOES] = {};
	float pitch[ECHOES] = {};
	bool gate[ECHOES] = {};
	float send = 0.f;
	float supply = 1.f;  // 1 full to 0 empty
	bool waiting = false;
};

// A two-pole low-pass.
struct Low2 {
	float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
	void set(double ofRate, double q);
	void clear() { z1 = z2 = 0.f; }
	float process(float x) {
		const float y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return y;
	}
};

// Whether there is sound: at once when it is over a level, and not again until it has been under for a while.
struct Sense {
	bool on = false;
	double under = 0.0;
	bool step(float size, float over, double hold) {
		if (size > over) {
			on = true;
			under = 0.0;
		}
		else if (on && (under += 1.0) > hold)
			on = false;
		return on;
	}
	void clear() {
		on = false;
		under = 0.0;
	}
};

struct Stage {
	Line line;
	double gap = 0.0, gapTo = 0.0; // samples
	double phase = 0.5;            // of the first head, 0 to 1
	double off[2] = {0.0, 0.0};    // samples: each head's own place, chosen as it starts so that it matches the other
	float alike = 0.5f;            // how alike the two heads' sounds were found to be, 0 to 1
	double lead = 0.0;             // samples: how far back the louder head is reading
	float ratio = 1.f;             // how much faster than written the heads read
	double hzStep = 0.0;
	// how it is running; a change goes through `turn`
	bool flip = false, hz = false;
	int window = 1;
	float turn = 1.f, turnTo = 1.f;
	// colour
	Low2 guard[2];
	float guardMix = 0.f, guardTo = 0.f, guardFor = -1.f;
	Chirp chirp;
	float chirpMix = 0.f, chirpTo = 0.f;
	Turn turner;
	float dark = 0.f, thin = 0.f, dull = 0.f;
	// what goes with its echo
	Mark out;
	float env = 0.f;
	Sense open;
	float pitch = 0.f;
};

struct Echoes {
	Stage stage[ECHOES];
	Ladder ladder;
	Supply supply;
	float rate = 0.f;
	bool ready = false, fresh = true;
	int count = 0;
	// the sound coming in
	float note = 0.f;
	Sense sounding;
	double quiet = 1e9; // samples since it last sounded
	// WAIT
	bool held = false, skipping = false;
	float speak = 1.f, hush = 1.f;
	double behind = 0.0; // samples the first echo is behind where it would be
	double clear = 0.0;  // samples of nothing ahead of it
	// the way round
	float send = 0.f, roundLow = 0.f;
	// the clock
	double sinceBeat = 0.0;
	float period = 0.f;
	bool haveBeat = false;
	// worked out every BLOCK
	float droopSemis = 0.f, level = 0.7f, darkK = 0.f, thinK = 0.f, dullK = 0.f;
	float panL[ECHOES], panR[ECHOES], dry = 1.f, wet = 1.f;
	double windowSamples[NUM_WINDOWS];
	double waitSamples = 0.0, keepSamples = 0.0, slide = 0.0, fadeSamples = 0.0, stillSamples = 0.0;
	Key key;
	float fadeStep = 0.f, turnStep = 0.f, envDecay = 0.f, dcK = 0.f;

	Echoes();
	void setRate(float sampleRate); // makes the lines: not for the middle of a sound
	void reset();
	void process(const Controls& c, const Input& in, Output& out);

	float beatSeconds() const { return period; }                 // 0 = not known
	float gapSeconds(int k) const { return rate > 0.f ? (float) (stage[k].gap / (double) rate) : 0.f; }
	float levelOf(int k) const { return stage[k].env; }          // volts
	float behindSeconds() const { return rate > 0.f ? (float) (behind / (double) rate) : 0.f; }
	bool waiting() const { return held; }

private:
	void slow(const Controls& c);
	float run(int k, float x, const Mark& in, bool reading);
	double fit(const Stage& s, double other, double fresh, double span, float& alike) const;
};

} // namespace eft
