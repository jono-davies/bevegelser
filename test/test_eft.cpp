// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Eft's engine (src/eft/): the ladder, the line and the other
// parts, and the four echoes made of them. No Rack code. Build and run with
// `make -C test eft`.
#include "../src/eft/Echoes.hpp"
#include "../src/eft/Ladder.hpp"
#include "../src/eft/Parts.hpp"
#include "../src/wanian/Wanian.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace eft;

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
static const float C4 = 261.6256f;
static float hzOf(float volts) { return C4 * std::pow(2.f, volts); }

struct Bench {
	Echoes e;
	Controls c;
	Input in;
	Output o;
	float rate;
	bool keep = true, finite = true;
	float most = 0.f;
	long n = 0;
	std::vector<float> echo[ECHOES], pitch[ECHOES], left, right, send, sent;
	std::vector<char> gate[ECHOES], waiting;

	Bench(float sampleRate = RATE) : rate(sampleRate) {
		e.setRate(rate);
		c.round = false;
		c.repeats = 1.f;
		c.key.step = 0.f;
	}
	int at(double seconds) const { return (int) (seconds * (double) rate + 0.5); }
	void step(float l, float r) {
		in.left = l;
		in.right = r;
		e.process(c, in, o);
		n++;
		finite = finite && std::isfinite(o.left) && std::isfinite(o.right) && std::isfinite(o.send) && std::isfinite(o.supply);
		for (int k = 0; k < ECHOES; k++) {
			finite = finite && std::isfinite(o.echo[k]) && std::isfinite(o.pitch[k]);
			most = std::max(most, std::fabs(o.echo[k]));
		}
		if (!keep)
			return;
		for (int k = 0; k < ECHOES; k++) {
			echo[k].push_back(o.echo[k]);
			pitch[k].push_back(o.pitch[k]);
			gate[k].push_back(o.gate[k] ? 1 : 0);
		}
		left.push_back(o.left);
		right.push_back(o.right);
		send.push_back(o.send);
		sent.push_back(l);
		waiting.push_back(o.waiting ? 1 : 0);
	}
	void step(float x = 0.f) { step(x, x); }
	void quiet(double seconds) {
		for (int i = 0, m = at(seconds); i < m; i++)
			step(0.f);
	}
	// a tone for so long, its phase going on from call to call
	double turns = 0.0;
	void tone(double seconds, float hz, float volts = 5.f) {
		for (int i = 0, m = at(seconds); i < m; i++) {
			step(volts * (float) std::sin(2.0 * PI * turns));
			turns += (double) hz / (double) rate;
		}
	}
};

static double rms(const std::vector<float>& v, int from, int to) {
	from = std::max(0, from);
	to = std::min((int) v.size(), to);
	double s = 0;
	for (int i = from; i < to; i++)
		s += (double) v[i] * v[i];
	return to > from ? std::sqrt(s / (to - from)) : 0.0;
}
static double peak(const std::vector<float>& v, int from, int to) {
	from = std::max(0, from);
	to = std::min((int) v.size(), to);
	double p = 0;
	for (int i = from; i < to; i++)
		p = std::max(p, (double) std::fabs(v[i]));
	return p;
}
static int onset(const std::vector<float>& v, float over, int from = 0) {
	for (int i = std::max(0, from); i < (int) v.size(); i++)
		if (std::fabs(v[i]) > over)
			return i;
	return -1;
}
// how much of `hz` there is in a stretch, under a window
static double amount(const std::vector<float>& v, int from, int to, double hz, double rate = RATE) {
	double re = 0, im = 0, sum = 0;
	const int n = to - from;
	for (int i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / n);
		const double a = 2.0 * PI * hz * i / rate;
		re += w * v[from + i] * std::cos(a);
		im += w * v[from + i] * std::sin(a);
		sum += w;
	}
	return 2.0 * std::sqrt(re * re + im * im) / sum;
}
// how many cents from `hz` the strongest tone near it is
static double centsFrom(const std::vector<float>& v, int from, int to, double hz, double rate = RATE) {
	double best = -1, at = 0;
	for (int c = -300; c <= 300; c += 4) {
		const double a = amount(v, from, to, hz * std::pow(2.0, c / 1200.0), rate);
		if (a > best) {
			best = a;
			at = c;
		}
	}
	return at;
}
// where the middle of a burst's energy is, in samples
static double middle(const std::vector<float>& v, int from, int to) {
	double s = 0, m = 0;
	for (int i = from; i < to && i < (int) v.size(); i++) {
		const double e = (double) v[i] * v[i];
		s += e;
		m += e * i;
	}
	return s > 0 ? m / s : -1;
}

// ---------------------------------------------------------------- the ladder

TEST(the_ladder) {
	Key k;
	k.by = SEMITONES;
	k.step = 7.f;
	CHECK_NEAR(rung(0.f, k, 1), 7.f / 12.f, 1e-6);
	CHECK_NEAR(rung(0.f, k, 4), 28.f / 12.f, 1e-5);
	k.step = -3.5f;
	CHECK_NEAR(rung(1.f, k, 2), 1.f - 7.f / 12.f, 1e-5);

	// the thirds of C major from C, and from D: major or minor as the scale has them
	k.by = SCALE;
	k.scale = 1;
	k.root = 0;
	k.step = 2.f;
	const int fromC[4] = {4, 7, 11, 14}, fromD[4] = {5, 9, 12, 16};
	for (int i = 0; i < 4; i++) {
		CHECK_NEAR(rung(0.f, k, i + 1) * 12.f, fromC[i], 1e-3);
		CHECK_NEAR(rung(2.f / 12.f, k, i + 1) * 12.f, fromD[i], 1e-3);
	}
	// a note that is not in the scale is taken as the nearest that is (of two as near, the lower)
	CHECK_NEAR(rung(1.f / 12.f, k, 1) * 12.f, 4, 1e-3);
	CHECK_NEAR(rung(6.f / 12.f, k, 1) * 12.f, 9, 1e-3); // F# is taken as F
	CHECK_NEAR(rung(0.04f, k, 1) * 12.f, 4, 1e-3);      // a little sharp of C
	k.step = 0.f;
	CHECK_NEAR(rung(1.f / 12.f, k, 1) * 12.f, 0, 1e-3);
	// in another key
	k.root = 2;
	k.step = 1.f;
	const int dMajor[7] = {4, 6, 7, 9, 11, 13, 14};
	for (int i = 0; i < 7; i++)
		CHECK_NEAR(rung(2.f / 12.f, k, i + 1) * 12.f, dMajor[i], 1e-3);

	// every scale, every root: a step lands on a note of the scale, and as many steps as the scale has notes is an octave
	int off = 0, octaves = 0, tried = 0;
	for (int scale = 0; scale < NUM_SCALES; scale++)
		for (int root = 0; root < 12; root++) {
			Key s;
			s.by = SCALE;
			s.scale = scale;
			s.root = root;
			Ladder l;
			l.set(s);
			for (int step = -7; step <= 7; step++) {
				s.step = (float) step;
				for (int note = -30; note <= 30; note += 7) {
					const float to = l.next((float) note / 12.f, (float) note / 12.f, s);
					const int semis = (int) std::floor(to * 12.f + 0.5f);
					off += (std::fabs(to * 12.f - (float) semis) > 1e-3f || !l.on(semis)) ? 1 : 0;
					tried++;
				}
			}
			s.step = (float) l.count;
			const float start = (float) l.nearest(0.f) / 12.f;
			octaves += std::fabs(l.next(start, start, s) - start - 1.f) < 1e-4f ? 1 : 0;
			s.step = (float) -l.count;
			octaves += std::fabs(l.next(start, start, s) - start + 1.f) < 1e-4f ? 1 : 0;
		}
	check(off == 0, f("of %.0f steps in every scale and key, %.0f did not land on a note of the scale", tried, off));
	CHECK_EQ(octaves, NUM_SCALES * 12 * 2);
	CHECK(std::string(scaleName(0)) == "Chromatic" && std::string(scaleName(1)) == "Major" && std::string(scaleName(NUM_SCALES - 1)) == "Minor pentatonic");

	// a chord: the triad on C. Whatever goes in, the echoes are notes of it
	k.by = CHORD;
	k.chord = 4;
	k.root = 0;
	k.step = 1.f;
	CHECK(std::string(chordName(4)) == "Triad");
	const int triad[4] = {4, 7, 12, 16};
	for (int i = 0; i < 4; i++)
		CHECK_NEAR(rung(0.f, k, i + 1) * 12.f, triad[i], 1e-3);
	CHECK_NEAR(rung(5.f / 12.f, k, 1) * 12.f, 7, 1e-3);  // F is taken as E, and goes to G
	CHECK_NEAR(rung(2.f / 12.f, k, 1) * 12.f, 4, 1e-3);  // D is as near C as E: taken as C
	k.step = -1.f;
	CHECK_NEAR(rung(0.f, k, 2) * 12.f, -8, 1e-3);
	k.step = 2.f;
	CHECK_NEAR(rung(0.f, k, 2) * 12.f, 16, 1e-3);
	k.root = 7; // the triad on G
	k.step = 1.f;
	CHECK_NEAR(rung(7.f / 12.f, k, 2) * 12.f, 14, 1e-3);
	CHECK(numChords() >= 20);
	int bad = 0;
	for (int chord = 0; chord < numChords(); chord++) {
		Key s;
		s.by = CHORD;
		s.chord = chord;
		s.step = 1.f;
		Ladder l;
		l.set(s);
		const float to = l.next(0.3f, 0.3f, s);
		bad += (l.count < 1 || !l.on((int) std::floor(to * 12.f + 0.5f)) || !(to > 0.3f - 1.01f) || chordName(chord)[0] == 0) ? 1 : 0;
	}
	CHECK_EQ(bad, 0);

	// past two octaves
	k = Key();
	k.by = SEMITONES;
	k.step = 12.f;
	k.past = PAST_ON;
	CHECK_NEAR(rung(0.f, k, 4), 4.f, 1e-5);
	k.past = PAST_STOP;
	CHECK_NEAR(rung(0.f, k, 2), 2.f, 1e-5);
	CHECK_NEAR(rung(0.f, k, 4), 2.f, 1e-5);
	k.step = -12.f;
	CHECK_NEAR(rung(0.f, k, 4), -2.f, 1e-5);
	k.past = PAST_BACK;
	k.step = 7.f; // fifths: 7, 14, 21, then 28 is past two octaves and comes back to 16, and goes on to 23
	const int back[5] = {7, 14, 21, 16, 23};
	for (int i = 0; i < 5; i++)
		CHECK_NEAR(rung(0.f, k, i + 1) * 12.f, back[i], 1e-3);
	k.by = SCALE;
	k.scale = 1;
	k.step = 4.f; // in a scale it comes back to a note of the scale
	Ladder l;
	l.set(k);
	float note = 0.f;
	int outside = 0;
	for (int i = 0; i < 12; i++) {
		note = l.next(note, 0.f, k);
		outside += (!l.on((int) std::floor(note * 12.f + 0.5f)) || std::fabs(note) > FAR + 0.02f) ? 1 : 0;
	}
	CHECK_EQ(outside, 0);

	// by Hz there is no note to move
	k = Key();
	k.by = HZ;
	k.step = 100.f;
	CHECK_NEAR(rung(0.37f, k, 3), 0.37f, 1e-6);
	CHECK_NEAR(stepHz(0.f), 0.f, 1e-9);
	CHECK_NEAR(stepHz(1.f), HZ_MOST, 1e-3);
	CHECK_NEAR(stepHz(-1.f), -HZ_MOST, 1e-3);
	CHECK_NEAR(stepHz(0.5f), HZ_MOST / 8.f, 1e-3);
	CHECK(stepHz(0.1f) < 1.f && stepHz(0.1f) > 0.f);

	// about how far a step is, for gaps tied to the pitch
	k = Key();
	k.step = 7.f;
	l.set(k);
	CHECK_NEAR(l.about(k), 7.f, 1e-6);
	k.by = SCALE;
	k.step = 2.f;
	l.set(k);
	CHECK_NEAR(l.about(k), 24.f / 7.f, 1e-4);
	k.by = CHORD;
	k.chord = 4;
	k.step = 3.f;
	l.set(k);
	CHECK_NEAR(l.about(k), 12.f, 1e-4);
	for (int i = 0; i < NUM_BY; i++)
		CHECK(byName(i)[0] != 0);
	for (int i = 0; i < NUM_PAST; i++)
		CHECK(pastName(i)[0] != 0);
	// not a number in is a note out
	CHECK(std::isfinite(l.next(NAN, NAN, k)));
}

