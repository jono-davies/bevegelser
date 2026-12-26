// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Brosnian's engine (src/brosnian/): the tape, the oxide that
// wears, and the looper around them. No Rack code. Build and run with
// `make -C test brosnian`.
#include "../src/brosnian/Looper.hpp"
#include "../src/brosnian/Oxide.hpp"
#include "../src/brosnian/Tape.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace brosnian;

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

static const float RATE = 48000.f;
static const int FOLDS = 480;

struct Bench {
	Looper lp;
	Controls c;
	Sound s;
	bool finite = true;
	long ends = 0;
	Bench(float rate = RATE) {
		lp.setRate(rate);
		c.wear = 0.f;
	}
	void step(float l = 0.f, float r = 0.f) {
		lp.process(c, l, r, s);
		finite = finite && std::isfinite(s.outL) && std::isfinite(s.outR) && std::isfinite(s.shedL) && std::isfinite(s.shedR) && std::isfinite(s.left) && std::isfinite(s.head);
		ends += s.end;
	}
	void run(long n) {
		for (long i = 0; i < n; i++)
			step();
	}
	// records these samples (the same on both sides, or two) as a loop
	void record(const std::vector<float>& x, const std::vector<float>* right = NULL) {
		lp.rec(c);
		for (size_t i = 0; i < x.size(); i++)
			step(x[i], right ? (*right)[i] : x[i]);
		lp.rec(c);
	}
	// to the end of the pass it is in
	void pass() {
		const long before = ends;
		for (long i = 0; i < 10000000 && ends == before; i++)
			step();
	}
	void passes(int n) {
		for (int i = 0; i < n; i++)
			pass();
	}
};

static std::vector<float> noiseOf(int n, uint32_t seed, float size = 3.f) {
	g_seed = seed;
	std::vector<float> x(n);
	for (float& v : x)
		v = size * dice();
	return x;
}

// A reel with the wear given, a flake at a time.
static Reel reelWith(const std::vector<float>& x, const std::vector<float>& oxide) {
	Reel reel = reelOf(x.data(), x.data(), (int) x.size(), RATE, RATE);
	for (int i = 0; i < reel.count && i < (int) oxide.size(); i++)
		reel.oxide[i] = oxide[i];
	return reel;
}

// ---------------------------------------------------------------- recording

TEST(a_loop_as_it_went_in) {
	const int n = 24000;
	const std::vector<float> x = noiseOf(n, 11);
	Bench b;
	b.step(1.f, 1.f);
	check(b.s.outL == 0.f && !b.s.recording && b.s.left == 0.f && !b.s.gap && !b.s.gone, "with no tape: nothing, and no gate high");
	b.record(x);
	check(b.lp.playing() && b.lp.length() == n && b.lp.theOxide().count() == 100, f("a loop is as long as it was recorded: %.0f samples, in %.0f flakes", b.lp.length(), b.lp.theOxide().count()));
	// the first pass: the join is being made (here from silence) and the sound comes up in 2.5 ms
	std::vector<float> first, second, third;
	long ended = -1;
	for (int i = 0; i < n; i++) {
		b.step();
		first.push_back(b.s.outL);
		if (b.s.end)
			ended = i;
	}
	for (int i = 0; i < n; i++) {
		b.step();
		second.push_back(b.s.outL);
	}
	for (int i = 0; i < n; i++) {
		b.step();
		third.push_back(b.s.outR);
	}
	bool same = true, joined = true;
	for (int i = FOLDS; i < n; i++)
		same = same && first[i] == x[i] && second[i] == x[i] && third[i] == x[i];
	for (int i = 0; i < FOLDS; i++)
		joined = joined && std::fabs(second[i] - x[i] * (float) i / FOLDS) < 1e-6f;
	check(same, "it plays back as it went in, sample for sample, pass after pass, with WEAR at nothing");
	check(joined, "but for its first 10 ms, where what came in after the end is laid over the start");
	check(ended == n - 1 && b.ends == 3 && b.lp.passes() == 3, f("END once each time it comes round (first at sample %.0f)", ended));
	check(b.s.left == 1.f && b.s.head == 1.f && !b.s.gap && !b.s.gone && b.s.shedL == 0.f, "whole tape: all of it left, nothing shed");
}

TEST(the_seam) {
	// a sine that goes on past the end of the loop: the join carries it round without a step
	const int n = 20037;
	std::vector<float> x(n + FOLDS);
	for (int i = 0; i < n + FOLDS; i++)
		x[i] = 5.f * (float) std::sin(2 * M_PI * 110.0 * i / RATE);
	Bench b;
	b.lp.rec(b.c);
	for (int i = 0; i < n; i++)
		b.step(x[i], x[i]);
	b.lp.rec(b.c);
	for (int i = 0; i < FOLDS; i++)
		b.step(x[n + i], x[n + i]);
	b.run(n - FOLDS);
	std::vector<float> out;
	for (int i = 0; i < 2 * n; i++) {
		b.step();
		out.push_back(b.s.outL);
	}
	double inside = 0, atSeam = 0;
	for (int i = 1; i < 2 * n; i++) {
		const double d = std::fabs(out[i] - out[i - 1]);
		if (i == n)
			atSeam = d;
		else
			inside = std::max(inside, d);
	}
	check(atSeam <= inside * 1.01, f("the loop's end runs into its start without a step (%.3f V there, %.3f the largest elsewhere)", atSeam, inside));
}

TEST(lengths) {
	Bench b;
	const std::vector<float> x = noiseOf(15000, 13);
	b.record(x);
	b.run(4000);
	// LENGTH at KEPT: one press, and it closes itself
	b.c.kept = true;
	b.lp.rec(b.c);
	int took = 0;
	for (int i = 0; i < 40000 && b.lp.recording(); i++) {
		b.step(1.f, 1.f);
		took++;
	}
	check(took == 15000 && b.lp.playing() && b.lp.length() == 15000 && b.lp.passes() == 0, f("LENGTH at KEPT: a second recording closes itself at the length of the first (%.0f samples)", took));
	b.c.kept = false;
	// too short to keep
	b.lp.rec(b.c);
	for (int i = 0; i < 4799; i++)
		b.step(1.f, 1.f);
	b.lp.rec(b.c);
	check(!b.lp.playing() && b.lp.length() == 0, "a recording of under a tenth of a second is not kept");
	b.lp.rec(b.c);
	for (int i = 0; i < 4800; i++)
		b.step(1.f, 1.f);
	b.lp.rec(b.c);
	check(b.lp.playing() && b.lp.length() == 4800, "one of a tenth is");
	// the longest
	b.lp.rec(b.c);
	long n = 0;
	while (b.lp.recording() && n < 4000000) {
		b.step(0.5f, 0.5f);
		n++;
	}
	check(n == 60L * 48000 && b.lp.playing() && b.lp.length() == 60 * 48000 && b.lp.theOxide().count() == 12000, f("at 60 seconds a recording closes itself (%.0f samples, %.0f flakes)", (double) n, b.lp.theOxide().count()));
	// KEPT with nothing there is free
	Bench e;
	e.c.kept = true;
	e.lp.rec(e.c);
	for (int i = 0; i < 9000; i++)
		e.step(1.f, 1.f);
	check(e.lp.recording(), "KEPT with no loop yet: the first recording is as long as it is made");
	e.lp.rec(e.c);
	check(e.lp.length() == 9000, "and closes at the press");
}

TEST(a_new_recording_over_an_old_loop) {
	Bench b;
	std::vector<float> x(24000);
	for (int i = 0; i < 24000; i++)
		x[i] = 5.f * (float) std::sin(2 * M_PI * 220.0 * i / RATE);
	b.record(x);
	b.run(24000 + 6000);
	const float before = b.s.outL;
	b.lp.rec(b.c);
	double worst = 0, last = before;
	bool rec = true;
	for (int i = 0; i < 200; i++) {
		b.step(0.f, 0.f);
		rec = rec && b.s.recording;
		worst = std::max(worst, std::fabs(b.s.outL - last));
		last = b.s.outL;
	}
	check(b.s.left == 1.f && b.s.head == 1.f && !b.s.gone && !b.s.gap, "while recording LEFT and HEAD read whole tape, and no gate is high");
	check(rec && b.s.outL == 0.f && worst < 0.25, f("REC over a loop that is playing: the old loop goes out over 2.5 ms and does not click (largest step %.3f V)", worst));
}

// ------------------------------------------------------------------ wearing

TEST(laws) {
	check(passesOf(0.f) == 0.f && shedOf(0.f) == 0.f, "WEAR at nothing: never");
	check(std::fabs(passesOf(1.f) - 4.f) < 1e-4 && std::fabs(passesOf(0.5f) - 89.44f) < 0.1 && passesOf(0.001f) > 1900.f && passesOf(0.001f) < 2000.f,
		f("WEAR in passes: %.0f just above nothing, %.0f half way, %.0f at full", passesOf(0.001f), passesOf(0.5f), passesOf(1.f)));
	check(std::fabs(levelOf(0.5f) - 0.7071f) < 1e-3 && levelOf(1.f) == 1.f && levelOf(0.f) == 0.f, "half the oxide is 3 dB down, all of it is all, none is silence");
	check(std::fabs(topOf(1.f) - 20000.f) < 1.f && std::fabs(topOf(0.5f) - 2500.f) < 1.f && std::fabs(topOf(0.f) - 312.5f) < 0.1f, f("its top: %.0f Hz whole, %.0f half gone, %.0f at the last", topOf(1.f), topOf(0.5f), topOf(0.f)));
	check(Tape::held(9.f) == 9.f && Tape::held(-10.f) == -10.f && Tape::held(100.f) <= 12.f && Tape::held(100.f) > 11.9f && Tape::held(-11.f) < -10.f && Tape::held(-11.f) > -11.f, "sound on sound is untouched to 10 V and never passes 12");
}

