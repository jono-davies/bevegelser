// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for the Hearm Expander's voices (src/drum/HearmVoices). `test_hearmvoices -v` also prints how loud each is.
#include "../src/drum/HearmVoices.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
using namespace hearm;

static int checks = 0, failures = 0;
static void check(bool ok, const std::string& what) {
	checks++;
	if (!ok) {
		failures++;
		std::printf("FAIL  %s\n", what.c_str());
	}
}
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }
static std::string string_f(const char* format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof text, format, args);
	va_end(args);
	return text;
}

static const float SR = 48000.f;
typedef std::vector<float> Wave;

// The settings a plain version of the voice has.
static Settings rest(int kind) {
	Settings s;
	const float* r = extraRest(kind);
	s.decay = r[0];
	s.a = r[1];
	s.b = r[2];
	s.c = r[3];
	s.level = 0.8f;
	return s;
}

// A sound for SAMPLE to play: a second of a 300 Hz sine that dies away.
static const Wave& tone() {
	static Wave w;
	if (w.empty()) {
		w.resize(48000);
		for (size_t i = 0; i < w.size(); i++)
			w[i] = 0.9f * std::sin(6.2831853f * 300.f * i / 48000.f) * std::exp(-(float) i / 20000.f);
	}
	return w;
}

static std::unique_ptr<ExtraVoice> make(int kind, uint32_t seed = 4321u) {
	std::unique_ptr<ExtraVoice> v(new ExtraVoice);
	v->kind = kind;
	v->rng.seed(seed);
	v->bed = false;
	if (kind == SAMPLE) {
		v->sample = tone().data();
		v->frames = tone().size();
		v->fileRate = 48000.f;
	}
	return v;
}

// One hit, from the trigger, until the voice is over or `seconds` have gone.
static Wave hit(int kind, const Settings& s, float seconds, float accent = 1.f, uint32_t seed = 4321u, float sr = SR, bool whole = false) {
	std::unique_ptr<ExtraVoice> v = make(kind, seed);
	v->trigger(accent, s);
	Wave out;
	out.reserve((size_t) (seconds * sr));
	for (size_t i = 0; i < (size_t) (seconds * sr); i++) {
		out.push_back(v->process(s, sr));
		if (!whole && !v->sounding())
			break;
	}
	return out;
}
static float peak(const Wave& x) {
	float p = 0;
	for (float v : x) p = std::max(p, std::fabs(v));
	return p;
}
static bool finite(const Wave& x) {
	for (float v : x) if (!std::isfinite(v)) return false;
	return true;
}
static float rms(const Wave& x, float fromS = 0.f, float toS = 1e9f, float sr = SR) {
	size_t from = std::min(x.size(), (size_t) (fromS * sr)), to = std::min(x.size(), (size_t) std::min(toS * sr, 4e9f));
	double s = 0;
	for (size_t i = from; i < to; i++) s += (double) x[i] * x[i];
	return to > from ? (float) std::sqrt(s / (to - from)) : 0.f;
}
// Seconds to the first and the last sample louder than a hundredth of the loudest.
static float firstSound(const Wave& x, float sr = SR) {
	const float p = peak(x);
	for (size_t i = 0; i < x.size(); i++) if (std::fabs(x[i]) > 0.01f * p) return i / sr;
	return 1e9f;
}
static float lastSound(const Wave& x, float sr = SR) {
	const float p = peak(x);
	for (size_t i = x.size(); i > 0; i--) if (std::fabs(x[i - 1]) > 0.01f * p) return (i - 1) / sr;
	return 0.f;
}
// How much of one frequency there is between two times.
static float tone(const Wave& x, float hz, float fromS = 0.f, float toS = 1e9f, float sr = SR) {
	size_t from = std::min(x.size(), (size_t) (fromS * sr)), to = std::min(x.size(), (size_t) std::min(toS * sr, 4e9f));
	double re = 0, im = 0;
	for (size_t i = from; i < to; i++) {
		const double ph = 6.283185307179586 * hz * i / sr;
		re += x[i] * std::cos(ph);
		im += x[i] * std::sin(ph);
	}
	return to > from ? (float) (std::sqrt(re * re + im * im) / (to - from)) : 0.f;
}
// Upward crossings of nothing a second: a rough pitch for a plain sound, and a measure of brightness for a noisy one.
static float crossings(const Wave& x, float fromS = 0.f, float toS = 1e9f, float sr = SR) {
	size_t from = std::min(x.size(), (size_t) (fromS * sr)), to = std::min(x.size(), (size_t) std::min(toS * sr, 4e9f));
	int n = 0;
	for (size_t i = from + 1; i < to; i++) if (x[i - 1] <= 0.f && x[i] > 0.f) n++;
	return to > from + 1 ? n * sr / (to - from) : 0.f;
}
// How bright it is: how fast it moves from sample to sample, for its size.
static float brightness(const Wave& x, float fromS = 0.f, float toS = 1e9f, float sr = SR) {
	size_t from = std::min(x.size(), (size_t) (fromS * sr)), to = std::min(x.size(), (size_t) std::min(toS * sr, 4e9f));
	double moved = 0, size = 0;
	for (size_t i = from + 1; i < to; i++) { moved += (double) (x[i] - x[i - 1]) * (x[i] - x[i - 1]); size += (double) x[i] * x[i]; }
	return size > 0 ? (float) std::sqrt(moved / size) : 0.f;
}
// Where in time the sound's weight lies, in seconds.
static float middle(const Wave& x, float sr = SR) {
	double sum = 0, at = 0;
	for (size_t i = 0; i < x.size(); i++) { sum += (double) x[i] * x[i]; at += (double) x[i] * x[i] * i; }
	return sum > 0 ? (float) (at / sum / sr) : 0.f;
}
// Separate bursts of sound: how many times it comes up from quiet.
static int bursts(const Wave& x, float quiet, float gapS, float sr = SR) {
	int n = 0, since = (int) (gapS * sr);
	for (float v : x) {
		if (std::fabs(v) > quiet) {
			if (since >= (int) (gapS * sr)) n++;
			since = 0;
		}
		else since++;
	}
	return n;
}

