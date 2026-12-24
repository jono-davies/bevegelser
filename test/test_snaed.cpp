// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for the Snæd engine and its file reader. With nothing turned up it
// has to give back the file to the sample; then pitch, the triggers, the
// grains, the pattern, the hits, the wear and every kind of file are measured
// against what they say they do.
#include "../src/sampler/Snaed.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace snaed;

static const double PI = 3.14159265358979323846;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}
static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char buffer[320];
	std::snprintf(buffer, sizeof buffer, format, a, b, c, d);
	return buffer;
}
static double db(double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-12)); }

// ---------------------------------------------------------------- making samples

struct Dice {
	uint32_t s;
	explicit Dice(uint32_t seed = 99) : s(seed) {}
	uint32_t next() {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return s;
	}
	float bipolar() { return (float) (int32_t) next() / 2147483648.f; }
	float unipolar() { return (float) (next() >> 8) / 16777216.f; }
};

static std::shared_ptr<Sample> made(const std::vector<float>& left, float rate = 48000.f, const std::vector<float>* right = NULL) {
	std::shared_ptr<Sample> s(new Sample);
	s->channels = right ? 2 : 1;
	s->sampleRate = rate;
	s->frames = left.size();
	s->data[0] = left;
	if (right)
		s->data[1] = *right;
	survey(*s);
	return s;
}
static std::vector<float> sine(double hz, double seconds, double rate = 48000.0, double size = 0.5) {
	std::vector<float> x((size_t) (seconds * rate));
	for (size_t i = 0; i < x.size(); i++)
		x[i] = (float) (size * std::sin(2.0 * PI * hz * i / rate));
	return x;
}
static std::vector<float> noise(double seconds, uint32_t seed = 5, double rate = 48000.0, double size = 0.5) {
	Dice d(seed);
	std::vector<float> x((size_t) (seconds * rate));
	for (float& v : x)
		v = (float) size * d.bipolar();
	return x;
}

// ---------------------------------------------------------------- the rig

struct Rig {
	Engine engine;
	Controls c;
	Frame frame;
	double rate;
	long at = 0;
	long clockEvery = 0;
	bool gate = false;
	std::vector<float> right;
	std::vector<long> grainsAt, endsAt;
	explicit Rig(float sampleRate = 48000.f, uint32_t seed = 77) : rate(sampleRate) {
		engine.setSampleRate(sampleRate);
		engine.seed(seed);
	}
	float step(bool trig = false, bool stop = false) {
		frame.trig = trig;
		frame.stop = stop;
		frame.gate = gate;
		frame.clock = clockEvery > 0 && at % clockEvery == 0;
		engine.process(c, frame);
		frame.fresh = frame.restore = false;
		if (frame.grain)
			grainsAt.push_back(at);
		if (frame.end)
			endsAt.push_back(at);
		at++;
		return frame.out[0];
	}
	// Plays for a while; a trigger on the first sample if asked. The left
	// output is given back and the right kept.
	std::vector<float> run(int samples, bool trig = true) {
		std::vector<float> left(samples);
		right.assign(samples, 0.f);
		for (int i = 0; i < samples; i++) {
			left[i] = step(trig && i == 0);
			right[i] = frame.out[1];
		}
		return left;
	}
};

// ---------------------------------------------------------------- measuring

static double rms(const std::vector<float>& x, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, x.size());
	double sum = 0;
	for (size_t i = from; i < to; i++)
		sum += (double) x[i] * x[i];
	return to > from ? std::sqrt(sum / (to - from)) : 0.0;
}
static float most(const std::vector<float>& x, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, x.size());
	float top = 0.f;
	for (size_t i = from; i < to; i++)
		top = std::max(top, std::fabs(x[i]));
	return top;
}
static bool finite(const std::vector<float>& x) {
	for (float v : x)
		if (!std::isfinite(v))
			return false;
	return true;
}
// How much of a tone is in a stretch of a recording, and what is left once it
// is taken away (both as sizes).
static void fit(const std::vector<float>& x, size_t from, size_t to, double hz, double rate, double& size, double& rest) {
	double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0;
	for (size_t i = from; i < to; i++) {
		double s = std::sin(2.0 * PI * hz * i / rate), c = std::cos(2.0 * PI * hz * i / rate);
		ss += s * s;
		cc += c * c;
		sc += s * c;
		xs += x[i] * s;
		xc += x[i] * c;
	}
	double det = ss * cc - sc * sc;
	double a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
	size = std::sqrt(a * a + b * b);
	double left = 0;
	for (size_t i = from; i < to; i++) {
		double e = x[i] - a * std::sin(2.0 * PI * hz * i / rate) - b * std::cos(2.0 * PI * hz * i / rate);
		left += e * e;
	}
	rest = std::sqrt(2.0 * left / (to - from)); // as the size of a tone of that power
}
static double sizeAt(const std::vector<float>& x, double hz, double rate = 48000.0, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, x.size());
	double re = 0, im = 0;
	for (size_t i = from; i < to; i++) {
		re += x[i] * std::cos(2.0 * PI * hz * i / rate);
		im += x[i] * std::sin(2.0 * PI * hz * i / rate);
	}
	return 2.0 * std::sqrt(re * re + im * im) / std::max<size_t>(1, to - from);
}
// The pitch of a clean tone, from where it crosses zero going up.
static double pitch(const std::vector<float>& x, double rate, size_t from = 0) {
	double first = -1.0, latest = -1.0;
	int crossings = 0;
	for (size_t i = from + 1; i < x.size(); i++) {
		if (x[i - 1] < 0.f && x[i] >= 0.f) {
			double where = i - 1 + (double) (-x[i - 1]) / (double) (x[i] - x[i - 1]);
			if (first < 0.0)
				first = where;
			latest = where;
			crossings++;
		}
	}
	return crossings > 1 ? (crossings - 1) * rate / (latest - first) : 0.0;
}
static double cents(double hz, double want) { return hz > 0.0 ? 1200.0 * std::log2(hz / want) : 9999.0; }
// How far the pitch of something that repeats is from `hz`, in cents: from
// how the phase of that tone moves between two stretches of it.
static double strays(const std::vector<float>& x, double hz, double rate, size_t from, size_t length, size_t gap) {
	double phase[2];
	for (int k = 0; k < 2; k++) {
		double re = 0, im = 0;
		for (size_t i = from + k * gap; i < from + k * gap + length; i++) {
			re += x[i] * std::cos(2.0 * PI * hz * i / rate);
			im += x[i] * std::sin(2.0 * PI * hz * i / rate);
		}
		phase[k] = std::atan2(im, re);
	}
	double turned = (phase[1] - phase[0]) / (2.0 * PI); // the windows are in step with hz, so this is all error
	turned -= std::floor(turned + 0.5);
	double off = -turned * rate / (double) gap; // a tone higher than hz turns the other way here
	return 1200.0 * std::log2((hz + off) / hz);
}
// How bright: the size of the changes from sample to sample against the size of the samples.
static double brightness(const std::vector<float>& x, size_t from, size_t to) {
	double change = 0, sum = 0;
	for (size_t i = from + 1; i < to; i++) {
		change += ((double) x[i] - x[i - 1]) * ((double) x[i] - x[i - 1]);
		sum += (double) x[i] * x[i];
	}
	return sum > 0 ? std::sqrt(change / sum) : 0.0;
}

// ---------------------------------------------------------------- tests

TEST(laws) {
	CHECK_NEAR(lengthSeconds(0.f, 4.f), 0.01, 1e-6);
	CHECK_EQ(lengthSeconds(1.f, 4.f), 4.f);
	CHECK_NEAR(lengthKnob(lengthSeconds(0.37f, 4.f), 4.f), 0.37, 1e-5);
	CHECK_NEAR(lengthSeconds(0.5f, 0.005f), 0.005, 1e-9); // shorter than the shortest: all of it
	CHECK_EQ(pitchRatio(0.f, 0.f), 1.f);
	CHECK_NEAR(pitchRatio(0.f, 1.f), 2.0, 1e-6);
	CHECK_NEAR(pitchRatio(1.f, 0.f), 4.0, 1e-6);
	CHECK_NEAR(pitchRatio(-1.f, 0.f), 0.25, 1e-7);
	CHECK_NEAR(sizeSeconds(0.f), 0.005, 1e-7);
	CHECK_NEAR(sizeSeconds(0.5f), 0.1, 1e-6);
	CHECK_NEAR(sizeSeconds(1.f), 2.0, 1e-5);
	CHECK_NEAR(freeHz(0.f), 0.5, 1e-6);
	CHECK_NEAR(freeHz(1.f), 200.0, 1e-3);
	CHECK_NEAR(freeHz(Controls().rate), 20.0, 0.02);
	int beats, grains;
	clockSteps(0.f, beats, grains);
	check(beats == 8 && grains == 1, "CLOCK at the bottom: one grain in eight beats");
	clockSteps(1.f, beats, grains);
	check(beats == 1 && grains == 16, "at the top: sixteen to the beat");
	clockSteps(Controls().rate, beats, grains);
	check(beats == 1 && grains == 4, "where the knob starts: four to the beat");
	CHECK_NEAR(noteHz(0.5f, 0.f), 261.6256, 1e-3);
	CHECK_NEAR(noteHz(Controls().rate, 0.f), 261.6256, 1e-3);
	CHECK_NEAR(noteHz(0.5f, 1.f), 523.2512, 1e-3);
	CHECK_NEAR(noteHz(1.f, 0.f), 1046.5024, 1e-2);
	CHECK_NEAR(noteHz(0.f, 0.f), 65.4064, 1e-3);
	CHECK_EQ(travelSpeed(0.5f), 1.f);
	CHECK_EQ(travelSpeed(0.f), 0.f);
	CHECK_EQ(travelSpeed(0.01f), 0.f);
	CHECK_EQ(travelSpeed(-1.f), -2.f);
	CHECK_EQ(wearPerPass(0.f), 0.f);
	CHECK_NEAR(wearPerPass(1.f), 0.125, 1e-7);
	CHECK_EQ(levelGain(0.f), 0.f);
	CHECK_EQ(levelGain(0.75f), 1.f);
	CHECK_NEAR(db(levelGain(1.f)), 6.02, 0.01);
	// a grain's shape
	CHECK_EQ(window(0.f, 0.5f, 0.f), 0.f);
	CHECK_EQ(window(1.f, 0.5f, 0.f), 0.f);
	CHECK_NEAR(window(0.5f, 0.5f, 0.f), 1.0, 1e-6);
	CHECK_NEAR(window(0.25f, 0.5f, 0.f) + window(0.75f, 0.5f, 0.f), 1.0, 1e-6);
	check(window(0.05f, 0.f, 0.f) > 0.95f && window(0.6f, 0.f, 0.f) < 0.5f, "SHAPE at the bottom: loudest at the start");
	check(window(0.95f, 1.f, 0.f) > 0.95f && window(0.4f, 1.f, 0.f) < 0.5f, "at the top: loudest at the end");
	check(window(0.01f, 0.5f, 1.f) == 1.f && window(0.99f, 0.5f, 1.f) == 1.f, "EDGE at the top: a box");
	CHECK_EQ(window(-0.1f, 0.5f, 0.f), 0.f);
	CHECK_EQ(window(1.1f, 0.5f, 0.f), 0.f);
}