TEST(wear_by_the_pass) {
	const std::vector<float> x = noiseOf(24000, 17);
	Bench b;
	b.record(x);
	b.c.spread = 0.f;
	b.c.wear = 0.f;
	b.passes(20);
	bool whole = true;
	for (int i = 0; i < 100; i++)
		whole = whole && b.lp.theOxide().oxide()[i] == 1.f;
	check(whole && b.s.left == 1.f, "WEAR at nothing: twenty passes and every flake is whole");
	// at full, an ordinary flake lasts four passes: the weak have gone by then and the strong have not
	b.c.wear = 1.f;
	b.passes(4);
	int weakGone = 0, weak = 0, strongLeft = 0, strong = 0;
	for (int i = 0; i < 99; i++) { // (the last flake is passed once more than the others at the very start)
		const float fac = b.lp.theOxide().factor(i), o = b.lp.theOxide().oxide()[i];
		if (fac > 1.02f) {
			weak++;
			weakGone += o == 0.f;
		}
		if (fac < 0.98f) {
			strong++;
			strongLeft += o > 0.f;
		}
	}
	check(weak > 20 && strong > 20 && weakGone == weak && strongLeft == strong, f("WEAR at full, SPREAD at nothing: after four passes the %.0f flakes weaker than ordinary are gone and the %.0f stronger are not", weak, strong));
	float least = 9, most = 0;
	for (int i = 0; i < 100; i++) {
		least = std::min(least, b.lp.theOxide().factor(i));
		most = std::max(most, b.lp.theOxide().factor(i));
	}
	check(std::fabs(most / least - 3.f) < 0.01f, f("the weakest wears three times as fast as the strongest (%.2f)", most / least));
	b.passes(3);
	check(b.s.left == 0.f && b.s.gone && b.s.gap, f("and after seven all of it is (%.2f of the tape left)", b.s.left));
	check(b.s.outL == 0.f && b.finite, "what is gone is silent");

	// KEEP
	Bench k;
	k.record(x);
	k.c.wear = 1.f;
	k.c.spread = 0.f;
	k.passes(2);
	std::vector<float> was(k.lp.theOxide().oxide(), k.lp.theOxide().oxide() + 100);
	k.c.keep = true;
	k.passes(10);
	bool kept = true;
	for (int i = 0; i < 100; i++)
		kept = kept && k.lp.theOxide().oxide()[i] == was[i];
	check(kept && was[50] < 1.f, "KEEP: ten passes and no flake has changed");
	k.c.keep = false;
	k.passes(1);
	check(k.lp.theOxide().oxide()[50] < was[50], "let go, it wears again");
}

TEST(what_goes_first) {
	// a loop that grows louder from start to end
	const int n = 48000;
	std::vector<float> x(n);
	g_seed = 23;
	for (int i = 0; i < n; i++)
		x[i] = 5.f * dice() * (float) std::pow(10.0, -2.0 * (1.0 - (double) i / n)); // 40 dB up over its length
	auto dying = [&](float first, int passes) {
		Bench b;
		b.record(x);
		b.c.wear = 0.9f;
		b.c.spread = 0.f;
		b.c.first = first;
		b.passes(passes);
		return std::vector<float>(b.lp.theOxide().oxide(), b.lp.theOxide().oxide() + b.lp.theOxide().count());
	};
	auto mean = [](const std::vector<float>& o, int from, int to) {
		double s = 0;
		for (int i = from; i < to; i++)
			s += o[i];
		return s / (to - from);
	};
	const std::vector<float> quiet = dying(0.f, 4), loud = dying(1.f, 4), grain = dying(0.5f, 4), again = dying(0.5f, 4);
	const int count = (int) quiet.size();
	check(count == 200 && mean(quiet, 5, 45) < mean(quiet, 155, 195) - 0.3, f("FIRST to the left: the quiet end of the loop goes first (%.2f left there, %.2f at the loud end)", mean(quiet, 5, 45), mean(quiet, 155, 195)));
	check(mean(loud, 5, 45) > mean(loud, 155, 195) + 0.3, f("to the right: the loud end goes first (%.2f at the quiet end, %.2f at the loud)", mean(loud, 5, 45), mean(loud, 155, 195)));
	check(std::fabs(mean(grain, 5, 45) - mean(grain, 155, 195)) < 0.15 && grain == again, f("in the middle: by the tape's grain, neither end before the other (%.2f, %.2f), and the same every time for the same recording", mean(grain, 5, 45), mean(grain, 155, 195)));
	bool monotone = true;
	for (int i = 6; i < 185; i++)
		monotone = monotone && quiet[i] <= quiet[i + 10] + 1e-6f;
	check(monotone, "to the left, quieter is always sooner");
	// a different recording has a different grain
	Bench other;
	std::vector<float> y = x;
	y[1234] += 0.001f;
	other.record(y);
	other.c.wear = 0.9f;
	other.c.spread = 0.f;
	other.passes(4);
	check(other.lp.theOxide().grain()[5] != 0.f && other.lp.theOxide().oxide()[5] != grain[5], "a recording different by one sample has a different grain where it differs");
}

TEST(spread) {
	const std::vector<float> x = noiseOf(96000, 29); // 400 flakes
	const float WEAR20 = 0.741f;                     // about twenty passes
	check(std::fabs(passesOf(WEAR20) - 20.f) < 0.1f, f("(WEAR at %.3f is twenty passes)", WEAR20));
	// SPREAD at nothing: everything goes together
	{
		Bench b;
		b.record(x);
		b.c.wear = WEAR20;
		b.c.spread = 0.f;
		b.passes(8);
		float least = 9, most = 0;
		for (int i = 0; i < 399; i++) {
			least = std::min(least, b.lp.theOxide().oxide()[i]);
			most = std::max(most, b.lp.theOxide().oxide()[i]);
		}
		check(least > 0.2f && most < 0.8f, f("SPREAD at nothing: every flake thins together (between %.2f and %.2f left after eight passes of twenty)", least, most));
	}
	// SPREAD at full: holes, from the weakest tenth
	Bench b;
	b.record(x);
	b.c.wear = WEAR20;
	b.c.spread = 1.f;
	b.passes(10);
	const Oxide& ox = b.lp.theOxide();
	const int n = ox.count();
	int seeds = 0, seedsWorn = 0, othersWhole = 0;
	float weakestLeft = 1.f;
	for (int i = 0; i < n; i++) {
		seeds += ox.seed(i);
		seedsWorn += ox.seed(i) && ox.oxide()[i] < 0.6f;
		othersWhole += !ox.seed(i) && ox.oxide()[i] == 1.f;
		weakestLeft = std::min(weakestLeft, ox.oxide()[i]);
	}
	check(seeds >= 38 && seeds <= 42, f("SPREAD at full: the weakest tenth of the flakes start the holes (%.0f of %.0f)", seeds, n));
	check(seedsWorn == seeds && othersWhole == n - seeds, f("half way to the passes WEAR names, they are wearing and no other flake has been touched (%.0f of the other %.0f whole)", othersWhole, n - seeds));
	check(std::fabs(weakestLeft - 0.5f) < 0.03f, f("the very weakest wears at the rate WEAR names (%.2f left after ten passes of twenty)", weakestLeft));
	// how it goes
	struct Life {
		int tenth = -1, half = -1, most = -1, all = -1;
		float wholeAtTenth = 0.f;
	};
	auto lifeOf = [&](float spread, bool reverse) {
		Bench t;
		t.record(x);
		t.c.wear = WEAR20;
		t.c.spread = spread;
		t.c.reverse = reverse;
		if (reverse)
			t.pass();
		Life l;
		for (int p = 1; p <= 400 && l.all < 0; p++) {
			t.pass();
			if (l.tenth < 0 && t.s.left <= 0.9f) {
				l.tenth = p;
				int whole = 0;
				for (int i = 0; i < t.lp.theOxide().count(); i++)
					whole += t.lp.theOxide().oxide()[i] == 1.f;
				l.wholeAtTenth = (float) whole / t.lp.theOxide().count();
			}
			if (l.half < 0 && t.s.left <= 0.5f)
				l.half = p;
			if (l.most < 0 && t.s.left <= 0.1f)
				l.most = p;
			if (t.s.gone)
				l.all = p;
		}
		return l;
	};
	const Life torn = lifeOf(1.f, false), even = lifeOf(0.f, false), between = lifeOf(0.5f, false), back = lifeOf(1.f, true);
	std::printf("  (WEAR at twenty passes. SPREAD at full: a tenth gone after %d passes, with %.0f%% of the flakes untouched; half after %d, nine tenths after %d, all after %d)\n", torn.tenth, 100 * torn.wholeAtTenth, torn.half, torn.most, torn.all);
	std::printf("  (SPREAD half way: %d, %d, %d, %d. SPREAD at nothing: %d, %d, %d, %d)\n", between.tenth, between.half, between.most, between.all, even.tenth, even.half, even.most, even.all);
	check(torn.tenth >= 15 && torn.wholeAtTenth > 0.6f, f("it holds: the first tenth takes %.0f of the twenty passes, and %.0f%% of the flakes are still untouched then", torn.tenth, 100 * torn.wholeAtTenth));
	check(torn.all > 0 && torn.half - torn.tenth < 0.5 * torn.tenth, f("and then collapses: the next four tenths go in %.0f passes", torn.half - torn.tenth));
	check(even.tenth > 0 && even.tenth <= 3 && even.wholeAtTenth == 0.f, f("with SPREAD at nothing the first tenth is gone in %.0f passes and no flake is untouched", even.tenth));
	check(std::abs(back.tenth - torn.tenth) <= 1 && std::abs(back.half - torn.half) <= 2 && std::abs(back.most - torn.most) <= 3, f("backwards it dies as it does forwards (a tenth, half, nine tenths after %.0f, %.0f, %.0f passes)", back.tenth, back.half, back.most));
	// the holes are runs: every bare flake reaches a weak place through bare tape
	Bench holes;
	holes.record(x);
	holes.c.wear = WEAR20;
	holes.c.spread = 1.f;
	holes.passes(torn.half > 0 ? torn.half : 20);
	const Oxide& h = holes.lp.theOxide();
	int bare = 0, stranded = 0, whole = 0;
	for (int i = 0; i < n; i++) {
		whole += h.oxide()[i] == 1.f;
		if (h.oxide()[i] > 0.f)
			continue;
		bare++;
		bool found = false;
		for (int d = 0; d < n && !found; d++) {
			const int j = (i + d) % n;
			if (h.oxide()[j] > 0.5f)
				break;
			found = h.seed(j);
		}
		for (int d = 0; d < n && !found; d++) {
			const int j = ((i - d) % n + n) % n;
			if (h.oxide()[j] > 0.5f)
				break;
			found = h.seed(j);
		}
		stranded += !found;
	}
	check(bare > 50 && stranded == 0 && whole > 50, f("half way through, the %.0f bare flakes are all in holes that grew from a weak place, and %.0f flakes between the holes are still whole", bare, whole));
}

