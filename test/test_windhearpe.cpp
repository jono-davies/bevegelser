// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Windhearpe's harp, checked by numbers against what the manual says of it.
#include "../src/windhearpe/Harp.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

using namespace windhearpe;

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

struct Rig {
	Harp harp;
	Controls c;
	Output o;
	float rate;
	std::vector<float> left, right;
	bool keep = false, finite = true;
	int snaps = 0;
	Rig(float sampleRate = 48000.f, uint32_t seed = 7) : rate(sampleRate) {
		harp.setRate(rate);
		harp.reset(seed);
	}
	// one string, a steady wind, nothing but the string
	void plain() {
		c.strings = 1;
		c.gust = 0.f;
		c.stray = 0.f;
		c.air = 0.f;
		c.box = 0.f;
		c.swell = 0.2f;
		c.ring = 0.5f;
	}
	void step() {
		harp.process(c, o);
		finite = finite && std::isfinite(o.left) && std::isfinite(o.right) && std::isfinite(o.sings) && std::isfinite(o.felt);
		snaps += o.snapped;
		if (keep) {
			left.push_back(o.left);
			right.push_back(o.right);
		}
	}
	void run(double seconds) {
		for (long i = 0; i < (long) (seconds * rate + 0.5); i++)
			step();
	}
	void forget() {
		left.clear();
		right.clear();
	}
};

static float rms(const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, v.size());
	double s = 0;
	for (size_t i = from; i < to; i++)
		s += (double) v[i] * v[i];
	return to > from ? (float) std::sqrt(s / (double) (to - from)) : 0.f;
}
static float peak(const std::vector<float>& v) {
	float p = 0.f;
	for (float x : v)
		p = std::max(p, std::fabs(x));
	return p;
}
static float partAt(const std::vector<float>& v, float hz, float rate) {
	double re = 0, im = 0;
	const double w = 2.0 * M_PI * hz / rate;
	const size_t n = v.size();
	for (size_t i = 0; i < n; i++) {
		const double window = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double) i / (double) n);
		re += window * v[i] * std::cos(w * (double) i);
		im += window * v[i] * std::sin(w * (double) i);
	}
	return (float) (4.0 * std::sqrt(re * re + im * im) / (double) n);
}
// the pitch of a steady tone known to be near `about`: where its part is largest, looked for by halving
static float pitchOf(const std::vector<float>& v, float about, float rate) {
	float low = about * 0.985f, high = about * 1.015f;
	for (int i = 0; i < 40; i++) {
		const float a = low + (high - low) / 3.f, b = high - (high - low) / 3.f;
		if (partAt(v, a, rate) < partAt(v, b, rate))
			low = a;
		else
			high = b;
	}
	return 0.5f * (low + high);
}
static float cents(float hz, float against) { return 1200.f * std::log2(hz / against); }
static const float C2 = C4 / 4.f;

// ------------------------------------------------------------------ the figures

TEST(figures) {
	CHECK(std::strcmp(tuningName(0), "UNISON") == 0 && std::strcmp(tuningName(4), "MINOR PENTATONIC") == 0 && std::strcmp(tuningName(99), "MINOR PENTATONIC") == 0 && std::strcmp(tuningName(-3), "UNISON") == 0);
	for (int i = 0; i < STRINGS; i++)
		CHECK(tuningSemis(0, i) == 0.f);
	CHECK(tuningSemis(1, 1) == 12.f && tuningSemis(1, 4) == 24.f && tuningSemis(2, 1) == 7.f && tuningSemis(2, 3) == 19.f);
	CHECK(tuningSemis(3, 1) == 2.f && tuningSemis(3, 2) == 4.f && tuningSemis(3, 4) == 9.f && tuningSemis(4, 1) == 3.f && tuningSemis(4, 4) == 10.f);
	CHECK_NEAR(wireOf(0.f), 0.5, 1e-6);
	CHECK_NEAR(wireOf(1.f), 4.0, 1e-5);
	CHECK_NEAR(wireOf(0.5283f), 1.5, 0.002);
	CHECK_NEAR(swellOf(0.f), 0.2, 1e-6);
	CHECK_NEAR(swellOf(1.f), 8.0, 1e-4);
	CHECK_NEAR(swellOf(0.5462f), 1.5, 0.003);
	CHECK_NEAR(ringOf(0.f), 0.5, 1e-6);
	CHECK_NEAR(ringOf(1.f), 20.0, 1e-4);
	CHECK_NEAR(ringOf(0.5637f), 4.0, 0.005);
	float volts = 0.f;
	CHECK(snapOf(0.f, volts) && volts == 4.f);
	CHECK(snapOf(0.485f, volts) && std::fabs(volts - 7.f) < 0.01f);
	CHECK(!snapOf(1.f, volts) && !snapOf(0.98f, volts));
	// the first string is the middle thickness; with GAUGE at full the thinnest is a third of the thickest
	CHECK_NEAR(gaugeOf(1.f, 0), 1.0, 1e-6);
	float least = 9.f, most = 0.f;
	for (int i = 0; i < STRINGS; i++) {
		CHECK_NEAR(gaugeOf(0.f, i), 1.0, 1e-6);
		least = std::min(least, gaugeOf(1.f, i));
		most = std::max(most, gaugeOf(1.f, i));
	}
	CHECK_NEAR(most / least, 3.0, 1e-4);
	// holding on: tighter with HOLD, and further above than below
	float take, below, above;
	holdOf(0.f, take, below, above);
	CHECK(take < 0.07f && below < 0.1f && above < 0.1f);
	holdOf(1.f, take, below, above);
	CHECK(std::fabs(take - 0.5f) < 1e-6f && below > 0.7f && above > below && above < 1.f);
	holdOf(0.5f, take, below, above);
	CHECK(take > 0.2f && take < 0.35f && below > take && above > below && below + take < 1.f);
	// facing: a wind across the strings is felt whole, one along them not at all
	CHECK_NEAR(across(5.f, 5.f, 225.f), 1.0, 1e-5);    // from the south-west, facing south-west
	CHECK_NEAR(across(-3.f, -3.f, 225.f), 1.0, 1e-5);  // from the north-east: from behind is across too
	CHECK_NEAR(across(5.f, -5.f, 225.f), 0.0, 1e-5);   // from the north-west: along the strings
	CHECK_NEAR(across(0.f, 5.f, 180.f), 1.0, 1e-5);    // from the south, facing south
	CHECK_NEAR(across(5.f, 0.f, 180.f), 0.0, 1e-5);    // from the west, facing south
	CHECK_NEAR(across(5.f, 0.f, 270.f), 1.0, 1e-5);    // from the west, facing west
	CHECK_NEAR(across(5.f, 5.f, 180.f), 0.7071, 1e-3);
	CHECK(across(0.f, 0.f, 123.f) == 1.f);
	CHECK(soft(3.f) == 3.f && soft(8.f) < 8.f && soft(1000.f) <= 10.f && soft(-1000.f) >= -10.f && soft(std::nanf("")) == 0.f);
}