// With nothing turned up, what comes out is the file, to the sample.
TEST(exact) {
	std::vector<float> l = noise(1.0, 11), r = noise(1.0, 12);
	Rig rig;
	rig.engine.setSample(made(l, 48000.f, &r));
	for (int i = 0; i < 100; i++)
		rig.step();
	check(rig.frame.out[0] == 0.f && rig.frame.out[1] == 0.f, "untriggered, it is silent");
	std::vector<float> out = rig.run(48000 + 200);
	bool same = true;
	for (size_t i = 0; i < l.size(); i++)
		same = same && out[i] == FULL_SCALE * l[i] && rig.right[i] == FULL_SCALE * r[i];
	check(same, "a stereo file comes out to the sample, from the sample the trigger arrives on");
	check(most(out, 48000) == 0.f, "and then nothing");
	check(rig.endsAt.size() == 1 && rig.endsAt[0] == 100 + 47999, f("END fires once, on the last sample (%g)", rig.endsAt.empty() ? -1.0 : (double) rig.endsAt[0]));
	check(!rig.engine.playing(), "and it is no longer playing");

	Rig mono;
	mono.engine.setSample(made(l));
	out = mono.run(48000);
	same = true;
	for (size_t i = 0; i < l.size(); i++)
		same = same && out[i] == FULL_SCALE * l[i] && mono.right[i] == out[i];
	check(same, "a mono file goes to both outputs, to the sample");

	// backwards
	Rig back;
	back.c.reverse = true;
	back.engine.setSample(made(l));
	out = back.run(48000);
	same = true;
	for (size_t i = 0; i < l.size(); i++)
		same = same && out[i] == FULL_SCALE * l[l.size() - 1 - i];
	check(same, "REVERSE: the same samples, last to first");

	// round and round
	Rig loop;
	loop.c.mode = LOOP;
	loop.engine.setSample(made(l));
	out = loop.run(3 * 48000);
	same = true;
	for (size_t i = 0; i < out.size(); i++)
		same = same && out[i] == FULL_SCALE * l[i % l.size()];
	check(same, "LOOP over the whole file: round and round to the sample, with no fade at the join");
	check(loop.endsAt.size() == 3, "and END fires each time round");

	// the level
	Rig loud;
	loud.c.level = 1.f;
	loud.engine.setSample(made(sine(100.0, 0.5)));
	out = loud.run(24000);
	CHECK_NEAR(db(most(out, 1000) / 2.5), 6.02, 0.02);
	loud.c.level = 0.f;
	out = loud.run(24000);
	check(most(out, 100) == 0.f, "LEVEL at nothing is silence");
	Rig hot;
	hot.c.level = 1.f;
	std::vector<float> big = sine(100.0, 0.5, 48000.0, 2.0);
	hot.engine.setSample(made(big));
	out = hot.run(24000);
	check(most(out) == CEILING, f("what comes out is held at the ceiling (%g V)", most(out)));
}

TEST(pitch_and_rate) {
	std::shared_ptr<Sample> tone = made(sine(440.0, 3.0));
	for (int v = -2; v <= 2; v++) {
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.voct = (float) v;
		std::vector<float> out = rig.run(v > 0 ? 24000 >> (v - 1) : 36000);
		double off = cents(pitch(out, 48000.0, 200), 440.0 * std::pow(2.0, v));
		check(std::fabs(off) < 1.0, f("%+g V at V/OCT: %.3f cents out", v, off));
	}
	for (int k = -1; k <= 1; k += 2) {
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.pitch = (float) k;
		std::vector<float> out = rig.run(k > 0 ? 12000 : 36000);
		double off = cents(pitch(out, 48000.0, 200), 440.0 * std::pow(4.0, k));
		check(std::fabs(off) < 1.0, f("PITCH at %+g: two octaves, %.3f cents out", k, off));
	}
	{
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.voct = 7.f / 12.f;
		std::vector<float> out = rig.run(48000);
		double off = cents(pitch(out, 48000.0, 200), 440.0 * std::pow(2.0, 7.0 / 12.0));
		check(std::fabs(off) < 1.0, f("a fifth up: %.3f cents out", off));
	}
	// a file at another rate plays at its own pitch, and for its own length
	static const double rates[] = {44100.0, 96000.0, 22050.0};
	for (double fileRate : rates) {
		Rig rig;
		rig.engine.setSample(made(sine(440.0, 1.0, fileRate), (float) fileRate));
		std::vector<float> out = rig.run(60000);
		std::vector<float> body(out.begin(), out.begin() + 47000); // not the ringing where the file stops
		double off = cents(pitch(body, 48000.0, 200), 440.0);
		check(std::fabs(off) < 1.0, f("a %g Hz file in a 48 kHz patch: %.3f cents out", fileRate, off));
		check(rig.endsAt.size() == 1 && std::labs(rig.endsAt[0] - 48000) <= 2, f("and it lasts its second (%g samples)", rig.endsAt.empty() ? -1.0 : (double) rig.endsAt[0]));
	}
	{
		Rig rig(96000.f);
		rig.engine.setSample(tone);
		std::vector<float> out = rig.run(96000);
		check(std::fabs(cents(pitch(out, 96000.0, 400), 440.0)) < 1.0, "and a 48 kHz file in a 96 kHz patch");
	}
}

// Read faster or slower, nothing is added that is not the sound.
TEST(clean) {
	struct Case { double hz; float voct; const char* what; };
	static const Case cases[] = {
		{997.0, 2.f, "a sine raised two octaves"},
		{997.0, 7.f / 12.f, "raised a fifth"},
		{997.0, -1.f, "dropped an octave"},
		{4999.0, 1.f, "a 5 kHz sine raised an octave"},
		{4999.0, -2.f, "a 5 kHz sine dropped two"},
	};
	for (const Case& k : cases) {
		Rig rig;
		rig.engine.setSample(made(sine(k.hz, 4.0)));
		rig.c.voct = k.voct;
		double ratio = std::pow(2.0, (double) k.voct);
		int length = (int) std::min(40000.0, 4.0 * 48000.0 / ratio - 2000.0);
		std::vector<float> out = rig.run(length);
		double size, rest;
		fit(out, 1000, out.size() - 1000, k.hz * ratio, 48000.0, size, rest);
		check(std::fabs(db(size / 2.5)) < 0.1 && db(rest / size) < -60.0, f("%s: %.3f dB, and what is not the sine is at %.1f dB", 0, db(size / 2.5), db(rest / size)).insert(0, std::string(k.what) + " -> "));
	}
	// what would fold over is taken off first
	Rig rig;
	rig.engine.setSample(made(sine(15000.0, 2.0)));
	rig.c.voct = 2.f;
	std::vector<float> out = rig.run(20000);
	check(db(rms(out, 1000, 19000) / (2.5 / std::sqrt(2.0))) < -50.0, f("15 kHz raised two octaves would fold: it is taken off (%.1f dB)", db(rms(out, 1000, 19000) / (2.5 / std::sqrt(2.0)))));
}

TEST(stretch_and_modes) {
	std::shared_ptr<Sample> tone = made(sine(50.0, 2.0)); // 96000 frames
	double from, to;
	{
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.start = 0.25f;
		rig.c.length = lengthKnob(0.5f, 2.f);
		std::vector<float> out = rig.run(48000);
		rig.engine.stretch(from, to);
		check(from == 24000.0 && std::fabs(to - 48000.0) <= 2.0, f("START a quarter in and LENGTH half a second: frames %g to %g", from, to));
		check(rig.endsAt.size() == 1 && std::labs(rig.endsAt[0] - 23999) <= 2, "SHOT: it plays that long, once");
		check(most(out, 24000 + 150) == 0.f && most(out, 0, 24000) > 2.f, "and is silent 3 ms after");
		float step = 0.f;
		for (size_t i = 1; i < out.size(); i++)
			step = std::max(step, std::fabs(out[i] - out[i - 1]));
		check(step < 0.4f, f("it starts and stops without a click (the largest step is %.3f V)", step));
	}
	{ // START's CV, and a retrigger in the middle of playing
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.start = 0.25f;
		rig.c.startCv = 2.5f;
		std::vector<float> out = rig.run(10000);
		rig.engine.stretch(from, to);
		check(from == 48000.0 && to == 96000.0, "2.5 V at START is a quarter of the sample further on");
		rig.c.startCv = 0.f;
		std::vector<float> more = rig.run(10000);
		out.insert(out.end(), more.begin(), more.end());
		float step = 0.f;
		for (size_t i = 1; i < out.size(); i++)
			step = std::max(step, std::fabs(out[i] - out[i - 1]));
		check(step < 0.4f, f("a new trigger while it plays does not click (%.3f V)", step));
		check(std::fabs(rig.engine.playhead() - (24000.0 + 10000.0)) < 2.0, "and plays from the new START");
	}
	{ // GATE
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.mode = GATE;
		rig.gate = true;
		std::vector<float> out = rig.run(12000);
		check(rig.engine.playing() && most(out, 6000) > 2.f, "GATE: it plays while the gate is high");
		rig.gate = false;
		out = rig.run(6000, false);
		check(!rig.engine.playing() && most(out, 150) == 0.f, "and stops when it falls");
		float step = 0.f;
		for (size_t i = 1; i < 150; i++)
			step = std::max(step, std::fabs(out[i] - out[i - 1]));
		check(step < 0.2f, "without a click");
	}
	{ // LOOP over part of the file
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.mode = LOOP;
		rig.c.start = 0.5f;
		rig.c.length = lengthKnob(0.25f, 2.f);
		std::vector<float> out = rig.run(48000);
		check(rig.endsAt.size() == 4 && rig.endsAt[0] == 11999 && rig.endsAt[3] == 47999, f("LOOP: a quarter of a second goes round four times in one (%g)", (double) rig.endsAt.size()));
		float step = 0.f;
		for (size_t i = 1; i < out.size(); i++)
			step = std::max(step, std::fabs(out[i] - out[i - 1]));
		check(step < 0.4f && rms(out, 40000) > 1.f, f("and the join does not click (%.3f V)", step));
		// it follows the knobs
		rig.c.length = lengthKnob(0.1f, 2.f);
		rig.endsAt.clear();
		rig.run(48000, false);
		check(rig.endsAt.size() >= 9 && rig.endsAt.size() <= 11, f("LENGTH turned down while it loops: it goes round faster (%g times)", (double) rig.endsAt.size()));
		rig.step(false, true);
		out = rig.run(4800, false);
		check(!rig.engine.playing() && most(out, 150) == 0.f, "and a stop stops it");
	}
	{ // REVERSE, part of the file
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.reverse = true;
		rig.c.start = 0.25f;
		rig.c.length = lengthKnob(0.5f, 2.f);
		rig.run(1000);
		check(std::fabs(rig.engine.playhead() - (48000.0 - 1.0 - 1000.0)) < 2.0, f("REVERSE: it starts at the end of the stretch and goes back (%g)", rig.engine.playhead()));
		rig.run(30000, false);
		check(rig.endsAt.size() == 1 && std::labs(rig.endsAt[0] - 23999) <= 2, "to its start");
	}
	{ // SNAP to a grid
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.snap = SNAP_GRID;
		rig.c.grid = 8;
		rig.c.start = 0.3f;
		rig.c.length = 0.f;
		rig.run(64);
		rig.engine.stretch(from, to);
		check(from == 24000.0 && to == 36000.0, f("SNAP to a grid of 8: START at 0.3 is the third division, and the shortest LENGTH one division (%g to %g)", from, to));
		rig.c.startCv = 1.25f;
		rig.run(64);
		rig.engine.stretch(from, to);
		check(from == 36000.0 && to == 48000.0, "1.25 V at START is the next one");
		rig.c.length = lengthKnob(0.26f, 2.f);
		rig.run(64);
		rig.engine.stretch(from, to);
		check(from == 36000.0 && to == 48000.0 + 0.0 && true, "a LENGTH a little over one division is still one");
		rig.c.length = lengthKnob(0.45f, 2.f);
		rig.run(64);
		rig.engine.stretch(from, to);
		check(to == 60000.0, "nearer two, it is two");
		rig.c.length = 1.f;
		rig.run(64);
		rig.engine.stretch(from, to);
		check(to == 96000.0, "LENGTH at the top: to the end of the file");
		rig.c.semitoneSlices = true;
		rig.c.start = 0.f;
		rig.c.startCv = 3.f / 12.f;
		rig.c.length = 0.f;
		rig.run(64);
		rig.engine.stretch(from, to);
		check(from == 36000.0 && to == 48000.0, "a semitone a slice: three semitones is the fourth slice");
		rig.c.startCv = 5.f;
		rig.run(64);
		rig.engine.stretch(from, to);
		check(from == 84000.0 && to == 96000.0, "and a voltage past the last slice is the last");
	}
}