// ---------------------------------------------------------- what is heard

TEST(held_and_shed_make_the_tape) {
	const std::vector<float> xl = noiseOf(24000, 31), xr = noiseOf(24000, 37);
	Bench b;
	b.record(xl, &xr);
	b.run(24000);
	b.c.wear = 0.95f;
	b.c.spread = 0.6f;
	double worst = 0, shedMost = 0, leftAtWorst = 1;
	float least = 1;
	for (int p = 0; p < 12; p++) {
		for (int i = 0; i < 24000; i++) {
			float tl, tr;
			b.lp.theTape().read(b.lp.position(), tl, tr);
			b.step();
			const double d = std::max(std::fabs(b.s.outL + b.s.shedL - tl), std::fabs(b.s.outR + b.s.shedR - tr));
			if (d > worst) {
				worst = d;
				leftAtWorst = b.s.left;
			}
			shedMost = std::max(shedMost, (double) std::fabs(b.s.shedL));
		}
		least = std::min(least, b.s.left);
	}
	check(worst < 1e-5 && shedMost > 1.0 && least < 0.05f, f("with DUST at nothing OUT and SHED together are the tape, at every sample from whole to gone (worst difference %.2g V, with %.2f left)", worst, leftAtWorst));
	check(std::fabs(b.s.outL) < 1e-6 && b.s.gone, "and when it is gone, SHED is the whole loop and OUT nothing");
	// DUST: only in OUT, only where the tape is worn
	Bench d;
	d.record(xl, &xr);
	d.c.dust = 1.f;
	d.run(48000);
	bool none = true;
	for (int i = 0; i < 24000; i++) {
		float tl, tr;
		d.lp.theTape().read(d.lp.position(), tl, tr);
		d.step();
		none = none && d.s.outL == tl;
	}
	check(none, "DUST makes no sound on whole tape");
	d.c.wear = 1.f;
	d.c.spread = 0.f;
	d.passes(8);
	double hiss = 0;
	for (int i = 0; i < 24000; i++) {
		d.step();
		hiss += (double) d.s.outL * d.s.outL;
	}
	hiss = std::sqrt(hiss / 24000);
	check(d.s.gone && hiss > 0.03 && hiss < 0.3 && d.finite, f("on bare tape it is hiss (%.3f V rms)", hiss));
}

TEST(a_worn_flake) {
	// a steady 5 V on tape whose flakes are worn by different amounts
	const int n = 24000;
	std::vector<float> x(n, 5.f), oxide(100, 1.f);
	for (int i = 20; i < 40; i++)
		oxide[i] = 0.5f;
	for (int i = 60; i < 70; i++)
		oxide[i] = 0.f;
	oxide[80] = 0.f; // one flake alone
	Bench b;
	Reel reel = reelWith(x, oxide);
	b.lp.put(reel);
	check(b.lp.playing() && b.lp.length() == n && (int) reel.l.size() >= n, "a reel put on plays, and what was on comes back in its place");
	b.run(n);
	std::vector<float> out, head;
	double jump = 0;
	float last = b.s.outL;
	for (int i = 0; i < n; i++) {
		b.step();
		out.push_back(b.s.outL);
		head.push_back(b.s.head);
		jump = std::max(jump, (double) std::fabs(b.s.outL - last));
		last = b.s.outL;
	}
	check(out[10 * 240 + 120] == 5.f && std::fabs(out[30 * 240] - 5.f * 0.7071f) < 0.01f && out[65 * 240] == 0.f, f("whole tape is whole, half the oxide is 3 dB down, none is silence (%.2f, %.2f, %.2f V)", out[2520], out[7200], out[15600]));
	check(jump < 0.08, f("the edges of a hole have no jump (largest step %.3f V on 5 V)", jump));
	check(std::fabs(head[80 * 240 + 120]) < 1e-6 && head[79 * 240 + 120] == 1.f && std::fabs(head[80 * 240] - 0.5f) < 0.01f, "a hole one flake wide is a dip 5 ms across, to nothing at its middle");
	// duller as well as quieter: a high tone loses more than a low one where the tape is half gone
	auto through = [&](double hz) {
		std::vector<float> tone(n);
		for (int i = 0; i < n; i++)
			tone[i] = 5.f * (float) std::sin(2 * M_PI * hz * i / RATE);
		Bench t;
		Reel r = reelWith(tone, std::vector<float>(100, 0.5f));
		t.lp.put(r);
		t.run(n);
		double sq = 0;
		for (int i = 0; i < n; i++) {
			t.step();
			sq += (double) t.s.outL * t.s.outL;
		}
		return std::sqrt(sq / n) / (5.0 / std::sqrt(2.0));
	};
	const double lowTone = through(200.0), highTone = through(8000.0);
	check(std::fabs(lowTone - 0.7071) < 0.02 && highTone < 0.35 * lowTone, f("half-gone tape is duller as well as quieter: 200 Hz at %.2f, 8 kHz at %.2f", lowTone, highTone));
}

TEST(the_numbers_and_gates) {
	const int n = 24000;
	std::vector<float> x(n, 1.f), oxide(100, 1.f);
	for (int i = 10; i < 20; i++)
		oxide[i] = 0.25f; // thin, but not a hole
	for (int i = 30; i < 40; i++)
		oxide[i] = 0.1f; // a hole
	for (int i = 40; i < 50; i++)
		oxide[i] = 0.25f; // still the hole: not yet back over three tenths
	for (int i = 50; i < 60; i++)
		oxide[i] = 0.4f; // out of it
	Bench b;
	Reel reel = reelWith(x, oxide);
	b.lp.put(reel);
	b.run(n);
	std::vector<char> gap;
	int rises = 0;
	bool was = false;
	for (int i = 0; i < n; i++) {
		b.step();
		gap.push_back(b.s.gap);
		rises += b.s.gap && !was;
		was = b.s.gap;
	}
	const double want = (60 + 10 * 0.25 + 10 * 0.1 + 10 * 0.25 + 10 * 0.4) / 100.0;
	check(std::fabs(b.s.left - want) < 1e-5, f("LEFT is the oxide left on the whole loop (%.3f)", b.s.left));
	check(!gap[15 * 240] && gap[35 * 240] && gap[45 * 240] && !gap[55 * 240] && !gap[5 * 240] && rises == 1,
		"GAP: not over tape a quarter left; high over a tenth; still high over a quarter after it; low again over four tenths; one rise for the one hole");
	check(!b.s.gone, "GONE is low while there is this much");
	// GONE, and what lets it fall
	Bench g;
	g.record(noiseOf(9600, 41));
	g.c.wear = 1.f;
	g.c.spread = 0.f;
	g.passes(8);
	const bool gone = g.s.gone && g.s.left < 0.02f;
	g.lp.mend();
	g.step();
	const bool mended = !g.s.gone && g.s.left == 1.f && g.lp.passes() == 0;
	g.passes(8);
	const bool goneAgain = g.s.gone;
	g.lp.rec(g.c);
	g.step(1.f, 1.f);
	check(gone && mended && goneAgain && !g.s.gone && g.s.recording, "GONE is high once nothing is left; MEND makes the tape whole and its passes none; a new recording lets it fall too");
}

TEST(mending) {
	const std::vector<float> x = noiseOf(24000, 43);
	auto after = [&](Bench& b, int passes) {
		b.passes(passes);
		return std::vector<float>(b.lp.theOxide().oxide(), b.lp.theOxide().oxide() + 100);
	};
	Bench b;
	b.record(x);
	b.c.wear = 0.8f;
	b.c.spread = 0.7f;
	const std::vector<float> firstLife = after(b, 6);
	b.passes(30);
	b.lp.mend(); // at the seam
	const std::vector<float> secondLife = after(b, 6);
	check(firstLife == secondLife && firstLife[50] < 1.f, "after MEND it dies the same way again, flake for flake");
	// mended in the middle of a loop, the sound comes back without a step
	Bench m;
	m.record(std::vector<float>(24000, 5.f));
	m.c.wear = 1.f;
	m.c.spread = 0.f;
	m.passes(9);
	m.run(7000);
	m.lp.mend();
	double jump = 0;
	float last = m.s.outL;
	for (int i = 0; i < 600; i++) {
		m.step();
		jump = std::max(jump, (double) std::fabs(m.s.outL - last));
		last = m.s.outL;
	}
	check(m.s.outL > 4.9f && jump < 0.08, f("MEND in the middle of the loop: the sound comes back over 2.5 ms (largest step %.3f V)", jump));
}

