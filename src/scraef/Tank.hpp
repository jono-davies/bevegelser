// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Scræf's engine: a spring tank made in code. Three springs, each a loop:
// the way out to the pickup and the way back, with a chain of all-pass
// filters that makes each echo a rising chirp, what the spring loses a
// trip, and a case it can be thrown against. Round them a driver, a
// feedback, a hand that damps, and a giving-way under their own work. One
// wave is carried on each spring and no more. Plain C++11, no Rack code
// (see test/test_scraef.cpp).
#pragma once
#include "../eft/Parts.hpp"
#include <cstdint>
#include <vector>

namespace scraef {

const int SPRINGS = 3;
const int SECTIONS = 48;      // two-pole all-passes a spring: half on the way out, half on the way back
const int HALF = SECTIONS / 2;
const int BLOCK = 32;         // samples between looks at the controls

const float TRIP = 0.042f;       // s: there and back along the middle spring, TENSION in the middle
const float TOP = 4000.f;        // Hz: what a spring passes, TENSION in the middle
const float TOP_BEND = 1.16f;    // octaves the top moves for an octave of tension: 800 Hz two octaves slack
const float TIGHT = 1.585f;      // octaves: the knob's tight end, a third of the trip
const float SLACK = 2.f;         // octaves: its slack end, four times the trip
const float TIGHTEST = 3.f;      // octaves: as tight as a voltage can make it
const float WIDEST = 1.585f;     // octaves between the shortest spring and the longest, SPREAD at full
const float PLACE[SPRINGS] = {-0.5f, -0.08f, 0.5f}; // where each spring is in that width
const float SLIDE = 0.025f;      // s: how a changed length is come to
const float DECAY_LEAST = 0.5f, DECAY_MOST = 10.f; // s
const float WALL_FAR = 60.f, WALL_NEAR = 1.5f;     // V: how far a spring can be thrown, CASE at each end
const float WALL_SLACK = 0.5f;   // the wall is this much nearer for a spring two octaves slack
const float BOUNCE = 0.5f;       // how much of what goes past the wall is thrown back
const float STRIKE_VOLTS = 24.f; // V: a full strike
const float DRIVER = 12.f;       // V: where the driver gives way
const float HAND_FAST = 0.03f, HAND_MID = 0.2f;    // s: how long a tail lasts under the hand, at full and at the middle
const float GIVE_OCTAVES = 2.f;  // how slack a worked spring goes
const float SWAY_TIGHT = 0.006f, SWAY_SLACK = 0.04f; // of its length, SWAY at full
const float DAMP_MOST = 0.6f;    // of the top of the sound, lost a trip with DAMP at full
const float KNEE = 6.f, CEILING = 10.f;            // V: the outputs' soft limit

// What the knobs are in the engine's units.
float tensionOctaves(float knob);  // -1 to 1: slack to tight
float decaySeconds(float knob);    // 0 to 1
float driveGain(float knob);       // 0 to 1; 0.4 is as it comes in
float wallVolts(float knob);       // 0 to 1: far to near
float handSeconds(float knob);     // 0 to 1: lightly to firmly
float limit(float volts);

struct Controls {
	float tension = 0.f;    // octaves, from the knob
	float bend = 0.f;       // octaves more, from a voltage
	float give = 0.f, recover = 0.5f;
	float decay = 2.5f;     // s
	float damp = 0.5f;
	float drive = 1.f;      // gain
	float wall = 15.f;      // V
	float feed = 0.f;
	float where = 0.f;      // 0 the end, 1 the middle
	float hand = 1.f;       // how firmly
	bool handOn = false;
	int springs = 3;
	float spread = 0.48f;
	float sway = 0.25f;
	float width = 1.f;
	float mix = 1.f;
};

struct Input {
	float left = 0.f, right = 0.f;
	float strike[SPRINGS] = {0.f, 0.f, 0.f}; // how hard, 0 to 1, on the sample a blow lands; else 0
};

struct Output {
	float left = 0.f, right = 0.f;
	float spring[SPRINGS] = {0.f, 0.f, 0.f};
	float motion = 0.f; // V, 0 to 10
	bool clash = false; // on the sample a spring meets the case
	float droop = 0.f;  // 0 to 1: how far GIVE has let them go
};

struct Low2 {
	double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
	void set(double ofRate);
	void clear() { z1 = z2 = 0.0; }
	float process(float x) {
		const double y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return (float) y;
	}
};

// A blow: a short rounded push, softer and so duller the lighter it is.
struct Blow {
	int at = 0, length = 0, wait = 0;
	float size = 0.f;
	bool going() const { return at < length; }
	void start(float volts, int samples, int after) {
		size = volts;
		length = samples < 2 ? 2 : samples;
		at = 0;
		wait = after < 0 ? 0 : after;
	}
	float next();
};

struct Spring {
	std::vector<float> out, back; // driver to pickup, pickup to driver
	double half = 0.0, halfTo = 0.0; // samples: one way, as it is and as it is to be
	double rest = 0.0;               // samples: one way with TENSION in the middle
	double a1[SECTIONS], a2[SECTIONS], z1[SECTIONS], z2[SECTIONS];
	double madeFor = 0.0; // the top the all-passes are set for, Hz
	double top = TOP;
	float g = 0.f, into = 0.f; // what is kept a trip, and how much of the driver goes in
	float dampK = 1.f, dampBy = 0.f, low = 0.f, highK = 0.f, high = 0.f, dc = 0.f;
	Low2 pickup, pickup2, mouth; // what a spring passes: nothing much over its top, in or out
	double swayA = 0.0, swayB = 0.0;
	Blow direct, thrown; // the two ways a blow goes from where it lands
	int ahead = 0;       // samples: how far along the way out the direct one is put
	float heard = 0.f;   // at the pickup
	float on = 1.f;      // 1 in the tank, 0 out of it
	bool touching = false, cleared = true;
	int free = 0;        // samples since it was last at the wall
	float reach = 0.f;   // how far it is thrown, of the way to the wall

	void clear();
	void tune(double sampleRate);
};

struct Tank {
	float rate = 0.f;
	bool ready = false;
	int size = 0, w = 0, count = 0, turn = 0;
	Spring spring[SPRINGS];
	std::vector<double> held; // how much the hand had taken by each sample
	double taken = 0.0;       // and by now, in nepers
	float hand = 0.f;         // 0 off to 1 on, smoothed
	double grip = 0.0;        // nepers a sample at full
	float handFade = 0.f;
	eft::Supply supply;
	float octaves = 0.f;  // where the tension is to be
	float wall = 15.f, wallNow = 15.f;
	float drive = 1.f, feed = 0.f, fed = 0.f;
	float panL[SPRINGS], panR[SPRINGS], dry = 0.f, wet = 1.f, share = 1.f;
	float swayDepth = 0.f;
	float env = 0.f, envUp = 0.f, envDown = 0.f, onStep = 0.f;
	double slide = 0.0;
	bool holds = false;
	int n = 3;

	void setRate(float sampleRate);
	void reset();
	void process(const Controls& c, const Input& in, Output& out);

	// for the screen
	float tripSeconds(int k) const { return rate > 0.f ? (float) (2.0 * spring[k].half / rate) : 0.f; }
	float octavesNow(int k) const;
	float reach(int k) const { return spring[k].reach; }
	bool touching(int k) const { return spring[k].touching; }
	float handNow() const { return hand; }
	bool holdsItselfUp() const { return holds; }
	float top(int k) const { return (float) spring[k].top; }

  private:
	void slow(const Controls& c);
	float stop(Spring& s, float x, bool& clash);
};

} // namespace scraef
