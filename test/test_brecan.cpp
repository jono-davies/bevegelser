// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for the Brecan engine. With no drive it has to change nothing but the
// phase; then the split, each circuit, the supply, the loop's pitch and the
// follower are measured against what they say they do.
#include "../src/drive/Brecan.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace brecan;

static const double PI = 3.14159265358979323846;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}
static std::string f(const char* format, double a = 0, double b = 0, double c = 0) {
	char buffer[256];
	std::snprintf(buffer, sizeof buffer, format, a, b, c);
	return buffer;
}
static double db(double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-12)); }

static const char* const NAMES[CIRCUITS] = {"WARM", "HARD", "FUZZ", "FOLD"};

struct Rig {
	Engine engine;
	Controls c;
	Frame frame;
	double rate;
	long at = 0;
	explicit Rig(float sampleRate = 48000.f, uint32_t seed = 1234) : rate(sampleRate) {
		engine.setSampleRate(sampleRate);
		engine.seed(seed);
	}
	void all(int circuit, float drive) {
		for (int b = 0; b < BANDS; b++) {
			c.band[b].circuit = circuit;
			c.band[b].drive = drive;
		}
	}
	float step(float left, float right = 0.f, float side = 0.f) {
		frame.in[0] = left;
		frame.in[1] = right;
		frame.sidechain = side;
		engine.process(c, frame);
		at++;
		return frame.out[0];
	}
	// A sine for a while; the left output is kept from `skip` samples in.
	std::vector<float> sine(double hz, double size, int samples, int skip = 0) {
		std::vector<float> out;
		for (int i = 0; i < samples; i++) {
			float y = step((float) (size * std::sin(2.0 * PI * hz * at / rate)));
			if (i >= skip)
				out.push_back(y);
		}
		return out;
	}
	std::vector<float> silence(int samples, int skip = 0) { return sine(1.0, 0.0, samples, skip); }
};

// The size of a sine of this pitch in a recording.
static double sizeAt(const std::vector<float>& x, double hz, double rate = 48000.0) {
	double re = 0, im = 0;
	for (size_t i = 0; i < x.size(); i++) {
		re += x[i] * std::cos(2.0 * PI * hz * i / rate);
		im += x[i] * std::sin(2.0 * PI * hz * i / rate);
	}
	return 2.0 * std::sqrt(re * re + im * im) / x.size();
}
static double rms(const std::vector<float>& x) {
	double sum = 0;
	for (float v : x)
		sum += (double) v * v;
	return std::sqrt(sum / std::max<size_t>(1, x.size()));
}
static double mean(const std::vector<float>& x) {
	double sum = 0;
	for (float v : x)
		sum += v;
	return sum / std::max<size_t>(1, x.size());
}
static double most(const std::vector<float>& x) {
	double m = 0;
	for (float v : x)
		m = std::max(m, (double) std::fabs(v));
	return m;
}
// How far a recording's pitch is from the one asked for, in cents: the pitch
// within a semitone either way at which it is strongest.
static double centsOff(const std::vector<float>& x, double hz, double rate = 48000.0) {
	double best = -1.0, bestCents = 0.0;
	for (int pass = 0; pass < 3; pass++) {
		double span = pass == 0 ? 100.0 : (pass == 1 ? 4.0 : 0.2), step = span / 25.0, centre = bestCents;
		for (double c = centre - span; c <= centre + span; c += step) {
			double size = sizeAt(x, hz * std::pow(2.0, c / 1200.0), rate);
			if (size > best) {
				best = size;
				bestCents = c;
			}
		}
	}
	return bestCents;
}

// ---------------------------------------------------------------- the laws