// -------------------------------------------------------------------- dubbing

TEST(dubbing) {
	const int n = 24000;
	const std::vector<float> x = noiseOf(n, 47, 2.f);
	std::vector<float> oxide(100, 1.f);
	for (int i = 40; i < 60; i++)
		oxide[i] = 0.f;
	for (int i = 70; i < 80; i++)
		oxide[i] = 0.5f;
	Bench b;
	Reel reel = reelWith(x, oxide);
	b.lp.put(reel);
	const uint32_t edits = b.lp.edits();
	b.c.dub = true;
	for (int i = 0; i < n; i++)
		b.step(1.f, 1.f);
	b.c.dub = false;
	b.step();
	const Tape& t = b.lp.theTape();
	bool whole = true, none = true, half = true;
	for (int i = 0; i < 39 * 240; i++)
		whole = whole && t.l[i] == x[i] + 1.f;
	for (int i = 41 * 240; i < 59 * 240; i++)
		none = none && t.l[i] == x[i];
	for (int i = 71 * 240; i < 79 * 240; i++)
		half = half && std::fabs(t.l[i] - (x[i] + 0.5f)) < 1e-6f;
	check(whole, "DUB on whole tape: what comes in is added whole");
	check(none, "into a hole it does not take at all");
	check(half, "and on tape half gone it takes half");
	check(b.lp.edits() > edits, "the tape is marked as changed");
	// the loudness of a flake is measured again, so FIRST knows the loop as it now is
	Bench q;
	q.record(std::vector<float>(n, 0.01f));
	q.run(n);
	const float before = q.lp.theOxide().level()[50];
	q.c.dub = true;
	for (int i = 0; i < n; i++)
		q.step(i >= 50 * 240 && i < 51 * 240 ? 5.f : 0.f, 0.f);
	q.c.dub = false;
	q.step();
	check(before < 0.02f && q.lp.theOxide().level()[50] > 3.f && q.lp.theOxide().level()[20] < 0.02f, "a flake dubbed onto has its loudness measured again");
	// sound on sound cannot grow without end
	Bench loud;
	loud.record(std::vector<float>(9600, 9.f));
	loud.c.dub = true;
	for (int i = 0; i < 9600 * 30; i++)
		loud.step(9.f, 9.f);
	float most = 0;
	for (int i = 0; i < 9600; i++)
		most = std::max(most, std::fabs(loud.lp.theTape().l[i]));
	check(most <= 12.f && most > 11.f && loud.finite, f("thirty layers of 9 V on 9 V are held under 12 V (%.2f)", most));
}

// ------------------------------------------------------------------- the head

TEST(speed_and_reverse) {
	const int n = 24000;
	const std::vector<float> x = noiseOf(n, 53);
	Bench b;
	b.record(x);
	b.run(n);
	b.c.reverse = true;
	bool mirror = true;
	b.step(); // sample 0, and the head turns
	for (int i = 1; i <= n - FOLDS - 1; i++) {
		b.step();
		mirror = mirror && b.s.outL == x[n - i];
	}
	check(mirror, "REVERSE: the loop backwards, sample for sample");
	// speed: an octave up is twice as fast and half as long
	std::vector<float> tone(n);
	for (int i = 0; i < n; i++)
		tone[i] = 5.f * (float) std::sin(2 * M_PI * 100.0 * i / RATE);
	auto crossingsAndLength = [&](float speed, int& length) {
		Bench t;
		t.record(tone);
		t.run(n);
		t.c.speed = speed;
		t.pass();
		int crossings = 0, count = 0;
		float last = 0;
		const long before = t.ends;
		while (t.ends == before && count < 200000) {
			t.step();
			crossings += last <= 0.f && t.s.outL > 0.f;
			last = t.s.outL;
			count++;
		}
		length = count;
		return crossings * RATE / count;
	};
	int at0, up, down;
	const double hz0 = crossingsAndLength(0.f, at0), hzUp = crossingsAndLength(1.f, up), hzDown = crossingsAndLength(-1.f, down);
	check(std::fabs(hz0 - 100) < 1 && std::fabs(hzUp - 200) < 2 && std::fabs(hzDown - 50) < 1, f("SPEED: the pitch as recorded in the middle, an octave up at the top and one down at the bottom (%.0f, %.0f, %.0f Hz)", hz0, hzUp, hzDown));
	check(at0 == n && up == n / 2 && down == 2 * n, f("and the loop as long, half as long, twice as long (%.0f, %.0f, %.0f samples)", at0, up, down));
	// wear is by the pass, whatever the speed
	auto leftAfter = [&](float speed, bool reverse) {
		Bench t;
		t.record(x);
		t.c.wear = 0.8f;
		t.c.spread = 0.5f;
		t.c.speed = speed;
		t.c.reverse = reverse;
		t.passes(reverse ? 6 : 5); // (backwards from the start, the seam is crossed at once)
		return t.s.left;
	};
	const float plain = leftAfter(0.f, false), fast = leftAfter(1.f, false), slow = leftAfter(-1.f, false), back = leftAfter(0.f, true);
	check(plain < 0.9f && plain > 0.1f && std::fabs(fast - plain) < 0.02f && std::fabs(slow - plain) < 0.02f && std::fabs(back - plain) < 0.03f,
		f("wear is by the pass: after five passes %.3f is left at any speed (%.3f fast, %.3f slow, %.3f backwards)", plain, fast, slow, back));
}

TEST(thru) {
	Bench b;
	b.c.thru = true;
	b.step(2.f, -3.f);
	check(b.s.outL == 2.f && b.s.outR == -3.f, "THRU with no tape: what comes in is heard");
	b.record(std::vector<float>(9600, 1.f));
	b.run(9600 + 4800);
	b.step(2.f, -3.f);
	check(b.s.outL == 3.f && b.s.outR == -2.f && b.s.shedL == 0.f, "with a loop: it is added to OUT, and not to SHED");
	b.c.thru = false;
	b.step(2.f, -3.f);
	check(b.s.outL == 1.f, "THRU off: the loop alone");
}

// --------------------------------------------------------------- running untrue

// The most a 1 kHz tone on a loop is out of tune by, as a share, over some passes.
static double untrue(Bench& b, int passes, int length) {
	double worst = 0, lastCross = -1;
	float last = 0;
	long i = 0;
	for (long k = 0; k < (long) passes * length; k++, i++) {
		b.step();
		const float v = b.s.outL + b.s.shedL; // the tape as the head reads it, however worn
		if (last <= 0.f && v > 0.f) {
			const double cross = i - 1 + (double) -last / (v - last);
			if (lastCross >= 0) {
				const double period = cross - lastCross;
				if (period > 30 && period < 70)
					worst = std::max(worst, std::fabs(48.0 / period - 1.0));
			}
			lastCross = cross;
		}
		last = v;
	}
	return worst;
}

