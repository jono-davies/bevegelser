// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sweng's row of sprung filters, checked by numbers: that the filters rest
// where SPAN puts them, that the first is led and the rest follow late and
// swing past, that the swing is as fast as PACE or the clock says and dies as
// DAMP says, that a blow and loudness move the row, that each filter is where
// its weight is, and what it costs.
#include "../src/sweng/Chain.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace sweng;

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

// A row, its knobs and what came out of it.
struct Rig {
	Chain c;
	Knobs k;
	Heard h;
	float rate;
	double phase = 0.;
	explicit Rig(float r = 48000.f) : rate(r) { c.setRate(r); }
	void one(float in, bool strike = false) { c.process(in, in, k, strike, h); }
	void quiet(float seconds) {
		for (int i = 0, n = (int) (seconds * rate); i < n; i++)
			one(0.f);
	}
	// A 5 V sine for a while; the peak of an output over the last half of it.
	float sine(float hz, float seconds, int which = -1, bool right = false) {
		const int n = (int) (seconds * rate);
		float peak = 0.f;
		for (int i = 0; i < n; i++) {
			phase += hz / rate;
			if (phase >= 1.)
				phase -= 1.;
			one(5.f * (float) std::sin(2. * PI * phase));
			if (i >= n / 2)
				peak = std::max(peak, std::fabs(which < 0 ? (right ? h.r : h.l) : h.out[which]));
		}
		return peak;
	}
};

// How many times a second a filter swings through its rest after a blow, from its first few swings.
static float swings(Rig& r, float seconds, int which = FILTERS - 1, int count = 6) {
	std::vector<int> ups;
	float was = 0.f;
	for (int i = 0, n = (int) (seconds * r.rate); i < n; i++) {
		r.one(0.f, i == 0);
		const float now = r.h.from[which];
		if (i > 0 && was <= 0.f && now > 0.f)
			ups.push_back(i);
		was = now;
	}
	if ((int) ups.size() < 2)
		return 0.f;
	const int last = std::min((int) ups.size(), count) - 1;
	return (float) last * r.rate / (float) (ups[last] - ups[0]);
}

TEST(where_they_rest) {
	// on notes: each set's steps, in semitones, from a lead that is itself a note
	for (int set = 0; set < SETS; set++) {
		Rig r;
		r.k.span = ((float) set + 0.5f) / (float) SETS;
		r.k.lead = -1.03f; // a little flat of C3: it is put on C3
		r.quiet(0.1f);
		bool ok = std::fabs(r.h.pos[0] + 1.f) < 1e-5f && setFor(r.k.span) == set;
		for (int i = 1; i < FILTERS; i++)
			ok = ok && std::fabs((r.h.pos[i] - r.h.pos[i - 1]) * 12.f - setOf(set)[i - 1]) < 1e-3f;
		check(ok, f("%s: the filters rest on its steps", setName(set)));
	}
	// free: SPAN is up to two octaves from each to the next, and the lead is wherever it is put
	for (float span : {0.f, 0.25f, 1.f}) {
		Rig r;
		r.k.notes = false;
		r.k.span = span;
		r.k.lead = -1.03f;
		r.quiet(0.1f);
		check(std::fabs(r.h.pos[0] + 1.03f) < 1e-5f && std::fabs((r.h.pos[4] - r.h.pos[0]) - 8.f * span) < 1e-3f, f("free, SPAN %.2f: the row is %.2f octaves long", span, r.h.pos[4] - r.h.pos[0]));
	}
	// and with nothing moving it, nothing moves
	Rig r;
	r.quiet(2.f);
	float off = 0.f;
	for (int i = 0; i < FILTERS; i++)
		off = std::max(off, std::fabs(r.h.from[i]));
	check(off < 1e-5f, "left alone the row is still");
}

TEST(the_first_is_led) {
	Rig r;
	r.quiet(0.1f);
	bool led = true;
	for (int i = 0; i < 48000; i++) {
		r.k.lead = (i / 6000) % 2 ? 0.f : -2.f;
		r.one(0.f, i % 9000 == 0);
		led = led && r.h.pos[0] == r.k.lead && r.h.from[0] == 0.f;
	}
	check(led, "the first filter is where the lead puts it, whatever the row does");
}