TEST(laws) {
	check(std::fabs(inputGain(0.25f) - 1.f) < 1e-5f, "INPUT a quarter of the way up is 0 dB");
	check(std::fabs(db(inputGain(0.f)) + 12.0) < 1e-3 && std::fabs(db(inputGain(1.f)) - 36.0) < 1e-3, "and runs from -12 to +36 dB");
	check(levelGain(0.f) == 0.f && levelGain(0.75f) == 1.f && std::fabs(levelGain(1.f) - 2.f) < 1e-4f, "LEVEL: nothing, 0 dB at three quarters, +6 dB at the top");
	check(std::fabs(splitLowHz(0.f) - 40.f) < 0.01f && std::fabs(splitLowHz(1.f) - 800.f) < 0.1f, "the low split runs from 40 to 800 Hz");
	check(std::fabs(splitHighHz(0.f) - 800.f) < 0.1f && std::fabs(splitHighHz(1.f) - 10000.f) < 1.f, "the high split from 800 Hz to 10 kHz");
	Controls c;
	check(std::fabs(splitLowHz(c.splitLow) - 150.f) < 1.f && std::fabs(splitHighHz(c.splitHigh) - 2000.f) < 10.f,
		f("as they start, 150 Hz and 2 kHz (%.1f, %.1f)", splitLowHz(c.splitLow), splitHighHz(c.splitHigh)));
	check(circuitGain(WARM, 0.f) == 1.f && std::fabs(db(circuitGain(WARM, 1.f)) - 30.0) < 1e-3, "WARM has 30 dB of gain at full");
	check(std::fabs(db(circuitGain(HARD, 1.f)) - 50.0) < 1e-3 && std::fabs(db(circuitGain(FUZZ, 1.f)) - 70.0) < 1e-3, "HARD 50 dB, FUZZ 70 dB");
	check(circuitGain(FOLD, 0.f) == 1.f && circuitGain(FOLD, 1.f) == 12.f, "FOLD pushes the wave up to twelve times past its limit");
	for (int k = 0; k < CIRCUITS; k++)
		check(std::fabs(shape(k, 0.f)) < 1e-6f, std::string(NAMES[k]) + ": nothing in, nothing out");
	check(shape(HARD, 3.f) == 1.f && shape(HARD, -3.f) == -1.f && std::fabs(shape(HARD, 0.4f) + shape(HARD, -0.4f)) < 1e-6f, "HARD has a flat top and is even both ways");
	check(std::fabs(shape(WARM, 3.f)) < 0.75f * std::fabs(shape(WARM, -3.f)), f("WARM clips sooner one way than the other (%.2f, %.2f)", shape(WARM, 3.f), shape(WARM, -3.f)));
	check(std::fabs(shape(FOLD, 1.f) - 2.f / (float) PI) < 1e-5f && std::fabs(shape(FOLD, 2.f)) < 1e-5f && shape(FOLD, 3.f) < 0.f, "FOLD turns back past its limit, and on through nothing");
	bool sane = true;
	for (int k = 0; k < CIRCUITS; k++)
		for (int i = 0; i <= 20; i++) {
			float g = compensation(k, i / 20.f);
			sane = sane && std::isfinite(g) && g > 0.05f && g < 20.f;
		}
	check(sane, "what makes up the loudness is a sensible size everywhere");
	check(std::fabs(tuneHz(0.f, 0.f) - 261.6256f) < 0.01f && std::fabs(tuneHz(-1.f / 3.f, 0.f) - 130.8128f) < 0.01f, "TUNE in the middle is C4; as it starts, C3");
	check(std::fabs(tuneHz(0.f, 1.f) - 523.2511f) < 0.02f && std::fabs(tuneHz(1.f, 0.f) - 2093.005f) < 0.1f, "1 V is an octave, and TUNE reaches three either way");
	check(std::fabs(followerSeconds(0.f) - 0.01f) < 1e-5f && std::fabs(followerSeconds(1.f) - 2.f) < 1e-3f, "SPEED runs from 10 ms to 2 s");
	check(starvedSupply(0.f) == 1.f && starvedSupply(1.f) == 0.25f && starvedGate(0.f) == 0.f && starvedGate(1.f) > 0.1f, "STARVE leaves a quarter of the supply and swallows what is small");
	check(feedbackGain(0.f) == 0.f && feedbackGain(1.f) > 1.f, "FEEDBACK goes from nothing to more than comes round");
}

// ---------------------------------------------------------------- clean