TEST(no_wind_no_sound) {
	Rig g;
	g.keep = true;
	g.run(2.0);
	check(peak(g.left) == 0.f && peak(g.right) == 0.f && g.o.sings == 0.f && g.o.felt == 0.f, "with no wind there is nothing: silence, SINGS and FELT at 0 V");
	// a calm
	g.c.wind = 0.3f;
	g.c.gust = 0.f;
	g.c.air = 0.f;
	g.run(3.0);
	check(peak(g.left) == 0.f && std::fabs(g.o.felt - 0.3f) < 1e-5f, "in a wind of 0.3 V nothing sings");
}

// ------------------------------------------------------------------ one string

TEST(the_wind_picks_the_harmonic) {
	// WIRE at 1.5 harmonics a volt: 2 V is the third, 4 V the sixth, 6 V the ninth, 8 V the twelfth
	for (float wind : {2.f, 4.f, 6.f, 8.f}) {
		Rig g;
		g.plain();
		g.c.wind = wind;
		g.run(2.0);
		g.keep = true;
		g.run(1.5);
		const int want = (int) (1.5f * wind + 0.5f);
		const Seen s = g.harp.seen(0);
		const float hz = pitchOf(g.left, want * C2, g.rate);
		check(s.harmonic == want && s.held == want && std::fabs(s.pushed - (float) want) < 1e-3f, f("a steady wind of %g V has hold of the string's %dth harmonic (%d)", wind, want, s.harmonic));
		check(std::fabs(cents(hz, want * C2)) < 1.f, f("and it is heard there: %.2f Hz, %.2f cents from %d times the string's note", hz, cents(hz, want * C2), want));
		// and nothing else is: the neighbours are silent
		const float it = partAt(g.left, want * C2, g.rate), under = partAt(g.left, (want - 1) * C2, g.rate), over = partAt(g.left, (want + 1) * C2, g.rate);
		check(under < 0.001f * it && over < 0.001f * it, "with its neighbours silent");
	}
	// thinner wire sings higher in the same wind, thicker lower
	for (float wire : {0.5f, 1.f, 3.f}) {
		Rig g;
		g.plain();
		g.c.wind = 4.f;
		g.c.wire = wire;
		g.run(2.0);
		check(g.harp.seen(0).harmonic == (int) (4.f * wire + 0.5f), f("WIRE at %g a volt, a wind of 4 V: harmonic %d", wire, g.harp.seen(0).harmonic));
	}
	// V/OCT moves the string and the wind's pushing together: the same harmonic, an octave up
	Rig g;
	g.plain();
	g.c.wind = 4.f;
	g.c.volts = -1.f;
	g.run(2.0);
	g.keep = true;
	g.run(1.0);
	const float hz = pitchOf(g.left, 6.f * C2 * 2.f, g.rate);
	check(g.harp.seen(0).harmonic == 6 && std::fabs(cents(hz, 12.f * C2)) < 1.f, f("an octave up at V/OCT, the same harmonic an octave up (%.2f Hz)", hz));
}

struct Sweep {
	std::vector<float> took, left; // the wind at which each harmonic was taken, and let go
	std::vector<int> order;
	float held = 0.f, total = 0.f; // seconds with a harmonic held, of seconds over half a harmonic's wind
	bool oneAtATime = true;
};
static Sweep sweep(float hold, float from, float to, double seconds) {
	Rig g;
	g.plain();
	g.c.hold = hold;
	Sweep w;
	w.took.assign(HARMONICS + 2, -1.f);
	w.left.assign(HARMONICS + 2, -1.f);
	int was = 0, last = 0;
	const long steps = (long) (seconds * 1500.0);
	for (long i = 0; i < steps; i++) {
		g.c.wind = from + (to - from) * (float) i / (float) steps;
		g.run(1.0 / 1500.0);
		const int now = g.harp.seen(0).held;
		if (now != was) {
			if (was)
				w.left[(size_t) was] = g.c.wind;
			if (now) {
				w.took[(size_t) now] = g.c.wind;
				w.order.push_back(now);
				if (last && std::abs(now - last) != 1)
					w.oneAtATime = false;
				last = now;
			}
		}
		was = now;
		if (g.c.wind * 1.5f > 0.6f) {
			w.total += 1.f;
			w.held += now ? 1.f : 0.f;
		}
	}
	return w;
}