// A made-up drum loop: where each hit is, is known.
static std::vector<float> drums(const std::vector<double>& at, double seconds, double rate = 48000.0) {
	std::vector<float> x((size_t) (seconds * rate), 0.f);
	Dice dice(31);
	for (size_t k = 0; k < at.size(); k++) {
		size_t from = (size_t) (at[k] * rate);
		int kind = (int) (k % 3);
		double size = 0.35 + 0.5 * dice.unipolar();
		double phase = 0.0;
		for (size_t i = from; i < x.size(); i++) {
			double t = (i - from) / rate;
			double v;
			if (kind == 0) { // a kick: a tone that falls
				phase += 2.0 * PI * (50.0 + 120.0 * std::exp(-t / 0.03)) / rate;
				v = std::sin(phase) * std::exp(-t / 0.12);
			}
			else if (kind == 1) { // a hat: a short hiss
				v = dice.bipolar() * std::exp(-t / 0.02);
			}
			else { // a snare: both
				phase += 2.0 * PI * 190.0 / rate;
				v = (0.5 * std::sin(phase) + 0.6 * dice.bipolar()) * std::exp(-t / 0.06);
			}
			x[i] += (float) (size * v);
			if (t > 1.0)
				break;
		}
	}
	return x;
}

TEST(hits) {
	const std::vector<double> at = {0.0, 0.5, 0.75, 1.25, 1.5, 2.0, 2.375, 3.0, 3.25, 3.5};
	for (double rate : {48000.0, 44100.0}) {
		std::shared_ptr<Sample> loop = made(drums(at, 4.0, rate), (float) rate);
		const std::vector<uint32_t>& found = loop->hits[1];
		double worst = 0.0;
		int missed = 0;
		for (size_t k = 1; k < at.size(); k++) {
			double nearest = 1e9;
			for (uint32_t h : found)
				nearest = std::min(nearest, std::fabs(h / rate - at[k]));
			if (nearest > 0.005)
				missed++;
			else
				worst = std::max(worst, nearest);
		}
		check(missed == 0 && found.size() == at.size() - 1, f("a drum loop at %g Hz: all %g hits after the first found, none made up (%g found, the worst %.2f ms out)", rate, (double) at.size() - 1, (double) found.size(), worst * 1000.0));
		check(loop->hits[0].size() <= found.size() && loop->hits[2].size() >= found.size(), "a lower sensitivity finds no more, a higher no fewer");
	}
	for (int k = 0; k < SENSITIVITIES; k++) {
		check(made(sine(440.0, 3.0))->hits[k].empty(), f("a steady tone has no hits (sensitivity %g)", k));
		check(made(noise(3.0))->hits[k].empty(), f("nor has a steady hiss (%g)", k));
	}
	std::vector<float> swell = sine(220.0, 3.0);
	for (size_t i = 0; i < swell.size(); i++)
		swell[i] *= (float) i / swell.size();
	check(made(swell)->hits[1].empty(), "nor a slow swell");
	check(made(std::vector<float>(48000, 0.f))->hits[2].empty(), "nor silence");
	// more hits than are kept
	std::vector<double> many;
	for (int i = 0; i < 150; i++)
		many.push_back(i * 0.1);
	std::shared_ptr<Sample> busy = made(drums(many, 15.0));
	check((int) busy->hits[1].size() == MAX_HITS, f("of 150 hits, the %g sharpest are kept (%g)", MAX_HITS, (double) busy->hits[1].size()));
	bool ordered = true;
	for (size_t i = 1; i < busy->hits[1].size(); i++)
		ordered = ordered && busy->hits[1][i] > busy->hits[1][i - 1];
	check(ordered, "in order");

	// SNAP to them
	std::shared_ptr<Sample> loop = made(drums(at, 4.0));
	Rig rig;
	rig.engine.setSample(loop);
	rig.c.snap = SNAP_HITS;
	rig.c.start = 0.3f; // 1.2 s: the nearest hit is at 1.25
	rig.c.length = 0.f;
	rig.run(64);
	double from, to;
	rig.engine.stretch(from, to);
	check(std::fabs(from / 48000.0 - 1.25) < 0.005 && std::fabs(to / 48000.0 - 1.5) < 0.005, f("SNAP to hits: START goes to the nearest, and the shortest LENGTH is to the next (%.3f to %.3f s)", from / 48000.0, to / 48000.0));
	rig.c.start = 0.f;
	rig.c.semitoneSlices = true;
	rig.c.startCv = 5.f / 12.f;
	rig.run(64);
	rig.engine.stretch(from, to);
	check(std::fabs(from / 48000.0 - 2.0) < 0.005, f("a semitone a slice: five semitones is the sixth hit (%.3f s)", from / 48000.0));
}