// ---------------------------------------------------------------- the parts

TEST(the_line) {
	Line l;
	l.resize(1000);
	CHECK(l.size % GRAIN == 0 && l.size >= 1000);
	Mark m;
	for (int i = 0; i < 5000; i++) {
		m.note = (float) (i / 640);
		m.gate = (i % 640) < 100 ? SOUNDING : 0;
		l.write((float) i, m);
	}
	// what was written, as far back as asked, round the end of the line and between samples
	CHECK_NEAR(l.read(2.0), 4997.f, 1e-3);
	CHECK_NEAR(l.read(700.0), 4299.f, 1e-3);
	CHECK_NEAR(l.read(700.5), 4298.5f, 1e-2);
	CHECK_NEAR(l.read(123.25), 4999.f - 123.25f, 1e-2);
	CHECK(std::isfinite(l.read(-5.0)) && std::isfinite(l.read(1e9)) && std::isfinite(l.read(NAN)));
	// a mark is kept for every GRAIN: a gate anywhere in it shows, and the note is the one that sounded
	int wrong = 0;
	for (int back = 0; back < 900; back += 7) {
		const int i = 4999 - back;
		const Mark& at = l.mark((double) back);
		const int grainStart = (l.w - back + l.size) % l.size / GRAIN * GRAIN;
		(void) grainStart;
		// the gate was high for the first 100 of every 640: in a grain wholly inside or outside that it is known
		const int inCycle = i % 640;
		if (inCycle >= 64 + 64 + 100 && inCycle < 640 - 64)
			wrong += (at.gate & SOUNDING) ? 1 : 0;
		if (inCycle < 36)
			wrong += (at.gate & SOUNDING) ? 0 : 1;
	}
	CHECK_EQ(wrong, 0);
	l.clear();
	CHECK_EQ(l.read(10.0), 0.f);
	CHECK_EQ(l.mark(10.0).gate, 0);
	Line none;
	CHECK_EQ(none.read(3.0), 0.f);
	none.write(1.f, m);
	CHECK_EQ(none.mark(0.0).gate, 0);
}

// how late a burst of tone comes out of a chirp, in seconds
static double lateBy(float amount, double hz, float rate = RATE) {
	Chirp c;
	c.set(amount, rate);
	const int n = (int) (0.4 * rate);
	std::vector<float> in((size_t) n), out((size_t) n);
	for (int i = 0; i < n; i++) {
		const double t = (i - 0.1 * rate) / (0.02 * rate); // a bell 20 ms wide, at 0.1 s
		in[(size_t) i] = (float) (std::exp(-0.5 * t * t) * std::sin(2.0 * PI * hz * i / rate));
		out[(size_t) i] = c.process(in[(size_t) i]);
	}
	return (middle(out, 0, n) - middle(in, 0, n)) / rate;
}

TEST(the_chirp) {
	// at nothing it is not there
	Chirp c;
	c.set(0.f, RATE);
	int changed = 0;
	for (int i = 0; i < 1000; i++) {
		const float x = dice();
		changed += c.process(x) != x ? 1 : 0;
	}
	CHECK_EQ(changed, 0);

	// either way it leaves a tone's level alone
	for (int way = -1; way <= 1; way += 2)
		for (int rate = 44100; rate <= 96000; rate += 51900) {
			const double tones[4] = {60.0, 500.0, 2000.0, 9000.0};
			for (double hz : tones) {
				Chirp q;
				q.set((float) way, (float) rate);
				double in = 0, out = 0;
				for (int i = 0; i < rate; i++) {
					const float x = (float) std::sin(2.0 * PI * hz * i / rate);
					const float y = q.process(x);
					if (i > rate / 2) {
						in += x * x;
						out += y * y;
					}
				}
				check(std::fabs(std::sqrt(out / in) - 1.0) < 0.01, f("a %.0f Hz tone came out of the chirp at %.4f of its level (way %.0f, %.0f Hz rate)", hz, std::sqrt(out / in), way, rate));
			}
		}

	// to the right the lows are late, by about 25 ms at the bottom, and the highs are not
	const double low = lateBy(1.f, 100.0), mid = lateBy(1.f, 800.0), high = lateBy(1.f, 6000.0);
	check(low > 0.021 && low < 0.028, f("falling: 100 Hz is %.1f ms late (want about 25)", low * 1000));
	check(mid > 0.008 && mid < 0.017, f("falling: 800 Hz is %.1f ms late (want about half of that)", mid * 1000));
	check(high < 0.002, f("falling: 6 kHz is %.2f ms late (want next to nothing)", high * 1000));
	// less of it is less late
	const double half = lateBy(0.5f, 100.0);
	check(half < 0.5 * low && half > 0.001, f("falling at half: 100 Hz is %.1f ms late", half * 1000));

	// to the left the wait grows with frequency up to a top, 2.5 kHz at full, and over that it is not late
	const double r0 = lateBy(-1.f, 300.0), r1 = lateBy(-1.f, 1000.0), r2 = lateBy(-1.f, 2000.0), r3 = lateBy(-1.f, 6000.0);
	check(r0 < r1 && r1 < r2, f("rising: 300 Hz, 1 kHz and 2 kHz are %.1f, %.1f and %.1f ms late (want more each time)", r0 * 1000, r1 * 1000, r2 * 1000));
	check(r2 > 0.015 && r2 < 0.027, f("rising: 2 kHz is %.1f ms late (want about 20)", r2 * 1000));
	check(std::fabs(r1 - 0.5 * r2) < 0.004, f("rising: 1 kHz is %.1f ms late, 2 kHz %.1f (want half)", r1 * 1000, r2 * 1000));
	check(r3 < 0.004, f("rising: 6 kHz is %.2f ms late (want little)", r3 * 1000));
	// the same in seconds at another rate
	const double low96 = lateBy(1.f, 100.0, 96000.f), r96 = lateBy(-1.f, 2000.0, 96000.f);
	check(std::fabs(low96 - low) < 0.002, f("falling at 96 kHz: 100 Hz is %.1f ms late, at 48 kHz %.1f", low96 * 1000, low * 1000));
	check(std::fabs(r96 - r2) < 0.003, f("rising at 96 kHz: 2 kHz is %.1f ms late, at 48 kHz %.1f", r96 * 1000, r2 * 1000));
}