TEST(a_rising_wind_climbs_the_series) {
	const Sweep up = sweep(0.5f, 0.5f, 9.f, 60.0), down = sweep(0.5f, 9.f, 0.5f, 60.0);
	bool climbs = up.order.size() >= 11, falls = down.order.size() >= 11;
	for (size_t i = 1; i < up.order.size(); i++)
		climbs = climbs && up.order[i] == up.order[i - 1] + 1;
	for (size_t i = 1; i < down.order.size(); i++)
		falls = falls && down.order[i] == down.order[i - 1] - 1;
	check(climbs && up.order.front() == 1 && up.order.back() == 13, f("a wind rising slowly from 0.5 V to 9 V takes the string up its harmonics one at a time, from the %dst to the %dth", up.order.front(), up.order.back()));
	check(falls, "and a falling wind takes it down them one at a time");
	// taken and let go at different winds, rising and falling
	std::printf("  (HOLD in the middle: the 6th harmonic is taken at %.2f V and let go at %.2f V in a rising wind; taken at %.2f V and let go at %.2f V in a falling one)\n", up.took[6], up.left[6], down.took[6], down.left[6]);
	float take, below, above;
	holdOf(0.5f, take, below, above);
	check(std::fabs(up.took[6] - (6.f - take) / 1.5f) < 0.01f && std::fabs(up.left[6] - (6.f + above) / 1.5f) < 0.01f, "rising, a harmonic is taken a little under its wind and held well past it");
	check(std::fabs(down.took[6] - (6.f + take) / 1.5f) < 0.01f && std::fabs(down.left[6] - (6.f - below) / 1.5f) < 0.01f, "falling, it is taken a little over and held well under");
	check(up.left[6] - down.took[6] > 0.1f && up.took[6] - down.left[6] > 0.05f, "so at the same wind a rising and a falling wind are not singing the same thing");
}

TEST(hold) {
	const Sweep none = sweep(0.f, 0.5f, 9.f, 40.0), half = sweep(0.5f, 0.5f, 9.f, 40.0), full = sweep(1.f, 0.5f, 9.f, 40.0);
	std::printf("  (a wind rising from 0.5 V to 9 V has hold of a harmonic %.0f%% of the time with HOLD at nothing, %.0f%% in the middle, %.0f%% at full)\n", 100 * none.held / none.total, 100 * half.held / half.total, 100 * full.held / full.total);
	check(none.held / none.total > 0.08f && none.held / none.total < 0.2f, "with HOLD at nothing a string sings only when the wind is right for it");
	check(half.held / half.total > 0.6f && half.held / half.total < 0.9f, "in the middle, most of the time");
	check(full.held / full.total > 0.995f && full.oneAtATime, "at full there is always a harmonic held, and each hands on to the next");
	// further apart, rising and falling, the higher HOLD is
	const Sweep fullDown = sweep(1.f, 9.f, 0.5f, 40.0), noneDown = sweep(0.f, 9.f, 0.5f, 40.0);
	const float apartFull = full.left[6] - fullDown.left[6], apartNone = none.left[6] - noneDown.left[6];
	check(apartFull > 0.9f && apartNone < 0.15f && apartNone > 0.05f, f("the wind at which the 6th is let go, rising against falling, is %.2f V apart at full and %.2f V at nothing", apartFull, apartNone));
}

TEST(swell_and_ring) {
	for (float swell : {0.2f, 1.5f, 6.f}) {
		Rig g;
		g.plain();
		g.c.swell = swell;
		g.c.wind = 4.f;
		double at = -1;
		for (int i = 0; i < 40000 && at < 0; i++) {
			g.run(0.001);
			if (g.harp.seen(0).level >= 0.632f * 0.64f)
				at = (i + 1) * 0.001;
		}
		check(std::fabs(at - swell) < 0.03f + 0.03f * swell, f("SWELL at %g s: a harmonic is at 63%% of its size after %.2f s", swell, at));
	}
	for (float ring : {0.5f, 4.f, 15.f}) {
		Rig g;
		g.plain();
		g.c.ring = ring;
		g.c.wind = 4.f;
		g.run(3.0);
		const float full = g.harp.seen(0).level;
		g.c.wind = 0.f;
		double at = -1;
		for (int i = 0; i < 60000 && at < 0; i++) {
			g.run(0.001);
			if (g.harp.seen(0).level <= 0.368f * full)
				at = (i + 1) * 0.001;
		}
		check(std::fabs(at - ring) < 0.03f + 0.03f * ring, f("RING at %g s: let go, it is down to 37%% after %.2f s", ring, at));
	}
	// when the wind moves on, the old harmonic rings while the new one swells: both are heard
	Rig g;
	g.plain();
	g.c.swell = 1.f;
	g.c.ring = 4.f;
	g.c.wind = 4.f;
	g.run(5.0);
	g.c.wind = 14.f / 3.f; // the seventh
	g.run(1.0);
	const Seen s = g.harp.seen(0);
	check(s.held == 7 && ((s.harmonic == 6 && s.other == 7) || (s.harmonic == 7 && s.other == 6)) && s.otherLevel > 0.2f, f("a second after the wind moves on, the 6th is ringing away (and the 7th swelling): %d at %.2f, %d at %.2f", s.harmonic, s.level, s.other, s.otherLevel));
}