TEST(wow_and_flutter) {
	const int n = 4 * 48000;
	std::vector<float> tone(n);
	for (int i = 0; i < n; i++)
		tone[i] = 5.f * (float) std::sin(2 * M_PI * 1000.0 * i / RATE);
	auto loopWith = [&](Bench& b, float oxide) {
		Reel reel = reelWith(tone, std::vector<float>(n / 240, oxide));
		b.lp.put(reel);
		b.c.keep = true;
	};
	Bench still;
	loopWith(still, 1.f);
	still.run(n);
	const double none = untrue(still, 2, n);
	check(none < 1e-4, f("WOW at nothing: the tape runs true (out by %.4f%% at most)", 100 * none));

	Bench fresh;
	loopWith(fresh, 1.f);
	fresh.c.wow = 1.f;
	fresh.run(n);
	const long endsBefore = fresh.ends;
	bool shedNothing = true;
	for (int i = 0; i < 3 * n; i++) {
		fresh.step();
		shedNothing = shedNothing && fresh.s.shedL == 0.f;
	}
	check(fresh.ends - endsBefore == 3, "with WOW at full the loop is as long as it was: it comes round three times in three lengths");
	check(shedNothing, "and OUT and SHED go untrue together: on whole tape SHED is still nothing");
	const double onNew = untrue(fresh, 3, n);
	const double wantNew = WOW_MOST * WOW_NEW + FLUTTER_MOST * FLUTTER_NEW;
	check(onNew > 0.6 * wantNew && onNew <= 1.05 * wantNew, f("WOW at full on new tape: out by %.2f%% at most (the law says up to %.2f%%)", 100 * onNew, 100 * wantNew));

	Bench worn;
	loopWith(worn, 0.5f);
	worn.c.wow = 1.f;
	worn.run(n);
	const double onWorn = untrue(worn, 3, n);
	const double wantWorn = WOW_MOST * (WOW_NEW + (1 - WOW_NEW) * 0.5) + FLUTTER_MOST * (FLUTTER_NEW + (1 - FLUTTER_NEW) * 0.5);
	check(onWorn > 2.0 * onNew && onWorn <= 1.05 * wantWorn, f("on tape half gone: out by %.2f%% (up to %.2f%%), more than twice new tape's", 100 * onWorn, 100 * wantWorn));

	Bench last;
	loopWith(last, 0.02f);
	last.c.wow = 1.f;
	last.run(n);
	const double atLast = untrue(last, 3, n);
	check(atLast > onWorn && atLast <= 1.05 * (WOW_MOST + FLUTTER_MOST), f("on tape with a fiftieth left: out by %.2f%% (never more than %.1f%%)", 100 * atLast, 100 * (WOW_MOST + FLUTTER_MOST)));

	Bench half;
	loopWith(half, 0.5f);
	half.c.wow = 0.5f;
	half.run(n);
	const double atHalf = untrue(half, 3, n);
	std::printf("  (WOW at full, the most a tone is out of tune by: %.2f%% on new tape, %.2f%% half gone, %.2f%% with a fiftieth left; WOW half way on tape half gone, %.2f%%)\n", 100 * onNew, 100 * onWorn, 100 * atLast, 100 * atHalf);
	check(atHalf > 0.15 * onWorn && atHalf < 0.35 * onWorn, f("WOW half way is a quarter of it (%.2f%%)", 100 * atHalf));

	// the thin places shake: flutter follows the oxide under the head, wow the whole loop
	{
		std::vector<float> oxide(n / 240, 1.f);
		for (int i = 300; i < 400; i++)
			oxide[i] = 0.3f;
		Bench b;
		Reel reel = reelWith(tone, oxide);
		b.lp.put(reel);
		b.c.keep = true;
		b.c.wow = 1.f;
		b.run(n);
		// the quick part of the wobble: how much the pitch moves from one cycle to the next
		auto quick = [&](int from, int to) {
			double most = 0, lastCross = -1, lastPeriod = 0;
			float lastV = 0;
			for (int i = 0; i < n; i++) {
				b.step();
				const float v = b.s.outL + b.s.shedL;
				if (lastV <= 0.f && v > 0.f) {
					const double cross = i - 1 + (double) -lastV / (v - lastV);
					if (lastCross >= 0) {
						const double period = cross - lastCross;
						if (lastPeriod > 0 && i > from && i < to)
							most = std::max(most, std::fabs(period - lastPeriod) / 48.0);
						lastPeriod = period;
					}
					lastCross = cross;
				}
				lastV = v;
			}
			return most;
		};
		const double whole = quick(110 * 240, 280 * 240), thin = quick(320 * 240, 390 * 240);
		check(thin > 2.5 * whole, f("the thin places shake: the pitch moves %.1f times as much from cycle to cycle there as on the whole tape beside them", thin / whole));
	}

	// it wears as it would have: wow moves where the head reads, not what has passed it
	auto leftAfter = [&](float wow) {
		Bench b;
		b.record(noiseOf(24000, 91));
		b.c.wear = 0.8f;
		b.c.spread = 0.5f;
		b.c.wow = wow;
		b.passes(6);
		return b.s.left;
	};
	check(leftAfter(0.f) == leftAfter(1.f), "the wearing is the same with WOW at full as at nothing");

	// turned up, turned down and mended, it bends and does not break
	{
		Bench b;
		loopWith(b, 0.3f);
		b.run(n);
		double jump = 0;
		float lastV = b.s.outL + b.s.shedL;
		for (int i = 0; i < 3 * 48000; i++) {
			if (i == 20000)
				b.c.wow = 1.f;
			if (i == 70000)
				b.lp.mend();
			if (i == 110000)
				b.c.wow = 0.f;
			b.step();
			const float v = b.s.outL + b.s.shedL;
			jump = std::max(jump, (double) std::fabs(v - lastV));
			lastV = v;
		}
		// a 1 kHz tone of 5 V moves 0.65 V a sample at most when it runs true
		check(jump < 0.75 && b.finite, f("WOW turned full up, the tape mended, WOW turned off: no step in the sound (largest %.2f V a sample, 0.65 running true)", jump));
		b.run(48000);
		float tl, tr;
		b.lp.theTape().read(b.lp.position(), tl, tr);
		b.step();
		check(b.s.outL + b.s.shedL == tl, "and a second after WOW is turned off the tape runs exactly true again");
	}
}

// ---------------------------------------------------------------- other rates

TEST(rates_and_reels) {
	const int n = 48000;
	std::vector<float> tone(n);
	for (int i = 0; i < n; i++)
		tone[i] = 5.f * (float) std::sin(2 * M_PI * 100.0 * i / RATE);
	Bench b;
	b.record(tone);
	b.c.wear = 0.9f;
	b.c.spread = 0.f;
	b.passes(2);
	b.c.wear = 0.f;
	const float left = b.s.left;
	b.lp.setRate(96000.f);
	check(b.lp.playing() && b.lp.length() == 96000 && b.lp.theOxide().count() == 200 && b.lp.rate() == 96000.f, f("at a change to 96 kHz the loop is made again: %.0f samples, the same %.0f flakes", b.lp.length(), b.lp.theOxide().count()));
	b.pass();
	int crossings = 0;
	float last = 0;
	for (int i = 0; i < 96000; i++) {
		b.step();
		crossings += last <= 0.f && b.s.outL > 0.f;
		last = b.s.outL;
	}
	check(crossings >= 99 && crossings <= 101 && std::fabs(b.s.left - left) < 1e-6, f("it plays at the pitch it had, as worn as it was (%.0f Hz, %.3f left)", crossings, b.s.left));
	// recording at the new rate
	b.lp.rec(b.c);
	for (int i = 0; i < 19200; i++)
		b.step(1.f, 1.f);
	b.lp.rec(b.c);
	check(b.lp.length() == 19200 && b.lp.theOxide().count() == 40, "a fifth of a second at 96 kHz is forty flakes");
	// a reel from a file at another rate
	std::vector<float> file(44100);
	for (int i = 0; i < 44100; i++)
		file[i] = (float) std::sin(2 * M_PI * 100.0 * i / 44100.0);
	Reel reel = reelOf(file.data(), file.data(), 44100, 44100.f, 48000.f);
	check(reel.length == 48000 && reel.rate == 48000.f && reel.count == 200 && (int) reel.l.size() == 60 * 48000, f("a reel from a file at 44.1 kHz, for 48: %.0f samples, %.0f flakes, with room for the longest loop", reel.length, reel.count));
	Bench c;
	c.lp.put(reel);
	c.run(48000);
	crossings = 0;
	last = 0;
	for (int i = 0; i < 48000; i++) {
		c.step();
		crossings += last <= 0.f && c.s.outL > 0.f;
		last = c.s.outL;
	}
	check(crossings >= 99 && crossings <= 101 && c.s.left == 1.f, f("it plays at its pitch (%.0f Hz), new tape", crossings));
	// as it sounds: the same as what comes out of OUT
	{
		std::vector<float> x = noiseOf(24000, 83), oxide(100, 1.f), hl, hr;
		for (int i = 30; i < 50; i++)
			oxide[i] = 0.3f;
		for (int i = 70; i < 75; i++)
			oxide[i] = 0.f;
		heard(x.data(), x.data(), 24000, RATE, 100, oxide.data(), hl, hr);
		Bench w;
		Reel worn = reelWith(x, oxide);
		w.lp.put(worn);
		w.c.keep = true;
		w.run(24000);
		bool same = hl.size() == 24000 && hr.size() == 24000;
		for (int i = 0; i < 24000 && same; i++) {
			w.step();
			same = hl[i] == w.s.outL && hr[i] == w.s.outR;
		}
		heard(x.data(), x.data(), 24000, RATE, 0, NULL, hl, hr);
		check(same && hl.size() == 24000 && hl[12345] == x[12345] && hl[40 * 240] == x[40 * 240], "heard(): a loop as it sounds is what OUT gives, and with no oxide given, the tape itself");
	}
	// a reel for the wrong rate is not put on
	Reel wrong = reelOf(file.data(), file.data(), 44100, 44100.f, 96000.f);
	c.lp.put(wrong);
	check(c.lp.length() == 48000 && wrong.length == 96000, "a reel made for another rate is left where it is");
	// the same file twice has the same grain
	Reel one = reelOf(file.data(), file.data(), 44100, 44100.f, 48000.f), two = reelOf(file.data(), file.data(), 44100, 44100.f, 48000.f);
	check(one.grain == two.grain && one.grain[3] != one.grain[4], "the same file is the same tape every time: its grain is made from its sound");
	// a recording in progress does not survive a change of rate
	Bench r;
	r.lp.rec(r.c);
	for (int i = 0; i < 9000; i++)
		r.step(1.f, 1.f);
	r.lp.setRate(44100.f);
	check(!r.lp.recording() && !r.lp.playing() && r.lp.length() == 0, "a recording under way when the rate changes is let go");
}

// ------------------------------------------------------------ patched round

TEST(lives) {
	// GONE into MEND
	{
		Bench b;
		b.record(noiseOf(9600, 59));
		b.c.wear = 1.f;
		b.c.spread = 0.5f;
		int lives = 0;
		bool was = false;
		long longest = 0, since = 0;
		for (long i = 0; i < 40000000 && lives < 100; i++) {
			b.step();
			since++;
			if (b.s.gone && !was) {
				b.lp.mend();
				lives++;
				longest = std::max(longest, since);
				since = 0;
			}
			was = b.s.gone;
		}
		check(lives == 100 && b.finite, f("GONE into MEND: a hundred lives, the longest %.1f seconds", longest / 48000.0));
	}
	// GONE into REC, with LENGTH at KEPT
	{
		Bench b;
		b.record(noiseOf(9600, 61));
		b.c.wear = 1.f;
		b.c.spread = 0.5f;
		b.c.kept = true;
		int lives = 0;
		bool was = false, sameLength = true;
		g_seed = 67;
		for (long i = 0; i < 40000000 && lives < 100; i++) {
			const float x = 3.f * dice();
			b.step(x, x);
			if (b.s.gone && !was) {
				b.lp.rec(b.c);
				lives++;
			}
			was = b.s.gone;
			if (b.lp.playing())
				sameLength = sameLength && b.lp.length() == 9600;
		}
		check(lives == 100 && sameLength && b.finite, "GONE into REC with LENGTH at KEPT: a hundred new loops, each the length of the first");
	}
}

