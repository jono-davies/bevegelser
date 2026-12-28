// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wrixl's filters, checked by numbers: that untied they are twelve plain
// filters, that tied by a springy bridge a ring goes to and fro at TIE's rate,
// that tied by a lossy one it dies at two rates, that nothing can gain, and
// that CLIMB hands a hard ring up to the note at twice its pitch.
#include "../src/wrixl/Bank.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace wrixl;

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
static float tieKnob(double rate) { return (float) (0.03 + 0.97 * std::log(rate / 0.05) / std::log(600.0)); }
static float ringKnob(double seconds) { return (float) (std::log(seconds / 0.005) / std::log(12000.0)); }
static float nearKnob(double cents) { return (float) std::sqrt(cents / 100.0); }

struct Rig {
	Bank b;
	Controls c;
	Input in;
	Output o;
	double rate;
	long n = 0;
	explicit Rig(double r = 48000.0) : rate(r) { b.setRate(r); }
	void step() {
		b.process(c, in, o);
		for (int k = 0; k < NOTES; k++)
			in.strike[k] = 0.f;
		n++;
	}
	void run(double seconds) {
		const long samples = (long) std::floor(seconds * rate + 0.5);
		for (long i = 0; i < samples; i++)
			step();
	}
	void strike(int note, float hard = 1.f) {
		in.strike[note] = hard;
		step();
	}
	void strikeAll(float hard = 1.f) {
		for (int k = 0; k < NOTES; k++)
			in.strike[k] = hard;
		step();
	}
	// the pitch a filter is turning at, from how far its arrow turns over a stretch
	double turning(int i, double seconds = 0.5) {
		double turned = 0.0;
		const long samples = (long) (seconds * rate);
		double pr = b.re(i), pi = b.im(i);
		for (long k = 0; k < samples; k++) {
			step();
			const double r = b.re(i), m = b.im(i);
			turned += std::atan2(m * pr - r * pi, r * pr + m * pi);
			pr = r;
			pi = m;
		}
		return turned / (2.0 * PI * (double) samples / rate);
	}
	double share(int i) const { return b.length(i) * b.length(i) / std::max(1e-300, b.ringing()); }
};

static double cents(double a, double b) { return 1200.0 * std::log2(a / b); }

// How often a wavering figure swings: its rises through its own middle, counted.
static double swings(const std::vector<double>& v, double perSecond) {
	double lo = v[0], hi = v[0];
	for (double x : v) {
		lo = std::min(lo, x);
		hi = std::max(hi, x);
	}
	const double mid = 0.5 * (lo + hi), band = 0.15 * (hi - lo);
	bool below = v[0] < mid;
	int ups = 0;
	long first = -1, last = -1;
	for (size_t i = 0; i < v.size(); i++) {
		if (below && v[i] > mid + band) {
			below = false;
			ups++;
			if (first < 0)
				first = (long) i;
			last = (long) i;
		}
		else if (!below && v[i] < mid - band)
			below = true;
	}
	return ups < 2 ? 0.0 : (double) (ups - 1) * perSecond / (double) (last - first);
}