TEST(grains) {
	std::shared_ptr<Sample> hiss = made(noise(4.0, 21));
	// In NOTE the cloud sounds the note.
	for (int v = -1; v <= 2; v++) {
		Rig rig;
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.rateIs = NOTE;
		rig.c.voct = (float) v;
		rig.c.travel = 0.f;
		rig.c.size = 0.3f;
		std::vector<float> out = rig.run(96000);
		double hz = 261.6256 * std::pow(2.0, v);
		double whole = std::floor(8192.0 * hz / 48000.0) * 48000.0 / hz; // a stretch that holds whole cycles
		double off = strays(out, hz, 48000.0, 24000, (size_t) whole, 24000);
		check(std::fabs(off) < 1.0 && sizeAt(out, hz, 48000.0, 24000, 24000 + (size_t) whole) > 0.01, f("NOTE at %+g V: the cloud is %.3f cents from the note (%.3f V of it)", v, off, sizeAt(out, hz, 48000.0, 24000, 24000 + (size_t) whole)));
		// the grains keep the pitch they were recorded at: only how often they come moves
		float where[MAX_GRAINS];
		check(rig.engine.grains(where, MAX_GRAINS) >= 4, "and several grains sound at once");
	}
	{ // the RATE knob moves the note by octaves
		Rig rig;
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.rateIs = NOTE;
		rig.c.rate = 0.25f;
		rig.c.travel = 0.f;
		rig.c.size = 0.3f;
		std::vector<float> out = rig.run(96000);
		double hz = 130.8128, whole = std::floor(8192.0 * hz / 48000.0) * 48000.0 / hz;
		check(std::fabs(strays(out, hz, 48000.0, 24000, (size_t) whole, 24000)) < 1.0, "the RATE knob a quarter up: an octave lower");
	}
	{ // In CLOCK they fall on the divisions.
		Rig rig;
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.rateIs = CLOCK;
		rig.clockEvery = 12000;
		for (int i = 0; i < 36000; i++)
			rig.step();
		check(rig.grainsAt.empty() && std::fabs(rig.engine.clockSeconds() - 0.25f) < 1e-6f, "the clock is timed while nothing plays, and no grain comes");
		rig.run(48000); // the trigger arrives with a beat
		bool on = rig.grainsAt.size() == 16;
		for (size_t i = 0; i < rig.grainsAt.size(); i++)
			on = on && std::labs(rig.grainsAt[i] - (36000 + (long) i * 3000)) <= 1;
		check(on, f("CLOCK, four to the beat: sixteen grains in four beats, each on its division (%g)", (double) rig.grainsAt.size()));
		rig.grainsAt.clear();
		rig.c.rate = 0.f; // one in eight beats
		rig.run(12000 * 20);
		check(rig.grainsAt.size() == 3 && rig.grainsAt[1] - rig.grainsAt[0] == 96000 && rig.grainsAt[2] - rig.grainsAt[1] == 96000, f("one in eight beats: every eighth beat (%g grains)", (double) rig.grainsAt.size()));
		rig.grainsAt.clear();
		rig.c.rate = 1.f;
		rig.run(48000);
		check(rig.grainsAt.size() == 64 && rig.grainsAt[5] - rig.grainsAt[4] == 750, f("sixteen to the beat (%g)", (double) rig.grainsAt.size()));
		// the clock stops
		rig.clockEvery = 0;
		rig.grainsAt.clear();
		rig.run(48000, false);
		check(rig.grainsAt.size() <= 16, "when the clock stops, the grains stop at the end of the beat");
	}
	{ // Laid end to end and half over each other, at the sample's own speed, they are the sample.
		Rig rig;
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		std::vector<float> out = rig.run(96000);
		double worst = 0.0;
		for (size_t i = 4800; i < 90000; i++)
			worst = std::max(worst, (double) std::fabs(out[i] - FULL_SCALE * hiss->data[0][i]));
		check(worst < 1e-3, f("grains at the sample's own speed, half over each other, add up to the sample (%.2g V out at the worst)", worst));
		check(std::labs((long) rig.grainsAt.size() - 40) <= 1, f("twenty a second (%g in two seconds)", (double) rig.grainsAt.size()));
	}
	{ // They stop when the playing does.
		Rig rig;
		rig.engine.setSample(made(noise(0.5, 3)));
		rig.c.mix = 1.f;
		rig.c.size = 1.f;
		std::vector<float> out = rig.run(48000);
		check(rms(out, 12000, 24000) > 0.5 && most(out, 24000 + 1100) == 0.f, "when the stretch has been played, grains still sounding are faded out in 20 ms");
		check(rig.grainsAt.back() < 24000, "and no more come");
	}
	{ // Thick or thin, about as loud.
		double loud[3];
		static const float rates[3] = {0.5f, 0.731f, 0.963f}; // 10, 40 and 160 a second
		for (int k = 0; k < 3; k++) {
			Rig rig;
			rig.engine.setSample(hiss);
			rig.c.mix = 1.f;
			rig.c.mode = LOOP;
			rig.c.rate = rates[k];
			rig.c.scatter = 1.f;
			rig.c.steps = NEVER;
			std::vector<float> out = rig.run(144000);
			loud[k] = rms(out, 24000);
		}
		double plain = FULL_SCALE * rms(hiss->data[0]);
		check(std::fabs(db(loud[1] / loud[2])) < 2.0 && std::fabs(db(loud[1] / plain)) < 2.5 && std::fabs(db(loud[2] / plain)) < 2.5,
			f("4 grains at once and 16 at once are about as loud as the sample (%.1f and %.1f dB against it; 1 at once %.1f)", db(loud[1] / plain), db(loud[2] / plain), db(loud[0] / plain)));
	}
	{ // TRAVEL is how fast the place moves, and is not the pitch.
		std::shared_ptr<Sample> tone = made(sine(440.0, 4.0));
		Rig rig;
		rig.engine.setSample(tone);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.travel = 0.25f; // half speed
		rig.c.size = 0.3f;
		std::vector<float> out = rig.run(48000);
		float where[MAX_GRAINS];
		int n = rig.engine.grains(where, MAX_GRAINS);
		float furthest = 0.f;
		for (int i = 0; i < n; i++)
			furthest = std::max(furthest, where[i]);
		check(n > 0 && furthest > 22000.f && furthest < 26000.f, f("TRAVEL at half speed: after a second the grains are half a second in (frame %g)", furthest));
		check(sizeAt(out, 440.0, 48000.0, 9600) > 0.5 && sizeAt(out, 440.0, 48000.0, 9600) > 20.0 * sizeAt(out, 220.0, 48000.0, 9600), "and the pitch is what it was");
		rig.c.voct = 1.f;
		out = rig.run(48000);
		check(sizeAt(out, 880.0, 48000.0, 9600) > 20.0 * sizeAt(out, 440.0, 48000.0, 9600), "V/OCT moves the pitch inside the grains");
		rig.c.voct = 0.f;
		rig.c.travel = 0.f;
		rig.c.start = 0.5f;
		rig.run(48000);
		n = rig.engine.grains(where, MAX_GRAINS);
		bool held = n > 0;
		for (int i = 0; i < n; i++)
			held = held && where[i] >= 96000.f && where[i] < 96000.f + 3000.f;
		check(held, "TRAVEL at nothing: the grains stay where START is");
		rig.c.travel = -0.5f;
		rig.run(24000);
		n = rig.engine.grains(where, MAX_GRAINS);
		float least = 1e9f;
		for (int i = 0; i < n; i++)
			least = std::min(least, where[i]);
		check(n > 0 && least > 96000.f + 60000.f, f("TRAVEL to the left: backwards through the stretch, round from its start to its end (frame %g)", least));
	}
	{ // SHAPE and EDGE are heard: a hard edge is brighter than a soft one on a low tone
		double bright[2];
		for (int k = 0; k < 2; k++) {
			Rig rig;
			rig.engine.setSample(made(sine(100.0, 2.0)));
			rig.c.mix = 1.f;
			rig.c.mode = LOOP;
			rig.c.scatter = 1.f;
			rig.c.size = 0.2f;
			rig.c.edge = k ? 1.f : 0.f;
			std::vector<float> out = rig.run(96000);
			bright[k] = brightness(out, 4800, 96000);
		}
		check(bright[1] > 3.0 * bright[0], f("EDGE at the top clicks (%.4f against %.4f)", bright[1], bright[0]));
	}
	{ // SCATTER throws them about, inside the stretch
		Rig rig;
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.travel = 0.f;
		rig.c.start = 0.25f;
		rig.c.length = lengthKnob(1.f, 4.f);
		rig.c.scatter = 1.f;
		rig.c.steps = NEVER;
		rig.c.size = 0.f;
		float low = 1e9f, high = 0.f;
		rig.step(true);
		for (int i = 0; i < 96000; i++) {
			rig.step();
			if (rig.frame.grain) {
				float where[MAX_GRAINS];
				int n = rig.engine.grains(where, MAX_GRAINS);
				for (int j = 0; j < n; j++) {
					low = std::min(low, where[j]);
					high = std::max(high, where[j]);
				}
			}
		}
		check(low >= 48000.f && high < 96000.f + 300.f && high - low > 40000.f, f("SCATTER at full: grains from all over the stretch and nowhere else (frames %g to %g)", low, high));
	}
}

TEST(pattern) {
	std::shared_ptr<Sample> hiss = made(noise(4.0, 21));
	auto cloud = [&](Rig& rig, int steps) {
		rig.engine.setSample(hiss);
		rig.c.mix = 1.f;
		rig.c.mode = LOOP;
		rig.c.travel = 0.f;
		rig.c.scatter = 1.f;
		rig.c.rateIs = CLOCK; // four to a beat of 3840 samples: one every 960, exactly
		rig.clockEvery = 3840;
		rig.c.size = 0.2f;
		rig.c.steps = steps;
		for (int i = 0; i < 2 * 3840; i++)
			rig.step();
	};
	auto repeats = [](const std::vector<float>& x, size_t from, size_t period) {
		double worst = 0.0;
		for (size_t i = from; i + period < x.size(); i++)
			worst = std::max(worst, (double) std::fabs(x[i] - x[i + period]));
		return worst;
	};
	Rig rig;
	cloud(rig, 4);
	std::vector<float> out = rig.run(48000);
	check(repeats(out, 9600, 4 * 960) < 1e-3 && repeats(out, 9600, 960) > 0.5 && repeats(out, 9600, 2 * 960) > 0.5, f("four steps: the cloud repeats every four grains and no sooner (%.2g V)", repeats(out, 9600, 4 * 960)));
	Rig seven;
	cloud(seven, 7);
	out = seven.run(48000);
	check(repeats(out, 9600, 7 * 960) < 1e-3 && repeats(out, 9600, 4 * 960) > 0.5, "seven steps: every seven");
	Rig never;
	cloud(never, NEVER);
	out = never.run(96000);
	check(repeats(out, 9600, 32 * 960) > 0.5 && repeats(out, 9600, 33 * 960) > 0.5, "at the top it never repeats");

	// the same seed is the same sound; NEW is another
	Rig a(48000.f, 5), b(48000.f, 5), d(48000.f, 6);
	cloud(a, 8);
	cloud(b, 8);
	cloud(d, 8);
	std::vector<float> one = a.run(23040), two = b.run(23040), three = d.run(23040); // six beats
	check(one == two && one != three, "the same seed gives the same pattern, another seed another");
	d.engine.setPattern(a.engine.pattern());
	three = d.run(23040);
	check(one == three, "a pattern saved and given back is the same pattern");
	uint32_t was = a.engine.pattern();
	a.frame.fresh = true;
	two = a.run(23040);
	check(a.engine.pattern() != was && one != two, "NEW makes another");
	// a trigger starts the pattern from its first step
	std::vector<float> again = b.run(23040);
	check(again == one, "a trigger starts it from its first step again");

	// SKIP leaves out the same steps each time round
	Rig gaps;
	cloud(gaps, 16);
	gaps.c.skip = 0.5f;
	gaps.run(16 * 960 * 4);
	size_t each = gaps.grainsAt.size() / 4;
	bool same = gaps.grainsAt.size() % 4 == 0 && each >= 3 && each <= 13;
	for (size_t i = 0; same && i < each; i++)
		same = std::labs((gaps.grainsAt[i + each] - gaps.grainsAt[i]) - 16 * 960) <= 1;
	check(same, f("SKIP at half: some of the sixteen steps are left out, the same ones each time (%g of them sound)", (double) each));
	Rig none;
	cloud(none, 16);
	none.c.skip = 1.f;
	none.run(24000);
	check(none.grainsAt.empty(), "SKIP at full: none sound");

	// FLIP turns them round
	Rig turned;
	cloud(turned, 8);
	turned.c.flip = 1.f;
	turned.c.scatter = 0.f;
	turned.c.start = 0.5f;
	turned.c.size = 0.5f;
	turned.step(true);
	float where[MAX_GRAINS];
	turned.engine.grains(where, MAX_GRAINS);
	float began = where[0];
	for (int i = 0; i < 2400; i++)
		turned.step();
	turned.engine.grains(where, MAX_GRAINS);
	check(std::fabs(began - (96000.f + 4800.f)) < 2.f && std::fabs(where[0] - (began - 2400.f)) < 2.f, f("FLIP at full: a grain plays its piece from the far end back (%g then %g)", began, where[0]));

	// SPREAD throws them left and right
	Rig wide;
	cloud(wide, 8);
	out = wide.run(24000);
	check(out == wide.right, "with no SPREAD both sides are the same");
	wide.c.spread = 1.f;
	out = wide.run(48000);
	double differ = 0;
	for (size_t i = 0; i < out.size(); i++)
		differ += std::fabs(out[i] - wide.right[i]);
	check(differ / out.size() > 0.2 && rms(out) > 0.5 && rms(wide.right) > 0.5, "with SPREAD they differ, and neither is empty");
}

