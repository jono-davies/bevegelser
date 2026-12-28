// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wóh's machine, checked by numbers against what the manual says of it. The
// rules that keep its faults musical are each a test here.
#include "../src/woh/Machine.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

using namespace woh;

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

// A machine with no clock, half a second round (24000 cells, 750 to a thirty-second), hard edges, no wander and
// nothing taken out of the wet sound, so that what comes out can be compared with what went in exactly.
struct Rig {
	Machine m;
	Controls c;
	Input in;
	Output o;
	float rate;
	long n = 0;
	std::vector<float> left, right;
	std::vector<long> slices;
	bool keep = false, finite = true;
	int crashes = 0;
	float most = 0.f;
	Rig(float sampleRate = 48000.f, float seconds = 0.5f) : rate(sampleRate) {
		m.setRate(rate);
		m.reset(7);
		c.seconds = seconds;
		c.window = 0.f;
		c.drift = 0.f;
		c.block = false;
		m.process(c, in, o); // so that the memory is the length asked for
		m.reset(7);
	}
	long L() const { return m.length(); }
	void step(float l, float r) {
		in.left = l;
		in.right = r;
		m.process(c, in, o);
		in.clock = in.reset = false;
		finite = finite && std::isfinite(o.left) && std::isfinite(o.right) && std::isfinite(o.supply) && std::isfinite(o.pitch);
		most = std::max(most, std::max(std::fabs(o.left), std::fabs(o.right)));
		crashes += o.crash;
		if (o.slice)
			slices.push_back(n);
		if (keep) {
			left.push_back(o.left);
			right.push_back(o.right);
		}
		n++;
	}
	void step(float x) { step(x, x); }
	void forget() {
		left.clear();
		right.clear();
		slices.clear();
	}
};

// The span as a ramp from -4 V to 4 V: what comes out then says where in the span it was written.
static float ramp(long j, long L) { return 8.f * (float) (((j % L) + L) % L) / (float) L - 4.f; }
static void runRamp(Rig& g, long samples) {
	for (long i = 0; i < samples; i++)
		g.step(ramp(g.n, g.L()));
}
// What the left reader should be playing at sample n, by the lines stuck and what they are stuck at.
static float expected(long n, long L, int stuck, int values) {
	const long nat = n % L, width = L / SLICES;
	const int slice = (int) (nat / width);
	const long pm = nat + (long) (mapSlice(slice, stuck, values) - slice) * width;
	return ramp(pm - 1, L);
}
static float sine(long n, float hz, float rate, float volts) { return volts * (float) std::sin(2.0 * M_PI * (double) hz * (double) n / (double) rate); }
static float rms(const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, v.size());
	double s = 0;
	for (size_t i = from; i < to; i++)
		s += (double) v[i] * v[i];
	return to > from ? (float) std::sqrt(s / (double) (to - from)) : 0.f;
}
static float partAt(const std::vector<float>& v, size_t from, size_t to, float hz, float rate) {
	double re = 0, im = 0;
	const double w = 2.0 * M_PI * hz / rate;
	const size_t n = to - from;
	for (size_t i = 0; i < n; i++) {
		const double window = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double) i / (double) n);
		re += window * v[from + i] * std::cos(w * (double) i);
		im += window * v[from + i] * std::sin(w * (double) i);
	}
	return (float) (4.0 * std::sqrt(re * re + im * im) / (double) n);
}
static float pitchOf(const std::vector<float>& v, size_t from, size_t to, float about, float rate, float span = 0.03f) {
	float low = about * (1.f - span), high = about * (1.f + span);
	for (int i = 0; i < 40; i++) {
		const float a = low + (high - low) / 3.f, b = high - (high - low) / 3.f;
		if (partAt(v, from, to, a, rate) < partAt(v, from, to, b, rate))
			low = a;
		else
			high = b;
	}
	return 0.5f * (low + high);
}
static float cents(float hz, float against) { return 1200.f * std::log2(hz / against); }
static int bitsIn(uint32_t x) {
	int n = 0;
	for (; x; x >>= 1)
		n += (int) (x & 1u);
	return n;
}
static uint32_t noise = 22222;
static float hiss() {
	noise = noise * 1664525u + 1013904223u;
	return (float) (int32_t) noise * (1.f / 2147483648.f);
}

// ------------------------------------------------------------------ the figures

