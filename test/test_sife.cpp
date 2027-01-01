// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sife's sieve, checked by numbers: that what gets through and what does not
// add back to the sound a frame late, that BUDGET lets the loudest partials
// through and no more, what WEIGH, EDGE and GRAIN do to the choice, that a
// sound at SIDE takes budget and is not heard, what a drop leaves and how a
// held moment rings and dies, SPARE and AGAIN, a change of SIZE, and what it
// costs.
#include "../src/sife/Sieve.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

using namespace sife;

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
static const float RATE = 48000.f;
static unsigned int g_seed = 1;
static float noise() {
	g_seed = g_seed * 1664525u + 1013904223u;
	return (float) (g_seed >> 8) / 8388608.f - 1.f;
}
static float sine(double hz, int i, float volts = 5.f) { return volts * (float) std::sin(2. * PI * hz * i / RATE); }
static float saw(double hz, int i, float volts = 5.f) { return volts * (2.f * (float) std::fmod(hz * i / RATE, 1.) - 1.f); }

struct In {
	float l = 0.f, r = 0.f, side = 0.f;
	bool sideThere = false, drop = false;
};
struct Take {
	std::vector<float> inL, inR, keptL, keptR, lostL, lostR, loss;
	int late = 0;
};
static Sieve g_sieve;

// A sieve settled on these knobs' frame, and emptied.
static void ready(const Knobs& k) {
	Heard h;
	for (int i = 0; i < 3 * MOST; i++)
		g_sieve.process(0.f, 0.f, 0.f, false, false, k, h);
	g_sieve.reset();
}
static Take run(const Knobs& k, int len, const std::function<In(int)>& source, const std::function<void(int, Knobs&)>& turn = nullptr) {
	ready(k);
	g_seed = 1;
	Take t;
	Heard h;
	Knobs now = k;
	for (int i = 0; i < len; i++) {
		if (turn)
			turn(i, now);
		const In in = source(i);
		g_sieve.process(in.l, in.r, in.side, in.sideThere, in.drop, now, h);
		t.inL.push_back(in.l);
		t.inR.push_back(in.r);
		t.keptL.push_back(h.keptL);
		t.keptR.push_back(h.keptR);
		t.lostL.push_back(h.lostL);
		t.lostR.push_back(h.lostR);
		t.loss.push_back(h.loss);
	}
	t.late = g_sieve.latency();
	return t;
}
static double rms(const std::vector<float>& v, int from, int to) {
	double s = 0.;
	for (int i = from; i < to; i++)
		s += (double) v[i] * v[i];
	return std::sqrt(s / std::max(1, to - from));
}
static double peak(const std::vector<float>& v, int from, int to) {
	double m = 0.;
	for (int i = from; i < to; i++)
		m = std::max(m, (double) std::fabs(v[i]));
	return m;
}
// How strong one pitch is in a stretch, as the height of a sine.
static double tone(const std::vector<float>& v, int from, int to, double hz) {
	double a = 0., b = 0.;
	for (int i = from; i < to; i++) {
		a += v[i] * std::cos(2. * PI * hz * i / RATE);
		b += v[i] * std::sin(2. * PI * hz * i / RATE);
	}
	return 2. * std::sqrt(a * a + b * b) / (to - from);
}
// How far KEPT and LOST together are from the sound a frame before, at worst, on both sides.
static double apart(const Take& t, int from) {
	double worst = 0.;
	for (int i = std::max(from, t.late); i < (int) t.inL.size(); i++) {
		worst = std::max(worst, (double) std::fabs(t.keptL[i] + t.lostL[i] - t.inL[i - t.late]));
		worst = std::max(worst, (double) std::fabs(t.keptR[i] + t.lostR[i] - t.inR[i - t.late]));
	}
	return worst;
}
static In stereoNoise(int) {
	In in;
	in.l = 3.f * noise();
	in.r = 3.f * noise();
	return in;
}
static const int LEN = 48000;