TEST(wear) {
	std::shared_ptr<Sample> hiss = made(noise(2.0, 41));
	Rig rig;
	rig.engine.setSample(hiss);
	rig.c.mode = LOOP;
	rig.c.length = lengthKnob(1.f, 2.f); // the first half
	rig.c.wear = 1.f;
	std::vector<float> fresh;
	{
		Rig clean;
		clean.engine.setSample(hiss);
		clean.c.mode = LOOP;
		clean.c.length = rig.c.length;
		fresh = clean.run(48000);
	}
	rig.run(4 * 48000);
	const float* wear = rig.engine.wear();
	float least = 1.f, top = 0.f, beyond = 0.f;
	for (int i = 4; i < PARTS / 2 - 4; i++) {
		least = std::min(least, wear[i]);
		top = std::max(top, wear[i]);
	}
	for (int i = PARTS / 2 + 4; i < PARTS; i++)
		beyond = std::max(beyond, wear[i]);
	check(least > 0.4f && top < 0.6f, f("WEAR at full, four times round: the part played is half worn (%.3f to %.3f)", least, top));
	check(beyond == 0.f, "and the part not played is untouched");

	// WEAR at nothing adds none, but what is there is still heard
	rig.c.wear = 0.f;
	std::vector<float> kept(wear, wear + PARTS);
	std::vector<float> worn = rig.run(48000);
	check(std::equal(kept.begin(), kept.end(), rig.engine.wear()), "WEAR at nothing adds no more");
	double dull = brightness(worn, 4800, 43200) / brightness(fresh, 4800, 43200);
	check(dull < 0.75 && rms(worn, 4800) > 0.3, f("a half-worn part is duller (%.2f of the brightness it had)", dull));
	rig.c.length = 1.f;
	rig.c.start = 0.625f; // well clear of the worn half
	std::vector<float> other = rig.run(30000);
	bool same = true;
	for (size_t i = 2000; i < 30000; i++)
		same = same && other[i] == FULL_SCALE * hiss->data[0][60000 + i];
	check(same, "the part that was not played still comes out to the sample");

	// more wear: duller still, rough, and it crumbles
	std::vector<float> all(PARTS, 1.f);
	rig.engine.setWear(all.data());
	rig.c.start = 0.f;
	rig.c.mode = SHOT;
	std::vector<float> ruined = rig.run(96000);
	double duller = brightness(ruined, 4800, 91200) / brightness(fresh, 4800, 43200);
	check(duller < dull && finite(ruined), f("worn out, it is duller still (%.2f)", duller));
	auto gaps = [](const std::vector<float>& x) {
		std::vector<bool> quiet;
		for (size_t i = 0; i + 96 <= x.size(); i += 96)
			quiet.push_back(rms(x, i, i + 96) < 0.02);
		return quiet;
	};
	std::vector<bool> first = gaps(ruined);
	int holes = 0;
	for (bool q : first)
		holes += q;
	check(holes > (int) first.size() / 5 && holes < (int) first.size() * 4 / 5, f("and it crumbles: %g%% of it is gaps", 100.0 * holes / first.size()));
	std::vector<bool> second = gaps(rig.run(96000));
	int agree = 0;
	for (size_t i = 0; i < first.size(); i++)
		agree += first[i] == second[i];
	// (not to the millisecond: a worn-out part's speed strays, and it crackles)
	check(agree > (int) first.size() * 65 / 100, f("the gaps are in the same places the next time (%g%% the same)", 100.0 * agree / first.size()));
	// kept and given back: another engine crumbles in the same places
	Rig twin(48000.f, 1234);
	twin.engine.setSample(hiss);
	twin.engine.setWear(all.data());
	std::vector<bool> elsewhere = gaps(twin.run(96000));
	int alike = 0;
	for (size_t i = 0; i < first.size(); i++)
		alike += first[i] == elsewhere[i];
	twin.engine.setGrit(rig.engine.grit());
	std::vector<bool> given = gaps(twin.run(96000));
	agree = 0;
	for (size_t i = 0; i < first.size(); i++)
		agree += first[i] == given[i];
	check(agree > (int) first.size() * 65 / 100 && alike < agree - (int) first.size() / 10, f("where it crumbles can be saved and given back (%g%% the same; %g%% without)", 100.0 * agree / first.size(), 100.0 * alike / first.size()));

	// a part between: rough, and unsteady in pitch
	std::vector<float> most_(PARTS, 0.55f);
	Rig tone;
	tone.engine.setSample(made(sine(1000.0, 2.0)));
	tone.engine.setWear(most_.data());
	std::vector<float> wobbly = tone.run(96000);
	double size, rest;
	fit(wobbly, 4800, 91200, 1000.0, 48000.0, size, rest);
	double whole = rms(wobbly, 4800, 91200) * std::sqrt(2.0);
	check(db(rest / whole) > -40.0 && whole > 0.5, f("a worn tone is no longer clean: what is not the tone is at %.1f dB of it", db(rest / whole)));
	tone.engine.restore();
	wobbly = tone.run(96000);
	fit(wobbly, 4800, 91200, 1000.0, 48000.0, size, rest);
	check(db(rest / size) < -100.0, "RESTORE: it is clean again");

	// RESTORE as a trigger, while playing
	rig.engine.setWear(all.data());
	rig.frame.restore = true;
	std::vector<float> back = rig.run(96000);
	same = true;
	for (size_t i = 200; i < back.size(); i++) // (what was playing takes 2 ms to fade under the new trigger)
		same = same && back[i] == FULL_SCALE * hiss->data[0][i];
	check(same, "RESTORE: the sample as it was loaded, to the sample");

	// grains wear it too, where they read; and what is not heard does not
	Rig cloud;
	cloud.engine.setSample(hiss);
	cloud.c.mix = 1.f;
	cloud.c.mode = LOOP;
	cloud.c.travel = 0.f;
	cloud.c.start = 0.75f;
	cloud.c.wear = 1.f;
	cloud.run(96000);
	wear = cloud.engine.wear();
	float there = 0.f, elsewhere_ = 0.f;
	for (int i = 0; i < PARTS; i++) {
		if (i >= 768 && i < 768 + 56)
			there = std::max(there, wear[i]);
		else if (i < 760 || i > 768 + 64)
			elsewhere_ = std::max(elsewhere_, wear[i]);
	}
	check(there > 0.5f && elsewhere_ == 0.f, f("grains held in one place wear that place and no other (%.2f there)", there));
	Rig silent;
	silent.engine.setSample(hiss);
	silent.c.mode = LOOP;
	silent.c.wear = 1.f;
	silent.c.level = 0.f;
	silent.c.mix = 1.f;
	silent.c.skip = 1.f;
	silent.run(96000);
	bool untouched = true;
	for (int i = 0; i < PARTS; i++)
		untouched = untouched && silent.engine.wear()[i] == 0.f;
	check(untouched, "with MIX on the grains and none sounding, nothing is worn");
	// another sample starts fresh
	cloud.engine.setSample(hiss);
	untouched = true;
	for (int i = 0; i < PARTS; i++)
		untouched = untouched && cloud.engine.wear()[i] == 0.f;
	check(untouched && !cloud.engine.playing(), "another sample starts fresh, and stopped");
}

// ---------------------------------------------------------------- files

static void put(std::vector<uint8_t>& b, const char* four) { b.insert(b.end(), four, four + 4); }
static void le16(std::vector<uint8_t>& b, uint32_t v) {
	b.push_back(v & 255);
	b.push_back((v >> 8) & 255);
}
static void le32(std::vector<uint8_t>& b, uint32_t v) {
	le16(b, v & 0xffff);
	le16(b, v >> 16);
}
static void be16(std::vector<uint8_t>& b, uint32_t v) {
	b.push_back((v >> 8) & 255);
	b.push_back(v & 255);
}
static void be32(std::vector<uint8_t>& b, uint32_t v) {
	be16(b, v >> 16);
	be16(b, v & 0xffff);
}
// One sample as the file would hold it.
static void sampleBytes(std::vector<uint8_t>& b, float v, int bits, bool floating, bool big, bool unsignedEight) {
	uint8_t raw[8];
	int n = bits / 8;
	if (floating && bits == 32) {
		std::memcpy(raw, &v, 4);
	}
	else if (floating) {
		double d = v;
		std::memcpy(raw, &d, 8);
	}
	else {
		double scale = bits == 8 ? 127.0 : bits == 16 ? 32767.0 : bits == 24 ? 8388607.0 : 2147483647.0;
		int64_t whole = (int64_t) std::floor((double) v * scale + 0.5);
		if (bits == 8 && unsignedEight)
			whole += 128;
		for (int i = 0; i < n; i++)
			raw[i] = (uint8_t) ((whole >> (8 * i)) & 255);
	}
	for (int i = 0; i < n; i++)
		b.push_back(raw[big ? n - 1 - i : i]);
}
static std::vector<uint8_t> wav(const std::vector<std::vector<float>>& channels, uint32_t rate, int bits, bool floating, bool extensible = false, int oddChunk = 0) {
	std::vector<uint8_t> b;
	const uint32_t n = (uint32_t) channels.size(), frames = (uint32_t) channels[0].size(), each = bits / 8;
	put(b, "RIFF");
	le32(b, 0);
	put(b, "WAVE");
	if (oddChunk) { // something else first, of an odd length
		put(b, "LIST");
		le32(b, oddChunk);
		for (int i = 0; i < oddChunk + (oddChunk & 1); i++)
			b.push_back(0x55);
	}
	put(b, "fmt ");
	le32(b, extensible ? 40 : 16);
	le16(b, extensible ? 0xfffe : (floating ? 3 : 1));
	le16(b, n);
	le32(b, rate);
	le32(b, rate * n * each);
	le16(b, n * each);
	le16(b, bits);
	if (extensible) {
		le16(b, 22);
		le16(b, bits);
		le32(b, 3);
		le16(b, floating ? 3 : 1);
		static const uint8_t rest[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};
		b.insert(b.end(), rest, rest + 14);
	}
	put(b, "data");
	le32(b, frames * n * each);
	for (uint32_t i = 0; i < frames; i++)
		for (uint32_t c = 0; c < n; c++)
			sampleBytes(b, channels[c][i], bits, floating, false, true);
	uint32_t size = (uint32_t) b.size() - 8;
	b[4] = size & 255;
	b[5] = (size >> 8) & 255;
	b[6] = (size >> 16) & 255;
	b[7] = (size >> 24) & 255;
	return b;
}
static std::vector<uint8_t> aiff(const std::vector<std::vector<float>>& channels, double rate, int bits, const char* kind = NULL) {
	std::vector<uint8_t> b;
	const uint32_t n = (uint32_t) channels.size(), frames = (uint32_t) channels[0].size(), each = bits / 8;
	const bool floating = kind && (std::strcmp(kind, "fl32") == 0 || std::strcmp(kind, "fl64") == 0);
	const bool little = kind && std::strcmp(kind, "sowt") == 0;
	put(b, "FORM");
	be32(b, 0);
	put(b, kind ? "AIFC" : "AIFF");
	put(b, "COMM");
	be32(b, kind ? 24 : 18);
	be16(b, n);
	be32(b, frames);
	be16(b, bits);
	int exponent;
	double mantissa = std::frexp(rate, &exponent);
	be16(b, (uint32_t) (exponent - 1 + 16383));
	uint64_t m = (uint64_t) std::ldexp(mantissa, 64);
	be32(b, (uint32_t) (m >> 32));
	be32(b, (uint32_t) (m & 0xffffffffu));
	if (kind) {
		put(b, kind);
		be16(b, 0); // an empty name
	}
	put(b, "SSND");
	be32(b, 8 + frames * n * each);
	be32(b, 0);
	be32(b, 0);
	for (uint32_t i = 0; i < frames; i++)
		for (uint32_t c = 0; c < n; c++)
			sampleBytes(b, channels[c][i], bits, floating, !little, false);
	uint32_t size = (uint32_t) b.size() - 8;
	b[4] = (size >> 24) & 255;
	b[5] = (size >> 16) & 255;
	b[6] = (size >> 8) & 255;
	b[7] = size & 255;
	return b;
}

