// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for the Blandan engine. A mixer has first of all to change nothing it
// was not asked to, so the clean path is checked to the sample; then each
// kind of wear is measured against what it says it does.
#include "../src/mixer/Blandan.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace blandan;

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

// A mixer with its controls and one sample's worth of jacks.
struct Rig {
	Mixer mixer;
	Controls c;
	Frame frame;
	explicit Rig(float sampleRate = 48000.f, uint32_t seed = 1234) {
		mixer.setSampleRate(sampleRate);
		mixer.seed(seed);
		quiet();
	}
	void quiet() { std::memset(&frame, 0, sizeof frame); }
	void use(int strip, bool stereo = false) {
		c.strip[strip].used = true;
		c.strip[strip].stereo = stereo;
	}
	void step() { mixer.process(c, frame); }
	// One strip fed the same thing for a while; the largest of the left output.
	float hold(int strip, float volts, int samples) {
		float most = 0.f;
		for (int i = 0; i < samples; i++) {
			frame.in[strip][0] = frame.in[strip][1] = volts;
			step();
			most = std::max(most, std::fabs(frame.out[0]));
		}
		return most;
	}
};

static float sine(double hz, int i, double sampleRate = 48000.0, double size = 5.0) {
	return (float) (size * std::sin(2.0 * PI * hz * i / sampleRate));
}

// The size of a sine of this pitch in a recording, by correlation.
static double sizeAt(const std::vector<float>& x, double hz, double sampleRate = 48000.0) {
	double re = 0, im = 0;
	for (size_t i = 0; i < x.size(); i++) {
		re += x[i] * std::cos(2.0 * PI * hz * i / sampleRate);
		im += x[i] * std::sin(2.0 * PI * hz * i / sampleRate);
	}
	return 2.0 * std::sqrt(re * re + im * im) / x.size();
}
static double db(double ratio) { return 20.0 * std::log10(ratio); }

// ---------------------------------------------------------------- the laws

TEST(laws) {
	check(faderGain(0.f) == 0.f, "the fader at the bottom is nothing");
	check(faderGain(0.75f) == 1.f, "three quarters up is exactly 0 dB");
	check(std::fabs(faderGain(1.f) - 2.f) < 1e-4f, f("the top is +6 dB (%.5f)", faderGain(1.f)));
	float before = -1.f;
	bool rising = true;
	for (int i = 0; i <= 100; i++) {
		float g = faderGain(i / 100.f);
		rising = rising && g > before;
		before = g;
	}
	check(rising, "and it rises all the way");

	float l, r;
	panGains(0.f, false, l, r);
	check(l == 1.f && r == 1.f, "a mono strip in the middle is at full size on both sides");
	bool power = true;
	for (int i = -10; i <= 10; i++) {
		panGains(i / 10.f, false, l, r);
		power = power && std::fabs(l * l + r * r - 2.f) < 1e-4f;
	}
	check(power, "and keeps its power wherever it is put");
	panGains(-1.f, false, l, r);
	check(r == 0.f && std::fabs(l - 1.41421356f) < 1e-5f, "hard left it is nowhere on the right");
	panGains(1.f, false, l, r);
	check(l == 0.f, "and hard right nowhere on the left");
	panGains(-0.5f, true, l, r);
	check(l == 1.f && r < 1.f && r > 0.f, "a stereo strip balanced left: the left untouched, the right turned down");
	panGains(1.f, true, l, r);
	check(std::fabs(l) < 1e-6f && r == 1.f, "balanced hard right: only the right");

	check(std::fabs(lowCutHz(0.f) - 20.f) < 0.01f && std::fabs(lowCutHz(1.f) - 1000.f) < 0.5f, "LOW CUT runs from 20 Hz to 1 kHz");
	check(std::fabs(highCutHz(0.f) - 20000.f) < 1.f && std::fabs(highCutHz(1.f) - 1000.f) < 0.5f, "HIGH CUT from 20 kHz to 1 kHz");

	check(heat(3.3f, 0.f) == 3.3f, "no heat is no change");
	bool five = true, under = true, louder = true, odd = true;
	for (int a = 1; a <= 10; a++) {
		float amount = a / 10.f;
		five = five && std::fabs(heat(5.f, amount) - 5.f) < 1e-4f;
		for (int v = -200; v <= 200; v++) {
			float x = v / 10.f;
			under = under && std::fabs(heat(x, amount)) <= 5.f / std::tanh(3.f * amount) + 1e-4f;
			odd = odd && std::fabs(heat(x, amount) + heat(-x, amount)) < 1e-5f;
		}
		louder = louder && heat(1.f, amount) > 1.f;
	}
	check(five, "5 V stays 5 V however hot");
	check(under, "and nothing is pushed past the ceiling for that heat");
	check(louder, "what is under 5 V is pushed up towards it");
	check(odd, "alike both ways");
	check(heat(1.f, 0.01f) < 1.001f, f("a little heat is a little change (1 V to %.5f V)", heat(1.f, 0.01f)));

	check(overload(4.f, 0.f) == 4.f && overload(11.f, 0.f) == 11.f, "no overload is no change");
	bool held = true;
	for (int v = -400; v <= 400; v++)
		held = held && std::fabs(overload(v / 10.f, 1.f)) <= 10.f;
	check(held, "overload at full never passes 10 V");
	check(std::fabs(wowCents() - 25.f) < 0.5f, f("WOW at full is about 25 cents either way (%.2f)", wowCents()));
}

// ---------------------------------------------------------------- clean

