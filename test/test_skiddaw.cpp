// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Skiddaw's frame of stones, checked by numbers: that a set is the same every
// time, that each stone's modes are where its size puts them, that a stone
// sounds its note and rings as long as reckoned, that the mallet, the place
// struck, the hand and the roll do what the manual says, and what it costs.
#include "../src/skiddaw/Stones.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace skiddaw;

static std::string f(const char* format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof text, format, args);
	va_end(args);
	return text;
}
static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static const double PI = 3.14159265358979323846;
static double dB(double ratio) { return 20. * std::log10(std::max(ratio, 1e-12)); }
static double cents(double a, double b) { return 1200. * std::log2(a / b); }

// A frame, its knobs and what came out of it.
struct Rig {
	Frame fr;
	Knobs k;
	Heard o;
	float sr;
	bool hand = false;
	std::vector<float> l, r;
	float most = 0.f;
	bool finite = true;
	explicit Rig(float rate = 48000.f) : sr(rate) {
		fr.setRate(rate);
		k.found = 0.f;
		fr.set(k);
	}
	void step() {
		fr.process(k, hand, o);
		l.push_back(o.l);
		r.push_back(o.r);
		most = std::max(most, std::max(std::fabs(o.l), std::fabs(o.r)));
		finite = finite && std::isfinite(o.l) && std::isfinite(o.r) && std::isfinite(o.env);
	}
	void run(double seconds) {
		const long n = (long) std::floor(seconds * sr + 0.5);
		for (long i = 0; i < n; i++)
			step();
	}
	void strike(int stone, float vel = 0.7f) {
		fr.set(k);
		fr.strike(stone, vel);
	}
	void clear() {
		l.clear();
		r.clear();
	}
	long at(double seconds) const { return (long) std::floor(seconds * sr + 0.5); }
	// How much of a pitch is in the left side between two times, as the size of a sine.
	double amp(double hz, double from, double to) const {
		const long a = at(from), b = std::min((long) l.size(), at(to));
		double re = 0., im = 0., wsum = 0.;
		for (long i = a; i < b; i++) {
			const double w = 0.5 - 0.5 * std::cos(2. * PI * (i - a + 0.5) / (b - a));
			const double ph = 2. * PI * hz * i / sr;
			re += w * l[i] * std::cos(ph);
			im += w * l[i] * std::sin(ph);
			wsum += w;
		}
		return 2. * std::sqrt(re * re + im * im) / std::max(wsum, 1e-9);
	}
	// The loudest pitch near a guess.
	double pitch(double guess, double from, double to) const {
		double best = guess, top = 0.;
		for (double hz = guess * 0.97; hz <= guess * 1.03; hz += 0.5) {
			const double a = amp(hz, from, to);
			if (a > top) {
				top = a;
				best = hz;
			}
		}
		double lo = best - 0.5, hi = best + 0.5;
		for (int i = 0; i < 40; i++) {
			const double m1 = lo + (hi - lo) / 3., m2 = hi - (hi - lo) / 3.;
			if (amp(m1, from, to) < amp(m2, from, to))
				lo = m1;
			else
				hi = m2;
		}
		return 0.5 * (lo + hi);
	}
	double rms(double from, double to) const {
		const long a = at(from), b = std::min((long) l.size(), at(to));
		double sum = 0.;
		for (long i = a; i < b; i++)
			sum += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
		return std::sqrt(sum / std::max(1L, b - a));
	}
};

static bool same(const Stone& a, const Stone& b) {
	bool s = a.hz == b.hz && a.cents == b.cents && a.length == b.length && a.dull == b.dull && a.ringScale == b.ringScale;
	for (int m = 0; m < NUM_MODES; m++)
		s = s && a.ratio[m] == b.ratio[m] && a.gain[m] == b.gain[m];
	return s;
}

static const int A4 = 21; // the stone at 440 Hz