// With no tie they are twelve separate filters.
TEST(untied) {
	const double rates[2] = {44100.0, 96000.0};
	for (double rate : rates)
		for (int set = 0; set < SETS; set++) {
			Rig r(rate);
			r.c.tie = 0.f;
			r.c.set = set;
			r.c.feed = 1.f;
			r.c.near = nearKnob(10.0);
			r.c.ring = ringKnob(4.0);
			r.strikeAll();
			bool ok = true;
			double worst = 0.0;
			for (int i = 0; i < FILTERS; i++) {
				const double want = 130.8127827 * std::pow(2.0, setInterval(set, i / 2) + (i % 2 ? 10.0 / 1200.0 : 0.0));
				Rig q(rate);
				q.c = r.c;
				q.strikeAll();
				const double got = q.turning(i, 0.2);
				worst = std::max(worst, std::fabs(cents(got, want)));
				ok = ok && std::fabs(cents(got, want)) < 0.05 && std::fabs(cents(q.b.pitch(i), want)) < 1e-6;
			}
			check(ok, f("%s at %.0f Hz: each of the twelve at its pitch (%.3f cents out at worst)", setName(set), rate, worst));
		}
	{
		Rig r;
		r.c.tie = 0.f;
		r.c.feed = 1.f;
		r.c.ring = ringKnob(4.0);
		r.strikeAll();
		const double before = r.b.length(3);
		r.run(2.0);
		const double fell = 20.0 * std::log10(before / r.b.length(3));
		check(std::fabs(fell - 30.0) < 0.05, f("RING at 4 s: a filter alone has fallen %.2f dB in two seconds", fell));
		check(std::fabs(ringTime(0.f) - 0.005) < 1e-9 && std::fabs(ringTime(1.f) - 60.0) < 1e-6 && tieRate(0.f) == 0.0 && std::fabs(tieRate(1.f) - 30.0) < 1e-9 && std::fabs(tieRate(tieKnob(2.0)) - 2.0) < 1e-6 && std::fabs(nearCents(1.f) - 100.0) < 1e-9,
			"RING is 5 ms to a minute, TIE none and then to 30 a second, NEAR to a semitone");
	}
	{
		// SPREAD and the root
		Rig r;
		r.c.tie = 0.f;
		r.c.near = 0.f;
		r.c.spread = 0.f;
		r.c.pitch = 0.f;
		r.step();
		bool together = true;
		for (int i = 0; i < FILTERS; i++)
			together = together && std::fabs(r.b.pitch(i) - 261.6255653) < 1e-6;
		r.c.spread = 1.f;
		r.run(0.001);
		check(together && std::fabs(r.b.pitch(4) - 261.6255653 * 9.0) < 1e-5 && std::fabs(r.b.pitch(2) - 261.6255653 * 4.0) < 1e-5, "SPREAD at nothing puts all twelve on the root; at full the harmonics are twice as far (the third at nine times)");
		r.c.spread = 0.5f;
		r.c.own = 3;
		r.c.ownVolts[0] = 0.f;
		r.c.ownVolts[1] = 0.25f;
		r.c.ownVolts[2] = 7.f / 12.f;
		r.run(0.001);
		check(std::fabs(cents(r.b.pitch(2), 261.6255653) - 300.0) < 1e-4 && std::fabs(cents(r.b.pitch(6), 261.6255653) - 1200.0) < 1e-4 && std::fabs(cents(r.b.pitch(10), 261.6255653) - 1900.0) < 1e-4,
			"a cable of three notes: they are the first three, and the next three the same an octave up");
		r.c.pitch = 9.f;
		r.run(0.001);
		check(r.b.pitch(11) <= 0.45 * 48000.0 + 1e-6, "no filter is tuned past what the sample rate can hold");
	}
}

