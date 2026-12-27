// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Scræf's engine (src/scraef/): one spring, and the tank of three
// with its driver, case, hand, feedback and giving-way. No Rack code. Build
// and run with `make -C test scraef`.
#include "../src/scraef/Tank.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using namespace scraef;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char text[400];
	std::snprintf(text, sizeof text, format, a, b, c, d);
	return text;
}

static uint32_t g_seed = 1;
static float dice() {
	g_seed = g_seed * 1664525u + 1013904223u;
	return (float) (g_seed >> 8) / 8388608.f - 1.f;
}

static const double PI = 3.14159265358979323846;
static const float RATE = 48000.f;
// the trips as they come: TENSION in the middle, SPREAD as it is at rest
static const double TRIPS[3] = {0.0323, 0.0403, 0.0547};

struct Bench {
	Tank t;
	Controls c;
	Input in;
	Output o;
	float rate;
	bool finite = true;
	float most = 0.f;
	long n = 0, clashes = 0;
	std::vector<float> spring[SPRINGS], left, right, motion;

	Bench(float sampleRate = RATE) : rate(sampleRate) {
		t.setRate(rate);
		c.sway = 0.f; // still, unless a test is about it
	}
	long at(double seconds) const { return (long) (seconds * rate + 0.5); }
	void step(float l = 0.f, float r = 0.f) {
		in.left = l;
		in.right = r;
		t.process(c, in, o);
		for (int k = 0; k < SPRINGS; k++) {
			in.strike[k] = 0.f;
			spring[k].push_back(o.spring[k]);
			finite = finite && std::isfinite(o.spring[k]);
			most = std::max(most, std::fabs(o.spring[k]));
		}
		left.push_back(o.left);
		right.push_back(o.right);
		motion.push_back(o.motion);
		finite = finite && std::isfinite(o.left) && std::isfinite(o.right) && std::isfinite(o.motion);
		most = std::max(most, std::max(std::fabs(o.left), std::fabs(o.right)));
		clashes += o.clash;
		n++;
	}
	void run(double seconds, const std::function<float(long)>& sound = nullptr) {
		const long count = at(seconds);
		for (long i = 0; i < count; i++) {
			const float x = sound ? sound(i) : 0.f;
			step(x, x);
		}
	}
	void strike(int k, float hard = 1.f) { in.strike[k] = hard; }
	void strikeAll(float hard = 1.f) {
		for (int k = 0; k < SPRINGS; k++)
			in.strike[k] = hard;
	}
	void forget() {
		for (int k = 0; k < SPRINGS; k++)
			spring[k].clear();
		left.clear();
		right.clear();
		motion.clear();
		n = 0;
		clashes = 0;
		most = 0.f;
	}
	double rms(const std::vector<float>& v, double from, double to) const {
		double sum = 0;
		long a = at(from), b = std::min((long) v.size(), at(to));
		for (long i = a; i < b; i++)
			sum += (double) v[(size_t) i] * v[(size_t) i];
		return b > a ? std::sqrt(sum / (b - a)) : 0.0;
	}
	double peak(const std::vector<float>& v, double from, double to) const {
		double p = 0;
		for (long i = at(from); i < std::min((long) v.size(), at(to)); i++)
			p = std::max(p, (double) std::fabs(v[(size_t) i]));
		return p;
	}
	// how much of a tone at `hz` there is in a stretch
	double amount(const std::vector<float>& v, double from, double to, double hz) const {
		double re = 0, im = 0, sum = 0;
		const long a = at(from), count = std::min((long) v.size(), at(to)) - a;
		for (long i = 0; i < count; i++) {
			const double win = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / count), ang = 2.0 * PI * hz * i / rate;
			re += win * v[(size_t) (a + i)] * std::cos(ang);
			im += win * v[(size_t) (a + i)] * std::sin(ang);
			sum += win;
		}
		return count > 0 ? 2.0 * std::sqrt(re * re + im * im) / sum : 0.0;
	}
	// the frequency of a steady tone in a stretch, by its crossings
	double pitch(const std::vector<float>& v, double from, double to) const {
		long a = at(from), b = std::min((long) v.size(), at(to));
		double first = -1, last = -1;
		long count = 0;
		for (long i = a + 1; i < b; i++)
			if (v[(size_t) (i - 1)] < 0.f && v[(size_t) i] >= 0.f) {
				const double x = (double) (i - 1) + (double) -v[(size_t) (i - 1)] / ((double) v[(size_t) i] - v[(size_t) (i - 1)]);
				if (first < 0)
					first = x;
				last = x;
				count++;
			}
		return count > 1 ? (count - 1) * rate / (last - first) : 0.0;
	}
	// when the bursts of sound in a stretch are at their loudest, in seconds
	std::vector<double> arrivals(const std::vector<float>& v, double from, double to, double window = 0.004, double apart = 0.012) const {
		std::vector<double> level, when;
		const long hop = at(0.00025), half = at(window / 2);
		for (long i = at(from); i < std::min((long) v.size(), at(to)); i += hop) {
			double sum = 0;
			for (long j = std::max(0L, i - half); j < std::min((long) v.size(), i + half); j++)
				sum += (double) v[(size_t) j] * v[(size_t) j];
			level.push_back(std::sqrt(sum / (2 * half)));
			when.push_back((double) i / rate);
		}
		double top = 0;
		for (double x : level)
			top = std::max(top, x);
		std::vector<double> found;
		const long reach = (long) (apart / 0.00025);
		for (long i = 0; i < (long) level.size(); i++) {
			if (level[(size_t) i] < 0.08 * top)
				continue;
			bool best = true;
			for (long j = std::max(0L, i - reach); j <= std::min((long) level.size() - 1, i + reach) && best; j++)
				if (level[(size_t) j] > level[(size_t) i] || (level[(size_t) j] == level[(size_t) i] && j < i))
					best = false;
			if (best)
				found.push_back(when[(size_t) i]);
		}
		return found;
	}
};