TEST(the_set) {
	Knobs k;
	k.found = 0.8f;
	bool alike = true;
	int differ = 0;
	for (int i = 0; i < NUM_STONES; i++) {
		alike = alike && same(makeStone(i, k), makeStone(i, k));
		Knobs other = k;
		other.set = 3;
		if (!same(makeStone(i, k), makeStone(i, other)))
			differ++;
	}
	check(alike, "a set is the same stones every time");
	check(differ == NUM_STONES, f("another set is other stones (%d of %d differ)", differ, NUM_STONES));

	// sawn and chosen
	k.found = 0.f;
	bool even = true;
	for (int i = 0; i < NUM_STONES; i++) {
		const Stone s = makeStone(i, k);
		even = even && s.cents == 0.f && s.ringScale == 1.f && !s.dull && std::fabs(cents(s.hz, C3 * std::exp2(i / 12.)) ) < 0.01;
	}
	check(even, "FOUND at nothing: every stone on its note, none dull, all ringing alike");
	const Stone low = makeStone(0, k), high = makeStone(60, k);
	check(std::fabs(low.ratio[1] - 2.7565f) < 0.02f && std::fabs(low.ratio[2] - 5.4039f) < 0.08f,
		f("a long thin stone is a plain bar: its modes at %.3f and %.3f times the note", low.ratio[1], low.ratio[2]));
	check(high.ratio[1] > 2.2f && high.ratio[1] < 2.65f && high.ratio[2] < 4.9f,
		f("a short stubby stone's overtones are lower: %.3f and %.3f", high.ratio[1], high.ratio[2]));

	// as the fell left them
	for (float found : {0.25f, 0.5f, 1.f}) {
		k.found = found;
		float far = 0.f, wide = 0.f, longest = 0.f, shortest = 10.f;
		int dull = 0;
		for (int i = 0; i < NUM_STONES; i++) {
			const Stone s = makeStone(i, k);
			Knobs sawn = k;
			sawn.found = 0.f;
			const Stone t = makeStone(i, sawn);
			far = std::max(far, std::fabs(s.cents));
			for (int m = 1; m < NUM_MODES; m++)
				wide = std::max(wide, std::fabs(s.ratio[m] / t.ratio[m] - 1.f));
			longest = std::max(longest, s.ringScale);
			shortest = std::min(shortest, s.ringScale);
			dull += s.dull;
		}
		check(far <= 35.f * found + 0.01f && far > 20.f * found, f("FOUND %.2f: no stone more than %.0f cents out (%.1f)", found, 35.f * found, far));
		check(wide <= 0.25f * found + 0.001f && wide > 0.15f * found, f("FOUND %.2f: overtones moved by up to %.0f%% (%.1f%%)", found, 25.f * found, 100.f * wide));
		check(longest <= std::exp2(found) + 0.001f && shortest >= std::exp2(-found) - 0.001f && longest > 1.2f * shortest,
			f("FOUND %.2f: rings from %.2f to %.2f of the usual", found, shortest, longest));
		check(dull == dullCount(found), f("FOUND %.2f: %d dull stones", found, dull));
	}
	check(dullCount(0.49f) == 0 && dullCount(0.5f) == 5 && dullCount(1.f) == 15, f("dull stones: none under the middle, %d at it, %d at the top", dullCount(0.5f), dullCount(1.f)));
	// a stone dull at the middle is dull at the top too
	k.found = 0.5f;
	bool kept = true;
	for (int i = 0; i < NUM_STONES; i++) {
		Knobs top = k;
		top.found = 1.f;
		if (makeStone(i, k).dull && !makeStone(i, top).dull)
			kept = false;
	}
	check(kept, "turning FOUND up adds dull stones and takes none back");
}