TEST(figures) {
	CHECK(stepRatio(0) == 1.f && std::fabs(stepRatio(1) - 2.f / 3.f) < 1e-6f && stepRatio(2) == 0.5f && std::fabs(stepRatio(3) - 1.f / 3.f) < 1e-6f && stepRatio(4) == 0.25f);
	for (int i = 0; i < STEPS; i++) {
		CHECK_NEAR(stepOctaves(i), std::log2(stepRatio(i)), 1e-5);
		CHECK_EQ(nearestStep(stepOctaves(i)), i);
	}
	// every step is a fifth or an octave from the next: no other interval
	for (int i = 1; i < STEPS; i++) {
		const float semis = 12.f * (stepOctaves(i - 1) - stepOctaves(i));
		check(std::fabs(semis - 7.02f) < 0.01f || std::fabs(semis - 4.98f) < 0.01f, f("from step %d to step %d is a fifth or a fourth down (%.2f semitones)", i - 1, i, semis));
	}
	CHECK(nearestStep(0.1f) == 0 && nearestStep(-0.2f) == 0 && nearestStep(-0.4f) == 1 && nearestStep(-0.9f) == 2 && nearestStep(-5.f) == 4);
	CHECK(std::strcmp(stepName(0), "FULL") == 0 && std::strcmp(stepName(1), "-5TH") == 0 && std::strcmp(stepName(2), "-8VE") == 0);
	CHECK_NEAR(spanOf(0.f), 0.1, 1e-6);
	CHECK_NEAR(spanOf(1.f), 4.0, 1e-4);
	CHECK_NEAR(spanOf(0.4872f), 2.0, 1e-3);
	CHECK(pulsesOf(0.f) == 1 && pulsesOf(0.25f) == 2 && pulsesOf(0.5f) == 4 && pulsesOf(0.75f) == 8 && pulsesOf(1.f) == 16);
	CHECK_NEAR(recoverOf(0.f), 0.05, 1e-6);
	CHECK_NEAR(recoverOf(1.f), 5.0, 1e-4);
	CHECK_NEAR(recoverOf(0.5f), 0.5, 1e-4);
	// the address: the 1/2 line is the top bit
	CHECK_EQ(mapSlice(13, 0, 0), 13);
	CHECK(mapSlice(31, 1, 0) == 15 && mapSlice(0, 1, 1) == 16 && mapSlice(31, 16, 0) == 30 && mapSlice(0, 16, 16) == 1);
	CHECK(mapSlice(21, 4, 0) == 17 && mapSlice(17, 4, 4) == 21); // the 1/8 line: every other eighth (four thirty-seconds apart)
	// every pattern of five lines shuts the reader in a whole number of slices: 32, 16, 8, 4, 2 or 1
	bool whole = true;
	for (int stuck = 0; stuck < 32; stuck++)
		for (int values = 0; values < 32; values++) {
			uint32_t reach = 0;
			for (int s = 0; s < SLICES; s++)
				reach |= 1u << mapSlice(s, stuck, values);
			whole = whole && bitsIn(reach) == (32 >> bitsIn((uint32_t) stuck));
		}
	check(whole, "every pattern of stuck lines leaves the reader 32, 16, 8, 4, 2 or 1 slices");
	// thinning bits
	CHECK(squeeze(3.21f, 16.f) == 3.21f && squeeze(-7.f, 16.f) == -7.f);
	bool odd = true, rising = true, bounded = true;
	float last = -11.f;
	for (float v = -10.f; v <= 10.f; v += 0.01f) {
		const float q = squeeze(v, 4.f);
		odd = odd && std::fabs(q + squeeze(-v, 4.f)) < 1e-6f;
		rising = rising && q >= last;
		bounded = bounded && std::fabs(q) <= 10.0001f;
		last = q;
	}
	check(odd && rising && bounded && squeeze(0.f, 2.f) == 0.f, "thinned sound is the same either side of nothing, never falls as the sound rises, and is never over 10 V");
	check(squeeze(0.3f, 2.f) != 0.f && squeeze(0.02f, 4.f) != 0.f && squeeze(0.002f, 8.f) != 0.f, "0.3 V in two bits, 20 mV in four and 2 mV in eight are still sound");
	CHECK(soft(3.f) == 3.f && soft(8.f) < 8.f && soft(1e6f) <= 10.f && soft(-1e6f) >= -10.f && soft(std::nanf("")) == 0.f);
}

// ------------------------------------------------------------------ a machine in order

TEST(whole_it_passes_what_comes_in) {
	Rig g;
	g.c.drift = 0.15f; // as it comes
	g.c.window = 0.25f;
	bool same = true;
	float before = 0.f;
	for (long i = 0; i < 96000; i++) {
		const float x = sine(i, 440.f, g.rate, 5.f) + 0.3f * hiss();
		g.step(x);
		same = same && std::fabs(g.o.left - before) < 1e-5f && g.o.left == g.o.right && !g.o.slice && !g.o.fault;
		before = x;
	}
	check(same && g.o.supply == 10.f && g.o.pitch == 0.f, "with nothing stuck the wet sound is what came in a sample ago, exactly, on both sides; no SLICE, no FAULT, SUPPLY at 10 V, PITCH at 0 V");
	Rig b;
	b.c.block = true;
	b.keep = true;
	std::vector<float> in;
	for (long i = 0; i < 96000; i++) {
		in.push_back(sine(i, 440.f, b.rate, 5.f));
		b.step(in.back());
	}
	double diff = 0;
	for (size_t i = 1; i < 96000; i++)
		diff = std::max(diff, std::fabs((double) b.left[i] - in[i - 1]));
	check(diff < 1e-5, "and the same with what is under 15 Hz taken out of the repeats: there are none");
	// MIX
	Rig h;
	h.c.mix = 0.f;
	runRamp(h, 100);
	check(h.o.left == ramp(99, h.L()), "with MIX at dry the output is the input, now");
}

// ------------------------------------------------------------------ rule 1: every fault in time is a note value

TEST(each_line_alone) {
	static const char* const NAMES[LINES] = {"1/2", "1/4", "1/8", "1/16", "1/32"};
	for (int k = 0; k < LINES; k++) {
		Rig g;
		const long L = g.L();
		CHECK_EQ(L, 24000);
		runRamp(g, L + 10);
		g.c.stuck[k] = true; // just into the second time round: it sticks at the first edge of its own slice
		runRamp(g, L - 10);
		g.forget();
		bool right = true, fault = true;
		for (long i = 0; i < 2 * L; i++) {
			g.step(ramp(g.n, L));
			right = right && std::fabs(g.o.left - expected(g.n - 1, L, 1 << k, 0)) < 1e-5f;
			fault = fault && g.o.fault;
		}
		check(right && fault, f("the %s line stuck: every other slice of that length is the one before it again, to the sample, and FAULT is high", NAMES[k]));
		// SLICE: once for each repeat, on the grid
		const long pairs = 1L << k, slice = L / (2L << k);
		bool onGrid = (long) g.slices.size() == 2 * pairs;
		for (size_t i = 0; i < g.slices.size(); i++)
			onGrid = onGrid && (g.slices[i] % L) % (2 * slice) == slice;
		check(onGrid, f("and SLICE fires %ld times a span, each on the sample the repeat begins (%zu in two spans)", pairs, g.slices.size()));
	}
}