static void testNames() {
	check(NUM_EXTRAS == 8, "there are eight voices");
	for (int k = 0; k < NUM_EXTRAS; k++) {
		check(std::strlen(extraName(k)) > 0 && std::strlen(extraName(k)) <= 6, string_f("voice %d has a name of six letters or fewer", k));
		for (int c = 0; c < 3; c++) {
			check(std::strlen(extraControl(k, c)) > 0 && std::strlen(extraControl(k, c)) <= 6, string_f("%s knob %d has a name that fits", extraName(k), c));
			check(std::strlen(extraControlSays(k, c)) > 10, string_f("%s knob %d says what it does", extraName(k), c));
		}
		check(extraDecaySeconds(k, 1.f) > 10.f * extraDecaySeconds(k, 0.f), string_f("%s: DECAY has a wide range", extraName(k)));
		check(extraSagCost(k) > 0.f && extraSagCost(k) <= 0.35f, string_f("%s draws on the supply", extraName(k)));
		check(extraEffect(k) == (k >= BOX ? AGE : RUSTS), string_f("%s starts with the right effect on its RUST knob", extraName(k)));
	}
	check(std::string(extraName(STRUCK)) == "Struck" && std::string(extraName(SAMPLE)) == "Sample", "the first and last names");
	check(near(extraDecaySeconds(STRUCK, 0.f), 0.04f, 1e-4f) && near(extraDecaySeconds(STRUCK, 1.f), 12.f, 1e-2f), "STRUCK rings from 40 ms to 12 s");
	check(near(extraTuneSpan(MOTOR) * 2.f, std::log2(10.f), 1e-4f) && extraTuneSpan(STRUCK) == 1.f, "MOTOR's knob covers a tenth to ten times; the others are 1 V/oct");
}