TEST(clean) {
	for (float sampleRate : {44100.f, 48000.f, 96000.f}) {
		Rig rig(sampleRate);
		rig.use(3);
		bool same = true;
		for (int i = 0; i < 4000; i++) {
			float x = sine(440.0, i, sampleRate) + 0.3f * sine(3001.0, i, sampleRate);
			rig.frame.in[3][0] = x;
			rig.step();
			same = same && rig.frame.out[0] == x && rig.frame.out[1] == x;
		}
		check(same, f("at %.0f Hz, one cable into a strip comes out of both sides to the sample, from the first", sampleRate));
		check(rig.mixer.delaySamples() == (int) std::floor(0.006 * sampleRate + 0.5), "the tape's hold is 6 ms");
		check(!rig.mixer.delaying(), "and with no tape running nothing is held back");
	}
	{
		Rig rig;
		rig.use(0, true);
		bool same = true;
		for (int i = 0; i < 2000; i++) {
			rig.frame.in[0][0] = sine(300.0, i);
			rig.frame.in[0][1] = sine(700.0, i);
			rig.step();
			same = same && rig.frame.out[0] == rig.frame.in[0][0] && rig.frame.out[1] == rig.frame.in[0][1];
		}
		check(same, "a stereo strip: left to the left and right to the right, to the sample");
	}
	{
		// All twenty-four at once, each at a level and place of its own.
		Rig rig;
		for (int s = 0; s < STRIPS; s++) {
			rig.use(s, s % 2 == 1);
			rig.c.strip[s].level = 0.3f + 0.02f * s;
			rig.c.strip[s].pan = -1.f + s / 11.5f;
		}
		rig.c.desk.master = 0.6f;
		double worst = 0.0;
		for (int i = 0; i < 3000; i++) {
			double want[2] = {0, 0};
			for (int s = 0; s < STRIPS; s++) {
				float a = sine(100.0 + 37.0 * s, i, 48000.0, 1.0), b = sine(150.0 + 41.0 * s, i, 48000.0, 1.0);
				rig.frame.in[s][0] = a;
				rig.frame.in[s][1] = b;
				float l, r;
				panGains(rig.c.strip[s].pan, s % 2 == 1, l, r);
				double gain = faderGain(rig.c.strip[s].level);
				want[0] += a * gain * l;
				want[1] += (s % 2 == 1 ? b : a) * gain * r;
			}
			rig.step();
			for (int side = 0; side < 2; side++)
				worst = std::max(worst, std::fabs(rig.frame.out[side] - want[side] * faderGain(0.6f)));
		}
		check(worst < 2e-5, f("twenty-four strips: the mix is the sum of each at its level and place (worst %.2g V off)", worst));
	}
	{
		Rig rig;
		rig.use(5);
		rig.c.strip[5].level = 0.f;
		check(rig.hold(5, 5.f, 2000) == 0.f, "a fader at the bottom lets nothing through");
		Rig idle;
		idle.frame.in[2][0] = 5.f; // nothing is plugged into strip 3, whatever its jack reads
		idle.step();
		check(idle.frame.out[0] == 0.f, "a strip with nothing plugged in adds nothing");
	}
	{
		// The VCA jack is read every sample.
		Rig rig;
		rig.use(0);
		bool same = true;
		for (int i = 0; i < 2000; i++) {
			float x = sine(500.0, i), v = 0.5f + 0.5f * (float) std::sin(i * 0.4);
			rig.frame.in[0][0] = x;
			rig.c.strip[0].vca = v;
			rig.step();
			same = same && rig.frame.out[0] == x * v;
		}
		check(same, "the VCA input scales the strip sample by sample, with no smoothing of its own");
	}
}

// ---------------------------------------------------------------- no clicks

TEST(no_clicks) {
	auto largestStep = [](Rig& rig, int strip, int samples) {
		float most = 0.f, before = rig.frame.out[0];
		for (int i = 0; i < samples; i++) {
			rig.frame.in[strip][0] = 5.f;
			rig.step();
			most = std::max(most, std::fabs(rig.frame.out[0] - before));
			before = rig.frame.out[0];
		}
		return most;
	};
	Rig rig;
	rig.use(0);
	rig.hold(0, 5.f, 480);
	rig.c.strip[0].mute = true;
	float step = largestStep(rig, 0, 960);
	check(step < 0.03f, f("muting 5 V takes it away over 5 ms (largest step %.4f V)", step));
	check(rig.frame.out[0] == 0.f, "and then it is exactly gone");
	rig.c.strip[0].mute = false;
	step = largestStep(rig, 0, 960);
	check(step < 0.03f && rig.frame.out[0] == 5.f, f("and unmuting brings it exactly back (largest step %.4f V)", step));

	rig.c.strip[0].level = 0.f;
	step = largestStep(rig, 0, 960);
	check(step < 0.06f && rig.frame.out[0] == 0.f, f("a fader thrown to the bottom (largest step %.4f V)", step));
	rig.c.strip[0].level = 0.75f;
	largestStep(rig, 0, 960);
	rig.c.strip[0].pan = 1.f;
	step = largestStep(rig, 0, 960);
	check(step < 0.1f && rig.frame.out[0] == 0.f, f("a pan thrown hard over (largest step %.4f V)", step));
	rig.c.strip[0].pan = 0.f;
	largestStep(rig, 0, 960);
	rig.c.desk.master = 0.f;
	step = largestStep(rig, 0, 960);
	check(step < 0.06f && rig.frame.out[0] == 0.f, f("the master thrown to the bottom (largest step %.4f V)", step));
}

// ---------------------------------------------------------------- solo, sends

TEST(solo_and_sends) {
	Rig rig;
	rig.use(0);
	rig.use(1);
	rig.c.strip[0].pan = -1.f;
	rig.c.strip[1].pan = 1.f;
	rig.c.strip[0].sendA = 1.f;
	rig.c.strip[1].sendA = 1.f;
	auto run = [&](int samples) {
		for (int i = 0; i < samples; i++) {
			rig.frame.in[0][0] = 1.f;
			rig.frame.in[1][0] = 2.f;
			rig.step();
		}
	};
	run(600);
	check(std::fabs(rig.frame.out[0] - 1.41421356f) < 1e-5f && std::fabs(rig.frame.out[1] - 2.f * 1.41421356f) < 1e-5f,
		"two strips, one each side");
	check(std::fabs(rig.frame.sends[0][0] - rig.frame.out[0]) < 1e-6f && std::fabs(rig.frame.sends[0][1] - rig.frame.out[1]) < 1e-6f,
		"a send at full, after the fader, is the strip as it is in the mix");
	rig.c.strip[1].solo = true;
	run(600);
	check(rig.frame.out[0] == 0.f && rig.frame.out[1] != 0.f, "one strip soloed: the other is silent");
	check(rig.frame.sends[0][0] == 0.f && rig.frame.sends[0][1] != 0.f, "in the sends too");
	rig.c.strip[0].solo = true;
	run(600);
	check(rig.frame.out[0] != 0.f && rig.frame.out[1] != 0.f, "both soloed: both are heard");
	rig.c.strip[0].solo = rig.c.strip[1].solo = false;
	rig.c.strip[1].mute = true;
	run(600);
	check(rig.frame.out[1] == 0.f && rig.frame.sends[0][1] == 0.f, "a muted strip is out of the mix and the sends");
	rig.c.strip[1].mute = false;

	// Before and after the fader.
	rig.c.strip[0].level = 0.f;
	rig.c.strip[0].sendB = 0.5f;
	run(600);
	check(rig.frame.sends[0][0] == 0.f && rig.frame.sends[1][0] == 0.f, "after the fader, a send follows the fader down");
	rig.c.desk.preB = true;
	run(600);
	check(rig.frame.sends[0][0] == 0.f && std::fabs(rig.frame.sends[1][0] - 0.25f * 1.41421356f) < 1e-5f,
		f("before the fader, it does not (send B at half: %.4f V of 1 V panned left)", rig.frame.sends[1][0]));
	rig.c.strip[0].mute = true;
	run(600);
	check(rig.frame.sends[1][0] == 0.f, "but a mute still takes it out");

	// Returns.
	Rig back;
	back.frame.returns[0][0] = 1.f;
	back.frame.returns[0][1] = -2.f;
	back.frame.returns[1][0] = 0.5f;
	back.c.desk.returnB = 0.5f;
	back.step();
	check(back.frame.out[0] == 1.25f && back.frame.out[1] == -2.f, "what comes back at the returns is added to the mix, at the return's level");
}

