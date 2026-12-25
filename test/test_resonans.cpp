// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for the Resonans engine. The point of the module is that it plays in
// tune, so the pitch of the ring is measured here, not assumed.
#include "../src/resonator/Resonans.hpp"
#include "check.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace resonans;

static const double PI = 3.14159265358979323846;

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

// How far, in cents, a recording is from the pitch expected. Two stretches of
// it are compared against a steady wave at the expected pitch; how far the
// ring has slipped against that wave between the two says how far off it is.
static double centsOff(const std::vector<float>& x, int from, double hz, double sampleRate, int periods) {
	int length = (int) (periods * sampleRate / hz);
	double w = 2.0 * PI * hz / sampleRate;
	double re[2] = {0, 0}, im[2] = {0, 0};
	for (int part = 0; part < 2; part++) {
		int start = from + part * length;
		for (int i = 0; i < length; i++) {
			double window = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / length);
			double v = x[start + i] * window;
			re[part] += v * std::cos(w * (start + i));
			im[part] -= v * std::sin(w * (start + i));
		}
	}
	double turned = std::atan2(im[1] * re[0] - re[1] * im[0], re[1] * re[0] + im[1] * im[0]);
	double ratio = 1.0 + turned / (w * length);
	return 1200.0 * std::log2(ratio);
}

// How much of a recording is at one pitch: the height of that wave in it.
static double heightAt(const std::vector<float>& x, int from, double hz, double sampleRate, int periods) {
	int length = (int) (periods * sampleRate / hz);
	double w = 2.0 * PI * hz / sampleRate;
	double re = 0.0, im = 0.0, total = 0.0;
	for (int i = 0; i < length; i++) {
		double window = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / length);
		re += x[from + i] * window * std::cos(w * (from + i));
		im += x[from + i] * window * std::sin(w * (from + i));
		total += window;
	}
	return 2.0 * std::sqrt(re * re + im * im) / total;
}

static std::vector<float> ring(Resonator& r, const Tone& tone, int samples, float strength = 1.f, float shape = 0.5f) {
	std::vector<float> out(samples);
	r.strike(strength, shape);
	for (int i = 0; i < samples; i++)
		out[i] = r.process(0.f, tone);
	return out;
}

static float peak(const std::vector<float>& x, int from, int to) {
	float most = 0.f;
	for (int i = from; i < to && i < (int) x.size(); i++)
		most = std::max(most, std::fabs(x[i]));
	return most;
}

static const char* NOTE_NAMES[9] = {"C0", "C1", "C2", "C3", "C4", "C5", "C6", "C7", "C8"};

// ---------------------------------------------------------------- mappings

TEST(mappings) {
	CHECK_NEAR(pitchHz(0.f), 261.6256, 0.001);
	CHECK_NEAR(pitchHz(-1.f), 130.8128, 0.001);
	CHECK_NEAR(pitchHz(-4.f), 16.3516, 0.001);
	CHECK_NEAR(pitchHz(4.f), 4186.01, 0.01);
	// Beyond the ends it stays at the end.
	CHECK_EQ(pitchHz(-6.f), pitchHz(-4.f));
	CHECK_EQ(pitchHz(6.f), pitchHz(4.f));

	CHECK_NEAR(decaySeconds(0.f), 0.05, 1e-6);
	CHECK_NEAR(decaySeconds(1.f), 30.0, 1e-3);
	CHECK(!decayForever(0.99f));
	CHECK(decayForever(1.f));
	CHECK_EQ(keptPerTrip(1.f, 100.f), 1.f);
	CHECK(keptPerTrip(0.5f, 100.f) < 1.f);
	// The same time for a low note and a high one: 60 dB down after it.
	for (float hz : {30.f, 300.f, 3000.f}) {
		float kept = keptPerTrip(0.5f, hz);
		double after = std::pow((double) kept, (double) hz * decaySeconds(0.5f));
		CHECK_NEAR(20.0 * std::log10(after), -60.0, 0.05);
	}

	CHECK_NEAR(dampSpan(0.f), 64.0, 1e-4);
	CHECK_NEAR(dampSpan(1.f), 2.0, 1e-4);
	CHECK_NEAR(detuneCents(1.f), 50.0, 1e-6);
	CHECK_EQ(detuneCents(0.f), 0.f);

	CHECK(std::string(chordName(0)) == "Unison");
	CHECK(std::string(chordName(2)) == "Fifths");
	CHECK(std::string(chordName(NUM_CHORDS - 1)) == "Cluster");
	CHECK(std::string(chordName(NUM_CHORDS)) == "");
	CHECK_EQ(chordSteps(2, 0), 0);
	CHECK_EQ(chordSteps(2, 1), 7);
	CHECK_EQ(chordSteps(2, 2), 12);
	CHECK_EQ(chordSteps(4, 1), 4);
	CHECK_EQ(chordSteps(4, 2), 7);
	CHECK_EQ(chordSteps(1, 2), -12);
	for (int c = 0; c < NUM_CHORDS; c++)
		CHECK(std::string(chordName(c)).size() > 0);
}

TEST(shapes) {
	// At nothing, DRIVE is exactly out of the way.
	for (float x : {-3.f, -0.4f, 0.f, 0.001f, 0.7f, 2.f})
		CHECK_EQ(overdrive(x, 0.f), x);
	// It never makes anything bigger, and never steepens: a ring cannot grow.
	for (float drive : {0.05f, 0.125f, 0.5f, 1.f}) {
		bool smaller = true, gentle = true;
		float before = overdrive(-4.f, drive);
		for (float x = -4.f + 0.01f; x <= 4.f; x += 0.01f) {
			float y = overdrive(x, drive);
			if (std::fabs(y) > std::fabs(x) + 1e-6f)
				smaller = false;
			if (y - before > 0.01f + 1e-5f || y < before)
				gentle = false;
			before = y;
		}
		check(smaller, "drive never enlarges");
		check(gentle, "drive never steepens or turns back");
	}
	// Lopsided
	CHECK(std::fabs(overdrive(2.f, 1.f)) < std::fabs(overdrive(-2.f, 1.f)));
	CHECK_EQ(driveGain(0.f), 1.f);
	CHECK_NEAR(driveGain(1.f), 16.0, 1e-5);

	// The ceiling leaves what is under the knee alone, and nothing passes it.
	CHECK_EQ(ceiling(0.5f, 0.8f, 1.2f), 0.5f);
	CHECK_EQ(ceiling(-0.8f, 0.8f, 1.2f), -0.8f);
	CHECK(ceiling(1.f, 0.8f, 1.2f) < 1.f);
	CHECK(ceiling(1000.f, 0.8f, 1.2f) <= 1.2f);
	CHECK(ceiling(-1000.f, 0.8f, 1.2f) >= -1.2f);
	CHECK(ceiling(1.5f, 0.8f, 1.2f) > ceiling(1.f, 0.8f, 1.2f));

	float l, r;
	panGains(0.f, l, r);
	CHECK_EQ(l, 1.f);
	CHECK_EQ(r, 1.f);
	for (float position : {-0.7f, -0.2f, 0.4f, 0.9f}) {
		panGains(position, l, r);
		CHECK_NEAR(l * l + r * r, 2.0, 1e-5);
		CHECK((position < 0.f) == (l > r));
	}
	panGains(-1.f, l, r);
	CHECK_NEAR(l, 1.41421, 1e-4);
	CHECK_NEAR(r, 0.0, 1e-5);
	panGains(1.f, l, r);
	CHECK_NEAR(l, 0.0, 1e-5);
	CHECK_NEAR(r, 1.41421, 1e-4);

	CHECK_EQ(rustSteps(0.f), 0);
	CHECK_EQ(rustSteps(1.f), 3);
	CHECK(rustSteps(0.01f) > 55 && rustSteps(0.01f) <= 64);
	for (float rust = 0.05f; rust < 1.f; rust += 0.05f)
		CHECK(rustSteps(rust) <= rustSteps(rust - 0.05f) || rust < 0.06f);
	CHECK_NEAR(rustBits(0.f), 14.0, 1e-5);
	CHECK_NEAR(rustBits(1.f), 6.0, 1e-5);
}

// ---------------------------------------------------------------- pitch

// The promise: within 3 cents from C1 to C7, within 10 above, at any DAMP,
// at 44.1, 48 and 96 kHz, with DRIVE and RUST at nothing.
TEST(pitch_tracks) {
	double worst = 0.0, worstTop = 0.0;
	for (float sampleRate : {44100.f, 48000.f, 96000.f}) {
		for (float damp : {0.f, 0.4f, 1.f}) {
			for (float decay : {0.62f, 1.f}) {
				for (int octave = 0; octave <= 8; octave++) {
					Resonator r;
					r.setSampleRate(sampleRate);
					Tone tone;
					tone.pitch = (float) (octave - 4);
					tone.damp = damp;
					tone.decay = decay;
					double hz = 16.3516 * std::pow(2.0, octave);
					int periods = 20;
					int settle = (int) (8 * sampleRate / hz) + 64;
					int length = (int) (periods * sampleRate / hz);
					std::vector<float> x = ring(r, tone, settle + 2 * length + 8, 1.f, 1.f);
					double cents = centsOff(x, settle, hz, sampleRate, periods);
					double limit = octave <= 7 ? 3.0 : 10.0;
					if (octave <= 7)
						worst = std::max(worst, std::fabs(cents));
					else
						worstTop = std::max(worstTop, std::fabs(cents));
					check(peak(x, settle, (int) x.size()) > 1e-4f,
						std::string("still ringing where it is measured, ") + NOTE_NAMES[octave]);
					char what[160];
					std::snprintf(what, sizeof(what), "%s at %.0f Hz, damp %.1f, decay %.2f: %.3f cents off", NOTE_NAMES[octave],
						sampleRate, damp, decay, cents);
					check(std::fabs(cents) <= limit, what);
				}
			}
		}
	}
	std::printf("  pitch: worst %.4f cents to C7, %.4f cents at C8\n", worst, worstTop);
}

// Between the octaves too, where the delay falls between samples.
TEST(pitch_between) {
	double worst = 0.0;
	for (float sampleRate : {44100.f, 48000.f}) {
		for (int step = 0; step < 40; step++) {
			float pitch = -3.f + 6.f * (float) step / 39.f + 0.0137f;
			Resonator r;
			r.setSampleRate(sampleRate);
			Tone tone;
			tone.pitch = pitch;
			tone.decay = 0.8f;
			tone.damp = 0.2f;
			double hz = 261.6256 * std::pow(2.0, (double) pitch);
			int periods = 20;
			int settle = (int) (8 * sampleRate / hz) + 64;
			int length = (int) (periods * sampleRate / hz);
			std::vector<float> x = ring(r, tone, settle + 2 * length + 8, 1.f, 1.f);
			double cents = centsOff(x, settle, hz, sampleRate, periods);
			worst = std::max(worst, std::fabs(cents));
			char what[120];
			std::snprintf(what, sizeof(what), "pitch %.3f V at %.0f Hz: %.3f cents off", pitch, sampleRate, cents);
			check(std::fabs(cents) <= 3.0, what);
		}
	}
	std::printf("  between the octaves: worst %.4f cents\n", worst);
}