// What every voice must do.
static void testAll() {
	for (int k = 0; k < NUM_EXTRAS; k++) {
		const std::string name = extraName(k);
		Settings s = rest(k);
		{
			std::unique_ptr<ExtraVoice> v = make(k);
			float most = 0;
			for (int i = 0; i < 4800; i++) most = std::max(most, std::fabs(v->process(s, SR)));
			check(most == 0.f && !v->sounding(), name + ": silent before a hit");
		}
		Wave x = hit(k, s, 20.f);
		check(finite(x), name + ": a hit is finite");
		check(peak(x) > 0.5f, name + string_f(": a hit is heard (%.2f V)", peak(x)));
		check(peak(x) <= levelVolts(s.level) * 1.02f, name + string_f(": within its level (%.2f V of %.2f)", peak(x), levelVolts(s.level)));
		check(x.size() < (size_t) (19.f * SR), name + ": the hit ends");
		{
			std::unique_ptr<ExtraVoice> v = make(k);
			v->trigger(1.f, s);
			for (int i = 0; i < (int) (20.f * SR) && v->sounding(); i++) v->process(s, SR);
			float most = 0;
			for (int i = 0; i < 4800; i++) most = std::max(most, std::fabs(v->process(s, SR)));
			check(most == 0.f, name + ": silent once it is over");
		}
		// softer is quieter
		check(peak(hit(k, s, 20.f, 0.25f)) < 0.7f * peak(x), name + ": a soft hit is quieter");
		// DECAY
		Settings shorter = s, longer = s;
		shorter.decay = 0.15f;
		longer.decay = 0.8f;
		check(lastSound(hit(k, longer, 30.f)) > 1.5f * lastSound(hit(k, shorter, 30.f)), name + ": more DECAY is longer");
		// LEVEL
		Settings quiet = s;
		quiet.level = 0.4f;
		check(near(peak(hit(k, quiet, 20.f)) / peak(x), 0.25f, 0.02f), name + ": LEVEL sets its size");
		// CHOKE
		{
			std::unique_ptr<ExtraVoice> v = make(k);
			Settings held = s;
			held.decay = 0.9f;
			v->trigger(1.f, held);
			for (int i = 0; i < 960; i++) v->process(held, SR);
			v->choke();
			float most = 0;
			for (int i = 0; i < 4800; i++) {
				float y = v->process(held, SR);
				if (i >= 288) most = std::max(most, std::fabs(y));
			}
			check(most < 0.01f, name + string_f(": silent 6 ms after a choke (%.4f V)", most));
		}
		// other sample rates
		for (float sr : {44100.f, 96000.f}) {
			Wave y = hit(k, s, 20.f, 1.f, 4321u, sr);
			check(finite(y) && peak(y) > 0.4f * peak(x) && peak(y) <= levelVolts(s.level) * 1.02f, name + string_f(": sound at %.0f Hz (%.2f V)", sr, peak(y)));
		}
		// every corner of its three knobs, and of tune and decay
		bool ok = true;
		for (int corner = 0; corner < 32 && ok; corner++) {
			Settings c = s;
			c.a = corner & 1 ? 1.f : 0.f;
			c.b = corner & 2 ? 1.f : 0.f;
			c.c = corner & 4 ? 1.f : 0.f;
			c.tune = corner & 8 ? 3.f : -3.f;
			c.decay = corner & 16 ? 1.f : 0.f;
			c.drive = 1.f;
			Wave y = hit(k, c, 3.f, 1.f, 4321u, SR, true);
			ok = finite(y) && peak(y) <= levelVolts(c.level) * 1.02f;
		}
		check(ok, name + ": finite and within its level at every corner");
		// with an effect that rings on, it still ends
		Settings aged = s;
		aged.rust = 0.7f;
		aged.effect = AGE;
		Wave z = hit(k, aged, 30.f);
		check(finite(z) && z.size() < (size_t) (29.f * SR) && peak(z) > 0.2f, name + ": with AGE it sounds and ends");
		aged.effect = RUSTS;
		check(finite(hit(k, aged, 30.f)), name + ": with RUST it is finite");
	}
}

static void testStruck() {
	float r[STRUCK_MODES];
	struckRatios(0.f, r);
	check(near(r[0], 1.f, 1e-4f) && near(r[1], 2.757f, 2e-3f) && near(r[2], 5.404f, 2e-3f) && near(r[3], 8.933f, 2e-3f), "STRUCK: a bar's modes");
	struckRatios(0.5f, r);
	check(near(r[1], 1.5933f, 1e-3f) && near(r[3], 2.2954f, 1e-3f), "STRUCK: a skin's modes");
	struckRatios(1.f, r);
	check(near(r[1], 2.1153f, 2e-3f) && near(r[3], 3.974f, 3e-3f) && near(r[4], 4.f, 3e-3f) && near(r[7], 6.576f, 4e-3f),
	      "STRUCK: a plate's modes, two of them close together");
	struckRatios(0.25f, r);
	check(r[1] > 1.5933f && r[1] < 2.757f, "STRUCK: between bar and skin the modes lie between");

	Settings s = rest(STRUCK);
	s.a = 1.f; // metal
	s.b = 0.f; // bar
	s.c = 0.5f;
	s.decay = 0.6f;
	Wave x = hit(STRUCK, s, 2.f, 1.f, 1u, SR, true);
	bool there = true;
	for (float m : {1.f, 2.757f, 5.404f, 8.933f}) {
		const float on = tone(x, 110.f * m, 0.05f, 0.55f), off = tone(x, 110.f * m * 1.13f, 0.05f, 0.55f);
		there = there && on > 6.f * off;
	}
	check(there, "STRUCK: its modes are where a bar's are");
	// TUNE
	Settings up = s;
	up.tune = 1.f;
	Wave y = hit(STRUCK, up, 2.f, 1.f, 1u, SR, true);
	check(tone(y, 220.f, 0.05f, 0.55f) > 6.f * tone(y, 110.f, 0.05f, 0.55f) && tone(x, 110.f, 0.05f, 0.55f) > 6.f * tone(x, 220.f, 0.05f, 0.55f),
	      "STRUCK: a volt at TUNE is an octave");
	// STUFF: in wood the higher modes are gone at once
	Settings wood = s;
	wood.a = 0.f;
	Wave w = hit(STRUCK, wood, 2.f, 1.f, 1u, SR, true);
	const float metalHigh = tone(x, 110.f * 5.404f, 0.1f, 0.3f) / tone(x, 110.f, 0.1f, 0.3f);
	const float woodHigh = tone(w, 110.f * 5.404f, 0.1f, 0.3f) / tone(w, 110.f, 0.1f, 0.3f);
	check(woodHigh < 0.05f * metalHigh, string_f("STRUCK: wood loses its higher modes, metal keeps them (%.4f, %.4f)", woodHigh, metalHigh));
	// BLOW: felt hardly starts the higher modes
	Settings felt = s, hammer = s;
	felt.c = 0.f;
	hammer.c = 0.5f;
	Wave f = hit(STRUCK, felt, 1.f, 1.f, 1u, SR, true), h = hit(STRUCK, hammer, 1.f, 1.f, 1u, SR, true);
	check(tone(f, 110.f * 5.404f, 0.f, 0.2f) / tone(f, 110.f, 0.f, 0.2f) < 0.3f * tone(h, 110.f * 5.404f, 0.f, 0.2f) / tone(h, 110.f, 0.f, 0.2f),
	      "STRUCK: felt starts the higher modes less than a hammer");
	// and a hard blow bends it: there is sound above its pitch at first that a plain blow has not got
	Settings hard = s;
	hard.c = 1.f;
	Wave b = hit(STRUCK, hard, 1.f, 1.f, 1u, SR, true);
	check(tone(b, 135.f, 0.f, 0.06f) / tone(b, 110.f, 0.3f, 0.6f) > 3.f * tone(h, 135.f, 0.f, 0.06f) / tone(h, 110.f, 0.3f, 0.6f),
	      "STRUCK: a hard blow starts sharp and settles");
	check(tone(b, 110.f, 0.5f, 0.9f) > 4.f * tone(b, 135.f, 0.5f, 0.9f), "STRUCK: and it settles on its own pitch");
}

