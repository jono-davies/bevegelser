// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Æðm's choir, checked by numbers against what the manual says of it.
#include "../src/aethm/Choir.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

using namespace aethm;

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
	Choir choir;
	Controls c;
	PartIn in[PARTS];
	Output o;
	float rate;
	std::vector<float> rec[PARTS], left, right;
	bool keep = false, finite = true;
	int gasps = 0;
	Rig(float sampleRate = 48000.f, uint32_t seed = 7) : rate(sampleRate) {
		choir.setRate(rate);
		choir.reset(seed);
	}
	void sing(int part, float volts, float gate = 10.f) {
		in[part].patched = true;
		in[part].volts = volts;
		in[part].gate = gate;
	}
	void rest(int part) { in[part].gate = 0.f; }
	void step() {
		choir.process(c, in, o);
		finite = finite && std::isfinite(o.left) && std::isfinite(o.right) && std::isfinite(o.air) && std::isfinite(o.flat);
		gasps += o.gasp;
		if (keep) {
			for (int p = 0; p < PARTS; p++)
				rec[p].push_back(o.part[p]);
			left.push_back(o.left);
			right.push_back(o.right);
		}
	}
	void run(double seconds) {
		for (long i = 0; i < (long) (seconds * rate + 0.5); i++)
			step();
	}
	void forget() {
		for (int p = 0; p < PARTS; p++)
			rec[p].clear();
		left.clear();
		right.clear();
	}
	// one singer, on the note, steady
	void solo() {
		c.singers = 1;
		c.scatter = 0.f;
		c.vibrato = 0.f;
		c.entry = 0.f;
		c.lungs = 40.f;
		c.breath = 0.f;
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
// the size of the part of a sound at one frequency
static float partAt(const std::vector<float>& v, float hz, float rate, size_t from = 0) {
	double re = 0, im = 0;
	const double w = 2.0 * M_PI * hz / rate;
	const size_t n = v.size() - from;
	for (size_t i = 0; i < n; i++) {
		const double window = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double) i / (double) n);
		re += window * v[from + i] * std::cos(w * (double) i);
		im += window * v[from + i] * std::sin(w * (double) i);
	}
	return (float) (4.0 * std::sqrt(re * re + im * im) / (double) n);
}
// the pitch of a steady sound known to be near `about`, from how well it matches itself twenty rounds later
static float pitchOf(const std::vector<float>& v, float about, float rate, size_t from) {
	const double round = 20.0 * rate / about;
	const int low = (int) (round * 0.97), high = (int) (round * 1.03);
	const size_t n = v.size() - from - (size_t) high - 2;
	std::vector<double> match((size_t) (high - low + 1));
	for (int lag = low; lag <= high; lag++) {
		double s = 0;
		for (size_t i = 0; i < n; i += 3)
			s += (double) v[from + i] * v[from + i + (size_t) lag];
		match[(size_t) (lag - low)] = s;
	}
	size_t best = 1;
	for (size_t i = 1; i + 1 < match.size(); i++)
		if (match[i] > match[best])
			best = i;
	const double a = match[best - 1], b = match[best], c = match[best + 1];
	const double fine = (a - c) / (2.0 * (a - 2.0 * b + c));
	return (float) (20.0 * rate / ((double) low + (double) best + fine));
}
static float cents(float hz, float against) { return 1200.f * std::log2(hz / against); }
static float spreadOf(const Choir& choir, int part, int n) {
	double sum = 0, square = 0;
	for (int k = 0; k < n; k++) {
		const float v = choir.seen(part, k).cents;
		sum += v;
		square += (double) v * v;
	}
	const double mean = sum / n;
	return (float) std::sqrt(std::max(0.0, square / n - mean * mean));
}

// ------------------------------------------------------------------ the figures

TEST(the_vowels_table) {
	Mouth m;
	mouthFor(3.f, 0.f, m);
	CHECK(m.hz[0] == 600.f && m.hz[1] == 1040.f && m.hz[4] == 2750.f && m.db[1] == -7.f && m.wide[0] == 60.f);
	mouthFor(3.f, 1.f, m);
	CHECK(m.hz[0] == 800.f && m.hz[1] == 1150.f && m.hz[2] == 2900.f && m.db[2] == -32.f && m.wide[4] == 140.f);
	mouthFor(5.f, 0.f, m);
	CHECK(m.hz[0] == 250.f && m.hz[1] == 1750.f && m.db[1] == -30.f);
	mouthFor(1.f, 1.f, m);
	CHECK(m.hz[0] == 325.f && m.hz[1] == 700.f && m.wide[2] == 170.f);
	mouthFor(2.f, 0.f, m);
	CHECK(m.hz[0] == 400.f && m.hz[1] == 750.f);
	mouthFor(4.f, 1.f, m);
	CHECK(m.hz[0] == 350.f && m.hz[1] == 2000.f);
	// between two vowels and between two throats the figures lie between
	mouthFor(3.5f, 0.5f, m);
	CHECK(m.hz[0] > 350.f && m.hz[0] < 800.f && m.hz[1] > 1040.f && m.hz[1] < 2000.f && m.db[1] < -6.f && m.db[1] > -20.f);
	// the hum has little but its lowest resonance
	mouthFor(0.f, 0.3f, m);
	CHECK(m.hz[0] > 240.f && m.hz[0] < 290.f && m.db[1] <= -30.f && m.db[2] <= -38.f);
	// out of range is the nearest end, not a fault
	mouthFor(-3.f, 7.f, m);
	CHECK(m.hz[0] == 280.f);
	mouthFor(99.f, -1.f, m);
	CHECK(m.hz[0] == 250.f && m.hz[1] == 1750.f);
	// a singer opens the mouth on a high note: the lowest resonance is never under the note
	mouthFor(1.f, 1.f, 1.f, 262.f, m);
	CHECK(m.hz[0] == 325.f && m.hz[1] == 700.f);
	mouthFor(1.f, 1.f, 1.f, 880.f, m);
	CHECK(m.hz[0] == 880.f && std::fabs(m.hz[1] - 1144.f) < 0.01f && m.hz[2] == 2700.f);
	mouthFor(3.f, 0.f, 1.5f, 100.f, m);
	CHECK(std::fabs(m.hz[0] - 900.f) < 0.01f && std::fabs(m.hz[4] - 4125.f) < 0.01f);
	CHECK(std::strcmp(vowelName(0.f), "HUM") == 0 && std::strcmp(vowelName(1.2f), "OO") == 0 && std::strcmp(vowelName(2.6f), "AH") == 0 && std::strcmp(vowelName(5.f), "EE") == 0 && std::strcmp(vowelName(4.4f), "EH") == 0);
	CHECK(smallFor(-1.f) == 0.f && smallFor(-3.f) == 0.f && smallFor(1.f) == 1.f && smallFor(0.f) == 0.5f);
	CHECK_NEAR(lungsOf(0.f), 3.0, 1e-4);
	CHECK_NEAR(lungsOf(1.f), 40.0, 1e-3);
	CHECK_NEAR(lungsOf(0.535f), 12.0, 0.1);
	CHECK_NEAR(listenOf(0.f), 0.03, 1e-5);
	CHECK_NEAR(listenOf(1.f), 10.0, 1e-3);
	CHECK_NEAR(listenOf(0.413f), 0.33, 0.01);
	CHECK_NEAR(throatOf(0.f), 0.6, 1e-5);
	CHECK_NEAR(throatOf(1.f), 1.6, 1e-4);
	CHECK_NEAR(throatOf(0.5208f), 1.0, 0.002);
	CHECK(soft(3.f) == 3.f && soft(-6.f) == -6.f && soft(8.f) < 8.f && soft(8.f) > 7.f && soft(1000.f) <= 10.f && soft(-1000.f) >= -10.f);
	float nan = std::nanf("");
	CHECK(soft(nan) == 0.f);
}