// The harmonics above the note are in tune with it too: it is the whole
// sound that has to sit at the pitch, not only its lowest part. (They run a
// little sharp the higher they are, as a stiff string's do.)
TEST(harmonics_in_tune) {
	double worst = 0.0;
	for (float sampleRate : {44100.f, 48000.f}) {
		for (float damp : {0.f, 0.4f}) {
			for (float pitch : {-2.f, -1.f, 0.f, 1.f}) {
				Resonator r;
				r.setSampleRate(sampleRate);
				Tone tone;
				tone.pitch = pitch;
				tone.damp = damp;
				tone.decay = 1.f;
				double hz = pitchHz(pitch);
				int settle = (int) (8 * sampleRate / hz) + 64;
				int length = (int) (20 * sampleRate / hz);
				std::vector<float> x = ring(r, tone, settle + 2 * length + 8, 1.f, 0.5f);
				for (int harmonic = 2; harmonic <= 5; harmonic++) {
					double cents = centsOff(x, settle, hz * harmonic, sampleRate, 20 * harmonic);
					worst = std::max(worst, std::fabs(cents));
					char what[140];
					std::snprintf(what, sizeof(what), "harmonic %d at pitch %.0f, damp %.1f, %.0f Hz: %.3f cents off", harmonic,
						pitch, damp, sampleRate, cents);
					check(std::fabs(cents) < 2.0, what);
					check(heightAt(x, settle, hz * harmonic, sampleRate, 20 * harmonic) > 1e-3, std::string("present: ") + what);
				}
			}
		}
	}
	std::printf("  harmonics 2 to 5: worst %.4f cents from the note's own multiples\n", worst);
}

// Nothing rings under the note: a tone well below it comes out far smaller
// than one at it.
TEST(nothing_under_the_note) {
	float sampleRate = 48000.f;
	double out[4];
	int at = 0;
	for (double ratio : {1.0, 0.5, 0.19, 0.05}) {
		Resonator r;
		r.setSampleRate(sampleRate);
		Tone tone;
		tone.pitch = 0.f;
		tone.decay = 0.7f;
		tone.damp = 0.f;
		double hz = 261.6256 * ratio;
		float most = 0.f;
		for (int i = 0; i < 96000; i++) {
			float y = r.process(0.02f * (float) std::sin(2.0 * PI * hz * i / sampleRate), tone);
			if (i > 72000)
				most = std::max(most, std::fabs(y));
		}
		out[at++] = most;
	}
	CHECK(out[0] > 0.05);
	CHECK(out[1] < out[0] * 0.05);
	CHECK(out[2] < out[0] * 0.05);
	CHECK(out[3] < out[0] * 0.05);
}

// The measuring itself: it must be able to tell a note that is off.
TEST(measure_is_honest) {
	double sampleRate = 48000.0;
	for (double off : {-8.0, -2.0, 0.0, 2.0, 8.0}) {
		double hz = 440.0;
		double actual = hz * std::pow(2.0, off / 1200.0);
		std::vector<float> x(48000);
		for (int i = 0; i < (int) x.size(); i++)
			x[i] = (float) (std::sin(2.0 * PI * actual * i / sampleRate) + 0.3 * std::sin(2.0 * PI * 2.0 * actual * i / sampleRate));
		CHECK_NEAR(centsOff(x, 1000, hz, sampleRate, 20), off, 0.05);
	}
}

// A new pitch is glided to, and then held as exactly as a fresh one.
TEST(pitch_glides) {
	float sampleRate = 48000.f;
	Resonator r;
	r.setSampleRate(sampleRate);
	Tone tone;
	tone.pitch = -1.f;
	tone.decay = 1.f;
	tone.damp = 0.3f;
	std::vector<float> first = ring(r, tone, 24000, 1.f, 0.2f);
	tone.pitch = -0.4167f; // up a fifth
	std::vector<float> x(48000);
	float jump = 0.f, last = first.back();
	for (int i = 0; i < (int) x.size(); i++) {
		x[i] = r.process(0.f, tone);
		jump = std::max(jump, std::fabs(x[i] - last));
		last = x[i];
	}
	CHECK_NEAR(r.pitchNow, -0.4167, 1e-5);
	double hz = 261.6256 * std::pow(2.0, -0.4167);
	CHECK(std::fabs(centsOff(x, 4000, hz, sampleRate, 20)) < 3.0);
	// No click: no step bigger than the ring's own steepest slope would give.
	CHECK(jump < 0.35f);
	CHECK(peak(x, 40000, 48000) > 0.05f);
}

// ---------------------------------------------------------------- decay

TEST(decay_is_a_time) {
	float sampleRate = 48000.f;
	// Low and high notes ring for the same length.
	for (float decay : {0.4f, 0.6f}) {
		double seconds = decaySeconds(decay);
		for (float pitch : {-2.f, 0.f, 2.f}) {
			for (float damp : {0.f, 0.5f, 1.f}) {
				Resonator r;
				r.setSampleRate(sampleRate);
				Tone tone;
				tone.pitch = pitch;
				tone.decay = decay;
				tone.damp = damp;
				int samples = (int) (seconds * sampleRate * 0.95);
				std::vector<float> x = ring(r, tone, samples, 1.f, 0.f);
				// Measure the fall of the note itself between a quarter and
				// three quarters of the way.
				double hz = pitchHz(pitch);
				int periods = 6, span = (int) (periods * sampleRate / hz);
				int a = samples / 4, b = 3 * samples / 4 - span;
				double early = heightAt(x, a, hz, sampleRate, periods), late = heightAt(x, b, hz, sampleRate, periods);
				double fell = 20.0 * std::log10(early / late);
				double expected = 60.0 * (double) (b - a) / (seconds * sampleRate);
				char what[160];
				std::snprintf(what, sizeof(what), "decay %.1f at pitch %.0f, damp %.1f: fell %.2f dB, expected %.2f", decay, pitch,
					damp, fell, expected);
				check(std::fabs(fell - expected) < 0.06 * expected + 0.5, what);
			}
		}
	}
}

// At full, and under HOLD, the ring is kept: it neither dies nor grows.
TEST(kept_for_ever) {
	float sampleRate = 44100.f;
	for (int way = 0; way < 2; way++) {
		for (float pitch : {-3.f, -1.f, 1.3f, 3.6f}) {
			for (float damp : {0.f, 0.5f, 1.f}) {
				Resonator r;
				r.setSampleRate(sampleRate);
				Tone tone;
				tone.pitch = pitch;
				tone.damp = damp;
				tone.decay = way == 0 ? 1.f : 0.5f;
				double hz = pitchHz(pitch);
				std::vector<float> start = ring(r, tone, (int) (4 * sampleRate / hz), 1.f, 0.f);
				tone.hold = way == 1;
				// The height of the note itself, now and a minute on. (The
				// harmonics above it are meant to die away, sooner or later.)
				int periods = 12, span = (int) (periods * sampleRate / hz) + 2;
				std::vector<float> x(span);
				for (int i = 0; i < (int) (1.f * sampleRate); i++)
					r.process(0.f, tone);
				for (int i = 0; i < span; i++)
					x[i] = r.process(0.f, tone);
				double before = heightAt(x, 0, hz, sampleRate, periods);
				for (int i = 0; i < (int) (60.f * sampleRate); i++)
					r.process(0.f, tone);
				for (int i = 0; i < span; i++)
					x[i] = r.process(0.f, tone);
				double after = heightAt(x, 0, hz, sampleRate, periods);
				char what[160];
				std::snprintf(what, sizeof(what), "%s at pitch %.1f, damp %.1f: %.5f then %.5f a minute on",
					way == 0 ? "full decay" : "hold", pitch, damp, before, after);
				check(before > 0.02, std::string("something to keep: ") + what);
				// The loop's gain is set a hair under one, so that it can
				// only err towards dying: at the very top a held note loses
				// a few parts in a hundred a minute, lower down far less.
				check(after <= before * 1.0005, std::string("did not grow: ") + what);
				check(after >= before * 0.96, std::string("did not die: ") + what);
			}
		}
	}
}

// Nothing grows by itself, whatever is in the loop.
TEST(never_grows) {
	float sampleRate = 48000.f;
	Rng rng;
	for (float pitch : {-4.f, -2.f, 0.f, 2.5f, 4.f}) {
		for (float damp : {0.f, 1.f}) {
			for (float drive : {0.f, 0.3f, 1.f}) {
				for (float rust : {0.f, 0.2f, 0.6f, 1.f}) {
					Resonator r;
					r.setSampleRate(sampleRate);
					Tone tone;
					tone.pitch = pitch;
					tone.damp = damp;
					tone.drive = drive;
					tone.rust = rust;
					tone.decay = 1.f;
					// A second of loud noise in, then left alone.
					float most = 0.f;
					for (int i = 0; i < 48000; i++)
						most = std::max(most, std::fabs(r.process(2.f * rng.bipolar(), tone)));
					float early = 0.f, late = 0.f;
					bool numbers = true;
					for (int i = 0; i < 48000 * 6; i++) {
						float y = r.process(0.f, tone);
						if (!(y == y) || std::fabs(y) > CEILING + 0.05f)
							numbers = false;
						if (i < 48000)
							early = std::max(early, std::fabs(y));
						if (i >= 48000 * 5)
							late = std::max(late, std::fabs(y));
					}
					char what[160];
					std::snprintf(what, sizeof(what), "pitch %.1f damp %.0f drive %.1f rust %.1f: %.4f then %.4f", pitch, damp, drive,
						rust, early, late);
					check(numbers && most <= CEILING + 0.05f, std::string("under the ceiling: ") + what);
					check(late <= early * 1.02f + 1e-4f, std::string("not growing: ") + what);
				}
			}
		}
	}
}

// Silence in, silence out: and once a ring has died, exactly nothing.
TEST(silence) {
	float sampleRate = 48000.f;
	Resonator r;
	r.setSampleRate(sampleRate);
	Tone tone;
	tone.decay = 0.3f;
	bool quiet = true;
	for (int i = 0; i < 10000; i++)
		if (r.process(0.f, tone) != 0.f)
			quiet = false;
	check(quiet, "nothing in, nothing out");
	CHECK(r.asleep());

	std::vector<float> x = ring(r, tone, (int) (sampleRate * 3.f), 1.f, 0.8f);
	CHECK(peak(x, 0, 4800) > 0.3f);
	CHECK(!(peak(x, 0, 4800) > CEILING));
	CHECK(r.asleep());
	bool nothing = true;
	for (int i = (int) (sampleRate * 2.5f); i < (int) x.size(); i++)
		if (x[i] != 0.f)
			nothing = false;
	check(nothing, "exactly nothing once the ring has died");
	CHECK_EQ(r.level, 0.f);

	// And it wakes again.
	x = ring(r, tone, 4800, 1.f, 0.5f);
	CHECK(peak(x, 0, 4800) > 0.3f);
}

// ---------------------------------------------------------------- strike