TEST(the_turn) {
	// a tone moved up and down by a number of Hz, the other side of it far down, across the band
	const double tones[5] = {60.0, 300.0, 1000.0, 5000.0, 15000.0};
	for (double hz : tones)
		for (int way = -1; way <= 1; way += 2) {
			const double by = way * 40.0;
			Turn t;
			std::vector<float> out;
			for (int i = 0; i < 48000; i++)
				out.push_back(t.process((float) std::sin(2.0 * PI * hz * i / RATE), by / RATE));
			const double wanted = amount(out, 24000, 48000, hz + by), other = amount(out, 24000, 48000, hz - by), left = amount(out, 24000, 48000, hz);
			check(std::fabs(wanted - 1.0) < 0.02, f("%.0f Hz moved by %.0f: %.3f of it is there", hz, by, wanted));
			check(other < 0.01 && left < 0.01, f("%.0f Hz moved by %.0f: %.4f on the other side and %.4f where it was", hz, by, other, left));
		}
	// by nothing it is the same tone at the same level
	Turn t;
	double in = 0, out = 0;
	for (int i = 0; i < 48000; i++) {
		const float x = (float) std::sin(2.0 * PI * 440.0 * i / RATE), y = t.process(x, 0.0);
		if (i > 24000) {
			in += x * x;
			out += y * y;
		}
	}
	CHECK_NEAR(std::sqrt(out / in), 1.0, 0.01);
}

TEST(the_supply) {
	// the same law as Wanian's, sample for sample
	wanian::Starver w;
	wanian::Controls wc;
	wanian::Input wi;
	wanian::Output wo;
	wc.listening = true;
	wc.sag = 0.6f;
	wc.recover = 0.3f;
	Supply s;
	double worst = 0;
	float low = 1.f;
	for (int i = 0; i < 480000; i++) {
		const bool on = (i / 60000) % 2 == 0;
		const float x = on ? 6.f * (float) std::sin(i * 0.05) : 0.f;
		wi.left = x;
		wi.right = -0.5f * x;
		w.process(wc, wi, RATE, wo);
		s.process(x, -0.5f * x, 0.6f, 0.3f, RATE);
		worst = std::max(worst, (double) std::fabs(wo.supply - s.supply()));
		low = std::min(low, s.supply());
	}
	check(worst < 1e-6, f("the supply is %.2g from Wanian's at its furthest", worst));
	check(low < 0.5f, f("a loud mix drew the supply down to %.3f", low));
	// with nothing asked it stays full
	Supply full;
	for (int i = 0; i < 48000; i++)
		full.process(10.f, 10.f, 0.f, 0.5f, RATE);
	CHECK_EQ(full.supply(), 1.f);
	Supply odd;
	odd.process(NAN, INFINITY, 2.f, -1.f, 0.f);
	CHECK(std::isfinite(odd.supply()));
}

// ---------------------------------------------------------------- the echoes in time

static std::vector<float> phrase(int n, float volts = 4.f) {
	// not a tone: something no two stretches of which are alike
	std::vector<float> v((size_t) n);
	double a = 0, b = 0;
	for (int i = 0; i < n; i++) {
		a += 0.01 + 0.006 * std::sin(i * 0.00071);
		b += 0.037 + 0.02 * std::sin(i * 0.00013);
		const double fade = std::min(1.0, std::min(i, n - 1 - i) / 200.0);
		v[(size_t) i] = (float) (volts * fade * (0.6 * std::sin(a) + 0.4 * std::sin(b)));
	}
	return v;
}

TEST(as_it_went_in) {
	// with no step, TONE and CHIRP in the middle and no SAG, each echo is the sound as it went in, a gap later
	for (int rate = 44100; rate <= 96000; rate += 51900) {
		Bench b((float) rate);
		b.c.time = 0.25f;
		b.c.chirp = 0.01f; // within the middle
		b.c.tone = -0.01f;
		const std::vector<float> p = phrase(b.at(0.6));
		for (float x : p)
			b.step(x);
		b.quiet(1.0);
		const int gap = b.at(0.25);
		for (int k = 0; k < ECHOES; k++) {
			double worst = 0;
			for (int i = 0; i < (int) p.size(); i++)
				worst = std::max(worst, (double) std::fabs(b.echo[k][(size_t) (i + (k + 1) * gap)] - p[(size_t) i]));
			check(worst < 1e-4, f("echo %.0f is %.2g V from the sound, %.0f gaps later (at %.0f Hz)", k + 1, worst, k + 1, rate));
			check(peak(b.echo[k], 0, (k + 1) * gap - 2) == 0.0, f("echo %.0f has nothing before its time", k + 1));
		}
		// with ROUND off there are four echoes and no more
		check(peak(b.echo[0], gap + (int) p.size() + 10, (int) b.echo[0].size()) == 0.0, "after its echo the first jack is silent");
		check(peak(b.left, 4 * gap + (int) p.size() + 10, (int) b.left.size()) == 0.0, "after the fourth echo there is nothing");
		CHECK(b.finite);
	}
	// REPEATS is each echo beside the one before
	Bench b;
	b.c.time = 0.1f;
	b.c.repeats = 0.5f;
	b.tone(0.05, 500.f);
	b.quiet(0.6);
	for (int k = 0; k < ECHOES; k++) {
		const double level = peak(b.echo[k], b.at(0.1 * (k + 1)), b.at(0.1 * (k + 1) + 0.05)) / 5.0;
		check(std::fabs(level - std::pow(0.5, k + 1)) < 0.01, f("at REPEATS 0.5, echo %.0f is %.4f of the sound", k + 1, level));
	}
	b.c.repeats = 0.f;
	b.tone(0.05, 500.f);
	b.quiet(0.3);
	CHECK_EQ(peak(b.echo[0], b.at(0.7), (int) b.echo[0].size()), 0.0);
}

TEST(gaps) {
	CHECK_NEAR(timeSeconds(0.f), TIME_LEAST, 1e-6);
	CHECK_NEAR(timeSeconds(1.f), TIME_MOST, 1e-4);
	CHECK_NEAR(timeSeconds(0.5532f), 0.375f, 0.001);
	CHECK_NEAR(waitSeconds(0.f), 0.05f, 1e-6);
	CHECK_NEAR(waitSeconds(1.f), 2.f, 1e-4);
	CHECK_NEAR(waitSeconds(0.4363f), 0.25f, 0.001);
	CHECK_EQ(ratioAt(0.f), 0);
	CHECK_EQ(ratioAt(1.f), NUM_RATIOS - 1);
	CHECK_EQ(RATIOS[ratioAt(0.5532f)], 1.f);
	CHECK(std::string(ratioName(ratioAt(0.5532f))) == "1");
	for (int i = 1; i < NUM_RATIOS; i++)
		CHECK(RATIOS[i] > RATIOS[i - 1] && ratioName(i)[0] != 0);

	struct Case { float time, lean; bool tied; int by; float step; float want[4]; const char* what; };
	const float two3 = std::pow(2.f, -7.f / 12.f);
	const Case cases[] = {
	    {0.4f, 0.f, false, SEMITONES, 7.f, {0.4f, 0.4f, 0.4f, 0.4f}, "in the middle every gap is TIME"},
	    {0.4f, 1.f, false, SEMITONES, 7.f, {0.4f, 0.2f, 0.1f, 0.05f}, "full right they halve"},
	    {0.4f, -1.f, false, SEMITONES, 7.f, {0.4f, 0.8f, 1.6f, 3.2f}, "full left they double"},
	    {0.4f, 0.5f, false, SEMITONES, 0.f, {0.4f, 0.4f * 0.7071f, 0.2f, 0.2f * 0.7071f}, "half right"},
	    {0.4f, 1.f, true, SEMITONES, 12.f, {0.4f, 0.2f, 0.1f, 0.05f}, "tied, an octave up comes in half the gap"},
	    {0.4f, 1.f, true, SEMITONES, 7.f, {0.4f, 0.4f * two3, 0.4f * two3 * two3, 0.4f * two3 * two3 * two3}, "tied, a fifth up comes in two thirds"},
	    {0.4f, 1.f, true, SEMITONES, -12.f, {0.4f, 0.8f, 1.6f, 3.2f}, "tied, an octave down comes in twice"},
	    {0.4f, -1.f, true, SEMITONES, 12.f, {0.4f, 0.8f, 1.6f, 3.2f}, "tied and full left, the other way about"},
	    {0.4f, 1.f, true, SEMITONES, 0.f, {0.4f, 0.4f, 0.4f, 0.4f}, "tied with no step does nothing"},
	    {0.4f, 1.f, true, HZ, 100.f, {0.4f, 0.2f, 0.1f, 0.05f}, "tied by Hz is as free"},
	    {0.02f, 1.f, false, SEMITONES, 0.f, {0.02f, 0.01f, 0.005f, 0.005f}, "a gap is never under 5 ms"},
	    {4.f, -1.f, false, SEMITONES, 0.f, {4.f, 8.f, 8.f, 8.f}, "or over 8 s"},
	    {100.f, 0.f, false, SEMITONES, 0.f, {8.f, 8.f, 8.f, 8.f}, "whatever TIME is"},
	};
	for (const Case& cs : cases) {
		Bench b;
		b.keep = false;
		b.c.time = cs.time;
		b.c.lean = cs.lean;
		b.c.tied = cs.tied;
		b.c.key.by = cs.by;
		b.c.key.step = cs.step;
		b.quiet(0.01);
		for (int k = 0; k < ECHOES; k++)
			check(std::fabs(b.e.gapSeconds(k) - cs.want[k]) < 0.002f * cs.want[k] + 1e-5f, f("gap %.0f is %.4f s, want %.4f", k + 1, b.e.gapSeconds(k), cs.want[k]) + std::string(" (") + cs.what + ")");
	}
	// tied in a scale: about the scale's own step
	Bench s;
	s.keep = false;
	s.c.time = 0.4f;
	s.c.lean = 1.f;
	s.c.tied = true;
	s.c.key.by = SCALE;
	s.c.key.step = 7.f; // seven notes of a seven-note scale: an octave
	s.quiet(0.01);
	CHECK_NEAR(s.e.gapSeconds(1), 0.2f, 0.001);

	// and it is where the echoes come: a click, with the gaps closing
	Bench b;
	b.c.time = 0.4f;
	b.c.lean = 1.f;
	b.quiet(0.01);
	b.step(5.f);
	b.quiet(1.0);
	const double due[4] = {0.4, 0.6, 0.7, 0.75};
	for (int k = 0; k < ECHOES; k++) {
		const int at = onset(b.echo[k], 0.5f);
		check(std::abs(at - (b.at(0.01) + b.at(due[k]))) <= 2, f("with the gaps halving, echo %.0f came at %.4f s, due at %.4f", k + 1, (at - b.at(0.01)) / (double) RATE, due[k]));
	}

	// a gap that is changed slides there: no jump, there within a second or so, and nothing goes wrong on the way
	Bench m;
	m.c.time = 0.2f;
	m.quiet(0.05);
	m.c.time = 0.4f;
	double last = m.e.gapSeconds(0), jump = 0;
	bool back = false;
	for (int i = 0; i < m.at(2.0); i++) {
		m.step(3.f * (float) std::sin(i * 0.06));
		const double g = m.e.gapSeconds(0);
		jump = std::max(jump, std::fabs(g - last));
		back = back || g < last - 1e-9;
		last = g;
	}
	check(jump < 1.0 / RATE, f("the gap moved %.2g s in one sample at the most", jump));
	check(!back && std::fabs(last - 0.4) < 0.001, f("after 2 s the gap is %.4f s", last));
	m.c.time = 0.05f;
	for (int i = 0; i < m.at(1.0); i++)
		m.step(3.f * (float) std::sin(i * 0.06));
	CHECK_NEAR(m.e.gapSeconds(0), 0.05, 0.001);
	CHECK(m.finite);
	// while it grows the echo is played slower, and so is lower: a tone comes back flat
	Bench g;
	g.c.time = 0.2f;
	g.tone(1.0, 1000.f);
	g.c.time = 0.3f;
	g.tone(0.06, 1000.f);
	const int now = (int) g.echo[0].size();
	const double cents = centsFrom(g.echo[0], now - g.at(0.04), now, 1000.0);
	check(cents < -100, f("as the gap grew the echo was %.0f cents from the tone (want well under)", cents));
}