TEST(silence) {
	Rig g;
	g.keep = true;
	g.run(0.5);
	check(peak(g.left) == 0.f && peak(g.right) == 0.f && g.o.air == 10.f && g.o.flat == 0.f, "with nothing patched there is nothing, and the lungs are full");
	g.in[0].patched = true;
	g.run(0.5);
	check(peak(g.left) == 0.f, "a part whose gate is low is silent");
	// a gate with no cable is no gate
	g.in[1].gate = 10.f;
	g.run(0.5);
	check(peak(g.rec[1]) == 0.f, "a part with no gate cable is silent whatever is at it");
}

// ------------------------------------------------------------------ one singer

TEST(a_singer_is_at_the_note) {
	for (float volts : {-2.f, -1.f, 0.f, 0.5f, 1.f, 1.75f}) {
		Rig g;
		g.solo();
		g.sing(0, volts);
		g.run(0.5);
		g.keep = true;
		g.run(1.5);
		const float want = C4 * std::exp2(volts), had = g.choir.seen(0, 0).hz, heard = pitchOf(g.rec[0], want, g.rate, 0);
		check(std::fabs(cents(had, want)) < 0.5f, f("at %g V the singer is at %.2f Hz (%.2f cents off)", volts, had, cents(had, want)));
		check(std::fabs(cents(heard, want)) < 2.f, f("and is heard there (%.2f Hz, %.2f cents off)", heard, cents(heard, want)));
	}
}

static std::vector<float> harmonics(float volts, float vowel, float throat, int count, float loud = 0.75f) {
	Rig g;
	g.solo();
	g.c.vowel = vowel;
	g.c.throat = throat;
	g.c.loud = loud;
	g.sing(0, volts);
	g.run(0.6);
	g.keep = true;
	g.run(1.0);
	std::vector<float> h;
	const float hz = C4 * std::exp2(volts);
	for (int k = 1; k <= count; k++)
		h.push_back(k * hz < 0.45f * g.rate ? partAt(g.rec[0], k * hz, g.rate) : 0.f);
	return h;
}
static int strongest(const std::vector<float>& h, int from, int to) {
	int best = from;
	for (int k = from; k <= to && k <= (int) h.size(); k++)
		if (h[(size_t) (k - 1)] > h[(size_t) (best - 1)])
			best = k;
	return best;
}

TEST(each_vowel_has_its_resonances) {
	// a low note (65 Hz), so the harmonics are close enough together to draw the mouth. The one singer has the first
	// throat, which is 0.955 of the usual size.
	const float hz = C4 * 0.25f, size = 0.955f;
	static const char* const NAMES[6] = {"HUM", "OO", "OH", "AH", "EH", "EE"};
	for (int v = 1; v <= 5; v++) {
		Mouth m;
		mouthFor((float) v, 0.f, m);
		const std::vector<float> h = harmonics(-2.f, (float) v, 1.f, 60);
		const int first = strongest(h, 2, 60);
		check(std::fabs(first * hz - m.hz[0] * size) < 1.6f * hz, f("%s on a low note is strongest at %.0f Hz, where its first resonance is (%.0f)", NAMES[v], first * hz, m.hz[0] * size));
		// the second resonance stands up out of what is round it (where it is well clear of the first)
		if (m.hz[1] > 2.f * m.hz[0]) {
			const int about = (int) (m.hz[1] * size / hz + 0.5f);
			const int second = strongest(h, about - 3, about + 3);
			float between = h[(size_t) first];
			for (int k = first + 1; k < second; k++)
				between = std::min(between, h[(size_t) (k - 1)]);
			check(std::abs(second - about) <= 2 && h[(size_t) (second - 1)] > 1.5f * between, f("%s has a second peak at %.0f Hz (its second resonance is at %.0f)", NAMES[v], second * hz, m.hz[1] * size));
		}
	}
	// THROAT moves them in proportion
	const std::vector<float> usual = harmonics(-2.f, 3.f, 1.f, 60), small = harmonics(-2.f, 3.f, 1.5f, 60), large = harmonics(-2.f, 3.f, 0.7f, 60);
	const int a = strongest(usual, 2, 60), b = strongest(small, 2, 60), c = strongest(large, 2, 60);
	check(std::fabs((float) b / a - 1.5f) < 0.2f && std::fabs((float) c / a - 0.7f) < 0.15f, f("THROAT at 1.5 and 0.7 moves AH's peak from %.0f Hz to %.0f and %.0f", a * hz, b * hz, c * hz));
	// the hum is nearly all at the bottom
	const std::vector<float> hum = harmonics(-2.f, 0.f, 1.f, 60), ah = harmonics(-2.f, 3.f, 1.f, 60);
	auto over = [&](const std::vector<float>& h) {
		double lowPart = 0, highPart = 0;
		for (int k = 1; k <= 60; k++)
			(k * hz < 700.f ? lowPart : highPart) += (double) h[(size_t) (k - 1)] * h[(size_t) (k - 1)];
		return (float) (highPart / (lowPart + highPart));
	};
	check(over(hum) < 0.02f && over(ah) > 5.f * over(hum), f("a hum has %.2f%% of itself over 700 Hz, AH %.1f%%", 100.f * over(hum), 100.f * over(ah)));
}

TEST(a_high_note_and_its_vowel) {
	// how unlike two vowels are, as the spread of the differences in level of their harmonics under 5 kHz
	auto unlike = [&](float volts, float one, float other) {
		const float hz = C4 * std::exp2(volts);
		const int count = (int) (5000.f / hz);
		const std::vector<float> a = harmonics(volts, one, 1.f, count), b = harmonics(volts, other, 1.f, count);
		double sum = 0, square = 0;
		for (int k = 0; k < count; k++) {
			const double d = 20.0 * std::log10((a[(size_t) k] + 1e-6) / (b[(size_t) k] + 1e-6));
			sum += d;
			square += d * d;
		}
		return (float) std::sqrt(std::max(0.0, square / count - (sum / count) * (sum / count)));
	};
	const float low = unlike(-2.f, 3.f, 1.f), high = unlike(1.75f, 3.f, 1.f), low2 = unlike(-2.f, 2.f, 1.f), high2 = unlike(1.75f, 2.f, 1.f);
	std::printf("  (AH against OO: %.1f dB unlike on a low note, %.1f dB near the top; OH against OO: %.1f and %.1f)\n", low, high, low2, high2);
	check(low > 6.f, "two vowels on a low note are plainly unlike");
}