// A springy bridge: the ring goes over and comes back.
TEST(to_and_fro) {
	const float roots[3] = {-3.f, -1.f, 2.f};
	const double ties[2] = {2.0, 0.5};
	for (float root : roots)
		for (double tie : ties) {
			Rig r;
			r.c.pitch = root;
			r.c.bridge = 0.f;
			r.c.near = 0.f;
			r.c.tie = tieKnob(tie);
			r.c.ring = 1.f;
			r.strike(2);
			r.run(0.5 / tie);
			const double inB = r.share(5);
			const float sway = r.o.sway[2];
			r.run(0.5 / tie);
			const double inA = r.share(4);
			check(inB > 0.985 && inA > 0.97 && sway < -4.9f && r.o.sway[2] > 4.8f, f("root %+.0f V, TIE %.1f a second: A struck, after half its period %.1f%% of the ring is in B (SWAY %.2f V), after the whole %.1f%% is back in A", root, tie, 100.0 * inB, sway, 100.0 * inA));
		}
	{
		// however near they are tuned, the pair's two pitches are never closer than TIE's rate
		const double nears[4] = {0.0, 5.0, 20.0, 60.0};
		for (double near : nears) {
			Rig r;
			r.c.pitch = 2.f; // (high, where the other notes on the bridge are far off: see below)
			r.c.bridge = 0.f;
			r.c.tie = tieKnob(4.0);
			r.c.near = nearKnob(near);
			r.c.ring = 1.f;
			r.strike(0);
			// how often the ring comes back to A
			std::vector<double> inA;
			for (long k = 0; k < 48000 * 6; k++) {
				r.step();
				inA.push_back(r.b.length(0) * r.b.length(0) / (r.b.length(0) * r.b.length(0) + r.b.length(1) * r.b.length(1)));
			}
			const double beat = swings(inA, 48000.0);
			const double apart = r.b.pitch(1) - r.b.pitch(0);
			const double want = std::sqrt(16.0 + apart * apart);
			check(std::fabs(beat / want - 1.0) < 0.015 && beat >= 3.98, f("TIE 4 a second, NEAR %.0f cents (%.2f Hz apart untied): the pair's two pitches are %.3f Hz apart, never under four", near, apart, beat));
		}
	}
	{
		// the other notes on the bridge add a little to a pair's rate, more the lower the pitch
		double found[2];
		const float roots[2] = {-1.f, -3.f};
		for (int k = 0; k < 2; k++) {
			Rig r;
			r.c.pitch = roots[k];
			r.c.bridge = 0.f;
			r.c.tie = tieKnob(4.0);
			r.c.near = 0.f;
			r.c.ring = 1.f;
			r.strike(0);
			std::vector<double> inA;
			for (long i = 0; i < 48000 * 6; i++) {
				r.step();
				inA.push_back(r.b.length(0) * r.b.length(0) / (r.b.length(0) * r.b.length(0) + r.b.length(1) * r.b.length(1)));
			}
			found[k] = swings(inA, 48000.0);
		}
		std::printf("  (TIE 4 a second on the lowest of the harmonics: %.2f a second at C3, %.2f at C1)\n", found[0], found[1]);
		check(found[0] > 4.0 && found[0] < 4.5 && found[1] > found[0] && found[1] < 6.5, "at a low root the other notes are near enough to quicken it a little");
	}
}