TEST(the_two_add_up) {
	for (int size = 0; size < SIZES; size++) {
		Knobs k;
		k.size = size;
		k.edge = 0.3f;
		k.grain = 0.4f;
		const Take t = run(k, LEN, stereoNoise);
		check(t.late == 256 << size, f("SIZE %d: the outputs are %d samples late", size, t.late));
		const double worst = apart(t, 0);
		check(worst < 1e-5, f("SIZE %d: what got through and what did not add back to the sound a frame before (off by %.1e V at worst)", size, worst));
		check(rms(t.keptL, t.late, LEN) > 0.1 && rms(t.lostL, t.late, LEN) > 0.1, f("SIZE %d: and both carry sound", size));
	}
}

TEST(budget) {
	Knobs k;
	k.budget = 1.f;
	Take t = run(k, LEN, stereoNoise);
	check(rms(t.lostL, 2048, LEN) < 1e-5 && t.loss[LEN - 1] < 1e-6f && g_sieve.afforded == g_sieve.partials, f("BUDGET at the top: every partial gets through and nothing is lost (%.1e V)", rms(t.lostL, 2048, LEN)));
	check(g_sieve.partials == 1026, f("a frame of 1024 samples has 513 partials a side (%d in all)", g_sieve.partials));
	k.budget = 0.f;
	run(k, 8192, stereoNoise);
	check(g_sieve.afforded == 1, f("BUDGET at the bottom: one partial (%d)", g_sieve.afforded));
	// up the knob: more partials, by an even doubling, and less lost
	int was = 0;
	double lostWas = 1e9, ratioLow = 1e9, ratioHigh = 0.;
	bool rising = true, falling = true;
	for (int step = 0; step <= 10; step++) {
		k.budget = 0.1f * (float) step;
		t = run(k, 24000, [](int i) { In in; in.l = in.r = saw(110., i); return in; });
		const double lost = rms(t.lostL, 4096, 24000);
		rising = rising && g_sieve.afforded > was;
		falling = falling && lost <= lostWas + 1e-6;
		if (step > 0) {
			ratioLow = std::min(ratioLow, (double) g_sieve.afforded / was);
			ratioHigh = std::max(ratioHigh, (double) g_sieve.afforded / was);
		}
		was = g_sieve.afforded;
		lostWas = lost;
	}
	check(rising && falling, "up the knob, more partials get through and less is lost");
	check(ratioLow > 1.7 && ratioHigh < 2.4, f("each tenth of the knob is about twice as many partials (%.2f to %.2f times)", ratioLow, ratioHigh));
	// LOSS is the share of the power that did not get through
	k.budget = 0.4f;
	t = run(k, LEN, stereoNoise);
	const double share = std::pow(rms(t.lostL, 4096, LEN), 2.) / std::pow(rms(t.inL, 0, LEN), 2.);
	double mean = 0.;
	for (int i = 4096; i < LEN; i++)
		mean += t.loss[i];
	mean /= LEN - 4096;
	check(std::fabs(mean - share) < 0.05, f("LOSS is the share of the sound's power that did not get through (%.3f against %.3f measured)", mean, share));
}

TEST(the_loudest_get_through) {
	Knobs k;
	k.budget = 0.26f;
	k.weigh = 0.25f; // every partial counts alike
	const Take t = run(k, LEN, [](int i) { In in; in.l = in.r = sine(220., i) + sine(3000., i, 0.5f); return in; });
	const double keptLow = tone(t.keptL, 8192, LEN, 220.), keptHigh = tone(t.keptL, 8192, LEN, 3000.);
	const double lostLow = tone(t.lostL, 8192, LEN, 220.), lostHigh = tone(t.lostL, 8192, LEN, 3000.);
	check(g_sieve.afforded == 6, f("this BUDGET affords six partials, three a side (%d)", g_sieve.afforded));
	check(keptLow > 4.5 && keptHigh < 0.01, f("a loud low note and a quiet high one: the loud one gets through (%.2f V of 5) and the quiet one does not (%.4f V)", keptLow, keptHigh));
	check(lostHigh > 0.45 && lostLow < 0.5, f("and the quiet one is what is lost (%.3f V of 0.5)", lostHigh));
}