TEST(loud_and_soft) {
	auto sung = [&](float gate, float loud, float& bright) {
		Rig g;
		g.solo();
		g.c.loud = loud;
		g.sing(0, -1.f, gate);
		g.run(0.6);
		g.keep = true;
		g.run(1.0);
		const float hz = C4 * 0.5f;
		double lowPart = 0, highPart = 0;
		for (int k = 1; k <= 40; k++) {
			const float a = partAt(g.rec[0], k * hz, g.rate);
			(k * hz < 1500.f ? lowPart : highPart) += (double) a * a;
		}
		bright = (float) (highPart / (lowPart + highPart));
		return rms(g.rec[0]);
	};
	float b10, b5, b1, bSoft;
	const float full = sung(10.f, 1.f, b10), half = sung(5.f, 1.f, b5), least = sung(1.f, 1.f, b1), knob = sung(10.f, 0.5f, bSoft);
	std::printf("  (a singer at full voice: %.2f V rms, %.0f%% of it over 1.5 kHz; with a 5 V gate %.2f V and %.0f%%; with a 1 V gate %.2f V and %.1f%%)\n", full, 100 * b10, half, 100 * b5, least, 100 * b1);
	check(half < 0.7f * full && half > 0.25f * full && least < 0.5f * half && least > 0.02f * full, "the height of the gate is how hard the part sings: 5 V about half, 1 V the softest");
	check(b5 < 0.8f * b10 && b1 < 0.5f * b5, "and softer is duller");
	check(std::fabs(knob - half) < 0.03f * full, "LOUD at half with a 10 V gate is a 5 V gate with LOUD at full");
	// the gate is high from 1 V and low again at 0.1 V
	Rig g;
	g.solo();
	g.sing(0, 0.f, 0.9f);
	g.run(0.3);
	CHECK(!g.choir.sings(0));
	g.in[0].gate = 1.f;
	g.run(0.01);
	CHECK(g.choir.sings(0));
	g.in[0].gate = 0.2f;
	g.run(0.01);
	CHECK(g.choir.sings(0));
	g.in[0].gate = 0.05f;
	g.run(0.01);
	CHECK(!g.choir.sings(0));
}

// ------------------------------------------------------------------ many singers

TEST(scatter) {
	for (float scatter : {0.f, 15.f, 30.f, 60.f}) {
		Rig g;
		g.c.singers = 16;
		g.c.scatter = scatter;
		g.c.listen = 0.05f;
		g.c.lungs = 40.f;
		g.c.vibrato = 0.f;
		for (int p = 0; p < PARTS; p++)
			g.sing(p, 0.f);
		g.run(2.0);
		double sum = 0;
		int n = 0;
		for (int i = 0; i < 80; i++) {
			g.run(0.1);
			for (int p = 0; p < PARTS; p++)
				sum += spreadOf(g.choir, p, 16);
			n += PARTS;
		}
		const float spread = (float) (sum / n);
		if (scatter == 0.f)
			check(spread == 0.f, "with SCATTER at nothing every singer is on the note");
		else
			check(spread > 0.7f * scatter && spread < 1.35f * scatter, f("with SCATTER at %g cents the singers of a part are spread %.1f cents apart", scatter, spread));
	}
}

TEST(listen) {
	auto spreadAt = [&](float listen, double after) {
		double sum = 0;
		for (uint32_t seed = 1; seed <= 12; seed++) {
			Rig g(48000.f, seed);
			g.c.singers = 16;
			g.c.scatter = 20.f;
			g.c.listen = listen;
			g.c.vibrato = 0.f;
			g.c.entry = 0.f;
			g.sing(0, 0.f);
			g.run(after);
			sum += spreadOf(g.choir, 0, 16);
		}
		return (float) (sum / 12);
	};
	const float atOnce = spreadAt(0.3f, 0.02), later = spreadAt(0.3f, 1.5), slow = spreadAt(8.f, 1.5), quick = spreadAt(0.03f, 0.15);
	std::printf("  (SCATTER 20: spread %.1f cents as a note begins, %.1f after 1.5 s with LISTEN at 0.3 s, %.1f with LISTEN at 8 s; %.1f after 0.15 s with LISTEN at 0.03 s)\n", atOnce, later, slow, quick);
	check(atOnce > 1.4f * later, "the singers land wide of a new note and close in");
	check(slow > 1.25f * later, "slowly when LISTEN is long");
	check(quick < 1.15f * later, "and at once when it is short");
	// a note that moves while the gate is high scatters them again, less
	Rig g;
	g.c.singers = 16;
	g.c.scatter = 20.f;
	g.c.listen = 0.3f;
	g.c.vibrato = 0.f;
	g.sing(0, 0.f);
	g.run(3.0);
	const float settled = spreadOf(g.choir, 0, 16);
	g.in[0].volts = 0.25f;
	g.run(0.02);
	const float after = spreadOf(g.choir, 0, 16);
	g.run(0.6);
	bool arrived = true, held = true;
	for (int k = 0; k < 16; k++) {
		const Seen s = g.choir.seen(0, k);
		arrived = arrived && std::fabs(cents(s.hz, C4 * std::exp2(0.25f)) - s.cents) < 3.f;
		held = held && s.level > 0.35f;
	}
	check(after > 1.2f * settled, f("a new note under a held gate scatters them again (%.1f cents from %.1f)", after, settled));
	check(arrived && held, "and they slide to it without stopping");
}

TEST(vibrato) {
	Rig g;
	g.solo();
	g.c.vibrato = 50.f;
	g.sing(0, 0.f);
	float early = 0.f;
	for (int i = 0; i < 200; i++) {
		g.run(0.001);
		early = std::max(early, std::fabs(cents(g.choir.seen(0, 0).hz, C4)));
	}
	g.run(1.3);
	float most = -999.f, least = 999.f, last = 0.f;
	int crossings = 0;
	for (int i = 0; i < 4000; i++) {
		g.run(0.001);
		const float v = cents(g.choir.seen(0, 0).hz, C4);
		most = std::max(most, v);
		least = std::min(least, v);
		crossings += (i > 0 && last < 0.f && v >= 0.f);
		last = v;
	}
	check(early < 2.f, f("a note begins without vibrato (%.2f cents in its first fifth of a second)", early));
	check(most > 28.f && most < 68.f && std::fabs(most + least) < 6.f, f("VIBRATO at 50 cents shakes the singer %.0f cents either way (each has their own share of it)", most));
	check(crossings >= 19 && crossings <= 27, f("%.1f times a second", crossings / 4.f));
	// each singer their own
	Rig many;
	many.c.singers = 16;
	many.c.scatter = 0.f;
	many.c.vibrato = 50.f;
	many.sing(0, 0.f);
	many.run(3.0);
	float low = 999.f, high = -999.f;
	for (int k = 0; k < 16; k++) {
		const float v = cents(many.choir.seen(0, k).hz, C4);
		low = std::min(low, v);
		high = std::max(high, v);
	}
	check(high - low > 30.f, "sixteen singers are not shaking together");
}