TEST(louder_in_a_stronger_wind) {
	// the same harmonic (the sixth) in winds of 2, 4 and 8 V, by wires of 3, 1.5 and 0.75 a volt
	float level[4];
	int at = 0;
	for (float wind : {1.f, 2.f, 4.f, 8.f}) {
		Rig g;
		g.plain();
		g.c.wind = wind;
		g.c.wire = 6.f / wind;
		g.run(2.0);
		g.keep = true;
		g.run(1.0);
		level[at++] = rms(g.left);
		check(g.harp.seen(0).harmonic == 6, "the sixth");
	}
	std::printf("  (the 6th harmonic of one string: %.3f V rms in a wind of 1 V, %.3f at 2 V, %.3f at 4 V, %.3f at 8 V)\n", level[0], level[1], level[2], level[3]);
	check(std::fabs(level[1] / level[0] - 4.f) < 0.1f && std::fabs(level[2] / level[1] - 4.f) < 0.1f, "twice the wind is four times as loud");
	check(std::fabs(level[3] / level[2] - 1.5625f) < 0.05f, "up to 5 V of wind, beyond which a string is no louder");
}

// ------------------------------------------------------------------ many strings

TEST(tunings_and_stray) {
	for (int tuning = 0; tuning < TUNINGS; tuning++) {
		Rig g;
		g.c.strings = 8;
		g.c.tuning = tuning;
		g.c.stray = 0.f;
		g.run(0.01);
		bool right = true;
		for (int i = 0; i < STRINGS; i++)
			right = right && std::fabs(cents(g.harp.seen(i).hz, C2) - 100.f * tuningSemis(tuning, i)) < 0.01f && g.harp.seen(i).member;
		check(right, f("%s: each string is tuned where the tuning says, over C2", tuningName(tuning)));
	}
	Rig g;
	g.c.strings = 8;
	g.c.stray = 30.f;
	g.run(0.01);
	float low = 99.f, high = -99.f;
	for (int i = 0; i < STRINGS; i++) {
		low = std::min(low, cents(g.harp.seen(i).hz, C2));
		high = std::max(high, cents(g.harp.seen(i).hz, C2));
	}
	check(std::fabs(low + 30.f) < 0.01f && std::fabs(high - 30.f) < 0.01f && g.harp.seen(0).hz == C2, f("STRAY at 30 cents: the strings are from %.1f to %.1f cents off, the first on the note", low, high));
	// two strings on the same harmonic beat
	Rig b;
	b.c.strings = 2;
	b.c.gauge = 0.f;
	b.c.gust = 0.f;
	b.c.air = 0.f;
	b.c.box = 0.f;
	b.c.width = 0.f;
	b.c.stray = 10.f;
	b.c.swell = 0.2f;
	b.c.wind = 4.f;
	b.run(3.0);
	b.keep = true;
	b.run(8.0);
	float least = 99.f, most = 0.f;
	for (size_t at = 0; at + 2400 <= b.left.size(); at += 2400) {
		const float r = rms(b.left, at, at + 2400);
		least = std::min(least, r);
		most = std::max(most, r);
	}
	check(b.harp.seen(0).harmonic == 6 && b.harp.seen(1).harmonic == 6 && least < 0.25f * most, f("two strings 7 cents apart on the same harmonic beat against each other (%.3f V to %.3f V)", least, most));
}

TEST(gauge) {
	Rig same;
	same.c.strings = 8;
	same.c.gauge = 0.f;
	same.c.gust = 0.f;
	same.c.wind = 4.f;
	same.run(3.0);
	bool all = true;
	for (int i = 0; i < STRINGS; i++)
		all = all && same.harp.seen(i).harmonic == 6 && same.harp.seen(i).thick == 1.f;
	check(all, "with GAUGE at nothing eight strings in unison all sing the same harmonic");
	Rig unlike;
	unlike.c.strings = 8;
	unlike.c.gauge = 1.f;
	unlike.c.gust = 0.f;
	unlike.c.hold = 1.f;
	unlike.c.wind = 4.f;
	unlike.run(3.0);
	int seen[HARMONICS + 1] = {}, different = 0, low = 99, high = 0;
	std::string list;
	for (int i = 0; i < STRINGS; i++) {
		const int n = unlike.harp.seen(i).harmonic;
		list += f("%d ", n);
		if (n && !seen[n]++)
			different++;
		if (n) {
			low = std::min(low, n);
			high = std::max(high, n);
		}
	}
	check(different >= 6 && low <= 4 && high >= 10, f("with GAUGE at full they are spread over the series: harmonics %s", list.c_str()));
	// the thickest sings lowest and the thinnest highest
	int thickest = 0, thinnest = 0;
	for (int i = 0; i < STRINGS; i++) {
		if (thinOf(i) < thinOf(thickest))
			thickest = i;
		if (thinOf(i) > thinOf(thinnest))
			thinnest = i;
	}
	check(unlike.harp.seen(thickest).harmonic == low && unlike.harp.seen(thinnest).harmonic == high && std::fabs(unlike.harp.seen(thickest).thick / unlike.harp.seen(thinnest).thick - 3.f) < 1e-3f, "the thickest lowest, the thinnest highest, one three times the other");
}