TEST(weigh) {
	Knobs k;
	k.budget = 0.3f;
	double low[3], high[3];
	int n = 0;
	for (float w : {0.f, 0.5f, 1.f}) {
		k.weigh = w;
		const Take t = run(k, LEN, [](int i) { In in; in.l = in.r = saw(110., i); return in; });
		low[n] = tone(t.keptL, 8192, LEN, 110.);
		double top = 0.; // what got through of the harmonics from 8 kHz up
		for (int h = 73; h < 218; h++)
			top += std::pow(tone(t.keptL, 8192, LEN, 110. * h), 2.);
		high[n++] = std::sqrt(top);
	}
	check(low[0] > 2.5 && high[0] < 0.01, f("WEIGH at the bottom: the low partials get through (the saw's first at %.2f V, its top at %.4f V)", low[0], high[0]));
	check(low[2] < 0.01 && high[2] > 0.01, f("WEIGH at the top: the high ones do (%.4f V and %.4f V)", low[2], high[2]));
	check(low[1] > 2.5, f("in the middle a saw keeps its low partials (%.2f V)", low[1]));
}

TEST(edge) {
	Knobs k;
	k.budget = 0.3f;
	double was = 0.;
	bool more = true;
	for (float e : {0.f, 0.5f, 1.f}) {
		k.edge = e;
		const Take t = run(k, LEN, stereoNoise);
		const double kept = rms(t.keptL, 4096, LEN);
		more = more && kept > was * 1.2;
		was = kept;
		check(apart(t, 0) < 1e-5, f("EDGE %.1f: the two still add back to the sound", e));
	}
	check(more, "softer, more of what is under the bar gets through");
}

TEST(grain) {
	Knobs k;
	k.budget = 1.f;
	double lost[3], kept[3];
	int n = 0;
	for (float g : {0.f, 0.5f, 1.f}) {
		k.grain = g;
		const Take t = run(k, LEN, [](int i) { In in; in.l = in.r = saw(110., i); return in; });
		lost[n] = rms(t.lostL, 4096, LEN);
		kept[n++] = rms(t.keptL, 4096, LEN);
		check(apart(t, 0) < 1e-5, f("GRAIN %.1f: the two still add back to the sound", g));
	}
	check(lost[0] < 1e-5 && lost[1] > 0.3 && lost[2] > lost[1] * 1.5, f("coarser, more is lost though every partial gets through (%.1e, %.2f, %.2f V)", lost[0], lost[1], lost[2]));
	check(kept[1] < kept[0] && kept[2] < kept[1], f("and what gets through is never louder for it (%.2f, %.2f, %.2f V)", kept[0], kept[1], kept[2]));
}

TEST(a_sound_at_side) {
	Knobs k;
	k.budget = 0.6f;
	auto with = [](bool there, float loud) {
		return [=](int i) { In in; in.l = in.r = saw(110., i); in.side = loud * noise(); in.sideThere = there; return in; };
	};
	const Take alone = run(k, LEN, with(false, 5.f));
	double was = rms(alone.lostL, 4096, LEN);
	bool more = true;
	for (float s : {0.5f, 1.f, 2.f}) {
		k.side = s;
		const Take t = run(k, LEN, with(true, 2.f));
		const double lost = rms(t.lostL, 4096, LEN);
		more = more && lost > was * 1.05;
		was = lost;
		check(apart(t, 0) < 1e-5, f("SIDE %.1f: the two still add back to the sound at IN", s));
	}
	check(more, "a sound at SIDE takes budget, and the louder it is reckoned the more is lost");
	k.side = 0.f;
	const Take deaf = run(k, LEN, with(true, 2.f));
	check(std::fabs(rms(deaf.lostL, 4096, LEN) - rms(alone.lostL, 4096, LEN)) < 1e-6, "with the SIDE knob at nothing it takes none");
	k.side = 2.f;
	const Take only = run(k, LEN, [](int) { In in; in.side = 5.f * noise(); in.sideThere = true; return in; });
	check(peak(only.keptL, 0, LEN) < 1e-6 && peak(only.lostL, 0, LEN) < 1e-6, "and it is never heard");
	// What it takes is the sound's quietest partials, wherever they are: a low rival puts out a quiet
	// high note and leaves a loud low one.
	k.side = 1.f;
	k.budget = 0.3f;
	k.weigh = 0.25f;
	auto notes = [](bool rival) {
		return [=](int i) { In in; in.l = in.r = sine(220., i) + sine(3000., i, 1.f); in.side = sine(150., i); in.sideThere = rival; return in; };
	};
	const Take none = run(k, LEN, notes(false)), low = run(k, LEN, notes(true));
	const double highAlone = tone(none.keptL, 8192, LEN, 3000.), highWith = tone(low.keptL, 8192, LEN, 3000.), lowWith = tone(low.keptL, 8192, LEN, 220.);
	check(highAlone > 0.5 && highWith < 0.01 && lowWith > 4., f("a low rival puts out the sound's quiet high note (%.2f V to %.4f V) and leaves its loud low one (%.2f V)", highAlone, highWith, lowWith));
}