TEST(clean) {
	static const double tones[] = {30, 75, 150, 300, 548, 1000, 2000, 4000, 8000, 15000};
	for (int m = 0; m < 3; m++) {
		double worst = 0;
		for (double hz : tones) {
			Rig r;
			r.c.mix = m * 0.5f;
			std::vector<float> y = r.sine(hz, 5.0, 48000, 24000);
			worst = std::max(worst, std::fabs(db(sizeAt(y, hz) / 5.0)));
		}
		check(worst < 0.1, f("with no drive and MIX at %.1f, every pitch comes out the size it went in (%.3f dB out at worst)", m * 0.5, worst));
	}
	{
		// the undriven sound and the three bands added together are the same thing, sample for sample
		Rig a, b;
		a.c.mix = 0.f;
		b.c.mix = 1.f;
		double apart = 0;
		uint32_t n = 1;
		for (int i = 0; i < 20000; i++) {
			n = n * 1664525u + 1013904223u;
			float x = 5.f * ((float) (n >> 8) / 8388608.f - 1.f);
			apart = std::max(apart, (double) std::fabs(a.step(x) - b.step(x)));
		}
		check(apart < 2e-3, f("no drive: MIX makes no difference at all (%.2g V apart at most)", apart));
	}
	{
		// held back by LATENCY samples and no more: a slow sine comes out that much late
		Rig r;
		r.c.splitLow = 1.f;
		r.c.splitHigh = 1.f;
		std::vector<float> y = r.sine(5.0, 5.0, 48000, 0);
		// the split turns the phase as well: far under a split, that is a delay of this many samples
		double turned = 0;
		for (double hz : {800.0, 10000.0})
			turned += 2.0 * (1.0 / 0.54119610 + 1.0 / 1.30656296) / (2.0 * 48000.0 * std::tan(PI * hz / 48000.0)) * 48000.0;
		double late = 0;
		for (int i = 30000; i < 48000; i++)
			late = std::max(late, std::fabs(y[i] - 5.0 * std::sin(2.0 * PI * 5.0 * (i - LATENCY - turned) / 48000.0)));
		check(late < 0.005, f("the sound is held back %.0f samples, and by the split's turning of it (%.1f more far under it): %.4f V from that", (double) LATENCY, turned, late));
	}
	{
		Rig m;
		bool both = true;
		for (int i = 0; i < 4000; i++) {
			m.step((float) (5.0 * std::sin(2.0 * PI * 440.0 * i / 48000.0)), 3.f);
			both = both && m.frame.out[0] == m.frame.out[1];
		}
		check(both, "one input: both outputs carry the same");
		Rig s;
		s.c.stereo = true;
		double leak = 0, there = 0;
		for (int i = 0; i < 8000; i++) {
			s.step((float) (5.0 * std::sin(2.0 * PI * 440.0 * i / 48000.0)), 0.f);
			leak = std::max(leak, (double) std::fabs(s.frame.out[1]));
			there = std::max(there, (double) std::fabs(s.frame.out[0]));
		}
		check(leak < 1e-6 && there > 4.9, "two inputs: each side is its own");
	}
}

// ---------------------------------------------------------------- the split

TEST(split) {
	// one band heard alone, and how much of a pitch gets through it
	auto through = [](int band, double hz) {
		Rig r;
		r.c.band[band].solo = true;
		std::vector<float> y = r.sine(hz, 5.0, 48000, 24000);
		return db(sizeAt(y, hz) / 5.0);
	};
	check(std::fabs(through(0, 37.5)) < 0.3, f("LOW passes what is well under the split (%.2f dB)", through(0, 37.5)));
	check(std::fabs(through(0, 150.0) + 6.0) < 0.3, f("is 6 dB down at the split (%.2f dB)", through(0, 150.0)));
	check(std::fabs(through(0, 300.0) + 48.0) < 2.0, f("and 48 dB down an octave over it (%.1f dB)", through(0, 300.0)));
	check(std::fabs(through(1, 548.0)) < 1.0, f("MID passes its own middle (%.2f dB)", through(1, 548.0)));
	check(std::fabs(through(1, 150.0) + 6.0) < 0.5 && std::fabs(through(1, 2000.0) + 6.0) < 0.5, f("and is 6 dB down at both splits (%.2f, %.2f dB)", through(1, 150.0), through(1, 2000.0)));
	check(std::fabs(through(1, 75.0) + 48.0) < 2.0 && std::fabs(through(1, 4000.0) + 48.0) < 2.0, f("and 48 dB down an octave outside them (%.1f, %.1f dB)", through(1, 75.0), through(1, 4000.0)));
	check(std::fabs(through(2, 8000.0)) < 0.3 && std::fabs(through(2, 2000.0) + 6.0) < 0.3 && std::fabs(through(2, 1000.0) + 48.0) < 2.0,
		f("HIGH: all of 8 kHz, 6 dB down at the split, 48 dB down an octave under (%.2f, %.2f, %.1f dB)", through(2, 8000.0), through(2, 2000.0), through(2, 1000.0)));
	{
		// the splits move
		Rig r;
		r.c.splitLow = 1.f;
		r.c.band[0].solo = true;
		std::vector<float> y = r.sine(800.0, 5.0, 48000, 24000);
		check(std::fabs(db(sizeAt(y, 800.0) / 5.0) + 6.0) < 0.3, "SPLIT LOW at the top puts the split at 800 Hz");
	}
	{
		// a band's LEVEL, and a band that is driven leaves the others alone
		Rig r;
		r.c.band[1].level = 1.f;
		std::vector<float> y = r.sine(548.0, 1.0, 48000, 24000);
		check(std::fabs(db(sizeAt(y, 548.0)) - 5.6) < 0.7, f("a band's LEVEL at the top is about 6 dB more of it (%.2f dB)", db(sizeAt(y, 548.0))));
		Rig low;
		low.c.band[1].drive = low.c.band[2].drive = 1.f;
		low.c.band[1].circuit = HARD;
		std::vector<float> z = low.sine(40.0, 5.0, 48000, 24000);
		double second = sizeAt(z, 80.0), third = sizeAt(z, 120.0);
		check(std::fabs(db(sizeAt(z, 40.0) / 5.0)) < 0.5 && db(std::max(second, third) / 5.0) < -45.0,
			f("the clean low end: with the other two at full, 40 Hz comes through whole (%.2f dB, harmonics %.1f dB)", db(sizeAt(z, 40.0) / 5.0), db(std::max(second, third) / 5.0)));
	}
}