TEST(a_ripple_runs_down_the_row) {
	Rig r;
	r.k.notes = false;
	r.k.span = 0.25f;
	r.quiet(0.5f);
	r.k.lead = 0.f; // up an octave, at once
	float when[FILTERS] = {-1.f, -1.f, -1.f, -1.f, -1.f}, over[FILTERS] = {};
	for (int i = 0; i < 96000; i++) {
		r.one(0.f);
		for (int j = 1; j < FILTERS; j++) {
			if (when[j] < 0.f && r.h.from[j] > -0.5f)
				when[j] = (float) i / 48000.f;
			over[j] = std::max(over[j], r.h.from[j]);
		}
	}
	check(when[1] > 0.005f && when[1] < when[2] && when[2] < when[3] && when[3] < when[4], f("each follows later than the one before (half way after %.3f, %.3f, %.3f, %.3f s)", when[1], when[2], when[3], when[4]));
	check(over[1] > 0.2f && over[2] > over[1] && over[4] > 0.5f, f("and each swings past the mark (%.2f, %.2f, %.2f, %.2f octaves)", over[1], over[2], over[3], over[4]));
	r.quiet(20.f);
	float left = 0.f;
	for (int j = 1; j < FILTERS; j++)
		left = std::max(left, std::fabs(r.h.from[j]));
	check(left < 1e-3f, f("then the row settles where the lead now is (%.5f octaves out)", left));
}

TEST(pace) {
	for (float pace : {0.f, 0.25f, 0.5f, 0.75f, 0.9f}) {
		Rig r;
		r.k.pace = pace;
		r.k.damp = 0.2f;
		r.quiet(0.1f);
		const float want = swingHz(r.k);
		const float got = swings(r, std::max(2.f, 8.f / want));
		check(std::fabs(got / want - 1.f) < 0.04f, f("PACE %.2f: the row swings %.2f times a second, wanted %.2f", pace, got, want));
	}
	Knobs k;
	k.pace = 0.f;
	const float slow = swingHz(k);
	k.pace = 1.f;
	check(std::fabs(slow - 0.1f) < 1e-4f && std::fabs(swingHz(k) - 50.f) < 0.01f, "PACE runs from a swing in ten seconds to fifty a second");
}

TEST(held_to_a_clock) {
	const float BEATS[8] = {8.f, 4.f, 2.f, 1.f, 0.5f, 1.f / 3.f, 0.25f, 0.125f};
	Knobs k;
	k.beat = 0.5f;
	bool ok = true;
	for (int place = 0; place < 8; place++) {
		k.pace = ((float) place + 0.5f) / 8.f;
		ok = ok && std::fabs(1.f / swingHz(k) - 0.5f * BEATS[place]) < 1e-4f;
	}
	check(ok, "with a clock PACE's eight places are 8, 4, 2, 1, a half, a third, a quarter and an eighth of a beat to a swing");
	k.pace = 1.f;
	check(std::fabs(1.f / swingHz(k) - 0.0625f) < 1e-4f, "and the top of the knob is still an eighth");
	Rig r;
	r.k.beat = 0.4f;
	r.k.pace = 0.45f; // a beat to a swing
	r.k.damp = 0.2f;
	r.quiet(0.1f);
	const float got = swings(r, 4.f);
	check(std::fabs(got * 0.4f - 1.f) < 0.04f, f("a clock every 0.4 s: the row swings every %.3f s", 1.f / got));
}