TEST(coming_in_and_going_out) {
	auto starts = [&](float entry, float& lastStop) {
		Rig g;
		g.c.singers = 16;
		g.c.entry = entry;
		g.sing(0, 0.f);
		float first = -1.f, last = -1.f;
		bool begun[16] = {};
		for (int i = 0; i < 6000; i++) {
			g.run(0.0001);
			for (int k = 0; k < 16; k++)
				if (!begun[k] && g.choir.seen(0, k).level > 0.f) {
					begun[k] = true;
					if (first < 0.f)
						first = i * 0.0001f;
					last = i * 0.0001f;
				}
		}
		g.run(1.0);
		g.rest(0);
		bool falling[16] = {};
		float firstStop = -1.f;
		lastStop = -1.f;
		float was[16];
		for (int k = 0; k < 16; k++)
			was[k] = g.choir.seen(0, k).level;
		for (int i = 0; i < 6000; i++) {
			g.run(0.0001);
			for (int k = 0; k < 16; k++)
				if (!falling[k] && g.choir.seen(0, k).level < was[k] - 1e-4f) {
					falling[k] = true;
					if (firstStop < 0.f)
						firstStop = i * 0.0001f;
					lastStop = i * 0.0001f;
				}
		}
		lastStop -= firstStop;
		return last - first;
	};
	float stopTight, stopRagged;
	const float tight = starts(0.f, stopTight), ragged = starts(0.15f, stopRagged);
	check(tight < 0.001f && stopTight < 0.001f, f("with ENTRY at nothing sixteen singers start and stop together (within %.1f ms and %.1f ms)", tight * 1000, stopTight * 1000));
	check(ragged > 0.06f && ragged <= 0.151f && stopRagged > 0.03f && stopRagged < 0.1f, f("with ENTRY at 150 ms they start over %.0f ms and stop over %.0f ms", ragged * 1000, stopRagged * 1000));
	// a gate shorter than the raggedness is still sung by everyone
	Rig g;
	g.c.singers = 16;
	g.c.entry = 0.15f;
	g.sing(0, 0.f);
	g.run(0.005);
	g.rest(0);
	bool sang[16] = {};
	for (int i = 0; i < 500; i++) {
		g.run(0.001);
		for (int k = 0; k < 16; k++)
			sang[k] = sang[k] || g.choir.seen(0, k).level > 0.2f;
	}
	int count = 0;
	for (bool b : sang)
		count += b;
	check(count == 16 && g.choir.seen(0, 3).level == 0.f, f("a gate of 5 ms is sung by all sixteen, each in their time, and then they stop (%d)", count));
}

TEST(how_loud_it_is) {
	float rmsOf[3];
	int at = 0;
	for (int singers : {1, 8, 16}) {
		Rig g;
		g.c.singers = singers;
		g.sing(0, -0.25f);
		g.run(1.0);
		g.keep = true;
		g.run(4.0);
		rmsOf[at++] = rms(g.rec[0]);
		std::printf("  (%d singers on one part, as it comes: %.2f V rms, peaks of %.1f V at PART and %.1f V at OUT L)\n", singers, rms(g.rec[0]), peak(g.rec[0]), peak(g.left));
	}
	check(rmsOf[1] > 0.8f && rmsOf[1] < 2.f, "eight singers on a part are a volt or so rms");
	check(rmsOf[2] < 1.6f * rmsOf[0] && rmsOf[2] > 0.5f * rmsOf[0], "one singer and sixteen are about as loud as each other");
	Rig all;
	all.c.singers = 16;
	all.c.loud = 1.f;
	static const float CHORD[4] = {1.f, 0.5833f, 0.25f, -1.f};
	for (int p = 0; p < PARTS; p++)
		all.sing(p, CHORD[p]);
	all.keep = true;
	all.run(5.0);
	std::printf("  (all sixty-four at full voice: %.2f V rms and peaks of %.1f V at OUT L)\n", rms(all.left, 48000), peak(all.left));
	check(all.finite && peak(all.left) <= 10.f && peak(all.right) <= 10.f && rms(all.left, 48000) > 1.2f, "the whole choir at full voice is held under 10 V");
	// the parts are level with each other, high and low
	Rig level;
	level.c.singers = 8;
	for (int p = 0; p < PARTS; p++)
		level.sing(p, CHORD[p]);
	level.run(1.0);
	level.keep = true;
	level.run(4.0);
	float least = 99.f, most = 0.f;
	for (int p = 0; p < PARTS; p++) {
		least = std::min(least, rms(level.rec[p]));
		most = std::max(most, rms(level.rec[p]));
	}
	check(most < 2.6f * least, f("a part two octaves over another is not much louder (%.2f V against %.2f)", most, least));
}

TEST(every_note_is_about_as_loud) {
	// a part of eight, each vowel, over four octaves: the mean of three notes a semitone apart each time
	float least = 99.f, most = 0.f, hum = 0.f, ah = 0.f;
	for (int v = 0; v <= 5; v++)
		for (float volts = -2.f; volts <= 2.01f; volts += 0.5f) {
			double sum = 0;
			long n = 0;
			for (int off = -1; off <= 1; off++) {
				Rig g(48000.f, 3);
				g.c.vowel = (float) v;
				g.sing(0, volts + off / 12.f);
				g.run(0.5);
				g.keep = true;
				g.run(1.5);
				for (float x : g.rec[0])
					sum += (double) x * x;
				n += (long) g.rec[0].size();
			}
			const float level = (float) std::sqrt(sum / n);
			if (v == 0)
				hum += level / 9.f;
			else {
				least = std::min(least, level);
				most = std::max(most, level);
			}
			if (v == 3)
				ah += level / 9.f;
		}
	std::printf("  (a part of eight over four octaves and five vowels: %.2f V rms at the quietest, %.2f V at the loudest; a hum %.2f V against AH's %.2f)\n", least, most, hum, ah);
	check(most < 1.7f * least, "no note or vowel is much louder than another");
	check(hum > 0.4f * ah && hum < 0.8f * ah, "and a hum is quieter than an open mouth");
}