// ---------------------------------------------------------------- the circuits

TEST(circuits) {
	const double hz = 548.0; // the middle of the middle band
	for (int k = 0; k < CIRCUITS; k++) {
		const std::string name = NAMES[k];
		// loudness held across DRIVE, for a 5 V sine
		double low = 1e9, high = -1e9;
		for (int i = 1; i <= 10; i++) {
			Rig r;
			r.all(k, i / 10.f);
			std::vector<float> y = r.sine(hz, 5.0, 36000, 12000);
			double level = db(rms(y) / (5.0 / std::sqrt(2.0)));
			low = std::min(low, level);
			high = std::max(high, level);
		}
		std::printf("  %s, a 5 V sine across DRIVE: %+.2f to %+.2f dB\n", NAMES[k], low, high);
		check(low > -1.5 && high < 1.5, name + f(": as loud as it went in from one end of DRIVE to the other (%.1f to %.1f dB)", low, high));

		// nothing left at 0 Hz, and how even its clipping is
		Rig r;
		r.all(k, 0.6f);
		std::vector<float> y = r.sine(hz, 5.0, 48000, 24000);
		check(std::fabs(mean(y)) < 0.02, name + f(": nothing left at 0 Hz (%.4f V)", mean(y)));
		double second = db(sizeAt(y, 2 * hz) / sizeAt(y, hz)), third = db(sizeAt(y, 3 * hz) / sizeAt(y, hz));
		if (k == WARM || k == FUZZ)
			check(second > -40.0, name + f(": clips unevenly, so the octave is in it (%.1f dB under the note)", second));
		else
			check(second < -55.0, name + f(": clips evenly, so the octave is not (%.1f dB)", second));
		check(third > -40.0, name + f(": and the harmonics a clipped wave has are there (%.1f dB)", third));

		// it never gets past the ceiling
		Rig loud;
		loud.all(k, 1.f);
		loud.c.input = 1.f;
		loud.c.output = 1.f;
		check(most(loud.sine(hz, 10.0, 12000)) <= CEILING, name + ": nothing comes out over the ceiling");
	}
	{
		// gain: a small signal is made larger, and more so by more DRIVE
		Rig a, b;
		a.all(HARD, 0.2f);
		b.all(HARD, 0.8f);
		double small = rms(a.sine(hz, 0.01, 36000, 12000)), large = rms(b.sine(hz, 0.01, 36000, 12000));
		check(db(large / small) > 20.0, f("HARD: more DRIVE is more gain for something small (%.1f dB more)", db(large / small)));
	}
	{
		// FUZZ lets go of a quiet note
		Rig r;
		r.all(FUZZ, 0.5f);
		double quiet = rms(r.sine(hz, 0.01, 36000, 12000));
		Rig w;
		w.all(WARM, 0.5f);
		double kept = rms(w.sine(hz, 0.01, 36000, 12000));
		check(quiet < 1e-3 && kept > 0.01, f("FUZZ lets go of a note too quiet for it, where WARM does not (%.5f V against %.4f V)", quiet, kept));
	}
	{
		// FOLD: more DRIVE is more folds, not more level
		Rig a, b;
		a.all(FOLD, 0.3f);
		b.all(FOLD, 1.f);
		std::vector<float> ya = a.sine(110.0, 5.0, 48000, 24000), yb = b.sine(110.0, 5.0, 48000, 24000);
		auto upper = [](const std::vector<float>& y) {
			double sum = 0;
			for (int h = 9; h <= 25; h += 2)
				sum += sizeAt(y, 110.0 * h);
			return sum;
		};
		check(upper(yb) > 4.0 * upper(ya), f("FOLD: more DRIVE puts more of the sound high up (%.2f V against %.2f V)", upper(yb), upper(ya)));
	}
	{
		// a band's circuit is its own
		Rig r;
		r.c.band[0].circuit = FOLD;
		r.c.band[1].circuit = HARD;
		r.c.band[1].drive = 0.7f;
		std::vector<float> y = r.sine(hz, 5.0, 48000, 24000);
		check(db(sizeAt(y, 2 * hz) / sizeAt(y, hz)) < -50.0 && db(sizeAt(y, 3 * hz) / sizeAt(y, hz)) > -30.0, "each band has the circuit it was given");
	}
}