TEST(all_thirty_two_patterns) {
	bool low = true, high = true, reach = true;
	for (int mask = 1; mask < 32; mask++) {
		// stuck low: pressed as the span begins, each line sticks at its first edge
		Rig g;
		const long L = g.L();
		runRamp(g, L + 10);
		for (int k = 0; k < LINES; k++)
			g.c.stuck[k] = (mask >> k) & 1;
		runRamp(g, L - 10);
		low = low && g.m.stuckMask() == mask && g.m.valueMask() == 0;
		for (long i = 0; i < L; i++) {
			g.step(ramp(g.n, L));
			low = low && std::fabs(g.o.left - expected(g.n - 1, L, mask, 0)) < 1e-5f;
		}
		reach = reach && bitsIn(g.m.reach()) == (32 >> bitsIn((uint32_t) mask));
		// stuck high: pressed just before the span ends, each line sticks at the edge of the span
		Rig h;
		runRamp(h, 2 * L - 10);
		for (int k = 0; k < LINES; k++)
			h.c.stuck[k] = (mask >> k) & 1;
		runRamp(h, L);
		high = high && h.m.stuckMask() == mask && h.m.valueMask() == mask;
		for (long i = 0; i < L; i++) {
			h.step(ramp(h.n, L));
			high = high && std::fabs(h.o.left - expected(h.n - 1, L, mask, mask)) < 1e-5f;
		}
	}
	check(low, "all thirty-one patterns, stuck in the first of each pair: the reader is only ever in the slices the pattern allows, to the sample");
	check(high, "and stuck in the second of each pair: the same, with what was there a span ago");
	check(reach, "and each pattern leaves 16, 8, 4, 2 or 1 slices");
}

TEST(a_line_sticks_and_lets_go_on_its_own_edge) {
	Rig g;
	const long L = g.L();
	runRamp(g, L + L / 8);
	g.c.stuck[0] = true; // the 1/2 line, an eighth of the way round
	long first = -1;
	for (long i = 0; i < L && first < 0; i++) {
		g.step(ramp(g.n, L));
		if (std::fabs(g.o.left - ramp(g.n - 2, L)) > 1e-5f)
			first = (g.n - 1) % L;
	}
	check(first == L / 2 && g.m.stuckNow(0), f("the 1/2 line, pressed an eighth of the way round, does nothing until half way (%ld of %ld)", first, L));
	// let go three quarters of the way round: it holds to the end of the span
	while (g.n % L != 3 * L / 4)
		g.step(ramp(g.n, L));
	g.c.stuck[0] = false;
	long back = -1;
	bool held = true;
	for (long i = 0; i < L && back < 0; i++) {
		g.step(ramp(g.n, L));
		if (!g.m.stuckNow(0))
			back = (g.n - 1) % L;
		else
			held = held && g.o.fault;
	}
	check(back == 0 && held, f("let go three quarters of the way round, it holds until the span ends (%ld)", back));
	runRamp(g, 10);
	check(std::fabs(g.o.left - ramp(g.n - 2, L)) < 1e-5f && !g.o.fault, "and then the machine is whole again");
}

TEST(the_memory_follows_the_music) {
	// a stuck machine plays what was written this time round, not what was there when it stuck
	Rig g;
	const long L = g.L();
	runRamp(g, L + 10);
	g.c.stuck[2] = true;
	runRamp(g, L - 10);
	bool fresh = true;
	for (long i = 0; i < L; i++) {
		g.step(ramp(g.n, L) * 0.5f); // the music changes
		const long nat = (g.n - 1) % L;
		if (nat > L / 4) // after the first eighth has been written over
			fresh = fresh && std::fabs(g.o.left - 0.5f * expected(g.n - 1, L, 4, 0)) < 1e-5f;
	}
	check(fresh, "with a line stuck low, what is repeated is what has just been played");
	// HOLD: nothing more is written
	Rig h;
	runRamp(h, 2 * L);
	h.c.hold = true;
	runRamp(h, L);
	long same = 0;
	for (long i = 0; i < 2 * L; i++) {
		h.step(0.f);
		same += std::fabs(h.o.left - ramp(h.n - 2, L)) < 1e-4f;
	}
	check(same > 2 * L * 97 / 100, f("with HOLD on and silence coming in, the memory goes round as it was (%ld of %ld samples)", same, 2 * L));
	h.c.hold = false;
	for (long i = 0; i < 2 * L; i++)
		h.step(0.f);
	check(h.o.left == 0.f, "and with HOLD off it is written over");
}

// ------------------------------------------------------------------ rule 2: every fault in pitch is an interval

TEST(the_clock_falls_by_intervals) {
	static const float RATE[STEPS] = {0.f, -0.585f, -1.f, -1.585f, -2.f};
	for (int s = 1; s < STEPS; s++) {
		// an eighth of a two-second span of a 440 Hz tone, held and going round
		Rig g(48000.f, 2.f);
		const long L = g.L();
		g.c.window = 0.25f;
		for (long i = 0; i < L + L / 16; i++)
			g.step(sine(i, 440.f, g.rate, 5.f));
		g.c.hold = true;
		g.c.stuck[0] = g.c.stuck[1] = g.c.stuck[2] = true;
		for (long i = 0; i < L; i++)
			g.step(0.f);
		g.c.rate = RATE[s];
		for (long i = 0; i < L; i++)
			g.step(0.f);
		g.keep = true;
		long rounds = 0, firstRound = -1, lastRound = -1;
		float before = g.m.writerAt();
		for (long i = 0; i < 12 * L; i++) {
			g.step(0.f);
			const float at = g.m.writerAt();
			if (at < before - 0.5f) {
				if (firstRound < 0)
					firstRound = i;
				lastRound = i;
				rounds++;
			}
			before = at;
		}
		const float want = 440.f * stepRatio(s);
		const float hz = pitchOf(g.left, 0, 96000, want, g.rate);
		check(g.m.stepNow() == s && std::fabs(g.o.pitch - stepOctaves(s)) < 1e-4f, f("RATE at %s: PITCH is %.3f V", stepName(s), g.o.pitch));
		check(std::fabs(cents(hz, want)) < 4.f, f("and what was stored at 440 Hz comes out at %.2f Hz, %.1f cents from %s", hz, cents(hz, want), stepName(s)));
		const double round = rounds > 1 ? (double) (lastRound - firstRound) / (double) (rounds - 1) : 0.0;
		check(std::fabs(round - (double) L / stepRatio(s)) < 2.0, f("and once round takes %.1f samples: %.3f times as long", round, round / (double) L));
	}
	// what comes in after the clock has changed is on pitch
	Rig g(48000.f, 2.f);
	g.c.rate = -1.f;
	g.keep = true;
	for (long i = 0; i < 4 * 48000; i++)
		g.step(sine(i, 440.f, g.rate, 5.f));
	const float hz = pitchOf(g.left, 96000, 192000, 440.f, g.rate);
	check(std::fabs(cents(hz, 440.f)) < 1.f && std::fabs(rms(g.left, 96000) - 5.f * 0.7071f) < 0.1f, f("with the clock an octave down and nothing stuck, 440 Hz comes out at %.2f Hz and as loud", hz));
	// the step is taken on the edge of a thirty-second
	Rig e;
	const long L = e.L();
	runRamp(e, L + 100);
	e.c.rate = -1.f;
	long when = -1;
	for (long i = 0; i < L && when < 0; i++) {
		e.step(0.f);
		if (e.m.ratioNow() != 1.f)
			when = (e.n - 1) % L;
	}
	check(when == L / 32, f("a new RATE is taken up at the next edge of a thirty-second (%ld)", when));
}