TEST(damp) {
	auto left = [](float damp, float after) {
		Rig r;
		r.k.damp = damp;
		r.quiet(0.1f);
		float thrown = 0.f, still = 0.f;
		for (int i = 0, n = (int) ((after + 1.f) * 48000.f); i < n; i++) {
			r.one(0.f, i == 0);
			const float a = std::fabs(r.h.from[4]);
			thrown = std::max(thrown, a);
			if (i > (int) (after * 48000.f))
				still = std::max(still, a);
		}
		return still / thrown;
	};
	const float low = left(0.f, 10.f), mid = left(0.5f, 3.f), top = left(1.f, 1.5f);
	check(low > 0.15f, f("DAMP at the bottom: the row is still swinging ten seconds after a blow (%.0f%% of the throw)", 100.f * low));
	check(mid < 0.01f, f("in the middle it is still within three (%.2f%%)", 100.f * mid));
	check(top < 0.001f, f("at the top within a second and a half (%.3f%%)", 100.f * top));
	Rig r;
	r.k.damp = 1.f;
	r.quiet(0.1f);
	check(swings(r, 5.f) == 0.f, "and at the top it comes back without once swinging past");
	check(dampOf(0.f) < 0.02f && dampOf(1.f) > 1.f, "DAMP runs from a hundredth of dead to past it");
}

TEST(a_blow) {
	auto thrown = [](float strike) {
		Rig r;
		r.k.strike = strike;
		r.k.damp = 0.f;
		r.quiet(0.1f);
		float most = 0.f;
		for (int i = 0; i < 96000; i++) {
			r.one(0.f, i == 0);
			if (std::fabs(r.h.from[4]) > std::fabs(most))
				most = r.h.from[4];
		}
		return most;
	};
	const float up = thrown(1.f), down = thrown(-1.f), third = thrown(1.f / 3.f);
	check(std::fabs(up - 3.f) < 0.1f, f("STRIKE at the top throws the far filter up three octaves (%.2f)", up));
	check(down < 0.f && std::fabs(down + up) < 0.05f, f("at the bottom as far down (%.2f)", down));
	check(std::fabs(third * 3.f / up - 1.f) < 0.02f, "a third of the knob is a third of the throw");
	check(thrown(0.f) == 0.f, "and in the middle a blow does nothing");
	// each filter is thrown further than the one before, and the first not at all
	Rig r;
	r.k.damp = 0.f;
	r.quiet(0.1f);
	float most[FILTERS] = {};
	for (int i = 0; i < 24000; i++) {
		r.one(0.f, i == 0);
		for (int j = 0; j < FILTERS; j++)
			most[j] = std::max(most[j], std::fabs(r.h.from[j]));
	}
	check(most[0] == 0.f && most[1] > 0.05f && most[2] > most[1] && most[3] > most[2] && most[4] > most[3], f("a blow throws each further than the one before (%.2f, %.2f, %.2f, %.2f octaves)", most[1], most[2], most[3], most[4]));
}

TEST(loudness_pushes) {
	auto pushed = [](float push, float side) {
		Rig r;
		r.k.push = push;
		r.k.damp = 1.f;
		for (int i = 0; i < 48000; i++)
			r.c.process(0.f, (i & 1) ? side : -side, r.k, false, r.h);
		return r.h.pos[0] + 1.f;
	};
	check(std::fabs(pushed(1.f, 5.f) - 4.f) < 0.05f, f("PUSH at the top: a 5 V sound lifts the first filter %.2f octaves", pushed(1.f, 5.f)));
	check(std::fabs(pushed(-1.f, 5.f) + 4.f) < 0.05f, "at the bottom it presses it down as far");
	check(std::fabs(pushed(0.5f, 2.5f) - 1.f) < 0.05f, "half the knob and half the loudness is a quarter of it");
	check(pushed(1.f, 0.f) == 0.f && pushed(0.f, 5.f) == 0.f, "silence pushes nothing, and nor does PUSH in the middle");
	// the push is the side sound's, not the input's; and the rest of the row follows it
	Rig r;
	r.k.push = 1.f;
	for (int i = 0; i < 24000; i++)
		r.c.process((i & 1) ? 5.f : -5.f, 0.f, r.k, false, r.h);
	check(r.h.pos[0] == -1.f, "a loud input pushes nothing while another sound is given to push");
	Rig s;
	s.k.push = 0.5f;
	s.quiet(0.1f);
	float most = 0.f;
	for (int i = 0; i < 48000; i++) {
		const float hit = i < 2400 ? ((i & 1) ? 5.f : -5.f) : 0.f; // a fiftieth-second thump
		s.c.process(0.f, hit, s.k, false, s.h);
		most = std::max(most, s.h.pos[4] - s.c.rest[4] + (s.h.pos[0] + 1.f));
	}
	check(most > 0.5f, f("a thump sends the far filter up after it (%.2f octaves)", most));
}