// What is in a recording that is not the note or one of its harmonics, against the note.
static double strays(const std::vector<float>& y, double hz, double rate) {
	double total = 0;
	for (float v : y)
		total += (double) v * v;
	total /= y.size();
	double m = mean(y), named = m * m, note = 0;
	for (int h = 1; h * hz < 0.5 * rate; h++) {
		double size = sizeAt(y, h * hz, rate);
		named += 0.5 * size * size;
		if (h == 1)
			note = 0.5 * size * size;
	}
	return 10.0 * std::log10(std::max(1e-15, total - named) / std::max(1e-15, note));
}

TEST(aliasing) {
	for (int k = 0; k < CIRCUITS; k++) {
		double at[3];
		static const int factors[3] = {2, 4, 8};
		for (int i = 0; i < 3; i++) {
			Rig r;
			r.all(k, 1.f);
			r.c.oversample = factors[i];
			at[i] = strays(r.sine(997.0, 5.0, 72000, 24000), 997.0, 48000.0);
		}
		Rig r;
		r.all(k, 1.f);
		double high = strays(r.sine(4999.0, 5.0, 72000, 24000), 4999.0, 48000.0);
		std::printf("  %s at full, what is not the note or a harmonic: 1 kHz %.1f / %.1f / %.1f dB at 2, 4 and 8 times; 5 kHz %.1f dB at 4 times\n", NAMES[k], at[0], at[1], at[2], high);
		check(at[1] < -60.0, std::string(NAMES[k]) + f(": a 1 kHz sine at full drive leaves little that is not a harmonic (%.1f dB)", at[1]));
		check(at[2] < at[0] + 1.0, std::string(NAMES[k]) + ": and less of it at 8 times than at 2");
		// FUZZ at full is 70 dB of gain into two stages: all but a square wave, the hardest thing there is to keep clean
		check(high < (k == FUZZ ? -35.0 : -40.0), std::string(NAMES[k]) + f(": a 5 kHz sine (%.1f dB)", high));
	}
}

// ---------------------------------------------------------------- the supply

TEST(supply) {
	{
		Rig r;
		r.all(WARM, 0.5f);
		r.c.starve = 1.f;
		double quiet = rms(r.sine(548.0, 0.3, 36000, 12000));
		check(std::fabs(r.engine.supply() - 0.25f) < 0.01f, f("STARVE at full leaves a quarter of the supply (%.3f)", r.engine.supply()));
		Rig whole;
		whole.all(WARM, 0.5f);
		double before = rms(whole.sine(548.0, 0.3, 36000, 12000));
		check(db(quiet / before) < -50.0, f("starved, something quiet is swallowed (%.1f dB)", db(quiet / before)));
		Rig loud;
		loud.all(WARM, 0.5f);
		loud.c.starve = 1.f;
		double through = rms(loud.sine(548.0, 5.0, 36000, 12000));
		check(through > 0.3 && through < 2.5, f("and something loud still gets through, smaller (%.2f V)", through));
		Rig half;
		half.all(WARM, 0.5f);
		half.c.starve = 0.5f;
		std::vector<float> y = half.sine(548.0, 5.0, 48000, 24000);
		Rig none;
		none.all(WARM, 0.5f);
		std::vector<float> z = none.sine(548.0, 5.0, 48000, 24000);
		check(rms(y) < rms(z), "half starved it is quieter than whole");
	}
	{
		// a band with no drive does not know the supply is there
		Rig r;
		r.c.starve = 1.f;
		r.c.sag = 1.f;
		std::vector<float> y = r.sine(548.0, 5.0, 48000, 24000);
		check(std::fabs(db(sizeAt(y, 548.0) / 5.0)) < 0.1, "with no drive, STARVE and SAG change nothing");
	}
	{
		Rig r;
		r.all(HARD, 0.7f);
		r.c.sag = 1.f;
		r.silence(4800);
		check(r.engine.supply() > 0.99f, "SAG: at rest the supply is whole");
		std::vector<float> burst = r.sine(548.0, 5.0, 9600);
		float dipped = r.engine.supply();
		check(dipped < 0.8f && dipped > 0.3f, f("a burst pulls it down (to %.2f)", dipped));
		double first = most(std::vector<float>(burst.begin() + 100, burst.begin() + 500)), last = most(std::vector<float>(burst.end() - 400, burst.end()));
		check(last < 0.9 * first, f("and squeezes the sound with it (%.2f V, then %.2f V)", first, last));
		r.silence(96000);
		check(r.engine.supply() > 0.97f, f("and it comes back (%.3f)", r.engine.supply()));
		Rig none;
		none.all(HARD, 0.7f);
		none.sine(548.0, 5.0, 9600);
		check(none.engine.supply() == 1.f, "with SAG at nothing it does not move");
	}
}