TEST(sizes) {
	Knobs k;
	k.found = 0.f;
	const Stone cs3 = makeStone(1, k), c8 = makeStone(60, k);
	check(cs3.length > 0.98f && cs3.length < 1.08f, f("the stone at C#3 is about as long as the longest at Keswick, 1.03 m (%.3f m)", cs3.length));
	check(c8.length > 0.165f && c8.length < 0.2f, f("the stone at C8 is about as long as the shortest, 18.5 cm (%.1f cm)", 100.f * c8.length));
	bool shorter = true, falls = true;
	for (int i = 1; i < NUM_STONES; i++) {
		shorter = shorter && makeStone(i, k).length < makeStone(i - 1, k).length;
		falls = falls && makeStone(i, k).ratio[NUM_BEND] < makeStone(i - 1, k).ratio[NUM_BEND];
	}
	check(shorter, "each stone is shorter than the one below it");
	const float lowTwist = makeStone(0, k).ratio[NUM_BEND], highTwist = c8.ratio[NUM_BEND];
	check(falls && lowTwist > 5.5f && highTwist < 1.7f, f("the twist comes down the frame: %.2f times the note on the lowest stone, %.2f on the highest", lowTwist, highTwist));
	// TUNE: larger stones, alike in every way
	Knobs down = k;
	down.tune = -1.f;
	const Stone big = makeStone(A4, down), usual = makeStone(A4, k);
	bool alike = true;
	for (int m = 0; m < NUM_MODES; m++)
		alike = alike && big.ratio[m] == usual.ratio[m];
	check(std::fabs(big.hz - 220.f) < 0.01f && std::fabs(big.length / usual.length - 2.f) < 1e-4f && std::fabs(big.thick / usual.thick - 2.f) < 1e-4f && alike,
		"TUNE an octave down: every stone twice the size, its modes where they were against the note");
	check(ringOf(big, 0, down) > 1.8f * ringOf(usual, 0, k), f("and it rings longer (%.2f s against %.2f s)", ringOf(big, 0, down), ringOf(usual, 0, k)));
	// the rocks
	float len[NUM_ROCKS], ring[NUM_ROCKS];
	for (int rock = 0; rock < NUM_ROCKS; rock++) {
		Knobs kr = k;
		kr.rock = rock;
		const Stone s = makeStone(A4, kr);
		len[rock] = s.length;
		ring[rock] = ringOf(s, 0, kr);
	}
	check(ring[HORNFELS] > ring[LIMESTONE] && ring[LIMESTONE] > ring[GRANITE] && ring[GRANITE] > ring[SLATE],
		f("hornfels outrings limestone, granite and slate (%.2f, %.2f, %.2f, %.2f s at A4)", ring[HORNFELS], ring[LIMESTONE], ring[GRANITE], ring[SLATE]));
	check(len[SLATE] < 0.75f * len[HORNFELS], f("a thin slab of slate is shorter for its note (%.0f cm against %.0f cm)", 100.f * len[SLATE], 100.f * len[HORNFELS]));
}

TEST(chipping) {
	Knobs k;
	k.found = 0.f;
	bool left = true, right = true, between = true;
	for (int i = 0; i < NUM_STONES; i++) {
		Knobs a = k, b = k;
		a.chip = 0.f;
		b.chip = 1.f;
		const Stone sa = makeStone(i, a), sb = makeStone(i, b), mid = makeStone(i, k);
		left = left && std::fabs(sa.ratio[1] - 4.f) < 0.002f;
		right = right && std::fabs(sb.ratio[1] - 2.2f) < 0.002f;
		between = between && sa.ratio[2] > mid.ratio[2] && mid.ratio[2] > sb.ratio[2] && sa.ratio[NUM_BEND] == mid.ratio[NUM_BEND];
	}
	check(left, "CHIP at the left: every stone's second mode two octaves over its note");
	check(right, "CHIP at the right: every stone's second mode at 2.2 times its note");
	check(between, "the higher modes go with it, less far; the twist stays");
}

TEST(in_tune) {
	for (float rate : {44100.f, 48000.f, 96000.f}) {
		Rig r(rate);
		r.k.hard = 0.f;
		r.k.where = 0.f;
		r.strike(A4);
		r.run(1.2);
		const double hz = r.pitch(440., 0.1, 1.1);
		check(std::fabs(cents(hz, 440.)) < 1., f("the stone at A4 sounds 440 Hz at %.0f Hz (%.2f Hz)", rate, hz));
	}
	Rig r;
	r.k.hard = 0.f;
	r.k.where = 0.f;
	r.k.tune = 1.f;
	r.strike(A4);
	r.run(0.8);
	check(std::fabs(cents(r.pitch(880., 0.1, 0.7), 880.)) < 1., "and 880 Hz with TUNE an octave up");
	// the overtones where the stone says
	Rig o;
	o.k.hard = 1.f;
	o.k.where = 1.f;
	o.k.edge = 1.f;
	o.strike(12);
	o.run(0.5);
	const Stone& s = o.fr.stone(12);
	bool there = true;
	std::string where;
	for (int m = 1; m < NUM_MODES; m++) {
		const double want = s.hz * s.ratio[m];
		const double got = o.pitch(want, 0.01, 0.3);
		there = there && std::fabs(cents(got, want)) < 3.;
		where += f(" %.0f", got);
	}
	check(there, "struck at its end and its edge with steel, a stone gives every mode at its place:" + where + " Hz");
	check(stoneOf(0.f) == 12 && stoneOf(-1.f) == 0 && stoneOf(4.f) == 60 && stoneOf(-2.f) == 0 && stoneOf(5.f) == 60 && stoneOf(4.f + 1.f / 12.f) == 49 && stoneOf(-1.f - 1.f / 12.f) == 11,
		"0 V is C4; a note off the frame is played on the stone of that name nearest it");
	check(!isSharp(0) && isSharp(1) && isSharp(49) && !isSharp(60), "the sharps are known");
}