// A lossy bridge: two rates of dying.
TEST(two_stage) {
	Rig r;
	r.c.bridge = 1.f;
	r.c.near = 0.f;
	r.c.tie = tieKnob(2.0);
	r.c.ring = ringKnob(4.0);
	r.strike(1);
	auto together = [&]() { return std::hypot(r.b.re(2) + r.b.re(3), r.b.im(2) + r.b.im(3)); };
	auto against = [&]() { return std::hypot(r.b.re(2) - r.b.re(3), r.b.im(2) - r.b.im(3)); };
	const double t0 = together(), a0 = against();
	r.run(0.1);
	const double fast = std::log(t0 / together()) / 0.1, slow = std::log(a0 / against()) / 0.1;
	check(std::fabs(slow - 6.907755 / 4.0) < 0.01, f("lossy bridge, A struck: moving against each other the pair dies at RING's rate (%.3f a second)", slow));
	check(std::fabs(fast - (6.907755 / 4.0 + 4.0 * PI)) < 0.1, f("and moving together, faster by TIE's rate (%.2f a second: 60 dB in %.2f s)", fast, 6.907755 / fast));
	r.run(1.4);
	const double late = r.b.length(2);
	check(std::fabs(late / (2.5 * std::exp(-1.5 * 6.907755 / 4.0)) - 1.0) < 0.01 && std::fabs(r.o.sway[1]) < 0.05f, f("after a second and a half what is left is the half that moves against, in both alike (%.3f V each)", late));
	Rig q;
	q.c = r.c;
	q.c.feed = 1.f;
	q.strike(1);
	const double s0 = q.b.length(2);
	q.run(0.3);
	check(against() >= 0.0 && std::fabs(std::log(s0 / q.b.length(2)) / 0.3 - fast) < 0.1 && std::fabs(q.b.re(2) - q.b.re(3)) < 1e-9, "struck both alike, it has only the fast rate");
	{
		// tuned a little apart on a lossy bridge
		Rig n;
		n.c.bridge = 1.f;
		n.c.tie = tieKnob(2.0);
		n.c.near = nearKnob(4.0);
		n.c.ring = ringKnob(8.0);
		n.strike(0);
		n.run(1.0);
		Rig m = n;
		const double fa = n.turning(0, 1.0), fb = m.turning(1, 1.0);
		int rises = 0;
		double last = n.b.length(0);
		for (long k = 0; k < 48000 * 2; k++) {
			n.step();
			if (n.b.length(0) > last * (1.0 + 1e-9))
				rises++;
			last = n.b.length(0);
		}
		check(std::fabs(fa - fb) < 0.002 && rises == 0, f("NEAR 4 cents on a lossy bridge at 2 a second: the pair pulls to one pitch (%.4f Hz between them) and does not beat", std::fabs(fa - fb)));
		Rig w;
		w.c.bridge = 1.f;
		w.c.tie = tieKnob(2.0);
		w.c.near = nearKnob(60.0);
		w.c.ring = ringKnob(8.0);
		w.strike(0);
		w.run(0.2);
		std::vector<double> inA;
		for (long k = 0; k < 48000 * 3; k++) {
			w.step();
			inA.push_back(w.b.length(0) * w.b.length(0) / (w.b.length(0) * w.b.length(0) + w.b.length(1) * w.b.length(1)));
		}
		const double beat = swings(inA, 48000.0);
		const double apart = 2.0 * PI * (w.b.pitch(1) - w.b.pitch(0)), g = 2.0 * PI;
		const double want = std::sqrt(apart * apart / 4.0 - g * g) / PI;
		check(std::fabs(beat / want - 1.0) < 0.02, f("NEAR 60 cents: it beats, at %.2f a second where %.2f is reckoned", beat, want));
	}
}

// One that is fed nothing rings because another does.
TEST(sympathy) {
	Rig r;
	r.c.bridge = 0.f;
	r.c.near = 0.f;
	r.c.ring = 1.f;
	r.c.tie = tieKnob(2.0);
	r.strike(3);
	double most = 0.0, far = 0.0;
	for (long k = 0; k < 48000; k++) {
		r.step();
		most = std::max(most, r.b.length(7));
		for (int i = 0; i < FILTERS; i++)
			if (i / 2 != 3)
				far = std::max(far, r.b.length(i));
	}
	check(most > 4.8 && far < 0.1, f("note 4's A struck: its B, fed nothing, comes to %.2f V; the other notes, far off in pitch, to %.3f V at most", most, far));
	Rig q;
	q.c = r.c;
	q.c.tie = 0.f;
	q.strike(3);
	q.run(1.0);
	check(q.b.length(7) == 0.0 && q.b.length(0) == 0.0, "with TIE at nothing its B does not move at all");
	Rig s;
	s.c = r.c;
	s.c.spread = 0.f;
	s.strike(0);
	double other = 0.0;
	for (long k = 0; k < 48000; k++) {
		s.step();
		other = std::max(other, s.b.length(9));
	}
	check(std::fabs(other / 5.0 - 2.0 / 12.0) < 0.01, f("SPREAD at nothing, all twelve on one pitch: one struck, each of the others comes to a sixth of the blow (%.3f)", other / 5.0));
	// two notes brought close by SPREAD pass the ring between them
	Rig t;
	t.c = r.c;
	t.c.set = 7;
	t.c.spread = 0.004f;
	t.strike(0);
	double next = 0.0;
	for (long k = 0; k < 48000 * 2; k++) {
		t.step();
		next = std::max(next, std::max(t.b.length(2), t.b.length(3)));
	}
	check(next > 0.5, f("the cluster drawn in to %.2f Hz between notes: the ring passes to the next note (%.2f V)", t.b.pitch(2) - t.b.pitch(0), next));
}