TEST(the_two_sides_share) {
	Knobs k;
	k.budget = 0.3f;
	const Take both = run(k, LEN, [](int i) { In in; in.l = saw(110., i); in.r = sine(1000., i, 0.3f); return in; });
	const Take one = run(k, LEN, [](int i) { In in; in.r = sine(1000., i, 0.3f); return in; });
	const double shared = tone(both.keptR, 8192, LEN, 1000.), own = tone(one.keptR, 8192, LEN, 1000.);
	check(own > 0.28 && shared < 0.5 * own, f("the two sides share one budget: a quiet right loses to a loud left (%.3f V of it gets through, against %.3f V alone)", shared, own));
}

TEST(a_drop) {
	Knobs k;
	k.budget = 0.5f;
	auto dropped = [](int i) { In in; in.l = in.r = sine(220., i) + sine(3000., i, 0.5f); in.drop = i >= 20000 && i < 30000; return in; };
	const Take t = run(k, LEN, dropped);
	const int a = 22000 + t.late, b = 28000 + t.late;
	check(peak(t.keptL, a, b) < 1e-5, f("while DROP is high nothing gets through (%.1e V)", peak(t.keptL, a, b)));
	check(std::fabs(rms(t.lostL, a, b) - rms(t.inL, 22000, 28000)) < 0.01 && t.loss[25000] == 1.f, "all of the sound is at LOST, and LOSS is full");
	check(std::fabs(rms(t.keptL, 36000, 44000) - rms(t.keptL, 10000, 18000)) < 0.02, "and afterwards it is as it was");
	check(apart(t, 0) < 1e-5, "with a gap the two still add back to the sound");
	// a trigger shorter than a hop still drops a moment
	const Take brief = run(k, LEN, [](int i) { In in; in.l = in.r = sine(220., i); in.drop = i == 20003; return in; });
	double least = 1e9;
	for (int i = 20000; i < 22000; i += 64)
		least = std::min(least, rms(brief.keptL, i, i + 128));
	check(least < 0.75 * rms(brief.keptL, 10000, 18000), f("a drop of one sample is still a drop (the sound dips to %.2f V from %.2f V)", least, rms(brief.keptL, 10000, 18000)));
}

