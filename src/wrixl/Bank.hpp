// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wrixl's filters: six notes, two resonant filters to a note, all twelve on
// one bridge. Each filter is one complex number that turns at its pitch and
// shrinks at its rate of decay. The bridge is their sum, and each filter has a
// share of that sum taken from it: so a ring passes between filters tuned
// close, to and fro where the bridge is springy, and where it is lossy the
// part of the ring that shakes the bridge dies first. No Rack code.
#pragma once

namespace wrixl {

const int NOTES = 6;
const int FILTERS = 12; // filter 2n is note n's A, 2n + 1 its B
const int SETS = 8;

const char* setName(int set);
double setInterval(int set, int note); // octaves above the root
double ringTime(float knob);           // seconds for a filter alone to fall 60 dB
double tieRate(float knob);            // times a second; 0 is no tie
double nearCents(float knob);          // how far B is above A

struct Controls {
	float pitch = -1.f;        // the root in volts, 0 V at C4
	int set = 0;               // which set of notes
	int own = 0;               // how many notes a cable gives, 0 for none
	float ownVolts[NOTES] = {}; // those notes, in volts above the root
	float spread = 0.5f;       // 0 all on the root, 0.5 as the set says, 1 twice that
	float near = 0.2f;
	float ring = 0.7117f;
	float tie = 0.5894f;
	float bridge = 0.5f;       // 0 springy, 1 lossy
	float climb = 0.f;
	float feed = 0.f;          // 0 to A alone, 1 to both alike
	float tilt = 0.f;          // -1 toward the low notes, 1 toward the high
	float in = 0.5f;
	float mix = 1.f;
	int hear = 1;              // 0 A, 1 both, 2 B
	bool damp = false;
	bool stereo = false;       // A to the left and B to the right
};

struct Input {
	float sound = 0.f;           // what the filters hear
	float dryLeft = 0.f, dryRight = 0.f;
	float strike[NOTES] = {};    // above 0, a blow this sample, 1 the hardest
};

struct Output {
	float left = 0.f, right = 0.f;
	float note[NOTES] = {};
	float level[NOTES] = {}; // 0 to 10 V
	float sway[NOTES] = {};  // 5 V all in A, -5 V all in B
	float bridge = 0.f;      // 0 to 10 V
};

class Bank {
public:
	Bank();
	void setRate(double rate);
	void reset();
	void process(const Controls& c, const Input& in, Output& out);

	double pitch(int filter) const { return freq[filter]; } // Hz
	double re(int filter) const { return zr[filter]; }
	double im(int filter) const { return zi[filter]; }
	double length(int filter) const;
	double ringing() const;  // the sum of the squares of the lengths
	double energy() const;   // each square weighed by its pitch, with what the bridge holds
	double bridgeMotion() const { return bridgeLevel; }
	double tieNow() const { return tieHz; }

private:
	void update(const Controls& c);

	double rate = 48000.0;
	int divider = 0;
	double zr[FILTERS] = {}, zi[FILTERS] = {};
	double freq[FILTERS] = {}, omega[FILTERS] = {};
	double turnRe[FILTERS] = {}, turnIm[FILTERS] = {};
	double drive[FILTERS] = {}, weight[FILTERS] = {}, lean[FILTERS] = {};
	double bridgeRe = 1.0, bridgeIm = 0.0; // what a sample does to the sum
	double climbSquare = 0.0, climbCube = 0.0, climbAmount = 0.0;
	double damp = 0.0, bridgeLevel = 0.0, bridgeStep = 0.0;
	double tieHz = 0.0;
};

} // namespace wrixl