// ---------------------------------------------------------------- the cuts

TEST(cuts) {
	auto through = [](float lowCut, float highCut, double hz) {
		Rig rig;
		rig.use(0);
		rig.c.strip[0].lowCut = lowCut;
		rig.c.strip[0].highCut = highCut;
		std::vector<float> heard;
		for (int i = 0; i < 48000; i++) {
			rig.frame.in[0][0] = sine(hz, i, 48000.0, 1.0);
			rig.step();
			if (i >= 24000)
				heard.push_back(rig.frame.out[0]);
		}
		return db(sizeAt(heard, hz));
	};
	double at = lowCutHz(0.5f);
	check(std::fabs(through(0.5f, 0.f, at) + 3.0) < 0.3, f("LOW CUT at half is 3 dB down at %.0f Hz (%.2f dB)", at, through(0.5f, 0.f, at)));
	check(std::fabs(through(0.5f, 0.f, at / 4.0) + 24.0) < 1.0, f("and 24 dB down two octaves under it (%.2f dB)", through(0.5f, 0.f, at / 4.0)));
	check(std::fabs(through(0.5f, 0.f, at * 8.0)) < 0.2, f("and leaves what is well over it alone (%.2f dB)", through(0.5f, 0.f, at * 8.0)));
	// Measured low in its range: near the top of what the sample rate can
	// carry, a filter like this falls away faster than 12 dB an octave.
	at = highCutHz(1.f);
	check(std::fabs(through(0.f, 1.f, at) + 3.0) < 0.3, f("HIGH CUT at %.0f Hz is 3 dB down there (%.2f dB)", at, through(0.f, 1.f, at)));
	check(std::fabs(through(0.f, 1.f, at * 4.0) + 24.0) < 1.5, f("and about 24 dB down two octaves over it (%.2f dB)", through(0.f, 1.f, at * 4.0)));
	check(std::fabs(through(0.f, 1.f, at / 8.0)) < 0.2, f("and leaves what is well under it alone (%.2f dB)", through(0.f, 1.f, at / 8.0)));
	at = highCutHz(0.3f);
	check(std::fabs(through(0.f, 0.3f, at) + 3.0) < 0.3, f("and at %.0f Hz, 3 dB down there (%.2f dB)", at, through(0.f, 0.3f, at)));

	// Turned up from off while sound is passing: no jump.
	Rig rig;
	rig.use(0);
	float most = 0.f, before = 0.f;
	for (int i = 0; i < 9600; i++) {
		if (i == 4800)
			rig.c.strip[0].highCut = 0.02f, rig.c.strip[0].lowCut = 0.02f;
		rig.frame.in[0][0] = sine(200.0, i);
		rig.step();
		if (i > 4700 && i < 4900)
			most = std::max(most, std::fabs(rig.frame.out[0] - before));
		before = rig.frame.out[0];
	}
	check(most < 0.2f, f("a cut brought in while sound is passing does not click (largest step %.3f V against 0.13 V of the sound's own)", most));
}

// ---------------------------------------------------------------- drift

TEST(drift) {
	Rig rig;
	rig.use(0);
	rig.use(1);
	rig.c.strip[0].drift = rig.c.strip[1].drift = 1.f;
	double lo = 1e9, hi = -1e9, panLo = 1e9, panHi = -1e9, worst = 0.0;
	double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0;
	int n = 0;
	Rig one;
	one.use(0);
	one.c.strip[0].drift = 1.f;
	for (int i = 0; i < 48000 * 120; i++) {
		rig.frame.in[0][0] = rig.frame.in[1][0] = 1.f;
		rig.step();
		one.frame.in[0][0] = 1.f;
		one.step();
		if (i % BLOCK == BLOCK - 1) {
			double a = rig.mixer.driftLevel(0), b = rig.mixer.driftLevel(1);
			lo = std::min(lo, std::min(a, b));
			hi = std::max(hi, std::max(a, b));
			panLo = std::min(panLo, (double) rig.mixer.driftPlace(0));
			panHi = std::max(panHi, (double) rig.mixer.driftPlace(0));
			sumA += a, sumB += b, sumAA += a * a, sumBB += b * b, sumAB += a * b;
			n++;
			// One strip alone: its size in the mix is what the drift says.
			double size = std::sqrt((one.frame.out[0] * one.frame.out[0] + one.frame.out[1] * one.frame.out[1]) / 2.0);
			double want = std::pow(10.0, driftDecibels() * one.mixer.driftLevel(0) / 20.0);
			worst = std::max(worst, std::fabs(db(size / want)));
		}
	}
	check(lo >= -1.0 && hi <= 1.0, "DRIFT never leaves its range");
	check(lo < -0.5 && hi > 0.5, f("and uses a good part of it over two minutes (%.2f to %.2f)", lo, hi));
	check(panLo < -0.3 && panHi > 0.3, f("the place wanders as well (%.2f to %.2f)", panLo, panHi));
	double together = (sumAB / n - sumA / n * sumB / n) / std::sqrt((sumAA / n - sumA / n * sumA / n) * (sumBB / n - sumB / n * sumB / n));
	check(std::fabs(together) < 0.5, f("two strips do not move together (correlation %.2f)", together));
	check(worst < 0.05, f("the level in the mix is within %.3f dB of where the drift is, never more than 3 dB out", worst));
	std::printf("  drift: level %.2f to %.2f of its 3 dB, two strips' correlation %.2f\n", lo, hi, together);

	// The desk's WEAR turns it all down.
	Rig clean;
	clean.use(0);
	clean.c.strip[0].drift = clean.c.strip[0].wow = clean.c.strip[0].heat = clean.c.strip[0].dirt = 1.f;
	clean.c.desk.wear = 0.f;
	bool same = true;
	for (int i = 0; i < 48000; i++) {
		float x = sine(330.0, i);
		clean.frame.in[0][0] = x;
		clean.step();
		same = same && clean.frame.out[0] == x && clean.frame.out[1] == x;
	}
	check(same, "with the desk's WEAR at nothing, a strip with every wear knob at full is clean to the sample");
}