TEST(how_many_strings) {
	Rig g;
	g.c.strings = 3;
	g.c.gust = 0.f;
	g.c.gauge = 0.f;
	g.c.wind = 4.f;
	g.run(2.0);
	int members = 0, singing = 0;
	for (int i = 0; i < STRINGS; i++) {
		members += g.harp.seen(i).member;
		singing += g.harp.seen(i).level > 0.1f;
	}
	CHECK(members == 3 && singing == 3);
	g.c.strings = 8;
	g.run(3.0);
	singing = 0;
	for (int i = 0; i < STRINGS; i++)
		singing += g.harp.seen(i).level > 0.1f;
	CHECK_EQ(singing, 8);
	g.c.strings = 1;
	g.run(1.0);
	singing = 0;
	for (int i = 0; i < STRINGS; i++)
		singing += g.harp.seen(i).level > 0.01f;
	check(singing == 1, "strings taken away fall silent in a moment");
	g.c.strings = 99;
	g.run(0.1);
	g.c.strings = -4;
	g.run(0.1);
	CHECK(g.finite && g.harp.seen(0).member && !g.harp.seen(1).member);
}

TEST(where_they_are) {
	Rig g;
	g.c.strings = 2;
	g.c.gust = 0.f;
	g.c.gauge = 1.f;
	g.c.box = 0.f;
	g.c.air = 0.f;
	g.c.width = 1.f;
	g.c.wind = 4.f;
	g.run(2.0);
	g.keep = true;
	g.run(1.0);
	// the first string (the 6th harmonic) is on the left, the second (thicker, lower) on the right
	const int a = g.harp.seen(0).harmonic, b = g.harp.seen(1).harmonic;
	check(a != b && partAt(g.left, a * C2, g.rate) > 100.f * partAt(g.right, a * C2, g.rate) && partAt(g.right, b * C2, g.rate) > 100.f * partAt(g.left, b * C2, g.rate), f("with WIDTH at full the first string (its %dth) is on the left and the last (its %dth) on the right", a, b));
	Rig m;
	m.c.strings = 8;
	m.c.width = 0.f;
	m.c.wind = 5.f;
	m.keep = true;
	m.run(3.0);
	bool same = true;
	for (size_t i = 0; i < m.left.size(); i++)
		same = same && m.left[i] == m.right[i];
	check(same && peak(m.left) > 0.2f, "with WIDTH at nothing both sides are the same");
}

// ------------------------------------------------------------------ the wind

TEST(gusts) {
	Rig still;
	still.c.wind = 4.f;
	still.c.gust = 0.f;
	float low = 99.f, high = 0.f;
	for (int i = 0; i < 2000; i++) {
		still.run(0.01);
		low = std::min(low, still.o.felt);
		high = std::max(high, still.o.felt);
	}
	check(low == 4.f && high == 4.f, "with GUST at nothing the wind felt is the wind given");
	auto felt = [&](float gust, uint32_t seed, float& mean, float& spread, std::vector<float>& trace) {
		Rig g(48000.f, seed);
		g.c.wind = 4.f;
		g.c.gust = gust;
		double sum = 0, square = 0;
		const int n = 12000;
		for (int i = 0; i < n; i++) {
			g.run(0.01);
			sum += g.o.felt;
			square += (double) g.o.felt * g.o.felt;
			trace.push_back(g.o.felt);
		}
		mean = (float) (sum / n);
		spread = (float) std::sqrt(std::max(0.0, square / n - (sum / n) * (sum / n)));
	};
	float mean, spread, mean3, spread3, m2, s2;
	std::vector<float> a, b, c, d;
	felt(1.f, 5, mean, spread, a);
	felt(0.3333f, 5, mean3, spread3, b);
	felt(1.f, 5, m2, s2, c);
	felt(1.f, 6, m2, s2, d);
	std::printf("  (a wind of 4 V for two minutes: with GUST at a third it is %.2f V give or take %.2f; at full %.2f give or take %.2f, from %.1f to %.1f)\n", mean3, spread3, mean, spread, *std::min_element(a.begin(), a.end()), *std::max_element(a.begin(), a.end()));
	check(mean > 3.f && mean < 5.5f && spread > 0.9f && spread < 2.5f, "GUST at full throws the wind about, round what is given");
	check(spread3 > 0.25f * spread && spread3 < 0.45f * spread, "and at a third, a third as far");
	check(a == c && a != d, "from the same seed the same gusts; from another, others");
	// rough at more than one scale: it moves within a second, and it moves more over ten
	double quick = 0, slow = 0;
	for (size_t i = 0; i + 1000 < a.size(); i++) {
		quick += std::fabs(a[i + 30] - a[i]);
		slow += std::fabs(a[i + 1000] - a[i]);
	}
	check(quick > 0.05 * (double) a.size() && slow > 2.0 * quick, "the gusts are quick and slow at once");
	// with gusts a harp in a steady wind plays more than one thing
	Rig g;
	g.c.strings = 1;
	g.c.wind = 4.f;
	g.c.gust = 0.5f;
	bool sung[HARMONICS + 1] = {};
	int different = 0;
	for (int i = 0; i < 6000; i++) {
		g.run(0.01);
		const int n = g.harp.seen(0).held;
		if (n && !sung[n]) {
			sung[n] = true;
			different++;
		}
	}
	check(different >= 3, f("one string in a gusting wind of 4 V sings %d different harmonics in a minute", different));
}