TEST(free) {
	Rig g(48000.f, 2.f);
	const long L = g.L();
	g.c.window = 0.25f;
	g.c.free = true;
	for (long i = 0; i < L + L / 16; i++)
		g.step(sine(i, 440.f, g.rate, 5.f));
	g.c.hold = true;
	g.c.stuck[0] = g.c.stuck[1] = g.c.stuck[2] = true;
	g.c.rate = -0.3f;
	for (long i = 0; i < 2 * L; i++)
		g.step(0.f);
	g.keep = true;
	for (long i = 0; i < L; i++)
		g.step(0.f);
	const float want = 440.f * std::exp2(-0.3f), hz = pitchOf(g.left, 0, 96000, want, g.rate);
	check(std::fabs(cents(hz, want)) < 4.f && std::fabs(g.o.pitch + 0.3f) < 1e-3f, f("LAND at FREE, RATE at -0.3 octaves: 440 Hz comes out at %.2f Hz (%.1f cents off), PITCH at %.3f V", hz, cents(hz, want), g.o.pitch));
}

// ------------------------------------------------------------------ rule 3: slices have edges

TEST(window) {
	auto step = [&](float window) {
		Rig g;
		g.c.window = window;
		g.c.stuck[4] = true;
		float most = 0.f, before = 0.f;
		for (long i = 0; i < 96000; i++) {
			g.step(sine(i, 100.f, g.rate, 5.f));
			if (i > 48000)
				most = std::max(most, std::fabs(g.o.left - before));
			before = g.o.left;
		}
		return most;
	};
	const float hard = step(0.f), soft = step(0.25f), softest = step(1.f);
	std::printf("  (a 100 Hz tone at 5 V with the 1/32 line stuck: the largest step from one sample to the next is %.2f V with WINDOW at nothing, %.3f V as it comes, %.3f V at full; the tone's own is 0.065 V)\n", hard, soft, softest);
	check(hard > 3.f, "with WINDOW at nothing the slices meet with a step");
	check(soft < 0.5f && softest < 0.2f && softest < soft, "with WINDOW up they are faded across");
}

// ------------------------------------------------------------------ rule 4: bits thin the way old samplers' did

TEST(bits) {
	auto through = [&](float bits, float volts, float& error) {
		Rig g;
		g.c.bits = bits;
		g.keep = true;
		std::vector<float> in;
		for (long i = 0; i < 48000; i++) {
			in.push_back(sine(i, 220.f, g.rate, volts));
			g.step(in.back());
		}
		double e = 0;
		for (size_t i = 24000; i < 48000; i++)
			e += std::pow((double) g.left[i] - in[i - 1], 2);
		error = (float) std::sqrt(e / 24000.0) / rms(in);
		return 20.f * std::log10(std::max(1e-9f, rms(g.left, 24000)) / rms(in, 24000));
	};
	float error;
	through(16.f, 5.f, error);
	check(error < 1e-6f, "at sixteen bits the memory keeps what it is given");
	through(8.f, 5.f, error);
	const float e8 = error;
	check(error < 0.05f, f("at eight bits a 5 V tone is %.1f%% out", 100.f * error));
	through(4.f, 5.f, error);
	const float e4 = error;
	through(2.f, 5.f, error);
	check(e4 > e8 && e4 < 0.6f && error > e4, f("at four it is %.0f%% out, at two %.0f%%", 100.f * e4, 100.f * error));
	// never louder than it came, and a quiet tail is still sound
	float loudest = -99.f, quietest = 99.f;
	std::printf("  (how loud a tone comes out, against how it went in:");
	for (float bits : {8.f, 6.f, 4.f, 3.f, 2.f}) {
		std::printf(" %g bits", bits);
		for (float volts : {8.f, 5.f, 1.f, 0.3f, 0.05f}) {
			const float db = through(bits, volts, error);
			std::printf(" %+.1f", db);
			if (!(bits <= 3.f && volts < 0.2f)) { // 50 mV is under the least that two or three bits keep
				loudest = std::max(loudest, db);
				quietest = std::min(quietest, db);
			}
		}
		std::printf(" dB;");
	}
	std::printf(" for tones of 8, 5, 1, 0.3 and 0.05 V)\n");
	check(loudest < 0.3f, f("at any number of bits a tone comes out no louder than it went in (%+.2f dB at most)", loudest));
	check(quietest > -4.f, f("and not much quieter: a 50 mV tone in eight bits, six or four, and a 0.3 V tone in two, are still sound (%+.1f dB at least)", quietest));
	// where plain bits would have lost it: 50 mV of 10 V in four bits is under half a step
	check(0.05f < 0.5f * 20.f / 16.f && squeeze(0.05f, 4.f) != 0.f, "which plain four bits, in steps of 1.25 V, would have rounded to nothing");
}