// ---------------------------------------------------------------- the loop

// The loop left to itself: what it settles to.
static std::vector<float> howl(Rig& r, double seconds = 2.0) {
	r.silence((int) (r.rate * seconds));
	return r.silence((int) r.rate);
}

TEST(feedback) {
	{
		Rig r;
		std::vector<float> y = r.sine(440.0, 5.0, 24000, 12000);
		check(!r.engine.looping() && std::fabs(db(sizeAt(y, 440.0) / 5.0)) < 0.1, "with FEEDBACK at nothing there is no loop");
	}
	// in tune, by itself, across the range and for each circuit
	static const double notes[] = {32.7032, 65.4064, 130.8128, 220.0, 261.6256, 523.2511, 1046.502};
	static const char* const names[] = {"C1", "C2", "C3", "A3", "C4", "C5", "C6"};
	for (int k = 0; k < CIRCUITS; k++) {
		double worst = 0;
		std::string report;
		bool sounding = true;
		for (int n = 0; n < 7; n++) {
			Rig r;
			r.all(k, 0.5f);
			r.c.feedback = 0.8f;
			r.c.tune = 0.f;
			r.c.voct = (float) std::log2(notes[n] / 261.6256);
			if (k == FUZZ)
				r.sine(notes[n] * 1.5, 2.0, 2400); // it lets go of what is quiet, the loop's own hiss with it: it wants a note to wake it
			std::vector<float> y = howl(r);
			double off = centsOff(y, notes[n]);
			worst = std::max(worst, std::fabs(off));
			sounding = sounding && rms(y) > 0.5;
			report += std::string(" ") + names[n] + f(" %+.1f", off);
		}
		std::printf("  %s, the loop by itself, cents out:%s\n", NAMES[k], report.c_str());
		check(sounding, std::string(NAMES[k]) + (k == FUZZ ? ": once woken, the loop holds itself up" : ": the loop holds itself up with nothing coming in"));
		check(worst < 5.0, std::string(NAMES[k]) + f(": and is within 5 cents from C1 to C6 (%.1f at worst)", worst));
	}
	{
		Rig r;
		r.all(FUZZ, 0.5f);
		r.c.feedback = 0.8f;
		check(most(howl(r, 1.0)) < 1e-3, "FUZZ: left alone, the loop stays asleep");
	}
	{
		// 1 V an octave
		Rig a, b;
		a.all(WARM, 0.5f);
		b.all(WARM, 0.5f);
		a.c.feedback = b.c.feedback = 0.8f;
		b.c.voct = 1.f;
		double low = centsOff(howl(a), 130.8128), high = centsOff(howl(b), 261.6256);
		check(std::fabs(high - low) < 5.0, f("1 V at V/OCT is an octave (%.1f cents from one)", high - low));
	}
	{
		// turned over: the octave below
		Rig r;
		r.all(WARM, 0.5f);
		r.c.feedback = 0.8f;
		r.c.inverted = true;
		std::vector<float> y = howl(r);
		check(rms(y) > 0.5 && std::fabs(centsOff(y, 65.4064)) < 10.0, f("turned over, the loop sounds an octave lower (%.1f cents from it)", centsOff(y, 65.4064)));
	}
	{
		// DAMP: open, more of the sound is above the note
		Rig open, shut;
		open.all(WARM, 0.6f);
		shut.all(WARM, 0.6f);
		open.c.feedback = shut.c.feedback = 0.8f;
		open.c.damp = 0.f;
		shut.c.damp = 1.f;
		std::vector<float> a = howl(open), b = howl(shut);
		check(rms(a) > 0.5 && rms(b) > 0.5, "the loop sounds with DAMP at either end");
		std::printf("  DAMP open: %.1f cents out, and %.1f dB of the octave; shut: %.1f dB\n", centsOff(a, 130.8128), db(sizeAt(a, 261.6256) / sizeAt(a, 130.8128)), db(sizeAt(b, 261.6256) / sizeAt(b, 130.8128)));
		check(std::fabs(centsOff(b, 130.8128)) < 5.0, f("and shut, it is in tune (%.1f cents)", centsOff(b, 130.8128)));
	}
	{
		// under the point where it holds itself up, with no drive, the loop is a resonance at the pitch
		Rig on, off;
		on.c.feedback = off.c.feedback = 0.6f;
		double at = db(sizeAt(on.sine(130.8128, 0.2, 96000, 48000), 130.8128) / 0.2);
		double away = db(sizeAt(off.sine(185.0, 0.2, 96000, 48000), 185.0) / 0.2);
		check(at > 8.0 && at < 13.0 && away < 0.0, f("low FEEDBACK with no drive lifts a note at the pitch and not one between (%.1f dB against %.1f dB)", at, away));
		on.silence(48000);
		check(most(on.silence(4800)) < 0.01, "and dies away when the note stops");
	}
	{
		// it cannot run away
		Rig r;
		r.all(FUZZ, 1.f);
		r.c.feedback = 1.f;
		r.c.input = 1.f;
		r.c.output = 1.f;
		for (int b = 0; b < BANDS; b++)
			r.c.band[b].level = 1.f;
		double top = 0;
		bool finite = true;
		uint32_t n = 99;
		for (int i = 0; i < 96000; i++) {
			n = n * 1664525u + 1013904223u;
			float y = r.step(10.f * ((float) (n >> 8) / 8388608.f - 1.f));
			finite = finite && std::isfinite(y);
			top = std::max(top, (double) std::fabs(y));
		}
		check(finite && top <= CEILING, f("everything at full with noise coming in: it stays inside the ceiling (%.2f V)", top));
		Rig bare;
		bare.c.feedback = 1.f;
		for (int b = 0; b < BANDS; b++)
			bare.c.band[b].level = 1.f;
		std::vector<float> y = howl(bare, 3.0);
		check(most(y) <= CEILING && std::isfinite(rms(y)), f("and with no drive at all the loop is held (%.2f V)", most(y)));
	}
}

