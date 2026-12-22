// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Guthan's sound engine: a master oscillator hard-syncing a wavetable
// oscillator, noise, a driven low-pass filter and a pinged low-pass gate,
// with three shared LFOs. Plain C++11, no Rack code, so it can be tested on
// its own (see test/test_guthan.cpp). Voltages follow Rack: 1 V/oct with C4
// at 0 V, audio around +-5 V.
#pragma once
#include <cmath>
#include <cstdint>

namespace guthan {

const float FREQ_C4 = 261.6256f;
const int OVERSAMPLE = 4;   // the oscillators run this many times faster than the output
const int FIR_TAPS = 32;

// ---------------------------------------------------------------- quantiser

enum Scale {
	SCALE_OFF, SCALE_CHROMATIC, SCALE_MAJOR, SCALE_MINOR, SCALE_HARMONIC_MINOR, SCALE_DORIAN, SCALE_PHRYGIAN,
	SCALE_MAJOR_PENTATONIC, SCALE_MINOR_PENTATONIC, NUM_SCALES
};
const char* scaleName(int scale);
const char* noteName(int note); // 0 = C
// The nearest note of the scale, in volts. `root` is 0 (C) to 11 (B).
float quantise(float volts, int scale, int root);

// ---------------------------------------------------------------- noise

enum NoiseColour { NOISE_WHITE, NOISE_PINK, NOISE_RED, NOISE_VIOLET, NOISE_BLUE, NOISE_GRAY, NOISE_BLACK, NUM_NOISE };
const char* noiseName(int colour);

struct Rng {
	uint32_t s = 0x9e3779b9u;
	void seed(uint32_t v) { s = v ? v : 0x9e3779b9u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float uniform() { return (next() >> 8) * (1.f / 16777216.f); } // 0 to 1
	float normal();                                                  // mean 0, spread 1
};

struct NoiseSource {
	Rng rng;
	float pinkRows[8] = {};
	float pinkSum = 0.f;
	uint32_t pinkCount = 0;
	float lastWhite = 0.f, lastPink = 0.f;
	float red1 = 0.f, red2 = 0.f;
	float grayLow = 0.f, grayHigh = 0.f;
	float pink();
	// One sample, in volts. All colours but black are about 3.5 V RMS; black
	// is evenly spread over +-5 V.
	float next(int colour, float sampleRate);
};

// ---------------------------------------------------------------- LFOs

enum LfoSpeed { LFO_OFF = -1, LFO_SLOW, LFO_MEDIUM, LFO_FAST }; // off: the LFO adds nothing
const int NUM_LFOS = 3;
// Free-running rates in Hz, and synced rates in cycles per clock pulse.
extern const float LFO_FREE_HZ[NUM_LFOS][3];
extern const float LFO_SYNC_RATIO[NUM_LFOS][3];
// How far each LFO moves its destination at full swing.
const float LFO1_POSITION_DEPTH = 0.4757f; // of the wavetable
const float LFO2_CUTOFF_DEPTH = 1.935f;    // octaves
const float LFO3_DRIVE_DEPTH = 0.518f;
const float DRIVE_REST = 0.0098f;
const float NOISE_LEVEL_DEFAULT = 0.6834f;
const float ATTACK_DEFAULT = 0.159f; // 3 ms

// One set for the whole module. Values run 0 to 1 (they only ever add).
struct Lfos {
	double phase[NUM_LFOS] = {}; // double: the slow ones creep a millionth of a cycle per sample
	float value[NUM_LFOS] = {};
	// clock
	bool clockHigh = false;
	bool haveLast = false;      // an edge has been seen
	float sinceEdge = 0.f;      // seconds
	float period = 0.f;         // seconds between the last two edges; 0 = not known yet
	uint32_t pulses = 0;
	bool locked = false;        // following the clock right now

	void reset();
	// `clockConnected` and `clockVolts` describe the CLOCK jack; `sync` is the
	// panel switch. Without a usable clock the free rates are used.
	void process(float dt, const int speed[NUM_LFOS], bool sync, bool clockConnected, float clockVolts);
	float rate(int lfo, int speed) const; // Hz, as running now
};

// ---------------------------------------------------------------- voice

struct VoiceInput {
	float pitch = 0.f;        // volts, master oscillator (C4 = 0)
	bool wtRatio = false;     // false: wavetable at a fixed pitch; true: a multiple of the master
	float wtPitch = -1.f;     // volts, when fixed
	float wtRatioValue = 2.f; // times the master, when ratio
	float position = 0.f;     // 0 to 1 across sine, triangle, saw, square (LFO already added)
	float cutoff = 0.f;       // octaves from C4 (LFO already added)
	float resonance = 0.f;    // 0 to 1
	float drive = 0.f;        // 0 to 1; gain is (1 + drive)^5
	float decay = 0.36f;      // 0 to 1
	float attack = ATTACK_DEFAULT; // 0 to 1
	int noise = NOISE_BLACK;
	float noiseLevel = NOISE_LEVEL_DEFAULT; // 0 to 1
	bool gateOpen = false;    // nothing in TRIG: the gate stands open
};

// The wavetable: four shapes, `position` 0 to 1 fading through them.
float wavetable(float phase, float position);
float decaySeconds(float decay); // the fast part of the gate's fall
float attackSeconds(float attack); // the gate's rise after a ping: 1 ms to 1 s

// What differs between the left and right of a voice when it plays in stereo.
struct Side {
	float fir[FIR_TAPS] = {};
	float s[4] = {};          // filter (four one-pole stages)
	float g1 = 0.f, g2 = 0.f; // the gate's low-pass
};

struct Voice {
	float masterPhase = 0.f, wtPhase = 0.f;
	int firAt = 0;
	NoiseSource noise, noiseRight;
	Side side[2];
	// gate
	float env = 0.f;
	bool rising = false;

	void reset();
	void ping() { rising = true; }
	// Mono, in volts.
	float process(const VoiceInput& in, float sampleRate);
	// Stereo. `spread` is 0 (both sides the same as mono) to 1; `pan` places
	// the whole voice, -1 left to 1 right. With spread:
	//   - the wavetable oscillator leans left and the master's saw right,
	//   - each side reads the wavetable at a slightly different position,
	//   - the noise becomes independent in each ear,
	//   - the filter sits a little lower on the left and higher on the right.
	void processStereo(const VoiceInput& in, float sampleRate, float spread, float pan, float& left, float& right);

private:
	void run(const VoiceInput& in, float sampleRate, bool stereo, float spread, float pan, float out[2]);
};

} // namespace guthan