TEST(tone) {
	auto through = [&](float tone, float hz) {
		Rig g;
		g.c.rate = -2.f;
		g.c.tone = tone;
		g.keep = true;
		for (long i = 0; i < 96000; i++)
			g.step(sine(i, hz, g.rate, 5.f));
		return rms(g.left, 48000) / (5.f * 0.7071f);
	};
	const float lowDull = through(0.f, 500.f), highDull = through(0.f, 11000.f), lowRaw = through(1.f, 500.f), highRaw = through(1.f, 11000.f);
	std::printf("  (the clock two octaves down: a 500 Hz tone comes through at %.2f of its size and an 11 kHz one at %.3f with TONE filtered; %.2f and %.2f with TONE raw)\n", lowDull, highDull, lowRaw, highRaw);
	check(lowDull > 0.9f && lowDull < 1.1f && highDull < 0.1f, "TONE filtered: the filter follows the clock, and what the low clock cannot carry is held back");
	check(lowRaw > 0.9f && highRaw > 0.3f, "TONE raw: it is left in, folded");
}

// ------------------------------------------------------------------ rule 5 and 7: the supply, and the crash

TEST(loudness_drains_the_supply) {
	Rig g;
	g.c.starve = 1.f;
	g.c.recover = 0.5f;
	for (long i = 0; i < 48000; i++)
		g.step(sine(i, 220.f, g.rate, 5.f));
	const float loud = g.o.supply;
	long back = -1;
	for (long i = 0; i < 4 * 48000 && back < 0; i++) {
		g.step(0.f);
		if (g.o.supply >= 6.32f)
			back = i;
	}
	check(loud < 0.5f, f("STARVE at full and a 5 V tone: SUPPLY sinks to %.2f V", loud));
	check(back > 0.4 * 48000 && back < 0.75 * 48000, f("in silence it is back to 63%% after %.2f s, with RECOVER at half a second", back / 48000.0));
	Rig q;
	q.c.starve = 1.f;
	for (long i = 0; i < 48000; i++)
		q.step(sine(i, 220.f, q.rate, 0.5f));
	check(q.o.supply > 8.f && q.o.supply < 9.3f, f("a 0.5 V tone takes little (%.2f V left)", q.o.supply));
	Rig none;
	for (long i = 0; i < 48000; i++)
		none.step(sine(i, 220.f, none.rate, 10.f));
	check(none.o.supply == 10.f, "with STARVE at nothing the supply is always full");
	// two thirds and a 5 V tone is about all of it
	Rig t;
	t.c.starve = 0.6667f;
	for (long i = 0; i < 48000; i++)
		t.step(sine(i, 220.f, t.rate, 5.f));
	check(t.o.supply < 1.5f, f("STARVE at two thirds and a 5 V tone: %.2f V left", t.o.supply));
	// SIDE
	Rig s;
	s.c.starve = 1.f;
	s.c.side = true;
	for (long i = 0; i < 48000; i++) {
		s.in.side = 0.f;
		s.step(sine(i, 220.f, s.rate, 5.f));
	}
	const float deaf = s.o.supply;
	for (long i = 0; i < 48000; i++) {
		s.in.side = sine(i, 220.f, s.rate, 5.f);
		s.step(0.f);
	}
	check(deaf == 10.f && s.o.supply < 0.5f, "with SIDE patched the supply listens to that and not to the input");
	// the SUPPLY jack
	Rig v;
	v.c.supply = 4.f;
	for (long i = 0; i < 48000; i++)
		v.step(0.f);
	check(std::fabs(v.o.supply - 6.f) < 0.01f, "4 V at the SUPPLY jack takes four tenths of it away");
}