// ---------------------------------------------------------------- wow

TEST(wow) {
	// The pitch of a steady note through the tape, from where it crosses zero.
	Rig rig;
	rig.use(0);
	rig.c.strip[0].wow = 1.f;
	const double hz = 1000.0;
	double before = 0.0, lastCrossing = -1.0, most = 0.0, least = 0.0;
	std::vector<double> crossings;
	for (int i = 0; i < 48000 * 30; i++) {
		rig.frame.in[0][0] = sine(hz, i);
		rig.step();
		double v = rig.frame.out[0];
		if (i > 48000 && before < 0.0 && v >= 0.0)
			crossings.push_back(i - 1 + (-before) / (v - before));
		before = v;
	}
	(void) lastCrossing;
	// Over eight periods at a time, so that one crossing's error does not count.
	for (size_t k = 8; k < crossings.size(); k++) {
		double cents = 1200.0 * std::log2(8.0 * 48000.0 / (crossings[k] - crossings[k - 8]) / hz);
		most = std::max(most, cents);
		least = std::min(least, cents);
	}
	check(most > 0.8 * wowCents() && most < 1.05 * wowCents(), f("WOW at full bends the pitch up by about %.1f cents (%.2f)", wowCents(), most));
	check(least < -0.8 * wowCents() && least > -1.05 * wowCents(), f("and down by as much (%.2f)", least));
	std::printf("  wow at full: %.2f to %.2f cents\n", least, most);

	// Half the knob, half the bend.
	Rig half;
	half.use(0);
	half.c.strip[0].wow = 0.5f;
	crossings.clear();
	before = 0.0;
	for (int i = 0; i < 48000 * 30; i++) {
		half.frame.in[0][0] = sine(hz, i);
		half.step();
		double v = half.frame.out[0];
		if (i > 48000 && before < 0.0 && v >= 0.0)
			crossings.push_back(i - 1 + (-before) / (v - before));
		before = v;
	}
	double mostHalf = 0.0;
	for (size_t k = 8; k < crossings.size(); k++)
		mostHalf = std::max(mostHalf, std::fabs(1200.0 * std::log2(8.0 * 48000.0 / (crossings[k] - crossings[k - 8]) / hz)));
	check(mostHalf > 0.4 * wowCents() && mostHalf < 0.55 * wowCents(), f("at half, half as far (%.2f cents)", mostHalf));

	// One tape running holds every channel back alike.
	Rig both;
	both.use(0);
	both.use(1);
	both.c.strip[0].wow = 1.f;
	both.c.strip[1].pan = 1.f; // strip 2 alone on the right... and strip 1 is silent
	for (int i = 0; i < 4800; i++)
		both.step();
	check(both.mixer.delaying(), "with WOW up on one strip the tape is running");
	int hold = both.mixer.delaySamples();
	std::vector<float> sent, heard;
	bool same = true;
	for (int i = 0; i < 4000; i++) {
		float x = sine(777.0, i, 48000.0, 1.0);
		both.frame.in[1][0] = x;
		both.step();
		sent.push_back(x * 1.41421356f);
		heard.push_back(both.frame.out[1]);
		if (i >= hold)
			same = same && std::fabs(heard[i] - sent[i - hold]) < 1e-6f;
	}
	check(same, f("and a strip with no WOW of its own comes out untouched, %.0f samples late", hold));
	both.c.strip[0].wow = 0.f;
	float jump = 0.f, last = both.frame.out[1];
	for (int i = 4000; i < 4000 + 48000; i++) {
		both.frame.in[1][0] = sine(777.0, i, 48000.0, 1.0);
		both.step();
		jump = std::max(jump, std::fabs(both.frame.out[1] - last));
		last = both.frame.out[1];
	}
	check(!both.mixer.delaying(), "WOW turned back down: the tape stops, and nothing is held back");
	check(jump < 0.3f, f("and going from held back to not is a fade, not a jump (largest step %.3f V, the sound's own is 0.14 V)", jump));
	bool again = true;
	for (int i = 0; i < 1000; i++) {
		float x = sine(777.0, i, 48000.0, 1.0);
		both.frame.in[1][0] = x;
		both.step();
		again = again && std::fabs(both.frame.out[1] - x * 1.41421356f) < 1e-6f;
	}
	check(again, "and the strip is on time again");
}

// ---------------------------------------------------------------- heat, dirt