// ---------------------------------------------------------------- pitch

// a steady tone at `voct`, and how far (in cents) each echo is from where the ladder puts it
static void tune(Bench& b, float voct, const int* semis, const char* what, double slack = 12) {
	b.c.time = 0.2f;
	b.in.voct = voct;
	b.tone(3.0, hzOf(voct));
	for (int k = 0; k < ECHOES; k++) {
		const double want = hzOf(voct) * std::pow(2.0, semis[k] / 12.0);
		const double cents = centsFrom(b.echo[k], b.at(2.2), b.at(2.9), want, b.rate);
		check(std::fabs(cents) <= slack, f("echo %.0f is %.0f cents from %.1f Hz", k + 1, cents, want) + std::string(" (") + what + ")");
		const double level = rms(b.echo[k], b.at(2.2), b.at(2.9)) / (5.0 / std::sqrt(2.0));
		check(level > 0.8 && level < 1.1, f("echo %.0f is at %.3f of the tone's level", k + 1, level) + std::string(" (") + what + ")");
		// its note at PITCH, and its gate
		check(std::fabs(b.pitch[k].back() - (voct + semis[k] / 12.f)) < 1e-4f, f("PITCH %.0f is %.4f V, want %.4f", k + 1, b.pitch[k].back(), voct + semis[k] / 12.f) + std::string(" (") + what + ")");
		check(b.gate[k].back() == 1, f("GATE %.0f is high while it sounds", k + 1));
	}
	CHECK(b.finite);
}

TEST(the_ladder_in_sound) {
	{
		Bench b;
		b.c.key.step = 7.f;
		const int want[4] = {7, 14, 21, 28};
		tune(b, 0.f, want, "fifths up");
	}
	{
		Bench b;
		b.c.key.step = -5.f;
		const int want[4] = {-5, -10, -15, -20};
		tune(b, 0.f, want, "fourths down");
	}
	{
		Bench b;
		b.c.key.by = SCALE;
		b.c.key.step = 2.f;
		const int want[4] = {4, 7, 11, 14};
		tune(b, 0.f, want, "thirds of C major from C");
	}
	{
		Bench b;
		b.c.key.by = SCALE;
		b.c.key.step = 2.f;
		const int want[4] = {3, 7, 10, 14};
		tune(b, 2.f / 12.f, want, "thirds of C major from D");
	}
	{
		Bench b;
		b.c.key.by = SCALE;
		b.c.key.scale = 3; // harmonic minor
		b.c.key.root = 9;  // of A
		b.c.key.step = -1.f;
		const int want[4] = {-1, -4, -5, -7}; // from A: G#, F, E, D
		tune(b, 9.f / 12.f, want, "down A harmonic minor");
	}
	{
		Bench b;
		b.c.key.by = CHORD;
		b.c.key.chord = 4;
		b.c.key.step = 1.f;
		const int want[4] = {4, 7, 12, 16};
		tune(b, 0.f, want, "up the triad on C");
	}
	for (int window = 0; window < NUM_WINDOWS; window++) {
		Bench b;
		b.c.window = window;
		b.c.key.step = 3.f;
		const int want[4] = {3, 6, 9, 12};
		tune(b, -1.f, want, windowName(window));
	}
	{
		Bench b(44100.f);
		b.c.key.step = 4.f;
		const int want[4] = {4, 8, 12, 16};
		tune(b, 0.f, want, "at 44.1 kHz");
	}
	{
		// past two octaves it can stop
		Bench b;
		b.c.key.step = 12.f;
		b.c.key.past = PAST_STOP;
		const int want[4] = {12, 24, 24, 24};
		tune(b, -1.f, want, "octaves that stop at two");
	}
}

TEST(level_through_the_heads) {
	// a sound that is not one tone, moved a step: each echo about as loud as the one before
	for (int step = -7; step <= 7; step += 14) {
		Bench b;
		b.c.time = 0.2f;
		b.c.key.step = (float) step;
		g_seed = 99;
		float low = 0.f;
		for (int i = 0; i < b.at(4.0); i++) {
			low += 0.15f * (6.f * dice() - low); // noise with its top taken off, so that moving it up loses nothing
			b.step(low);
		}
		const double in = rms(b.sent, b.at(2.0), b.at(3.9));
		for (int k = 0; k < ECHOES; k++) {
			const double level = rms(b.echo[k], b.at(2.0), b.at(3.9)) / in;
			check(level > 0.9 - 0.06 * k && level < 1.1, f("noise moved %.0f semitones an echo: echo %.0f is at %.3f of it", step, k + 1, level));
		}
	}
}

TEST(the_note_goes_with_the_sound) {
	// C then D in C major, thirds: C's echo is a major third up, D's a minor, though D is being played while C's echo sounds
	Bench b;
	b.c.time = 0.3f;
	b.c.key.by = SCALE;
	b.c.key.step = 2.f;
	b.in.voct = 0.f;
	b.tone(0.3, hzOf(0.f));
	b.in.voct = 2.f / 12.f;
	b.tone(0.3, hzOf(2.f / 12.f));
	b.quiet(1.5);
	const double c1 = centsFrom(b.echo[0], b.at(0.38), b.at(0.56), hzOf(4.f / 12.f));
	const double d1 = centsFrom(b.echo[0], b.at(0.68), b.at(0.86), hzOf(5.f / 12.f));
	check(std::fabs(c1) < 45, f("C's echo is %.0f cents from E", c1));
	check(std::fabs(d1) < 45, f("D's echo is %.0f cents from F", d1));
	// and the second echoes: G and A
	const double c2 = centsFrom(b.echo[1], b.at(0.68), b.at(0.86), hzOf(7.f / 12.f));
	const double d2 = centsFrom(b.echo[1], b.at(0.98), b.at(1.16), hzOf(9.f / 12.f));
	check(std::fabs(c2) < 45, f("C's second echo is %.0f cents from G", c2));
	check(std::fabs(d2) < 45, f("D's second echo is %.0f cents from A", d2));
	// PITCH says so, and holds its note once the echo is over
	CHECK_NEAR(b.pitch[0][(size_t) b.at(0.5)], 4.f / 12.f, 1e-4);
	CHECK_NEAR(b.pitch[0][(size_t) b.at(0.8)], 5.f / 12.f, 1e-4);
	CHECK_NEAR(b.pitch[0][(size_t) b.at(1.5)], 5.f / 12.f, 1e-4);
	CHECK_NEAR(b.pitch[1][(size_t) b.at(0.8)], 7.f / 12.f, 1e-4);
	CHECK_NEAR(b.pitch[1][(size_t) b.at(1.1)], 9.f / 12.f, 1e-4);
	// the gates: high while each echo sounds, low between
	for (int k = 0; k < ECHOES; k++) {
		const double from = 0.3 * (k + 1);
		check(b.gate[k][(size_t) b.at(from + 0.15)] == 1 && b.gate[k][(size_t) b.at(from + 0.45)] == 1, f("GATE %.0f is high during its echo", k + 1));
		check(b.gate[k][(size_t) b.at(from - 0.1)] == 0 && b.gate[k][(size_t) b.at(from + 0.85)] == 0, f("GATE %.0f is low before and after", k + 1));
	}
	// a V/OCT that moves when nothing sounds moves nothing
	Bench q;
	q.c.time = 0.2f;
	q.c.key.step = 7.f;
	q.in.voct = 0.5f;
	q.tone(0.1, 440.f);
	q.in.voct = -3.f;
	q.quiet(0.25);
	CHECK_NEAR(q.pitch[0].back(), 0.5f + 7.f / 12.f, 1e-4);
}