// The fall of a pitch in dB a second, as a ring time.
static double ringMeasured(const Rig& r, double hz, double t0, double t1, double window) {
	const double a = r.amp(hz, t0, t0 + window), b = r.amp(hz, t1, t1 + window);
	return 60. * (t1 - t0) / std::max(1e-6, dB(a / b));
}

TEST(rings) {
	for (float rate : {44100.f, 96000.f}) {
		Rig r(rate);
		r.k.hard = 0.f;
		r.k.where = 0.f;
		r.strike(A4);
		r.run(1.6);
		const double want = ringOf(r.fr.stone(A4), 0, r.k);
		const double got = ringMeasured(r, 440., 0.2, 1.2, 0.2);
		check(std::fabs(got / want - 1.) < 0.1, f("A4 in hornfels rings %.2f s at %.0f Hz (reckoned %.2f s)", got, rate, want));
	}
	Knobs k;
	k.found = 0.f;
	const float low = ringOf(makeStone(0, k), 0, k), high = ringOf(makeStone(60, k), 0, k);
	check(low > 7.f && low < 11.f && high > 0.15f && high < 0.5f, f("as it comes C3 rings about nine seconds and C8 a third of one (%.1f s, %.2f s)", low, high));
	const Stone s = makeStone(A4, k);
	check(ringOf(s, 1, k) < ringOf(s, 0, k) && ringOf(s, 2, k) < ringOf(s, 1, k), "a stone's overtones die before its note");
	Knobs least = k, most = k;
	least.ring = 0.f;
	most.ring = 1.f;
	check(std::fabs(ringOf(s, 0, least) / ringOf(s, 0, k) - 0.1f) < 0.005f && std::fabs(ringOf(s, 0, most) / ringOf(s, 0, k) - 3.f) < 0.05f,
		f("RING: a tenth of the rock's ring to three times it (%.2f, %.2f)", ringOf(s, 0, least) / ringOf(s, 0, k), ringOf(s, 0, most) / ringOf(s, 0, k)));
	// RING heard
	Rig a, b;
	a.k.ring = 0.f;
	a.k.hard = b.k.hard = 0.f;
	a.k.where = b.k.where = 0.f;
	a.strike(A4);
	b.strike(A4);
	a.run(0.8);
	b.run(0.8);
	check(a.rms(0.5, 0.7) < 0.01 * b.rms(0.5, 0.7), "RING at nothing is gone in half a second");
	// what it rests on
	Knobs bench = k;
	bench.rest = 1.f;
	check(ringOf(s, 0, bench) < 0.2f && ringOf(s, 0, bench) < 0.1f * ringOf(s, 0, k) && ringOf(s, 1, bench) / ringOf(s, 1, k) > ringOf(s, 0, bench) / ringOf(s, 0, k),
		f("REST: flat on a bench the note is gone in %.2f s, and it is the note that loses most", ringOf(s, 0, bench)));
	Rig slate;
	slate.k.rock = SLATE;
	slate.k.hard = 0.f;
	slate.k.where = 0.f;
	slate.strike(A4);
	slate.run(1.6);
	const double heard = ringMeasured(slate, 440., 0.1, 0.5, 0.1);
	check(std::fabs(heard / ringOf(slate.fr.stone(A4), 0, slate.k) - 1.) < 0.1, f("slate at A4 rings %.2f s", heard));
}