TEST(where_they_stand) {
	auto sides = [&](int part, float width, float& l, float& r) {
		Rig g;
		g.c.singers = 8;
		g.c.width = width;
		g.sing(part, 0.f);
		g.run(0.5);
		g.keep = true;
		g.run(2.0);
		l = rms(g.left);
		r = rms(g.right);
		bool others = true;
		for (int p = 0; p < PARTS; p++)
			if (p != part)
				others = others && peak(g.rec[p]) == 0.f;
		return others && rms(g.rec[part]) > 0.3f;
	};
	float l, r;
	check(sides(0, 1.f, l, r) && l > 2.5f * r, f("the first part stands on the left (%.2f V left, %.2f right) and only its own output has it", l, r));
	check(sides(3, 1.f, l, r) && r > 2.5f * l, "the fourth on the right");
	check(sides(1, 1.f, l, r) && l > 1.15f * r && l < 2.5f * r, "the second left of the middle");
	Rig g;
	g.c.width = 0.f;
	g.sing(0, 0.f);
	g.keep = true;
	g.run(1.0);
	bool same = true;
	for (size_t i = 0; i < g.left.size(); i++)
		same = same && g.left[i] == g.right[i];
	check(same && peak(g.left) > 0.3f, "with WIDTH at nothing both sides are the same");
}

TEST(how_many_sing) {
	Rig g;
	g.c.singers = 16;
	g.sing(0, 0.f);
	g.run(1.0);
	int members = 0;
	for (int k = 0; k < 16; k++)
		members += g.choir.seen(0, k).member && g.choir.seen(0, k).level > 0.3f;
	CHECK_EQ(members, 16);
	g.c.singers = 4;
	g.run(0.6);
	int left = 0, gone = 0;
	for (int k = 0; k < 16; k++) {
		left += g.choir.seen(0, k).member && g.choir.seen(0, k).level > 0.3f;
		gone += !g.choir.seen(0, k).member && g.choir.seen(0, k).level == 0.f;
	}
	check(left == 4 && gone == 12, "turned down to four in the middle of a note, twelve stop and four go on");
	g.c.singers = 99;
	g.run(0.1);
	g.c.singers = -5;
	g.run(0.1);
	CHECK(g.finite && g.choir.seen(0, 0).member && !g.choir.seen(0, 1).member);
}

TEST(more_and_fewer_in_the_middle_of_a_note) {
	// the number of singers may be turned by a voltage while a part sings
	Rig g;
	g.c.singers = 4;
	g.sing(0, 0.f);
	g.run(1.0);
	g.c.singers = 12;
	g.run(0.6);
	int singing = 0;
	for (int k = 0; k < 16; k++)
		singing += g.choir.seen(0, k).member && g.choir.seen(0, k).level > 0.3f;
	check(singing >= 11, f("turned up from four to twelve in the middle of a note, the eight who step in sing (%d are singing)", singing));
	bool near = true;
	for (int k = 4; k < 12; k++)
		near = near && std::fabs(cents(g.choir.seen(0, k).hz, C4)) < 120.f;
	check(near, "and they are on the part's note");

	// one who steps out rests: they come back with their lungs full
	Rig tired;
	tired.c.singers = 8;
	tired.c.lungs = 3.f;
	tired.c.together = 0.f;
	tired.sing(0, 0.f);
	tired.run(2.0);
	tired.c.singers = 1;
	tired.run(1.5);
	bool rested = true;
	for (int k = 1; k < 8; k++)
		rested = rested && tired.choir.seen(0, k).lung > 0.99f && !tired.choir.seen(0, k).breathing;
	check(rested, "those who step out have their breath back a second and a half later");

	// those who go on singing do not jump when the number changes
	Rig one;
	one.solo();
	one.sing(0, 0.f);
	one.run(1.0);
	one.keep = true;
	one.run(0.02);
	const float before = rms(one.rec[0]);
	one.forget();
	one.c.singers = 16;
	one.run(0.02);
	const float after = rms(one.rec[0]);
	one.forget();
	one.run(1.0);
	one.forget();
	one.run(0.5);
	const float settled = rms(one.rec[0]);
	std::printf("  (one singer joined by fifteen in the middle of a note: the fiftieth of a second after is %.0f%% as loud as the one before; sixteen settle at %.2f V rms against the one's %.2f)\n", 100.f * after / before, settled, before);
	check(after > 0.7f * before && after < 1.3f * before, f("one singer joined by fifteen: the fiftieth of a second after is %.0f%% as loud as the one before", 100.f * after / before));
	check(settled > 0.5f * before && settled < 2.f * before, f("and sixteen are about as loud as one was (%.2f V rms against %.2f)", settled, before));

	// swept up and down, fast, for a while
	Rig sweep;
	sweep.sing(0, 0.f);
	sweep.sing(1, 0.5f);
	sweep.keep = true;
	for (int i = 0; i < 4000; i++) {
		sweep.c.singers = 1 + (int) (7.5f + 7.5f * std::sin(0.11f * (float) i));
		sweep.run(0.002);
	}
	check(sweep.finite && peak(sweep.left) < 10.f && rms(sweep.left) > 0.2f, f("the number swept between one and sixteen eight times a second for eight seconds: every output a number, peaks of %.1f V", peak(sweep.left)));
}

// ------------------------------------------------------------------ breath

TEST(a_breath_lasts_what_lungs_says) {
	auto between = [&](float lungs, float loud) {
		Rig g;
		g.c.singers = 16;
		g.c.lungs = lungs;
		g.c.loud = loud;
		g.c.together = 0.f;
		for (int p = 0; p < PARTS; p++)
			g.sing(p, 0.f);
		// time from one breath to the next, over every singer
		std::vector<float> lastAt(64, -1.f);
		std::vector<bool> was(64, false);
		double sum = 0;
		int count = 0;
		for (int i = 0; i < (int) (lungs * 80); i++) {
			g.run(0.1);
			for (int p = 0; p < PARTS; p++)
				for (int k = 0; k < 16; k++) {
					const bool now = g.choir.seen(p, k).breathing;
					const size_t at = (size_t) (p * 16 + k);
					if (now && !was[at]) {
						if (lastAt[at] >= 0.f) {
							sum += i * 0.1f - lastAt[at];
							count++;
						}
						lastAt[at] = i * 0.1f;
					}
					was[at] = now;
				}
		}
		return (float) (sum / std::max(1, count));
	};
	const float six = between(6.f, 1.f), twenty = between(20.f, 1.f), softly = between(6.f, 0.2f);
	std::printf("  (from one breath to the next: %.1f s with LUNGS at 6 s, %.1f s at 20 s; %.1f s at 6 s sung softly)\n", six, twenty, softly);
	check(six > 3.f && six < 6.5f && twenty > 10.f && twenty < 21.f, "a singer breathes when most of a breath is used: between half and all of what LUNGS says");
	check(softly > 1.3f * six, "and a breath lasts longer sung softly");
}