TEST(round_again) {
	// the fifth echo comes out where the first did, a step further on than the fourth
	Bench b;
	b.c.round = true;
	b.c.time = 0.3f;
	b.c.key.step = 2.f;
	b.c.repeats = 0.9f;
	b.in.voct = 0.f;
	b.tone(0.2, hzOf(0.f));
	b.quiet(3.0);
	const double fifth = centsFrom(b.echo[0], b.at(1.56), b.at(1.7), hzOf(10.f / 12.f));
	check(std::fabs(fifth) < 60, f("the fifth echo is %.0f cents from ten semitones up", fifth));
	CHECK_NEAR(b.pitch[0][(size_t) b.at(1.65)], 10.f / 12.f, 1e-4);
	CHECK_NEAR(b.pitch[1][(size_t) b.at(1.95)], 12.f / 12.f, 1e-4);
	const double level = rms(b.echo[0], b.at(1.55), b.at(1.7)) / rms(b.sent, b.at(0.02), b.at(0.18));
	check(level > 0.4 * std::pow(0.9, 5) && level < 1.2 * std::pow(0.9, 5), f("the fifth echo is at %.3f of the sound (0.9 five times over is %.3f)", level, std::pow(0.9, 5)));
	CHECK(b.gate[0][(size_t) b.at(1.65)] == 1 && b.gate[0][(size_t) b.at(1.3)] == 0);
	// what is on its way round is at SEND, and is the fourth echo
	double apart = 0;
	for (size_t i = 0; i < b.send.size(); i++)
		apart = std::max(apart, (double) std::fabs(b.send[i] - b.echo[3][i]));
	CHECK_EQ(apart, 0.0);

	// a cable from SEND to RETURN is the same as none
	Bench with, without;
	for (Bench* x : {&with, &without}) {
		x->c.round = true;
		x->c.time = 0.05f;
		x->c.key.step = 3.f;
		x->c.repeats = 0.9f;
	}
	with.c.returned = true;
	double differ = 0;
	for (int i = 0; i < 96000; i++) {
		const float s = i < 20000 ? 4.f * (float) std::sin(i * 0.03) : 0.f;
		with.in.back = with.o.send;
		with.step(s);
		without.step(s);
		differ = std::max(differ, (double) std::fabs(with.o.left - without.o.left));
	}
	CHECK_EQ(differ, 0.0);
	// and what comes back is what goes round: with nothing coming back, four echoes
	Bench cut;
	cut.c.round = true;
	cut.c.returned = true;
	cut.c.time = 0.05f;
	cut.tone(0.02, 500.f);
	cut.quiet(0.5);
	CHECK_EQ(peak(cut.echo[0], cut.at(0.08), (int) cut.echo[0].size()), 0.0);

	// REPEATS at the top, ROUND on, a loud sound: it does not run away, and it does not die
	Bench loud;
	loud.keep = false;
	loud.c.round = true;
	loud.c.repeats = REPEATS_MOST;
	loud.c.time = 0.03f;
	for (int i = 0; i < 48000; i++)
		loud.step((i / 60) % 2 ? 10.f : -10.f);
	loud.most = 0.f;
	for (int i = 0; i < 48000 * 30; i++)
		loud.step(0.f);
	check(loud.finite && loud.most <= TOP, f("at the top, the loudest an echo got was %.2f V", loud.most));
	loud.most = 0.f;
	for (int i = 0; i < 48000; i++)
		loud.step(0.f);
	check(loud.most > 1.f, f("and after half a minute it is still going, at %.2f V", loud.most));
	CHECK_NEAR(limit(3.f), 3.f, 1e-9);
	CHECK_NEAR(limit(-KNEE), -KNEE, 1e-9);
	CHECK(limit(100.f) <= TOP && limit(-1e9f) >= -TOP && limit(8.f) > 7.f && limit(8.f) < 8.f);
}

TEST(by_hz) {
	Bench b;
	b.c.time = 0.2f;
	b.c.key.by = HZ;
	b.c.key.step = 100.f;
	b.in.voct = 0.25f;
	b.tone(3.0, 1000.f);
	for (int k = 0; k < ECHOES; k++) {
		const double wanted = amount(b.echo[k], b.at(2.2), b.at(2.9), 1000.0 + 100.0 * (k + 1)) / 5.0;
		const double before = amount(b.echo[k], b.at(2.2), b.at(2.9), 1000.0 + 100.0 * k) / 5.0;
		const double other = amount(b.echo[k], b.at(2.2), b.at(2.9), 1000.0 - 100.0 * (k + 1)) / 5.0;
		check(std::fabs(wanted - 1.0) < 0.05, f("echo %.0f: %.3f of the tone is at %.0f Hz", k + 1, wanted, 1000.0 + 100.0 * (k + 1)));
		check(before < 0.03 && other < 0.03, f("echo %.0f: %.4f is left a step back and %.4f on the other side", k + 1, before, other));
		// there is no note to give: PITCH passes what came in
		CHECK_NEAR(b.pitch[k].back(), 0.25f, 1e-5);
	}
	Bench d;
	d.c.time = 0.2f;
	d.c.key.by = HZ;
	d.c.key.step = -250.f;
	d.tone(2.0, 1000.f);
	CHECK_NEAR(amount(d.echo[2], d.at(1.2), d.at(1.9), 250.0) / 5.0, 1.0, 0.05);
	CHECK(b.finite && d.finite);
}

// ---------------------------------------------------------------- SAG

TEST(sag) {
	// an empty supply: each echo 2 semitones flat, duller and 3 dB down
	Bench b;
	b.c.time = 0.2f;
	b.c.sag = 1.f;
	b.c.listening = true;
	b.in.mixLeft = 10.f;
	b.in.voct = 0.75f;
	b.tone(4.0, 440.f);
	CHECK_NEAR(b.o.supply, 0.f, 0.001);
	for (int k = 0; k < ECHOES; k++) {
		const double want = 440.0 * std::pow(2.0, -2.0 * (k + 1) / 12.0);
		const double cents = centsFrom(b.echo[k], b.at(3.2), b.at(3.9), want);
		check(std::fabs(cents) < 40, f("starved, echo %.0f is %.0f cents from %.1f Hz", k + 1, cents, want));
		CHECK_NEAR(b.pitch[k].back(), 0.75f - 2.f * (k + 1) / 12.f, 1e-3);
	}
	// its level: 3 dB, and what a top rolled off from 1 kHz takes from 392 Hz
	const double level = rms(b.echo[0], b.at(3.2), b.at(3.9)) / (5.0 / std::sqrt(2.0));
	const double want = std::pow(10.0, -SAG_DB / 20.0) / std::sqrt(1.0 + 0.392 * 0.392);
	check(std::fabs(level / want - 1.0) < 0.12, f("starved, the first echo is at %.3f of the tone (want about %.3f)", level, want));
	// duller: a high tone loses much more
	Bench h;
	h.c.time = 0.2f;
	h.c.sag = 1.f;
	h.c.listening = true;
	h.in.mixLeft = 10.f;
	h.tone(3.0, 6000.f);
	const double high = rms(h.echo[0], h.at(2.2), h.at(2.9)) / (5.0 / std::sqrt(2.0));
	check(high < 0.2, f("starved, a 6 kHz tone's first echo is at %.3f of it", high));

	// as the mix clears the echoes come back into tune, as fast as RECOVER says
	b.in.mixLeft = 0.f;
	b.c.recover = 0.f; // a quarter of a second
	b.tone(3.0, 440.f);
	CHECK_NEAR(b.o.supply, 1.f, 1e-3);
	const int end = (int) b.echo[0].size();
	const double cents = centsFrom(b.echo[0], end - b.at(0.7), end - b.at(0.05), 440.0);
	check(std::fabs(cents) < 10, f("with the supply full again the first echo is %.0f cents from the tone", cents));
	CHECK_NEAR(b.pitch[0].back(), 0.75f, 1e-4);

	// SAG at nothing: the loudest mix does nothing
	Bench n;
	n.c.listening = true;
	n.in.mixLeft = 10.f;
	n.tone(1.0, 440.f);
	CHECK_EQ(n.o.supply, 1.f);

	// with nothing at MIX IN it listens to itself: its own sound draws the supply, silence does not
	Bench self;
	self.keep = false;
	self.c.sag = 0.8f;
	self.quiet(0.5);
	CHECK_EQ(self.o.supply, 1.f);
	self.tone(2.0, 300.f, 8.f);
	check(self.o.supply < 0.5f, f("its own loud sound drew the supply to %.3f", self.o.supply));
	self.c.listening = true; // a silent mix patched in
	self.c.recover = 0.f;
	self.tone(3.0, 300.f, 8.f);
	CHECK_NEAR(self.o.supply, 1.f, 1e-3);
	CHECK(b.finite && h.finite && self.finite);
}

// ---------------------------------------------------------------- WAIT