// With no sound coming in, nothing can gain.
TEST(cannot_gain) {
	uint32_t s = 2463534242u;
	auto rnd = [&]() {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return (float) (s >> 8) / 16777216.f;
	};
	bool ok = true;
	double worst = 0.0;
	for (int round = 0; round < 60; round++) {
		Rig r(round % 3 == 0 ? 44100.0 : 48000.0);
		r.c.pitch = rnd() * 8.f - 5.f;
		r.c.set = (int) (rnd() * 8.f);
		r.c.spread = rnd();
		r.c.near = rnd();
		r.c.ring = 0.5f + 0.5f * rnd();
		r.c.tie = rnd();
		r.c.bridge = round % 4 == 0 ? 0.f : rnd();
		r.c.feed = rnd();
		r.strikeAll(rnd());
		double last = r.b.ringing();
		for (long k = 0; k < 24000; k++) {
			if (k % 3000 == 2999) {
				r.c.tie = rnd();
				r.c.bridge = rnd();
				r.c.spread = rnd();
				r.c.damp = rnd() < 0.2f;
			}
			r.step();
			const double now = r.b.ringing();
			worst = std::max(worst, now / last - 1.0);
			ok = ok && now <= last * (1.0 + 1e-12);
			last = now;
		}
	}
	check(ok, f("sixty settings of TIE and BRIDGE, changed as they ring: the ringing never rises from one sample to the next (%.1e at worst)", worst));
	{
		// a springy bridge loses nothing of its own
		Rig r;
		r.c.bridge = 0.f;
		r.c.tie = 1.f;
		r.c.ring = 1.f;
		r.c.near = 0.f;
		r.c.spread = 0.f;
		r.strike(0);
		const double before = r.b.ringing();
		r.run(1.0);
		const double fell = 10.0 * std::log10(before / r.b.ringing());
		check(std::fabs(fell - 1.0) < 0.01, f("a springy bridge at its strongest takes nothing: in a second the ringing falls %.3f dB, which is RING's own", fell));
	}
	{
		// with CLIMB the bridge holds some of it, and the whole still does not grow
		double most = 0.0;
		for (int round = 0; round < 12; round++) {
			Rig r;
			r.c.climb = 1.f;
			r.c.ring = 1.f;
			r.c.tie = round % 2 ? rnd() : 0.f;
			r.c.bridge = rnd();
			r.c.set = round % 4;
			r.c.pitch = (float) (round % 3) - 2.f;
			r.c.feed = rnd();
			r.strikeAll(1.f);
			const double start = r.b.energy();
			for (long k = 0; k < 48000 * 3; k++) {
				r.step();
				most = std::max(most, r.b.energy() / start - 1.0);
			}
		}
		check(most < 0.02, f("CLIMB full, all six struck their hardest, twelve settings: the whole energy, the bridge's with it, is never more than %.2f%% over where it began", 100.0 * most));
	}
}