TEST(where_it_is_struck) {
	check(std::fabs(bendShape(0, 0.) - 1.) < 1e-9 && std::fabs(bendShape(0, 1.) - 1.) < 1e-6 && std::fabs(bendShape(0, 0.2242)) < 0.002 && std::fabs(bendShape(1, 0.5)) < 1e-6
		&& std::fabs(bendShape(0, 0.5) + 0.6078) < 0.001,
		f("a free bar's shape: 1 at its ends, still at 0.224 of its length, %.3f at the middle; the second mode still at the middle", bendShape(0, 0.5)));
	auto heard = [](float where, float edge, int mode) {
		Rig r;
		r.k.hard = 1.f;
		r.k.where = where;
		r.k.edge = edge;
		r.strike(12);
		r.run(0.3);
		const Stone& s = r.fr.stone(12);
		return r.amp(s.hz * s.ratio[mode], 0.02, 0.2);
	};
	const double noteMiddle = heard(0.f, 0.f, 0), noteStill = heard(0.552f, 0.f, 0), noteEnd = heard(1.f, 0.f, 0);
	const double secondMiddle = heard(0.f, 0.f, 1), secondEnd = heard(1.f, 0.f, 1);
	check(dB(secondMiddle / secondEnd) < -50., f("struck at the middle, none of the second mode (%.0f dB under the end's)", dB(secondMiddle / secondEnd)));
	check(dB(noteStill / noteMiddle) < -35., f("struck at the still place, almost no note (%.0f dB under the middle's)", dB(noteStill / noteMiddle)));
	check(noteEnd > noteMiddle && secondEnd > 0.3 * noteEnd, "the end gives everything");
	const double twistOn = heard(1.f, 1.f, NUM_BEND), twistOff = heard(1.f, 0.f, NUM_BEND), twistMiddle = heard(0.f, 1.f, NUM_BEND);
	check(dB(twistOff / twistOn) < -50., f("on the middle line, no twist (%.0f dB under the edge's)", dB(twistOff / twistOn)));
	check(dB(twistMiddle / twistOn) < -50., "nor at the middle of the stone's length, where the first twist is still");
}

TEST(the_mallet) {
	check(std::fabs(contactTime(0.f, 0.5f) - 0.003f) < 1e-6f && std::fabs(contactTime(1.f, 0.5f) - 0.0002f) < 1e-7f && contactTime(0.5f, 1.f) < 0.75f * contactTime(0.5f, 0.2f),
		f("felt is on the stone %.1f ms and steel %.2f ms; a harder stroke is a shorter one", 1000.f * contactTime(0.f, 0.5f), 1000.f * contactTime(1.f, 0.5f)));
	// how much of the fourth bending mode there is against the note
	auto bright = [](float hard, float vel) {
		Rig r;
		r.k.hard = hard;
		r.k.where = 1.f;
		r.k.edge = 0.f;
		r.strike(0, vel);
		r.run(0.4);
		const Stone& s = r.fr.stone(0);
		return r.amp(s.hz * s.ratio[3], 0.02, 0.2) / r.amp(s.hz, 0.02, 0.2);
	};
	const double felt = bright(0.f, 0.7f), wood = bright(0.5f, 0.7f), steel = bright(1.f, 0.7f);
	check(dB(steel / felt) > 20. && steel > wood && wood > felt, f("felt wakes the note and steel every mode: the fourth mode %.0f dB up from felt to steel, wood between", dB(steel / felt)));
	check(bright(0.4f, 1.f) > 1.5 * bright(0.4f, 0.15f), "a harder stroke is a brighter one");
	// loudness by velocity
	auto loud = [](float vel) {
		Rig r;
		r.k.where = 0.f;
		r.strike(A4, vel);
		r.run(0.3);
		return r.amp(440., 0.02, 0.2);
	};
	const double soft = loud(0.1f), mid = loud(0.7f), full = loud(1.f);
	check(dB(full / soft) > 25. && mid > soft && full > mid, f("VEL: %.0f dB from 1 V to 10 V", dB(full / soft)));
	check(loud(0.f) > 0., "at 0 V it is still a tap");
	// the top of the frame is not lost to a mallet that stays on too long
	auto top = [](int stone) {
		Rig r;
		r.k.width = 0.f; // the left side is what is measured
		r.strike(stone);
		r.run(0.2);
		return r.amp(r.fr.stone(stone).hz, 0.005, 0.05);
	};
	check(top(48) > 0.5 * top(12) && top(60) > 0.3 * top(12), f("with wood the stones at C7 and C8 give their notes as C4 does (%.2f and %.2f of it)", top(48) / top(12), top(60) / top(12)));
	// the same at every rate
	double at[2];
	int n = 0;
	for (float rate : {44100.f, 96000.f}) {
		Rig r(rate);
		r.strike(A4);
		r.run(0.5);
		at[n++] = r.rms(0., 0.5);
	}
	check(std::fabs(dB(at[0] / at[1])) < 0.5, f("a stroke is as loud at 44.1 as at 96 kHz (%.2f dB apart)", dB(at[0] / at[1])));
	// the head itself is heard, and a stroke is in volts as meant
	Rig r;
	r.k.hard = 1.f;
	r.strike(A4, 1.f);
	r.run(0.3);
	check(r.most > 3.f && r.most < 12.f, f("a full stroke with steel on one stone reaches %.1f V", r.most));
}