TEST(the_order_of_failing) {
	Rig g;
	const long L = g.L();
	g.c.recover = 0.05f;
	g.c.drift = 0.15f;
	for (int k = 0; k < LINES; k++)
		g.c.weak[k] = true;
	long bits = -1, clock = -1, line[LINES] = {-1, -1, -1, -1, -1}, crash = -1, wander = -1;
	float atBits = 0, atClock = 0, atLine[LINES] = {}, atCrash = 0;
	const long total = 40 * 48000;
	for (long i = 0; i < total; i++) {
		g.c.supply = 10.f * (float) i / (float) total;
		g.step(ramp(g.n, L) * 0.1f);
		if (wander < 0 && g.m.driftDepth() > 1.05f)
			wander = i;
		if (bits < 0 && g.m.bitsNow() < 15.9f) {
			bits = i;
			atBits = g.o.supply;
		}
		if (clock < 0 && g.m.stepNow() > 0) {
			clock = i;
			atClock = g.o.supply;
		}
		for (int k = 0; k < LINES; k++)
			if (line[k] < 0 && g.m.stuckNow(k) && !g.m.crashed()) {
				line[k] = i;
				atLine[k] = g.o.supply;
			}
		if (crash < 0 && g.m.crashed()) {
			crash = i;
			atCrash = g.o.supply;
		}
	}
	std::printf("  (as the supply sinks: the clock wanders more from the first; bits thin from %.1f V; the clock falls at %.1f V; weak lines stick at %.1f V (1/32), %.1f, %.1f, %.1f and %.1f V (1/2); it crashes at %.1f V)\n", atBits, atClock, atLine[4], atLine[3], atLine[2], atLine[1], atLine[0], atCrash);
	check(wander >= 0 && wander < bits && bits < clock && clock < line[4], "as the supply sinks: the clock wanders more, then bits thin, then the clock falls, then weak lines stick");
	check(line[4] < line[3] && line[3] < line[2] && line[2] < line[1] && line[1] < line[0] && line[0] < crash, "the weak lines stick shortest slice first, and last of all it crashes");
	check(g.crashes == 1 && g.m.crashed() && g.o.fault, "CRASH fires once, and FAULT is high");
	check(g.m.stepNow() == 3 && std::fabs(g.o.pitch - stepOctaves(3)) < 1e-4f, f("by then the clock has fallen three steps (%s)", stepName(g.m.stepNow())));
	// a crash goes round the eighth it was in: the writer has stopped, and the reader has one eighth of the span
	const uint32_t reach = g.m.reach();
	g.keep = true;
	float low = 99.f, high = -99.f;
	for (long i = 0; i < 4 * L; i++) {
		g.step(0.f);
		low = std::min(low, g.o.left);
		high = std::max(high, g.o.left);
	}
	check(bitsIn(reach) <= 4 && high - low <= 0.8f * 0.125f + 0.2f && rms(g.left) > 0.01f, f("crashed, it goes round an eighth of the span or less (%d thirty-seconds; what comes out spans %.3f V of the ramp's 0.8 V)", bitsIn(reach), high - low));
	// and comes back on the edge of the span
	g.c.supply = 0.f;
	for (int k = 0; k < LINES; k++)
		g.c.weak[k] = false;
	long back = -1;
	float where = -1.f;
	for (long i = 0; i < 20 * L && back < 0; i++) {
		const float before = g.m.writerAt();
		g.step(0.f);
		if (!g.m.crashed()) {
			back = i;
			where = before;
		}
	}
	check(back >= 0 && (where > 0.999f || where < 0.001f), f("with the supply back it starts again on the edge of the span (the writer at %.4f)", where));
	for (long i = 0; i < 4 * L; i++)
		g.step(ramp(g.n, L));
	bool whole = g.m.stepNow() == 0 && !g.o.fault && g.m.ratioNow() == 1.f;
	float before = ramp(g.n - 1, L);
	for (long i = 0; i < 1000; i++) {
		g.step(ramp(g.n, L));
		whole = whole && std::fabs(g.o.left - before) < 1e-5f;
		before = ramp(g.n - 1, L);
	}
	check(whole && g.crashes == 1, "and then it is whole: the clock at full, nothing stuck, and what comes out is what came in");
}

TEST(weak_lines_and_strong) {
	Rig g;
	const long L = g.L();
	g.c.weak[4] = true;
	g.c.recover = 0.05f;
	runRamp(g, 2 * L);
	check(!g.m.stuckNow(4) && !g.o.fault, "a weak line holds while the supply is good");
	g.c.supply = 5.5f; // 0.45 left: under the 1/32 line's mark, over the 1/16's
	g.c.weak[3] = false;
	runRamp(g, 2 * L);
	check(g.m.stuckNow(4) && !g.m.stuckNow(3) && g.o.fault, "and sticks when it is low");
	g.c.supply = 0.f;
	runRamp(g, 2 * L);
	check(!g.m.stuckNow(4), "and holds again when it is back");
	// a line that is not weak never sticks by the supply, short of a crash
	Rig s;
	s.c.supply = 8.5f;
	runRamp(s, 4 * L);
	check(s.m.stuckMask() == 0 && !s.m.crashed() && s.m.stepNow() == 3, "with no line weak and the supply at 1.5 V nothing sticks, though the clock has fallen");
}

// ------------------------------------------------------------------ rule 6: never louder broken than whole

TEST(never_louder_broken) {
	float worst = 0.f, least = 99.f;
	for (int mask = 1; mask < 32; mask++) {
		Rig g;
		g.c.window = 0.25f;
		g.c.block = true;
		for (int k = 0; k < LINES; k++)
			g.c.stuck[k] = (mask >> k) & 1;
		g.keep = true;
		std::vector<float> in;
		for (long i = 0; i < 3 * 24000; i++) {
			in.push_back(2.f * hiss() + sine(i, 330.f, g.rate, 2.f));
			g.step(in.back());
		}
		const float db = 20.f * std::log10(rms(g.left, 24000) / rms(in, 24000));
		worst = std::max(worst, db);
		least = std::min(least, db);
	}
	std::printf("  (over the thirty-one patterns, what comes out is from %.1f dB to %+.1f dB of what went in)\n", least, worst);
	check(worst < 1.5f && least > -3.f, "under every pattern of stuck lines the wet sound is within a few dB of what went in");
	// a slice going round leaves no standing voltage
	Rig d;
	d.c.block = true;
	d.c.window = 0.25f;
	for (long i = 0; i < 24000 + 2000; i++)
		d.step(sine(i, 20.f, d.rate, 5.f));
	d.c.hold = true;
	d.c.stuck[0] = d.c.stuck[1] = d.c.stuck[2] = true;
	for (long i = 0; i < 48000; i++)
		d.step(0.f);
	d.keep = true;
	for (long i = 0; i < 96000; i++)
		d.step(0.f);
	double mean = 0;
	for (float x : d.left)
		mean += x;
	mean /= (double) d.left.size();
	check(std::fabs(mean) < 0.05 && rms(d.left) > 0.3f, f("an eighth of a 20 Hz tone going round has no standing voltage in it (%.4f V, of %.2f V rms)", mean, rms(d.left)));
}

// ------------------------------------------------------------------ the rest