TEST(a_held_moment) {
	Knobs k;
	k.budget = 0.3f;
	k.hold = true;
	const int FROM = 20000, LONG = 48000 * 4;
	auto dropped = [=](int i) { In in; in.l = in.r = sine(220., i) + sine(3000., i, 0.5f); in.drop = i >= FROM; return in; };
	Take t = run(k, LONG, dropped);
	const double before = tone(t.keptL, 8192, 16384, 220.);
	const double soon = tone(t.keptL, FROM + 8192, FROM + 16384, 220.), late = tone(t.keptL, LONG - 16384, LONG - 8192, 220.);
	// a low note's partials drift a hair apart as they turn, so its loudness wavers slowly
	check(soon > 0.97 * before && late > 0.85 * before && late < 1.1 * before, f("FILL at HOLD, FADE at never: the last moment rings on at its pitch, and three seconds on is still there (%.2f, %.2f, %.2f V)", before, soon, late));
	check(rms(t.lostL, FROM + 8192, LONG) > 3.4 && t.loss[LONG - 1] == 1.f, "and the sound that came in meanwhile is all at LOST");
	// FADE: down to a tenth in the time the knob says
	check(std::fabs(fadeTime(0.f) - 0.05f) < 1e-6f && std::fabs(fadeTime(NEVER) - 20.f) < 1e-3f && std::fabs(fadeTime(0.49f) - 1.f) < 0.01f, f("FADE runs from a twentieth of a second to twenty, a second at the middle (%.3f, %.2f, %.2f s)", fadeTime(0.f), fadeTime(0.49f), fadeTime(NEVER)));
	k.fade = 0.49f;
	t = run(k, LONG, dropped);
	const int at = FROM + 1024 + 48000; // a second after the drop reaches the outputs
	const double then = tone(t.keptL, at - 2048, at + 2048, 220.);
	check(then > 0.07 * before && then < 0.14 * before, f("FADE at a second: a second on it is down to a tenth (%.3f of what it was)", then / before));
	k.fade = 0.f;
	t = run(k, LONG, dropped);
	check(peak(t.keptL, FROM + 1024 + 14400, LONG) < 1e-3 * before, "FADE at the bottom: gone in a third of a second");
	// after the drop the sound comes back
	k.fade = 1.f;
	t = run(k, LEN, [](int i) { In in; in.l = in.r = sine(220., i); in.drop = i >= 20000 && i < 30000; return in; });
	check(std::fabs(rms(t.keptL, 36000, 44000) - rms(t.keptL, 10000, 18000)) < 0.02 && peak(t.keptL, 0, LEN) < 6., "after a held drop the sound is as it was, and nothing is louder for the join");
}

TEST(spare) {
	Knobs k;
	k.budget = 0.3f;
	const Take none = run(k, LEN, stereoNoise);
	k.spare = 0.5f;
	const Take half = run(k, LEN, stereoNoise);
	k.spare = 1.f;
	const Take all = run(k, LEN, stereoNoise);
	check(apart(half, 0) < 1e-5 && apart(all, 0) < 1e-5, "with SPARE the two still add back to the sound");
	check(std::fabs(rms(half.lostL, 4096, LEN) / rms(none.lostL, 4096, LEN) - 0.5) < 0.01, "SPARE half way: half of what did not get through is let through after all");
	double worst = 0.;
	for (int i = all.late; i < LEN; i++)
		worst = std::max(worst, (double) std::fabs(all.keptL[i] - all.inL[i - all.late]));
	check(peak(all.lostL, 0, LEN) < 1e-6 && worst < 1e-5 && all.loss[LEN - 1] == 0.f, "SPARE at the top: KEPT is the whole sound a frame late, and nothing is lost");
}

TEST(again) {
	Knobs k;
	k.budget = 0.5f;
	auto burst = [](int i) { In in; in.l = in.r = i < 12000 ? sine(220., i) + 2.f * noise() : 0.f; return in; };
	const int LONG = 96000;
	Take t = run(k, LONG, burst);
	check(peak(t.keptL, 12000 + 2 * t.late, LONG) < 1e-5, "with AGAIN at nothing, the sound stops a frame after what came in");
	k.again = 0.8f;
	t = run(k, LONG, burst);
	const double first = rms(t.keptL, 14000, 18000), later = rms(t.keptL, 40000, 44000), last = rms(t.keptL, LONG - 4000, LONG);
	check(first > 0.05 && later > 1e-4 && later < first && last < later, f("with AGAIN up, what got through goes round and dies away (%.3f, %.4f, %.5f V)", first, later, last));
	check(MOST_AGAIN < 1.f, "what goes round is always less than what came out");
	// It is sieved again each time round, and what goes round is a frame late, so what rings is what is
	// in step with the frame: a note on the frame's own pitch outlasts the noise about it.
	k.budget = 0.25f;
	t = run(k, LONG, [](int i) { In in; in.l = in.r = i < 12000 ? sine(234.375, i) + 2.f * noise() : 0.f; return in; });
	const double note = tone(t.keptL, 24000, 32000, 234.375), whole = rms(t.keptL, 24000, 32000);
	check(note / std::sqrt(2.) > 0.8 * whole && whole > 1e-3, f("each time round it is sieved again: the tail is mostly the note (%.4f V of %.4f V)", note / std::sqrt(2.), whole));
	// it cannot run away
	k.budget = 1.f;
	k.again = 1.f;
	k.grain = 0.f;
	t = run(k, LONG, [](int i) { In in; in.l = in.r = saw(187.5, i, 10.f); return in; });
	check(peak(t.keptL, 0, LONG) < 100. && rms(t.keptL, LONG - 8000, LONG) < 60., f("a loud sound in step with the frame, AGAIN at the top: held (peak %.0f V)", peak(t.keptL, 0, LONG)));
	std::printf("  (AGAIN at the top with a 10 V saw in step with the frame: peak %.1f V, steady %.1f V)\n", peak(t.keptL, 0, LONG), rms(t.keptL, LONG - 8000, LONG));
	k.grain = 1.f;
	k.edge = 1.f;
	t = run(k, LONG, [](int i) { In in; in.l = in.r = saw(187.5, i, 10.f); return in; });
	check(peak(t.keptL, 0, LONG) < 100., f("and with GRAIN and EDGE at the top (peak %.0f V)", peak(t.keptL, 0, LONG)));
}