TEST(struck_again) {
	// one period apart the second stroke adds; half a period apart it takes away
	auto twice = [](int gap) {
		Rig r;
		r.k.hard = 1.f;
		r.k.where = 0.f;
		r.k.edge = 0.f;
		r.strike(A4);
		for (int i = 0; i < gap; i++)
			r.step();
		if (gap > 0)
			r.strike(A4);
		r.run(0.3);
		return r.amp(440., 0.05, 0.25);
	};
	const double once = twice(0), with = twice(109), against = twice(164);
	check(with > 1.8 * once && against < 0.25 * once, f("a stone struck again while it rings is added to: with its swing %.2f times one stroke, against it %.2f", with / once, against / once));
}

TEST(dull_stones) {
	Rig r;
	r.k.found = 1.f;
	r.fr.set(r.k);
	int dull = -1, sound = -1;
	for (int i = 20; i < 40; i++) {
		if (r.fr.stone(i).dull && dull < 0)
			dull = i;
		if (!r.fr.stone(i).dull && sound < 0)
			sound = i;
	}
	check(dull >= 0 && sound >= 0, "there are dull stones and sound ones");
	Stone whole = r.fr.stone(dull);
	whole.dull = false;
	check(std::fabs(ringOf(r.fr.stone(dull), 0, r.k) / ringOf(whole, 0, r.k) - 0.1f) < 0.001f, "a dull stone rings a tenth as long");
	r.strike(sound);
	check(!r.fr.tookDull(), "DULL says nothing of a sound stone");
	r.strike(dull, 1.f);
	check(r.fr.tookDull() && !r.fr.tookDull(), "and speaks once when a dull stone is struck");
	r.run(1.);
	check(r.finite && r.most < 12.f, "a dull stone struck hard rattles and stays in bounds");
	// the rattle: the crack checks the note, so a hard stroke gives less of it than it would
	auto note = [&](int stone, float vel) {
		Rig q;
		q.k.found = 1.f;
		q.k.where = 0.f;
		q.k.edge = 0.f;
		q.strike(stone, vel);
		q.run(0.1);
		return q.amp(q.fr.stone(stone).hz, 0.02, 0.08);
	};
	const double cracked = note(dull, 1.f) / note(dull, 0.3f), whole2 = note(sound, 1.f) / note(sound, 0.3f);
	check(cracked < 0.7 * whole2, f("its crack checks the note when it is struck hard (%.1f times a light stroke's against a sound stone's %.1f)", cracked, whole2));
}