TEST(nothing_goes_wrong) {
	Bench b;
	g_seed = 71;
	b.c.wear = b.c.first = b.c.spread = b.c.dust = b.c.wow = 1.f;
	b.c.speed = 1.f;
	b.c.thru = true;
	float most = 0;
	for (long i = 0; i < 600000; i++) {
		if (i % 7919 == 0)
			b.lp.rec(b.c);
		if (i % 30011 == 0)
			b.lp.mend();
		if (i % 100003 == 0)
			b.c.reverse = !b.c.reverse;
		b.c.dub = (i / 5000) % 3 == 0;
		b.c.keep = (i / 9000) % 4 == 0;
		b.c.kept = (i / 70000) % 2 == 0;
		b.step(i % 3 ? 10.f : -10.f, 10.f * dice());
		most = std::max(most, std::max(std::fabs(b.s.outL), std::fabs(b.s.shedR)));
	}
	check(b.finite && most < 40.f, f("every knob all the way up, 10 V in, and the buttons pressed at odd times: every output still a number (largest %.1f V)", most));
	b.step(NAN, INFINITY);
	b.c.speed = NAN;
	b.c.wear = NAN;
	b.c.first = INFINITY;
	b.run(20000);
	check(b.finite, "and with numbers that are not numbers going in");
	Looper bare;
	Sound s;
	Controls c;
	bare.rec(c);
	bare.mend();
	bare.process(c, 1.f, 1.f, s);
	check(s.outL == 0.f && !bare.recording(), "a looper never given its memory does nothing");
}

TEST(cost) {
	Bench b;
	b.record(noiseOf(480000, 73));
	b.c.wear = 0.7f;
	b.c.spread = 0.5f;
	b.c.dust = 0.5f;
	b.c.wow = 0.5f;
	b.c.dub = true;
	g_seed = 79;
	const int n = 48000 * 10;
	float sum = 0;
	double worst = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int k = 0; k < n / 64; k++) {
		const auto b0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 64; i++) {
			b.step(dice(), dice());
			sum += b.s.outL;
		}
		worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count());
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / n;
	std::printf("  (playing, wearing, dubbing and running untrue: %.0f ns a sample, %.2f%% of one core at 48 kHz; the worst 64 samples took %.1f%% of their time)\n", each * 1e9, each * 48000 * 100, worst / (64.0 / 48000) * 100);
	// the dearest moment: which flakes are weak worked out again, for the longest loop
	Bench longest;
	longest.lp.rec(longest.c);
	for (long i = 0; i < 60L * 48000; i++)
		longest.step(dice(), dice());
	longest.c.wear = 0.5f;
	longest.c.first = 0.2f;
	double settle = 0;
	for (int k = 0; k < 3000; k++) {
		longest.c.first = 0.2f + 0.6f * (k % 2);
		const auto b0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 64; i++)
			longest.step();
		settle = std::max(settle, std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count());
	}
	std::printf("  (the longest loop with FIRST leaping about: the worst 64 samples took %.0f us, %.0f%% of their time)\n", settle * 1e6, settle / (64.0 / 48000) * 100);
	check(std::isfinite(sum) && each * 48000 < 0.05 && settle < 64.0 / 48000, "it costs little, and its dearest moment fits in 64 samples' time");
}

// ---------------------------------------------------------------- mending by parts

TEST(mending_by_parts) {
	const int n = 48000;
	const std::vector<float> x = noiseOf(n, 71);
	Bench b;
	std::vector<float> worn(n / 240, 0.2f);
	for (int i = 0; i < 20; i++)
		worn[i] = 1.f;
	for (int i = 20; i < 40; i++)
		worn[i] = 0.f;
	Reel reel = reelWith(x, worn);
	reel.passes = 9;
	b.lp.put(reel);
	b.c.keep = true;
	b.run(100);
	const float* o = b.lp.theOxide().oxide();
	b.lp.mend(0.5f);
	b.step();
	check(o[0] == 1.f && std::fabs(o[30] - 0.5f) < 1e-6f && std::fabs(o[100] - 0.6f) < 1e-6f, f("MEND by a half gives each flake back half of what it has lost: whole stays %.2f, bare is %.2f, a fifth is %.2f", o[0], o[30], o[100]));
	check(std::fabs(b.s.left - 0.63f) < 1e-5f, f("and LEFT says so: %.4f", b.s.left));
	check(b.lp.passes() == 9, "the passes are not forgotten by a part mended");
	b.lp.mend(0.5f);
	check(std::fabs(o[30] - 0.75f) < 1e-6f && std::fabs(o[100] - 0.8f) < 1e-6f, "and again: half of what was still lost");
	b.lp.mend(0.f);
	b.lp.mend(-1.f);
	b.lp.mend(std::nanf(""));
	b.step();
	check(std::fabs(o[30] - 0.75f) < 1e-6f && std::fabs(b.s.left - 0.815f) < 1e-5f, "a part of nothing mends nothing");
	b.lp.mend(3.f);
	b.step();
	check(o[30] == 1.f && o[100] == 1.f && b.s.left == 1.f && b.lp.passes() == 0, "and the whole of it is the mend there was: all whole, the passes none");
}

TEST(wear_run_backwards) {
	const int n = 48000; // 200 flakes
	const std::vector<float> x = noiseOf(n, 72);
	{
		Bench b;
		Reel reel = reelWith(x, std::vector<float>(200, 0.3f));
		b.lp.put(reel);
		b.c.spread = 0.f;
		b.c.heal = 0.8f;
		b.c.wear = 1.f; // not used while the wear runs backwards
		b.passes(3);
		const Oxide& ox = b.lp.theOxide();
		double strong = 0, weak = 0;
		int strongs = 0, weaks = 0;
		for (int i = 0; i < 200; i++) {
			if (ox.factor(i) < 1.f) {
				strong += ox.oxide()[i];
				strongs++;
			}
			else {
				weak += ox.oxide()[i];
				weaks++;
			}
		}
		check(b.s.left > 0.4f, f("the wear run backwards: three passes on, a tape with 30%% has %.0f%%", 100 * b.s.left));
		check(strongs > 20 && weaks > 20 && strong / strongs > weak / weaks + 0.05, f("the strong flakes come back soonest: %.2f against %.2f", strong / strongs, weak / weaks));
		float last = b.s.left;
		bool rising = true, within = true;
		for (int p = 0; p < 20; p++) {
			b.pass();
			rising = rising && b.s.left >= last;
			within = within && b.s.left <= 1.f;
			last = b.s.left;
		}
		bool whole = true;
		for (int i = 0; i < 200; i++)
			whole = whole && ox.oxide()[i] == 1.f;
		check(rising && within && whole && last > 0.99999f, f("and it comes all the way back, never over: %.6f", last));
		b.passes(3);
		check(b.s.left > 0.99999f && b.finite, "and stays");
	}
	{
		// SPREAD at full: a hole closes from its edges
		Bench b;
		std::vector<float> worn(200, 1.f);
		for (int i = 50; i < 100; i++)
			worn[i] = 0.f;
		Reel reel = reelWith(x, worn);
		b.lp.put(reel);
		b.c.spread = 1.f;
		b.c.heal = 0.5f;
		b.passes(40);
		const float* o = b.lp.theOxide().oxide();
		int bare = 0, runs = 0;
		for (int i = 50; i < 100; i++) {
			if (o[i] < 0.5f) {
				bare++;
				if (i == 50 || o[i - 1] >= 0.5f)
					runs++;
			}
		}
		check(o[50] == 1.f && o[99] == 1.f && o[75] < 0.5f, f("with SPREAD at full a hole closes from its edges: the edges are whole and the middle has %.2f", o[75]));
		check(bare > 15 && bare < 48 && runs == 1, f("and what is still bare is one hole, smaller: %.0f flakes of 50", bare));
	}
	{
		// a tide: out and back
		Bench b;
		b.record(x);
		b.c.wear = 0.9f;
		b.c.spread = 0.5f;
		b.passes(6);
		const float low = b.s.left;
		b.c.wear = 0.f;
		b.c.heal = 0.9f;
		b.passes(40);
		check(low < 0.7f && b.s.left > 0.9999f, f("a tide: worn to %.0f%%, and back to %.2f%%", 100 * low, 100 * b.s.left));
		b.c.heal = 0.f;
		b.c.wear = 0.9f;
		b.c.keep = true;
		b.c.heal = 1.f;
		Reel reel = reelWith(x, std::vector<float>(200, 0.5f));
		b.lp.put(reel);
		b.passes(3);
		check(b.s.left == 0.5f, "KEEP holds the tape as it is: it does not come back either");
	}
}

// ---------------------------------------------------------------- another grain

