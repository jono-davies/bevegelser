// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Snæd: one sample, played and chopped. A trigger plays a stretch of it (the
// player); the same stretch can be read as short overlapping pieces (the
// grains), whose order comes from a pattern that repeats and whose rate can
// be free, a division of a clock, or a note. Whatever is read wears that part
// of the sample a little: it grows dull, rough and unsteady, and at the worst
// it crumbles. The file is never changed; the wear is kept here. The sample
// can be kept as an old machine would keep it (QUALITY), and what comes out
// goes through a filter.
//
// Plain C++, no Rack: everything here is tested in test/test_snaed.cpp.
// What comes out is in volts, a full-scale sample being 5 V.
#pragma once
#include "SampleFile.hpp"
#include <cstdint>
#include <memory>

namespace snaed {

const int PARTS = 1024;      // the sample is divided into this many parts, each with its own wear
const int MAX_GRAINS = 32;   // the most grains sounding at once
const int MAX_STEPS = 32;    // the longest pattern
const int NEVER = MAX_STEPS + 1; // STEPS at the top: the pattern never repeats
const int BLOCK = 16;        // controls are read once in this many samples
const float FULL_SCALE = 5.f; // volts for a sample of 1
const float CEILING = 12.f;   // the most that ever comes out, in volts

enum Mode { SHOT, GATE, LOOP, MODES };
enum Snap { SNAP_OFF, SNAP_HITS, SNAP_GRID, SNAPS };
enum RateIs { FREE, CLOCK, NOTE, RATES };

// ---------------------------------------------------------------- the laws

// LENGTH, 0 to 1: from 10 ms to the whole of a sample `total` seconds long.
float lengthSeconds(float knob, float total);
// And back: the LENGTH that gives so many seconds.
float lengthKnob(float seconds, float total);
// PITCH, -1 to 1 (two octaves either way), and V/OCT in volts, as how many
// times faster the sample is read.
float pitchRatio(float pitch, float voct);
// SIZE, 0 to 1: a grain's length, 5 ms to 2 s.
float sizeSeconds(float knob);
// RATE in FREE, 0 to 1: 0.5 to 200 grains a second.
float freeHz(float knob);
// RATE in CLOCK, 0 to 1: one of eleven steps, each so many grains (`grains`)
// in so many beats of the clock (`beats`). One of the two is always 1.
void clockSteps(float knob, int& beats, int& grains);
// RATE in NOTE, 0 to 1: the knob moves the note by whole octaves, two either
// way; V/OCT is added. 0 V with the knob in the middle is C4.
float noteHz(float knob, float voct);
// TRAVEL, -1 to 1: how fast the place the grains read from moves, in times
// the sample's own speed (-2 to 2), standing still in a little way round the middle.
float travelSpeed(float knob);
// WEAR, 0 to 1: how much wear one pass over a part of the sample adds.
float wearPerPass(float knob);
// LEVEL, 0 to 1: nothing at the bottom, 0 dB three quarters of the way up,
// +6 dB at the top.
float levelGain(float knob);
// QUALITY, 0 to 1: the machine the sample is kept in. At the top there is
// none, and the sample is read as it is. Below, it is kept at so many frames
// a second, each held until the next, in so many bits: 48 kHz and 14 bits
// just under the top, 24 kHz and 12 bits at 0.8, 6 kHz and 8 bits at 0.4,
// 1.5 kHz and 4 bits at the bottom. Over the top twentieth of the knob the
// one fades into the other.
float qualityHz(float knob);
float qualityBits(float knob);
float qualityAmount(float knob); // 0 clean, 1 all the machine's
// FILTER, -1 to 1: nothing in the middle; to the left a low-pass closing
// from 20 kHz to 30 Hz; to the right a high-pass opening from 20 Hz to
// 8 kHz. Its corner in Hz (0 when it is off), and how much of the filtered
// sound there is (it fades in over a little way either side of the middle).
float filterHz(float knob);
float filterAmount(float knob);
// RESONANCE, 0 to 1: how sharp the corner is, from flat (0.71) to 12.
float filterQ(float knob);
// The shape of a grain: how loud it is `t` of the way through (0 to 1), for
// SHAPE (where it is loudest) and EDGE (how hard its edges are), both 0 to 1.
float window(float t, float shape, float edge);

// ---------------------------------------------------------------- controls

struct Controls {
	// the stretch that is played
	float start = 0.f;      // 0 to 1, the knob
	float startCv = 0.f;    // volts at its jack
	float length = 1.f;     // 0 to 1, knob and CV together
	int snap = SNAP_OFF;
	int grid = 16;          // equal divisions, for SNAP_GRID
	int sensitivity = 1;    // which set of hits, for SNAP_HITS
	bool semitoneSlices = false; // START's CV counts slices, a semitone each
	float pitch = 0.f;      // -1 to 1
	float voct = 0.f;       // volts
	bool reverse = false;
	int mode = SHOT;
	// the grains
	float size = 0.5f;      // 100 ms
	float rate = 0.6157f;   // 20 a second; four to the beat; C4
	int rateIs = FREE;
	float shape = 0.5f, edge = 0.f;
	float travel = 0.5f;    // the sample's own speed
	float scatter = 0.f;
	// the pattern
	int steps = 8;          // 2 to MAX_STEPS, or NEVER
	float skip = 0.f, flip = 0.f, spread = 0.f;
	// wear, and out
	float wear = 0.f;
	float quality = 1.f;    // 1: the sample as it is
	float mix = 0.f;        // 0 the player, 1 the grains
	float filter = 0.f;     // -1 to 1, 0 off
	float resonance = 0.f;
	float level = 0.75f;
};

// One sample's worth of jacks. The triggers are true for the one sample on
// which they arrive.
struct Frame {
	bool trig = false;    // start playing
	bool gate = false;    // held high, for GATE
	bool stop = false;    // stop playing
	bool clock = false;   // a beat
	bool fresh = false;   // NEW: another pattern
	bool restore = false; // the sample as it was loaded
	float out[2] = {0.f, 0.f};
	bool end = false;     // the stretch finished, or went round
	bool grain = false;   // a grain started
};

class Engine {
public:
	Engine();
	~Engine();
	void setSampleRate(float sampleRate);
	void seed(uint32_t seed);
	// Another sample (or none). Playing stops and the wear is cleared.
	void setSample(std::shared_ptr<const Sample> sample);
	void reset(); // stops everything; the sample, its wear and the pattern are kept
	void process(const Controls& c, Frame& frame);

	// The pattern, and where the sample crumbles, each as a number that can be
	// saved and given back.
	uint32_t pattern() const;
	void setPattern(uint32_t pattern);
	uint32_t grit() const;
	void setGrit(uint32_t grit);
	// The wear of each part, 0 to 1.
	const float* wear() const;
	void setWear(const float* parts);
	void restore();

	// For the screen.
	bool playing() const;
	double playhead() const;              // in frames; -1 when nothing is playing
	void stretch(double& from, double& to) const; // in frames, as it would be played now
	// The stretch these controls would give, without playing it. False with no
	// sample. (To be called from where process() is called.)
	bool stretchOf(const Controls& c, double& from, double& to);
	int grains(float* where, int most) const;     // where each sounding grain is reading, in frames
	int step() const;                     // which step of the pattern comes next
	float clockSeconds() const;           // between the last two beats; 0 if not known

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};

} // namespace snaed