TEST(files) {
	std::vector<std::vector<float>> two = {sine(440.0, 0.25, 44100.0, 0.8), sine(330.0, 0.25, 44100.0, 0.6)};
	two[0][0] = 1.f; // the ends of the scale
	two[0][1] = -1.f;
	std::vector<std::vector<float>> one = {two[0]};
	auto matches = [&](const std::vector<uint8_t>& bytes, const std::vector<std::vector<float>>& want, double rate, double within, const std::string& what) {
		Sample s;
		std::string why;
		bool ok = decode(bytes.data(), bytes.size(), s, why);
		double worst = 0.0;
		if (ok && s.frames == want[0].size() && s.channels == (int) std::min<size_t>(2, want.size())) {
			for (int c = 0; c < s.channels; c++)
				for (size_t i = 0; i < s.frames; i++)
					worst = std::max(worst, (double) std::fabs(s.data[c][i] - want[c][i]));
		}
		else {
			worst = 99.0;
		}
		check(ok && worst <= within && std::fabs(s.sampleRate - rate) < 1e-3 && !s.cut && s.low.size() == (size_t) OVERVIEW,
			what + f(": read, and right to within %.2g (%g frames, %g channels, %g Hz)", worst, (double) s.frames, s.channels, s.sampleRate) + (ok ? "" : " [" + why + "]"));
	};
	struct Size { int bits; bool floating; double within; };
	// (a whole-number sample is right to a step and a half of its size: full scale is one step short in the writing here)
	static const Size sizes[] = {{8, false, 1.6 / 128}, {16, false, 1.6 / 32768}, {24, false, 1.6 / 8388608}, {32, false, 1e-7}, {32, true, 0.0}, {64, true, 0.0}};
	for (const Size& z : sizes) {
		std::string name = f(z.floating ? "%g-bit floating" : "%g-bit", z.bits);
		matches(wav(two, 44100, z.bits, z.floating), two, 44100.0, z.within, "a stereo WAV, " + name);
		matches(wav(one, 48000, z.bits, z.floating), one, 48000.0, z.within, "a mono WAV, " + name);
		if (z.bits != 64 && !z.floating)
			matches(aiff(two, 44100.0, z.bits), two, 44100.0, z.within, "a stereo AIFF, " + name);
	}
	matches(wav(two, 96000, 24, false, true), two, 96000.0, 1.6 / 8388608, "a WAV with the longer header");
	matches(wav(two, 96000, 32, true, true), two, 96000.0, 0.0, "and one of floating samples");
	matches(wav(two, 44100, 16, false, false, 7), two, 44100.0, 1.6 / 32768, "a WAV with an odd-sized part ahead of its sound");
	matches(aiff(one, 22050.0, 16), one, 22050.0, 1.6 / 32768, "a mono AIFF at 22.05 kHz");
	matches(aiff(two, 44100.0, 16, "sowt"), two, 44100.0, 1.6 / 32768, "an AIFF-C the other way round (sowt)");
	matches(aiff(two, 48000.0, 16, "NONE"), two, 48000.0, 1.6 / 32768, "an AIFF-C that is not compressed");
	matches(aiff(two, 48000.0, 32, "fl32"), two, 48000.0, 0.0, "an AIFF-C of floating samples");
	matches(aiff(two, 48000.0, 64, "fl64"), two, 48000.0, 0.0, "and of 64-bit ones");
	std::vector<std::vector<float>> six = {two[0], two[1], one[0], one[0], one[0], one[0]};
	matches(wav(six, 48000, 16, false), two, 48000.0, 1.6 / 32768, "a WAV of six channels: the first two");

	Sample s;
	std::string why;
	// a file whose header does not say how long it is, and one that stops short
	std::vector<uint8_t> bytes = wav(two, 44100, 16, false);
	std::vector<uint8_t> open = bytes;
	for (int i = 40; i < 44; i++)
		open[i] = 0;
	check(decode(open.data(), open.size(), s, why) && s.frames == two[0].size(), "a WAV that does not say how long its sound is: read to the end of the file");
	std::vector<uint8_t> shortened(bytes.begin(), bytes.begin() + 44 + 4000);
	check(decode(shortened.data(), shortened.size(), s, why) && s.frames == 1000 && s.data[1][999] != 0.f, "a WAV that stops short: read as far as it goes");
	// what it will not read, and says so
	check(!decode(NULL, 0, s, why) && !why.empty() && s.frames == 0, "nothing at all: refused (" + why + ")");
	check(!decode(bytes.data(), 11, s, why) && !why.empty(), "eleven bytes: refused");
	std::vector<uint8_t> junk(5000);
	Dice dice(8);
	for (uint8_t& v : junk)
		v = (uint8_t) dice.next();
	check(!decode(junk.data(), junk.size(), s, why) && why.find("not a WAV") != std::string::npos, "noise: refused (" + why + ")");
	std::vector<uint8_t> squeezed = bytes;
	squeezed[20] = 2; // ADPCM
	check(!decode(squeezed.data(), squeezed.size(), s, why) && why.find("compressed") != std::string::npos, "a compressed WAV: refused (" + why + ")");
	std::vector<uint8_t> packed = aiff(two, 44100.0, 16, "ima4");
	check(!decode(packed.data(), packed.size(), s, why) && why.find("compressed") != std::string::npos, "a compressed AIFF-C: refused");
	std::vector<uint8_t> none = bytes;
	none[22] = none[23] = 0;
	check(!decode(none.data(), none.size(), s, why) && !why.empty(), "no channels: refused (" + why + ")");
	std::vector<uint8_t> still = bytes;
	still[24] = still[25] = still[26] = still[27] = 0;
	check(!decode(still.data(), still.size(), s, why) && !why.empty(), "no sample rate: refused (" + why + ")");
	std::vector<uint8_t> headless(bytes.begin(), bytes.begin() + 12);
	check(!decode(headless.data(), headless.size(), s, why) && why.find("no sound") != std::string::npos, "a WAV with nothing in it: refused (" + why + ")");
	std::vector<uint8_t> empty = wav({std::vector<float>()}, 48000, 16, false);
	check(!decode(empty.data(), empty.size(), s, why), "a WAV with no samples: refused");
	std::vector<uint8_t> huge = bytes;
	for (int i = 16; i < 20; i++)
		huge[i] = 0xff; // a header that claims to be 4 GB long
	decode(huge.data(), huge.size(), s, why);
	check(true, "a header that lies about its length does no harm");

	// too long: cut at five minutes
	std::vector<std::vector<float>> longOne = {std::vector<float>(8000 * 301, 0.25f)};
	std::vector<uint8_t> big = wav(longOne, 8000, 8, false);
	check(decode(big.data(), big.size(), s, why) && s.cut && s.frames == 8000u * 300u && std::fabs(s.seconds() - MAX_SECONDS) < 1e-3, f("a file of 301 seconds is cut at %g", MAX_SECONDS));

	// any damage at all: it may be refused or read, and does no harm
	int read = 0;
	std::vector<uint8_t> kinds[4] = {wav(two, 44100, 16, false), wav(two, 44100, 32, true, true), aiff(two, 44100.0, 24), aiff(two, 48000.0, 16, "sowt")};
	bool sane = true;
	for (int trial = 0; trial < 4000; trial++) {
		std::vector<uint8_t> damaged = kinds[trial % 4];
		int changes = 1 + (int) (dice.next() % 4);
		for (int k = 0; k < changes; k++)
			damaged[dice.next() % 80] = (uint8_t) dice.next();
		if (trial % 5 == 0)
			damaged.resize(dice.next() % damaged.size());
		if (decode(damaged.data(), damaged.size(), s, why)) {
			read++;
			sane = sane && s.frames > 0 && s.frames <= damaged.size() && (s.channels == 1 || s.channels == 2) && s.data[0].size() == s.frames && s.sampleRate >= 1000.f;
			for (int c = 0; c < s.channels && sane; c++)
				for (float v : s.data[c])
					sane = sane && std::isfinite(v);
		}
		else {
			sane = sane && !why.empty() && s.frames == 0;
		}
	}
	check(sane, f("4000 damaged files: each is refused with a reason or read as sound (%g were read)", read));
}

TEST(repeatable) {
	std::shared_ptr<Sample> hiss = made(noise(1.0, 2));
	auto wreck = [&](Rig& rig) {
		rig.engine.setSample(hiss);
		rig.c.mode = LOOP;
		rig.c.mix = 0.5f;
		rig.c.wear = 1.f;
		rig.c.scatter = 0.7f;
		rig.c.skip = 0.3f;
		rig.c.flip = 0.4f;
		rig.c.spread = 1.f;
		return rig.run(10 * 48000);
	};
	Rig a(48000.f, 9), b(48000.f, 9), c(48000.f, 10);
	std::vector<float> one = wreck(a), two = wreck(b), three = wreck(c);
	check(one == two && a.right == b.right, "the same seed, the same sound, wear and all");
	check(one != three, "another seed, another");
	check(most(std::vector<float>(a.engine.wear(), a.engine.wear() + PARTS)) > 0.9f, "ten times round at full WEAR wears it out");
}