// ---------------------------------------------------------------- the follower

TEST(follower) {
	{
		Rig r;
		r.c.speed = 0.f;
		r.sine(440.0, 5.0, 9600);
		check(r.frame.env > 6.f && r.frame.env <= 10.f, f("ENV OUT rises with a 5 V sine (%.2f V)", r.frame.env));
		r.silence(9600);
		check(r.frame.env < 0.01f, f("and falls when it stops (%.4f V)", r.frame.env));
		Rig slow;
		slow.c.speed = 1.f;
		slow.sine(440.0, 5.0, 9600);
		slow.silence(9600);
		check(slow.frame.env > 5.f, f("slowly, with SPEED up (%.2f V after a fifth of a second)", slow.frame.env));
	}
	{
		Rig r;
		r.c.sidechained = true;
		for (int i = 0; i < 9600; i++)
			r.step((float) (5.0 * std::sin(2.0 * PI * 440.0 * i / 48000.0)), 0.f, 0.f);
		check(r.frame.env < 0.01f, "with a cable at SIDECHAIN the follower does not hear the input");
		for (int i = 0; i < 9600; i++)
			r.step(0.f, 0.f, 8.f);
		check(r.frame.env > 9.9f, "it hears the sidechain");
	}
	{
		// to the right: loud playing drives harder
		Rig loud, quiet;
		loud.c.env = quiet.c.env = 1.f;
		loud.all(HARD, 0.f);
		quiet.all(HARD, 0.f);
		std::vector<float> a = loud.sine(548.0, 5.0, 48000, 24000), b = quiet.sine(548.0, 0.05, 48000, 24000);
		double harsh = db(sizeAt(a, 3 * 548.0) / sizeAt(a, 548.0)), soft = db(sizeAt(b, 3 * 548.0) / sizeAt(b, 548.0));
		check(harsh > -25.0 && soft < -50.0, f("ENV to the right: a loud note breaks up and a quiet one stays clean (third harmonic %.1f dB against %.1f dB)", harsh, soft));
	}
	{
		// to the left: loud playing backs the drive off
		Rig backed, plain;
		backed.c.env = -1.f;
		backed.all(HARD, 0.6f);
		plain.all(HARD, 0.6f);
		std::vector<float> a = backed.sine(548.0, 5.0, 48000, 24000), b = plain.sine(548.0, 5.0, 48000, 24000);
		double with = db(sizeAt(a, 3 * 548.0) / sizeAt(a, 548.0)), without = db(sizeAt(b, 3 * 548.0) / sizeAt(b, 548.0));
		check(with < without - 15.0, f("ENV to the left: a loud note is cleaned up (third harmonic %.1f dB against %.1f dB)", with, without));
	}
	{
		// the DRIVE for all of them is added to each band's own
		Rig a, b;
		a.c.drive = 0.5f;
		b.all(WARM, 0.5f);
		double apart = 0;
		for (int i = 0; i < 12000; i++) {
			float x = (float) (5.0 * std::sin(2.0 * PI * 548.0 * i / 48000.0));
			apart = std::max(apart, (double) std::fabs(a.step(x) - b.step(x)));
		}
		check(apart < 1e-6, "the DRIVE for all three is the same as turning each one up");
	}
}