TEST(another_grain) {
	const int n = 5 * 48000; // 1000 flakes
	const std::vector<float> x = noiseOf(n, 73);
	auto wornWith = [&](int grain, std::vector<char>& seeds, std::vector<float>& oxide) {
		Bench b;
		b.record(x);
		b.c.grain = grain;
		b.c.wear = 0.9f;
		b.c.spread = 1.f;
		b.c.first = 0.5f;
		b.passes(5);
		const Oxide& ox = b.lp.theOxide();
		oxide.assign(ox.oxide(), ox.oxide() + 1000);
		seeds.resize(1000);
		int count = 0;
		for (int i = 0; i < 1000; i++)
			count += seeds[i] = ox.seed(i);
		return count;
	};
	std::vector<char> seeds[GRAINS];
	std::vector<float> oxide[GRAINS];
	bool tenth = true;
	for (int g = 0; g < GRAINS; g++) {
		const int count = wornWith(g, seeds[g], oxide[g]);
		tenth = tenth && count >= 95 && count <= 105;
	}
	check(tenth, "with any grain a tenth of the flakes start holes");
	int most = 0;
	for (int a = 0; a < GRAINS; a++) {
		for (int b = a + 1; b < GRAINS; b++) {
			int both = 0;
			for (int i = 0; i < 1000; i++)
				both += seeds[a][i] && seeds[b][i];
			most = std::max(most, both);
		}
	}
	check(most < 30, f("and no two grains start them in the same places: the likest two share %.0f of a hundred", most));
	std::vector<char> again;
	std::vector<float> same;
	wornWith(3, again, same);
	check(same == oxide[3], "the same recording with the same grain dies the same way every time");
	wornWith(99, again, same);
	const bool top = same == oxide[GRAINS - 1];
	wornWith(-4, again, same);
	check(top && same == oxide[0], "a grain past the last is the last, and one before the first is the tape's own");
	// the grain as it is given out
	Bench b;
	b.record(x);
	b.c.grain = 4;
	b.c.wear = 0.9f;
	b.c.spread = 1.f;
	b.passes(3);
	const Oxide& ox = b.lp.theOxide();
	double mean = 0;
	bool within = true;
	for (int i = 0; i < 1000; i++) {
		const float g = ox.grainOf(i);
		within = within && g >= 0.f && g < 1.f;
		mean += g / 1000;
	}
	check(within && mean > 0.45 && mean < 0.55 && ox.grainChoice() == 4, f("another grain is spread over all it can be: its mean is %.3f", mean));
	// changed while it is wearing: what has gone has gone, and nothing jumps
	const float before = b.s.left;
	std::vector<float> was(ox.oxide(), ox.oxide() + 1000);
	b.c.grain = 6;
	b.run(2400);
	int moved = 0;
	for (int i = 0; i < 1000; i++)
		moved += ox.oxide()[i] != was[i];
	check(std::fabs(b.s.left - before) < 0.01f && moved <= 12, f("a grain changed as the tape wears moves nothing: %.0f flakes changed in 50 ms, the ones the head passed", moved));
	b.passes(4);
	int fresh = 0, old = 0;
	for (int i = 0; i < 1000; i++) {
		if (ox.oxide()[i] < 0.5f && was[i] >= 0.9f)
			(seeds[6][i] ? fresh : old)++;
	}
	check(fresh > 3 * old && fresh > 20, f("and from then on the holes start where the new grain is weak: %.0f at its weak places, %.0f elsewhere", fresh, old));
}

// ---------------------------------------------------------------- drag

TEST(drag) {
	const int n = 2 * 48000;
	std::vector<float> tone(n);
	for (int i = 0; i < n; i++)
		tone[i] = 5.f * (float) std::sin(2 * M_PI * 1000.0 * i / RATE);
	auto loopWith = [&](Bench& b, float oxide) {
		Reel reel = reelWith(tone, std::vector<float>(n / 240, oxide));
		b.lp.put(reel);
		b.c.keep = true;
	};
	// new tape does neither
	{
		Bench fresh, plain;
		loopWith(fresh, 1.f);
		loopWith(plain, 1.f);
		fresh.c.drag = 1.f;
		bool same = true;
		for (int i = 0; i < 2 * n; i++) {
			fresh.step();
			plain.step();
			same = same && fresh.s.outL == plain.s.outL && fresh.s.shedL == plain.s.shedL;
		}
		check(same && fresh.ends == 2, "with DRAG at full new tape runs as it did: the same sound, round in the same time");
	}
	// worn tape runs slow
	for (int half = 1; half <= 2; half++) {
		Bench b;
		loopWith(b, 0.5f);
		b.c.drag = 0.5f * half;
		b.run(48000);
		b.pass();
		const long before = b.ends;
		long took = 0;
		while (b.ends < before + 2) {
			b.step();
			took++;
		}
		const double want = n / (1.0 - SLOW_MOST * 0.5 * half * 0.5);
		check(std::fabs(took / 2.0 / want - 1.0) < 0.002, f("DRAG at %.0f%% on tape half gone: the loop takes %.0f samples to come round, for %.0f", 50.0 * half, took / 2.0, want));
	}
	// and catches
	auto catches = [&](float oxide, long& shortest, long& longest, bool& together) {
		Bench b;
		loopWith(b, oxide);
		b.c.drag = 1.f;
		long quiet = 0;
		int count = 0;
		shortest = 1 << 30;
		longest = 0;
		together = true;
		for (int i = 0; i < 10 * 48000; i++) {
			b.step();
			const float v = b.s.outL + b.s.shedL; // the tape as the head reads it
			if (std::fabs(v) < 0.25f) {
				quiet++;
				if (quiet > 100)
					together = together && std::fabs(b.s.outL) < 0.25f && std::fabs(b.s.shedL) < 0.25f;
			}
			else {
				if (quiet >= 480) {
					count++;
					shortest = std::min(shortest, quiet);
					longest = std::max(longest, quiet);
				}
				quiet = 0;
			}
		}
		check(b.finite, "nothing goes wrong in a catch");
		return count;
	};
	long shortest, longest, s2, l2;
	bool together, t2;
	const int half = catches(0.5f, shortest, longest, together);
	check(half >= 25 && half <= 70, f("tape half gone catches on the head: %.0f times in ten seconds", half));
	check(shortest >= 600 && longest <= 4400, f("held each time for between %.1f and %.1f ms, and nothing is heard of it", shortest / 48.0, longest / 48.0));
	check(together, "at OUT or at SHED");
	const int little = catches(0.9f, s2, l2, t2);
	check(little * 2 < half && little > 0, f("and tape a tenth gone catches less: %.0f times", little));
	{
		Bench a, b;
		loopWith(a, 0.5f);
		loopWith(b, 0.5f);
		a.c.drag = b.c.drag = 0.8f;
		bool same = true;
		for (int i = 0; i < 3 * n; i++) {
			a.step();
			b.step();
			same = same && a.s.outL == b.s.outL;
		}
		check(same, "the catches are the same ones every time");
		const double during = untrue(a, 2, n);
		a.c.drag = 0.f;
		a.run(48000);
		const double after = untrue(a, 2, n);
		long took = 0;
		a.pass();
		const long before = a.ends;
		while (a.ends == before) {
			a.step();
			took++;
		}
		check(during > 0.1 && after < 1e-4 && took == n, f("out of tune by %.0f%% or more as it slips; with DRAG back at nothing it runs true within a second (%.4f%%), and round in its own time", 100 * during, 100 * after));
	}
}

// ---------------------------------------------------------------- more heads than one