TEST(the_hand) {
	Rig r;
	r.strike(A4);
	r.run(0.2);
	r.fr.release(A4);
	r.run(0.5);
	check(r.rms(0.5, 0.7) > 0.12 * r.rms(0.05, 0.2), "stones ring on: a gate's fall means nothing");
	Rig d;
	d.k.dampOnFall = true;
	d.strike(A4);
	d.run(0.2);
	d.fr.release(A4);
	d.run(0.5);
	check(d.rms(0.5, 0.7) < 0.001 * d.rms(0.05, 0.2), "with the switch at DAMP a gate's fall stops its stone");
	d.strike(A4);
	d.run(0.3);
	check(d.rms(0.9, 1.0) > 0.3 * d.rms(0.05, 0.2), "and the next stroke rings again");
	// the hand on the frame
	Rig h;
	for (int i = 0; i < 12; i++)
		h.strike(i * 5);
	h.run(0.2);
	const int before = h.fr.ringing();
	h.hand = true;
	h.run(0.4);
	check(before == 12 && h.rms(0.5, 0.6) < 0.001 * h.rms(0.05, 0.2), "DAMP's jack: a hand over the frame and everything dies");
	check(h.fr.ringing() == 0, "nothing is left ringing");
	h.clear();
	h.most = 0.f;
	h.strike(A4, 1.f);
	h.run(0.3);
	check(h.most > 0.5f && h.rms(0.2, 0.3) < 0.001 * h.rms(0., 0.02), f("a stroke under the hand is a dead knock (%.1f V, gone in a fifth of a second)", h.most));
	h.hand = false;
	h.run(0.01);
	h.strike(A4);
	h.run(0.3);
	check(h.rms(0.5, 0.6) > 0.05, "the hand lifted, the stones ring again");
}

TEST(rolls) {
	auto count = [](float pace, float vel, std::vector<float>* vels, std::vector<int>* when) {
		Roll roll;
		int n = 0;
		for (int i = 0; i < 96000; i++) {
			float v = 0.f;
			if (roll.process(i >= 100, pace, vel, 1.f / 48000.f, v)) {
				n++;
				if (vels)
					vels->push_back(v);
				if (when)
					when->push_back(i);
			}
		}
		return n;
	};
	std::vector<float> vels;
	std::vector<int> when, again;
	const int n = count(12.f, 0.5f, &vels, &when);
	count(12.f, 0.5f, NULL, &again);
	check(n >= 23 && n <= 25, f("ROLL at 12 with VEL at 5 V: 12 strokes a second (%d in two)", n));
	check(when[0] == 100, "the first falls as the gate rises");
	bool hands = true, late = true;
	for (size_t i = 0; i + 2 < vels.size(); i += 2) {
		hands = hands && vels[i] == 0.5f && std::fabs(vels[i + 1] - 0.425f) < 1e-6f;
		late = late && (when[i + 1] - when[i]) > (when[i + 2] - when[i + 1]);
	}
	check(hands && late, "the second hand is a little softer and a little late");
	check(when == again, "a roll is the same each time");
	check(count(12.f, 1.f, NULL, NULL) > n + 3 && count(12.f, 0.f, NULL, NULL) < n - 3, "a louder roll is a faster one");
	check(count(24.f, 0.5f, NULL, NULL) >= 47 && count(6.f, 0.5f, NULL, NULL) <= 13, "the knob goes from 6 to 24 a second");
	Roll off;
	float v;
	bool fell = false;
	for (int i = 0; i < 1000; i++)
		fell = fell || off.process(false, 12.f, 0.5f, 1.f / 48000.f, v);
	check(!fell, "no gate, no roll");
}

TEST(the_whole_frame) {
	Rig r;
	r.k.ring = 1.f;
	for (int i = 0; i < NUM_STONES; i++) {
		r.strike(i, 1.f);
		r.step();
	}
	const int now = r.fr.ringing();
	r.run(1.);
	check(now == MAX_RINGING, f("all sixty-one struck: %d ring, the quietest let go", now));
	check(r.finite && r.most <= 12.f && r.most > 8.f, f("and the output is bent in to %.1f V", r.most));
	// the frame from left to right
	Rig p;
	p.k.where = 0.f;
	p.strike(0);
	p.run(0.2);
	double ll = 0., rr = 0.;
	for (size_t i = 0; i < p.l.size(); i++) {
		ll += (double) p.l[i] * p.l[i];
		rr += (double) p.r[i] * p.r[i];
	}
	check(ll > 20. * rr, "the lowest stone is at the left");
	Rig c;
	c.k.width = 0.f;
	c.strike(0);
	c.run(0.2);
	bool middle = true;
	for (size_t i = 0; i < c.l.size(); i++)
		middle = middle && std::fabs(c.l[i] - c.r[i]) < 1e-5f;
	check(middle, "WIDTH at nothing: one point");
	// ENV
	Rig e;
	e.strike(A4, 1.f);
	e.run(0.05);
	const float up = e.o.env;
	e.k.ring = 0.f;
	e.run(2.);
	check(up > 2.f && up <= 10.f && e.o.env < 0.05f, f("ENV rises with a stroke (%.1f V) and falls back", up));
	check(e.fr.ringing() == 0 && e.fr.level(A4) == 0.f, "a stone that has died is no longer reckoned");
	// LEVEL
	Rig q;
	q.k.level = 0.f;
	q.strike(A4);
	q.run(0.1);
	check(q.most == 0.f, "LEVEL at nothing is silence");
}