// how far `v` from sample `at` on is from `p`, at the most
static double apart(const std::vector<float>& v, int at, const std::vector<float>& p) {
	double worst = 0;
	for (size_t i = 0; i < p.size(); i++) {
		const size_t j = (size_t) at + i;
		worst = std::max(worst, (double) std::fabs((j < v.size() ? v[j] : 0.f) - p[i]));
	}
	return worst;
}

TEST(wait) {
	// a phrase a second long: nothing while it sounds, then all of it, in order, once it has stopped
	Bench b;
	b.c.wait = true;
	b.c.gap = 0.25f;
	b.c.time = 0.3f;
	const std::vector<float> p = phrase(b.at(1.0));
	b.quiet(0.1);
	const int began = (int) b.n;
	for (float x : p)
		b.step(x);
	const int ended = (int) b.n;
	b.quiet(4.0);
	// held from 10 ms after it began
	for (int k = 0; k < ECHOES; k++)
		check(peak(b.echo[k], began + b.at(0.011), ended) == 0.0, f("while the phrase sounds, echo %.0f is silent", k + 1));
	CHECK(b.waiting[(size_t) (began + b.at(0.5))] == 1 && b.waiting[(size_t) (began - 10)] == 0);
	// the first echo: the whole phrase, as it went in
	const int first = onset(b.echo[0], 0.02f, ended);
	const int lag = first - (began + onset(p, 0.02f));
	check(apart(b.echo[0], began + lag, p) < 1e-3, f("the first echo is %.2g V from the phrase at the most", apart(b.echo[0], began + lag, p)));
	// and when: after the phrase has been quiet for GAP (and the 15 ms it takes to know a sound has stopped), and one TIME more
	const double since = (first - ended) / (double) RATE;
	check(since > 0.25 + 0.3 - 0.02 && since < 0.25 + 0.3 + 0.03, f("the echo began %.3f s after the phrase ended (GAP 0.25 and TIME 0.3)", since));
	int let = ended;
	while (let < (int) b.waiting.size() && b.waiting[(size_t) let])
		let++;
	check(std::abs((first - let) - (b.at(0.29) - (onset(p, OPEN) - onset(p, 0.02f)))) <= 2, f("which is %.4f s after it was let go (TIME less the 10 ms it took to stop)", (first - let) / (double) RATE));
	// the others, each a gap after
	for (int k = 1; k < ECHOES; k++)
		check(apart(b.echo[k], began + lag + k * b.at(0.3), p) < 1e-3, f("echo %.0f is the phrase too, %.0f gaps after the first", k + 1, k));
	// then it catches up: it is no longer behind
	check(b.e.behindSeconds() == 0.f, f("four seconds on it is %.3f s behind", b.e.behindSeconds()));

	// so that the next phrase is answered as the first was
	const std::vector<float> p2 = phrase(b.at(0.4));
	const int began2 = (int) b.n;
	for (float x : p2)
		b.step(x);
	const int ended2 = (int) b.n;
	b.quiet(3.0);
	const int first2 = onset(b.echo[0], 0.02f, ended2);
	const double since2 = (first2 - ended2) / (double) RATE;
	check(std::fabs(since2 - since) < 0.01, f("the second phrase's echo began %.3f s after it ended; the first's, %.3f", since2, since));
	check(apart(b.echo[0], first2 - onset(p2, 0.02f), p2) < 1e-3, "and is the second phrase, whole");
	CHECK_EQ(peak(b.echo[0], began2 + b.at(0.011), ended2), 0.0);

	// a rest shorter than GAP is part of the phrase: it comes back as long as it was
	Bench r;
	r.c.wait = true;
	r.c.gap = 0.5f;
	r.c.time = 0.2f;
	r.tone(0.2, 400.f);
	r.quiet(0.3);
	r.tone(0.2, 400.f);
	r.quiet(3.0);
	const int a1 = onset(r.echo[0], 0.5f, r.at(0.7)), a2 = onset(r.echo[0], 0.5f, a1 + r.at(0.25));
	check(std::abs((a2 - a1) - r.at(0.5)) <= 3, f("two notes 0.5 s apart came back %.4f s apart", (a2 - a1) / (double) RATE));

	// two phrases with a long silence between, the second played over the first's echo: the echo stops where it is, and goes on after
	Bench t;
	t.c.wait = true;
	t.c.gap = 0.1f;
	t.c.time = 0.2f;
	const std::vector<float> pa = phrase(t.at(1.0)), pb = phrase(t.at(0.3), 3.f);
	for (float x : pa)
		t.step(x);
	t.quiet(0.7); // its echo begins about 0.4 s in, and has 0.3 s out when the next phrase starts
	const int cut = (int) t.n;
	for (float x : pb)
		t.step(x);
	const int after = (int) t.n;
	t.quiet(5.0);
	const int firstA = onset(t.echo[0], 0.02f, t.at(1.0));
	check(firstA > 0 && firstA < cut - t.at(0.2), f("the first phrase's echo had begun, at %.3f s", firstA / (double) RATE));
	CHECK_EQ(peak(t.echo[0], cut + t.at(0.011), after), 0.0);
	// what had come out before, and what comes after, are the phrase with a hole of silence in it
	const int lagA = firstA - onset(pa, 0.02f);
	const int out = cut + t.at(0.01) - lagA; // how much of the phrase was out when it stopped
	std::vector<float> head(pa.begin(), pa.begin() + out - t.at(0.012));
	check(apart(t.echo[0], lagA, head) < 1e-3, "before the second phrase, the echo is the first phrase so far");
	const int again = onset(t.echo[0], 0.02f, after);
	std::vector<float> rest(pa.begin() + out + t.at(0.012), pa.end());
	double best = 1e9;
	for (int d = -t.at(0.012); d <= t.at(0.012); d++)
		best = std::min(best, apart(t.echo[0], again + d, rest));
	check(best < 1e-3, f("after it, the echo goes on with the rest of the first phrase (%.2g V from it)", best));
	// and then the second phrase
	const int from = again + (int) rest.size();
	const int firstB = onset(t.echo[0], 0.02f, from + t.at(0.05));
	check(firstB > 0 && apart(t.echo[0], firstB - onset(pb, 0.02f), pb) < 1e-3, "then the second phrase, whole");
	// the silence between them (0.7 s) is not sat through: past GAP of it and a gap before the next, it is skipped
	check(firstB > 0 && (firstB - from) / (double) RATE < 0.45, f("between the two echoes there was %.3f s (the phrases were 0.7 s apart)", (firstB - from) / (double) RATE));
	CHECK_EQ(t.e.behindSeconds(), 0.f);

	// echoes on their way when the waiting starts stop where they are
	Bench w;
	w.c.time = 0.3f;
	w.c.holdPatched = true;
	w.tone(0.05, 600.f);
	w.quiet(0.4);
	w.in.hold = true; // the second echo is due at 0.6 s: held from 0.45 s for a second
	w.quiet(1.0);
	w.in.hold = false;
	w.quiet(1.5);
	const int second = onset(w.echo[1], 0.5f);
	check(std::abs(second - w.at(1.59)) <= 3, f("held for a second, the second echo came at %.4f s (due at 0.6 s, and still for 0.99 s)", second / (double) RATE));
	CHECK_EQ(peak(w.left, w.at(0.461), w.at(1.45)), 0.0);

	// the gate holds whatever comes in, WAIT off
	Bench g;
	g.c.time = 0.3f;
	g.c.holdPatched = true;
	g.in.hold = true;
	g.quiet(0.2);
	const std::vector<float> pg = phrase(g.at(0.3));
	for (float x : pg)
		g.step(x);
	g.quiet(0.5);
	g.in.hold = false;
	const int letGo = (int) g.n;
	g.quiet(2.0);
	CHECK_EQ(peak(g.echo[0], g.at(0.011), letGo), 0.0);
	// frozen 10 ms in, 0.3 s behind the sound: the phrase (at 0.2 s) comes 0.49 s after it is let go
	const int came = onset(g.echo[0], 0.02f, letGo) - onset(pg, 0.02f);
	check(std::abs(came - (letGo + g.at(0.49))) <= 2, f("let go, the phrase came %.4f s later", (came - letGo) / (double) RATE));
	check(apart(g.echo[0], came, pg) < 1e-3, "whole");
	// with no gate patched and WAIT off, nothing is held
	Bench off;
	off.c.time = 0.1f;
	off.tone(1.0, 500.f);
	check(rms(off.echo[0], off.at(0.5), off.at(1.0)) > 3.0, "with WAIT off the echo sounds while the sound comes in");
	// WAIT turned off with a phrase kept: what was kept is let go of, and the echoes are in time again
	Bench d;
	d.c.wait = true;
	d.c.time = 0.1f;
	d.tone(2.0, 500.f);
	check(d.e.behindSeconds() > 1.9f, f("held for 2 s, it is %.3f s behind", d.e.behindSeconds()));
	d.c.wait = false;
	d.tone(0.5, 500.f);
	CHECK_EQ(d.e.behindSeconds(), 0.f);
	check(rms(d.echo[0], d.at(2.3), d.at(2.5)) > 3.0, "and the echo sounds");

	// it keeps 30 seconds: of two sounds 45 s and 5 s before it is let go, only the later comes back
	Bench k;
	k.keep = false;
	k.c.time = 0.2f;
	k.c.holdPatched = true;
	k.in.hold = true;
	k.quiet(1.0);
	k.tone(0.5, 300.f);
	k.quiet(38.5);
	k.tone(0.5, 900.f);
	k.quiet(5.0);
	check(std::fabs(k.e.behindSeconds() - KEEP_SECONDS) < 0.01f, f("held for 45 s it is %.2f s behind", k.e.behindSeconds()));
	k.in.hold = false;
	k.keep = true;
	k.quiet(40.0);
	const double low = amount(k.echo[0], 0, (int) k.echo[0].size(), 300.0), high = peak(k.echo[0], 0, (int) k.echo[0].size());
	check(high > 4.0 && low < 0.01, f("the later sound came back (%.2f V); of the earlier there is %.4f V", high, low));
	CHECK(b.finite && t.finite && w.finite && g.finite && k.finite);
}