// CLIMB: a hard ring is handed up.
TEST(climb) {
	// what share of the ringing is in the notes above the one struck: at its most, when, and a tenth of a second in
	auto blow = [](float climb, float hard, double& most, double& when, double& soon, double& octave) {
		Rig r;
		r.c.tie = 0.f;
		r.c.climb = climb;
		r.c.near = 0.f;
		r.c.ring = ringKnob(8.0);
		r.strike(0, hard);
		most = when = soon = octave = 0.0;
		for (long k = 0; k < 48000 * 2; k++) {
			r.step();
			const double above = 1.0 - (r.b.length(0) * r.b.length(0) + r.b.length(1) * r.b.length(1)) / r.b.ringing();
			if (above > most) {
				most = above;
				when = (double) k / 48000.0;
			}
			if (k == 4800)
				soon = above;
			octave = std::max(octave, r.b.length(2));
		}
	};
	double most, when, soon, octave, soft, softWhen, softSoon, softOctave, none, noneWhen, noneSoon, noneOctave;
	blow(1.f, 1.f, most, when, soon, octave);
	blow(1.f, 0.1f, soft, softWhen, softSoon, softOctave);
	blow(0.f, 1.f, none, noneWhen, noneSoon, noneOctave);
	std::printf("  (CLIMB full: hard blow, octave to %.2f V, %.1f%% above at %.0f ms, %.1f%% at 100 ms; soft blow, %.1f%% above at %.0f ms, %.2f%% at 100 ms)\n", octave, 100.0 * most, 1000.0 * when, 100.0 * soon, 100.0 * soft, 1000.0 * softWhen, 100.0 * softSoon);
	check(none < 1e-12 && noneOctave == 0.0, "CLIMB at nothing: the lowest note struck, no note above it moves");
	check(octave > 0.8 && most > 0.05 && when > 0.02, f("CLIMB full, the lowest of the harmonics struck its hardest (5 V): the note at twice its pitch comes to %.2f V, and %.1f%% of the ringing is in the notes above, %.0f ms after the blow", octave, 100.0 * most, 1000.0 * when));
	check(soon > 5.0 * softSoon && softWhen > 2.0 * when, f("a tenth of a second after the blow %.1f%% of a hard blow's ringing has climbed and %.2f%% of one a tenth as hard, which takes %.0f ms to do its most (%.1f%%): it is loudness that climbs", 100.0 * soon, 100.0 * softSoon, 1000.0 * softWhen, 100.0 * soft));
	{
		Rig r;
		r.c.tie = 0.f;
		r.c.climb = 1.f;
		r.c.ring = ringKnob(8.0);
		r.c.set = 7;
		r.c.spread = 0.5f;
		r.strike(0);
		r.run(0.01);
		const double hardNow = r.turning(0, 0.05);
		r.run(6.0);
		const double later = r.turning(0, 0.05);
		check(cents(hardNow, later) > 2.0 && std::fabs(cents(later, r.b.pitch(0))) < 2.0, f("and a hard-rung note is %.1f cents sharp at first and settles to its pitch as it dies", cents(hardNow, later)));
	}
}