TEST(survives_anything) {
	std::vector<std::shared_ptr<Sample>> samples = {
		made(noise(0.7, 4)), made(std::vector<float>(1, 0.5f)), made(std::vector<float>(2, -0.5f)), made(noise(0.01, 6), 8000.f),
		made(std::vector<float>(5000, 1e30f)), made(noise(0.5, 7), 192000.f, new std::vector<float>(noise(0.5, 8))),
	};
	Dice dice(17);
	for (float rate : {44100.f, 48000.f, 96000.f}) {
		Rig rig(rate, 3);
		bool sound = true;
		float top = 0.f;
		for (int block = 0; block < 60000 && sound; block++) {
			if (block % 6000 == 0)
				rig.engine.setSample(block % 42000 == 36000 ? std::shared_ptr<Sample>() : samples[(block / 6000) % samples.size()]);
			Controls& c = rig.c;
			if (dice.next() % 20 == 0) {
				c.start = dice.unipolar() * 1.4f - 0.2f;
				c.startCv = dice.bipolar() * 12.f;
				c.length = dice.unipolar() * 1.4f - 0.2f;
				c.snap = (int) (dice.next() % 5) - 1;
				c.grid = (int) (dice.next() % 80) - 8;
				c.sensitivity = (int) (dice.next() % 6) - 2;
				c.semitoneSlices = dice.next() & 1;
				c.pitch = dice.bipolar() * 1.5f;
				c.voct = dice.bipolar() * 12.f;
				c.reverse = dice.next() & 1;
				c.mode = (int) (dice.next() % 5) - 1;
				c.size = dice.unipolar() * 1.4f - 0.2f;
				c.rate = dice.unipolar() * 1.4f - 0.2f;
				c.rateIs = (int) (dice.next() % 5) - 1;
				c.shape = dice.unipolar() * 1.4f - 0.2f;
				c.edge = dice.unipolar() * 1.4f - 0.2f;
				c.travel = dice.bipolar() * 1.5f;
				c.scatter = dice.unipolar() * 1.4f - 0.2f;
				c.steps = (int) (dice.next() % 40) - 3;
				c.skip = dice.unipolar() * 1.2f - 0.1f;
				c.flip = dice.unipolar() * 1.2f - 0.1f;
				c.spread = dice.unipolar() * 1.4f - 0.2f;
				c.wear = dice.unipolar() * 1.4f - 0.2f;
				c.mix = dice.unipolar() * 1.4f - 0.2f;
				c.level = dice.unipolar() * 1.4f - 0.2f;
				c.quality = dice.unipolar() * 1.4f - 0.2f;
				c.filter = dice.bipolar() * 1.3f;
				c.resonance = dice.unipolar() * 1.4f - 0.2f;
				if (dice.next() % 50 == 0)
					c.voct = std::numeric_limits<float>::quiet_NaN();
			}
			rig.gate = dice.next() % 3 != 0;
			rig.clockEvery = 1 + dice.next() % 3000;
			for (int i = 0; i < 16; i++) {
				rig.frame.fresh = dice.next() % 5000 == 0;
				rig.frame.restore = dice.next() % 50000 == 0;
				rig.step(dice.next() % 700 == 0, dice.next() % 9000 == 0);
				sound = sound && std::isfinite(rig.frame.out[0]) && std::isfinite(rig.frame.out[1]);
				top = std::max(top, std::max(std::fabs(rig.frame.out[0]), std::fabs(rig.frame.out[1])));
			}
			float where[MAX_GRAINS];
			double from, to;
			rig.engine.grains(where, MAX_GRAINS);
			rig.engine.stretch(from, to);
			sound = sound && to >= from && rig.engine.step() >= 0 && rig.engine.step() < MAX_STEPS;
		}
		check(sound && top <= CEILING, f("every control thrown about at %g Hz, over six odd samples and none: what comes out is sound and inside the ceiling (%g V at the most)", rate, top));
	}
	Rig bare;
	std::vector<float> out = bare.run(4800);
	check(most(out) == 0.f && !bare.engine.playing(), "with no sample it is silent, and a trigger does nothing");
}

TEST(quality) {
	CHECK_NEAR(qualityHz(0.f), 1500.0, 0.01);
	CHECK_NEAR(qualityHz(0.4f), 6000.0, 1.0);
	CHECK_NEAR(qualityHz(0.8f), 24000.0, 5.0);
	CHECK_NEAR(qualityHz(1.f), 48000.0, 5.0);
	CHECK_EQ(qualityBits(0.f), 4.f);
	CHECK_NEAR(qualityBits(0.4f), 8.0, 1e-5);
	CHECK_NEAR(qualityBits(0.8f), 12.0, 1e-5);
	CHECK_EQ(qualityAmount(1.f), 0.f);
	CHECK_NEAR(qualityAmount(0.975f), 0.5, 1e-4);
	CHECK_EQ(qualityAmount(0.9f), 1.f);
	CHECK_EQ(qualityAmount(0.f), 1.f);

	std::shared_ptr<Sample> tone = made(sine(440.0, 2.0));
	auto play = [&](float quality, float pitch, std::shared_ptr<Sample> sample) {
		Rig rig;
		rig.engine.setSample(sample);
		rig.c.quality = quality;
		rig.c.pitch = pitch;
		return rig.run(48000);
	};
	// how many samples are the same as the one before: the machine holding a frame
	auto held = [](const std::vector<float>& x) {
		int same = 0, of = 0;
		for (size_t i = 1000; i < x.size() - 1000; i++, of++)
			same += x[i] == x[i - 1];
		return (double) same / of;
	};
	auto apart = [](const std::vector<float>& a, const std::vector<float>& b, float& top) {
		double sum = 0.0;
		top = 0.f;
		for (size_t i = 0; i < a.size(); i++) {
			sum += (double) (a[i] - b[i]) * (a[i] - b[i]);
			top = std::max(top, std::fabs(a[i] - b[i]));
		}
		return std::sqrt(sum / a.size());
	};
	float top;

	std::vector<float> clean = play(1.f, 0.f, tone);
	bool same = true;
	for (size_t i = 0; i < clean.size(); i++)
		same = same && clean[i] == FULL_SCALE * tone->left()[i];
	check(same, "QUALITY at the top: the sample as it is, to the sample");

	// 6 kHz and 8 bits: each of the machine's frames lasts 8 samples, of which one is the step to the next
	std::vector<float> low = play(0.4f, 0.f, tone);
	check(std::fabs(held(low) - 0.75) < 0.01, f("at 0.4 a frame is held for 8 samples (%.3f of them the same as the one before)", held(low)));
	check(std::fabs(sizeAt(low, 440.0, 48000.0, 4800) - 2.5) < 0.1, f("and the note is still there (%.3f V of 2.5)", sizeAt(low, 440.0, 48000.0, 4800)));
	double off = apart(low, clean, top);
	check(off > 0.1 && off < 0.6, f("but it is no longer the sample (%.3f V apart)", off));
	bool stepped = true;
	for (size_t i = 1000; i < low.size(); i++) {
		double level = low[i] / (FULL_SCALE / 128.0);
		if (low[i] == low[i - 1])
			stepped = stepped && std::fabs(level - std::floor(level + 0.5)) < 1e-3;
	}
	check(stepped, "and each frame is one of 256 levels");

	// at the bottom, 1.5 kHz and 4 bits
	std::vector<float> bottom = play(0.f, 0.f, tone);
	stepped = true;
	for (size_t i = 1000; i < bottom.size(); i++) {
		double level = bottom[i] / (FULL_SCALE / 8.0);
		if (bottom[i] == bottom[i - 1])
			stepped = stepped && std::fabs(level - std::floor(level + 0.5)) < 1e-4;
	}
	check(stepped && std::fabs(held(bottom) - 30.0 / 32.0) < 0.01, f("at the bottom a frame lasts 32 samples and is one of 16 levels (%.3f)", held(bottom)));
	check(finite(bottom) && most(bottom) <= 2.5f + 0.32f, "and nothing is louder than the sample was, by more than half a level");

	// The steps belong to the sample, not to what comes out: played an octave down they last twice as long.
	std::vector<float> down = play(0.4f, -0.5f, tone);
	check(std::fabs(held(down) - 14.0 / 16.0) < 0.01, f("an octave down, each frame lasts 16 samples (%.3f)", held(down)));
	check(sizeAt(down, 220.0, 48000.0, 4800) > 2.3, f("and the note is an octave down (%.3f V)", sizeAt(down, 220.0, 48000.0, 4800)));
	std::vector<float> up = play(0.4f, 0.5f, tone);
	check(sizeAt(up, 880.0, 48000.0, 4800) > 2.2 && std::fabs(held(up) - 0.5) < 0.02, f("an octave up, 4 samples (%.3f V, %.3f)", sizeAt(up, 880.0, 48000.0, 4800), held(up)));

	// the top twentieth of the knob fades from the one to the other
	double nearly = apart(play(0.999f, 0.f, tone), clean, top);
	check(nearly > 0.0 && top < 0.01f, f("just under the top it is all but the sample (%.4f V apart at the most)", top));
	double half = apart(play(0.975f, 0.f, tone), clean, top);
	check(half > nearly && top < 0.1f, f("half way down that twentieth, a little further (%.4f V)", top));
	double edge = apart(play(0.95f, 0.f, tone), clean, top);
	check(edge > half && top < 0.2f, f("and at its foot, further (%.4f V)", top));

	// a file at another rate keeps its note, and the machine's rate is the same in hertz
	std::shared_ptr<Sample> cd = made(sine(440.0, 2.0, 44100.0), 44100.f);
	std::vector<float> other = play(0.4f, 0.f, cd);
	check(std::fabs(sizeAt(other, 440.0, 48000.0, 4800) - 2.5) < 0.1 && std::fabs(held(other) - 0.75) < 0.02,
		f("a 44.1 kHz file at 0.4: the same note, and frames as long (%.3f V, %.3f)", sizeAt(other, 440.0, 48000.0, 4800), held(other)));

	// backwards, the grains, both sides, and wear
	{
		std::vector<float> l = noise(1.0, 21), r = noise(1.0, 22);
		std::shared_ptr<Sample> stereo = made(l, 48000.f, &r);
		Rig rig;
		rig.engine.setSample(stereo);
		rig.c.quality = 0.4f;
		rig.c.reverse = true;
		std::vector<float> back = rig.run(48000);
		bool mirrored = true;
		// forwards the frames would be these; backwards it is the same frames, in the other order
		Rig forward;
		forward.engine.setSample(stereo);
		forward.c.quality = 0.4f;
		std::vector<float> front = forward.run(48000);
		for (int i = 0; i < 48000; i++)
			mirrored = mirrored && std::fabs(back[i] - front[47999 - i]) < 1e-5 && std::fabs(rig.right[i] - forward.right[47999 - i]) < 1e-5;
		check(mirrored && rms(back) > 0.3 && rig.right != back, f("backwards, the machine's frames are the same frames in the other order, on both sides (%.2f V)", rms(back)));

		// (a low note, which the machine's rate does not take the top off)
		std::shared_ptr<Sample> note = made(sine(220.0, 1.0));
		Rig cloud, plain;
		for (Rig* g : {&cloud, &plain}) {
			g->engine.setSample(note);
			g->c.mode = LOOP;
			g->c.mix = 1.f;
			g->c.scatter = 0.5f;
			g->c.flip = 0.3f;
			g->c.spread = 0.5f;
		}
		cloud.c.quality = 0.4f;
		std::vector<float> rough = cloud.run(48000), fine = plain.run(48000);
		off = apart(rough, fine, top);
		check(finite(rough) && off > 0.03 && std::fabs(db(rms(rough) / rms(fine))) < 1.5, f("the grains come from the machine too, as loud as before (%.2f V apart, %.1f dB)", off, db(rms(rough) / rms(fine))));
		check(cloud.grainsAt == plain.grainsAt, "and at the same moments");

		Rig worn;
		worn.engine.setSample(stereo);
		worn.c.quality = 0.4f;
		worn.c.wear = 1.f;
		worn.c.mode = LOOP;
		std::vector<float> out = worn.run(48000 * 4);
		double sum = 0.0;
		for (int i = 0; i < PARTS; i++)
			sum += worn.engine.wear()[i];
		check(finite(out) && std::fabs(sum / PARTS - 0.5) < 0.03, f("and what it plays still wears (%.3f after four passes)", sum / PARTS));
	}
}