// a short burst of a tone, rounded at both ends, starting at sample 0
static std::function<float(long)> burst(double hz, double seconds, float volts = 5.f, float rate = RATE) {
	return [=](long i) {
		const double t = (double) i / rate;
		if (t >= seconds)
			return 0.f;
		return (float) (volts * (0.5 - 0.5 * std::cos(2.0 * PI * t / seconds)) * std::sin(2.0 * PI * hz * t));
	};
}
static std::function<float(long)> tone(double hz, float volts = 5.f, float rate = RATE) {
	return [=](long i) { return (float) (volts * std::sin(2.0 * PI * hz * i / rate)); };
}
static std::function<float(long)> hiss(float volts = 5.f, double seconds = 1e9, float rate = RATE) {
	return [=](long i) { return (double) i / rate < seconds ? volts * dice() : 0.f; };
}

// ------------------------------------------------------------------ the knobs

TEST(the_knobs) {
	CHECK_NEAR(tensionOctaves(0.f), 0.f, 1e-6);
	CHECK_NEAR(tensionOctaves(1.f), 1.585f, 1e-4);
	CHECK_NEAR(tensionOctaves(-1.f), -2.f, 1e-6);
	CHECK_NEAR(tensionOctaves(5.f), 1.585f, 1e-4);
	CHECK_NEAR(decaySeconds(0.f), 0.5f, 1e-5);
	CHECK_NEAR(decaySeconds(1.f), 10.f, 1e-4);
	CHECK_NEAR(decaySeconds(0.5372f), 2.5f, 0.01);
	CHECK_NEAR(driveGain(0.4f), 1.f, 1e-4);
	CHECK_NEAR(driveGain(0.f), 0.25f, 1e-5);
	CHECK_NEAR(driveGain(1.f), 8.f, 1e-4);
	CHECK_NEAR(wallVolts(0.f), 60.f, 1e-3);
	CHECK_NEAR(wallVolts(1.f), 1.5f, 1e-4);
	CHECK_NEAR(wallVolts(0.3758f), 15.f, 0.05);
	CHECK_NEAR(handSeconds(1.f), 0.03f, 1e-5);
	CHECK_NEAR(handSeconds(0.5f), 0.2f, 1e-4);
	CHECK(handSeconds(0.f) > 1.f);
	CHECK_EQ(limit(3.f), 3.f);
	CHECK_EQ(limit(-6.f), -6.f);
	CHECK(limit(100.f) <= 10.f && limit(100.f) > 9.9f);
	CHECK(limit(-100.f) >= -10.f);
	check(std::fabs(std::pow(2.0, 2.0 * TOP_BEND) - 5.0) < 0.05, "two octaves slack bring the top from 4 kHz to 800 Hz");
}

// ------------------------------------------------------------------ one spring

TEST(a_click_comes_back) {
	// a low burst and a high one into the tank, each spring heard alone
	for (int k = 0; k < SPRINGS; k++) {
		Bench lo, hi;
		lo.c.decay = hi.c.decay = 4.f;
		lo.c.damp = hi.c.damp = 0.f;
		lo.run(0.5, burst(600.0, 0.012));
		hi.run(0.5, burst(3000.0, 0.006));
		const std::vector<double> a = lo.arrivals(lo.spring[k], 0.0, 0.5), b = hi.arrivals(hi.spring[k], 0.0, 0.5);
		check(a.size() >= 4 && b.size() >= 3, f("spring %.0f: a burst comes back as a row of echoes (%.0f low, %.0f high)", k + 1, (double) a.size(), (double) b.size()));
		if (a.size() < 4 || b.size() < 3)
			continue;
		const double trip = TRIPS[k];
		// the low burst: half a trip to the pickup, then a trip between echoes, and little more
		check(std::fabs(a[0] - (0.006 + trip / 2)) < 0.003, f("spring %.0f: the low burst is first heard %.1f ms after it went in (half the trip is %.1f ms)", k + 1, 1000 * (a[0] - 0.006), 500 * trip));
		const double lowGap = a[1] - a[0], lowGap2 = a[2] - a[1];
		check(lowGap > trip && lowGap < trip + 0.006, f("spring %.0f: its echoes are %.1f ms apart (the trip is %.1f ms)", k + 1, 1000 * lowGap, 1000 * trip));
		check(std::fabs(lowGap2 - lowGap) < 0.002, f("spring %.0f: and evenly: %.1f then %.1f ms", k + 1, 1000 * lowGap, 1000 * lowGap2));
		// the high burst is later, and later again each trip: the echo is a rising chirp, more smeared each time
		const double late0 = (b[0] - 0.003) - (a[0] - 0.006), highGap = b[1] - b[0];
		check(late0 > 0.004 && late0 < 0.014, f("spring %.0f: 3 kHz reaches the pickup %.1f ms after 600 Hz", k + 1, 1000 * late0));
		check(highGap - lowGap > 0.008 && highGap - lowGap < 0.024, f("spring %.0f: and loses %.1f ms more each trip", k + 1, 1000 * (highGap - lowGap)));
	}
}

TEST(what_a_spring_passes) {
	// under the top it rings; over it little gets through
	Bench a, b;
	a.run(1.0, tone(1500.0));
	b.run(1.0, tone(9000.0));
	const double under = a.rms(a.spring[1], 0.5, 1.0), over = b.rms(b.spring[1], 0.5, 1.0);
	check(under > 0.5, f("a 1.5 kHz tone rings in the spring (%.2f V)", under));
	check(over < 0.05 * under, f("a 9 kHz tone hardly gets through (%.3f V)", over));
	// with nothing coming in, nothing comes out
	Bench q;
	q.run(0.5);
	check(q.most == 0.f, "silence in, silence out");
}