TEST(the_whole_row_at_once) {
	Rig r;
	r.quiet(0.1f);
	float before[FILTERS];
	for (int i = 0; i < FILTERS; i++)
		before[i] = r.h.pos[i];
	r.k.shift = 1.5f;
	float rippled = 0.f;
	bool moved = true;
	for (int i = 0; i < 24000; i++) {
		r.one(0.f);
		for (int j = 0; j < FILTERS; j++) {
			rippled = std::max(rippled, std::fabs(r.h.from[j]));
			moved = moved && std::fabs(r.h.pos[j] - before[j] - 1.5f) < 1e-5f;
		}
	}
	check(moved && rippled < 1e-5f, "a shift moves every filter by the same, at once, with no ripple");
	// and the sound moves with it: a sine where the first filter now is comes out of it loudest
	r.k.res = 0.8f;
	const float at = C4 * std::pow(2.f, -1.f + 1.5f);
	const float on = r.sine(at, 0.5f, 0), below = r.sine(at * 0.5f, 0.5f, 0);
	check(on > 4.f * below, f("the first filter sings where it was moved to (%.2f V there, %.2f V an octave under)", on, below));
}

TEST(each_filter_is_where_its_weight_is) {
	// the row at rest on major thirds from C3; a sine on each filter's note comes out of that filter loudest
	for (int which = 0; which < FILTERS; which++) {
		Rig r;
		r.k.res = 0.8f;
		r.quiet(0.05f);
		const float hz = C4 * std::pow(2.f, r.h.pos[which]);
		r.sine(hz, 0.3f);
		float out[FILTERS];
		for (int j = 0; j < FILTERS; j++)
			out[j] = 0.f;
		for (int i = 0; i < 9600; i++) {
			r.phase += hz / 48000.;
			r.one(5.f * (float) std::sin(2. * PI * r.phase));
			for (int j = 0; j < FILTERS; j++)
				out[j] = std::max(out[j], std::fabs(r.h.out[j]));
		}
		bool loudest = true;
		for (int j = 0; j < FILTERS; j++)
			loudest = loudest && (j == which || out[which] > 1.5f * out[j]);
		check(loudest, f("a sine at %.1f Hz comes loudest out of filter %d", hz, which + 1));
	}
	// and as a filter swings its peak goes with it: struck, the far filter's loudest pitch is not its rest
	Rig r;
	r.k.res = 0.8f;
	r.k.pace = 0.1f;
	r.k.damp = 0.f;
	r.k.strike = 1.f;
	r.quiet(0.05f);
	const float rest = C4 * std::pow(2.f, r.h.pos[4]);
	const float before = r.sine(rest, 0.3f, 4);
	r.one(0.f, true);
	float thrown = 0.f;
	while (std::fabs(r.h.from[4]) < 1.f && thrown < 5.f) {
		r.one(0.f);
		thrown += 1.f / 48000.f;
	}
	const float away = r.sine(rest, 0.05f, 4);
	check(before > 3.f * away, f("thrown an octave off, the far filter no longer sings at its rest (%.2f V, then %.2f V)", before, away));
}

TEST(kinds) {
	auto through = [](int kind, float hz) {
		Rig r;
		r.k.kind = kind;
		r.k.lead = 0.f;
		r.k.res = 0.1f;
		return r.sine(hz, 0.4f, 0) * (kind == PEAKS ? 1.f : (float) FILTERS);
	};
	// the first filter is at C4; a sine two octaves under and one two octaves over
	const float lowUnder = through(LOW, 65.4f), lowOver = through(LOW, 1046.5f);
	const float highUnder = through(HIGH, 65.4f), highOver = through(HIGH, 1046.5f);
	const float peakUnder = through(PEAKS, 65.4f), peakOn = through(PEAKS, 261.63f), peakOver = through(PEAKS, 1046.5f);
	check(lowUnder > 4.f && lowUnder < 6.f && lowOver < 0.1f * lowUnder, f("LOW passes what is under the filter whole and holds back what is over (%.2f V, %.2f V)", lowUnder, lowOver));
	check(highOver > 4.f && highOver < 6.f && highUnder < 0.1f * highOver, f("HIGH passes what is over and holds back what is under (%.2f V, %.2f V)", highOver, highUnder));
	check(peakOn > 3.f * peakUnder && peakOn > 3.f * peakOver, f("PEAKS passes what is at the filter and holds back both sides (%.2f V under, %.2f V at, %.2f V over)", peakUnder, peakOn, peakOver));
}