TEST(filter) {
	CHECK_EQ(filterHz(0.f), 0.f);
	CHECK_EQ(filterHz(0.029f), 0.f);
	CHECK_EQ(filterHz(-0.029f), 0.f);
	CHECK_EQ(filterAmount(0.f), 0.f);
	CHECK_EQ(filterAmount(0.029f), 0.f);
	CHECK_EQ(filterAmount(-0.5f), 1.f);
	CHECK_EQ(filterAmount(1.f), 1.f);
	CHECK_NEAR(filterHz(-1.f), 30.0, 0.01);
	CHECK_NEAR(filterHz(1.f), 8000.0, 1.0);
	check(filterHz(-0.031f) > 19000.f && filterHz(0.031f) < 21.f, "FILTER begins at the top of hearing on the left, and at the bottom on the right");
	check(filterHz(-0.5f) < filterHz(-0.4f) && filterHz(0.5f) > filterHz(0.4f), "and closes as it is turned either way");
	CHECK_NEAR(filterQ(0.f), 0.7071, 1e-4);
	CHECK_NEAR(filterQ(1.f), 12.0, 1e-3);

	// the knob for a corner
	auto knobFor = [](double hz, bool high) {
		double low = 0.031, top = 1.0;
		for (int i = 0; i < 50; i++) {
			double mid = 0.5 * (low + top);
			double at = filterHz((float) (high ? mid : -mid));
			if (high ? at < hz : at > hz)
				low = mid;
			else
				top = mid;
		}
		return (float) (high ? low : -low);
	};
	check(std::fabs(filterHz(knobFor(1000.0, false)) - 1000.0) < 1.0 && std::fabs(filterHz(knobFor(1000.0, true)) - 1000.0) < 1.0, "(the test can find the knob for 1 kHz)");

	// three tones at once: 100 Hz, 1 kHz and 8 kHz, each 1 V
	std::vector<float> a = sine(100.0, 2.0, 48000.0, 0.2), b = sine(1000.0, 2.0, 48000.0, 0.2), c8 = sine(8000.0, 2.0, 48000.0, 0.2);
	std::vector<float> three(a.size());
	for (size_t i = 0; i < a.size(); i++)
		three[i] = a[i] + b[i] + c8[i];
	std::shared_ptr<Sample> tones = made(three);
	auto play = [&](std::shared_ptr<Sample> sample, float filter, float resonance) {
		Rig rig;
		rig.engine.setSample(sample);
		rig.c.filter = filter;
		rig.c.resonance = resonance;
		std::vector<float> out = rig.run(48000);
		check(out == rig.right, "(both sides are filtered alike)");
		return out;
	};
	auto level = [&](const std::vector<float>& x, double hz) { return db(sizeAt(x, hz, 48000.0, 24000)); };

	std::vector<float> plain = play(tones, 0.f, 0.f);
	bool same = true;
	for (size_t i = 0; i < plain.size(); i++)
		same = same && plain[i] == FULL_SCALE * three[i];
	check(same, "FILTER in the middle: the sample, to the sample");
	check(play(tones, 0.029f, 1.f) == plain && play(tones, -0.029f, 1.f) == plain, "and a little way either side is still nothing, whatever RESONANCE says");

	std::vector<float> lows = play(tones, knobFor(1000.0, false), 0.f);
	check(std::fabs(level(lows, 100.0)) < 0.1 && std::fabs(level(lows, 1000.0) + 3.0) < 0.3 && std::fabs(level(lows, 8000.0) + 37.8) < 1.5,
		f("to the left, a low-pass at 1 kHz: 100 Hz %.1f dB, 1 kHz %.1f dB, 8 kHz %.1f dB", level(lows, 100.0), level(lows, 1000.0), level(lows, 8000.0)));
	std::vector<float> highs = play(tones, knobFor(1000.0, true), 0.f);
	check(std::fabs(level(highs, 8000.0)) < 0.2 && std::fabs(level(highs, 1000.0) + 3.0) < 0.3 && std::fabs(level(highs, 100.0) + 40.0) < 1.5,
		f("to the right, a high-pass at 1 kHz: 100 Hz %.1f dB, 1 kHz %.1f dB, 8 kHz %.1f dB", level(highs, 100.0), level(highs, 1000.0), level(highs, 8000.0)));
	std::vector<float> shut = play(tones, -1.f, 0.f);
	check(level(shut, 100.0) < -20.0 && level(shut, 1000.0) < -60.0, f("all the way left, 30 Hz: 100 Hz %.1f dB, 1 kHz %.1f dB", level(shut, 100.0), level(shut, 1000.0)));
	std::vector<float> thin = play(tones, 1.f, 0.f);
	check(std::fabs(level(thin, 8000.0) + 3.0) < 0.5 && level(thin, 1000.0) < -34.0 && level(thin, 100.0) < -70.0, f("all the way right, 8 kHz: 8 kHz %.1f dB, 1 kHz %.1f dB", level(thin, 8000.0), level(thin, 1000.0)));

	// RESONANCE
	std::shared_ptr<Sample> quiet = made(sine(1000.0, 2.0, 48000.0, 0.02));
	double flat = db(sizeAt(play(quiet, knobFor(1000.0, false), 0.f), 1000.0, 48000.0, 24000) / 0.1);
	double sharp = db(sizeAt(play(quiet, knobFor(1000.0, false), 1.f), 1000.0, 48000.0, 24000) / 0.1);
	double sharpHigh = db(sizeAt(play(quiet, knobFor(1000.0, true), 1.f), 1000.0, 48000.0, 24000) / 0.1);
	double halfway = db(sizeAt(play(quiet, knobFor(1000.0, false), 0.5f), 1000.0, 48000.0, 24000) / 0.1);
	check(std::fabs(flat + 3.0) < 0.3 && std::fabs(sharp - 21.6) < 0.5 && std::fabs(sharpHigh - 21.6) < 0.5 && halfway > 5.0 && halfway < 15.0,
		f("RESONANCE lifts the corner: %.1f dB flat, %.1f dB half way, %.1f dB at full (and %.1f dB for the high-pass)", flat, halfway, sharp, sharpHigh));

	// turned while a low note sounds, nothing jumps
	{
		std::shared_ptr<Sample> low = made(sine(60.0, 4.0));
		Rig rig;
		rig.engine.setSample(low);
		rig.c.resonance = 0.5f;
		float was = 0.f, jump = 0.f, top = 0.f;
		bool sound = true;
		for (int i = 0; i < 48000 * 4; i++) {
			rig.c.filter = -1.f + 2.f * (float) ((i * 3) % (48000 * 4)) / (48000.f * 4.f); // three times across
			float out = rig.step(i == 0);
			sound = sound && std::isfinite(out);
			if (i > 0)
				jump = std::max(jump, std::fabs(out - was));
			top = std::max(top, std::fabs(out));
			was = out;
		}
		check(sound && top <= CEILING && jump < 0.6f, f("swept across and back under a 60 Hz note: the largest step is %.3f V (the note's own is 0.02; the sweep jumps from one end to the other twice)", jump));

		// and thrown from one end to the other, it stays sound
		Rig thrown;
		thrown.engine.setSample(made(noise(2.0, 9)));
		thrown.c.resonance = 1.f;
		sound = true;
		top = 0.f;
		for (int i = 0; i < 96000; i++) {
			thrown.c.filter = (i / 37) % 2 ? 1.f : -1.f;
			float out = thrown.step(i == 0);
			sound = sound && std::isfinite(out);
			top = std::max(top, std::fabs(out));
		}
		check(sound && top <= CEILING, f("thrown from end to end 1300 times a second at full RESONANCE: sound, and inside the ceiling (%.1f V)", top));
	}

	// it comes after everything: the grains, and the machine's steps, go through it
	{
		Rig rig, open;
		for (Rig* g : {&rig, &open}) {
			g->engine.setSample(made(noise(1.0, 31)));
			g->c.mode = LOOP;
			g->c.mix = 0.5f;
			g->c.quality = 0.3f;
		}
		rig.c.filter = knobFor(500.0, false);
		std::vector<float> dull = rig.run(48000), bright = open.run(48000);
		check(brightness(dull, 4800, 48000) < 0.25 * brightness(bright, 4800, 48000), f("the player, the grains and the machine's steps all go through it (%.3f against %.3f)", brightness(dull, 4800, 48000), brightness(bright, 4800, 48000)));
	}
}

TEST(cost) {
	std::vector<float> l = noise(4.0, 1), r = noise(4.0, 2);
	std::shared_ptr<Sample> stereo = made(l, 48000.f, &r);
	static const char* names[5] = {"the player alone", "32 grains at once, at the sample's own pitch", "32 grains at once, two octaves up", "32 grains and the player, worn", "32 grains from the machine, half way down, and filtered"};
	for (int kind = 0; kind < 5; kind++) {
		Rig rig;
		rig.engine.setSample(stereo);
		rig.c.mode = LOOP;
		if (kind >= 1) {
			rig.c.mix = kind == 3 ? 0.5f : 1.f;
			rig.c.rate = 1.f;  // 200 a second
			rig.c.size = 0.56f; // 143 ms: 29 at once
			rig.c.scatter = 1.f;
			rig.c.travel = 0.37f; // so they do not land on whole frames
		}
		if (kind == 2)
			rig.c.voct = 2.f;
		if (kind == 4) {
			rig.c.quality = 0.5f;
			rig.c.filter = -0.5f;
			rig.c.resonance = 0.5f;
		}
		if (kind == 3) {
			std::vector<float> half(PARTS, 0.5f);
			rig.engine.setWear(half.data());
			rig.c.wear = 0.01f;
		}
		rig.step(true);
		for (int i = 0; i < 48000; i++)
			rig.step();
		float where[MAX_GRAINS];
		int sounding = rig.engine.grains(where, MAX_GRAINS);
		auto t0 = std::chrono::steady_clock::now();
		float sum = 0.f;
		const int seconds = 10;
		for (int i = 0; i < 48000 * seconds; i++) {
			rig.step();
			sum += rig.frame.out[0];
		}
		double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		std::printf("  stereo, %s: %.1f%% of one core (%d grains, %g)\n", names[kind], 100.0 * took / seconds, sounding, sum);
		check(took < seconds * 0.25 && (kind == 0 || sounding >= 24), "it costs well under a quarter of a core");
	}
}

int main() {
	RUN(laws);
	RUN(exact);
	RUN(pitch_and_rate);
	RUN(clean);
	RUN(stretch_and_modes);
	RUN(hits);
	RUN(grains);
	RUN(pattern);
	RUN(wear);
	RUN(quality);
	RUN(filter);
	RUN(files);
	RUN(repeatable);
	RUN(survives_anything);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