TEST(strike) {
	float sampleRate = 48000.f;
	Tone tone;
	tone.pitch = -1.f;
	tone.decay = 0.62f;
	// Harder is louder, in proportion.
	float full, half;
	{
		Resonator r;
		r.setSampleRate(sampleRate);
		full = peak(ring(r, tone, 9600, 1.f, 0.5f), 0, 9600);
	}
	{
		Resonator r;
		r.setSampleRate(sampleRate);
		half = peak(ring(r, tone, 9600, 0.5f, 0.5f), 0, 9600);
	}
	CHECK(full > 0.5f && full <= 1.05f);
	CHECK(half < full);

	// Harder is louder, in proportion, and brighter too. The note itself is
	// as loud as the strength says; what lies above it falls further the
	// softer the strike. C3, a click.
	{
		const double hz = 261.6256 / 2.0;
		double note[3], upper[3], top[3];
		int k = 0;
		for (float strength : {1.f, 0.5f, 0.25f}) {
			Resonator r;
			r.setSampleRate(sampleRate);
			std::vector<float> x = ring(r, tone, 14400, strength, 0.5f);
			note[k] = heightAt(x, 2400, hz, sampleRate, 20);
			upper[k] = heightAt(x, 2400, 4.0 * hz, sampleRate, 80);
			top[k] = heightAt(x, 2400, 8.0 * hz, sampleRate, 160);
			k++;
		}
		check(std::fabs(note[1] / note[0] - 0.5) < 0.02 && std::fabs(note[2] / note[0] - 0.25) < 0.01,
			f("the note itself is as loud as the strike is hard: %.3f at half and %.3f at a quarter", note[1] / note[0], note[2] / note[0]));
		check(upper[1] / upper[0] < 0.46 && upper[1] / upper[0] > 0.3 && top[1] / top[0] < 0.25 && top[1] / top[0] > 0.1,
			f("at half strength the fourth harmonic is %.2f of what it was and the eighth %.2f: duller, not only quieter", upper[1] / upper[0], top[1] / top[0]));
		check(top[2] / top[0] < 0.5 * top[1] / top[0] && upper[2] / upper[0] < 0.21,
			f("and at a quarter duller still (the fourth %.3f, the eighth %.3f)", upper[2] / upper[0], top[2] / top[0]));
	}
	// A full strike is what it always was, and more than full is no brighter.
	{
		Resonator a, b;
		a.setSampleRate(sampleRate);
		b.setSampleRate(sampleRate);
		std::vector<float> x = ring(a, tone, 4800, 1.f, 0.5f), y = ring(b, tone, 4800, 2.f, 0.5f);
		// (up to where the loudest of it meets the ceiling)
		bool twice = true;
		for (int i = 0; i < 30; i++)
			twice = twice && std::fabs(y[i] - 2.f * x[i]) < 1e-5f;
		check(twice, "a strike harder than full is the full one, louder");
	}
	// A thump cannot be duller: it is as wide as a pulse gets.
	{
		Resonator a, b;
		a.setSampleRate(sampleRate);
		b.setSampleRate(sampleRate);
		std::vector<float> x = ring(a, tone, 4800, 1.f, 0.f), y = ring(b, tone, 4800, 0.5f, 0.f);
		float apart = 0.f;
		for (int i = 0; i < 4800; i++)
			apart = std::max(apart, std::fabs(y[i] - 0.5f * x[i]));
		check(apart < 1e-5f, f("a soft thump is a thump, quieter (%.6f apart)", apart));
	}
	// A pluck's noise loses its top too.
	{
		double rough[2];
		int k = 0;
		for (float strength : {1.f, 0.3f}) {
			Resonator r;
			r.setSampleRate(sampleRate);
			std::vector<float> x = ring(r, tone, 2400, strength, 1.f);
			double moving = 0.0, size = 0.0;
			for (int i = 1; i < 2400; i++) {
				moving += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
				size += x[i] * x[i];
			}
			rough[k++] = moving / size;
		}
		check(rough[1] < 0.6 * rough[0], f("a soft pluck is smoother than a hard one (%.4f against %.4f)", rough[1], rough[0]));
	}
	// High up, where a click is a sample or two, nothing goes wrong.
	{
		Tone high;
		high.pitch = 4.f;
		high.decay = 0.62f;
		bool fine = true;
		float last = 0.f;
		for (float strength : {0.05f, 0.3f, 0.7f, 1.f}) {
			Resonator r;
			r.setSampleRate(sampleRate);
			std::vector<float> x = ring(r, high, 2400, strength, 0.5f);
			float most = peak(x, 0, 2400);
			for (float v : x)
				fine = fine && std::isfinite(v);
			fine = fine && most > last;
			last = most;
		}
		check(fine, "at C8 a harder strike is still a louder one, and every sample a number");
	}

	// Every shape sounds, near the same height, and a thump is duller than a
	// click: less of it is fast-moving.
	float rough[3];
	int at = 0;
	for (float shape : {0.f, 0.5f, 1.f}) {
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> x = ring(r, tone, 9600, 1.f, shape);
		float most = peak(x, 0, 9600);
		char what[80];
		std::snprintf(what, sizeof(what), "shape %.1f peaks at %.3f", shape, most);
		check(most > 0.4f && most <= 1.05f, what);
		double moving = 0.0, size = 0.0;
		for (int i = 1; i < 9600; i++) {
			moving += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
			size += x[i] * x[i];
		}
		rough[at++] = (float) (moving / size);
	}
	CHECK(rough[0] < rough[1]);
	CHECK(rough[1] < rough[2]);

	// No strike, no sound.
	Resonator r;
	r.setSampleRate(sampleRate);
	r.strike(0.f, 0.5f);
	float most = 0.f;
	for (int i = 0; i < 4800; i++)
		most = std::max(most, std::fabs(r.process(0.f, tone)));
	CHECK_EQ(most, 0.f);
}

// ---------------------------------------------------------------- loop colours

TEST(damp_dulls) {
	float sampleRate = 48000.f;
	float rough[3];
	int at = 0;
	for (float damp : {0.f, 0.5f, 1.f}) {
		Resonator r;
		r.setSampleRate(sampleRate);
		Tone tone;
		tone.pitch = -1.f;
		tone.decay = 0.7f;
		tone.damp = damp;
		std::vector<float> x = ring(r, tone, 24000, 1.f, 1.f);
		double moving = 0.0, size = 0.0;
		for (int i = 12001; i < 24000; i++) {
			moving += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
			size += x[i] * x[i];
		}
		rough[at++] = (float) (moving / size);
	}
	CHECK(rough[0] > rough[1] * 1.5f);
	CHECK(rough[1] > rough[2] * 1.5f);
}

TEST(drive_and_rust) {
	float sampleRate = 48000.f;
	Tone clean;
	clean.pitch = -1.f;
	clean.decay = 0.7f;

	// At nothing they change nothing at all: the same samples as a resonator
	// that has never heard of them.
	{
		Resonator a, b;
		a.setSampleRate(sampleRate);
		b.setSampleRate(sampleRate);
		Tone zero = clean;
		zero.drive = 0.f;
		zero.rust = 0.f;
		std::vector<float> x = ring(a, clean, 9600), y = ring(b, zero, 9600);
		bool same = true;
		for (int i = 0; i < 9600; i++)
			if (x[i] != y[i])
				same = false;
		check(same, "drive and rust at nothing leave every sample alone");
	}

	// DRIVE holds a strike up for longer, and adds to it.
	Tone driven = clean;
	driven.drive = 0.8f;
	Resonator a, b;
	a.setSampleRate(sampleRate);
	b.setSampleRate(sampleRate);
	std::vector<float> x = ring(a, clean, 48000), y = ring(b, driven, 48000);
	double cleanSize = 0.0, drivenSize = 0.0;
	for (int i = 0; i < 48000; i++) {
		cleanSize += x[i] * x[i];
		drivenSize += y[i] * y[i];
	}
	std::printf("  drive 0.8: %.1f times the energy of a clean strike over a second, peak %.2f against %.2f\n",
		drivenSize / cleanSize, peak(y, 0, 48000), peak(x, 0, 48000));
	CHECK(drivenSize > cleanSize * 1.5);
	CHECK(peak(y, 0, 48000) <= CEILING);

	// What the shape takes is given back, so a driven ring falls at the rate
	// DECAY sets, low and high, and a held one is still there a minute on and
	// no larger.
	for (float pitch : {-2.f, 0.f, 2.f}) {
		for (float drive : {0.3f, 0.7f, 1.f}) {
			Tone t;
			t.pitch = pitch;
			t.decay = 0.6f;
			t.damp = 0.5f;
			t.drive = drive;
			Resonator r;
			r.setSampleRate(sampleRate);
			std::vector<float> v = ring(r, t, 96000);
			double early = 0.0, late = 0.0;
			for (int i = 0; i < 9600; i++) {
				early += v[28800 + i] * v[28800 + i];
				late += v[76800 + i] * v[76800 + i];
			}
			double fell = 10.0 * std::log10(early / late), want = 60.0 / decaySeconds(0.6f);
			check(fell > 0.75 * want && fell < 1.35 * want,
				"drive " + std::to_string(drive) + " at pitch " + std::to_string(pitch) + ": fell " + std::to_string(fell) + " dB in a second, for " + std::to_string(want));

			Tone h = t;
			h.hold = true;
			Resonator k;
			k.setSampleRate(sampleRate);
			k.strike(1.f, 0.5f);
			Tone open = t;
			for (int i = 0; i < 2400; i++)
				k.process(0.f, open);
			float first = 0.f, last = 0.f;
			for (int i = 0; i < 48000 * 60; i++) {
				float out = std::fabs(k.process(0.f, h));
				if (i >= 24000 && i < 48000)
					first = std::max(first, out);
				if (i >= 48000 * 59)
					last = std::max(last, out);
			}
			check(last > 0.6f * first && last < 1.25f * first && last <= CEILING,
				"drive " + std::to_string(drive) + " at pitch " + std::to_string(pitch) + ", held: " + std::to_string(last) + " a minute on, from " + std::to_string(first));
		}
	}

	// RUST steps the sound: at full, three steps to a period and six bits.
	Tone rusted = clean;
	rusted.rust = 1.f;
	Resonator c;
	c.setSampleRate(sampleRate);
	std::vector<float> z = ring(c, rusted, 9600, 1.f, 0.f);
	CHECK(peak(z, 0, 9600) > 0.1f);
	bool onGrid = true;
	int changes = 0;
	for (int i = 1; i < 9600; i++) {
		float steps = z[i] * 32.f;
		if (std::fabs(steps - std::floor(steps + 0.5f)) > 1e-4f)
			onGrid = false;
		if (z[i] != z[i - 1])
			changes++;
	}
	check(onGrid, "full rust is on a grid of six bits");
	// 9600 samples is a little over 26 periods of C3: three changes in each.
	CHECK(changes <= 3 * 27);
	CHECK(changes >= 20);

	// A struck click is not lost between the steps, however few there are.
	for (float rust : {0.3f, 0.7f, 1.f}) {
		for (int wait = 0; wait < 5; wait++) {
			Resonator e;
			e.setSampleRate(sampleRate);
			Tone t = clean;
			t.rust = rust;
			for (int i = 0; i < 37 * wait; i++)
				e.process(0.f, t);
			e.strike(0.f, 0.5f);
			e.process(1e-3f, t); // awake, and its steps running
			for (int i = 0; i < 100 + 61 * wait; i++)
				e.process(0.f, t);
			float most = peak(ring(e, t, 4800, 1.f, 0.5f), 0, 4800);
			char what[80];
			std::snprintf(what, sizeof(what), "a click at rust %.1f, wait %d, peaks at %.3f", rust, wait, most);
			check(most > 0.05f, what);
		}
	}

	// The steps are tied to the pitch, so the note stays where it is. (A dull
	// strike is used: with a bright one, harmonics that are a cent or two
	// sharp, as a stiff string's are, fold down beside the note and beat
	// with it. That is RUST's shimmer, not the note being out.)
	double worst = 0.0;
	for (float rust : {0.1f, 0.35f, 0.6f, 0.85f, 1.f}) {
		for (float pitch : {-2.f, -1.f, 0.f, 1.f, 2.f}) {
			Tone t = clean;
			t.rust = rust;
			t.pitch = pitch;
			t.decay = 1.f;
			t.damp = 0.8f;
			Resonator d;
			d.setSampleRate(sampleRate);
			double hz = pitchHz(pitch);
			int settle = (int) (8 * sampleRate / hz) + 64, length = (int) (20 * sampleRate / hz);
			std::vector<float> w = ring(d, t, settle + 2 * length + 8, 1.f, 0.f);
			double cents = centsOff(w, settle, hz, sampleRate, 20);
			worst = std::max(worst, std::fabs(cents));
			char what[100];
			std::snprintf(what, sizeof(what), "rust %.2f at pitch %.0f: %.3f cents off", rust, pitch, cents);
			check(std::fabs(cents) < 3.0, what);
			check(peak(w, settle + length, settle + 2 * length) > 0.02f, std::string("still ringing: ") + what);
		}
	}
	std::printf("  with rust: worst %.4f cents\n", worst);
}