TEST(staggered_breathing) {
	Rig g;
	g.c.singers = 8;
	g.c.together = 0.f;
	g.c.breath = 0.f;
	g.sing(0, 0.f);
	g.run(1.0);
	g.keep = true;
	int most = 0, breaths = 0;
	bool was[8] = {};
	float airLeast = 10.f;
	for (int i = 0; i < 1200; i++) {
		g.run(0.1);
		most = std::max(most, g.choir.breathingIn(0));
		airLeast = std::min(airLeast, g.o.air);
		for (int k = 0; k < 8; k++) {
			const bool now = g.choir.seen(0, k).breathing;
			breaths += now && !was[k];
			was[k] = now;
		}
	}
	// the note never stops: no tenth of a second is much quieter than the rest
	std::vector<float> windows;
	for (size_t at = 0; at + 4800 <= g.rec[0].size(); at += 4800)
		windows.push_back(rms(g.rec[0], at, at + 4800));
	std::vector<float> sorted = windows;
	std::sort(sorted.begin(), sorted.end());
	const float median = sorted[sorted.size() / 2];
	std::printf("  (eight singers holding a note for two minutes, staggered: %d breaths, never more than %d at once; the quietest tenth of a second is %.0f%% of the usual; AIR no lower than %.1f V; %d gasps)\n", breaths, most, 100.f * sorted[0] / median, airLeast, g.gasps);
	check(breaths >= 60 && most <= 2, "with TOGETHER at nothing no more than a quarter of a part breathe at once");
	check(sorted[0] > 0.45f * median, "and a held note never stops");
	check(g.gasps == 0, "nor does GASP fire");
	check(airLeast > 3.f && airLeast < 8.5f, "AIR says how full the lungs are");
	// two singers take turns
	Rig two;
	two.c.singers = 2;
	two.c.lungs = 6.f;
	two.sing(0, 0.f);
	int both = 0;
	for (int i = 0; i < 6000; i++) {
		two.run(0.01);
		both += two.choir.breathingIn(0) == 2;
	}
	check(both == 0, "two singers never breathe at the same time");
}

TEST(breathing_together) {
	Rig g;
	g.c.singers = 8;
	g.c.together = 1.f;
	g.c.lungs = 6.f;
	g.c.breath = 0.f;
	g.sing(0, 0.f);
	g.run(1.0);
	g.keep = true;
	int most = 0;
	for (int i = 0; i < 600; i++) {
		g.run(0.1);
		most = std::max(most, g.choir.breathingIn(0));
	}
	std::vector<float> windows;
	for (size_t at = 0; at + 2400 <= g.rec[0].size(); at += 2400)
		windows.push_back(rms(g.rec[0], at, at + 2400));
	std::vector<float> sorted = windows;
	std::sort(sorted.begin(), sorted.end());
	const float median = sorted[sorted.size() / 2];
	int gaps = 0;
	bool in = false;
	for (float w : windows) {
		const bool quiet = w < 0.1f * median;
		gaps += quiet && !in;
		in = quiet;
	}
	std::printf("  (the same with TOGETHER at full and LUNGS at 6 s, for a minute: all %d breathing at once, %d gaps in the note, %d gasps)\n", most, gaps, g.gasps);
	check(most == 8, "with TOGETHER at full the whole part breathes at once");
	check(gaps >= 8 && gaps <= 20 && std::abs(gaps - g.gasps) <= 1, "the note is broken by gasps at a period LUNGS sets, and GASP fires for each");
	// in the middle: clumps
	Rig mid;
	mid.c.singers = 16;
	mid.c.together = 0.6f;
	mid.c.lungs = 6.f;
	mid.sing(0, 0.f);
	int mostMid = 0, all = 0;
	for (int i = 0; i < 1200; i++) {
		mid.run(0.05);
		mostMid = std::max(mostMid, mid.choir.breathingIn(0));
		all += mid.choir.breathingIn(0) == 16;
	}
	check(mostMid > 5 && all < 20, f("in the middle they breathe in clumps (as many as %d of sixteen at once)", mostMid));
}

TEST(rests_fill_the_lungs) {
	auto lungsAfter = [&](double restFor, float& before) {
		Rig g;
		g.c.singers = 8;
		g.c.lungs = 12.f;
		g.c.entry = 0.f;
		g.sing(0, 0.f);
		g.run(4.0);
		before = g.o.air;
		g.rest(0);
		g.run(restFor);
		return g.o.air;
	};
	float before;
	const float longRest = lungsAfter(0.9, before), shortRest = lungsAfter(0.3, before);
	check(before < 8.f && longRest > 9.9f, f("four seconds of singing leave AIR at %.1f V; a rest of 0.9 s fills it (%.2f V)", before, longRest));
	check(shortRest > before + 0.1f && shortRest < 9.9f, f("a rest of 0.3 s fills it partly (%.2f V)", shortRest));
	// so music with rests in it never runs them out
	Rig g;
	g.c.singers = 8;
	g.c.lungs = 6.f;
	g.sing(0, 0.f);
	int breaths = 0;
	for (int note = 0; note < 20; note++) {
		g.in[0].gate = 10.f;
		for (int i = 0; i < 20; i++) {
			g.run(0.1);
			breaths += g.choir.breathingIn(0);
		}
		g.in[0].gate = 0.f;
		g.run(0.8);
	}
	check(breaths == 0, "notes of two seconds with rests between are sung without a breath in them");
}

TEST(breathe_now) {
	Rig g;
	g.c.singers = 8;
	for (int p = 0; p < PARTS; p++)
		g.sing(p, 0.f);
	g.run(2.0);
	CHECK(g.choir.breathingIn(0) == 0 && g.gasps == 0);
	g.choir.breathe();
	g.run(0.01);
	int count = 0;
	for (int p = 0; p < PARTS; p++)
		count += g.choir.breathingIn(p);
	check(count == 32 && g.gasps == 1, f("BREATHE makes every singer breathe now, and GASP fires once for it (%d breathing, %d gasps)", count, g.gasps));
	g.run(1.2);
	count = 0;
	bool back = true;
	for (int p = 0; p < PARTS; p++) {
		count += g.choir.breathingIn(p);
		for (int k = 0; k < 8; k++)
			back = back && g.choir.seen(p, k).level > 0.8f && g.choir.seen(p, k).lung > 0.85f;
	}
	check(count == 0 && back, "and they come back in with full lungs");
	// singers who are resting are not made to
	Rig r;
	r.in[0].patched = true;
	r.choir.breathe();
	r.run(0.1);
	CHECK(r.choir.breathingIn(0) == 0 && r.gasps == 0);
}