TEST(more_heads_than_one) {
	const int n = 2 * 48000;
	// a burst of tone a tenth of the way round, and nothing else
	std::vector<float> burst(n, 0.f);
	for (int i = 0; i < 480; i++)
		burst[n / 10 + i] = 5.f * (float) std::sin(2 * M_PI * 1000.0 * i / RATE);
	auto bursts = [&](int heads, float apart, std::vector<long>& at) {
		Bench b;
		Reel reel = reelWith(burst, std::vector<float>(n / 240, 1.f));
		b.lp.put(reel);
		b.c.keep = true;
		b.c.heads = heads;
		b.c.apart = apart;
		b.run(n);
		at.clear();
		float peak = 0.f;
		long quiet = 1000;
		for (int i = 0; i < n; i++) {
			b.step();
			const float v = std::fabs(b.s.outL);
			peak = std::max(peak, v);
			if (v > 0.05f) {
				if (quiet > 200)
					at.push_back(i);
				quiet = 0;
			}
			else
				quiet++;
		}
		return peak;
	};
	std::vector<long> at;
	float peak = bursts(1, 1.f, at);
	check(at.size() == 1 && at[0] == n / 10 + 1 && peak == 5.f, "one head hears the burst once a pass, as loud as it is");
	peak = bursts(2, 1.f, at);
	check(at.size() == 2 && at[0] == n / 10 + 1 && at[1] == n / 10 + n / 2 + 1, f("two heads hear it twice, half the loop apart: at %.0f and %.0f", at.size() > 0 ? at[0] : -1, at.size() > 1 ? at[1] : -1));
	check(std::fabs(peak - 5.f / std::sqrt(2.f)) < 1e-4f, f("each 3 dB down: %.3f V of 5", peak));
	peak = bursts(4, 1.f, at);
	bool quarters = at.size() == 4;
	for (size_t k = 0; quarters && k < 4; k++)
		quarters = at[k] == n / 10 + (long) k * n / 4 + 1;
	check(quarters && std::fabs(peak - 2.5f) < 1e-4f, f("four heads four times, a quarter apart, each at half: %.3f V", peak));
	peak = bursts(3, 0.f, at);
	check(at.size() == 3 && at[1] - at[0] == 960 && at[2] - at[1] == 960, f("with APART at nothing the heads are 20 ms apart: %.0f samples", at.size() > 1 ? at[1] - at[0] : -1));
	peak = bursts(2, 0.5f, at);
	const double between = std::sqrt(960.0 * (n / 2));
	check(at.size() == 2 && std::fabs(at[1] - at[0] - between) < 3, f("and half way, as far as lies between by ratio: %.0f samples for %.0f", at.size() > 1 ? at[1] - at[0] : -1, between));

	// what comes out is the tape at each head
	const std::vector<float> x = noiseOf(n, 74);
	{
		Bench b;
		g_seed = 75;
		std::vector<float> worn(n / 240);
		for (float& w : worn)
			w = 0.5f + 0.5f * dice();
		Reel reel = reelWith(x, worn);
		b.lp.put(reel);
		b.c.keep = true;
		b.c.heads = 3;
		b.run(n);
		double worst = 0;
		for (int i = 0; i < n; i++) {
			b.step();
			const double want = (x[i] + x[(i + 2 * n / 3) % n] + x[(i + n / 3) % n]) / std::sqrt(3.0);
			worst = std::max(worst, std::fabs(b.s.outL + b.s.shedL - want));
		}
		check(worst < 1e-4 && b.lp.heads() == 3, f("OUT and SHED together are the tape at each of three heads, over root three: out by %.6f at most", worst));
		check(std::fabs(b.lp.headAt(1) - std::fmod(b.lp.position() + 2.0 * n / 3, (double) n)) < 1e-6 && b.lp.headAt(0) == b.lp.position(), "and the looper says where each head is");
	}
	// only the first head wears the tape
	{
		Bench one, four;
		one.record(x);
		four.record(x);
		one.c.wear = four.c.wear = 0.8f;
		four.c.heads = 4;
		one.passes(8);
		four.passes(8);
		bool same = true;
		for (int i = 0; i < one.lp.theOxide().count(); i++)
			same = same && one.lp.theOxide().oxide()[i] == four.lp.theOxide().oxide()[i];
		check(same && one.s.left < 0.9f, "four heads wear the tape as one does");
	}
	// GAP and HEAD are the first head's; another head over a hole goes quiet
	{
		std::vector<float> worn(n / 240, 1.f);
		for (int i = 100; i < 120; i++)
			worn[i] = 0.f;
		long gaps[2] = {};
		double worst = 0;
		for (int heads = 1; heads <= 2; heads++) {
			Bench b;
			Reel reel = reelWith(x, worn);
			b.lp.put(reel);
			b.c.keep = true;
			b.c.heads = heads;
			b.run(n);
			for (int i = 0; i < n; i++) {
				b.step();
				gaps[heads - 1] += b.s.gap;
				if (heads == 2 && i >= n / 2 + 105 * 240 && i < n / 2 + 115 * 240)
					worst = std::max(worst, (double) std::fabs(b.s.outL - x[i] / std::sqrt(2.f)));
			}
		}
		check(gaps[0] > 4000 && gaps[0] == gaps[1], f("GAP is the first head's: high for %.0f samples a pass with one head, %.0f with two", gaps[0], gaps[1]));
		check(worst < 1e-4, f("and the second head over the hole gives nothing to OUT: out by %.6f", worst));
	}
	// changed as it plays
	{
		std::vector<float> hum(n);
		for (int i = 0; i < n; i++)
			hum[i] = 5.f * (float) std::sin(2 * M_PI * 200.0 * i / RATE);
		Bench b, twin;
		Reel reel = reelWith(hum, std::vector<float>(n / 240, 1.f)), other = reelWith(hum, std::vector<float>(n / 240, 1.f));
		b.lp.put(reel);
		twin.lp.put(other);
		b.c.keep = twin.c.keep = true;
		float last = 0.f, jump = 0.f;
		auto go = [&](long count) {
			for (long i = 0; i < count; i++) {
				b.step();
				twin.step();
				jump = std::max(jump, std::fabs(b.s.outL - last));
				last = b.s.outL;
			}
		};
		go(4800);
		b.c.heads = 2;
		go(4800);
		b.c.heads = 4;
		go(4800);
		for (int k = 0; k < 480; k++) {
			b.c.apart = 1.f - k / 479.f;
			go(100);
		}
		b.c.apart = 1.f;
		go(9600);
		b.c.heads = 3;
		go(9600);
		b.c.apart = 0.3f;
		go(9600);
		b.c.heads = 1;
		go(4800);
		check(jump < 0.5f && b.finite, f("heads brought in, moved and taken away as it plays: OUT never leaps (%.2f V between two samples at most, of a 5 V hum)", jump));
		bool same = true;
		for (int i = 0; i < n; i++) {
			b.step();
			twin.step();
			same = same && b.s.outL == twin.s.outL && b.s.shedL == twin.s.shedL;
		}
		check(same && b.lp.heads() == 1, "and back at one head it is as if there had only ever been one");
		// a new tape: the heads are set out for it
		b.c.heads = 2;
		b.c.apart = 1.f;
		b.run(4800);
		std::vector<float> shorter(hum.begin(), hum.begin() + n / 2);
		Reel next = reelWith(shorter, std::vector<float>(n / 480, 1.f));
		b.lp.put(next);
		b.run(1000);
		const double apart = std::fmod(b.lp.position() - b.lp.headAt(1) + n / 2, (double) n / 2);
		check(std::fabs(apart - n / 4) < 1e-6, f("on a new tape the heads are set out for its length: %.0f samples apart on %.0f", apart, n / 2));
	}
}

// ---------------------------------------------------------------- the clock

TEST(rec_on_the_beat) {
	const int GRACE = 48;
	Beat beat;
	check(beat.step(false, true, false, false, GRACE) && !beat.held(), "with no clock a press of REC is done at once");
	beat.step(true, false, true, false, GRACE);
	for (int i = 0; i < 100; i++)
		beat.step(true, false, false, false, GRACE);
	check(!beat.step(true, true, false, false, GRACE) && beat.held(), "with one it waits");
	check(!beat.step(true, false, false, false, GRACE) && beat.step(true, false, true, false, GRACE) && !beat.held(), "for the next beat");
	check(!beat.step(true, false, false, true, GRACE) && !beat.step(true, false, true, true, GRACE), "and that beat only");
	for (int i = 0; i < 100; i++)
		beat.step(true, false, false, true, GRACE);
	beat.step(true, true, false, true, GRACE);
	check(!beat.step(true, true, false, true, GRACE) && !beat.held() && !beat.step(true, false, true, true, GRACE), "a second press before the beat takes the first back");
	for (int i = 0; i < 100; i++)
		beat.step(true, false, false, true, GRACE);
	beat.step(true, true, false, true, GRACE);
	check(beat.held() && beat.step(false, false, false, true, GRACE) && !beat.held(), "and with the clock taken away a press that was waiting is done at once");

	// as the module uses it: a beat every quarter second, REC pressed at these samples
	const int BEAT = 12000;
	struct Made {
		long began = -1, closed = -1;
		int length = 0;
		std::vector<long> ends;
	};
	auto loop = [&](long first, long second) {
		Made made;
		Bench b;
		Beat wait;
		bool was = false;
		for (long i = 0; i < 200000; i++) {
			if (wait.step(true, i == first || i == second, i % BEAT == 0, b.lp.recording(), GRACE))
				b.lp.rec(b.c);
			b.step(1.f + i % 7);
			if (b.s.recording && !was)
				made.began = i;
			if (!b.s.recording && was)
				made.closed = i;
			was = b.s.recording;
			if (b.s.end)
				made.ends.push_back(i);
		}
		made.length = b.lp.length();
		return made;
	};
	Made m = loop(5000, 40000);
	check(m.began == BEAT, f("REC pressed between beats starts the tape on the next: at %.0f", m.began));
	check(m.closed == 4 * BEAT && m.length == 3 * BEAT, f("and pressed again closes it on one: the loop is %.0f samples, three beats", m.length));
	bool on = m.ends.size() == 4;
	for (long e : m.ends)
		on = on && (e + 1) % BEAT == 0;
	check(on, f("so it comes round on the beat from then on: %.0f times", m.ends.size()));
	m = loop(BEAT + 3, 4 * BEAT + 3);
	check(m.began == BEAT + 3 && m.length == 3 * BEAT, f("a press three samples after a beat is that beat's: the tape starts at once (%.0f), and is whole beats long (%.0f)", m.began, m.length));
	m = loop(BEAT + 3, 40000);
	check(m.began == BEAT + 3 && m.closed == 4 * BEAT + 3 && m.length == 3 * BEAT, f("a tape started three samples late is closed three samples after its beat: at %.0f, %.0f long", m.closed, m.length));
	m = loop(BEAT + 100, 40000);
	check(m.began == 2 * BEAT && m.length == 2 * BEAT, f("a press a hundred samples after a beat waits for the next: the tape starts at %.0f", m.began));
	m = loop(5000, 4 * BEAT + 2);
	check(m.began == BEAT && m.length == 3 * BEAT + 2, f("a tape started on its beat and closed two samples after one is as much too long: %.0f", m.length));
}

TEST(cost_of_the_rest) {
	Bench b;
	b.record(noiseOf(480000, 76));
	b.c.wear = 0.7f;
	b.c.spread = 0.5f;
	b.c.dust = 0.5f;
	b.c.wow = 0.5f;
	b.c.drag = 1.f;
	b.c.heads = 4;
	b.c.apart = 0.7f;
	b.c.grain = 3;
	b.c.dub = true;
	g_seed = 77;
	const int n = 48000 * 10;
	float sum = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < n; i++) {
		b.step(dice(), dice());
		sum += b.s.outL;
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / n;
	std::printf("  (the same with four heads, DRAG at full and another grain: %.0f ns a sample, %.2f%% of one core at 48 kHz)\n", each * 1e9, each * 48000 * 100);
	check(std::isfinite(sum) && b.finite && each * 48000 < 0.05, "four heads and the drag cost little");
}

int main() {
	RUN(a_loop_as_it_went_in);
	RUN(the_seam);
	RUN(lengths);
	RUN(a_new_recording_over_an_old_loop);
	RUN(laws);
	RUN(wear_by_the_pass);
	RUN(what_goes_first);
	RUN(spread);
	RUN(held_and_shed_make_the_tape);
	RUN(a_worn_flake);
	RUN(the_numbers_and_gates);
	RUN(mending);
	RUN(dubbing);
	RUN(speed_and_reverse);
	RUN(thru);
	RUN(wow_and_flutter);
	RUN(mending_by_parts);
	RUN(wear_run_backwards);
	RUN(another_grain);
	RUN(drag);
	RUN(more_heads_than_one);
	RUN(rec_on_the_beat);
	RUN(rates_and_reels);
	RUN(lives);
	RUN(nothing_goes_wrong);
	RUN(cost);
	RUN(cost_of_the_rest);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