TEST(loop) {
	Rig g;
	const long L = g.L();
	g.c.loop = 0.5f;
	g.keep = true;
	for (long i = 0; i < 4 * L; i++)
		g.step(i < 2400 ? sine(i, 440.f, g.rate, 4.f) : 0.f);
	const float first = rms(g.left, 0, 2400), second = rms(g.left, (size_t) L, (size_t) L + 2400), third = rms(g.left, (size_t) (2 * L), (size_t) (2 * L) + 2400), between = rms(g.left, 4800, (size_t) L - 100);
	check(std::fabs(second / first - 0.5f) < 0.02f && std::fabs(third / first - 0.25f) < 0.02f && between < 1e-4f, f("LOOP at half and nothing stuck: what came in comes round again a span later at %.2f of its size, and again at %.2f", second / first, third / first));
	// a repeat is written where it is played, and is still there when the line is let go
	Rig p;
	p.c.loop = 1.f;
	for (long i = 0; i < L; i++)
		p.step(i < L / 2 ? sine(i, 440.f, p.rate, 2.f) : 0.f); // a tone in the first half, silence in the second
	for (long i = 0; i < L; i++) {
		if (i == 10)
			p.c.stuck[0] = true;
		p.step(i % L < L / 2 ? sine(i, 440.f, p.rate, 2.f) : 0.f); // the second half now repeats the first, and is written
	}
	p.c.stuck[0] = false;
	p.keep = true;
	for (long i = 0; i < 2 * L; i++)
		p.step(0.f);
	const float stayed = rms(p.left, (size_t) (L + L / 2) + 500, (size_t) (2 * L) - 500);
	check(stayed > 0.5f, f("with LOOP up, a repeat is written into the memory as it plays, and is still there a span after the line is let go (%.2f V rms)", stayed));
	// and it is bounded
	Rig b;
	b.c.loop = 1.f;
	for (long i = 0; i < 20 * L; i++)
		b.step(sine(i, 440.f, b.rate, 8.f));
	check(b.finite && b.most <= 10.f, f("LOOP at full with a loud tone for twenty spans stays under 10 V (%.2f V)", b.most));
}

TEST(leak) {
	auto run = [&](float leak, long& same, long& oneLive, long& total) {
		Rig g;
		const long L = g.L();
		g.c.leak = leak;
		runRamp(g, L + 10);
		g.c.stuck[2] = true;
		runRamp(g, L - 10);
		same = oneLive = total = 0;
		for (long i = 0; i < L; i++) {
			g.step(ramp(g.n, L));
			const float live = ramp(g.n - 2, L);
			const bool l = std::fabs(g.o.left - live) < 1e-5f, r = std::fabs(g.o.right - live) < 1e-5f;
			same += g.o.left == g.o.right;
			oneLive += l != r;
			total++;
		}
	};
	long same, oneLive, total;
	run(0.f, same, oneLive, total);
	check(same == total, "LEAK at nothing: both sides stick alike");
	run(0.45f, same, oneLive, total);
	check(same == total, "LEAK under a half leaves the 1/8 line alike");
	run(0.55f, same, oneLive, total);
	check(same == 0 && oneLive == total, "over a half, the 1/8 line sticks unlike: while one side plays what comes in the other plays a repeat, turn about");
	CHECK(leakAt(4) < leakAt(3) && leakAt(3) < leakAt(2) && leakAt(2) < leakAt(1) && leakAt(1) < leakAt(0) && leakAt(0) < 1.f && leakAt(4) > 0.f);
}

TEST(drift) {
	auto run = [&](float drift, float& low, float& high, bool& unlike, std::vector<long>& slices) {
		Rig g(48000.f, 2.f);
		const long L = g.L();
		g.c.window = 0.25f;
		g.c.drift = drift;
		for (long i = 0; i < L + L / 16; i++)
			g.step(sine(i, 440.f, g.rate, 5.f));
		g.c.hold = true;
		g.c.stuck[0] = g.c.stuck[1] = g.c.stuck[2] = true;
		for (long i = 0; i < L; i++)
			g.step(0.f);
		g.forget();
		g.keep = true;
		for (long i = 0; i < 20 * 48000; i++)
			g.step(0.f);
		low = 1e9f;
		high = 0.f;
		// in each quarter second that holds no seam
		for (size_t from = 0; from + 9600 <= g.left.size(); from += 12000) {
			const float hz = pitchOf(g.left, from + 1200, from + 9600, 440.f, g.rate, 0.07f);
			low = std::min(low, hz);
			high = std::max(high, hz);
		}
		unlike = false;
		for (size_t i = 0; i < g.left.size(); i++)
			unlike = unlike || std::fabs(g.left[i] - g.right[i]) > 0.5f;
		slices = g.slices;
	};
	float low, high;
	bool unlike;
	std::vector<long> none, full;
	run(0.f, low, high, unlike, none);
	check(std::fabs(cents(low, 440.f)) < 2.f && std::fabs(cents(high, 440.f)) < 2.f && !unlike, "with DRIFT at nothing a held slice is at its pitch, the same both sides");
	run(1.f, low, high, unlike, full);
	std::printf("  (DRIFT at a semitone: a held 440 Hz slice is heard from %.0f to %+.0f cents over twenty seconds)\n", cents(low, 440.f), cents(high, 440.f));
	check(cents(high, 440.f) - cents(low, 440.f) > 15.f && cents(low, 440.f) > -105.f && cents(high, 440.f) < 105.f && unlike, "with DRIFT at a semitone it wanders, never more than a semitone either way, and not alike on the two sides");
	check(full == none && !full.empty(), "and every slice still begins on the same sample: the wander is in the pitch, not the time");
}