TEST(running_out) {
	// four singers who may only breathe one at a time, and too little breath for that: some come to the end of their lungs
	Rig g;
	g.c.singers = 4;
	g.c.lungs = 3.f;
	g.c.scatter = 0.f;
	g.c.vibrato = 0.f;
	g.c.together = 0.f;
	g.c.loud = 1.f;
	g.sing(0, 0.f);
	int spent = 0;
	bool flatAndQuiet = true;
	for (int i = 0; i < 6000; i++) {
		g.run(0.01);
		for (int k = 0; k < 4; k++) {
			const Seen s = g.choir.seen(0, k);
			if (!s.breathing && s.lung < 0.05f && s.lung > 0.f) {
				spent++;
				flatAndQuiet = flatAndQuiet && s.cents < -12.f && s.level < 0.75f;
			}
			if (!s.breathing && s.lung > 0.3f && s.level > 0.f)
				flatAndQuiet = flatAndQuiet && s.cents == 0.f;
		}
	}
	check(spent > 20, f("with too little breath to take turns, singers come to the end of their lungs (%d times seen)", spent));
	check(flatAndQuiet, "and there they are quieter and flat, and not otherwise");
}

TEST(breath_is_heard) {
	// one singer, breathing: what is in the gap
	auto gap = [&](float breath) {
		Rig g;
		g.c.singers = 1;
		g.c.scatter = 0.f;
		g.c.breath = breath;
		g.c.lungs = 3.f;
		g.sing(0, -1.f);
		g.keep = true;
		double sum = 0;
		long n = 0;
		for (int i = 0; i < 60000; i++) {
			g.run(0.0005);
			const Seen s = g.choir.seen(0, 0);
			if (s.breathing && s.level == 0.f) {
				for (size_t at = g.rec[0].size() - 24; at < g.rec[0].size(); at++)
					sum += (double) g.rec[0][at] * g.rec[0][at];
				n += 24;
			}
		}
		return n ? (float) std::sqrt(sum / n) : -1.f;
	};
	const float none = gap(0.f), some = gap(0.2f), full = gap(1.f);
	std::printf("  (a singer's breath in: %.4f V rms with BREATH at nothing, %.3f V as it comes, %.3f V at full)\n", none, some, full);
	check(none >= 0.f && none < 0.02f, "with BREATH at nothing a breath in is silent");
	check(full > 0.1f && full > 3.f * some && some > 3.f * none, "and turned up it is heard");
	// in the tone: the sound between the harmonics
	auto between = [&](float breath) {
		Rig g;
		g.solo();
		g.c.breath = breath;
		g.sing(0, 0.f);
		g.run(0.6);
		g.keep = true;
		g.run(1.0);
		double airy = 0, tone = 0;
		for (int k = 2; k < 12; k++) {
			airy += partAt(g.rec[0], (k + 0.5f) * C4, g.rate);
			tone += partAt(g.rec[0], k * C4, g.rate);
		}
		return (float) (airy / tone);
	};
	const float clean = between(0.f), airy = between(1.f);
	check(clean < 0.01f && airy > 10.f * clean && airy > 0.02f, f("BREATH puts air in the tone (between the harmonics: %.4f of them at nothing, %.3f at full)", clean, airy));
}

// ------------------------------------------------------------------ tiring

TEST(tiring) {
	Rig g;
	g.solo();
	g.sing(0, 0.f);
	g.run(60.0);
	check(g.choir.tiredness() == 0.f && g.choir.flatCents() == 0.f && g.o.flat == 0.f, "with TIRE at nothing a minute of singing tires nobody");
	// in the middle: about a semitone in two minutes
	Rig mid;
	mid.solo();
	mid.c.tire = 0.5f;
	mid.sing(0, 0.f);
	mid.run(60.0);
	const float halfway = mid.choir.flatCents();
	mid.run(60.0);
	const float sunk = mid.choir.flatCents();
	const Seen s = mid.choir.seen(0, 0);
	std::printf("  (TIRE in the middle: %.0f cents flat after a minute, %.0f after two; FLAT at %.4f V; the singer at %.2f Hz)\n", halfway, sunk, mid.o.flat, s.hz);
	check(std::fabs(sunk - 100.f) < 8.f && halfway > 20.f && halfway < 50.f, "with TIRE in the middle two unbroken minutes sink the choir about a semitone, slowly at first");
	check(std::fabs(mid.o.flat + sunk / 1200.f) < 1e-5f, "FLAT is how far, at 1 V/oct");
	if (s.lung > 0.2f && !s.breathing)
		check(std::fabs(cents(s.hz, C4) + sunk) < 1.f, "and the singer is that far under the note");
	check(mid.choir.tiredness() > 0.95f, "by then they are as tired as they get");
	// NOTE brings the pitch back, and it starts to sink again at once
	mid.choir.giveNote();
	mid.run(0.01);
	check(mid.choir.flatCents() < 0.1f && mid.choir.tiredness() > 0.95f, "NOTE brings the pitch back up at once, and does not rest them");
	mid.run(10.0);
	check(mid.choir.flatCents() > 8.f, f("so they begin to sink again straight away (%.0f cents in ten seconds)", mid.choir.flatCents()));
	// rest
	mid.rest(0);
	mid.run(20.0);
	const float rested = mid.choir.tiredness();
	mid.run(30.0);
	check(rested < 0.6f && rested > 0.3f && mid.choir.tiredness() == 0.f && mid.choir.flatCents() == 0.f, f("rest takes the tiredness away, three times as fast as it came (%.2f after 20 s, none after 50)", rested));
	// at full: twenty seconds, and no further than two semitones
	Rig full;
	full.solo();
	full.c.tire = 1.f;
	full.sing(0, 0.f);
	full.run(20.0);
	const float quickly = full.choir.flatCents();
	full.run(60.0);
	check(std::fabs(quickly - 200.f) < 12.f && full.choir.flatCents() <= 200.f && full.o.flat >= -200.f / 1200.f - 1e-6f, f("with TIRE at full twenty seconds sink it two semitones (%.0f cents), and it goes no further", quickly));
	// a tired choir is wider and shorter of breath
	Rig fresh, weary;
	for (Rig* r : {&fresh, &weary}) {
		r->c.singers = 16;
		r->c.scatter = 20.f;
		r->c.vibrato = 0.f;
		r->c.lungs = 40.f;
		r->sing(0, 0.f);
	}
	weary.c.tire = 1.f;
	double a = 0, b = 0;
	fresh.run(25.0);
	weary.run(25.0);
	for (int i = 0; i < 100; i++) {
		fresh.run(0.1);
		weary.run(0.1);
		a += spreadOf(fresh.choir, 0, 16);
		b += spreadOf(weary.choir, 0, 16);
	}
	check(b > 1.5f * a, f("a tired choir scatters wider (%.0f cents against %.0f)", b / 100, a / 100));
}

// ------------------------------------------------------------------ chance, and care

