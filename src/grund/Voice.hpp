// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Grund's engine: a bass voice in two layers on one count of phase. A sine
// sub that nothing is done to but its loudness, and a top (two saws, a drive,
// a filter) whose lows are cut by the note before and after the drive, so
// that the sub is the only thing at the bottom. A kick ducks the voice and
// puts its wave at a set place. No Rack code.
#pragma once

namespace grund {

const int OVER = 4;      // the top is made at four times the sample rate
const int TAPS = 97;     // of the filter that brings it back down
const int LATENCY = 12;  // samples the whole voice is behind its inputs
const int SLOTS = 4;     // waves that can be crossfading at once
const float C4 = 261.6256f;
const float SUB_VOLTS = 5.f;  // the sub at full, EVEN at nothing
const float TOP_VOLTS = 2.5f; // the top at full, for a wave of height one
const float RAIL = 12.f;

struct Controls {
	float pitch = -2.f;   // the note in volts, 0 V at C4
	bool gate = false;
	bool slide = false;   // a gate: the next note slides
	float accent = 1.f;   // 0 to 1, read as a note starts
	float glide = 0.06f;  // seconds

	float sub = 1.f;      // level, 0 to 1
	float imply = 0.f;    // 0 the note, 1 its second and third harmonics alone
	float floorHz = 30.f; // the lowest the sub will go
	float even = 0.f;     // 0 to 1: 9 dB of lean across 30 to 160 Hz

	float wave = 0.f;     // 0 saw, 1 square
	float reese = 12.f;   // cents the second saw is sharp
	float split = 2.f;    // where the top begins, times the note
	float drive = 0.33f;
	int kind = 0;         // 0 warm, 1 hard, 2 fold
	float cutoff = 3.f;   // octaves over three under the note's eighth harmonic, 0 to 9
	float res = 0.15f;
	float env = 0.5f;     // how far the filter's envelope opens it, 0 to 1 of 6 octaves
	float fAtt = 0.001f, fDec = 0.25f; // the filter's envelope, seconds
	float top = 0.5f;     // level, 0 to 1

	bool kickPatched = false;
	float kick = 0.f;     // volts at the KICK jack
	float duck = 0.75f;
	float ret = 0.15f;    // seconds to come back
	float phase = 0.f;    // 0 to 1 of a cycle
	bool lock = true;
	float fall = 0.f;     // octaves
	float fallTime = 0.06f;

	float a = 0.002f, d = 0.3f, s = 0.75f, r = 0.15f;

	bool duckSubOnly = false;
	bool startAtNote = true;
};

struct Output {
	float sub = 0.f;   // volts
	float topL = 0.f, topR = 0.f;
	float room = 1.f;  // 1 free, 0 at the bottom of a full duck
	float env = 0.f;   // the loudness envelope, 0 to 1
	float fenv = 0.f;  // the filter's
	float hz = 0.f;    // the pitch being played, FALL and glide included
	float subHz = 0.f; // where the sub is, FLOOR included
	bool kicked = false;
};

// The sub's wave at a place in the note's cycle: the note, moved up by FLOOR,
// into its harmonics by IMPLY and leaned by EVEN. Height one is full.
float subShape(double phase, float hz, float floorHz, float imply, float even, float* soundsAt = nullptr);

class Voice {
public:
	Voice();
	void setRate(float sampleRate);
	void reset();
	void process(const Controls& c, Output& o);
	long restarts() const { return restartCount; }

	// What L and R may reach.
	static float rail(float v) { return v > RAIL ? RAIL : (v < -RAIL ? -RAIL : v); }

private:
	struct Svf { double a = 0., b = 0.; };
	struct Coef { double a1 = 0., a2 = 0., a3 = 0., k = 0.; };
	struct Slot { double p1 = 0., p2 = 0.; float g = 0.f, g0 = 0.f, u = 0.f; int state = 0; };

	void restart(double phase);
	void startGlide(float target, float glide);
	static void setCoef(Coef& c, double g, double k);
	static inline void tick(Svf& s, const Coef& c, double x, double& low, double& high);

	float sr = 48000.f;

	// the note
	bool have = false, gateWas = false, gliding = false, noteSlides = false;
	float cur = -2.f, goal = -2.f, glideRate = 0.f, accent = 1.f;
	long sinceGate = 0;

	// the envelopes
	int stage = 0, fStage = 0;
	float level = 0.f, fLevel = 0.f;

	// the kick
	float follower = 0.f;
	bool armed = false, kickPatchedWas = false;
	bool ducking = false, falling = false;
	float duckW = 0.f, duckFrom = 0.f;
	long duckT = 0, fallT = 0;

	// the waves
	Slot slots[SLOTS];
	long restartCount = 0;

	// the top's filters, left and right
	Svf hp1[2][4], hp2[2][4], lp[2][2], pre1[2];
	float taps[TAPS];
	float hist[2][TAPS];
	int histAt = 0;
	float held[LATENCY];
	int heldAt = 0;
};

} // namespace grund