static void testGrit() {
	check(gritGrains(0.f) == 3 && gritGrains(1.f) == 400 && gritGrains(0.5f) > 20 && gritGrains(0.5f) < 60, "GRIT: 3 grains to 400");
	Settings s = rest(GRIT);
	check(hit(GRIT, s, 5.f, 1.f, 7u) == hit(GRIT, s, 5.f, 1.f, 7u), "GRIT: the same dice give the same hit");
	check(hit(GRIT, s, 5.f, 1.f, 7u) != hit(GRIT, s, 5.f, 1.f, 8u), "GRIT: other dice give another");
	Settings thin = s, thick = s;
	thin.a = 0.1f;
	thick.a = 0.9f;
	thin.decay = thick.decay = 0.6f;
	check(rms(hit(GRIT, thick, 5.f, 1.f, 7u, SR, true)) > 2.f * rms(hit(GRIT, thin, 5.f, 1.f, 7u, SR, true)), "GRIT: THICK is more grains");
	check(bursts(hit(GRIT, thin, 5.f, 1.f, 7u, SR, true), 0.05f, 0.004f) >= 3, "GRIT: thin, the grains are heard one by one");
	// FALL
	Settings early = s, even = s, late = s;
	early.decay = even.decay = late.decay = 0.7f; // about 0.9 s
	early.a = even.a = late.a = 0.8f;
	early.c = 0.f;
	even.c = 0.5f;
	late.c = 1.f;
	const float span = extraDecaySeconds(GRIT, 0.7f);
	const float me = middle(hit(GRIT, early, 5.f, 1.f, 7u)), mv = middle(hit(GRIT, even, 5.f, 1.f, 7u)), ml = middle(hit(GRIT, late, 5.f, 1.f, 7u));
	check(me < 0.2f * span && near(mv, 0.5f * span, 0.12f * span) && ml > 0.75f * span,
	      string_f("GRIT: FALL puts the grains early, evenly or late (%.2f, %.2f, %.2f of %.2f s)", me, mv, ml, span));
	check(firstSound(hit(GRIT, late, 5.f, 1.f, 7u)) < 0.002f, "GRIT: however they fall, the first grain is on the trigger");
	// GRAIN
	Settings click = s, ping = s;
	click.a = ping.a = 0.f; // three grains
	click.decay = ping.decay = 0.f;
	click.b = 0.f;
	ping.b = 1.f;
	check(lastSound(hit(GRIT, ping, 5.f, 1.f, 7u)) > 4.f * lastSound(hit(GRIT, click, 5.f, 1.f, 7u)), "GRIT: a ping rings on, a click does not");
	// TUNE moves the grains' pitch
	Settings low = ping, high = ping;
	low.tune = -1.f;
	high.tune = 1.f;
	check(crossings(hit(GRIT, high, 5.f, 1.f, 7u)) > 2.5f * crossings(hit(GRIT, low, 5.f, 1.f, 7u)), "GRIT: TUNE moves the grains' pitch");
}