TEST(a_change_of_size) {
	Knobs k;
	k.budget = 1.f;
	k.size = 2;
	const Take t = run(k, LEN, [](int i) { In in; in.l = in.r = sine(220., i); return in; }, [](int i, Knobs& now) { now.size = i >= 20000 ? 4 : 2; });
	double jump = 0.;
	for (int i = 1; i < LEN; i++)
		jump = std::max(jump, (double) std::fabs(t.keptL[i] - t.keptL[i - 1]));
	const double own = 5. * 2. * PI * 220. / RATE; // the sine's own largest step
	check(jump < 1.3 * own, f("a turn of SIZE: the largest step from one sample to the next is %.3f V, against the sound's own %.3f V", jump, own));
	bool gap = false;
	for (int i = 20000; i < 30000 && !gap; i++)
		gap = rms(t.keptL, i, i + 256) < 1e-6;
	check(gap && t.late == 4096, "there is a gap, and the outputs are then 4096 samples late");
	double worst = 0.;
	for (int i = 32000; i < LEN; i++)
		worst = std::max(worst, (double) std::fabs(t.keptL[i] - t.inL[i - 4096]));
	check(worst < 1e-5, "and after it the sound is whole again");
}

TEST(any_rate) {
	Knobs k;
	Heard h;
	for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
		g_sieve.setRate(rate);
		ready(k);
		const int want = 1024 * (rate > 170000.f ? 4 : (rate > 85000.f ? 2 : 1));
		double worst = 0.;
		std::vector<float> was;
		g_seed = 3;
		for (int i = 0; i < 40000; i++) {
			const float x = 3.f * noise();
			was.push_back(x);
			g_sieve.process(x, x, 0.f, false, false, k, h);
			if (i >= want)
				worst = std::max(worst, (double) std::fabs(h.keptL + h.lostL - was[i - want]));
		}
		check(g_sieve.latency() == want && worst < 1e-5, f("at %.0f Hz a moment is %d samples (%.1f ms), and the two add back", rate, g_sieve.latency(), 1000. * g_sieve.latency() / rate));
	}
	g_sieve.setRate(RATE);
}

TEST(whatever_comes_in) {
	Knobs k;
	ready(k);
	Heard h;
	bool ok = true;
	g_seed = 9;
	for (int i = 0; i < 300000; i++) {
		k.size = (i / 30000) % SIZES;
		k.budget = (float) (i % 7000) / 7000.f;
		k.grain = (float) (i % 900) / 900.f;
		k.edge = (float) (i % 1300) / 1300.f;
		k.weigh = (float) (i % 1700) / 1700.f;
		k.spare = (float) (i % 2300) / 2300.f;
		k.again = (float) (i % 3100) / 3100.f;
		k.fade = (float) (i % 4100) / 4100.f;
		k.hold = (i / 5000) % 2;
		k.side = (i / 11000) % 2 ? 2.f : -1.f;
		float x = 12.f * noise();
		if (i % 3000 < 5)
			x = 1e30f;
		if (i % 4000 == 7)
			x = NAN;
		if (i % 5000 == 9)
			x = -INFINITY;
		g_sieve.process(x, -x, 12.f * noise(), true, (i / 2500) % 3 == 0, k, h);
		ok = ok && std::isfinite(h.keptL) && std::isfinite(h.keptR) && std::isfinite(h.lostL) && std::isfinite(h.lostR) && std::isfinite(h.loss)
			&& std::fabs(h.keptL) < 1e4f && std::fabs(h.lostL) < 1e4f && h.loss >= 0.f && h.loss <= 1.f;
	}
	check(ok, "every knob thrown about and sound past all bounds: every output a number, and LOSS within its range");
	Knobs odd;
	odd.size = 99;
	odd.budget = -4.f;
	odd.weigh = 7.f;
	odd.edge = -2.f;
	odd.spare = 5.f;
	odd.again = 9.f;
	odd.fade = -1.f;
	const Take t = run(odd, 20000, stereoNoise);
	check(t.late == 4096 && peak(t.keptL, 0, 20000) < 50., "knobs past their ends are held to them");
}

