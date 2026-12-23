// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brecan: a distortion in three bands. The sound is split into low, middle
// and high, and each band is driven by one of four circuits (or left alone:
// a band with no drive comes out as it went in). All three circuits run from
// one supply, which can be starved and which sags under load. What comes out
// of the bands can be sent back to the input through a delay one cycle long,
// so the feedback howls at a pitch and follows 1 V/oct. A follower lets the
// playing, or another signal, move the drive.
//
// Plain C++, no Rack: everything here is tested in test/test_brecan.cpp.
// Signals are in volts.
#pragma once
#include <cstdint>
#include <memory>

namespace brecan {

const int BANDS = 3; // low, middle, high
enum Circuit { WARM, HARD, FUZZ, FOLD, CIRCUITS };
const int BLOCK = 16;   // controls are read once in this many samples
const int LATENCY = 16; // samples everything is held back by, whatever the oversampling
const float CEILING = 12.f; // the most that ever comes out, in volts

// ---------------------------------------------------------------- the laws

// INPUT, 0 to 1: -12 dB to +36 dB, 0 dB a quarter of the way up.
float inputGain(float knob);
// LEVEL and OUTPUT, 0 to 1: nothing at the bottom, 0 dB three quarters of the
// way up, +6 dB at the top.
float levelGain(float knob);
// The two splits, 0 to 1: 40 to 800 Hz, and 800 Hz to 10 kHz.
float splitLowHz(float knob);
float splitHighHz(float knob);
// How much a circuit amplifies ahead of its clipping, for DRIVE 0 to 1. For
// FOLD, how many times over the wave is pushed past its limit.
float circuitGain(int circuit, float drive);
// A circuit's curve on a steady supply: in and out in units of that supply.
float shape(int circuit, float v);
// What a circuit's output is multiplied by so that a 5 V sine comes out about
// as loud as it went in, whatever the DRIVE.
float compensation(int circuit, float drive);
// The loop's pitch: TUNE -1 to 1 is three octaves either side of C4, and V/OCT
// is added to it. 0 V with TUNE in the middle is C4.
float tuneHz(float tune, float voct);
// FEEDBACK, 0 to 1, as the gain round the loop before the circuits' own.
float feedbackGain(float knob);
// DAMP, 0 to 1, as how narrowly the loop is held to its pitch (a filter's Q).
float dampQ(float knob);
// SPEED, 0 to 1: how long the follower takes to let go, in seconds.
float followerSeconds(float speed);
// Where STARVE leaves the supply, 1 being whole, and how large a signal it
// swallows (in units of 5 V).
float starvedSupply(float starve);
float starvedGate(float starve);

// ---------------------------------------------------------------- controls

struct BandControls {
	int circuit = WARM;
	float drive = 0.f;   // 0 to 1, its knob and CV together
	float level = 0.75f; // 0 to 1
	bool solo = false;
};

struct Controls {
	float input = 0.25f;
	float splitLow = 0.441215f, splitHigh = 0.362783f; // 150 Hz and 2 kHz
	float drive = 0.f; // for all three bands, added to each one's own
	BandControls band[BANDS];
	float starve = 0.f, sag = 0.f;
	float feedback = 0.f;
	float tune = -1.f / 3.f; // C3
	float voct = 0.f;        // volts
	float damp = 0.5f;
	bool inverted = false;
	float env = 0.f;   // -1 to 1
	float speed = 0.4f;
	float mix = 1.f;
	float output = 0.75f;
	bool stereo = false;      // both inputs in use
	bool sidechained = false; // the follower listens to the sidechain
	int oversample = 4;       // 2, 4 or 8
};

// One sample's worth of jacks.
struct Frame {
	float in[2] = {0.f, 0.f};
	float sidechain = 0.f;
	float out[2] = {0.f, 0.f};
	float env = 0.f; // the follower, 0 to 10 V
};

class Engine {
public:
	Engine();
	~Engine();
	void setSampleRate(float sampleRate);
	void seed(uint32_t seed);
	void reset();
	void process(const Controls& c, Frame& frame);

	float supply() const;        // where the supply stands, 1 being whole
	float heat(int band) const;  // how hard a band is clipping, 0 to 1
	float inputPeak() const;     // the level reaching the circuits, in volts
	float loopHz() const;        // the pitch the loop is held to
	float loopDelay() const;     // how long the loop's delay line is, in samples
	bool looping() const;        // FEEDBACK is up

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};

} // namespace brecan