TEST(heat_and_dirt) {
	Rig rig;
	rig.use(0);
	rig.c.strip[0].heat = 1.f;
	float most = 0.f;
	double power = 0.0;
	for (int i = 0; i < 48000; i++) {
		rig.frame.in[0][0] = sine(220.0, i);
		rig.step();
		most = std::max(most, std::fabs(rig.frame.out[0]));
		power += rig.frame.out[0] * rig.frame.out[0];
	}
	check(most < 5.1f, f("HEAT at full, 5 V in: no more than 5 V and its hiss out (%.3f V)", most));
	check(std::sqrt(power / 48000.0) > 1.2 * 5.0 / std::sqrt(2.0), f("but fuller: %.2f V RMS against 3.54 V", std::sqrt(power / 48000.0)));
	// Its hiss, with nothing coming in, and its loss of top.
	Rig hiss;
	hiss.use(0);
	hiss.c.strip[0].heat = 1.f;
	most = 0.f;
	for (int i = 0; i < 48000; i++) {
		hiss.step();
		most = std::max(most, std::fabs(hiss.frame.out[0]));
	}
	check(most > 0.001f && most < 0.03f, f("hot tape hisses a little with nothing on it (%.4f V at most)", most));
	auto top = [](float heatKnob, double hz) {
		Rig r;
		r.use(0);
		r.c.strip[0].heat = heatKnob;
		std::vector<float> heard;
		for (int i = 0; i < 48000; i++) {
			r.frame.in[0][0] = sine(hz, i, 48000.0, 0.05);
			r.step();
			heard.push_back(r.frame.out[0]);
		}
		return sizeAt(heard, hz);
	};
	double low = top(1.f, 200.0), high = top(1.f, 12000.0);
	check(high < 0.6 * low, f("and has lost some of its top (12 kHz is %.1f dB under 200 Hz)", db(high / low)));

	// Dirt, with nothing being moved: now and then the channel is gone.
	Rig dirty;
	dirty.use(0);
	dirty.c.strip[0].dirt = 1.f;
	int gone = 0, whole = 0, total = 48000 * 60;
	for (int i = 0; i < total; i++) {
		dirty.frame.in[0][0] = 1.f;
		dirty.step();
		if (dirty.frame.out[0] == 0.f)
			gone++;
		if (dirty.frame.out[0] == 1.f)
			whole++;
	}
	check(gone > total / 500 && gone < total / 4, f("DIRT at full: the channel is gone for %.1f%% of a minute", 100.0 * gone / total));
	check(whole > total / 2, f("and whole for most of it (%.1f%%)", 100.0 * whole / total));
	std::printf("  dirt at full, nothing moved: gone %.1f%% of the time\n", 100.0 * gone / total);
	// With the fader being moved, it scratches as well.
	auto disturbed = [](bool moving, float dirt) {
		Rig r(48000.f, 99);
		r.use(0);
		r.c.strip[0].dirt = dirt;
		Rig plain(48000.f, 99);
		plain.use(0);
		int count = 0;
		for (int i = 0; i < 48000 * 20; i++) {
			float level = moving ? 0.6f + 0.2f * (float) std::sin(i * 2.0 * PI / 48000.0) : 0.75f;
			r.c.strip[0].level = plain.c.strip[0].level = level;
			r.frame.in[0][0] = plain.frame.in[0][0] = 1.f;
			r.step();
			plain.step();
			if (std::fabs(r.frame.out[0] - plain.frame.out[0]) > 0.02f)
				count++;
		}
		return count;
	};
	int still = disturbed(false, 0.3f), moved = disturbed(true, 0.3f);
	check(moved > 2 * still + 1000, f("a dirty fader being moved scratches (%.0f samples disturbed against %.0f left alone)", moved, still));
	check(disturbed(true, 0.f) == 0, "and a clean one does not");
}

// ---------------------------------------------------------------- the desk

TEST(bleed) {
	auto leak = [](double hz, float bleed, bool muted) {
		Rig rig;
		rig.use(4);
		rig.c.strip[4].mute = muted;
		rig.c.desk.bleed = bleed;
		std::vector<float> heard;
		for (int i = 0; i < 48000; i++) {
			rig.frame.in[4][0] = sine(hz, i);
			rig.step();
			if (i >= 24000)
				heard.push_back(rig.frame.out[0]);
		}
		return sizeAt(heard, hz);
	};
	double top = leak(8000.0, 1.f, true);
	// It reaches the mix through the strips either side: twice.
	double want = 2.0 * bleedGain(1.f) * 5.0;
	check(top > 0.85 * want && top < 1.02 * want, f("BLEED at full: a muted strip's 8 kHz leaks through its two neighbours (%.3f V of %.3f V)", top, want));
	check(leak(100.0, 1.f, true) < 0.1 * top, f("the bottom of the sound much less (100 Hz: %.4f V)", leak(100.0, 1.f, true)));
	check(leak(8000.0, 0.f, true) == 0.0, "with no BLEED a muted strip is silent");
	std::printf("  bleed at full: a muted strip is %.1f dB down\n", db(top / 5.0));
	// The first strip has only one neighbour.
	Rig edge;
	edge.use(0);
	edge.c.strip[0].mute = true;
	edge.c.desk.bleed = 1.f;
	std::vector<float> heard;
	for (int i = 0; i < 48000; i++) {
		edge.frame.in[0][0] = sine(8000.0, i);
		edge.step();
		if (i >= 24000)
			heard.push_back(edge.frame.out[0]);
	}
	check(std::fabs(sizeAt(heard, 8000.0) - top / 2.0) < 0.02 * top, "the strip at the end leaks through its one neighbour");
}