TEST(facing) {
	auto level = [&](bool directed, float west, float south, float facing, float& feltV) {
		Rig g;
		g.c.strings = 6;
		g.c.gust = 0.f;
		g.c.wind = 4.f;
		g.c.directed = directed;
		g.c.west = west;
		g.c.south = south;
		g.c.facing = facing;
		g.run(2.0);
		g.keep = true;
		g.run(1.0);
		feltV = g.o.felt;
		return rms(g.left);
	};
	float feltPlain, feltAcross, feltAlong, feltHalf;
	const float plain = level(false, 0.f, 0.f, 225.f, feltPlain);
	const float acrossIt = level(true, 3.f, 3.f, 225.f, feltAcross);
	const float along = level(true, 3.f, -3.f, 225.f, feltAlong);
	level(true, 0.f, 4.f, 225.f, feltHalf);
	check(plain > 0.2f && acrossIt == plain && feltAcross == 4.f, "a wind across the strings is as with no WEST or SOUTH patched");
	check(along < 1e-6f && feltAlong < 1e-4f, "a wind along the strings is silence, and FELT is 0 V");
	check(std::fabs(feltHalf - 4.f * 0.7071f) < 0.01f, f("a wind half way round is felt in part (%.2f V of 4)", feltHalf));
	float feltUnused;
	check(level(false, 3.f, -3.f, 225.f, feltUnused) == plain, "and with neither patched FACING does nothing");
}

// ------------------------------------------------------------------ the rest of the sound

TEST(air) {
	auto between = [&](float air, bool held, float& near, float& far) {
		Rig g;
		g.plain();
		g.c.air = air;
		g.c.hold = 0.f;
		g.c.wind = held ? 4.f : 4.3f; // 4.3 V is between the 6th and 7th: nothing sings
		g.run(2.0);
		g.keep = true;
		g.run(4.0);
		// the whistle is at the rate the wire is pushed: 1.5 a volt, of C2
		const float shed = g.c.wind * 1.5f * C2;
		double a = 0, b = 0;
		for (int k = 0; k < 20; k++) {
			a += partAt(g.left, shed * (0.93f + 0.007f * k), g.rate) / 20.0;
			b += partAt(g.left, 3.1f * shed * (0.93f + 0.007f * k), g.rate) / 20.0;
		}
		near = (float) a;
		far = (float) b;
		return rms(g.left);
	};
	float near, far;
	const float none = between(0.f, false, near, far);
	check(none == 0.f, "with AIR at nothing and the wind between two harmonics there is silence");
	const float some = between(0.2f, false, near, far), full = between(1.f, false, near, far);
	std::printf("  (the wire's whistle alone in a wind of 4.3 V: %.3f V rms with AIR as it comes, %.3f V at full)\n", some, full);
	check(full > 0.5f && std::fabs(full / some - 5.f) < 0.5f, "AIR is how much of the wire's whistle is heard");
	check(near > 6.f * far, "and the whistle is at the rate the wire is pushed");
	// it is quieter while the string has taken it up
	float heldNear, heldFar;
	between(1.f, true, heldNear, heldFar);
	// (the tone itself is at 6 times C2, which is where the whistle is too: look beside it)
	check(heldFar < far * 1.2f, "and no louder while the string sings");
}

TEST(box) {
	// one harmonic near the box's second resonance (390 Hz: the sixth of C2, 392 Hz) and one away from all three (the 10th, 654 Hz)
	auto size = [&](float box, float wind) {
		Rig g;
		g.plain();
		g.c.box = box;
		g.c.wind = wind;
		g.c.wire = 6.f / 4.f;
		g.run(2.0);
		g.keep = true;
		g.run(1.0);
		return rms(g.left) / std::min(1.f, (wind / FULL_AT) * (wind / FULL_AT));
	};
	const float onDry = size(0.f, 4.f), onBox = size(1.f, 4.f), offDry = size(0.f, 20.f / 3.f), offBox = size(1.f, 20.f / 3.f);
	std::printf("  (BOX at full against nothing: the harmonic at 392 Hz is %.2f times as loud, the one at 654 Hz %.2f times)\n", onBox / onDry, offBox / offDry);
	check(onBox > 1.5f * onDry && offBox < 0.75f * offDry, "the box brings out what is near its resonances and holds back the rest");
}