// how long a band of the sound takes to fall 60 dB, from two stretches of it
static double ringSeconds(Bench& b, const std::vector<float>& v, double from, double window, double later, double low = 150.0, double high = 700.0) {
	double first = 0, second = 0;
	for (double hz = low; hz < high; hz += 13.0) {
		first += std::pow(b.amount(v, from, from + window, hz), 2.0);
		second += std::pow(b.amount(v, from + later, from + later + window, hz), 2.0);
	}
	first = std::sqrt(first);
	second = std::sqrt(second);
	const double fall = 20.0 * std::log10(first / std::max(second, 1e-12));
	return fall > 0 ? 60.0 * later / fall : 1e9;
}

TEST(decay_and_damp) {
	const float wants[3] = {1.f, 2.5f, 6.f};
	for (float want : wants) {
		Bench b;
		b.c.decay = want;
		b.run(want + 0.6, hiss(5.f, 0.05));
		for (int k = 0; k < SPRINGS; k++) {
			const double got = ringSeconds(b, b.spring[k], 0.2, 0.2, want * 0.6);
			check(got > 0.85 * want && got < 1.15 * want, f("DECAY at %.1f s: the bottom of spring %.0f rings for %.2f s", want, k + 1, got));
		}
	}
	// the top is slower round, so undamped it rings longer; DAMP brings it down
	double tops[3];
	const float damps[3] = {0.f, 0.5f, 1.f};
	for (int i = 0; i < 3; i++) {
		Bench b;
		b.c.damp = damps[i];
		b.run(2.2, hiss(5.f, 0.05));
		tops[i] = ringSeconds(b, b.spring[1], 0.2, 0.2, i == 2 ? 0.25 : 1.5, 2200.0, 3400.0);
	}
	check(tops[0] > 2.7 && tops[0] < 4.5, f("DAMP at nothing: with DECAY at 2.5 s the top rings for %.2f s", tops[0]));
	check(tops[1] > 1.2 && tops[1] < 2.5, f("in the middle, for %.2f s", tops[1]));
	check(tops[2] < 0.8, f("and right up, for %.2f s", tops[2]));
	// DAMP takes the top first
	double ratio[2];
	for (int i = 0; i < 2; i++) {
		Bench b;
		b.c.decay = 4.f;
		b.c.damp = i ? 1.f : 0.f;
		b.run(1.0, hiss(5.f, 0.05));
		ratio[i] = b.amount(b.spring[1], 0.5, 1.0, 2600.0) + b.amount(b.spring[1], 0.5, 1.0, 2950.0) + b.amount(b.spring[1], 0.5, 1.0, 3300.0);
		ratio[i] /= b.amount(b.spring[1], 0.5, 1.0, 310.0) + b.amount(b.spring[1], 0.5, 1.0, 420.0) + b.amount(b.spring[1], 0.5, 1.0, 530.0) + 1e-9;
	}
	check(ratio[1] < 0.2 * ratio[0], f("DAMP right up leaves far less top in the tail than right down (%.4f against %.4f of the bottom)", ratio[1], ratio[0]));
}

// ------------------------------------------------------------------ tension

TEST(tension) {
	Bench b;
	b.run(0.3);
	for (int k = 0; k < SPRINGS; k++)
		check(std::fabs(b.t.tripSeconds(k) - TRIPS[k]) < 0.0003, f("as it comes, spring %.0f's trip is %.1f ms", k + 1, 1000 * b.t.tripSeconds(k)));
	check(std::fabs(b.t.top(1) - 4000.f) < 20.f, f("and it passes sound up to %.0f Hz", b.t.top(1)));
	b.c.tension = tensionOctaves(1.f);
	b.run(0.5);
	check(std::fabs(b.t.tripSeconds(1) - TRIPS[1] / 3) < 0.0003, f("TENSION right up: a third of the trip (%.1f ms)", 1000 * b.t.tripSeconds(1)));
	check(b.t.top(1) > 12000.f, f("and the top is up at %.0f Hz", b.t.top(1)));
	b.c.tension = tensionOctaves(-1.f);
	b.run(1.5);
	check(std::fabs(b.t.tripSeconds(1) - TRIPS[1] * 4) < 0.001, f("right down: four times the trip (%.1f ms)", 1000 * b.t.tripSeconds(1)));
	check(std::fabs(b.t.top(1) - 800.f) < 20.f, f("and the top is down at %.0f Hz", b.t.top(1)));
	b.c.tension = 0.f;
	b.c.bend = 1.f;
	b.run(1.5);
	check(std::fabs(b.t.tripSeconds(1) - TRIPS[1] / 2) < 0.0003, f("a volt at its jack halves the trip (%.1f ms)", 1000 * b.t.tripSeconds(1)));
	b.c.bend = 10.f;
	b.run(1.0);
	check(std::fabs(b.t.tripSeconds(1) - TRIPS[1] / 8) < 0.0003, f("and it goes no tighter than three octaves (%.2f ms)", 1000 * b.t.tripSeconds(1)));
	b.c.bend = -10.f;
	b.run(2.0);
	check(std::fabs(b.t.tripSeconds(1) - TRIPS[1] * 4) < 0.001, "nor slacker than the knob's slack end");

	// the echoes really are that far apart
	Bench tight;
	tight.c.tension = 1.f;
	tight.c.decay = 4.f;
	tight.run(0.3);
	tight.forget();
	tight.run(0.3, burst(900.0, 0.006));
	const std::vector<double> a = tight.arrivals(tight.spring[1], 0.0, 0.3, 0.003, 0.007);
	check(a.size() >= 3 && a[1] - a[0] > TRIPS[1] / 2 && a[1] - a[0] < TRIPS[1] / 2 + 0.004, f("an octave tighter, a burst's echoes are %.1f ms apart", a.size() >= 2 ? 1000 * (a[1] - a[0]) : 0.0));

	// a change slides, and bends what is ringing
	Bench s;
	s.c.decay = 8.f;
	s.run(1.0, tone(1000.0));
	const double before = s.pitch(s.spring[1], 0.7, 1.0);
	s.c.tension = 1.f;
	double last = s.t.tripSeconds(1), jump = 0;
	for (long i = 0; i < s.at(0.03); i++) {
		s.step();
		jump = std::max(jump, std::fabs((double) s.t.tripSeconds(1) - last));
		last = s.t.tripSeconds(1);
	}
	const double during = s.pitch(s.spring[1], 1.004, 1.02);
	check(std::fabs(before - 1000.0) < 2.0, f("a 1 kHz tone rings at %.1f Hz", before));
	check(jump * RATE < 3.1, f("tightened, the length slides: never more than %.2f samples in a sample", jump * RATE));
	check(during > 1150.0, f("and what is ringing is bent up as it does (%.0f Hz)", during));
	s.run(0.5);
	s.c.tension = -1.f;
	s.run(0.004);
	const long from = s.n;
	s.run(0.03);
	const double down = s.pitch(s.spring[1], (double) from / RATE, (double) from / RATE + 0.03);
	check(down > 0 && down < 900.0, f("slackened, it is bent down (%.0f Hz)", down));
}