TEST(sag_duck_overload) {
	// Sag.
	Rig rig;
	rig.use(0);
	rig.use(1);
	rig.c.desk.sag = 1.f;
	float early = 0.f, late = 0.f, deepest = 0.f;
	for (int i = 0; i < 48000 * 2; i++) {
		rig.frame.in[0][0] = sine(110.0, i);
		rig.frame.in[1][0] = sine(165.0, i);
		rig.step();
		if (i < 240)
			early = std::max(early, std::fabs(rig.frame.out[0]));
		if (i > 48000)
			late = std::max(late, std::fabs(rig.frame.out[0]));
		deepest = std::max(deepest, rig.mixer.sagNow());
	}
	check(late < 0.8f * 9.5f && early > 4.f, f("SAG at full: a loud mix starts whole and then gives way (%.2f V at its largest, later %.2f V)", early, late));
	check(deepest > 0.3f && deepest <= 1.f, f("the meter shows it (%.2f)", deepest));
	// Then something quiet: it comes back.
	float quiet = 0.f;
	for (int i = 0; i < 48000 * 3; i++) {
		rig.frame.in[0][0] = 0.1f;
		rig.frame.in[1][0] = 0.f;
		rig.step();
		quiet = rig.frame.out[0];
	}
	check(std::fabs(quiet - 0.1f) < 0.001f, f("three seconds on, the supply is back (0.1 V comes out as %.4f V)", quiet));
	std::printf("  sag at full: two 5 V strips dip to %.0f%%\n", 100.0 * late / 9.5);

	// Duck: the strip chosen is the key, and the rest dip under it.
	Rig duck;
	duck.use(0);
	duck.use(1);
	duck.c.strip[0].pan = -1.f;
	duck.c.strip[1].pan = 1.f;
	duck.c.desk.duck = 0.5f;
	duck.c.desk.key = 0;
	for (int i = 0; i < 9600; i++) {
		duck.frame.in[0][0] = 5.f / 1.41421356f; // 5 V in the mix
		duck.frame.in[1][0] = 1.f;
		duck.step();
	}
	check(std::fabs(duck.frame.out[1] - 0.5f * 1.41421356f) < 0.01f, f("DUCK at half under 5 V: the rest is at half (%.3f of %.3f V)", duck.frame.out[1], 1.41421356));
	check(std::fabs(duck.frame.out[0] - 5.f) < 1e-4f, "the key itself is not ducked");
	for (int i = 0; i < 48000; i++) {
		duck.frame.in[0][0] = 0.f;
		duck.frame.in[1][0] = 1.f;
		duck.step();
	}
	check(std::fabs(duck.frame.out[1] - 1.41421356f) < 0.01f, "the key gone, the rest comes back");
	duck.c.desk.key = -1;
	duck.frame.in[0][0] = 5.f;
	for (int i = 0; i < 4800; i++)
		duck.step();
	check(std::fabs(duck.frame.out[1] - 1.41421356f) < 1e-5f, "with no strip chosen, DUCK does nothing");

	// Overload.
	Rig over;
	over.use(0);
	over.c.desk.overload = 1.f;
	float most = 0.f;
	double power = 0.0;
	for (int i = 0; i < 48000; i++) {
		over.frame.in[0][0] = sine(100.0, i, 48000.0, 2.0);
		over.step();
		most = std::max(most, std::fabs(over.frame.out[0]));
		power += over.frame.out[0] * over.frame.out[0];
	}
	check(most <= 10.f && std::sqrt(power / 48000.0) > 3.0, f("OVERLOAD at full: 2 V becomes %.2f V RMS, never over 10 V (%.2f V)", std::sqrt(power / 48000.0), most));
}

// ---------------------------------------------------------------- scenes

TEST(master_vca) {
	// A voltage over the master fader: it takes the same share off both sides, to the sample, and shuts it at nothing.
	Rig open, half, shut;
	for (Rig* r : {&open, &half, &shut}) {
		r->use(0, true);
		r->c.strip[0].level = 0.75f;
		r->c.desk.master = 0.9f;
	}
	half.c.desk.masterOpen = 0.5f;
	shut.c.desk.masterOpen = 0.f;
	bool halved = true, silent = true;
	double loudest = 0.0;
	for (int i = 0; i < 4800; i++) {
		for (Rig* r : {&open, &half, &shut}) {
			r->frame.in[0][0] = sine(300.0, i);
			r->frame.in[0][1] = sine(700.0, i);
			r->step();
		}
		for (int side = 0; side < 2; side++) {
			halved = halved && std::fabs(half.frame.out[side] - 0.5f * open.frame.out[side]) < 1e-6f;
			silent = silent && shut.frame.out[side] == 0.f;
			loudest = std::max(loudest, (double) std::fabs(open.frame.out[side]));
		}
	}
	check(loudest > 1.0 && halved, f("half open is half of what the fader gives, on both sides (the mix as loud as %.2f V)", loudest));
	check(silent, "shut is silence");
	// Out of range it is held to nothing and to all.
	Rig over, under;
	for (Rig* r : {&over, &under}) {
		r->use(0, true);
		r->c.strip[0].level = 0.75f;
		r->c.desk.master = 0.9f;
	}
	over.c.desk.masterOpen = 3.f;
	under.c.desk.masterOpen = -2.f;
	Rig again;
	again.use(0, true);
	again.c.strip[0].level = 0.75f;
	again.c.desk.master = 0.9f;
	bool whole = true, none = true;
	for (int i = 0; i < 2400; i++) {
		for (Rig* r : {&over, &under, &again}) {
			r->frame.in[0][0] = r->frame.in[0][1] = sine(300.0, i);
			r->step();
		}
		whole = whole && over.frame.out[0] == again.frame.out[0];
		none = none && under.frame.out[0] == 0.f;
	}
	check(whole && none, "more than all is all, and less than nothing is nothing");
}