TEST(the_same_every_time) {
	Knobs k;
	k.budget = 0.4f;
	k.again = 0.5f;
	k.grain = 0.3f;
	k.hold = true;
	auto src = [](int i) { In in; in.l = 3.f * noise(); in.r = saw(110., i); in.side = sine(80., i); in.sideThere = true; in.drop = (i / 6000) % 4 == 3; return in; };
	const Take a = run(k, 30000, src), b = run(k, 30000, src);
	bool same = true;
	for (int i = 0; i < 30000; i++)
		same = same && a.keptL[i] == b.keptL[i] && a.lostR[i] == b.lostR[i] && a.loss[i] == b.loss[i];
	check(same, "the same sound and the same knobs give the same outputs, sample for sample");
}

TEST(the_screen) {
	Knobs k;
	k.budget = 0.26f;
	k.weigh = 0.25f;
	run(k, 24000, [](int i) { In in; in.l = in.r = sine(1000., i) + sine(6000., i, 1.f); return in; });
	int top = 0, lostTop = 0;
	for (int b = 0; b < BANDS; b++) {
		if (g_sieve.shownKept[b] > g_sieve.shownKept[top])
			top = b;
		if (g_sieve.shownLost[b] > g_sieve.shownLost[lostTop])
			lostTop = b;
	}
	auto hz = [](int band) { return 2. * std::pow(256., (band + 0.5) / BANDS) * RATE / 1024.; };
	check(std::fabs(std::log2(hz(top) / 1000.)) < 0.25 && g_sieve.shownKept[top] > 3.f, f("the screen's tallest kept band is where the loud note is (%.0f Hz, %.1f V)", hz(top), g_sieve.shownKept[top]));
	check(std::fabs(std::log2(hz(lostTop) / 6000.)) < 0.25, f("and its tallest lost band is where the quiet one is (%.0f Hz)", hz(lostTop)));
}

TEST(what_it_costs) {
	for (int size = 0; size < SIZES; size++) {
		Knobs k;
		k.size = size;
		k.budget = 0.4f;
		k.grain = 0.3f;
		k.edge = 0.5f;
		k.again = 0.4f;
		ready(k);
		Heard h;
		double sink = 0.;
		const auto t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 48000 * 10; i++) {
			const float x = 3.f * noise();
			g_sieve.process(x, -x, x * 0.3f, true, false, k, h);
			sink += h.keptL;
		}
		const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		std::printf("  (SIZE %d: ten seconds of sound in %.3f s: %.2f%% of a core; %.0f)\n", size, took, 100. * took / 10., sink);
		check(took / 10. < 0.03, f("SIZE %d costs under 3%% of a core (%.2f%%)", size, 100. * took / 10.));
	}
}

int main() {
	g_sieve.setRate(RATE);
	RUN(the_two_add_up);
	RUN(budget);
	RUN(the_loudest_get_through);
	RUN(weigh);
	RUN(edge);
	RUN(grain);
	RUN(a_sound_at_side);
	RUN(the_two_sides_share);
	RUN(a_drop);
	RUN(a_held_moment);
	RUN(spare);
	RUN(again);
	RUN(a_change_of_size);
	RUN(any_rate);
	RUN(whatever_comes_in);
	RUN(the_same_every_time);
	RUN(the_screen);
	RUN(what_it_costs);
	std::printf("sife: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