TEST(give) {
	Bench b;
	b.c.give = 1.f;
	b.c.recover = 0.f;
	b.run(1.5, hiss(5.f));
	// (not quite all: a slack spring passes less of the noise, so moves less, so gives a little back)
	check(b.o.droop > 0.8f, f("GIVE right up and a loud sound: the springs give most of the way (%.2f)", b.o.droop));
	check(b.t.octavesNow(1) < -1.6f, f("which is nearly two octaves slack (%.2f)", b.t.octavesNow(1)));
	check(b.t.top(1) < 1100.f, f("and dark (%.0f Hz)", b.t.top(1)));
	b.run(3.0);
	check(b.o.droop < 0.02f && std::fabs(b.t.octavesNow(1)) < 0.05f, f("left alone they come back (%.3f, %.2f octaves)", b.o.droop, b.t.octavesNow(1)));
	Bench none;
	none.run(1.5, hiss(5.f));
	check(none.o.droop == 0.f && std::fabs(none.t.octavesNow(1)) < 1e-4f, "GIVE at nothing: they do not give");
	// with TENSION already slack, GIVE takes it no further than the slack end
	Bench low;
	low.c.give = 1.f;
	low.c.tension = -1.5f;
	low.run(2.5, hiss(5.f));
	check(std::fabs(low.t.octavesNow(1) + 2.f) < 0.05f, f("already slack, they stop at the slack end (%.2f octaves)", low.t.octavesNow(1)));
	// a hard strike falls as it rings and climbs back
	Bench hit;
	hit.c.give = 1.f;
	hit.c.wall = WALL_FAR;
	hit.c.decay = 4.f;
	hit.strikeAll(1.f);
	hit.run(0.4);
	const float sunk = hit.t.octavesNow(1);
	hit.run(8.0);
	check(sunk < -0.5f && std::fabs(hit.t.octavesNow(1)) < 0.1f, f("a hard strike sinks (%.2f octaves) and comes back (%.2f)", sunk, hit.t.octavesNow(1)));
}

// ------------------------------------------------------------------ strikes

TEST(strike) {
	Bench b;
	b.c.wall = WALL_FAR;
	b.run(0.05);
	check(b.most == 0.f, "nothing before the blow");
	b.strikeAll(0.5f);
	b.run(1.0);
	for (int k = 0; k < SPRINGS; k++)
		check(b.peak(b.spring[k], 0.05, 0.2) > 1.f && b.rms(b.spring[k], 0.5, 0.7) > 0.02, f("struck, spring %.0f rings with nothing coming in (peak %.2f V)", k + 1, b.peak(b.spring[k], 0.05, 0.2)));
	check(b.peak(b.left, 0.05, 0.3) > 1.f && b.clashes == 0, "it is at OUT, and at half strength it does not reach a far wall");
	// one spring alone
	for (int k = 0; k < SPRINGS; k++) {
		Bench one;
		one.strike(k, 0.5f);
		one.run(0.5);
		bool only = one.peak(one.spring[k], 0.0, 0.5) > 1.0;
		for (int j = 0; j < SPRINGS; j++)
			if (j != k)
				only = only && one.peak(one.spring[j], 0.0, 0.5) == 0.0;
		check(only, f("a blow on spring %.0f moves that spring and no other", k + 1));
	}
	// harder is louder, and brighter
	Bench soft, hard;
	soft.c.wall = hard.c.wall = WALL_FAR;
	soft.strike(1, 0.2f);
	hard.strike(1, 0.4f);
	soft.run(0.5);
	hard.run(0.5);
	const double ratio = hard.rms(hard.spring[1], 0.0, 0.3) / soft.rms(soft.spring[1], 0.0, 0.3);
	check(ratio > 1.7 && ratio < 2.8, f("twice as hard is about twice as loud (%.2f times)", ratio));
	auto band = [](Bench& x, double from, double to) {
		double sum = 0;
		for (double hz = from; hz < to; hz += 37.0)
			sum += x.amount(x.spring[1], 0.0, 0.3, hz);
		return sum;
	};
	const double bright = (band(hard, 1200.0, 2000.0) / band(hard, 150.0, 500.0)) / (band(soft, 1200.0, 2000.0) / band(soft, 150.0, 500.0));
	check(bright > 1.02, f("and a little brighter (%.2f times the top for its bottom)", bright));
	// a full blow reaches the case where it is at rest
	Bench full;
	full.strikeAll(1.f);
	full.run(0.5);
	check(full.clashes > 0, f("a full blow sends the springs into the case (%.0f clashes)", (double) full.clashes));
	check(full.most <= 10.f, "and nothing is over 10 V");
	Bench half;
	half.strikeAll(0.5f);
	half.run(0.5);
	check(half.clashes == 0, "half a blow does not");
	// where it lands
	Bench end, mid;
	end.c.wall = mid.c.wall = WALL_FAR;
	mid.c.where = 1.f;
	end.strike(1, 0.5f);
	mid.strike(1, 0.5f);
	end.run(0.5);
	mid.run(0.5);
	const double loud = mid.rms(mid.spring[1], 0.0, 0.4) / end.rms(end.spring[1], 0.0, 0.4);
	check(loud > 0.6 && loud < 1.5, f("a blow in the middle is about as loud as one at the end (%.2f times)", loud));
	double differ = 0, size = 0;
	for (size_t i = 0; i < end.spring[1].size(); i++) {
		differ += std::fabs(end.spring[1][i] - mid.spring[1][i]);
		size += std::fabs(end.spring[1][i]);
	}
	check(differ > 0.5 * size, "and is not the same sound");
	const std::vector<double> e = end.arrivals(end.spring[1], 0.0, 0.06, 0.002, 0.006), m = mid.arrivals(mid.spring[1], 0.0, 0.06, 0.002, 0.006);
	check(m.size() > e.size(), f("it is heard twice for each trip, once from each way (%.0f arrivals against %.0f)", (double) m.size(), (double) e.size()));
	// a blow and a sound together
	Bench both;
	both.c.wall = WALL_FAR;
	both.strike(0, 0.3f);
	both.run(0.3, tone(700.0, 2.f));
	check(both.amount(both.spring[0], 0.1, 0.3, 700.0) > 0.2 && both.peak(both.spring[0], 0.0, 0.05) > 1.0, "a blow and a sound coming in are both in the spring");
}