TEST(resonance) {
	float on[3], off[3];
	int n = 0;
	for (float res : {0.f, 0.5f, 1.f}) {
		Rig r;
		r.k.res = res;
		r.k.lead = 0.f;
		on[n] = r.sine(261.63f, 1.f, 0);
		Rig s;
		s.k.res = res;
		s.k.lead = 0.f;
		off[n] = s.sine(261.63f * 1.5f, 1.f, 0);
		n++;
	}
	check(off[0] / on[0] > 0.5f && off[1] / on[1] < 0.3f && off[2] / on[2] < 0.05f, f("RES narrows the peaks: a fifth away is %.0f%%, %.0f%% and %.1f%% of what is on the note", 100.f * off[0] / on[0], 100.f * off[1] / on[1], 100.f * off[2] / on[2]));
	check(on[0] > 1.f && on[2] < 10.f, f("a 5 V sine on a peak comes out between 1 and 10 V at any RES (%.2f, %.2f, %.2f V)", on[0], on[1], on[2]));
	// in LOW and HIGH it is a peak at the edge
	Rig a, b;
	a.k.kind = b.k.kind = LOW;
	a.k.lead = b.k.lead = 0.f;
	a.k.res = 0.f;
	b.k.res = 0.8f;
	check(b.sine(261.63f, 0.5f, 0) > 3.f * a.sine(261.63f, 0.5f, 0), "in LOW, RES is a peak at the edge");
}

TEST(level_and_sides) {
	Rig r;
	r.k.level = 0.f;
	check(r.sine(200.f, 0.2f) == 0.f, "LEVEL at the bottom is silence");
	float was = 0.f;
	bool rising = true;
	for (float level : {0.25f, 0.5f, 0.75f, 1.f}) {
		Rig s;
		s.k.level = level;
		s.k.res = 0.f;
		const float now = s.sine(150.f, 0.3f);
		rising = rising && now > was;
		was = now;
	}
	check(rising, "and it is louder all the way up");
	// the first filter sits in the middle, the second to the left, the third to the right
	float l[3], rr[3];
	for (int which = 0; which < 3; which++) {
		Rig s;
		s.k.res = 0.9f;
		s.k.span = 0.95f; // octaves, to hold the peaks well apart
		s.quiet(0.05f);
		const float hz = C4 * std::pow(2.f, s.h.pos[which]);
		l[which] = s.sine(hz, 0.5f);
		Rig t;
		t.k.res = 0.9f;
		t.k.span = 0.95f;
		rr[which] = t.sine(hz, 0.5f, -1, true);
	}
	check(std::fabs(l[0] / rr[0] - 1.f) < 0.1f && l[1] > 2.f * rr[1] && rr[2] > 2.f * l[2], f("the first filter is in the middle, the second to the left, the third to the right (left/right %.2f, %.2f, %.2f)", l[0] / rr[0], l[1] / rr[1], l[2] / rr[2]));
}

TEST(any_rate) {
	float got[4];
	int n = 0;
	for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
		Rig r(rate);
		r.k.pace = 0.6f;
		r.k.damp = 0.2f;
		r.quiet(0.1f);
		got[n++] = swings(r, 3.f);
	}
	Knobs k;
	k.pace = 0.6f;
	const float want = swingHz(k);
	bool ok = true;
	for (int i = 0; i < 4; i++)
		ok = ok && std::fabs(got[i] / want - 1.f) < 0.04f;
	check(ok, f("the row swings as fast at any sample rate (%.2f, %.2f, %.2f, %.2f a second; wanted %.2f)", got[0], got[1], got[2], got[3], want));
}