TEST(stems) {
	// For a recorder: each strip and return as it goes into the mix. With no
	// OVERLOAD they add up to the mix, whatever else the desk is doing; and
	// asking for them changes nothing that comes out.
	uint32_t state = 777;
	auto random = [&]() {
		state = state * 1664525u + 1013904223u;
		return (float) (state >> 8) / 16777216.f;
	};
	Rig rig, plain;
	rig.frame.tap = true;
	double worst = 0.0, loudest = 0.0, mostDuck = 1.0;
	bool same = true, silentMuted = true, unusedSilent = true;
	for (int i = 0; i < 96000; i++) {
		if (i % 4000 == 0) {
			for (Rig* r : {&rig, &plain}) {
				uint32_t keep = state;
				for (int s = 0; s < STRIPS; s++) {
					StripControls& k = r->c.strip[s];
					k.used = s % 5 != 4;
					k.stereo = s % 2 == 0;
					k.level = random();
					k.pan = 2.f * random() - 1.f;
					k.vca = random() < 0.3f ? random() : 1.f;
					k.sendA = random(), k.sendB = random();
					k.lowCut = random() < 0.3f ? random() : 0.f, k.highCut = random() < 0.3f ? random() : 0.f;
					k.drift = random(), k.wow = random() < 0.3f ? random() : 0.f, k.heat = random() < 0.5f ? random() : 0.f, k.dirt = random() < 0.3f ? random() : 0.f;
					k.mute = s == 6, k.solo = false;
				}
				DeskControls& d = r->c.desk;
				d.wear = random(), d.bleed = random(), d.sag = random();
				d.returnA = random(), d.returnB = random();
				d.duck = 0.9f, d.overload = 0.f, d.master = 0.3f + 0.6f * random();
				d.masterOpen = (i / 4000) % 3 == 1 ? 0.5f : 1.f; // and a voltage over the master, some of the time
				d.key = 0;
				if (r == &rig)
					state = keep; // the same again for the other
			}
		}
		for (int s = 0; s < STRIPS; s++)
			for (int ch = 0; ch < 2; ch++)
				rig.frame.in[s][ch] = plain.frame.in[s][ch] = 1.2f * random() - 0.6f + (s == 0 ? 3.f * (float) std::sin(2.0 * PI * 3.0 * i / 48000.0) : 0.f);
		for (int which = 0; which < 2; which++)
			for (int side = 0; side < 2; side++)
				rig.frame.returns[which][side] = plain.frame.returns[which][side] = 2.f * random() - 1.f;
		rig.step();
		plain.step();
		for (int side = 0; side < 2; side++) {
			double sum = rig.frame.returnStems[0][side] + rig.frame.returnStems[1][side];
			for (int s = 0; s < STRIPS; s++)
				sum += rig.frame.stems[s][side];
			worst = std::max(worst, std::fabs(sum - rig.frame.out[side]));
			loudest = std::max(loudest, (double) std::fabs(rig.frame.out[side]));
			same = same && rig.frame.out[side] == plain.frame.out[side] && rig.frame.sends[0][side] == plain.frame.sends[0][side];
			silentMuted = silentMuted && (i < 4800 || rig.frame.stems[6][side] == 0.f);
			unusedSilent = unusedSilent && rig.frame.stems[4][side] == 0.f;
		}
		if (i > 48000)
			mostDuck = std::min(mostDuck, (double) std::fabs(rig.frame.stems[1][0]) / std::max(1e-9, (double) std::fabs(plain.frame.in[1][0])));
	}
	check(loudest > 2.0 && loudest < 12.0 && worst < 2e-4, f("the strips and returns add up to the mix with DUCK, SAG and MASTER at work (out by %.6f V at most, the mix as loud as %.1f V)", worst, loudest));
	check(same, "asking for the stems changes nothing that comes out");
	check(silentMuted, "a muted strip's stem is silence");
	check(unusedSilent, "a strip with nothing in it gives nothing");
	check(mostDuck < 0.5, f("a ducked strip's stem is ducked (down to %.2f of what came in)", mostDuck));
}

TEST(scenes) {
	Scenes scenes;
	scenes.reset();
	Mix start;
	check(start.v[7][V_LEVEL] == 0.75f && start.v[7][V_PAN] == 0.f && start.v[7][V_MUTE] == 0.f, "a strip starts at 0 dB, in the middle, unmuted");
	Mix a, b;
	for (int i = 0; i < STRIPS; i++) {
		a.v[i][V_LEVEL] = 0.2f;
		a.v[i][V_PAN] = -1.f;
		b.v[i][V_LEVEL] = 0.8f;
		b.v[i][V_PAN] = 0.5f;
		b.v[i][V_MUTE] = i % 2;
		b.v[i][V_HEAT] = 1.f;
	}
	scenes.store(0, a);
	scenes.store(1, b);
	Mix got = scenes.at(0.f);
	check(std::memcmp(&got, &a, sizeof a) == 0, "a scene stored comes back exactly");
	got = scenes.at(1.f);
	check(std::memcmp(&got, &b, sizeof b) == 0, "and the next");
	got = scenes.at(0.5f);
	check(std::fabs(got.v[3][V_LEVEL] - 0.5f) < 1e-6f && std::fabs(got.v[3][V_PAN] + 0.25f) < 1e-6f && std::fabs(got.v[3][V_HEAT] - 0.5f) < 1e-6f,
		"half way between two scenes is half way between their controls");
	got = scenes.at(99.f);
	Mix last = scenes.at(7.f);
	check(std::memcmp(&got, &last, sizeof last) == 0, "past the last scene is the last scene");

	// Following SCENE as it is turned.
	const float dt = BLOCK / 48000.f;
	Mix desk = a;
	check(!scenes.follow(0.f, 1.f, dt, desk) && std::memcmp(&desk, &a, sizeof a) == 0, "where SCENE is when the patch opens moves nothing");
	desk.v[0][V_LEVEL] = 0.33f; // a fader moved by hand
	check(!scenes.follow(0.f, 1.f, dt, desk) && desk.v[0][V_LEVEL] == 0.33f, "nor does a control moved by hand get moved back");
	int ticks = 0, flipped = -1;
	float halfWay = 0.f;
	bool moving = scenes.follow(1.f, 1.f, dt, desk);
	check(moving, "SCENE turned to the next: the desk starts to move");
	while (moving && ticks < 100000) {
		ticks++;
		if (flipped < 0 && desk.v[1][V_MUTE] == 1.f)
			flipped = ticks;
		if (ticks == 1500)
			halfWay = desk.v[5][V_PAN];
		moving = scenes.follow(1.f, 1.f, dt, desk);
	}
	check(std::abs(ticks - 3000) <= 2, f("and arrives when GLIDE says: 1 s (%.3f s)", (ticks + 1) * dt));
	check(std::memcmp(&desk, &b, sizeof b) == 0, "exactly at the scene");
	check(std::fabs(halfWay + 0.25f) < 0.01f, f("every control on its way together (a pan half way at half time: %.3f)", halfWay));
	check(std::abs(flipped - 1500) < 20, f("mutes change half way (at %.2f s)", flipped * dt));
	desk.v[2][V_SEND_A] = 0.9f;
	check(!scenes.follow(1.f, 1.f, dt, desk) && desk.v[2][V_SEND_A] == 0.9f, "once there, the desk is the player's again");
	check(scenes.follow(0.f, 0.f, dt, desk) && std::memcmp(&desk, &a, sizeof a) == 0, "with no GLIDE it is there at once");
	check(!scenes.follow(0.f, 0.f, dt, desk), "and stops");
	// A voltage that keeps moving is followed.
	bool followed = true;
	for (int i = 1; i <= 3000; i++) {
		scenes.follow(i / 3000.f, 0.05f, dt, desk);
		Mix want = scenes.at(i / 3000.f);
		if (i > 600)
			followed = followed && std::fabs(desk.v[0][V_LEVEL] - want.v[0][V_LEVEL]) < 0.05f;
	}
	check(followed, "a voltage sweeping from one scene to the next is followed, a little behind");
	scenes.reset();
	got = scenes.at(1.f);
	check(std::memcmp(&got, &start, sizeof start) == 0, "reset: every scene is the starting mix");
}