// ------------------------------------------------------------------ the case

TEST(the_case) {
	Bench far;
	far.c.wall = WALL_FAR;
	far.run(1.0, hiss(5.f));
	check(far.clashes == 0, "CASE far: loud noise never reaches the wall");
	Bench rest;
	rest.run(1.0, [](long i) { return burst(180.0, 0.08)(i % 12000); });
	check(rest.clashes == 0, f("CASE as it comes: a drum at 5 V does not reach it (it gets %.0f%% of the way)", 100.0 * std::max(rest.t.reach(0), std::max(rest.t.reach(1), rest.t.reach(2)))));
	Bench near;
	near.c.wall = WALL_NEAR;
	near.run(1.0, [](long i) { return burst(180.0, 0.08)(i % 12000); });
	check(near.clashes >= 4, f("CASE near: it does, again and again (%.0f clashes)", (double) near.clashes));
	check(near.finite && near.most <= 10.f, "and everything stays bounded");
	// the clatter: the wall puts in what was not there
	Bench clean, rattle;
	clean.c.wall = WALL_FAR;
	rattle.c.wall = WALL_NEAR;
	clean.run(0.5, tone(200.0, 5.f));
	rattle.run(0.5, tone(200.0, 5.f));
	double over[2] = {0, 0};
	for (int k = 0; k < SPRINGS; k++) {
		double c = 0, r = 0;
		for (int h = 2; h <= 12; h++) {
			c += clean.amount(clean.spring[k], 0.2, 0.5, 200.0 * h) / clean.amount(clean.spring[k], 0.2, 0.5, 200.0);
			r += rattle.amount(rattle.spring[k], 0.2, 0.5, 200.0 * h) / rattle.amount(rattle.spring[k], 0.2, 0.5, 200.0);
		}
		over[0] = std::max(over[0], c);
		over[1] = std::max(over[1], r);
	}
	check(rattle.clashes > 0 && over[1] > 5.0 * over[0], f("a tone that meets the wall comes back with a clatter of overtones (%.2f of them for the tone, against %.3f)", over[1], over[0]));
	// DRIVE pushes it there
	Bench driven;
	driven.c.drive = 8.f;
	driven.run(1.0, hiss(5.f));
	check(driven.clashes > 0 && driven.most <= 10.f, "DRIVE right up sends a 5 V sound into the wall as it comes");
	// slack springs reach it sooner
	Bench slack;
	slack.c.tension = -2.f;
	slack.run(1.0);
	check(std::fabs(slack.t.wallNow - 7.5f) < 0.2f, f("two octaves slack, the wall is half as far (%.1f V)", slack.t.wallNow));
	// one clash is one trigger, not a run of them
	Bench once;
	once.strike(1, 1.f);
	long firsts = 0, run = 0, longest = 0;
	for (long i = 0; i < once.at(0.5); i++) {
		once.step();
		if (once.o.clash) {
			firsts++;
			run++;
			longest = std::max(longest, run);
		}
		else
			run = 0;
	}
	check(firsts >= 1 && firsts < 40 && longest == 1, f("a blow's clashes are told one at a time (%.0f of them)", (double) firsts));
}

// ------------------------------------------------------------------ the hand