static void testArc() {
	Settings s = rest(ARC);
	s.a = s.b = s.c = 0.f;
	s.decay = 0.7f;
	Wave x = hit(ARC, s, 2.f);
	check(near(crossings(x, 0.05f, 0.45f), 50.f, 3.f), string_f("ARC: the hum is at 50 Hz (%.1f)", crossings(x, 0.05f, 0.45f)));
	Settings up = s;
	up.tune = 1.f;
	check(near(crossings(hit(ARC, up, 2.f), 0.05f, 0.45f), 100.f, 5.f), "ARC: a volt at TUNE is an octave");
	check(tone(x, 50.f, 0.f, 0.4f) > 20.f * tone(x, 100.f, 0.f, 0.4f), "ARC: with BUZZ at nothing it is a sine");
	Settings folded = s;
	folded.a = 0.5f;
	Wave f = hit(ARC, folded, 2.f);
	check(tone(f, 100.f, 0.f, 0.4f) > 20.f * tone(f, 50.f, 0.f, 0.4f), "ARC: BUZZ halfway is the hum folded, an octave up");
	Settings hard = s;
	hard.a = 1.f;
	Wave h = hit(ARC, hard, 2.f);
	auto above = [](const Wave& w) {
		float sum = 0;
		for (float hz = 300.f; hz <= 1000.f; hz += 100.f) sum += tone(w, hz, 0.f, 0.4f);
		return sum / tone(w, 100.f, 0.f, 0.4f);
	};
	check(above(h) > 3.f * above(f), string_f("ARC: BUZZ at full has far more above it (%.3f, %.3f)", above(h), above(f)));
	// SPARK
	Settings sparks = s;
	sparks.b = 0.8f;
	Wave p = hit(ARC, sparks, 2.f, 1.f, 5u);
	check(tone(p, 4000.f, 0.f, 0.3f) + tone(p, 5500.f, 0.f, 0.3f) > 50.f * (tone(x, 4000.f, 0.f, 0.3f) + tone(x, 5500.f, 0.f, 0.3f)), "ARC: SPARK puts crackle high up");
	check(p == hit(ARC, sparks, 2.f, 1.f, 5u) && p != hit(ARC, sparks, 2.f, 1.f, 6u), "ARC: the same dice give the same sparks");
	// FLICK
	Settings steady = s, ragged = s;
	steady.tune = ragged.tune = 2.f; // 200 Hz, so a gap is not a zero of the hum
	steady.a = ragged.a = 1.f;
	ragged.c = 1.f;
	Wave a = hit(ARC, steady, 0.5f, 1.f, 5u, SR, true), b = hit(ARC, ragged, 0.5f, 1.f, 5u, SR, true);
	check(bursts(a, 0.05f, 0.006f) == 1, "ARC: with FLICK at nothing it burns steadily");
	check(bursts(b, 0.05f, 0.006f) >= 4, string_f("ARC: with FLICK up it catches and lets go (%d times)", bursts(b, 0.05f, 0.006f)));
	check(firstSound(b) < 0.003f, "ARC: it is alight at the trigger whatever FLICK says");
}

static void testMotor() {
	check(motorSpeed(0.f, 0.f) == 1.f && motorSpeed(0.f, 1.f) == 0.f && motorSpeed(0.5f, 0.3f) == 1.f && motorSpeed(1.f, 0.f) == 0.f && motorSpeed(1.f, 1.f) == 1.f,
	      "MOTOR: RUN runs down, holds or spins up");
	Settings s = rest(MOTOR);
	s.a = 0.5f; // holds
	s.b = 0.f;  // ticks
	s.c = 0.f;
	s.decay = extraDecaySeconds(MOTOR, 0.f) > 0 ? 0.6304f : 0.f; // about one second
	const float length = extraDecaySeconds(MOTOR, s.decay);
	Wave x = hit(MOTOR, s, 3.f);
	const int pulses = bursts(x, 0.3f, 0.004f);
	check(near((float) pulses, 40.f * length, 3.f), string_f("MOTOR: at rest, 40 pulses a second (%d in %.2f s)", pulses, length));
	Settings fast = s;
	fast.tune = 1.f;
	check(near((float) bursts(hit(MOTOR, fast, 3.f), 0.3f, 0.004f), 80.f * length, 5.f), "MOTOR: a volt doubles its speed");
	Settings down = s, up = s;
	down.a = 0.f;
	up.a = 1.f;
	Wave d = hit(MOTOR, down, 3.f), u = hit(MOTOR, up, 3.f);
	Wave d1(d.begin(), d.begin() + d.size() / 2), d2(d.begin() + d.size() / 2, d.end()), u1(u.begin(), u.begin() + u.size() / 2), u2(u.begin() + u.size() / 2, u.end());
	check(bursts(d1, 0.3f, 0.004f) > 3 * bursts(d2, 0.3f, 0.004f), "MOTOR: RUN to the left runs down");
	check(bursts(u2, 0.3f, 0.004f) > 3 * bursts(u1, 0.3f, 0.004f), "MOTOR: RUN to the right spins up");
	check(firstSound(u) < 0.002f, "MOTOR: even from a standstill the first pulse is on the trigger");
	// TEETH
	Settings ragged = s;
	ragged.c = 1.f;
	Wave r = hit(MOTOR, ragged, 3.f);
	check(bursts(r, 0.3f, 0.004f) < pulses * 3 / 4, string_f("MOTOR: TEETH takes pulses away (%d of %d)", bursts(r, 0.3f, 0.004f), pulses));
	check(r == hit(MOTOR, ragged, 3.f, 1.f, 99u), "MOTOR: the same teeth are missing every time");
	// AIR
	Settings knock = s, air = s;
	knock.b = 0.5f;
	air.b = 1.f;
	Wave k = hit(MOTOR, knock, 3.f), a = hit(MOTOR, air, 3.f);
	check(crossings(k, 0.1f, 0.9f) < 0.2f * crossings(x, 0.1f, 0.9f), "MOTOR: a knock is far lower than a tick");
	check(peak(a) > 0.5f && rms(a, 0.1f, 0.9f) > 0.05f, "MOTOR: AIR at full is a breath for each pulse");
}