TEST(a_clock) {
	Rig g;
	g.c.clocked = true;
	g.c.pulses = 4;
	auto pulses = [&](int count, long every, std::vector<float>* atBar) {
		for (int p = 0; p < count; p++)
			for (long i = 0; i < every; i++) {
				if (i == 0)
					g.in.clock = true;
				const float before = g.m.writerAt();
				g.step(0.f);
				if (atBar && i == 0)
					atBar->push_back(before);
			}
	};
	pulses(8, 6000, NULL);
	check(g.L() == 24000, f("a pulse every 6000 samples and SPAN at 4: once round is %ld cells", g.L()));
	// the writer is at the start of the memory on every fourth pulse
	std::vector<float> at;
	pulses(16, 6000, &at);
	bool locked = true;
	for (size_t i = 0; i < at.size(); i++) {
		const float want = (float) (i % 4) / 4.f;
		locked = locked && std::fabs(at[i] - want) < 0.001f;
	}
	check(locked, "and the writer is a quarter further round at each pulse");
	// a new tempo
	pulses(4, 5000, NULL);
	check(g.L() == 20000, f("at a pulse every 5000 samples it is %ld cells", g.L()));
	at.clear();
	pulses(16, 5000, &at);
	int offGrid = 0;
	for (size_t i = 4; i < at.size(); i++) {
		const float off = std::fabs(at[i] * 4.f - std::floor(at[i] * 4.f + 0.5f));
		offGrid += off > 0.01f;
	}
	check(offGrid == 0, "and the writer is on a quarter of the span at every pulse again");
	// RESET puts the writer at the start
	for (long i = 0; i < 1234; i++)
		g.step(0.f);
	g.in.reset = true;
	g.step(0.f);
	check(g.m.writerAt() < 0.001f, "RESET puts the writer at the start of the memory");
	// SPAN at 16
	g.c.pulses = 16;
	pulses(4, 5000, NULL);
	check(g.L() == 80000, f("SPAN at 16 pulses: %ld cells", g.L()));
	// if the clock stops, it goes on at the last tempo
	for (long i = 0; i < 300000; i++)
		g.step(0.f);
	check(g.L() == 80000 && g.finite, "if the clock stops it goes on as it was");
	// with no clock SPAN is a time
	Rig t(48000.f, 0.1f);
	t.step(0.f);
	const long shortest = t.L();
	t.c.seconds = 4.f;
	for (int i = 0; i < 32; i++)
		t.step(0.f);
	check(shortest == 4800 && t.L() == 192000, "with no clock SPAN is from a tenth of a second to four seconds");
}

TEST(whatever_comes_in) {
	for (float rate : {44100.f, 96000.f, 192000.f}) {
		Rig g(rate);
		bool same = true;
		float before = 0.f;
		for (long i = 0; i < (long) rate; i++) {
			const float x = sine(i, 440.f, rate, 5.f);
			g.step(x);
			same = same && std::fabs(g.o.left - before) < 1e-5f;
			before = x;
		}
		check(same && g.L() == (long) (0.5f * rate + 0.5f), f("at %g Hz a machine in order passes what comes in, and half a second is %ld cells", rate, g.L()));
	}
	Rig g;
	uint32_t r = 4321;
	auto next = [&]() {
		r = r * 1664525u + 1013904223u;
		return (float) (r >> 8) / 16777216.f;
	};
	const float nan = std::nanf("");
	for (int round = 0; round < 600; round++) {
		g.c.clocked = next() > 0.6f;
		g.c.pulses = (int) (next() * 40.f) - 4;
		g.c.seconds = next() * 30.f - 2.f;
		for (int k = 0; k < LINES; k++) {
			g.c.stuck[k] = next() > 0.6f;
			g.c.weak[k] = next() > 0.6f;
		}
		g.c.hold = next() > 0.8f;
		g.c.loop = next() * 3.f - 1.f;
		g.c.leak = next() * 3.f - 1.f;
		g.c.rate = round % 17 == 3 ? nan : next() * 6.f - 4.f;
		g.c.free = next() > 0.5f;
		g.c.starve = next() * 3.f - 1.f;
		g.c.recover = next() * 10.f - 1.f;
		g.c.drift = next() * 4.f - 1.f;
		g.c.bits = round % 19 == 4 ? nan : next() * 30.f - 5.f;
		g.c.window = next() * 3.f - 1.f;
		g.c.tone = next() * 3.f - 1.f;
		g.c.mix = next() * 3.f - 1.f;
		g.c.side = next() > 0.5f;
		g.c.supply = round % 13 == 5 ? nan : next() * 30.f - 10.f;
		g.c.block = next() > 0.3f;
		const float size = round % 7 == 0 ? 1000.f : 12.f;
		for (long i = 0; i < 2400; i++) {
			g.in.clock = next() > 0.9995f;
			g.in.reset = next() > 0.9999f;
			g.in.side = round % 11 == 2 ? nan : size * (2.f * next() - 1.f);
			g.step(round % 23 == 7 && i == 100 ? nan : size * (2.f * next() - 1.f), size * (2.f * next() - 1.f));
		}
	}
	check(g.finite && g.most <= 10.f && g.o.supply >= 0.f && g.o.supply <= 10.f && g.o.pitch <= 0.f && g.o.pitch >= -2.001f, f("whatever the controls and the jacks are given, every output is a number within its range (%.2f V at most)", g.most));
}

TEST(what_it_costs) {
	Rig g;
	g.c.window = 0.25f;
	g.c.drift = 1.f;
	g.c.block = true;
	g.c.loop = 0.5f;
	g.c.rate = -0.585f;
	g.c.bits = 6.f;
	g.c.stuck[1] = g.c.stuck[3] = g.c.stuck[4] = true;
	for (long i = 0; i < 48000; i++)
		g.step(sine(i, 220.f, g.rate, 4.f));
	float sink = 0.f;
	auto start = std::chrono::steady_clock::now();
	for (long i = 0; i < 48000L * 10; i++) {
		g.step(sine(i, 220.f, g.rate, 4.f));
		sink += g.o.left;
	}
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (lines stuck, the clock a fifth down, six bits, LOOP and DRIFT up, at 48 kHz: %.2f%% of one core, the test's own tone included; sum %.0f)\n", 100.0 * seconds / 10.0, sink);
	check(seconds / 10.0 < 0.05, "it costs under 5% of a core");
}

int main() {
	RUN(figures);
	RUN(whole_it_passes_what_comes_in);
	RUN(each_line_alone);
	RUN(all_thirty_two_patterns);
	RUN(a_line_sticks_and_lets_go_on_its_own_edge);
	RUN(the_memory_follows_the_music);
	RUN(the_clock_falls_by_intervals);
	RUN(free);
	RUN(window);
	RUN(bits);
	RUN(tone);
	RUN(loudness_drains_the_supply);
	RUN(the_order_of_failing);
	RUN(weak_lines_and_strong);
	RUN(never_louder_broken);
	RUN(loop);
	RUN(leak);
	RUN(drift);
	RUN(a_clock);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("woh: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