TEST(the_hand) {
	Bench b;
	b.c.wall = WALL_FAR;
	b.c.decay = 6.f;
	b.strikeAll(0.5f);
	b.run(0.3);
	const double ringing = b.rms(b.left, 0.25, 0.3);
	b.c.handOn = true;
	b.run(0.3);
	const double soon = b.rms(b.left, 0.345, 0.36), gone = b.rms(b.left, 0.4, 0.5);
	check(ringing > 0.3, f("a struck tank is ringing (%.2f V)", ringing));
	check(soon < 0.03 * ringing, f("50 ms after the hand is laid on, it is %.0f dB down", 20 * std::log10(soon / ringing)));
	check(gone < 0.0005 * ringing, f("and then gone (%.0f dB)", 20 * std::log10(std::max(gone, 1e-12) / ringing)));
	// a blow under the hand is a thud
	b.strikeAll(0.5f);
	b.run(0.3);
	const double thud = b.peak(b.left, 0.6, 0.9), after = b.rms(b.left, 0.8, 0.9);
	check(thud > 0.0 && thud < 0.2 * b.peak(b.left, 0.0, 0.3), f("a blow under the hand is a thud (%.3f V against %.2f V)", thud, b.peak(b.left, 0.0, 0.3)));
	check(after < 0.001, "with no ring after it");
	// lifted, what was taken does not come back, and the springs are free again
	b.c.handOn = false;
	b.run(0.3);
	check(b.rms(b.left, 0.95, 1.2) < 0.001, "the hand lifted: what it took stays taken");
	b.strikeAll(0.5f);
	b.run(0.3);
	const double again = b.rms(b.left, 1.45, 1.5);
	check(again > 0.6 * ringing && again < 1.6 * ringing, f("and a new blow rings as the first did (%.2f V)", again));
	// lightly
	Bench light;
	light.c.wall = WALL_FAR;
	light.c.decay = 6.f;
	light.c.hand = 0.5f;
	light.strikeAll(0.5f);
	light.run(0.3);
	light.c.handOn = true;
	light.run(0.4);
	const double l0 = light.rms(light.left, 0.25, 0.3), l1 = light.rms(light.left, 0.38, 0.42);
	const double fall = 20 * std::log10(l1 / l0);
	check(fall < -20.0 && fall > -45.0, f("HAND at the middle: 100 ms on, it is %.0f dB down (30 dB is the mark)", fall));
	// barely
	Bench barely;
	barely.c.wall = WALL_FAR;
	barely.c.decay = 6.f;
	barely.c.hand = 0.f;
	barely.strikeAll(0.5f);
	barely.run(0.3);
	barely.c.handOn = true;
	barely.run(0.3);
	check(barely.rms(barely.left, 0.5, 0.6) > 0.1 * barely.rms(barely.left, 0.25, 0.3), "HAND at nothing: the hand hardly touches them");
	// a sound through a damped tank
	Bench through;
	through.c.handOn = true;
	through.run(0.5, tone(500.0));
	Bench open;
	open.run(0.5, tone(500.0));
	check(through.rms(through.left, 0.3, 0.5) < 0.05 * open.rms(open.left, 0.3, 0.5), "a sound put through a held tank hardly comes out");
}

// ------------------------------------------------------------------ feedback

TEST(feed) {
	Bench none, some, full;
	some.c.feed = 0.4f;
	full.c.feed = 1.f;
	Bench* all[3] = {&none, &some, &full};
	for (Bench* b : all) {
		b->strikeAll(0.3f);
		b->run(6.0);
	}
	const double n = none.rms(none.left, 2.0, 2.5), s = some.rms(some.left, 2.0, 2.5), fl = full.rms(full.left, 5.0, 6.0);
	check(s > 2.0 * n, f("a little FEED lengthens the tail: %.4f V at two seconds against %.4f V", s, n));
	check(!some.t.holdsItselfUp() && some.rms(some.left, 5.5, 6.0) < 0.3 * s, "and it still dies");
	check(full.t.holdsItselfUp() && fl > 0.5, f("FEED right up: the tank holds itself up (%.2f V after five seconds)", fl));
	check(full.finite && full.most <= 10.f, f("and is held under 10 V (%.2f V)", full.most));
	// TENSION plays the howl, and HAND stops it
	const double was = full.pitch(full.spring[1], 5.5, 6.0);
	full.c.tension = 1.f;
	full.run(2.0);
	const double now = full.pitch(full.spring[1], 7.5, 8.0);
	check(was > 20.0 && now > 1.3 * was, f("tightened, the howl rises (%.0f Hz to %.0f Hz)", was, now));
	full.c.handOn = true;
	full.run(1.0);
	check(full.rms(full.left, 8.7, 9.0) < 0.01, "and a hand on the springs stops it");
	// it starts from nothing but a sound
	Bench from;
	from.c.feed = 1.f;
	from.c.decay = 6.f;
	from.run(6.0, hiss(0.5f, 0.1));
	check(from.rms(from.left, 5.0, 6.0) > 0.5, "a short quiet sound is enough to start it");
}

// ------------------------------------------------------------------ the rest