// ---------------------------------------------------------------- the rest

TEST(repeatable) {
	Rig a(48000.f, 5), b(48000.f, 5), other(48000.f, 6);
	Rig* rigs[] = {&a, &b, &other};
	for (Rig* r : rigs) {
		r->all(FUZZ, 0.7f);
		r->c.feedback = 0.7f;
		r->c.sag = 0.5f;
	}
	bool same = true, differs = false;
	for (int i = 0; i < 48000; i++) {
		float x = (float) (2.0 * std::sin(2.0 * PI * 97.0 * i / 48000.0));
		float ya = a.step(x), yb = b.step(x), yo = other.step(x);
		same = same && ya == yb;
		differs = differs || ya != yo;
	}
	check(same, "the same seed gives the same sound");
	check(differs, "and another seed another");
}

TEST(survives_anything) {
	static const float rates[] = {44100.f, 48000.f, 96000.f, 192000.f};
	for (float rate : rates) {
		for (int by = 2; by <= 8; by *= 2) {
			Rig r(rate);
			r.c.stereo = true;
			r.c.oversample = by;
			r.c.feedback = 0.9f;
			r.c.sag = r.c.starve = 0.5f;
			r.c.env = 1.f;
			bool fine = true;
			uint32_t n = 3;
			for (int i = 0; i < 20000; i++) {
				n = n * 1664525u + 1013904223u;
				if (i % 2000 == 0) {
					r.all((int) ((n >> 20) % CIRCUITS), (float) ((n >> 10) & 1023) / 1023.f);
					r.c.splitLow = (float) ((n >> 4) & 255) / 255.f;
					r.c.splitHigh = (float) ((n >> 12) & 255) / 255.f;
					r.c.tune = (float) ((n >> 6) & 255) / 127.5f - 1.f;
					r.c.inverted = (n >> 3) & 1;
				}
				float x = 20.f * ((float) (n >> 8) / 8388608.f - 1.f);
				if (i == 5000)
					x = std::numeric_limits<float>::quiet_NaN();
				if (i == 6000)
					x = std::numeric_limits<float>::infinity();
				if (i == 7000)
					x = -1e30f;
				r.step(x, -x, x);
				fine = fine && std::isfinite(r.frame.out[0]) && std::isfinite(r.frame.out[1]) && std::isfinite(r.frame.env)
					&& std::fabs(r.frame.out[0]) <= CEILING && std::fabs(r.frame.out[1]) <= CEILING;
			}
			check(fine, f("at %.0f Hz and %.0f times, with everything moving and bad numbers coming in, what comes out is sound", rate, by));
		}
	}
	{
		// the pitch of the loop does not depend on the sample rate
		Rig r(96000.f);
		r.all(WARM, 0.5f);
		r.c.feedback = 0.8f;
		std::vector<float> y = howl(r);
		check(std::fabs(centsOff(y, 130.8128, 96000.0)) < 5.0, f("at 96 kHz the loop is in tune too (%.1f cents)", centsOff(y, 130.8128, 96000.0)));
	}
}

TEST(cost) {
	for (int kind = 0; kind < 3; kind++) {
		Rig r;
		r.c.stereo = true;
		if (kind >= 1)
			r.all(kind == 1 ? WARM : FUZZ, 0.7f);
		if (kind == 2) {
			r.c.feedback = 0.6f;
			r.c.sag = r.c.starve = 0.4f;
			r.c.env = 0.5f;
		}
		auto t0 = std::chrono::steady_clock::now();
		float sum = 0.f;
		const int seconds = 10;
		for (int i = 0; i < 48000 * seconds; i++) {
			float x = (float) (3.0 * std::sin(2.0 * PI * 220.0 * (i & 4095) / 48000.0));
			r.step(x, x);
			sum += r.frame.out[0];
		}
		double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		static const char* names[3] = {"with no drive", "with all three bands in WARM", "with all three in FUZZ, the loop, the supply and the follower"};
		std::printf("  stereo, %s: %.1f%% of one core (%g)\n", names[kind], 100.0 * took / seconds, sum);
		check(took < seconds * 0.25, "it costs well under a quarter of a core");
	}
}

int main() {
	RUN(laws);
	RUN(clean);
	RUN(split);
	RUN(circuits);
	RUN(aliasing);
	RUN(supply);
	RUN(feedback);
	RUN(follower);
	RUN(repeatable);
	RUN(survives_anything);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