TEST(hold) {
	float sampleRate = 48000.f;
	Resonator r;
	r.setSampleRate(sampleRate);
	Tone tone;
	tone.pitch = 0.f;
	tone.decay = 0.4f;
	ring(r, tone, 2400, 1.f, 0.f);
	tone.hold = true;
	// Shut: loud input and strikes make no difference to what is held.
	Resonator twin = r;
	Rng rng;
	bool same = true;
	for (int i = 0; i < 48000; i++) {
		if (i == 20000)
			r.strike(1.f, 1.f);
		float in = i > 1000 ? rng.bipolar() : 0.f; // after the way in has shut
		float a = r.process(in, tone), b = twin.process(0.f, tone);
		if (i > 21000 && a != b)
			same = false;
	}
	check(same, "held: input and strikes are shut out");
	// Let go, it dies away again.
	tone.hold = false;
	float last = 0.f;
	for (int i = 0; i < 96000; i++)
		last = std::fabs(twin.process(0.f, tone));
	CHECK(last < 1e-3f);
}

// ---------------------------------------------------------------- bank

TEST(bank_chords) {
	Controls c;
	c.channels = 1;
	c.pitch[0] = -1.f;
	c.chord = 4; // Major
	CHECK_EQ(Bank::count(c), 3);
	CHECK_NEAR(Bank::pitchOf(c, 0), -1.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 1), -1.0 + 4.0 / 12.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 2), -1.0 + 7.0 / 12.0, 1e-6);
	c.channels = 0;
	CHECK_EQ(Bank::count(c), 3);
	c.detune = 1.f;
	CHECK_NEAR(Bank::pitchOf(c, 0), -1.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 1), -1.0 + 4.0 / 12.0 + 50.0 / 1200.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 2), -1.0 + 7.0 / 12.0 - 50.0 / 1200.0, 1e-6);
	// Beyond the range it stays at the end.
	c.pitch[0] = 3.9f;
	c.detune = 0.f;
	CHECK_EQ(Bank::pitchOf(c, 2), HIGH_PITCH);

	// Several notes at V/OCT: one resonator for each, and CHORD is not used.
	c.channels = 5;
	for (int k = 0; k < 5; k++)
		c.pitch[k] = 0.1f * (float) k;
	CHECK_EQ(Bank::count(c), 5);
	for (int k = 0; k < 5; k++)
		CHECK_NEAR(Bank::pitchOf(c, k), 0.1 * k, 1e-6);
	c.channels = 16;
	CHECK_EQ(Bank::count(c), MAX_RESONATORS);
	c.detune = 0.5f;
	CHECK_NEAR(Bank::pitchOf(c, 0), 0.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 1), 0.1 + 25.0 / 1200.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 2), 0.2 - 25.0 / 1200.0, 1e-6);
	CHECK_NEAR(Bank::pitchOf(c, 3), 0.3 + 25.0 / 1200.0, 1e-6);

	CHECK_EQ(Bank::positionOf(0, 3, true), 0.f);
	CHECK_EQ(Bank::positionOf(1, 3, true), -1.f);
	CHECK_EQ(Bank::positionOf(2, 3, true), 1.f);
	CHECK_EQ(Bank::positionOf(0, 4, false), -1.f);
	CHECK_EQ(Bank::positionOf(3, 4, false), 1.f);
	CHECK_EQ(Bank::positionOf(0, 1, false), 0.f);
}

// The chord that is asked for is the chord that is heard: each resonator's
// ring is measured.
TEST(bank_plays_chords) {
	float sampleRate = 48000.f;
	for (int chord : {2, 4, 9}) {
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.channels = 1;
		c.pitch[0] = -1.f;
		c.chord = chord;
		c.decay = 1.f;
		c.mix = 1.f;
		for (int k = 0; k < 3; k++)
			bank.strike(k, 1.f, 1.f);
		std::vector<float> x[3];
		float l, r;
		for (int i = 0; i < 48000; i++) {
			bank.process(0.f, 0.f, c, l, r);
			(void) l;
			(void) r;
		}
		// Listen to each alone by its own ring.
		for (int k = 0; k < 3; k++) {
			Resonator copy = bank.resonators[k];
			Tone tone;
			tone.pitch = Bank::pitchOf(c, k);
			tone.decay = 1.f;
			tone.damp = c.damp;
			x[k].resize(24000);
			for (int i = 0; i < 24000; i++)
				x[k][i] = copy.process(0.f, tone);
			double hz = 130.8128 * std::pow(2.0, chordSteps(chord, k) / 12.0);
			double cents = centsOff(x[k], 2000, hz, sampleRate, 20);
			char what[120];
			std::snprintf(what, sizeof(what), "%s, resonator %d: %.3f cents off", chordName(chord), k + 1, cents);
			check(std::fabs(cents) < 3.0, what);
		}
	}
}

TEST(bank_polyphonic) {
	float sampleRate = 48000.f;
	Bank bank;
	bank.setSampleRate(sampleRate);
	Controls c;
	c.channels = 4;
	float notes[4] = {-1.f, -0.6667f, -0.4167f, 0.f};
	for (int k = 0; k < 4; k++)
		c.pitch[k] = notes[k];
	c.decay = 1.f;
	c.mix = 1.f;
	for (int k = 0; k < 8; k++)
		bank.strike(k, 1.f, 0.2f);
	float l, r;
	for (int i = 0; i < 24000; i++)
		bank.process(0.f, 0.f, c, l, r);
	int awake = 0;
	for (int k = 0; k < MAX_RESONATORS; k++)
		if (!bank.resonators[k].asleep())
			awake++;
	CHECK_EQ(awake, 4);
	for (int k = 0; k < 4; k++) {
		CHECK(bank.resonators[k].level > 0.05f);
		CHECK_NEAR(bank.resonators[k].pitchNow, notes[k], 1e-5);
	}

	// Fewer notes: the ones no longer wanted ring out and go quiet, even at
	// full DECAY.
	c.channels = 2;
	for (int i = 0; i < 96000; i++)
		bank.process(0.f, 0.f, c, l, r);
	CHECK(!bank.resonators[0].asleep());
	CHECK(!bank.resonators[1].asleep());
	CHECK(bank.resonators[2].asleep());
	CHECK(bank.resonators[3].asleep());
}

TEST(bank_mix_and_stereo) {
	float sampleRate = 48000.f;
	Rng rng;
	// Dry: exactly what came in.
	{
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.mix = 0.f;
		bool same = true;
		for (int i = 0; i < 4800; i++) {
			float a = rng.bipolar(), b = rng.bipolar(), l, r;
			bank.process(a, b, c, l, r);
			if (l != a || r != b)
				same = false;
		}
		check(same, "mix at nothing is the input, untouched");
	}
	// Spread at nothing: both sides the same. Spread up: they differ, and the
	// second resonator is on the left, the third on the right.
	{
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.mix = 1.f;
		c.spread = 0.f;
		c.chord = 4;
		for (int k = 0; k < 3; k++)
			bank.strike(k, 1.f, 0.5f);
		bool same = true;
		float most = 0.f;
		for (int i = 0; i < 9600; i++) {
			float l, r;
			bank.process(0.f, 0.f, c, l, r);
			if (l != r)
				same = false;
			most = std::max(most, std::fabs(l));
		}
		check(same, "no spread: left and right are the same");
		std::printf("  three resonators struck together peak at %.2f V\n", most * 5.f);
		CHECK(most * 5.f > 3.f && most * 5.f < 9.f);
	}
	{
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.mix = 1.f;
		c.spread = 1.f;
		c.chord = 4;
		bank.strike(1, 1.f, 0.5f);
		double left = 0.0, right = 0.0;
		for (int i = 0; i < 9600; i++) {
			float l, r;
			bank.process(0.f, 0.f, c, l, r);
			left += l * l;
			right += r * r;
		}
		CHECK(left > 0.01);
		CHECK(right < left * 1e-4);
		bank.reset();
		bank.strike(2, 1.f, 0.5f);
		left = right = 0.0;
		for (int i = 0; i < 9600; i++) {
			float l, r;
			bank.process(0.f, 0.f, c, l, r);
			left += l * l;
			right += r * r;
		}
		CHECK(right > 0.01);
		CHECK(left < right * 1e-4);
	}
}

// Sound played through it takes on the pitch: more comes out at the note than
// beside it.
TEST(bank_resonates_input) {
	float sampleRate = 48000.f;
	Bank bank;
	bank.setSampleRate(sampleRate);
	Controls c;
	c.channels = 1;
	c.pitch[0] = 0.f;
	c.chord = 0;
	c.decay = 0.6f;
	c.mix = 1.f;
	c.spread = 0.f;
	Rng rng;
	std::vector<float> x(96000);
	for (int i = 0; i < 96000; i++) {
		float in = 0.3f * rng.bipolar(), l, r;
		bank.process(in, in, c, l, r);
		x[i] = l;
	}
	auto at = [&](double hz) {
		double re = 0.0, im = 0.0;
		for (int i = 48000; i < 96000; i++) {
			re += x[i] * std::cos(2.0 * PI * hz * i / sampleRate);
			im += x[i] * std::sin(2.0 * PI * hz * i / sampleRate);
		}
		return std::sqrt(re * re + im * im);
	};
	double on = at(261.6256), off = at(261.6256 * 1.5);
	CHECK(on > off * 5.0);
	CHECK(peak(x, 0, 96000) <= OUT_CEILING);
	CHECK(peak(x, 48000, 96000) > 0.05f);
}

// Whatever is put in, with everything at its extremes, what comes out is a
// number under the ceiling.
TEST(bank_survives_anything) {
	Rng rng;
	for (float sampleRate : {22050.f, 44100.f, 192000.f}) {
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.mix = 1.f;
		bool fine = true;
		for (int i = 0; i < 200000; i++) {
			if (i % 5000 == 0) {
				c.channels = (int) (rng.next() % 18);
				for (int k = 0; k < MAX_RESONATORS; k++)
					c.pitch[k] = 12.f * rng.bipolar();
				c.chord = (int) (rng.next() % NUM_CHORDS);
				c.detune = rng.next() % 2 ? 1.f : 0.f;
				c.decay = rng.next() % 2 ? 1.f : 0.f;
				c.damp = rng.next() % 2 ? 1.f : 0.f;
				c.drive = rng.next() % 2 ? 1.f : 0.f;
				c.rust = rng.next() % 2 ? 1.f : 0.f;
				c.spread = rng.next() % 2 ? 1.f : 0.f;
				c.hold = rng.next() % 4 == 0;
				for (int k = 0; k < MAX_RESONATORS; k++)
					if (rng.next() % 2)
						bank.strike(k, 3.f, rng.bipolar() * 0.5f + 0.5f);
			}
			float in = (i / 20000) % 2 ? 100.f * rng.bipolar() : 0.f, l, r;
			bank.process(in, -in, c, l, r);
			if (!(l == l) || !(r == r) || std::fabs(l) > OUT_CEILING || std::fabs(r) > OUT_CEILING)
				fine = false;
		}
		char what[80];
		std::snprintf(what, sizeof(what), "numbers under the ceiling at %.0f Hz", sampleRate);
		check(fine, what);
	}
}

// How big a stretch of a recording is, as the height of a plain wave of the
// same strength.
static double sizeOf(const std::vector<float>& x, int from, int length) {
	double sum = 0.0;
	for (int i = 0; i < length; i++)
		sum += (double) x[from + i] * x[from + i];
	return std::sqrt(2.0 * sum / length);
}

static std::vector<float> run(Resonator& r, const Tone& tone, int samples) {
	std::vector<float> out(samples);
	for (int i = 0; i < samples; i++)
		out[i] = r.process(0.f, tone);
	return out;
}