TEST(whatever_comes_in) {
	uint32_t seed = 12345u;
	auto dice = [&]() {
		seed = seed * 1664525u + 1013904223u;
		return (float) (seed >> 8) / 16777216.f;
	};
	bool finite = true;
	float most = 0.f;
	for (float rate : {22050.f, 44100.f, 192000.f}) {
		Rig r(rate);
		for (int round = 0; round < 40; round++) {
			r.k.tune = dice() < 0.3f ? (dice() < 0.5f ? -2.1f : 2.1f) : 4.f * dice() - 2.f;
			r.k.found = dice() < 0.3f ? 1.f : dice();
			r.k.rock = (int) (dice() * 6.f) - 1;
			r.k.set = (int) (dice() * 10.f) - 1;
			r.k.chip = dice() < 0.3f ? (dice() < 0.5f ? 0.f : 1.f) : dice();
			r.k.ring = 1.5f * dice() - 0.25f;
			r.k.rest = dice() < 0.5f ? 1.f : dice();
			r.k.hard = 1.4f * dice() - 0.2f;
			r.k.where = 1.4f * dice() - 0.2f;
			r.k.edge = 1.4f * dice() - 0.2f;
			r.k.width = dice();
			r.k.level = 1.f;
			r.k.dampOnFall = dice() < 0.5f;
			r.hand = dice() < 0.2f;
			for (int i = 0; i < 2000; i++) {
				if (dice() < 0.02f)
					r.strike((int) (dice() * 70.f) - 4, 1.5f * dice() - 0.2f);
				if (dice() < 0.01f)
					r.fr.release((int) (dice() * 70.f) - 4);
				r.step();
			}
			r.clear();
		}
		finite = finite && r.finite;
		most = std::max(most, r.most);
	}
	check(finite && most <= 12.f, f("every knob at and past its ends, at 22 to 192 kHz: every output a number, none over 12 V (%.1f V)", most));
	Frame fr;
	fr.setRate(48000.f);
	fr.strike(-3, 0.5f);
	fr.strike(99, 0.5f);
	fr.release(-1);
	check(fr.ringing() == 0 && fr.last == -1, "a stone that is not on the frame is not struck");
	fr.strike(5, 0.5f);
	fr.reset();
	check(fr.ringing() == 0 && fr.last == -1, "reset stills the frame");
}

TEST(what_it_costs) {
	Rig r;
	r.k.ring = 1.f;
	const auto start = std::chrono::steady_clock::now();
	double sink = 0.;
	Heard o;
	for (int i = 0; i < 48000 * 10; i++) {
		if (i % 2400 == 0)
			r.fr.strike((i / 2400 * 7) % NUM_STONES, 0.8f);
		r.fr.process(r.k, false, o);
		sink += o.l + o.r;
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (a stroke every twentieth of a second at 48 kHz, %d ringing at the end: %.2f%% of one core; sum %.1f)\n", r.fr.ringing(), 100. * seconds / 10., sink);
	check(seconds / 10. < 0.05, "it costs under 5% of a core");
}

int main() {
	RUN(the_set);
	RUN(sizes);
	RUN(chipping);
	RUN(in_tune);
	RUN(rings);
	RUN(where_it_is_struck);
	RUN(the_mallet);
	RUN(struck_again);
	RUN(dull_stones);
	RUN(the_hand);
	RUN(rolls);
	RUN(the_whole_frame);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("skiddaw: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