TEST(the_rest) {
	// SPRINGS
	Bench one;
	one.c.springs = 1;
	one.run(0.1);
	one.forget();
	one.run(0.5, hiss(5.f, 0.05));
	check(one.peak(one.spring[0], 0.0, 0.5) > 0.5 && one.peak(one.spring[1], 0.0, 0.5) == 0.0 && one.peak(one.spring[2], 0.0, 0.5) == 0.0, "SPRINGS at one: only the first is in the tank");
	bool middle = true;
	for (size_t i = 0; i < one.left.size(); i++)
		middle = middle && one.left[i] == one.right[i];
	check(middle, "and it is in the middle");
	Bench two;
	two.c.springs = 2;
	two.run(0.1);
	two.forget();
	two.strike(0, 0.3f);
	two.strike(1, 0.3f);
	two.strike(2, 0.3f);
	two.run(0.3);
	check(two.peak(two.spring[1], 0.0, 0.3) > 0.5 && two.peak(two.spring[2], 0.0, 0.3) == 0.0, "at two: the first two, and a blow on the third does nothing");
	// one taken out while it rings fades, and comes back empty
	Bench out;
	out.strikeAll(0.4f);
	out.run(0.2);
	out.c.springs = 2;
	out.run(0.1);
	check(out.peak(out.spring[2], 0.25, 0.3) == 0.0, "a spring taken out of the tank is silent within 20 ms");
	out.c.springs = 3;
	out.run(0.2);
	check(out.peak(out.spring[2], 0.3, 0.5) == 0.0, "and put back, it is empty");

	// SPREAD
	Bench same;
	same.c.spread = 0.f;
	same.run(0.3);
	check(std::fabs(same.t.tripSeconds(0) - same.t.tripSeconds(2)) < 1e-5 && std::fabs(same.t.tripSeconds(1) - TRIP) < 1e-4, f("SPREAD at nothing: all three are %.1f ms", 1000 * same.t.tripSeconds(1)));
	Bench wide;
	wide.c.spread = 1.f;
	wide.run(0.5);
	check(std::fabs(wide.t.tripSeconds(2) / wide.t.tripSeconds(0) - 3.f) < 0.02f, f("at full the longest is three times the shortest (%.1f and %.1f ms)", 1000 * wide.t.tripSeconds(0), 1000 * wide.t.tripSeconds(2)));

	// SWAY
	Bench still;
	still.c.decay = 6.f;
	still.run(3.0, tone(1000.0));
	const double p0 = still.pitch(still.spring[1], 1.0, 2.0), p1 = still.pitch(still.spring[1], 2.0, 3.0);
	check(std::fabs(p0 - 1000.0) < 0.05 && std::fabs(p1 - 1000.0) < 0.05, f("SWAY at nothing: a tone stays where it is (%.3f Hz)", p0));
	Bench sway;
	sway.c.decay = 6.f;
	sway.c.sway = 1.f;
	sway.c.tension = -2.f;
	sway.run(1.0);
	double least = 1e9, most = 0;
	sway.forget();
	sway.run(6.5, tone(300.0));
	for (double t = 1.0; t < 6.0; t += 0.25) {
		const double p = sway.pitch(sway.spring[1], t, t + 0.25);
		least = std::min(least, p);
		most = std::max(most, p);
	}
	check(most - least > 3.0 && most < 340.0 && least > 265.0, f("SWAY right up on slack springs: a 300 Hz tone wanders between %.1f and %.1f Hz", least, most));

	// WIDTH
	for (int k = 0; k < SPRINGS; k++) {
		Bench w;
		w.strike(k, 0.3f);
		w.run(0.3);
		const double l = w.peak(w.left, 0.0, 0.3), r = w.peak(w.right, 0.0, 0.3);
		if (k == 0)
			check(l > 0.3 && r == 0.0, "WIDTH at full: the first spring is on the left only");
		if (k == 1)
			check(l > 0.3 && std::fabs(l - r) < 1e-6, "the second is in the middle");
		if (k == 2)
			check(r > 0.3 && l == 0.0, "the third is on the right only");
	}
	Bench narrow;
	narrow.c.width = 0.f;
	narrow.strike(0, 0.3f);
	narrow.run(0.3);
	bool mid = true;
	for (size_t i = 0; i < narrow.left.size(); i++)
		mid = mid && narrow.left[i] == narrow.right[i];
	check(mid && narrow.peak(narrow.left, 0.0, 0.3) > 0.3, "WIDTH at nothing: all in the middle");

	// MIX
	Bench dry;
	dry.c.mix = 0.f;
	bool same2 = true;
	for (long i = 0; i < dry.at(0.3); i++) {
		const float l = 3.f * dice(), r = 3.f * dice();
		dry.step(l, r);
		same2 = same2 && dry.o.left == l && dry.o.right == r;
	}
	check(same2, "MIX at nothing: the sound as it came in, each side its own");
	Bench wet;
	wet.run(0.3, tone(500.0));
	check(wet.peak(wet.left, 0.0, 0.01) == 0.0 && wet.rms(wet.left, 0.1, 0.3) > 0.3, "MIX at full: none of the sound itself, only the tank, which is heard half a trip later");
	Bench halfway;
	halfway.c.mix = 0.5f;
	halfway.run(0.01, tone(500.0));
	check(halfway.peak(halfway.left, 0.0, 0.01) > 4.9, "in the middle the sound is whole");

	// MOTION
	Bench m;
	m.c.wall = WALL_FAR;
	m.c.decay = 1.f;
	m.strikeAll(0.4f);
	m.run(4.0);
	check(m.peak(m.motion, 0.0, 0.2) > 1.f && m.motion[(size_t) m.at(0.5)] > m.motion[(size_t) m.at(1.5)] && m.motion.back() < 0.01f, f("MOTION rises with a blow (%.1f V) and falls with the tail", m.peak(m.motion, 0.0, 0.2)));
	bool within = true;
	for (float v : m.motion)
		within = within && v >= 0.f && v <= 10.f;
	check(within, "and is from 0 to 10 V");

	// the driver gives way gently
	double level[3];
	const float drives[3] = {0.5f, 1.f, 8.f};
	for (int i = 0; i < 3; i++) {
		Bench d;
		d.c.wall = WALL_FAR;
		d.c.drive = drives[i];
		g_seed = 7;
		d.run(1.5, hiss(5.f));
		level[i] = d.rms(d.spring[1], 0.5, 1.5);
	}
	check(level[1] / level[0] > 1.85 && level[1] / level[0] < 2.01, f("as it comes, 5 V goes in nearly clean: twice the drive from half is %.2f times as loud", level[1] / level[0]));
	check(level[2] / level[1] > 1.5 && level[2] / level[1] < 5.0, f("DRIVE right up, the driver gives way: eight times the drive is %.1f times as loud", level[2] / level[1]));
}

TEST(other_rates) {
	const float rates[3] = {44100.f, 96000.f, 192000.f};
	for (float rate : rates) {
		Bench b(rate);
		b.c.decay = 2.5f;
		b.run(0.2);
		check(std::fabs(b.t.tripSeconds(1) - TRIPS[1]) < 0.0003 && std::fabs(b.t.top(1) - 4000.f) < 20.f, f("at %.0f Hz the trip and the top are the same (%.1f ms, %.0f Hz)", rate, 1000 * b.t.tripSeconds(1), b.t.top(1)));
		b.forget();
		b.run(0.4, burst(600.0, 0.012, 5.f, rate));
		const std::vector<double> a = b.arrivals(b.spring[1], 0.0, 0.4);
		check(a.size() >= 3 && a[1] - a[0] > TRIPS[1] && a[1] - a[0] < TRIPS[1] + 0.006, f("at %.0f Hz a burst's echoes are %.1f ms apart", rate, a.size() >= 2 ? 1000 * (a[1] - a[0]) : 0.0));
		Bench d(rate);
		d.run(2.2, hiss(5.f, 0.05, rate));
		const double got = ringSeconds(d, d.spring[1], 0.2, 0.2, 1.5);
		check(got > 0.85 * 2.5 && got < 1.15 * 2.5, f("at %.0f Hz it rings for %.2f s", rate, got));
		Bench h(rate);
		h.c.wall = WALL_FAR;
		h.strikeAll(0.5f);
		h.run(0.3);
		const double ringing = h.rms(h.left, 0.25, 0.3);
		h.c.handOn = true;
		h.run(0.2);
		check(h.rms(h.left, 0.4, 0.5) < 0.001 * ringing, f("at %.0f Hz the hand stops it", rate));
	}
}