// DAMP's other way: the note dies first and leaves its fourth harmonic, two
// octaves up, which is exactly in tune and lasts as long as DECAY says.
TEST(overtones) {
	CHECK_EQ(overtoneLean(0.f), 0.f);
	CHECK_NEAR(overtoneLean(1.f), 1.0, 1e-6);
	CHECK(overtoneLean(0.3f) < overtoneLean(0.6f));

	double worst = 0.0;
	for (float sampleRate : {44100.f, 48000.f, 96000.f}) {
		for (float pitch : {-2.f, 0.f, 2.f}) {
			for (float over : {0.4f, 0.7f, 1.f}) {
				if (sampleRate != 48000.f && over != 0.7f)
					continue;
				Tone t;
				t.pitch = pitch;
				t.decay = 0.7f;
				t.damp = 0.f;
				t.over = over;
				Resonator r;
				r.setSampleRate(sampleRate);
				int second = (int) sampleRate;
				std::vector<float> x = ring(r, t, 4 * second);
				double hz = pitchHz(pitch);
				char what[160];
				double cents = centsOff(x, second / 2, 4.0 * hz, sampleRate, (int) (2.0 * hz));
				worst = std::max(worst, std::fabs(cents));
				std::snprintf(what, sizeof(what), "pitch %.0f over %.1f at %.0f Hz: the fourth harmonic is %.4f cents off", pitch, over,
					sampleRate, cents);
				check(std::fabs(cents) < 0.1, what);
				double note1 = heightAt(x, second / 10, hz, sampleRate, 20), fourth1 = heightAt(x, second / 10, 4.0 * hz, sampleRate, 80);
				double note2 = heightAt(x, second, hz, sampleRate, 20), fourth2 = heightAt(x, second, 4.0 * hz, sampleRate, 80);
				double fourth3 = heightAt(x, 2 * second, 4.0 * hz, sampleRate, 80);
				std::snprintf(what, sizeof(what), "pitch %.0f over %.1f: note %.5f then %.5f, fourth %.5f then %.5f", pitch, over, note1,
					note2, fourth1, fourth2);
				check(note2 / fourth2 < 0.5 * note1 / fourth1 + 1e-3 && note2 < 0.2 * fourth2, std::string("the note dies first: ") + what);
				double fell = 20.0 * std::log10(fourth2 / fourth3), want = 60.0 / decaySeconds(0.7f);
				std::snprintf(what, sizeof(what), "pitch %.0f over %.1f: the fourth fell %.2f dB in a second, for %.2f", pitch, over, fell, want);
				check(fell > 0.85 * want && fell < 1.15 * want, what);
			}
		}
	}
	std::printf("  the overtone left ringing: worst %.4f cents\n", worst);

	// At full DECAY that harmonic is kept, and never grows.
	for (float pitch : {-2.f, 1.f}) {
		Tone t;
		t.pitch = pitch;
		t.decay = 1.f;
		t.damp = 0.f;
		t.over = 0.7f;
		Resonator r;
		r.setSampleRate(48000.f);
		std::vector<float> x = ring(r, t, 48000 * 61);
		double hz = pitchHz(pitch);
		double early = heightAt(x, 48000, 4.0 * hz, 48000.0, 200), late = heightAt(x, 48000 * 60, 4.0 * hz, 48000.0, 200);
		char what[120];
		std::snprintf(what, sizeof(what), "pitch %.0f: kept for ever, %.5f then %.5f a minute on", pitch, early, late);
		check(late > 0.9 * early && late < 1.0005 * early, what);
	}
	Rng rng;
	for (float pitch : {-4.f, -2.f, 0.f, 2.5f, 4.f}) {
		for (float over : {0.2f, 0.6f, 1.f}) {
			for (float damp : {0.f, 1.f}) {
				for (float drive : {0.f, 1.f}) {
					Resonator r;
					r.setSampleRate(48000.f);
					Tone t;
					t.pitch = pitch;
					t.over = over;
					t.damp = damp;
					t.drive = drive;
					t.decay = 1.f;
					for (int i = 0; i < 48000; i++)
						r.process(2.f * rng.bipolar(), t);
					float early = 0.f, late = 0.f;
					for (int i = 0; i < 48000 * 6; i++) {
						float y = std::fabs(r.process(0.f, t));
						if (i < 48000)
							early = std::max(early, y);
						if (i >= 48000 * 5)
							late = std::max(late, y);
					}
					char what[160];
					std::snprintf(what, sizeof(what), "not growing: pitch %.1f over %.1f damp %.0f drive %.0f: %.4f then %.4f", pitch, over,
						damp, drive, early, late);
					check(late <= early * 1.02f + 1e-4f && late <= CEILING, what);
				}
			}
		}
	}
}

// BOW: the string is brought to a size and kept there, at exactly the pitch.
TEST(bow) {
	float sampleRate = 48000.f;
	CHECK_EQ(bowLevel(0.f, 0.f), 0.f);
	CHECK_NEAR(bowLevel(1.f, 0.f), 0.5, 1e-6);
	CHECK(bowLevel(0.5f, 0.5f) > bowLevel(0.5f, 0.f));
	CHECK(bowLevel(1.f, 1.f) <= 1.f);

	// Not bowed, and never struck, it is silent.
	{
		Resonator r;
		r.setSampleRate(sampleRate);
		Tone t;
		std::vector<float> x = run(r, t, 4800);
		check(peak(x, 0, 4800) == 0.f && r.asleep(), "no bow, no sound");
	}

	double worstSize = 0.0, worstCents = 0.0;
	for (float pitch : {-3.f, -1.f, 0.f, 2.f, 3.5f}) {
		for (float decay : {0.2f, 0.6f, 1.f}) {
			for (float shape : {0.f, 0.4f}) {
				Tone t;
				t.pitch = pitch;
				t.decay = decay;
				t.bow = 0.6f;
				t.shape = shape;
				Resonator r;
				r.setSampleRate(sampleRate);
				std::vector<float> x = run(r, t, 48000 * 5);
				double aim = bowLevel(0.6f, 0.f), hz = pitchHz(pitch);
				double size = sizeOf(x, 48000 * 4, 24000), most = 0.0;
				for (int at = 24000; at + 4800 <= 48000 * 5; at += 4800)
					most = std::max(most, sizeOf(x, at, 4800));
				worstSize = std::max(worstSize, std::fabs(size / aim - 1.0));
				char what[160];
				std::snprintf(what, sizeof(what), "pitch %.1f decay %.1f shape %.1f: bowed to %.3f for %.3f, at most %.3f", pitch, decay,
					shape, size, aim, most);
				check(size > 0.8 * aim && size < 1.2 * aim && most < 1.6 * aim && peak(x, 0, 48000 * 5) <= CEILING, what);
				double cents = centsOff(x, 48000 * 3, hz, sampleRate, (int) (0.9 * hz));
				worstCents = std::max(worstCents, std::fabs(cents));
				std::snprintf(what, sizeof(what), "pitch %.1f decay %.1f shape %.1f: bowed %.4f cents off", pitch, decay, shape, cents);
				check(std::fabs(cents) < 0.1, what);
			}
		}
	}
	std::printf("  bowed: within %.1f%% of the size asked for, worst %.4f cents\n", 100.0 * worstSize, worstCents);

	// It swells in a fraction of a second, and when the bow is lifted the
	// ring dies as DECAY says.
	{
		Tone t;
		t.pitch = 0.f;
		t.decay = 0.5f;
		t.bow = 0.6f;
		t.shape = 0.f;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> x = run(r, t, 48000);
		double aim = bowLevel(0.6f, 0.f);
		check(sizeOf(x, 2400, 2400) < 0.8 * aim, "it swells: not there at once");
		check(sizeOf(x, 24000, 4800) > 0.8 * aim, "it swells: there in half a second");
		t.bow = 0.f;
		std::vector<float> y = run(r, t, 96000);
		double after = sizeOf(y, (int) (0.5f * decaySeconds(0.5f) * 48000.f), 2400);
		char what[120];
		std::snprintf(what, sizeof(what), "the bow lifted: %.4f half-way through DECAY's time, from %.3f", after, aim);
		check(after < 0.06 * aim && after > 0.015 * aim, what);
	}

	// Noise for a bow: it sounds, breathily, and stays under the ceiling.
	{
		Tone t;
		t.pitch = -1.f;
		t.decay = 0.7f;
		t.bow = 0.6f;
		t.shape = 1.f;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> x = run(r, t, 48000 * 4);
		double size = sizeOf(x, 48000 * 3, 48000);
		char what[120];
		std::snprintf(what, sizeof(what), "bowed with noise: %.3f for %.3f", size, bowLevel(0.6f, 0.f));
		check(size > 0.4 * bowLevel(0.6f, 0.f) && size < 1.5 * bowLevel(0.6f, 0.f) && peak(x, 0, 48000 * 4) <= CEILING, what);
	}

	// HOLD shuts the bow out with everything else.
	{
		Tone t;
		t.bow = 1.f;
		t.hold = true;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> x = run(r, t, 48000);
		check(peak(x, 0, 48000) == 0.f, "held, a bow makes no sound");
	}

	// A ring louder than the bow asks for is left alone.
	{
		Tone plain;
		plain.pitch = -1.f;
		plain.decay = 0.8f;
		Tone bowed = plain;
		bowed.bow = 0.1f;
		Resonator a, b;
		a.setSampleRate(sampleRate);
		b.setSampleRate(sampleRate);
		std::vector<float> x = ring(a, plain, 9600, 1.f, 0.f), y = ring(b, bowed, 9600, 1.f, 0.f);
		double left = sizeOf(y, 4800, 4800) / sizeOf(x, 4800, 4800);
		char what[120];
		std::snprintf(what, sizeof(what), "a louder ring is left alone (%.3f of it there)", left);
		check(left > 0.97 && left < 1.1, what);
	}

	// Driven, it is bowed harder, and stays under the ceiling.
	for (float drive : {0.3f, 0.6f, 1.f}) {
		for (float pitch : {-2.f, 1.f}) {
			Tone t;
			t.pitch = pitch;
			t.decay = 0.6f;
			t.bow = 0.8f;
			t.drive = drive;
			Resonator r;
			r.setSampleRate(sampleRate);
			std::vector<float> x = run(r, t, 48000 * 4);
			double inside = sizeOf(x, 48000 * 3, 48000) / std::pow(driveGain(drive), -0.4f), aim = bowLevel(0.8f, drive);
			char what[160];
			std::snprintf(what, sizeof(what), "drive %.1f pitch %.0f: bowed to %.3f inside the loop for %.3f, peak %.2f", drive, pitch, inside,
				aim, peak(x, 0, 48000 * 4));
			check(inside > 0.7 * aim && inside < 1.3 * aim && peak(x, 0, 48000 * 4) <= CEILING, what);
		}
	}

	// A whole chord, bowed: each string at its own note.
	{
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.channels = 1;
		c.pitch[0] = -1.f;
		c.chord = 4; // Major
		c.decay = 0.6f;
		c.bow = 0.6f;
		c.shape = 0.f;
		c.mix = 1.f;
		c.spread = 0.f;
		std::vector<float> x(48000 * 3);
		bool fine = true;
		for (int i = 0; i < (int) x.size(); i++) {
			float l, r;
			bank.process(0.f, 0.f, c, l, r);
			x[i] = l;
			if (!(l == l) || std::fabs(l) > OUT_CEILING)
				fine = false;
		}
		check(fine, "a bowed chord stays under the ceiling");
		for (int k = 0; k < 3; k++) {
			double hz = pitchHz(Bank::pitchOf(c, k));
			double cents = centsOff(x, 48000, hz, sampleRate, (int) (0.9 * hz)), tall = heightAt(x, 96000, hz, sampleRate, 100);
			char what[120];
			std::snprintf(what, sizeof(what), "bowed chord, string %d: %.4f cents off, %.3f tall", k + 1, cents, tall);
			check(std::fabs(cents) < 0.1 && tall > 0.1, what);
		}
	}
}

