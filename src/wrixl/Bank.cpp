// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Bank.hpp"
#include <cmath>

namespace wrixl {

namespace {

const double PI = 3.14159265358979323846;
const double FALL = 6.907755279;       // 60 dB, in nepers
const double VOLTS = 5.0;              // the bridge's unit of motion
const double RING_REF = FALL / 0.5;    // rings longer than half a second are fed more
const double DAMPED = FALL / 0.03;     // a hand on them: 60 dB in 30 ms
const double STRUCK = 5.0;             // the hardest blow, in volts
const double CLIMB_SQUARE = 20.0;      // per second at full
const double CLIMB_CUBE = 20.0;
const double CLIMB_WIDE = 9.0;         // the push stops growing so fast past three units, squared
const double GUARD = 40.0;             // no filter rings past this
const double TOGETHER = 0.4;           // the six notes summed at the main outputs

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

const char* const NAMES[SETS] = {"HARMONICS", "ODD HARMONICS", "OCTAVES AND FIFTHS", "MAJOR", "MINOR", "FOURTHS", "PENTATONIC", "CLUSTER"};
const double RATIOS[3][NOTES] = {{1, 2, 3, 4, 5, 6}, {1, 3, 5, 7, 9, 11}, {1, 1.5, 2, 3, 4, 6}};
const int SEMITONES[5][NOTES] = {{0, 4, 7, 12, 16, 19}, {0, 3, 7, 12, 15, 19}, {0, 5, 10, 15, 20, 25}, {0, 2, 4, 7, 9, 12}, {0, 1, 2, 3, 4, 5}};

// Straight to 6 V and bent from there, never past 10 V.
inline float softLimit(double v) {
	const double a = std::fabs(v);
	if (a <= 6.0)
		return (float) v;
	const double bent = 6.0 + 4.0 * std::tanh((a - 6.0) / 4.0);
	return (float) (v < 0.0 ? -bent : bent);
}

} // namespace

const char* setName(int set) { return NAMES[set < 0 ? 0 : (set >= SETS ? SETS - 1 : set)]; }

double setInterval(int set, int note) {
	set = set < 0 ? 0 : (set >= SETS ? SETS - 1 : set);
	note = note < 0 ? 0 : (note >= NOTES ? NOTES - 1 : note);
	if (set < 3)
		return std::log2(RATIOS[set][note]);
	return SEMITONES[set - 3][note] / 12.0;
}

double ringTime(float knob) { return 0.005 * std::pow(12000.0, clampd(knob, 0.0, 1.0)); }

double tieRate(float knob) {
	const double k = clampd(knob, 0.0, 1.0);
	if (k < 0.03)
		return 0.0;
	return 0.05 * std::pow(600.0, (k - 0.03) / 0.97);
}

double nearCents(float knob) {
	const double k = clampd(knob, 0.0, 1.0);
	return 100.0 * k * k;
}

Bank::Bank() { reset(); }

void Bank::setRate(double r) {
	if (!(r > 0.0) || r == rate)
		return;
	rate = r;
	divider = 0;
}

void Bank::reset() {
	for (int i = 0; i < FILTERS; i++)
		zr[i] = zi[i] = 0.0;
	damp = bridgeLevel = 0.0;
	divider = 0;
}

double Bank::length(int i) const { return std::sqrt(zr[i] * zr[i] + zi[i] * zi[i]); }

double Bank::ringing() const {
	double sum = 0.0;
	for (int i = 0; i < FILTERS; i++)
		sum += zr[i] * zr[i] + zi[i] * zi[i];
	return sum;
}

double Bank::energy() const {
	double sum = 0.0, s = 0.0;
	for (int i = 0; i < FILTERS; i++) {
		sum += 0.5 * omega[i] * (zr[i] * zr[i] + zi[i] * zi[i]);
		s += zr[i];
	}
	// what the bridge holds when its give is uneven: the hill whose slope pushes back
	const double x = s / VOLTS;
	const double hill = CLIMB_WIDE * (climbSquare * (x - 3.0 * std::atan(x / 3.0)) + climbCube * (0.5 * x * x - 0.5 * CLIMB_WIDE * std::log(1.0 + x * x / CLIMB_WIDE)));
	return sum + climbAmount * VOLTS * VOLTS * hill;
}

void Bank::update(const Controls& c) {
	const double T = 1.0 / rate;
	const double p = std::isfinite(c.pitch) ? clampd(c.pitch, -6.0, 6.0) : 0.0;
	const double root = 261.6255653 * std::pow(2.0, p);
	const double stretch = 2.0 * clampd(c.spread, 0.0, 1.0);
	const double above = std::pow(2.0, nearCents(c.near) / 1200.0);
	const double own = FALL / ringTime(c.ring);
	damp += ((c.damp ? 1.0 : 0.0) - damp) * (1.0 - std::exp(-8.0 * T / 0.002));
	const double gamma = own + damp * DAMPED;
	const double shrink = std::exp(-gamma * T);
	const double fed = own >= RING_REF ? 1.0 : std::sqrt(RING_REF / own);
	const double in = clampd(c.in, 0.0, 1.0);
	const double feed = clampd(c.feed, 0.0, 1.0);
	const double share = 1.0 / std::sqrt(1.0 + feed * feed);
	const double tilt = clampd(c.tilt, -1.0, 1.0);
	const int given = c.own < 0 ? 0 : (c.own > NOTES ? NOTES : c.own);
	for (int n = 0; n < NOTES; n++) {
		double interval;
		if (given > 0) {
			const double v = c.ownVolts[n % given];
			interval = (std::isfinite(v) ? clampd(v, -10.0, 10.0) : 0.0) + (double) (n / given);
		}
		else
			interval = setInterval(c.set, n);
		const double a = root * std::pow(2.0, stretch * interval);
		const double lean_ = std::pow(10.0, tilt * 0.6 * ((double) n - 2.5) / 2.5); // 12 dB from the middle to an end
		for (int side = 0; side < 2; side++) {
			const int i = 2 * n + side;
			const double f = clampd(side ? a * above : a, 10.0, 0.45 * rate);
			const double w = 2.0 * PI * f;
			freq[i] = f;
			omega[i] = w;
			turnRe[i] = shrink * std::cos(w * T);
			turnIm[i] = shrink * std::sin(w * T);
			weight[i] = (side ? feed : 1.0) * share * lean_;
			drive[i] = T * 2.0 * own * fed * 4.0 * in * in * weight[i];
			lean[i] = (1.0 - turnRe[i]) / turnIm[i]; // gamma / w, made exact for a sample's step
		}
	}
	// The tie is one complex number: its real part the lossy bridge, its imaginary part the springy one.
	tieHz = tieRate(c.tie);
	const double size = PI * tieHz;
	const double angle = 0.5 * PI * clampd(c.bridge, 0.0, 1.0);
	const double lossy = size * std::sin(angle), springy = size * std::cos(angle);
	const double fall = std::exp(-(double) FILTERS * T * lossy);
	bridgeRe = fall * std::cos((double) FILTERS * T * springy);
	bridgeIm = -fall * std::sin((double) FILTERS * T * springy);
	const double climb = clampd(c.climb, 0.0, 1.0);
	climbAmount = climb * climb;
	climbSquare = CLIMB_SQUARE;
	climbCube = CLIMB_CUBE;
	bridgeStep = 1.0 - std::exp(-T / 0.01);
}

void Bank::process(const Controls& c, const Input& in, Output& out) {
	if (--divider <= 0) {
		divider = 8;
		update(c);
	}
	const double T = 1.0 / rate;
	const double sound = std::isfinite(in.sound) ? clampd(in.sound, -100.0, 100.0) : 0.0;

	// Each filter turns and shrinks, and takes in its share of the sound.
	double sumRe = 0.0, sumIm = 0.0;
	for (int i = 0; i < FILTERS; i++) {
		const double r = zr[i] * turnRe[i] - zi[i] * turnIm[i];
		const double m = zr[i] * turnIm[i] + zi[i] * turnRe[i];
		zr[i] = r + drive[i] * sound;
		zi[i] = m;
	}
	// A blow starts a filter from rest, so that what is heard begins at nothing.
	for (int n = 0; n < NOTES; n++) {
		const float hard = in.strike[n];
		if (hard > 0.f && std::isfinite(hard)) {
			const double blow = STRUCK * (hard > 1.f ? 1.0 : (double) hard);
			zi[2 * n] -= blow * weight[2 * n];
			zi[2 * n + 1] -= blow * weight[2 * n + 1];
		}
	}
	for (int i = 0; i < FILTERS; i++) {
		sumRe += zr[i];
		sumIm += zi[i];
	}
	// The bridge: the sum is turned and shrunk by the tie, exactly, and every filter is moved by
	// its twelfth of the difference. The part of the ring that is not in the sum is not touched.
	{
		const double r = sumRe * bridgeRe - sumIm * bridgeIm;
		const double m = sumRe * bridgeIm + sumIm * bridgeRe;
		const double dr = (r - sumRe) / (double) FILTERS, dm = (m - sumIm) / (double) FILTERS;
		for (int i = 0; i < FILTERS; i++) {
			zr[i] += dr;
			zi[i] += dm;
		}
		sumRe = r;
		sumIm = m;
	}
	// CLIMB: the bridge pushes back out of proportion to how far it is moved, on every filter alike.
	if (climbAmount > 0.0) {
		const double x = sumRe / VOLTS, x2 = x * x;
		const double push = T * climbAmount * VOLTS * (climbSquare * x2 + climbCube * x2 * x) / (1.0 + x2 / CLIMB_WIDE);
		for (int i = 0; i < FILTERS; i++)
			zi[i] += push;
		sumIm += (double) FILTERS * push;
	}
	bridgeLevel += (std::sqrt(sumRe * sumRe + sumIm * sumIm) - bridgeLevel) * bridgeStep;

	double wetLeft = 0.0, wetRight = 0.0;
	for (int n = 0; n < NOTES; n++) {
		const int a = 2 * n, b = a + 1;
		double la = zr[a] * zr[a] + zi[a] * zi[a], lb = zr[b] * zr[b] + zi[b] * zi[b];
		if (la > GUARD * GUARD) {
			const double k = GUARD / std::sqrt(la);
			zr[a] *= k;
			zi[a] *= k;
			la = GUARD * GUARD;
		}
		if (lb > GUARD * GUARD) {
			const double k = GUARD / std::sqrt(lb);
			zr[b] *= k;
			zi[b] *= k;
			lb = GUARD * GUARD;
		}
		// what is heard of a filter is its band-pass: nothing at the bottom, nothing at the top
		const double ya = zr[a] - lean[a] * zi[a], yb = zr[b] - lean[b] * zi[b];
		const double heard = c.hear <= 0 ? ya : (c.hear >= 2 ? yb : 0.70710678 * (ya + yb));
		out.note[n] = softLimit(heard);
		const double total = la + lb;
		const double level = 1.4 * std::sqrt(total);
		out.level[n] = (float) (level > 10.0 ? 10.0 : level);
		out.sway[n] = (float) (5.0 * (la - lb) / (total + 1e-4));
		wetLeft += c.stereo ? ya : heard;
		wetRight += c.stereo ? yb : heard;
	}
	const double mix = clampd(c.mix, 0.0, 1.0);
	const double dl = std::isfinite(in.dryLeft) ? clampd(in.dryLeft, -100.0, 100.0) : 0.0;
	const double dr = std::isfinite(in.dryRight) ? clampd(in.dryRight, -100.0, 100.0) : 0.0;
	out.left = softLimit(dl * (1.0 - mix) + TOGETHER * mix * wetLeft);
	out.right = softLimit(dr * (1.0 - mix) + TOGETHER * mix * wetRight);
	const double moving = 0.7 * bridgeLevel;
	out.bridge = (float) (moving > 10.0 ? 10.0 : moving);
}

} // namespace wrixl