static void testBox() {
	check(boxKind(0.f) == RIM && boxKind(0.17f) == CLAVE && boxKind(0.34f) == COWBELL && boxKind(0.5f) == TAMBOURINE && boxKind(0.67f) == GUIRO
	      && boxKind(0.84f) == MARACAS && boxKind(1.f) == MARACAS, "BOX: six sounds along KIND");
	Settings s = rest(BOX);
	s.b = 1.f; // bright
	s.c = 1.f; // all ring
	s.decay = 0.7f;
	auto of = [&](int box) {
		Settings t = s;
		t.a = (box + 0.5f) / NUM_BOX;
		return t;
	};
	Wave clave = hit(BOX, of(CLAVE), 3.f);
	check(near(crossings(clave, 0.005f, 0.1f), 2500.f, 60.f), string_f("BOX: the clave is at 2.5 kHz (%.0f)", crossings(clave, 0.005f, 0.1f)));
	Settings up = of(CLAVE);
	up.tune = -1.f;
	check(near(crossings(hit(BOX, up, 3.f), 0.005f, 0.1f), 1250.f, 40.f), "BOX: a volt at TUNE is an octave");
	Wave bell = hit(BOX, of(COWBELL), 3.f);
	check(tone(bell, 540.f, 0.f, 0.2f) > 4.f * tone(bell, 660.f, 0.f, 0.2f) && tone(bell, 800.f, 0.f, 0.2f) > 4.f * tone(bell, 660.f, 0.f, 0.2f),
	      "BOX: the cowbell is two squares, at 540 and 800 Hz");
	Wave rim = hit(BOX, of(RIM), 3.f);
	check(tone(rim, 455.f, 0.f, 0.1f) > 5.f * tone(rim, 800.f, 0.f, 0.1f) && tone(rim, 1667.f, 0.f, 0.1f) > 5.f * tone(rim, 1100.f, 0.f, 0.1f), "BOX: the rim rings at two pitches");
	Wave tamb = hit(BOX, of(TAMBOURINE), 3.f), shake = hit(BOX, of(MARACAS), 3.f), scrape = hit(BOX, of(GUIRO), 3.f);
	check(crossings(tamb, 0.f, 0.1f) > 5000.f && crossings(shake, 0.02f, 0.1f) > 3500.f, "BOX: tambourine and maracas are bright noise");
	// the tambourine is struck three times: its loudness comes up again twice
	{
		float loud[40];
		for (int i = 0; i < 40; i++) loud[i] = rms(tamb, i * 0.001f, (i + 1) * 0.001f);
		check(loud[13] > 1.2f * loud[10] && loud[25] > 1.2f * loud[22], "BOX: the tambourine's jingles are struck three times");
	}
	check(rms(shake, 0.f, 0.002f) < 0.3f * rms(shake, 0.01f, 0.014f) && rms(tamb, 0.f, 0.002f) > 0.5f * rms(tamb, 0.01f, 0.012f), "BOX: maracas have a soft front, a tambourine has not");
	{
		const float whole = extraDecaySeconds(BOX, 0.7f);
		Wave first(scrape.begin(), scrape.begin() + (size_t) (0.5f * whole * SR)), second(scrape.begin() + (size_t) (0.5f * whole * SR), scrape.begin() + (size_t) (whole * SR));
		check(bursts(second, 0.15f, 0.002f) > bursts(first, 0.15f, 0.002f) + 3, "BOX: the guiro's ticks speed up");
	}
	// TONE and BODY
	Settings dull = of(TAMBOURINE);
	dull.b = 0.f;
	check(crossings(hit(BOX, dull, 3.f), 0.f, 0.1f) < 0.9f * crossings(tamb, 0.f, 0.1f) && rms(hit(BOX, dull, 3.f)) < 0.8f * rms(tamb), "BOX: TONE down is duller");
	Settings clicky = of(CLAVE);
	clicky.c = 0.f;
	Wave c = hit(BOX, clicky, 3.f, 1.f, 4321u, SR, true);
	check(rms(c, 0.02f, 0.06f) / rms(c, 0.f, 0.002f) < 0.5f * rms(clave, 0.02f, 0.06f) / rms(clave, 0.f, 0.002f), "BOX: BODY down is more click and less ring");
}