TEST(wait_on_the_beat) {
	// with a clock, the echoes are let go on a beat
	Bench b;
	b.c.wait = true;
	b.c.gap = 0.1f;
	b.c.time = 0.2f;
	b.c.clocked = true;
	const int beat = b.at(0.5);
	int letAt = -1;
	bool was = false;
	for (int i = 0; i < b.at(4.0); i++) {
		b.in.beat = i % beat == 0;
		b.step(i > b.at(0.3) && i < b.at(1.1) ? 4.f * (float) std::sin(i * 0.05) : 0.f);
		if (was && !b.o.waiting && letAt < 0)
			letAt = i;
		was = b.o.waiting;
	}
	// the sound stops at 1.1 s and is known to have by about 1.3 s: the next beat is at 1.5 s
	check(letAt == b.at(1.5), f("let go at %.4f s (the beats are every 0.5 s)", letAt / (double) RATE));
	CHECK_NEAR(b.e.beatSeconds(), 0.5f, 1e-4);
	// a clock that has stopped does not hold it for ever
	Bench s;
	s.c.wait = true;
	s.c.gap = 0.1f;
	s.c.clocked = true;
	s.keep = false;
	for (int i = 0; i < s.at(8.0); i++) {
		s.in.beat = i < s.at(1.0) && i % beat == 0;
		s.step(i > s.at(1.2) && i < s.at(1.6) ? 4.f * (float) std::sin(i * 0.05) : 0.f);
	}
	CHECK(!s.o.waiting);
	// no clock, no beat
	Bench n;
	n.keep = false;
	n.quiet(0.1);
	CHECK_EQ(n.e.beatSeconds(), 0.f);
}

// ---------------------------------------------------------------- colour

TEST(chirp_in_the_row) {
	// each echo is smeared once more: a low burst is later by about 25 ms an echo, a high one is not
	for (int way = 0; way < 2; way++) {
		Bench b;
		b.c.time = 0.3f;
		b.c.chirp = way == 0 ? 1.f : -1.f;
		const double hz = way == 0 ? 100.0 : 2000.0, late = way == 0 ? 0.0251 : 0.0205;
		b.quiet(0.05);
		for (int i = 0; i < b.at(0.2); i++) {
			const double t = (i - 0.1 * RATE) / (0.02 * RATE);
			b.step((float) (5.0 * std::exp(-0.5 * t * t) * std::sin(2.0 * PI * hz * i / RATE)));
		}
		b.quiet(1.6);
		const double in = middle(b.sent, 0, b.at(0.3));
		for (int k = 0; k < ECHOES; k++) {
			const double out = middle(b.echo[k], b.at(0.3 * (k + 1)), b.at(0.3 * (k + 1) + 0.45));
			const double by = (out - in) / RATE - 0.3 * (k + 1);
			check(std::fabs(by - late * (k + 1)) < 0.004 * (k + 1), f("way %.0f: echo %.0f of a %.0f Hz burst is %.1f ms late", way, k + 1, hz, by * 1000));
			const double level = rms(b.echo[k], b.at(0.3 * (k + 1)), b.at(0.3 * (k + 1) + 0.45)) / rms(b.sent, 0, b.at(0.45));
			check(std::fabs(level - 1.0) < 0.03, f("and at %.3f of its level", level));
		}
		CHECK(b.finite);
	}
	// turned from one way to the other while it sounds: nothing goes wrong, and it settles to the other
	Bench t;
	t.keep = false;
	t.c.time = 0.05f;
	t.c.chirp = 1.f;
	t.tone(0.5, 300.f);
	t.c.chirp = -1.f;
	t.tone(0.5, 300.f);
	t.c.chirp = 0.f;
	t.tone(0.5, 300.f);
	// (a tone that starts at once rings a little over its own height as it is smeared)
	check(t.finite && t.most < 8.f, f("turning CHIRP from one way to the other, the loudest an echo got was %.2f V", t.most));
	CHECK_EQ(t.e.stage[0].chirp.way, 0);
}

TEST(tone) {
	struct Case { float tone; double hz; double want; };
	const double roll = 1.0 / std::sqrt(1.0 + (5000.0 / 800.0) * (5000.0 / 800.0)), thin = (100.0 / 800.0) / std::sqrt(1.0 + (100.0 / 800.0) * (100.0 / 800.0));
	const Case cases[] = {{-1.f, 5000.0, roll}, {-1.f, 100.0, 1.0}, {1.f, 100.0, thin}, {1.f, 5000.0, 1.0}, {0.f, 5000.0, 1.0}, {0.f, 100.0, 1.0}};
	for (const Case& cs : cases) {
		Bench b;
		b.c.time = 0.1f;
		b.c.tone = cs.tone;
		b.tone(1.5, (float) cs.hz);
		const double first = rms(b.echo[0], b.at(1.0), b.at(1.5)) / (5.0 / std::sqrt(2.0));
		const double second = rms(b.echo[1], b.at(1.0), b.at(1.5)) / (5.0 / std::sqrt(2.0));
		check(std::fabs(first / cs.want - 1.0) < 0.12, f("TONE %.0f: a %.0f Hz tone's first echo is at %.3f of it (want about %.3f)", cs.tone, cs.hz, first, cs.want));
		check(std::fabs(second / (cs.want * cs.want) - 1.0) < 0.25, f("TONE %.0f: and its second at %.3f (want about %.3f)", cs.tone, cs.hz, second, cs.want * cs.want));
	}
}

TEST(flip) {
	// a burst that grows: its first echo is backwards (it dies away), its second the right way round again
	Bench b;
	b.c.flip = true;
	b.c.time = 0.3f;
	b.quiet(0.2);
	const int n = b.at(0.2);
	for (int i = 0; i < n; i++)
		b.step(5.f * ((float) i / (float) n) * (float) std::sin(2.0 * PI * 300.0 * i / RATE));
	b.quiet(1.5);
	const int in = b.at(0.2);
	check(rms(b.sent, in + n / 2, in + n) > 2.0 * rms(b.sent, in, in + n / 2), "the burst grows");
	const int a = onset(b.echo[0], 0.05f);
	int z = a;
	for (int i = a; i < (int) b.echo[0].size(); i++)
		if (std::fabs(b.echo[0][(size_t) i]) > 0.05f)
			z = i;
	check(a > 0 && std::abs((z - a) - n) < b.at(0.02), f("the first echo is %.3f s long (the burst is 0.2 s)", (z - a) / (double) RATE));
	check(rms(b.echo[0], a, a + n / 2) > 2.0 * rms(b.echo[0], a + n / 2, a + n), f("the first echo dies away: %.2f V then %.2f V", rms(b.echo[0], a, a + n / 2), rms(b.echo[0], a + n / 2, a + n)));
	// it is the burst, mirrored: a sample as far from its end as the burst's is from its start
	const int a2 = onset(b.echo[1], 0.05f);
	check(a2 > a && rms(b.echo[1], a2 + n / 2, a2 + n) > 2.0 * rms(b.echo[1], a2, a2 + n / 2), "the second echo grows again");
	// the second echo is the burst as it went in, two gaps later
	std::vector<float> burst(b.sent.begin() + in, b.sent.begin() + in + n);
	const double off = apart(b.echo[1], in + 2 * b.at(0.3), burst);
	check(off < 0.01, f("the second echo is %.3f V from the burst, two gaps later", off));
	// backwards and a step up: still a tone a step up
	Bench s;
	s.c.flip = true;
	s.c.time = 0.2f;
	s.c.key.step = 12.f;
	s.tone(2.0, 300.f);
	const double cents = centsFrom(s.echo[0], s.at(1.3), s.at(1.9), 600.0);
	check(std::fabs(cents) < 40, f("backwards and an octave up, the echo is %.0f cents from the octave", cents));
	// switched while it sounds: no step in the sound bigger than the sound has anyway
	Bench c;
	c.c.time = 0.1f;
	c.tone(0.5, 200.f);
	c.c.flip = true;
	c.tone(0.5, 200.f);
	c.c.flip = false;
	c.tone(0.5, 200.f);
	double jump = 0;
	for (size_t i = (size_t) c.at(0.3); i + 1 < c.echo[0].size(); i++)
		jump = std::max(jump, (double) std::fabs(c.echo[0][i + 1] - c.echo[0][i]));
	check(jump < 0.4, f("switching FLIP, the echo's biggest step is %.3f V (a 200 Hz tone's is 0.13)", jump));
	CHECK(b.finite && s.finite && c.finite);
}

