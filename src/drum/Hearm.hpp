// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Hearm's sound engine: four drum voices (kick, snare, hat, metal), each a
// simple source followed by damage (an overdrive, then a sample-rate and
// bit-depth reducer). Plain C++11, no Rack code, so it can be tested on its
// own (see test/test_hearm.cpp). Voltages follow Rack: 1 V/oct, audio around
// +-5 V.
#pragma once
#include <cmath>
#include <cstdint>

namespace hearm {

enum VoiceKind { KICK, SNARE, HAT, METAL, NUM_VOICES };
const char* voiceName(int kind);

// What the three character controls (a, b, c) are on each voice:
//   kick   BEND   how far the pitch drops       SNAP   how fast it drops       SHAPE  sine to square
//   snare  NOISE  drum body to noise            TONE   where the noise sits    CLAP   splits the attack
//   hat    WARP   noise to a cluster of squares FILTER high-pass cutoff        RESO   its resonance
//   metal  RATIO  second oscillator's multiple  FM     how hard it bends the first   RING  ring modulation
const char* controlName(int kind, int control); // control 0 to 2

struct Settings {
	float tune = 0.f;   // volts (1 V/oct) from the voice's own base pitch
	float decay = 0.5f; // 0 to 1
	float a = 0.5f, b = 0.5f, c = 0.f; // 0 to 1, see above
	float drive = 0.f;  // 0 to 1; 0 is clean
	float rust = 0.f;   // 0 to 1; 0 is clean
	float level = 0.8f; // 0 to 1
};

// The pitch each voice plays with TUNE at rest (for the hat, the lowest of its six squares).
float baseHz(int kind);
// The time a hit takes to fall by 60 dB.
float decaySeconds(int kind, float decay);
float kickBendOctaves(float bend);
float kickSnapSeconds(float snap);  // the time the pitch drop takes to fall by 60 dB
float snareToneHz(float tone);
float hatFilterHz(float filter);
float metalRatio(float ratio);
// What RUST holds the sample rate down to, in Hz, and how many bits it keeps.
float rustRate(float rust);
float rustBits(float rust);
float levelVolts(float level);      // the peak of a clean, full-accent hit

struct Rng {
	uint32_t s = 0x9e3779b9u;
	void seed(uint32_t v) { s = v ? v : 0x9e3779b9u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float bipolar() { return (next() >> 8) * (2.f / 16777216.f) - 1.f; } // -1 to 1
};

// A state-variable filter that stays stable when its cutoff is swept quickly.
struct Svf {
	float ic1 = 0.f, ic2 = 0.f;
	float g = 0.f, k = 1.f, a1 = 0.f, a2 = 0.f, a3 = 0.f;
	float setHz = -1.f, setQ = -1.f, setRate = -1.f;
	float low = 0.f, band = 0.f, high = 0.f;
	void reset() { ic1 = ic2 = low = band = high = 0.f; }
	void set(float hz, float q, float sampleRate);
	void process(float x);
};

// The damage at the end of each voice. Signals here are around +-1.
struct Damage {
	float hold = 0.f, phase = 1.f;
	void reset() { hold = 0.f; phase = 1.f; }
	static float overdrive(float x, float drive);
	float process(float x, float drive, float rust, float sampleRate);
};

struct Voice {
	int kind = KICK;
	Rng rng;
	// the hit
	float env = 0.f;       // loudness, 0 to 1
	bool rising = false;
	float accent = 1.f;
	float age = 0.f;       // seconds since the trigger
	float bend = 0.f;      // the pitch drop, 1 falling to 0
	float bodyEnv = 0.f;   // snare: the drum body, which dies sooner than the noise
	float clapGap = 0.f;   // snare: seconds between the split attack's hits; 0 is a single hit
	float phase[8] = {};
	float held = 0.f, holdPhase = 0.f; // hat: the clocked noise
	Svf filter, filter2;   // snare: the two in a row; hat: the first alone
	Damage damage;
	// the decay's per-sample factor, worked out again only when it changes
	float setDecay = -1.f, setRate = -1.f, fall = 0.f;

	void reset();
	// `accent` 0 to 1 scales the hit: its loudness, and how hard it meets the overdrive.
	void trigger(float accent, const Settings& s);
	bool sounding() const { return rising || env > 0.f; }
	// One sample, in volts.
	float process(const Settings& s, float sampleRate);

private:
	float source(const Settings& s, float sampleRate); // with the hit's envelope already applied
};

// Where a voice sits between the two mix outputs: `pan` is -1 (left) to 1
// (right). In the middle it is as loud on each side as it is in mono, and the
// two sides' power always adds up to the same.
void panGains(float pan, float& left, float& right);

// The mix output: a parallel overdrive on the sum, then a soft ceiling near 10 V.
float overload(float volts, float amount);

} // namespace hearm