static void testDust() {
	Settings s = rest(DUST);
	s.b = 0.f;
	// RING and TUNE
	Settings ping = s;
	ping.a = 1.f;
	ping.decay = 0.8f;
	Wave p = hit(DUST, ping, 5.f);
	check(near(crossings(p, 0.005f, 0.1f), 2000.f, 40.f), string_f("DUST: a ping is at 2 kHz (%.0f)", crossings(p, 0.005f, 0.1f)));
	Settings up = ping;
	up.tune = 1.f;
	check(near(crossings(hit(DUST, up, 5.f), 0.005f, 0.1f), 4000.f, 80.f), "DUST: a volt at TUNE is an octave");
	Settings bare = ping;
	bare.a = 0.f;
	check(lastSound(hit(DUST, bare, 5.f)) < 0.004f && lastSound(p) > 0.1f, "DUST: RING takes a bare click to a ping");
	// the bed
	Settings bedded = s;
	bedded.b = 0.7f;
	bedded.c = 0.5f;
	{
		std::unique_ptr<ExtraVoice> v = make(DUST);
		v->bed = true;
		Wave x;
		for (int i = 0; i < 96000; i++) x.push_back(v->process(bedded, SR));
		check(rms(x) > 0.01f && finite(x), string_f("DUST: the bed sounds without a trigger (%.3f V)", rms(x)));
		check(!v->sounding(), "DUST: the bed is not a hit");
		v->bed = false;
		float most = 0;
		for (int i = 0; i < 4800; i++) most = std::max(most, std::fabs(v->process(bedded, SR)));
		check(most == 0.f, "DUST: with the bed not allowed, it is silent");
		v->bed = true;
		Settings none = bedded;
		none.b = 0.f;
		most = 0;
		for (int i = 0; i < 4800; i++) most = std::max(most, std::fabs(v->process(none, SR)));
		check(most == 0.f, "DUST: with DUST at nothing there is no bed");
	}
	// more DUST is more bed
	auto bedRms = [&](Settings t, bool struck, float fromS, float toS) {
		std::unique_ptr<ExtraVoice> v = make(DUST, 11u);
		v->bed = true;
		for (int i = 0; i < 4800; i++) v->process(t, SR);
		if (struck) v->trigger(1.f, t);
		Wave x;
		for (int i = 0; i < (int) (toS * SR); i++) x.push_back(v->process(t, SR));
		return rms(x, fromS, toS);
	};
	Settings thin = bedded, thick = bedded;
	thin.b = 0.3f;
	thick.b = 1.f;
	check(bedRms(thick, false, 0.f, 2.f) > 3.f * bedRms(thin, false, 0.f, 2.f), "DUST: more DUST is a thicker bed");
	// OPEN
	Settings ducking = bedded, opening = bedded;
	ducking.b = opening.b = 1.f;
	ducking.decay = opening.decay = 0.9f;
	ducking.a = opening.a = 0.f;
	ducking.c = 0.f;
	opening.c = 1.f;
	check(bedRms(ducking, true, 0.01f, 0.1f) < 0.3f * bedRms(ducking, false, 0.01f, 0.1f), "DUST: OPEN to the left, a hit pushes the bed down");
	check(bedRms(opening, false, 0.f, 1.f) == 0.f, "DUST: OPEN to the right, the bed is shut with no hit");
	check(bedRms(opening, true, 0.01f, 0.1f) > 0.3f * bedRms(ducking, false, 0.01f, 0.1f), "DUST: and a hit lets it through");
}