TEST(chance_and_character) {
	// the same seed is the same performance; another is another
	Rig a(48000.f, 11), b(48000.f, 11), c(48000.f, 12);
	for (Rig* r : {&a, &b, &c}) {
		r->c.singers = 8;
		r->c.scatter = 30.f;
		r->keep = true;
		r->sing(0, 0.f);
		r->run(2.0);
	}
	check(a.rec[0] == b.rec[0], "from the same seed the choir sings the same, sample for sample");
	check(a.rec[0] != c.rec[0], "and from another, otherwise");
	// but each singer is who they are in both: their usual place about the note
	double meanA[16] = {}, meanC[16] = {};
	Rig x(48000.f, 21), y(48000.f, 99);
	for (Rig* r : {&x, &y}) {
		r->c.singers = 16;
		r->c.scatter = 30.f;
		r->c.vibrato = 0.f;
		r->c.lungs = 40.f;
		r->sing(0, 0.f);
		r->run(2.0);
	}
	for (int i = 0; i < 300; i++) {
		x.run(0.1);
		y.run(0.1);
		for (int k = 0; k < 16; k++) {
			meanA[k] += x.choir.seen(0, k).cents / 300.0;
			meanC[k] += y.choir.seen(0, k).cents / 300.0;
		}
	}
	double sa = 0, sc = 0, saa = 0, scc = 0, sac = 0;
	for (int k = 0; k < 16; k++) {
		sa += meanA[k];
		sc += meanC[k];
	}
	for (int k = 0; k < 16; k++) {
		const double da = meanA[k] - sa / 16, dc = meanC[k] - sc / 16;
		saa += da * da;
		scc += dc * dc;
		sac += da * dc;
	}
	const double alike = sac / std::sqrt(saa * scc);
	check(alike > 0.75, f("in two performances each singer keeps their own place about the note (their places agree %.2f)", alike));
}

TEST(whatever_comes_in) {
	for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
		Rig g(rate);
		g.solo();
		g.sing(0, 0.f);
		g.run(0.5);
		g.keep = true;
		g.run(1.5);
		const float heard = pitchOf(g.rec[0], C4, rate, 0);
		check(g.finite && std::fabs(cents(heard, C4)) < 2.f && rms(g.rec[0]) > 0.3f, f("at %g Hz a singer is at the note (%.2f cents off) and %.2f V rms", rate, cents(heard, C4), rms(g.rec[0])));
	}
	// everything turned as far as it goes, and things that are not numbers
	Rig g;
	g.keep = true;
	uint32_t r = 12345;
	auto next = [&]() {
		r = r * 1664525u + 1013904223u;
		return (float) (r >> 8) / 16777216.f;
	};
	const float nan = std::nanf("");
	for (int round = 0; round < 300; round++) {
		g.c.singers = (int) (next() * 40.f) - 10;
		g.c.vowel = next() * 20.f - 5.f;
		g.c.throat = next() * 6.f - 1.f;
		g.c.loud = next() * 4.f - 1.f;
		g.c.scatter = next() * 500.f - 100.f;
		g.c.listen = next() * 30.f - 5.f;
		g.c.vibrato = next() * 900.f - 100.f;
		g.c.entry = next() * 2.f - 0.5f;
		g.c.lungs = next() * 100.f - 20.f;
		g.c.together = next() * 3.f - 1.f;
		g.c.breath = next() * 3.f - 1.f;
		g.c.tire = next() * 3.f - 1.f;
		g.c.width = next() * 3.f - 1.f;
		for (int p = 0; p < PARTS; p++) {
			g.in[p].patched = next() > 0.2f;
			g.in[p].volts = round % 17 == 3 ? nan : next() * 40.f - 20.f;
			g.in[p].gate = round % 13 == 5 ? nan : next() * 30.f - 10.f;
		}
		if (round % 7 == 0)
			g.choir.breathe();
		if (round % 11 == 0)
			g.choir.giveNote();
		g.run(0.05);
	}
	bool held = g.finite && peak(g.left) <= 10.f && peak(g.right) <= 10.f;
	for (int p = 0; p < PARTS; p++)
		held = held && peak(g.rec[p]) <= 10.f;
	check(held && g.o.air >= 0.f && g.o.air <= 10.f && g.o.flat <= 0.f && g.o.flat >= -0.17f, "whatever the controls and the jacks are given, every output is a number within its range");
}

TEST(what_it_costs) {
	for (int singers : {8, 16}) {
		Rig g;
		g.c.singers = singers;
		static const float CHORD[4] = {1.f, 0.5833f, 0.25f, -1.f};
		for (int p = 0; p < PARTS; p++)
			g.sing(p, CHORD[p]);
		g.run(1.0);
		float sink = 0.f;
		const auto start = std::chrono::steady_clock::now();
		for (long i = 0; i < 48000L * 10; i++) {
			g.step();
			sink += g.o.left;
		}
		const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		std::printf("  (four parts of %d singers at 48 kHz: %.2f%% of one core; sum %.0f)\n", singers, 100.0 * seconds / 10.0, sink);
		check(seconds / 10.0 < 0.12, f("four parts of %d cost under 12%% of a core", singers));
	}
	// with every note sliding and the vowel turning all the while
	{
		Rig g;
		g.c.singers = 16;
		g.c.tire = 0.6f;
		for (int p = 0; p < PARTS; p++)
			g.sing(p, 0.f);
		g.run(1.0);
		const auto start = std::chrono::steady_clock::now();
		for (long i = 0; i < 48000L * 10; i++) {
			const float t = (float) i / 48000.f;
			g.c.vowel = 2.5f + 2.5f * std::sin(t * 3.f);
			g.c.throat = 1.f + 0.4f * std::sin(t * 2.3f);
			for (int p = 0; p < PARTS; p++)
				g.in[p].volts = 1.5f * std::sin(t * (0.7f + 0.2f * p));
			g.step();
		}
		const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		std::printf("  (sixty-four singers with every note sliding and the vowel and throat turning: %.2f%% of one core)\n", 100.0 * seconds / 10.0);
		check(g.finite && seconds / 10.0 < 0.15, "everything moving at once costs under 15% of a core");
	}
	Rig idle;
	idle.in[0].patched = true;
	idle.run(1.0);
	const auto start = std::chrono::steady_clock::now();
	for (long i = 0; i < 48000L * 10; i++)
		idle.step();
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (silent: %.2f%% of one core)\n", 100.0 * seconds / 10.0);
	check(seconds / 10.0 < 0.01, "a silent choir costs next to nothing");
}

int main() {
	RUN(the_vowels_table);
	RUN(silence);
	RUN(a_singer_is_at_the_note);
	RUN(each_vowel_has_its_resonances);
	RUN(a_high_note_and_its_vowel);
	RUN(loud_and_soft);
	RUN(scatter);
	RUN(listen);
	RUN(vibrato);
	RUN(coming_in_and_going_out);
	RUN(how_loud_it_is);
	RUN(every_note_is_about_as_loud);
	RUN(where_they_stand);
	RUN(how_many_sing);
	RUN(more_and_fewer_in_the_middle_of_a_note);
	RUN(a_breath_lasts_what_lungs_says);
	RUN(staggered_breathing);
	RUN(breathing_together);
	RUN(rests_fill_the_lungs);
	RUN(breathe_now);
	RUN(running_out);
	RUN(breath_is_heard);
	RUN(tiring);
	RUN(chance_and_character);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("aethm: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