// How unlike the period after it each period of a recording is: nothing for
// a steady note, more for anything that does not repeat.
static double unlike(const std::vector<float>& x, int from, int period, int length) {
	double same = 0.0, a = 0.0, b = 0.0;
	for (int i = 0; i < length; i++) {
		same += (double) x[from + i] * x[from + i + period];
		a += (double) x[from + i] * x[from + i];
		b += (double) x[from + i + period] * x[from + i + period];
	}
	return 1.0 - same / std::sqrt(a * b + 1e-30);
}

// PREPARE: a bridge the string buzzes against, and something loose lying on it.
TEST(prepared) {
	float sampleRate = 48000.f;
	CHECK_NEAR(buzzHeight(0.f), 1.2, 1e-6);
	CHECK_NEAR(buzzHeight(1.f), 0.01, 1e-6);
	CHECK(buzzHeight(0.3f) > buzzHeight(0.6f));
	CHECK_NEAR(rattleHeight(1.f), 0.02, 1e-6);
	CHECK(rattleHeight(0.3f) > rattleHeight(0.6f));

	// A period of exactly 400 samples, so that one period can be laid on the next.
	float note = std::log2(120.f / 261.6256f);
	Tone clean;
	clean.pitch = note;
	clean.decay = 0.8f;
	clean.damp = 0.3f;

	// A ring too quiet to reach the bridge, or to throw anything off, is not
	// touched at all.
	for (int kind = 0; kind < 2; kind++) {
		Tone t = clean;
		t.damp = 0.8f;
		Tone same = t;
		if (kind == 0)
			t.buzz = 0.2f;
		else
			t.rattle = 0.15f;
		Resonator a, b;
		a.setSampleRate(sampleRate);
		b.setSampleRate(sampleRate);
		std::vector<float> x = ring(a, same, 24000, 0.2f, 0.f), y = ring(b, t, 24000, 0.2f, 0.f);
		bool alike = true;
		for (int i = 0; i < 24000; i++)
			if (x[i] != y[i])
				alike = false;
		check(alike && peak(x, 0, 24000) > 0.02f, kind == 0 ? "a quiet ring does not reach the bridge" : "a quiet ring throws nothing off");
	}

	Resonator plain;
	plain.setSampleRate(sampleRate);
	std::vector<float> x = ring(plain, clean, 96000, 1.f, 0.3f);
	double cleanHigh = 0.0;
	for (int n = 8; n <= 30; n++)
		cleanHigh += std::pow(heightAt(x, 24000, 120.0 * n, sampleRate, 20), 2.0);
	cleanHigh = std::sqrt(cleanHigh);
	double cleanUnlike = unlike(x, 24000, 400, 8000);

	// The bridge: a buzz high in the sound, in tune, for as long as the
	// string reaches it.
	for (float buzz : {0.7f, 1.f}) {
		Tone t = clean;
		t.buzz = buzz;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> y = ring(r, t, 96000, 1.f, 0.3f);
		double high = 0.0;
		for (int n = 8; n <= 30; n++)
			high += std::pow(heightAt(y, 24000, 120.0 * n, sampleRate, 20), 2.0);
		high = std::sqrt(high);
		double cents = centsOff(y, 12000, 120.0, sampleRate, 60);
		char what[160];
		std::snprintf(what, sizeof(what), "buzz %.1f: %.4f high in the sound against %.5f without, the note %.3f cents off", buzz, high,
			cleanHigh, cents);
		check(high > 20.0 * cleanHigh && high > 0.005 && std::fabs(cents) < 1.0, what);
		check(peak(y, 0, 96000) <= CEILING, "buzzing, under the ceiling");
	}

	// What lies on the string: knocks that do not come round the same each
	// period.
	for (float rattle : {0.5f, 1.f}) {
		Tone t = clean;
		t.rattle = rattle;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> y = ring(r, t, 96000, 1.f, 0.3f);
		double rough = unlike(y, 24000, 400, 8000);
		char what[160];
		std::snprintf(what, sizeof(what), "rattle %.1f: each period %.5f unlike the next, against %.6f without", rattle, rough, cleanUnlike);
		check(rough > 20.0 * cleanUnlike && rough > 5e-4, what);
		check(peak(y, 0, 96000) <= CEILING, "rattling, under the ceiling");
	}

	// Bowed, a buzz goes on for as long as the bow does.
	{
		Tone t = clean;
		t.buzz = 0.8f;
		t.bow = 0.7f;
		t.shape = 0.f;
		Resonator r;
		r.setSampleRate(sampleRate);
		std::vector<float> y = run(r, t, 48000 * 5);
		double high = 0.0;
		for (int n = 8; n <= 30; n++)
			high += std::pow(heightAt(y, 48000 * 4, 120.0 * n, sampleRate, 20), 2.0);
		high = std::sqrt(high);
		char what[120];
		std::snprintf(what, sizeof(what), "bowed against the bridge: %.4f high in the sound after four seconds", high);
		check(high > 0.01, what);
	}

	// Nothing they do makes a ring grow.
	Rng rng;
	for (float pitch : {-4.f, -2.f, 0.f, 2.5f, 4.f}) {
		for (int kind = 0; kind < 2; kind++) {
			for (float amount : {0.3f, 0.7f, 1.f}) {
				for (float drive : {0.f, 0.6f}) {
					Resonator r;
					r.setSampleRate(sampleRate);
					Tone t;
					t.pitch = pitch;
					t.decay = 1.f;
					t.drive = drive;
					if (kind == 0)
						t.buzz = amount;
					else
						t.rattle = amount;
					float most = 0.f;
					for (int i = 0; i < 48000; i++)
						most = std::max(most, std::fabs(r.process(2.f * rng.bipolar(), t)));
					float early = 0.f, late = 0.f;
					for (int i = 0; i < 48000 * 6; i++) {
						float y = std::fabs(r.process(0.f, t));
						if (i < 48000)
							early = std::max(early, y);
						if (i >= 48000 * 5)
							late = std::max(late, y);
					}
					char what[160];
					std::snprintf(what, sizeof(what), "not growing: pitch %.1f %s %.1f drive %.1f: %.4f then %.4f", pitch,
						kind == 0 ? "buzz" : "rattle", amount, drive, early, late);
					check(late <= early * 1.02f + 1e-4f && most <= CEILING && late <= CEILING, what);
				}
			}
		}
	}

	// Everything at once, with anything coming in.
	{
		Bank bank;
		bank.setSampleRate(sampleRate);
		Controls c;
		c.channels = 8;
		for (int k = 0; k < 8; k++)
			c.pitch[k] = -4.f + k;
		c.decay = 1.f;
		c.damp = 0.f;
		c.over = 1.f;
		c.drive = 1.f;
		c.rust = 1.f;
		c.bow = 1.f;
		c.shape = 1.f;
		c.buzz = 1.f;
		c.rattle = 1.f;
		c.mix = 1.f;
		bool fine = true;
		for (int i = 0; i < 48000 * 4; i++) {
			float in = (i / 20000) % 2 ? 100.f * rng.bipolar() : 0.f, l, r;
			c.hold = (i / 50000) % 2 == 1;
			bank.process(in, -in, c, l, r);
			if (!(l == l) || !(r == r) || std::fabs(l) > OUT_CEILING || std::fabs(r) > OUT_CEILING)
				fine = false;
		}
		check(fine, "everything at full, with anything coming in: numbers under the ceiling");
	}
}

// ---------------------------------------------------------------- short rings

// A low note with DECAY short is all but gone after one trip round the
// string. Its length used to be worked out as two samples, with a loop that
// gave back nearly twice what it was given; and a pitch moved in and out of
// such notes threw the string about until it put out what was not a number.
TEST(short_low_rings) {
	for (float sampleRate : {44100.f, 48000.f, 96000.f}) {
		bool echoes = true;
		double least = 1e9, most = 0.0;
		for (float pitch : {-4.f, -3.5f, -3.f, -2.5f, -2.f})
			for (float decay : {0.f, 0.05f, 0.1f, 0.15f}) {
				Resonator r;
				r.setSampleRate(sampleRate);
				Tone tone;
				tone.pitch = pitch;
				tone.decay = decay;
				const double hz = 261.6256 * std::pow(2.0, (double) pitch), period = sampleRate / hz;
				const float kept = keptPerTrip(decay, (float) hz);
				std::vector<float> x = ring(r, tone, (int) (3.5 * period), 1.f, 0.5f);
				// The strike is heard when it has been down the string, a
				// period on, and not before; and what comes round after
				// that is far smaller. (Not as small as DECAY alone would
				// make it: taking the average off the string leaves a
				// little of the strike spread over the whole period.)
				float early = peak(x, 0, (int) (0.7 * period));
				float first = peak(x, (int) (0.8 * period), (int) (1.3 * period)), second = peak(x, (int) (1.8 * period), (int) (2.3 * period));
				double ratio = second / first;
				least = std::min(least, (double) first);
				most = std::max(most, ratio - kept);
				echoes = echoes && early < 0.01f && first > 0.5f && ratio < 2.5 * kept + 0.1;
			}
		check(echoes, f("at %.0f Hz, low notes with DECAY short: the strike is heard a period on (%.2f at least) and not before, and what comes round again is no more than DECAY leaves and %.3f over", sampleRate, least, most));
	}
	// A pitch flung about every few milliseconds, DECAY with it.
	Bank bank;
	bank.setSampleRate(48000.f);
	Controls c;
	c.mix = 1.f;
	Rng dice;
	dice.seed(77u);
	bool fine = true;
	float l = 0.f, r = 0.f;
	for (int round = 0; round < 6000 && fine; round++) {
		c.channels = 1 + (int) (8.f * (0.5f + 0.5f * dice.bipolar()));
		c.decay = 0.5f + 0.5f * dice.bipolar();
		for (int k = 0; k < MAX_RESONATORS; k++)
			c.pitch[k] = 6.f * dice.bipolar();
		if (dice.bipolar() > 0.f)
			bank.strike((int) (4.f + 4.f * dice.bipolar()), 1.f, 0.5f + 0.5f * dice.bipolar());
		int samples = 1 + (int) (300.f * (0.5f + 0.5f * dice.bipolar()));
		float in = 0.2f * dice.bipolar();
		for (int i = 0; i < samples; i++) {
			bank.process(in, in, c, l, r);
			fine = fine && std::isfinite(l) && std::isfinite(r) && std::fabs(l) <= OUT_CEILING && std::fabs(r) <= OUT_CEILING;
		}
	}
	check(fine, "eight strings, each flung to a new pitch and DECAY every three milliseconds, six thousand times: numbers, under the ceiling");
}

// ---------------------------------------------------------------- PLACE

// A ring struck at a place on the string, and the heights of its first
// eight harmonics a little way in.
static std::vector<double> harmonicsAt(float place, float pitch, float sampleRate, float shape = 0.5f, double* cents = NULL, float* most = NULL) {
	Resonator r;
	r.setSampleRate(sampleRate);
	Tone tone;
	tone.pitch = pitch;
	tone.decay = 0.7f;
	tone.damp = 0.f;
	const double hz = 261.6256 * std::pow(2.0, (double) pitch);
	const int length = (int) (60 * sampleRate / hz);
	std::vector<float> x(length);
	r.strike(0.25f, shape, place); // soft enough that nothing is limited
	for (int i = 0; i < length; i++)
		x[i] = r.process(0.f, tone);
	std::vector<double> heights;
	for (int n = 1; n <= 8; n++)
		heights.push_back(heightAt(x, (int) (4 * sampleRate / hz), hz * n, sampleRate, 20 * n));
	if (cents)
		*cents = centsOff(x, (int) (4 * sampleRate / hz), hz, sampleRate, 20);
	if (most)
		*most = peak(x, 0, length);
	return heights;
}