TEST(breaking) {
	// never, as it comes
	Rig never;
	never.c.strings = 8;
	never.c.wind = 10.f;
	never.c.gust = 0.3f;
	never.run(60.0);
	check(never.snaps == 0 && never.harp.brokenCount() == 0, "as it comes no string breaks, in a minute of the strongest wind");
	// SNAP at 4 V, GAUGE at full: the thinnest breaks from 4 V of wind, the thickest from 7 V
	{
		Rig g(48000.f, 3);
		g.c.strings = 8;
		g.c.gauge = 1.f;
		g.c.gust = 0.f;
		g.c.hold = 1.f;
		g.c.wire = 0.75f;
		g.c.snaps = true;
		g.c.snap = 4.f;
		g.c.wind = 5.4f;
		g.run(150.0);
		bool right = true;
		std::string gone;
		for (int k = 0; k < STRINGS; k++) {
			const bool should = 4.f + (1.f - thinOf(k)) * SNAP_SPREAD < 5.4f;
			right = right && g.harp.seen(k).broken == should;
			if (g.harp.seen(k).broken)
				gone += f("%d ", k + 1);
		}
		check(right && g.harp.brokenCount() == 4 && g.snaps == 4, f("SNAP at 4 V, a wind of 5.4 V: the four thinnest strings break and the four thickest do not (gone: %s), a trigger each", gone.c_str()));
		g.c.wind = 9.f;
		g.run(60.0);
		check(g.harp.brokenCount() == 8 && g.snaps == 8, f("in a wind of 9 V the rest go (%d broken, %d triggers)", g.harp.brokenCount(), g.snaps));
		g.run(1.0);
		g.keep = true;
		g.run(1.0);
		check(peak(g.left) < 1e-3f && g.o.sings < 0.01f, "and a harp with no strings is silent");
		g.keep = false;
		g.c.snaps = false;
		g.harp.mend();
		g.c.wind = 4.f;
		g.run(4.0);
		int singing = 0;
		for (int k = 0; k < STRINGS; k++)
			singing += g.harp.seen(k).level > 0.3f && !g.harp.seen(k).broken;
		check(g.harp.brokenCount() == 0 && singing == 8, "MEND puts them back, and they sing");
	}
	// in a rising wind the thinner half go before the thicker, and how long a string lasts
	int thinFirst = 0;
	double took = 0;
	for (uint32_t seed = 1; seed <= 20; seed++) {
		Rig g(48000.f, seed);
		g.c.strings = 8;
		g.c.gauge = 1.f;
		g.c.gust = 0.f;
		g.c.hold = 1.f;
		g.c.snaps = true;
		g.c.snap = 4.f;
		int which = -1;
		for (int i = 0; i < 9000 && which < 0; i++) {
			g.c.wind = 3.f + 6.f * (float) i / 9000.f;
			g.run(0.01);
			if (g.harp.brokenCount())
				for (int k = 0; k < STRINGS; k++)
					if (g.harp.seen(k).broken)
						which = k;
		}
		thinFirst += which >= 0 && thinOf(which) > 0.5f;
		// one string alone, a volt over what SNAP says
		Rig one(48000.f, seed + 100);
		one.plain();
		one.c.snaps = true;
		one.c.snap = 4.f;
		one.c.wind = 16.f / 3.f;
		double when = 0;
		for (int i = 0; i < 12000 && !one.snaps; i++) {
			one.run(0.01);
			when = (i + 1) * 0.01;
		}
		took += when / 20.0;
	}
	std::printf("  (over twenty harps in a wind rising over 90 s: the first string to go was one of the four thinnest %d times; a string alone in a wind 1.3 V over what SNAP says lasted %.1f s on average)\n", thinFirst, took);
	check(thinFirst >= 19, "the thinnest go first");
	check(took > 0.5 && took < 8.0, "a string in a wind over what SNAP says lasts some seconds");
	// under the wind SNAP says, none
	Rig under;
	under.c.strings = 8;
	under.c.gust = 0.f;
	under.c.snaps = true;
	under.c.snap = 6.f;
	under.c.wind = 5.9f;
	under.run(60.0);
	check(under.snaps == 0, "in a wind under what SNAP says, none breaks");
	// a string that is not singing does not break
	Rig quiet;
	quiet.plain();
	quiet.c.hold = 0.f;
	quiet.c.snaps = true;
	quiet.c.snap = 4.f;
	quiet.c.wind = 6.3f; // between harmonics: nothing sings
	quiet.run(30.0);
	check(quiet.snaps == 0 && quiet.harp.seen(0).level == 0.f, "nor does a string that is not singing, whatever the wind");
	// the crack is heard
	Rig crack;
	crack.plain();
	crack.c.snaps = true;
	crack.c.snap = 4.f;
	crack.c.wind = 8.f;
	crack.keep = true;
	double at = -1;
	for (int i = 0; i < 60000 && at < 0; i++) {
		crack.run(0.001);
		if (crack.snaps)
			at = (i + 1) * 0.001;
	}
	const size_t from = crack.left.size();
	crack.run(0.2);
	float most = 0.f;
	for (size_t i = from - 48; i < from + 480 && i < crack.left.size(); i++)
		most = std::max(most, std::fabs(crack.left[i]));
	check(at > 0 && most > 1.5f && rms(crack.left, from + 7200) < 0.02f, f("a string breaking cracks (%.1f V) and is then gone", most));
}

// ------------------------------------------------------------------ what comes out, and care

TEST(how_loud_it_is) {
	Rig g;
	g.c.wind = 5.f;
	g.run(4.0);
	g.keep = true;
	g.run(20.0);
	std::printf("  (as it comes in a wind of 5 V: %.2f V rms left and %.2f V right, peaks of %.1f V; SINGS at %.1f V)\n", rms(g.left), rms(g.right), std::max(peak(g.left), peak(g.right)), g.o.sings);
	check(rms(g.left) > 0.6f && rms(g.left) < 2.5f && peak(g.left) < 9.f, "six strings in a wind of 5 V are a volt or so rms");
	Rig still;
	still.c.gust = 0.f;
	still.c.wind = 6.f;
	still.c.gauge = 0.f;
	still.c.stray = 0.f;
	still.run(12.0);
	check(std::fabs(still.o.sings - 10.f) < 0.05f, f("every string full on its harmonic: SINGS at 10 V (%.2f)", still.o.sings));
	still.c.wind = 6.f * 0.5f;
	still.c.wire = 3.f;
	still.c.ring = 0.5f;
	still.run(6.0);
	check(std::fabs(still.o.sings - 3.6f) < 0.1f, f("and in a wind of 3 V at %.2f V, as the wind's square", still.o.sings));
	// one string and eight are about as loud
	float level[2];
	int at = 0;
	for (int strings : {1, 8}) {
		Rig r;
		r.c.strings = strings;
		r.c.gust = 0.f;
		r.c.box = 0.f;
		r.c.air = 0.f;
		r.c.gauge = 1.f;
		r.c.hold = 1.f;
		r.c.width = 0.f;
		r.c.wind = 4.f;
		r.run(4.0);
		r.keep = true;
		r.run(4.0);
		level[at++] = rms(r.left);
	}
	check(level[1] < 1.6f * level[0] && level[1] > 0.4f * level[0], f("one string and eight are about as loud (%.2f V and %.2f V)", level[0], level[1]));
}