TEST(out) {
	// MIX: all dry, all echoes, both
	for (int m = 0; m < 3; m++) {
		Bench b;
		b.c.time = 0.1f;
		b.c.mix = 0.5f * m;
		for (int i = 0; i < b.at(0.05); i++)
			b.step(4.f * (float) std::sin(i * 0.05), -2.f * (float) std::sin(i * 0.05));
		b.quiet(0.3);
		const double dry = peak(b.left, 0, b.at(0.05)), wet = peak(b.left, b.at(0.1), b.at(0.15));
		const double dryR = peak(b.right, 0, b.at(0.05));
		check(std::fabs(dry - (m < 2 ? 4.0 : 0.0)) < 0.01 && std::fabs(dryR - (m < 2 ? 2.0 : 0.0)) < 0.01, f("MIX %.1f: the sound is at %.2f V left and %.2f V right", 0.5 * m, dry, dryR));
		// the echoes are of the two sides added: (4 - 2) / 2 = 1 V
		check(std::fabs(wet - (m > 0 ? 1.0 : 0.0)) < 0.01, f("MIX %.1f: the first echo is at %.2f V", 0.5 * m, wet));
	}
	// WALK: to the right the echoes step across from left to right; to the left they go from side to side
	struct Place { float walk; double l[4], r[4]; };
	const Place places[] = {
	    {0.f, {1, 1, 1, 1}, {1, 1, 1, 1}},
	    {1.f, {1, 1, 2.0 / 3.0, 0}, {0, 2.0 / 3.0, 1, 1}},
	    {-1.f, {1, 0, 1, 0}, {0, 1, 0, 1}},
	    {0.5f, {1, 1, 5.0 / 6.0, 0.5}, {0.5, 5.0 / 6.0, 1, 1}},
	};
	for (const Place& pl : places) {
		Bench b;
		b.c.time = 0.1f;
		b.c.walk = pl.walk;
		b.c.mix = 1.f;
		b.tone(0.05, 500.f, 3.f);
		b.quiet(0.5);
		for (int k = 0; k < ECHOES; k++) {
			const double l = peak(b.left, b.at(0.1 * (k + 1)), b.at(0.1 * (k + 1) + 0.05)) / 3.0, r = peak(b.right, b.at(0.1 * (k + 1)), b.at(0.1 * (k + 1) + 0.05)) / 3.0;
			check(std::fabs(l - pl.l[k]) < 0.01 && std::fabs(r - pl.r[k]) < 0.01, f("WALK %.1f: echo %.0f is %.3f left and %.3f right", pl.walk, k + 1, l, r));
		}
	}
	// an echo left out of OUT is still at its own jack
	Bench b;
	b.c.time = 0.1f;
	b.c.lift[1] = true;
	b.tone(0.05, 500.f);
	b.quiet(0.5);
	CHECK(peak(b.echo[1], b.at(0.2), b.at(0.25)) > 4.9);
	CHECK_EQ(peak(b.left, b.at(0.2), b.at(0.25)), 0.0);
	CHECK(peak(b.left, b.at(0.3), b.at(0.35)) > 4.9);
	// before it is given a rate it gives nothing and breaks nothing
	Echoes cold;
	Controls c;
	Input in;
	Output o;
	in.left = 5.f;
	cold.process(c, in, o);
	CHECK_EQ(o.left, 0.f);
	CHECK_EQ(cold.gapSeconds(0), 0.f);
}

// ---------------------------------------------------------------- everything at once

TEST(nothing_goes_wrong) {
	const float rates[4] = {44100.f, 48000.f, 96000.f, 192000.f};
	for (float rate : rates) {
		Bench b(rate);
		b.keep = false;
		g_seed = (uint32_t) rate;
		float over = 0.f;
		for (int i = 0; i < (int) (rate * 6); i++) {
			if (i % 997 == 0) {
				b.c.time = dice() > 0.8f ? 100.f * dice() : 0.3f + 0.29f * dice();
				b.c.repeats = 0.6f + 0.6f * dice();
				b.c.key.by = (int) (2.f + 2.f * dice()) % NUM_BY;
				b.c.key.step = b.c.key.by == HZ ? 600.f * dice() : 14.f * dice();
				b.c.key.scale = (int) (4.f + 4.f * dice()) % NUM_SCALES;
				b.c.key.chord = (int) (10.f + 10.f * dice()) % numChords();
				b.c.key.root = (int) (6.f + 6.f * dice()) % 12;
				b.c.key.past = (int) (1.5f + 1.5f * dice()) % NUM_PAST;
				b.c.lean = 1.2f * dice();
				b.c.tied = dice() > 0.f;
				b.c.sag = 0.5f + 0.6f * dice();
				b.c.recover = 0.5f + 0.6f * dice();
				b.c.chirp = 1.1f * dice();
				b.c.tone = 1.1f * dice();
				b.c.wait = dice() > 0.3f;
				b.c.gap = 0.3f + 0.3f * dice();
				b.c.round = dice() > -0.5f;
				b.c.flip = dice() > 0.3f;
				b.c.walk = 1.2f * dice();
				b.c.mix = 0.5f + 0.6f * dice();
				b.c.window = (int) (1.5f + 2.5f * dice());
				b.c.listening = dice() > 0.f;
				b.c.returned = dice() > 0.5f;
				b.c.clocked = dice() > 0.f;
				b.c.holdPatched = dice() > 0.f;
				b.c.lift[(int) (2.f + 1.9f * dice())] = dice() > 0.f;
				b.in.voct = dice() > 0.9f ? NAN : 6.f * dice();
				b.in.hold = dice() > 0.6f;
				b.in.mixLeft = dice() > 0.9f ? INFINITY : 12.f * dice();
				b.in.mixRight = 12.f * dice();
				if (dice() > 0.95f)
					b.c.time = NAN;
				if (dice() > 0.95f)
					b.c.key.step = NAN;
				if (dice() > 0.95f)
					b.c.chirp = NAN;
			}
			b.in.beat = i % 7001 == 0;
			b.in.back = dice() > 0.999f ? NAN : 8.f * dice();
			const float x = (i / 20000) % 3 == 0 ? 0.f : 12.f * dice();
			b.step(dice() > 0.9995f ? NAN : x, dice() > 0.9995f ? -INFINITY : 0.5f * x);
			over = std::max(over, std::max(std::fabs(b.o.left), std::fabs(b.o.right)));
			for (int k = 0; k < ECHOES; k++)
				if (!(std::fabs(b.o.pitch[k]) < 20.f) || !(b.o.supply >= 0.f && b.o.supply <= 1.f))
					b.finite = false;
		}
		check(b.finite, f("at %.0f Hz, with everything thrown at it, every output is a number", rate));
		check(b.most <= TOP + 1e-3f && over < 12.f + 4.f * TOP + 1.f, f("at %.0f Hz the loudest echo was %.2f V and the loudest OUT %.2f V", rate, b.most, over));
	}
	// and after all that, a reset is a clean start: the sound as it went in
	Bench b;
	b.c.round = true;
	b.c.key.step = 5.f;
	b.c.chirp = 1.f;
	b.tone(1.0, 300.f);
	b.e.reset();
	b.c = Controls();
	b.c.round = false;
	b.c.repeats = 1.f;
	b.c.key.step = 0.f;
	b.c.time = 0.1f;
	const size_t from = b.echo[0].size();
	const std::vector<float> p = phrase(b.at(0.3));
	for (float x : p)
		b.step(x);
	b.quiet(0.2);
	check(apart(b.echo[0], (int) from + b.at(0.1), p) < 1e-4, "after a reset the echo is the sound as it went in");
}

TEST(cost) {
	struct Load { const char* what; int kind; float rate; };
	const Load loads[5] = {{"as it comes (fifths, ROUND on)", 0, 48000.f}, {"with SAG, CHIRP falling, TONE and FLIP", 1, 48000.f}, {"by Hz, CHIRP rising", 2, 48000.f}, {"octaves up, short gaps, CHIRP falling", 3, 48000.f}, {"as it comes, at 192 kHz", 0, 192000.f}};
	for (const Load& ld : loads) {
		Echoes e;
		e.setRate(ld.rate);
		Controls c;
		if (ld.kind == 1) {
			c.sag = 0.7f;
			c.chirp = 1.f;
			c.tone = -0.5f;
			c.flip = true;
		}
		else if (ld.kind == 2) {
			c.key.by = HZ;
			c.key.step = 30.f;
			c.chirp = -1.f;
		}
		else if (ld.kind == 3) {
			c.key.step = 12.f;
			c.time = 0.05f;
			c.chirp = 1.f;
			c.repeats = 1.f;
		}
		Input in;
		Output o;
		const int n = (int) ld.rate * 10;
		float sum = 0;
		double longest = 0;
		const auto t0 = std::chrono::steady_clock::now();
		auto last = t0;
		for (int i = 0; i < n; i++) {
			in.left = in.right = (i / 12000) % 2 ? 0.f : 4.f * (float) std::sin(i * 0.03);
			e.process(c, in, o);
			sum += o.left;
			if (i % 64 == 63) {
				// the longest 64 samples: where a head starts, it looks for its place all at once
				const auto now = std::chrono::steady_clock::now();
				longest = std::max(longest, std::chrono::duration<double, std::micro>(now - last).count());
				last = now;
			}
		}
		const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / n;
		std::printf("  cost %s: %.0f ns a sample, %.2f%% of a core; the longest 64 samples took %.0f us (they last %.0f us)\n", ld.what, ns, ns * ld.rate / 1e7, longest, 64e6 / ld.rate);
		check(std::isfinite(sum) && ns < 4000, f("%.0f ns a sample", ns));
	}
}

int main() {
	RUN(the_ladder);
	RUN(the_line);
	RUN(the_chirp);
	RUN(the_turn);
	RUN(the_supply);
	RUN(as_it_went_in);
	RUN(gaps);
	RUN(the_ladder_in_sound);
	RUN(level_through_the_heads);
	RUN(the_note_goes_with_the_sound);
	RUN(round_again);
	RUN(by_hz);
	RUN(sag);
	RUN(wait);
	RUN(wait_on_the_beat);
	RUN(chirp_in_the_row);
	RUN(tone);
	RUN(flip);
	RUN(out);
	RUN(nothing_goes_wrong);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