// ---------------------------------------------------------------- the same, and safe

TEST(repeatable) {
	auto run = [](uint32_t seed) {
		Rig rig(48000.f, seed);
		for (int s = 0; s < 4; s++) {
			rig.use(s, s == 3);
			rig.c.strip[s].drift = rig.c.strip[s].wow = rig.c.strip[s].heat = rig.c.strip[s].dirt = 0.7f;
		}
		rig.c.desk.bleed = 0.5f;
		std::vector<float> heard;
		for (int i = 0; i < 48000; i++) {
			for (int s = 0; s < 4; s++)
				rig.frame.in[s][0] = rig.frame.in[s][1] = sine(200.0 * (s + 1), i, 48000.0, 2.0);
			rig.step();
			heard.push_back(rig.frame.out[0]);
			heard.push_back(rig.frame.out[1]);
		}
		return heard;
	};
	std::vector<float> a = run(7), b = run(7), other = run(8);
	check(a == b, "the same seed wears the same way");
	check(a != other, "another seed, another way");
	Rig rig(48000.f, 7);
	rig.use(0);
	rig.c.strip[0].drift = rig.c.strip[0].wow = 1.f;
	std::vector<float> first, second;
	for (int pass = 0; pass < 2; pass++) {
		rig.mixer.reset();
		for (int i = 0; i < 20000; i++) {
			rig.frame.in[0][0] = sine(300.0, i);
			rig.step();
			(pass == 0 ? first : second).push_back(rig.frame.out[0]);
		}
	}
	check(first == second, "reset starts it over exactly");
}

TEST(survives_anything) {
	uint32_t state = 12345;
	auto random = [&]() {
		state = state * 1664525u + 1013904223u;
		return (float) (state >> 8) / 16777216.f;
	};
	bool safe = true;
	for (float sampleRate : {8000.f, 44100.f, 192000.f}) {
		Rig rig(sampleRate);
		for (int i = 0; i < 60000; i++) {
			if (i % 500 == 0) {
				for (int s = 0; s < STRIPS; s++) {
					StripControls& k = rig.c.strip[s];
					k.used = random() < 0.8f;
					k.stereo = random() < 0.5f;
					k.level = 3.f * random() - 1.f;
					k.pan = 6.f * random() - 3.f;
					k.vca = 3.f * random() - 1.f;
					k.sendA = 2.f * random(), k.sendB = 2.f * random();
					k.lowCut = 2.f * random() - 0.5f, k.highCut = 2.f * random() - 0.5f;
					k.drift = 2.f * random(), k.wow = 2.f * random(), k.heat = 2.f * random(), k.dirt = 2.f * random();
					k.mute = random() < 0.2f, k.solo = random() < 0.1f;
				}
				DeskControls& d = rig.c.desk;
				d.wear = 2.f * random(), d.bleed = 2.f * random(), d.sag = 2.f * random();
				d.returnA = 3.f * random(), d.returnB = 3.f * random();
				d.duck = 2.f * random(), d.overload = 2.f * random(), d.master = 2.f * random();
				d.key = (int) (30.f * random()) - 3;
				d.preA = random() < 0.5f, d.preB = random() < 0.5f;
			}
			for (int s = 0; s < STRIPS; s++) {
				for (int ch = 0; ch < 2; ch++) {
					float x = 40.f * random() - 20.f;
					float odd = random();
					if (odd < 0.0005f)
						x = std::numeric_limits<float>::quiet_NaN();
					else if (odd < 0.001f)
						x = std::numeric_limits<float>::infinity();
					else if (odd < 0.0015f)
						x = -1e30f;
					rig.frame.in[s][ch] = x;
				}
			}
			for (int which = 0; which < 2; which++)
				for (int side = 0; side < 2; side++)
					rig.frame.returns[which][side] = random() < 0.001f ? std::numeric_limits<float>::quiet_NaN() : 200.f * random() - 100.f;
			rig.step();
			for (int side = 0; side < 2; side++) {
				safe = safe && std::isfinite(rig.frame.out[side]) && std::fabs(rig.frame.out[side]) <= CEILING;
				for (int which = 0; which < 2; which++)
					safe = safe && std::isfinite(rig.frame.sends[which][side]) && std::fabs(rig.frame.sends[which][side]) <= CEILING;
			}
			for (int s = 0; s < STRIPS; s++)
				safe = safe && std::isfinite(rig.mixer.stripLevel(s));
		}
	}
	check(safe, "with every control past its ends and anything at all coming in, what comes out is a number under the ceiling");
}

TEST(cost) {
	for (int kind = 0; kind < 3; kind++) {
		Rig rig;
		for (int s = 0; s < STRIPS; s++) {
			rig.use(s, true);
			if (kind >= 1)
				rig.c.strip[s].lowCut = rig.c.strip[s].highCut = 0.3f;
			if (kind >= 2)
				rig.c.strip[s].drift = rig.c.strip[s].wow = rig.c.strip[s].heat = rig.c.strip[s].dirt = 0.6f;
		}
		if (kind >= 2)
			rig.c.desk.bleed = rig.c.desk.sag = 0.5f;
		auto t0 = std::chrono::steady_clock::now();
		float sum = 0.f;
		const int seconds = 10;
		for (int i = 0; i < 48000 * seconds; i++) {
			float x = sine(220.0, i & 4095, 48000.0, 1.0);
			for (int s = 0; s < STRIPS; s++)
				rig.frame.in[s][0] = rig.frame.in[s][1] = x;
			rig.step();
			sum += rig.frame.out[0];
		}
		double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		static const char* names[3] = {"clean", "with both cuts", "with every wear and fault"};
		std::printf("  24 stereo strips %s: %.1f%% of one core (%g)\n", names[kind], 100.0 * took / seconds, sum);
		check(took < seconds * 0.5, "twenty-four stereo strips cost well under half a core");
	}
}

int main() {
	RUN(laws);
	RUN(clean);
	RUN(no_clicks);
	RUN(solo_and_sends);
	RUN(cuts);
	RUN(drift);
	RUN(wow);
	RUN(heat_and_dirt);
	RUN(bleed);
	RUN(sag_duck_overload);
	RUN(master_vca);
	RUN(stems);
	RUN(scenes);
	RUN(repeatable);
	RUN(survives_anything);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