// Sound passing through.
TEST(sound_through) {
	auto tone = [](double hz, float ring, int listen, float in = 0.5f, int seconds = 3) {
		Rig r;
		r.c.tie = 0.f;
		r.c.near = 0.f;
		r.c.ring = ring;
		r.c.hear = 0;
		r.c.in = in;
		double most = 0.0;
		for (long k = 0; k < 48000L * seconds; k++) {
			r.in.sound = (float) std::sin(2.0 * PI * hz * (double) k / 48000.0);
			r.step();
			if (k > 48000L * (seconds - 1))
				most = std::max(most, (double) std::fabs(r.o.note[listen]));
		}
		return most;
	};
	const double on = tone(130.8127827, ringKnob(0.3), 0), off = tone(185.0, ringKnob(0.3), 0), octave = tone(261.6255653, ringKnob(0.3), 1);
	check(std::fabs(on - 1.0) < 0.02 && std::fabs(octave - 1.0) < 0.02, f("RING at 0.3 s: 1 V of a tone at a filter's pitch comes out at %.3f V, and at the next note's pitch from that note at %.3f V", on, octave));
	check(off < 0.1, f("a tone between two notes comes out of the lower at %.3f V", off));
	const double longer = tone(130.8127827, ringKnob(8.0), 0, 0.5f, 20);
	check(std::fabs(longer - 4.0) < 0.1, f("RING at 8 s: the same tone comes out at %.2f V: a longer ring is fed harder, by the root of how much longer than half a second", longer));
	check(std::fabs(tone(130.8127827, ringKnob(0.3), 0, 1.f) - 4.0) < 0.1 && tone(130.8127827, ringKnob(0.3), 0, 0.f) == 0.0, "IN is nothing to four times");
	{
		Rig r;
		r.c.tie = 0.f;
		r.c.ring = ringKnob(0.05);
		r.in.sound = 5.f;
		r.run(1.0);
		double most = 0.0;
		for (int k = 0; k < NOTES; k++)
			most = std::max(most, (double) std::fabs(r.o.note[k]));
		check(most < 1e-6 && std::fabs(r.o.left) < 1e-6, f("a steady 5 V goes nowhere: each filter passes a band (%.1e V)", most));
	}
	{
		// the sides, HEAR, MIX
		Rig r;
		r.c.tie = 0.f;
		r.c.near = nearKnob(30.0);
		r.c.stereo = true;
		r.strike(1);
		r.run(0.01);
		double left = 0.0, right = 0.0;
		for (int k = 0; k < 2000; k++) {
			r.step();
			left = std::max(left, (double) std::fabs(r.o.left));
			right = std::max(right, (double) std::fabs(r.o.right));
		}
		check(left > 1.8 && right == 0.0, f("in stereo the A filters are on the left and the B on the right: A struck, %.2f V left and %.2f V right", left, right));
		r.c.stereo = false;
		r.c.hear = 2;
		r.run(0.001);
		check(r.o.note[1] == 0.f && r.o.left == 0.f && r.o.right == 0.f, "HEAR at B: A's ring is not heard");
		r.c.hear = 0;
		r.step();
		const float a = r.o.note[1];
		r.c.hear = 1;
		r.step();
		check(std::fabs(a) > 0.01f && r.o.left == r.o.right, "in mono both sides carry what HEAR chooses");
		check(std::fabs(r.o.level[1] - 1.4f * (float) std::hypot(r.b.length(2), r.b.length(3))) < 1e-4f && r.o.sway[1] > 4.99f, f("LEVEL is the pair's length (%.2f V) and SWAY says it is in A (%.2f V)", r.o.level[1], r.o.sway[1]));
		r.c.mix = 0.f;
		r.in.dryLeft = 2.f;
		r.in.dryRight = -3.f;
		r.step();
		check(r.o.left == 2.f && r.o.right == -3.f, "MIX at nothing is the sound as it came");
	}
	{
		// FEED and TILT
		Rig r;
		r.c.tie = 0.f;
		r.c.feed = 1.f;
		r.strike(0);
		check(std::fabs(r.b.length(0) - 5.0 / std::sqrt(2.0)) < 0.01 && std::fabs(r.b.length(1) - r.b.length(0)) < 1e-9, "FEED at both alike: the blow is shared, each with its half of the power");
		Rig t;
		t.c.tie = 0.f;
		t.c.tilt = 1.f;
		t.strikeAll();
		check(std::fabs(20.0 * std::log10(t.b.length(10) / t.b.length(0)) - 24.0) < 0.01, "TILT full right: the highest note is fed 24 dB more than the lowest");
	}
}

TEST(damp) {
	Rig r;
	r.c.tie = 0.f;
	r.c.ring = 1.f;
	r.strikeAll();
	r.run(0.1);
	const double before = r.b.length(4);
	r.c.damp = true;
	r.run(0.04);
	const double fell = 20.0 * std::log10(before / r.b.length(4));
	check(fell > 60.0 && fell < 95.0, f("DAMP: a hand on them, and in 40 ms they have fallen %.0f dB", fell));
	r.c.damp = false;
	r.run(0.05);
	r.strike(2);
	r.run(0.5);
	check(r.b.length(4) > 4.5, "it lifts, and they ring as before");
}