TEST(whatever_comes_in) {
	for (float rate : {44100.f, 192000.f}) {
		Rig r(rate);
		uint32_t seed = 7;
		auto rnd = [&seed]() {
			seed = seed * 1664525u + 1013904223u;
			return (float) (seed >> 8) / 16777216.f;
		};
		bool numbers = true;
		float most = 0.f, each = 0.f;
		for (int i = 0; i < (int) rate * 20; i++) {
			if (i % 2500 == 0) {
				r.k.lead = -12.f + 24.f * rnd();
				r.k.shift = -12.f + 24.f * rnd();
				r.k.span = -0.2f + 1.4f * rnd();
				r.k.res = -0.2f + 1.4f * rnd();
				r.k.pace = -0.2f + 1.4f * rnd();
				r.k.damp = -0.2f + 1.4f * rnd();
				r.k.strike = -1.5f + 3.f * rnd();
				r.k.push = -1.5f + 3.f * rnd();
				r.k.level = -0.2f + 1.4f * rnd();
				r.k.kind = (int) (rnd() * 5.f) - 1;
				r.k.notes = rnd() > 0.5f;
				r.k.beat = rnd() > 0.5f ? 0.f : 0.001f + rnd() * rnd() * 8.f;
			}
			float in = 30.f * rnd() - 15.f, side = 30.f * rnd() - 15.f;
			if (i % 7919 == 0)
				in = NAN;
			if (i % 7907 == 0)
				side = INFINITY;
			if (i % 7901 == 0)
				in = 1e30f;
			r.c.process(in, side, r.k, rnd() > 0.999f, r.h);
			numbers = numbers && std::isfinite(r.h.l) && std::isfinite(r.h.r);
			most = std::max(most, std::max(std::fabs(r.h.l), std::fabs(r.h.r)));
			for (int j = 0; j < FILTERS; j++) {
				numbers = numbers && std::isfinite(r.h.out[j]) && std::isfinite(r.h.pos[j]) && std::isfinite(r.h.from[j]);
				each = std::max(each, std::fabs(r.h.out[j]));
				numbers = numbers && std::fabs(r.h.pos[j]) <= 10.f && std::fabs(r.h.from[j]) <= 10.f;
			}
		}
		check(numbers, f("at %.0f Hz, every knob past its ends and every kind of rubbish in: every output a number, every place within 10 V", rate));
		check(most <= 11.f && each <= 10.f, f("and no sound over 11 V, no filter over 10 V (%.2f V, %.2f V)", most, each));
	}
}

TEST(the_same_every_time) {
	float sum[2];
	for (int go = 0; go < 2; go++) {
		Rig r;
		r.k.push = 0.5f;
		double s = 0.;
		for (int i = 0; i < 48000; i++) {
			r.one((float) ((i * 37) % 200) / 20.f - 5.f, i % 12000 == 100);
			s += r.h.l + 2. * r.h.r + r.h.pos[4];
		}
		sum[go] = (float) s;
	}
	check(sum[0] == sum[1], "the same sound and the same blows give the same ripples");
}

TEST(what_it_costs) {
	Rig r;
	r.k.push = 0.5f;
	double sink = 0.;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 48000 * 20; i++) {
		r.one((float) (i % 400) / 40.f - 5.f, i % 12000 == 0);
		sink += r.h.l;
	}
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::printf("  (twenty seconds of sound in %.3f s: %.2f%% of a core; %.0f)\n", took, 100. * took / 20., sink);
	check(took / 20. < 0.02, f("it costs under 2%% of a core (%.2f%%)", 100. * took / 20.));
}

int main() {
	RUN(where_they_rest);
	RUN(the_first_is_led);
	RUN(a_ripple_runs_down_the_row);
	RUN(pace);
	RUN(held_to_a_clock);
	RUN(damp);
	RUN(a_blow);
	RUN(loudness_pushes);
	RUN(the_whole_row_at_once);
	RUN(each_filter_is_where_its_weight_is);
	RUN(kinds);
	RUN(resonance);
	RUN(level_and_sides);
	RUN(any_rate);
	RUN(whatever_comes_in);
	RUN(the_same_every_time);
	RUN(what_it_costs);
	std::printf("sweng: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