TEST(place) {
	check(std::fabs(placeShare(0.f) - 0.0625f) < 1e-6f && std::fabs(placeShare(1.f) - 0.5f) < 1e-6f && std::fabs(placeShare(2.f / 3.f) - 0.25f) < 1e-5f && std::fabs(placeShare(1.f / 3.f) - 0.125f) < 1e-5f,
		"PLACE runs from a sixteenth of the way along the string to the middle, an eighth and a quarter at its thirds");
	check(placeDepth(0.f) == 0.f && std::fabs(placeDepth(0.0625f) - 0.5f) < 1e-6f && placeDepth(0.125f) == 1.f && placeDepth(1.f) == 1.f, "and is brought in over the first eighth of the knob");

	// At nothing the strike is what it always was, to the sample.
	{
		Tone tone;
		tone.pitch = -1.f;
		Resonator a, b;
		a.setSampleRate(48000.f);
		b.setSampleRate(48000.f);
		a.strike(0.7f, 0.8f);
		b.strike(0.7f, 0.8f, 0.f);
		bool same = true;
		for (int i = 0; i < 20000; i++)
			same = same && a.process(0.f, tone) == b.process(0.f, tone);
		check(same, "with PLACE at nothing a strike is as it always was, sample for sample");
	}

	for (float sampleRate : {44100.f, 48000.f, 96000.f}) {
		double cents = 0.0;
		float peakOff = 0.f, peakQuarter = 0.f, peakMiddle = 0.f, peakEighth = 0.f, peakEnd = 0.f;
		const std::vector<double> off = harmonicsAt(0.f, -1.f, sampleRate, 0.5f, NULL, &peakOff);
		const std::vector<double> quarter = harmonicsAt(2.f / 3.f, -1.f, sampleRate, 0.5f, &cents, &peakQuarter);
		const std::vector<double> middle = harmonicsAt(1.f, -1.f, sampleRate, 0.5f, NULL, &peakMiddle);
		const std::vector<double> eighth = harmonicsAt(1.f / 3.f, -1.f, sampleRate, 0.5f, NULL, &peakEighth);
		const std::vector<double> end = harmonicsAt(0.125f, -1.f, sampleRate, 0.5f, NULL, &peakEnd);
		auto rel = [&](const std::vector<double>& x, int n) { return x[n - 1] / off[n - 1]; };
		check(rel(quarter, 4) < 0.05 && rel(quarter, 8) < 0.08 && std::fabs(rel(quarter, 1) - 1.0) < 0.03 && std::fabs(rel(quarter, 2) - 1.414) < 0.06 && std::fabs(rel(quarter, 3) - 1.0) < 0.05,
			f("at %.0f Hz, struck a quarter of the way along: the fourth harmonic is %.3f of what it was and the eighth %.3f, the note itself %.3f", sampleRate, rel(quarter, 4), rel(quarter, 8), rel(quarter, 1)));
		check(rel(middle, 2) < 0.03 && rel(middle, 4) < 0.05 && rel(middle, 6) < 0.08 && std::fabs(rel(middle, 1) - 1.0) < 0.03 && std::fabs(rel(middle, 3) - 1.0) < 0.05,
			f("in the middle: the even harmonics are gone (the second %.3f, the fourth %.3f, the sixth %.3f) and the odd ones kept", rel(middle, 2), rel(middle, 4), rel(middle, 6)));
		check(rel(eighth, 8) < 0.08 && std::fabs(rel(eighth, 1) - 0.765) < 0.03 && std::fabs(rel(eighth, 4) - 2.0) < 0.12,
			f("an eighth of the way: the eighth is gone (%.3f), the note thinner (%.3f) and the fourth doubled (%.3f)", rel(eighth, 8), rel(eighth, 1), rel(eighth, 4)));
		check(std::fabs(rel(end, 1) - 0.504) < 0.03 && rel(end, 8) > 1.7, f("nearer the end (the knob an eighth up, a twelfth of the way along): the note is %.3f of what it was and the eighth harmonic %.3f", rel(end, 1), rel(end, 8)));
		check(std::fabs(cents) < 0.5, f("and it is still in tune: %.3f cents off", cents));
		check(peakQuarter < 1.6f * peakOff && peakMiddle < 1.6f * peakOff && peakEighth < 1.6f * peakOff && peakEnd < 1.6f * peakOff,
			f("nor much louder anywhere: the ring peaks at %.3f with no place, %.3f at a quarter, %.3f at an eighth, %.3f nearer the end", peakOff, peakQuarter, peakEighth, peakEnd));
	}
	// Half brought in, it is half-way there.
	{
		const std::vector<double> off = harmonicsAt(0.f, -1.f, 48000.f), part = harmonicsAt(0.0625f, -1.f, 48000.f), all = harmonicsAt(0.125f, -1.f, 48000.f);
		check(part[0] / off[0] < 0.95 && part[0] / off[0] > all[0] / off[0] + 0.05, f("with the knob a sixteenth up the place is half heard: the note %.3f of what it was, against %.3f fully", part[0] / off[0], all[0] / off[0]));
	}
	// A pluck has its place too, and every note from the bottom to the top.
	bool fine = true;
	for (float pitch : {-4.f, -2.f, 0.f, 2.f, 4.f})
		for (float place : {0.05f, 0.4f, 1.f})
			for (float shape : {0.f, 0.5f, 1.f})
				for (float sampleRate : {44100.f, 192000.f}) {
					Resonator r;
					r.setSampleRate(sampleRate);
					Tone tone;
					tone.pitch = pitch;
					r.strike(1.f, shape, place);
					for (int i = 0; i < 30000; i++) {
						float y = r.process(0.f, tone);
						fine = fine && std::isfinite(y) && std::fabs(y) <= CEILING;
					}
					r.strike(1.f, shape, place); // and again on the ring
					for (int i = 0; i < 3000; i++) {
						float y = r.process(0.f, tone);
						fine = fine && std::isfinite(y) && std::fabs(y) <= CEILING;
					}
				}
	check(fine, "a thump, a click and a pluck, at any place, from C0 to C8, at 44.1 and 192 kHz: nothing but sound");
	{
		const std::vector<double> off = harmonicsAt(0.f, -1.f, 48000.f, 1.f), middle = harmonicsAt(1.f, -1.f, 48000.f, 1.f);
		check(middle[1] / off[1] < 0.1 && middle[3] / off[3] < 0.15, f("a pluck in the middle loses its even harmonics too (the second %.3f)", middle[1] / off[1]));
	}
	// Silence is still silence after it.
	{
		Resonator r;
		r.setSampleRate(48000.f);
		Tone tone;
		tone.pitch = -3.f;
		tone.decay = 0.f;
		r.strike(1.f, 0.5f, 1.f);
		for (int i = 0; i < 96000; i++)
			r.process(0.f, tone);
		check(r.asleep(), "and a short ring struck at a place still goes to sleep when it is over");
	}
}

// ---------------------------------------------------------------- NOTES

struct NoteBench {
	Bank bank;
	Controls c;
	float sampleRate = 48000.f;
	float left = 0.f, right = 0.f, most = 0.f;
	bool finite = true;

	NoteBench() {
		bank.setSampleRate(sampleRate);
		c.channels = 1;
		c.notes = true;
		c.trig = true;
		c.decay = 0.8f;
		c.mix = 1.f;
		c.chord = 0;
	}
	void run(int samples, float in = 0.f) {
		for (int i = 0; i < samples; i++) {
			bank.process(in, in, c, left, right);
			finite = finite && std::isfinite(left) && std::isfinite(right);
			most = std::max(most, std::max(std::fabs(left), std::fabs(right)));
		}
	}
	int play(float pitch, int samples = 4800, float strength = 1.f) {
		c.pitch[0] = pitch + c.tune;
		int k = bank.strikeNote(c, strength, 0.5f);
		run(samples);
		return k;
	}
	int awake() {
		int n = 0;
		for (int k = 0; k < MAX_RESONATORS; k++)
			n += !bank.resonators[k].asleep();
		return n;
	}
	// How big string k's ring is now: it is listened to by itself for a
	// while, with nothing dying away.
	float loud(int k) {
		Resonator copy = bank.resonators[k];
		Tone tone;
		tone.pitch = copy.pitchNow;
		tone.decay = 1.f;
		tone.damp = c.damp;
		float size = 0.f;
		for (int i = 0; i < 800; i++)
			size = std::max(size, std::fabs(copy.process(0.f, tone)));
		return size;
	}
	// How far string k is from a note, in cents, listened to by itself.
	double cents(int k, float pitch) {
		Resonator copy = bank.resonators[k];
		Tone tone;
		tone.pitch = pitch;
		tone.decay = c.decay;
		tone.damp = c.damp;
		std::vector<float> x(24000);
		for (int i = 0; i < 24000; i++)
			x[i] = copy.process(0.f, tone);
		return centsOff(x, 2000, 261.6256 * std::pow(2.0, (double) pitch), sampleRate, 20);
	}
};