// Whatever comes in, what goes out is a number within its limit.
TEST(whatever_comes_in) {
	Rig r;
	uint32_t s = 88172645u;
	auto rnd = [&]() {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return (float) (s >> 8) / 16777216.f;
	};
	bool finite = true;
	float most = 0.f, mostVolts = 0.f;
	double longest = 0.0;
	for (long i = 0; i < 48000L * 60; i++) {
		if (i % 2003 == 0) {
			r.c.pitch = rnd() < 0.05f ? NAN : rnd() * 30.f - 15.f;
			r.c.set = (int) (rnd() * 14.f) - 3;
			r.c.own = (int) (rnd() * 12.f) - 3;
			for (int k = 0; k < NOTES; k++)
				r.c.ownVolts[k] = rnd() < 0.05f ? INFINITY : rnd() * 40.f - 20.f;
			r.c.spread = rnd() * 3.f - 1.f;
			r.c.near = rnd() * 3.f - 1.f;
			r.c.ring = rnd() * 3.f - 1.f;
			r.c.tie = rnd() * 3.f - 1.f;
			r.c.bridge = rnd() * 3.f - 1.f;
			r.c.climb = rnd() * 3.f - 1.f;
			r.c.feed = rnd() * 3.f - 1.f;
			r.c.tilt = rnd() * 6.f - 3.f;
			r.c.in = rnd() * 3.f - 1.f;
			r.c.mix = rnd() * 3.f - 1.f;
			r.c.hear = (int) (rnd() * 6.f) - 2;
			r.c.damp = rnd() < 0.1f;
			r.c.stereo = rnd() < 0.5f;
			if (rnd() < 0.03f)
				r.b.setRate(rnd() < 0.5f ? 44100.0 : 192000.0);
		}
		const float kind = rnd();
		r.in.sound = kind < 0.001f ? NAN : (kind < 0.002f ? 1e30f : rnd() * 20.f - 10.f);
		r.in.dryLeft = r.in.sound;
		r.in.dryRight = -r.in.sound;
		if (rnd() < 0.001f)
			for (int k = 0; k < NOTES; k++)
				r.in.strike[k] = rnd() < 0.5f ? rnd() * 3.f : (rnd() < 0.1f ? NAN : 0.f);
		r.step();
		finite = finite && std::isfinite(r.o.left) && std::isfinite(r.o.right) && std::isfinite(r.o.bridge);
		most = std::max(most, std::max(std::fabs(r.o.left), std::fabs(r.o.right)));
		for (int k = 0; k < NOTES; k++) {
			finite = finite && std::isfinite(r.o.note[k]) && std::isfinite(r.o.level[k]) && std::isfinite(r.o.sway[k]);
			most = std::max(most, std::fabs(r.o.note[k]));
			mostVolts = std::max(mostVolts, std::max(r.o.level[k], std::fabs(r.o.sway[k]) * 2.f));
		}
		for (int k = 0; k < FILTERS; k++)
			longest = std::max(longest, r.b.length(k));
	}
	check(finite && most <= 10.f && mostVolts <= 10.f && r.o.bridge <= 10.f, f("a minute of everything at once: every output is a number, the sound within 10 V (%.2f) and the voltages within theirs", most));
	check(longest < 60.0, f("and no filter rings past its guard by more than a sample's worth (%.1f V)", longest));
	Rig q;
	q.strike(0);
	q.run(0.1);
	check(q.b.length(0) > 1.0, "a fresh one after it is as it should be");
}

TEST(what_it_costs) {
	Rig r;
	r.c.climb = 1.f;
	r.c.tie = 0.8f;
	const auto start = std::chrono::steady_clock::now();
	double sink = 0.0;
	for (int i = 0; i < 48000 * 20; i++) {
		r.in.sound = (float) ((i * 7919) % 1000) / 500.f - 1.f;
		r.b.process(r.c, r.in, r.o);
		sink += r.o.left;
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (twelve filters with TIE and CLIMB at 48 kHz: %.3f%% of one core; sum %.1f)\n", 100.0 * seconds / 20.0, sink);
	check(seconds / 20.0 < 0.02, "it costs under 2% of a core");
}

int main() {
	RUN(untied);
	RUN(to_and_fro);
	RUN(two_stage);
	RUN(sympathy);
	RUN(cannot_gain);
	RUN(climb);
	RUN(sound_through);
	RUN(damp);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("wrixl: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