TEST(nothing_goes_wrong) {
	const float rates[4] = {44100.f, 48000.f, 96000.f, 192000.f};
	for (float rate : rates) {
		Bench b(rate);
		for (long i = 0; i < b.at(3.0); i++) {
			if (i % 1777 == 0) {
				b.c.tension = 3.f * dice();
				b.c.bend = 6.f * dice();
				b.c.give = std::fabs(dice());
				b.c.recover = std::fabs(dice());
				b.c.decay = decaySeconds(std::fabs(dice()));
				b.c.damp = std::fabs(dice());
				b.c.drive = driveGain(std::fabs(dice()));
				b.c.wall = wallVolts(std::fabs(dice()));
				b.c.feed = std::fabs(dice());
				b.c.where = std::fabs(dice());
				b.c.hand = std::fabs(dice());
				b.c.handOn = dice() > 0.6f;
				b.c.springs = 1 + (int) (2.99f * std::fabs(dice()));
				b.c.spread = std::fabs(dice());
				b.c.sway = std::fabs(dice());
				b.c.width = std::fabs(dice());
				b.c.mix = std::fabs(dice());
			}
			if (i % 911 == 0)
				b.strikeAll(std::fabs(dice()));
			b.step(10.f * dice(), 10.f * dice());
		}
		check(b.finite && b.most <= 10.f, f("at %.0f Hz, every control thrown about and 10 V of noise: every output a number, none over 10 V (%.2f V)", rate, b.most));
		// things that are not numbers
		const float bad[4] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 1e30f};
		for (long i = 0; i < b.at(0.5); i++) {
			const float x = bad[i % 4];
			if (i % 500 == 0) {
				b.c.tension = bad[(i / 500) % 4];
				b.c.bend = bad[(i / 500 + 1) % 4];
				b.c.decay = bad[(i / 500 + 2) % 4];
				b.c.wall = bad[(i / 500 + 3) % 4];
				b.c.drive = bad[(i / 500) % 4];
				b.c.feed = bad[(i / 500 + 1) % 4];
				b.c.hand = bad[(i / 500 + 2) % 4];
				b.c.spread = bad[(i / 500 + 3) % 4];
				b.c.sway = bad[(i / 500) % 4];
				b.c.give = bad[(i / 500 + 1) % 4];
				b.c.recover = bad[(i / 500 + 2) % 4];
				b.c.damp = bad[(i / 500 + 3) % 4];
				b.c.where = bad[(i / 500) % 4];
				b.c.width = bad[(i / 500 + 1) % 4];
				b.c.mix = bad[(i / 500 + 2) % 4];
				b.in.strike[i / 500 % 3] = bad[(i / 500 + 3) % 4];
			}
			b.step(x, x);
		}
		check(b.finite && b.most <= 10.f, f("at %.0f Hz, things that are not numbers at every way in: still numbers out", rate));
		b.c = Controls();
		b.t.reset();
		b.forget();
		b.run(0.3);
		check(b.finite && b.most == 0.f, f("at %.0f Hz, after a reset it is silent", rate));
	}
}

TEST(cost) {
	struct Case {
		const char* what;
		float rate;
		int kind;
	};
	const Case cases[5] = {{"as it comes", 48000.f, 0}, {"TENSION moving, SWAY up", 48000.f, 1}, {"a hand on, FEED up", 48000.f, 2}, {"as it comes", 96000.f, 0}, {"TENSION moving, SWAY up", 192000.f, 1}};
	for (const Case& cs : cases) {
		Tank t;
		t.setRate(cs.rate);
		Controls c;
		Input in;
		Output o;
		if (cs.kind == 2) {
			c.handOn = true;
			c.feed = 0.8f;
		}
		const long count = (long) (cs.rate * 4);
		double worst = 0;
		const auto start = std::chrono::steady_clock::now();
		auto mark = start;
		for (long i = 0; i < count; i++) {
			if (cs.kind == 1) {
				c.sway = 1.f;
				c.tension = (float) std::sin(2.0 * PI * 3.0 * i / cs.rate);
			}
			in.left = in.right = 5.f * dice();
			t.process(c, in, o);
			if (i % 64 == 63) {
				const auto now = std::chrono::steady_clock::now();
				worst = std::max(worst, std::chrono::duration<double, std::micro>(now - mark).count());
				mark = now;
			}
		}
		const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / count;
		std::printf("  cost, %s at %.0f Hz: %.0f ns a sample (%.2f%% of a core), longest 64 samples %.0f us of %.0f\n", cs.what, cs.rate, ns, ns * cs.rate / 1e7, worst, 64e6 / cs.rate);
		check(ns * cs.rate / 1e7 < 25.0, "it costs less than a quarter of a core");
	}
}

int main() {
	RUN(the_knobs);
	RUN(a_click_comes_back);
	RUN(what_a_spring_passes);
	RUN(decay_and_damp);
	RUN(tension);
	RUN(give);
	RUN(strike);
	RUN(the_case);
	RUN(the_hand);
	RUN(feed);
	RUN(the_rest);
	RUN(other_rates);
	RUN(nothing_goes_wrong);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