static void testThud() {
	check(thudDelay(0.f) == 0.f && near(thudDelay(1.f), 0.06f, 1e-6f), "THUD: FAR makes it up to 60 ms late");
	Settings s = rest(THUD);
	s.b = 0.f;
	Settings nearby = s, far = s;
	nearby.a = 0.f;
	far.a = 1.f;
	Wave n = hit(THUD, nearby, 10.f), f = hit(THUD, far, 10.f);
	check(firstSound(n) < 0.002f, "THUD: near, it is on the trigger");
	check(firstSound(f) > 0.06f && firstSound(f) < 0.09f, string_f("THUD: far, it arrives late (%.3f s)", firstSound(f)));
	check(brightness(f) < 0.5f * brightness(n, 0.f, 0.05f), string_f("THUD: far, the top is gone (%.4f, %.4f)", brightness(f), brightness(n, 0.f, 0.05f)));
	// WEIGHT
	Settings knock = nearby, heavy = nearby;
	knock.c = 0.f;
	heavy.c = 1.f;
	check(crossings(hit(THUD, heavy, 10.f), 0.05f, 0.4f) < 0.6f * crossings(hit(THUD, knock, 10.f), 0.05f, 0.4f), "THUD: WEIGHT takes it lower");
	Settings plain = heavy;
	plain.a = 1.f; // no knock and no drop in pitch
	check(near(crossings(hit(THUD, plain, 10.f), 0.2f, 0.7f), 45.f * std::pow(2.f, -0.4f), 3.f), "THUD: at full weight it sits under its TUNE");
	Settings up = plain;
	up.tune = 1.f;
	check(near(crossings(hit(THUD, up, 10.f), 0.2f, 0.7f), 90.f * std::pow(2.f, -0.4f), 5.f), "THUD: a volt at TUNE is an octave");
	// ROOM
	Settings roomy = nearby;
	roomy.b = 1.f;
	roomy.decay = nearby.decay = 0.2f;
	Wave dry = hit(THUD, nearby, 10.f), wet = hit(THUD, roomy, 10.f);
	check(lastSound(wet) > lastSound(dry) + 0.3f, string_f("THUD: a room rings on after it (%.2f s, %.2f s)", lastSound(dry), lastSound(wet)));
	check(finite(wet) && wet.size() < (size_t) (9.f * SR), "THUD: and the room dies away");
}

static void testSample() {
	{
		std::unique_ptr<ExtraVoice> v(new ExtraVoice);
		v->kind = SAMPLE;
		Settings s = rest(SAMPLE);
		v->trigger(1.f, s);
		float most = 0;
		for (int i = 0; i < 4800; i++) most = std::max(most, std::fabs(v->process(s, SR)));
		check(most == 0.f && !v->sounding(), "SAMPLE: with no file it is silent");
	}
	Settings s = rest(SAMPLE);
	Wave x = hit(SAMPLE, s, 5.f);
	const Wave& w = tone();
	bool same = x.size() > 40000;
	for (size_t i = 100; i < 40000 && same; i++)
		same = near(x[i], levelVolts(s.level) * w[i], 2e-3f);
	check(same, "SAMPLE: at rest it plays the file as it is");
	check(near(lastSound(x), lastSound(w), 0.02f), "SAMPLE: all of it");
	Settings mid = s;
	mid.a = 0.5f;
	Wave m = hit(SAMPLE, mid, 5.f);
	const size_t start = (size_t) (0.5 * 0.98 * (w.size() - 1));
	same = m.size() > 10000;
	for (size_t i = 100; i < 10000 && same; i++)
		same = near(m[i], levelVolts(s.level) * w[start + i], 2e-3f);
	check(same, "SAMPLE: START begins it part of the way in");
	Settings sliver = s;
	sliver.b = 0.2f;
	check(near((float) hit(SAMPLE, sliver, 5.f).size() / SR, (0.002f + 0.998f * 0.04f), 0.005f), "SAMPLE: SPAN plays only so much of it");
	Settings up = s;
	up.tune = 1.f;
	Wave u = hit(SAMPLE, up, 5.f);
	check(near((float) u.size() / x.size(), 0.5f, 0.01f) && near(crossings(u, 0.01f, 0.2f), 600.f, 10.f), "SAMPLE: a volt at TUNE is twice as fast, an octave up");
	Settings faded = s;
	faded.decay = 0.3f;
	check(lastSound(hit(SAMPLE, faded, 5.f)) < 0.2f, "SAMPLE: DECAY fades it");
	Settings dropped = s;
	dropped.c = 1.f;
	Wave d = hit(SAMPLE, dropped, 5.f);
	check(near(crossings(d, 0.01f, 0.1f), 300.f * 0.945f, 12.f) && crossings(d, 0.8f, 0.95f) < 60.f, "SAMPLE: DROP slows it to a stop");
	// another rate of file
	{
		std::unique_ptr<ExtraVoice> v = make(SAMPLE);
		v->fileRate = 24000.f;
		v->trigger(1.f, s);
		Wave y;
		for (int i = 0; i < 96000 * 2 && v->sounding(); i++) y.push_back(v->process(s, SR));
		check(near(crossings(y, 0.01f, 0.3f), 150.f, 5.f) && near((float) y.size() / SR, 2.f, 0.02f), "SAMPLE: a file at half the rate plays at its own speed");
	}
}

static void loudness() {
	for (int k = 0; k < NUM_EXTRAS; k++) {
		Settings s = rest(k);
		Wave x = hit(k, s, 20.f);
		std::printf("%-7s  peak %5.2f V  rms %5.2f V  %.2f s\n", extraName(k), peak(x), rms(x), lastSound(x));
	}
}

int main(int argc, char** argv) {
	testNames();
	testAll();
	testStruck();
	testGrit();
	testArc();
	testMotor();
	testBox();
	testDust();
	testThud();
	testSample();
	if (argc > 1 && std::strcmp(argv[1], "-v") == 0)
		loudness();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