TEST(notes_ring_over_each_other) {
	const float C3 = -1.f, E3 = -1.f + 4.f / 12.f, G3 = -1.f + 7.f / 12.f;
	check(Bank::count(NoteBench().c) == NOTE_STRINGS && NOTE_STRINGS == 8, "in NOTES, with one note at V/OCT, there are eight strings");
	{
		NoteBench b;
		int first = b.play(C3), second = b.play(E3), third = b.play(G3);
		check(first != second && second != third && first != third && b.awake() == 3, f("three notes one after another take three strings (%.0f, %.0f, %.0f)", first + 1, second + 1, third + 1));
		check(std::fabs(b.bank.resonators[first].pitchNow - C3) < 1e-5f && std::fabs(b.bank.resonators[second].pitchNow - E3) < 1e-5f && std::fabs(b.bank.resonators[third].pitchNow - G3) < 1e-5f,
			"and each keeps the pitch it was struck at");
		double a = b.cents(first, C3), e = b.cents(second, E3), g = b.cents(third, G3);
		check(std::fabs(a) < 1.0 && std::fabs(e) < 1.0 && std::fabs(g) < 1.0, f("in tune: %.3f, %.3f and %.3f cents off", a, e, g));
		check(b.bank.resonators[first].level > 0.05f && b.bank.resonators[second].level > 0.05f, "the first two are still ringing under the third");
		check(b.bank.current() == third, "and the last struck is the current one");

		// The same key again is the same string.
		int again = b.play(E3);
		check(again == second && b.awake() == 3 && b.bank.current() == second, "the same note again is struck on its own string");
	}
	{
		// With NOTES off the same three notes are what they were: every
		// string dragged to each new note.
		NoteBench b;
		b.c.notes = false;
		for (float pitch : {C3, E3, G3}) {
			b.c.pitch[0] = pitch;
			for (int k = 0; k < 3; k++)
				b.bank.strike(k, 1.f, 0.5f);
			b.run(4800);
		}
		check(Bank::count(b.c) == 3 && b.awake() == 3 && std::fabs(b.bank.resonators[0].pitchNow - G3) < 1e-5f && std::fabs(b.bank.resonators[1].pitchNow - G3) < 1e-5f && std::fabs(b.bank.resonators[2].pitchNow - G3) < 1e-5f,
			"with NOTES off it is as it was: three strings, all at the last note");
	}
	{
		// A ninth note, with all eight ringing, takes the quietest.
		NoteBench b;
		b.c.decay = 0.9f;
		for (int i = 0; i < 8; i++)
			b.play(-1.f + i / 12.f, 2400, i == 3 ? 0.2f : 1.f);
		int quietest = 0;
		for (int k = 1; k < 8; k++)
			if (b.bank.resonators[k].level < b.bank.resonators[quietest].level)
				quietest = k;
		check(b.awake() == 8, "eight notes ring on eight strings");
		int ninth = b.play(0.5f, 2400);
		check(ninth == quietest && quietest == 3 && b.awake() == 8 && std::fabs(b.bank.resonators[ninth].pitchNow - 0.5f) < 1e-5f, f("a ninth takes the quietest (string %.0f, the one struck softly)", quietest + 1));
		check(b.finite && b.most <= OUT_CEILING, f("and eight strings at once stay under the ceiling (%.2f)", b.most));
	}
	{
		// Notes that have died leave their string free: a slow line stays on one.
		NoteBench b;
		b.c.decay = 0.1f;
		int a = b.play(C3, 24000), e = b.play(E3, 24000), g = b.play(G3, 24000);
		check(a == e && e == g, "a line whose notes die before the next stays on one string");
	}
	{
		// The pitch may arrive after its trigger.
		NoteBench b;
		b.c.pitch[0] = C3;
		int k = b.bank.strikeNote(b.c, 1.f, 0.5f);
		b.run(10);
		b.c.pitch[0] = E3; // ten samples late
		b.run(4800);
		check(std::fabs(b.bank.resonators[k].pitchNow - E3) < 1e-5f, "a pitch that comes ten samples after its trigger is still that note's");
		b.c.pitch[0] = G3; // long after
		b.run(4800);
		check(std::fabs(b.bank.resonators[k].pitchNow - E3) < 1e-5f && std::fabs(b.cents(k, E3)) < 1.0, "and one that comes a tenth of a second after is the next note's: the string does not move");
	}
	{
		// With nothing to strike it, the one string follows V/OCT.
		NoteBench b;
		b.c.trig = false;
		b.c.pitch[0] = C3;
		b.c.bow = 0.5f;
		b.run(24000);
		check(b.awake() == 1 && std::fabs(b.bank.resonators[0].pitchNow - C3) < 1e-5f, "with nothing at TRIG one string is bowed, at V/OCT");
		b.c.pitch[0] = G3;
		b.run(24000);
		check(b.awake() == 1 && std::fabs(b.bank.resonators[0].pitchNow - G3) < 1e-5f, "and it follows V/OCT");
		// sound coming in goes to that one string too
		NoteBench in;
		in.c.trig = false;
		in.c.pitch[0] = C3;
		Rng noise;
		for (int i = 0; i < 4800; i++)
			in.run(1, 0.3f * noise.bipolar());
		NoteBench chord;
		chord.c.notes = false;
		chord.c.pitch[0] = C3;
		for (int i = 0; i < 4800; i++)
			chord.run(1, 0.3f * noise.bipolar());
		check(in.awake() == 1 && chord.awake() == 3, "sound coming in rings the one string, where the chord's three all ring");
	}
	{
		// Only the last struck is bowed, and hears what comes in.
		NoteBench b;
		b.c.decay = 0.3f;
		b.c.bow = 0.6f;
		int first = b.play(C3, 4800), second = b.play(G3, 96000);
		check(first != second && b.bank.resonators[second].level > 0.2f && b.bank.resonators[first].level < 0.01f, f("the bow stays with the string last struck (%.3f) and the one before dies away (%.4f)", b.bank.resonators[second].level, b.bank.resonators[first].level));
	}
	{
		// TUNE still moves strings that are ringing; DETUNE puts them out.
		NoteBench b;
		int first = b.play(C3), second = b.play(E3);
		b.c.tune = 2.f / 12.f;
		b.c.pitch[0] = E3 + b.c.tune;
		b.run(4800);
		check(std::fabs(b.bank.resonators[first].pitchNow - (C3 + 2.f / 12.f)) < 1e-5f && std::fabs(b.bank.resonators[second].pitchNow - (E3 + 2.f / 12.f)) < 1e-5f, "TUNE moves the strings that are ringing as well as the next");
		b.c.detune = 0.5f; // 25 cents
		b.run(4800);
		float off = b.bank.resonators[1].pitchNow - (b.bank.heldPitch(1) + b.c.tune);
		check(std::fabs(std::fabs(off) - 25.f / 1200.f) < 1e-5f && std::fabs(b.bank.resonators[0].pitchNow - (b.bank.heldPitch(0) + b.c.tune)) < 1e-6f, "DETUNE puts the strings after the first out of tune, sharp and flat by turns");
	}
	{
		// Into NOTES and out of it with strings ringing.
		NoteBench b;
		b.c.notes = false;
		b.c.chord = 4; // major
		b.c.pitch[0] = C3;
		for (int k = 0; k < 3; k++)
			b.bank.strike(k, 1.f, 0.5f);
		b.run(4800);
		b.c.notes = true;
		b.run(4800);
		check(std::fabs(b.bank.resonators[1].pitchNow - E3) < 1e-5f && std::fabs(b.bank.resonators[2].pitchNow - G3) < 1e-5f && b.awake() == 3, "switched to NOTES, a chord that is ringing stays where it is");
		for (int i = 0; i < 5; i++)
			b.play(i / 12.f, 2400);
		check(b.awake() == 8, "and new notes take the strings beside it");
		b.c.notes = false;
		b.c.pitch[0] = C3;
		b.run(96000);
		bool gone = true;
		for (int k = 3; k < 8; k++)
			gone = gone && b.bank.resonators[k].asleep();
		check(gone && std::fabs(b.bank.resonators[1].pitchNow - E3) < 1e-5f, "switched back, the strings that are not the chord's ring out and the three go to the chord");
	}
	{
		// How loud a note is beside a chord.
		NoteBench note, chord;
		note.play(C3, 24000);
		chord.c.notes = false;
		chord.c.chord = 2;
		chord.c.pitch[0] = C3;
		for (int k = 0; k < 3; k++)
			chord.bank.strike(k, 1.f, 0.5f);
		chord.run(24000);
		check(note.most > 0.3f * chord.most && note.most < chord.most, f("one note peaks at %.3f where a chord of fifths peaks at %.3f", note.most, chord.most));
	}
}

TEST(notes_are_damped) {
	const float C3 = -1.f;
	check(std::fabs(decaySeconds(dampedDecay()) - DAMPED_SECONDS) < 1e-4f, f("a damped string falls 60 dB in %.2f s", decaySeconds(dampedDecay())));
	{
		NoteBench b, open;
		int k = b.play(C3, 12000);
		open.play(C3, 12000);
		float before = b.loud(k);
		b.bank.damp(k);
		b.run(3600); // half the damped time: 30 dB
		open.run(3600);
		float half = b.loud(k);
		b.run(6000);
		open.run(6000);
		float after = b.loud(k), undamped = open.loud(k);
		double fall = 20.0 * std::log10(half / before);
		check(b.bank.isDamped(k) && fall < -22.0 && fall > -38.0, f("a damper on a ringing string: %.1f dB down in 75 ms", fall));
		check(after < 0.002f * before && undamped > 0.5f * before, f("in a fifth of a second it is gone (%.5f of what it was) where the open string is at %.2f", after / before, undamped / before));
		b.run(24000);
		check(b.bank.resonators[k].asleep(), "and then it sleeps");

		// Struck again, the damper is off.
		int again = b.play(C3, 12000);
		check(!b.bank.isDamped(again) && b.loud(again) > 0.5f * before, f("struck again, the damper is lifted (%.2f of what it was a quarter of a second on)", b.loud(again) / before));
	}
	{
		// DECAY shorter than the damper: the damper changes nothing.
		NoteBench a, b;
		a.c.decay = b.c.decay = 0.05f;
		int k = a.play(C3, 1200);
		b.play(C3, 1200);
		a.bank.damp(k);
		a.run(1200);
		b.run(1200);
		check(a.loud(k) == b.loud(k) && a.left == b.left, "a string whose DECAY is shorter than the damper's is not made longer by it");
	}
	{
		// One for each channel, with several notes at V/OCT.
		NoteBench b;
		b.c.channels = 3;
		b.c.pitch[0] = C3;
		b.c.pitch[1] = C3 + 4.f / 12.f;
		b.c.pitch[2] = C3 + 7.f / 12.f;
		for (int k = 0; k < 3; k++)
			b.bank.strike(k, 1.f, 0.5f);
		b.run(12000);
		b.bank.damp(1);
		b.run(12000);
		check(Bank::count(b.c) == 3 && b.loud(1) < 0.001f && b.loud(0) > 0.05f && b.loud(2) > 0.05f, f("with a chord at V/OCT each string has its own damper: the second is stopped (%.5f) and the others ring on (%.3f, %.3f)", b.loud(1), b.loud(0), b.loud(2)));
		// and with NOTES off there are no dampers at all
		NoteBench off;
		off.c.notes = false;
		off.c.channels = 3;
		for (int k = 0; k < 3; k++) {
			off.c.pitch[k] = b.c.pitch[k];
			off.bank.strike(k, 1.f, 0.5f);
		}
		off.run(12000);
		off.bank.damp(1);
		off.run(12000);
		check(!off.bank.isDamped(1) && off.loud(1) > 0.05f, f("with NOTES off nothing is damped (%.3f)", off.loud(1)));
	}
	{
		// Anything at all.
		NoteBench b;
		Rng dice;
		dice.seed(77u);
		for (int round = 0; round < 4000; round++) {
			float roll = 0.5f + 0.5f * dice.bipolar();
			b.c.notes = dice.bipolar() > -0.8f;
			b.c.channels = roll < 0.7f ? 1 : 1 + (int) (8.f * (0.5f + 0.5f * dice.bipolar()));
			b.c.trig = dice.bipolar() > -0.5f;
			b.c.place = std::max(0.f, dice.bipolar());
			b.c.decay = 0.5f + 0.5f * dice.bipolar();
			b.c.bow = std::max(0.f, dice.bipolar() - 0.5f);
			b.c.tune = 3.f * dice.bipolar();
			for (int k = 0; k < 8; k++)
				b.c.pitch[k] = 6.f * dice.bipolar();
			if (dice.bipolar() > 0.f)
				b.bank.strikeNote(b.c, 0.5f + 0.5f * dice.bipolar(), 0.5f + 0.5f * dice.bipolar());
			if (dice.bipolar() > 0.f)
				b.bank.strike((int) (4.f + 4.f * dice.bipolar()), 1.f, 0.5f + 0.5f * dice.bipolar(), b.c.place);
			if (dice.bipolar() > 0.f)
				b.bank.damp((int) (4.f + 5.f * dice.bipolar()));
			b.run(1 + (int) (300.f * (0.5f + 0.5f * dice.bipolar())), 0.2f * dice.bipolar());
		}
		check(b.finite && b.most <= OUT_CEILING + 1.f, f("four thousand rounds of notes, chords, dampers and places at random: nothing but sound, never over %.2f", b.most));
	}
}

// ---------------------------------------------------------------- main

int main() {
	RUN(mappings);
	RUN(shapes);
	RUN(measure_is_honest);
	RUN(pitch_tracks);
	RUN(pitch_between);
	RUN(harmonics_in_tune);
	RUN(nothing_under_the_note);
	RUN(pitch_glides);
	RUN(decay_is_a_time);
	RUN(kept_for_ever);
	RUN(never_grows);
	RUN(silence);
	RUN(strike);
	RUN(damp_dulls);
	RUN(drive_and_rust);
	RUN(hold);
	RUN(bank_chords);
	RUN(bank_plays_chords);
	RUN(bank_polyphonic);
	RUN(bank_mix_and_stereo);
	RUN(bank_resonates_input);
	RUN(bank_survives_anything);
	RUN(overtones);
	RUN(bow);
	RUN(prepared);
	RUN(short_low_rings);
	RUN(place);
	RUN(notes_ring_over_each_other);
	RUN(notes_are_damped);
	return report();
}