TEST(no_harmonic_past_the_last) {
	// thin wire in a gale is pushed faster than the 24th harmonic: it whistles and does not sing
	Rig g;
	g.plain();
	g.c.wire = 4.f;
	g.c.wind = 8.f; // 32 harmonics up
	g.run(3.0);
	check(g.harp.seen(0).held == 0 && g.harp.seen(0).level == 0.f, "a wire pushed faster than its 24th harmonic does not sing");
	g.c.wind = 6.f; // the 24th
	g.run(3.0);
	check(g.harp.seen(0).held == 24, "the 24th is the last");
	// nor above 14 kHz: a harp tuned high
	Rig high;
	high.plain();
	high.c.volts = 3.f; // C7: 2093 Hz
	high.c.wind = 4.f;  // the 6th would be 12.6 kHz
	high.run(2.0);
	const int sixth = high.harp.seen(0).held;
	high.c.wind = 14.f / 3.f; // the 7th would be 14.7 kHz
	high.run(2.0);
	check(sixth == 6 && high.harp.seen(0).held == 0, "and no harmonic over 14 kHz sings");
}

TEST(whatever_comes_in) {
	for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
		Rig g(rate);
		g.plain();
		g.c.wind = 4.f;
		g.run(2.0);
		g.keep = true;
		g.run(1.0);
		const float hz = pitchOf(g.left, 6.f * C2, rate);
		check(g.finite && std::fabs(cents(hz, 6.f * C2)) < 1.f && std::fabs(rms(g.left) - 0.64f * GAIN * 0.7071f * 0.7071f / std::sqrt(6.f)) < 0.01f, f("at %g Hz the 6th harmonic is at its pitch (%.2f cents off) and %.3f V rms", rate, cents(hz, 6.f * C2), rms(g.left)));
	}
	Rig g;
	g.keep = true;
	uint32_t r = 4321;
	auto next = [&]() {
		r = r * 1664525u + 1013904223u;
		return (float) (r >> 8) / 16777216.f;
	};
	const float nan = std::nanf("");
	for (int round = 0; round < 400; round++) {
		g.c.strings = (int) (next() * 20.f) - 5;
		g.c.tuning = (int) (next() * 12.f) - 3;
		g.c.volts = round % 19 == 4 ? nan : next() * 24.f - 12.f;
		g.c.stray = next() * 200.f - 50.f;
		g.c.wire = next() * 50.f - 5.f;
		g.c.gauge = next() * 3.f - 1.f;
		g.c.wind = round % 17 == 3 ? nan : next() * 30.f - 10.f;
		g.c.gust = next() * 3.f - 1.f;
		g.c.directed = next() > 0.5f;
		g.c.west = round % 13 == 5 ? nan : next() * 30.f - 15.f;
		g.c.south = next() * 30.f - 15.f;
		g.c.facing = round % 23 == 7 ? nan : next() * 2000.f - 1000.f;
		g.c.hold = next() * 3.f - 1.f;
		g.c.swell = next() * 20.f - 2.f;
		g.c.ring = next() * 40.f - 2.f;
		g.c.air = next() * 3.f - 1.f;
		g.c.box = next() * 3.f - 1.f;
		g.c.width = next() * 3.f - 1.f;
		g.c.snaps = next() > 0.5f;
		g.c.snap = next() * 12.f - 1.f;
		if (round % 9 == 0)
			g.harp.mend();
		g.run(0.05);
	}
	check(g.finite && peak(g.left) <= 10.f && peak(g.right) <= 10.f && g.o.sings >= 0.f && g.o.sings <= 10.f && g.o.felt >= 0.f && g.o.felt <= 10.f, "whatever the controls and the jacks are given, every output is a number within its range");
}

TEST(what_it_costs) {
	Rig g;
	g.c.strings = 8;
	g.c.gauge = 1.f;
	g.c.gust = 1.f;
	g.c.air = 1.f;
	g.c.ring = 20.f;
	g.c.hold = 1.f;
	g.c.wind = 6.f;
	g.run(20.0);
	float sink = 0.f;
	auto start = std::chrono::steady_clock::now();
	for (long i = 0; i < 48000L * 10; i++) {
		g.step();
		sink += g.o.left;
	}
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (eight strings in a gusting wind with long rings, at 48 kHz: %.2f%% of one core; sum %.0f)\n", 100.0 * seconds / 10.0, sink);
	check(seconds / 10.0 < 0.08, "eight strings cost under 8% of a core");
	Rig idle;
	idle.run(1.0);
	start = std::chrono::steady_clock::now();
	for (long i = 0; i < 48000L * 10; i++)
		idle.step();
	seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (with no wind: %.2f%% of one core)\n", 100.0 * seconds / 10.0);
	check(seconds / 10.0 < 0.01, "a harp with no wind costs next to nothing");
}

int main() {
	RUN(figures);
	RUN(no_wind_no_sound);
	RUN(the_wind_picks_the_harmonic);
	RUN(a_rising_wind_climbs_the_series);
	RUN(hold);
	RUN(swell_and_ring);
	RUN(louder_in_a_stronger_wind);
	RUN(tunings_and_stray);
	RUN(gauge);
	RUN(how_many_strings);
	RUN(where_they_are);
	RUN(gusts);
	RUN(facing);
	RUN(air);
	RUN(box);
	RUN(breaking);
	RUN(how_loud_it_is);
	RUN(no_harmonic_past_the_last);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("windhearpe: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
