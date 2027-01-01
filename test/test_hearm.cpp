// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for Hearm's sound engine (src/drum). `test_hearm -v` also prints how loud each voice is.
#include "../src/drum/Hearm.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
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

static Voice make(int kind, uint32_t seed = 1234u) {
	Voice v;
	v.kind = kind;
	v.rng.seed(seed);
	return v;
}
// One hit, from the trigger.
static std::vector<float> hit(int kind, const Settings& s, float seconds, float sr = SR, float accent = 1.f, uint32_t seed = 1234u) {
	Voice v = make(kind, seed);
	v.trigger(accent, s);
	std::vector<float> out((size_t) (seconds * sr));
	for (float& x : out)
		x = v.process(s, sr);
	return out;
}
static float rms(const std::vector<float>& x, float fromS = 0.f, float toS = 1e9f, float sr = SR) {
	size_t from = std::min(x.size(), (size_t) (fromS * sr)), to = std::min(x.size(), (size_t) std::min(toS * sr, 4e9f));
	double s = 0;
	for (size_t i = from; i < to; i++) s += (double) x[i] * x[i];
	return to > from ? (float) std::sqrt(s / (to - from)) : 0.f;
}
static float peak(const std::vector<float>& x) {
	float p = 0;
	for (float v : x) p = std::max(p, std::fabs(v));
	return p;
}
static bool finite(const std::vector<float>& x) {
	for (float v : x) if (!std::isfinite(v)) return false;
	return true;
}
// Seconds until the sound has gone for good (the last sample that is not zero).
static float lasts(const std::vector<float>& x, float sr = SR) {
	size_t last = 0;
	for (size_t i = 0; i < x.size(); i++) if (x[i] != 0.f) last = i + 1;
	return last / sr;
}
// Upward zero crossings per second over a stretch: the pitch of a simple wave.
static float crossings(const std::vector<float>& x, float fromS, float toS, float sr = SR) {
	size_t from = (size_t) (fromS * sr), to = std::min(x.size(), (size_t) (toS * sr));
	int n = 0;
	for (size_t i = from + 1; i < to; i++) if (x[i - 1] < 0.f && x[i] >= 0.f) n++;
	return n / (toS - fromS);
}
// How much of a sound lies above a frequency (crudely: after a one-pole high-pass).
static float brightness(const std::vector<float>& x, float hz, float sr = SR) {
	float a = 1.f - std::exp(-6.2832f * hz / sr), lp = 0;
	double hi = 0, all = 0;
	for (float v : x) { lp += a * (v - lp); hi += (double) (v - lp) * (v - lp); all += (double) v * v; }
	return all > 0 ? (float) std::sqrt(hi / all) : 0.f;
}
// How many times a second the value changes.
static float changes(const std::vector<float>& x, float fromS, float toS, float sr = SR) {
	size_t from = (size_t) (fromS * sr), to = std::min(x.size(), (size_t) (toS * sr));
	int n = 0;
	for (size_t i = from + 1; i < to; i++) if (x[i] != x[i - 1]) n++;
	return n / (toS - fromS);
}
static float difference(const std::vector<float>& a, const std::vector<float>& b) {
	double s = 0;
	size_t n = std::min(a.size(), b.size());
	for (size_t i = 0; i < n; i++) s += (double) (a[i] - b[i]) * (a[i] - b[i]);
	return n ? (float) std::sqrt(s / n) : 0.f;
}

static void testNamesAndRanges() {
	for (int k = 0; k < NUM_VOICES; k++) {
		check(std::strlen(voiceName(k)) > 0, "every voice has a name");
		for (int c = 0; c < 3; c++)
			check(std::strlen(controlName(k, c)) > 0, "every control has a name");
		check(decaySeconds(k, 1.f) > 20.f * decaySeconds(k, 0.f), "DECAY spans a wide range");
		check(decaySeconds(k, 0.5f) > decaySeconds(k, 0.4f), "DECAY rises with the knob");
		check(baseHz(k) > 20.f, "every voice has a base pitch");
	}
	check(std::strlen(voiceName(-1)) == 0 && std::strlen(controlName(9, 0)) == 0, "names outside the range are empty");
	check(kickBendOctaves(0.f) == 0.f && near(kickBendOctaves(1.f), 5.f, 1e-5f), "BEND runs 0 to 5 octaves");
	check(near(metalRatio(0.25f), 1.f, 1e-4f) && near(metalRatio(1.f), 8.f, 1e-3f), "RATIO runs 0.5 to 8");
	check(near(rustRate(0.f), 32000.f, 1.f) && rustRate(1.f) < 400.f && rustRate(1.f) > 300.f, "RUST runs from 32 kHz to a few hundred Hz");
	check(near(rustBits(0.f), 14.f, 1e-5f) && near(rustBits(1.f), 5.f, 1e-5f), "RUST runs from 14 bits to 5");
	check(levelVolts(0.f) == 0.f && near(levelVolts(0.8f), 5.12f, 1e-3f) && near(levelVolts(2.f), 8.f, 1e-4f), "LEVEL: 0.8 is about 5 V, full is 8 V");
}

static void testEveryVoice() {
	for (int k = 0; k < NUM_VOICES; k++) {
		std::string name = voiceName(k);
		Settings s;
		Voice idle = make(k);
		bool silent = true;
		for (int i = 0; i < 4800; i++) silent = silent && idle.process(s, SR) == 0.f;
		check(silent && !idle.sounding(), name + ": silent until it is hit");

		std::vector<float> out = hit(k, s, 3.f);
		check(finite(out), name + ": finite");
		check(peak(out) > 1.5f && peak(out) < 7.f, name + ": a hit at rest peaks between 1.5 and 7 V");
		float want = decaySeconds(k, s.decay);
		// It is cut off at -80 dB, a third again as long as the -60 dB time.
		check(lasts(out) > 1.1f * want && lasts(out) < 1.5f * want, name + ": it lasts as long as DECAY says and then is exactly silent");
		check(rms(out, 0.f, 0.02f) > 4.f * rms(out, 0.9f * want, 0.9f * want + 0.02f), name + ": it dies away");

		Settings shortS = s, longS = s;
		shortS.decay = 0.2f;
		longS.decay = 0.8f;
		check(lasts(hit(k, longS, 6.f)) > 3.f * lasts(hit(k, shortS, 6.f)), name + ": more DECAY lasts longer");

		check(difference(out, hit(k, s, 3.f)) == 0.f, name + ": the same seed gives the same hit");
		std::vector<float> soft = hit(k, s, 3.f, SR, 0.5f);
		check(near(peak(soft), 0.5f * peak(out), 0.02f * peak(out)), name + ": half the accent is half as loud when clean");
		check(peak(hit(k, s, 1.f, SR, 0.f)) == 0.f, name + ": no accent is silence");
		Settings mute = s;
		mute.level = 0.f;
		check(peak(hit(k, mute, 1.f)) == 0.f, name + ": LEVEL at zero is silence");

		// The same length at other sample rates.
		float at44 = lasts(hit(k, s, 3.f, 44100.f), 44100.f), at96 = lasts(hit(k, s, 3.f, 96000.f), 96000.f);
		check(near(at44, lasts(out), 0.03f * lasts(out)) && near(at96, lasts(out), 0.03f * lasts(out)), name + ": as long at 44.1 and 96 kHz");

		// Hit again while it sounds.
		Voice v = make(k);
		bool ok = true;
		float most = 0.f;
		for (int n = 0; n < 40; n++) {
			v.trigger(1.f, s);
			for (int i = 0; i < 700; i++) {
				float x = v.process(s, SR);
				ok = ok && std::isfinite(x) && v.env <= 1.f;
				most = std::max(most, std::fabs(x));
			}
		}
		check(ok && most < 7.f, name + ": rapid hits stay in bounds");
		v.reset();
		check(!v.sounding() && v.process(s, SR) == 0.f, name + ": reset silences it");
	}
}

static void testKick() {
	Settings s;
	s.decay = 0.7f;
	s.a = 0.f; // no bend: a steady pitch
	std::vector<float> flat = hit(KICK, s, 1.f);
	check(near(crossings(flat, 0.1f, 0.6f), 50.f, 2.f), "kick: 50 Hz at rest");
	s.tune = 1.f;
	check(near(crossings(hit(KICK, s, 1.f), 0.1f, 0.6f), 100.f, 3.f), "kick: 1 V on TUNE doubles the pitch");
	s.tune = 0.f;
	check(near(crossings(hit(KICK, s, 1.f, 96000.f), 0.1f, 0.6f, 96000.f), 50.f, 2.f), "kick: the same pitch at 96 kHz");
	s.a = 0.6f;
	s.b = 0.5f;
	std::vector<float> bent = hit(KICK, s, 1.f);
	check(crossings(bent, 0.f, 0.03f) > 2.f * crossings(bent, 0.4f, 0.6f), "kick: BEND starts the pitch high");
	check(near(crossings(bent, 0.4f, 0.6f), 50.f, 5.f), "kick: and it settles on the tuned pitch");
	Settings quick = s, slow = s;
	quick.b = 0.1f;
	slow.b = 0.9f;
	check(crossings(hit(KICK, slow, 1.f), 0.05f, 0.15f) > 1.5f * crossings(hit(KICK, quick, 1.f), 0.05f, 0.15f), "kick: more SNAP keeps the pitch up for longer");
	s.a = 0.f;
	Settings sq = s;
	sq.c = 1.f;
	std::vector<float> squared = hit(KICK, sq, 1.f);
	check(rms(squared, 0.01f, 0.05f) > 1.25f * rms(flat, 0.01f, 0.05f) && near(peak(squared), peak(flat), 0.05f * peak(flat)),
	      "kick: SHAPE squares the wave (louder on average, the same peak)");
	check(brightness(squared, 400.f) > 2.f * brightness(flat, 400.f), "kick: and brightens it");
}

static void testSnare() {
	Settings s;
	Settings body = s, noise = s;
	body.a = 0.f;
	noise.a = 1.f;
	std::vector<float> b = hit(SNARE, body, 1.f), n = hit(SNARE, noise, 1.f);
	check(brightness(n, 1500.f) > 3.f * brightness(b, 1500.f), "snare: NOISE turns the drum body into noise");
	check(crossings(b, 0.05f, 0.1f) > 150.f && crossings(b, 0.05f, 0.1f) < 320.f, "snare: the body sits around its tuned pitch");
	Settings up = body;
	up.tune = 1.f;
	check(crossings(hit(SNARE, up, 1.f), 0.05f, 0.1f) > 1.6f * crossings(b, 0.05f, 0.1f), "snare: TUNE moves the body");
	Settings dark = noise, bright = noise;
	dark.b = 0.1f;
	bright.b = 0.9f;
	check(brightness(hit(SNARE, bright, 1.f), 3000.f) > 2.f * brightness(hit(SNARE, dark, 1.f), 3000.f), "snare: TONE moves the noise up");
	check(rms(b, 0.25f, 0.3f) / rms(b, 0.f, 0.05f) < 0.5f * rms(n, 0.25f, 0.3f) / rms(n, 0.f, 0.05f), "snare: the body dies away sooner than the noise");
	check(difference(n, hit(SNARE, noise, 1.f, SR, 1.f, 99u)) > 0.1f, "snare: another seed gives other noise");

	Settings clap = noise;
	clap.c = 1.f;
	std::vector<float> c = hit(SNARE, clap, 1.f);
	float gap = 0.026f;
	bool bursts = true;
	for (int i = 1; i <= 2; i++) // quiet before each later burst, loud at its start
		bursts = bursts && rms(c, (i - 0.3f) * gap, (i - 0.02f) * gap) < 0.45f * rms(c, i * gap + 0.001f, (i + 0.25f) * gap);
	check(bursts, "snare: CLAP splits the attack into bursts");
	check(near(lasts(c), lasts(n) + 3.f * gap, 0.02f), "snare: the decay follows the bursts");
	Settings none = noise;
	none.c = 0.f;
	check(difference(n, hit(SNARE, none, 1.f)) == 0.f, "snare: CLAP at zero is a single hit");
}

static void testHat() {
	Settings s;
	s.decay = 0.7f;
	Settings low = s, high = s;
	low.b = 0.2f;
	high.b = 0.95f;
	check(brightness(hit(HAT, high, 0.5f), 5000.f) > 1.5f * brightness(hit(HAT, low, 0.5f), 5000.f), "hat: FILTER takes the low end away");
	check(rms(hit(HAT, high, 0.5f)) < rms(hit(HAT, low, 0.5f)), "hat: and so leaves less sound");
	Settings noise = s, cluster = s;
	noise.a = 0.f;
	cluster.a = 1.f;
	std::vector<float> c1 = hit(HAT, cluster, 0.5f), c2 = hit(HAT, cluster, 0.5f, SR, 1.f, 99u);
	check(difference(c1, c2) < 1e-5f, "hat: WARP at full is all squares (no noise, so the seed does not matter)");
	check(difference(hit(HAT, noise, 0.5f), hit(HAT, noise, 0.5f, SR, 1.f, 99u)) > 0.1f, "hat: WARP at zero is all noise");
	Settings coarse = noise, fine = noise;
	coarse.tune = -2.f;
	fine.tune = 1.f;
	coarse.b = fine.b = 0.f;
	check(brightness(hit(HAT, fine, 0.5f), 6000.f) > 1.5f * brightness(hit(HAT, coarse, 0.5f), 6000.f), "hat: TUNE down makes the noise coarser");
	Settings ring = s;
	ring.c = 1.f;
	ring.b = 0.6f;
	Settings plain = ring;
	plain.c = 0.f;
	check(rms(hit(HAT, ring, 0.5f)) > 1.2f * rms(hit(HAT, plain, 0.5f)), "hat: RESO rings");
	check(peak(hit(HAT, ring, 0.5f)) < 6.f, "hat: and stays in bounds");
}

static void testMetal() {
	Settings s;
	s.decay = 0.7f;
	s.b = 0.f;
	s.c = 0.f;
	std::vector<float> plain = hit(METAL, s, 1.f);
	// Two sines, 330 and 489 Hz: crossings land between the two.
	float f = crossings(plain, 0.05f, 0.5f);
	check(f > 300.f && f < 520.f, "metal: with no FM or ring it is two plain tones");
	Settings fm = s;
	fm.b = 0.8f;
	std::vector<float> bent = hit(METAL, fm, 1.f);
	check(brightness(bent, 2000.f) > 3.f * brightness(plain, 2000.f), "metal: FM adds a clang of overtones");
	check(brightness(std::vector<float>(bent.begin(), bent.begin() + 2400), 2000.f) >
	      brightness(std::vector<float>(bent.begin() + 24000, bent.begin() + 26400), 2000.f), "metal: brightest at the strike");
	Settings other = fm;
	other.a = 0.9f;
	check(difference(bent, hit(METAL, other, 1.f)) > 0.3f, "metal: RATIO changes the clang");
	Settings ring = s;
	ring.c = 1.f;
	std::vector<float> rung = hit(METAL, ring, 1.f);
	check(difference(plain, rung) > 0.3f && brightness(rung, 800.f) > 1.5f * brightness(plain, 800.f), "metal: RING replaces the tones with their sums and differences");
	Settings up = s;
	up.tune = 1.f;
	check(near(crossings(hit(METAL, up, 1.f), 0.05f, 0.5f), 2.f * f, 0.1f * f), "metal: TUNE moves it all");
}

static void testDamage() {
	check(Damage::overdrive(0.37f, 0.f) == 0.37f && Damage::overdrive(-0.9f, 0.f) == -0.9f, "DRIVE at zero changes nothing");
	bool bounded = true, rising = true, still = true;
	for (float d = 0.05f; d <= 1.f; d += 0.05f) {
		still = still && std::fabs(Damage::overdrive(0.f, d)) < 1e-6f;
		float last = -10.f;
		for (float x = -2.f; x <= 2.f; x += 0.01f) {
			float y = Damage::overdrive(x, d);
			bounded = bounded && std::fabs(y) <= 2.f && (d < 0.125f || std::fabs(y) <= 1.f);
			rising = rising && y >= last - 1e-5f;
			last = y;
		}
	}
	check(still, "DRIVE leaves silence silent");
	check(bounded && rising, "DRIVE is bounded and never folds back");
	check(Damage::overdrive(0.05f, 1.f) > 10.f * 0.05f, "full DRIVE lifts a quiet signal a long way");
	check(std::fabs(Damage::overdrive(0.5f, 1.f)) != std::fabs(Damage::overdrive(-0.5f, 1.f)), "DRIVE is lopsided");

	Damage clean;
	bool same = true;
	for (int i = 0; i < 1000; i++) {
		float x = std::sin(i * 0.1f);
		same = same && clean.process(x, 0.f, 0.f, SR) == x;
	}
	check(same, "RUST at zero changes nothing");

	for (float r : {0.3f, 0.6f, 1.f}) {
		Damage d;
		std::vector<float> out(48000);
		for (size_t i = 0; i < out.size(); i++)
			out[i] = d.process(std::sin(i * 0.731f) * 0.9f, 0.f, r, SR);
		float want = rustRate(r);
		check(near(changes(out, 0.f, 1.f), want, 0.05f * want), "RUST holds the sound to its sample rate");
		float steps = std::pow(2.f, rustBits(r) - 1.f);
		bool stepped = true;
		for (float v : out) stepped = stepped && std::fabs(v * steps - std::floor(v * steps + 0.5f)) < 1e-3f;
		check(stepped, "RUST keeps only so many bits");
	}
	// The same at another engine rate.
	Damage d;
	std::vector<float> out(96000);
	for (size_t i = 0; i < out.size(); i++)
		out[i] = d.process(std::sin(i * 0.731f) * 0.9f, 0.f, 0.6f, 96000.f);
	check(near(changes(out, 0.f, 1.f, 96000.f), rustRate(0.6f), 0.05f * rustRate(0.6f)), "RUST's rate does not depend on the engine's");

	// On a voice.
	Settings s;
	s.decay = 0.7f;
	std::vector<float> plain = hit(KICK, s, 2.f);
	Settings driven = s;
	driven.drive = 0.8f;
	std::vector<float> dr = hit(KICK, driven, 2.f);
	check(rms(dr, 0.3f, 0.5f) > 3.f * rms(plain, 0.3f, 0.5f), "kick: DRIVE holds the tail up");
	check(peak(dr) < 1.3f * peak(plain), "kick: without making the hit much louder");
	check(near(lasts(dr), lasts(plain), 0.02f), "kick: and it still ends when DECAY says");
	Settings rusty = s;
	rusty.rust = 0.7f;
	std::vector<float> ru = hit(KICK, rusty, 2.f);
	check(changes(ru, 0.f, 0.3f) < 1.05f * rustRate(0.7f), "kick: RUST steps the output");
	check(brightness(ru, 3000.f) > 2.f * brightness(plain, 3000.f), "kick: which adds a hard edge above");
	check(lasts(hit(KICK, rusty, 3.f, SR, 0.2f)) <= lasts(ru), "kick: a quiet hit falls under the last bit and stops early");
	float softClean = peak(hit(KICK, s, 2.f, SR, 0.3f)) / peak(plain), softDriven = peak(hit(KICK, driven, 2.f, SR, 0.3f)) / peak(dr);
	check(near(softClean, 0.3f, 0.01f) && softDriven > 0.4f && softDriven < 0.7f, "kick: a soft hit stays softer when driven, though less so than clean");
}

static void testOverload() {
	check(overload(0.f, 0.f) == 0.f && overload(5.f, 0.f) == 5.f && overload(-6.9f, 0.f) == -6.9f, "mix: straight below 7 V with OVERLOAD off");
	bool bounded = true, rising = true, odd = true;
	for (float amount : {0.f, 0.3f, 0.7f, 1.f}) {
		float last = -100.f;
		for (float v = -60.f; v <= 60.f; v += 0.05f) {
			float y = overload(v, amount);
			bounded = bounded && std::fabs(y) <= 10.f;
			rising = rising && y >= last - 1e-4f;
			odd = odd && near(y, -overload(-v, amount), 1e-4f);
			last = y;
		}
	}
	check(bounded, "mix: never beyond 10 V");
	check(rising && odd, "mix: never folds back, and treats both sides alike");
	check(overload(1.f, 1.f) > 3.f, "mix: full OVERLOAD lifts quiet sound a long way");
	check(overload(1.f, 0.5f) > overload(1.f, 0.2f), "mix: more OVERLOAD, more lift");
}

// How loud a steady sine comes out of the mix's band-pass, against how loud it went in.
static float through(float hz, float filter, float width, float sr = SR) {
	BandPass b;
	double in = 0, out = 0;
	int n = (int) sr;
	for (int i = 0; i < n; i++) {
		float x = std::sin(6.2831853f * hz * i / sr);
		float y = b.process(x, filter, width, sr);
		if (i >= n / 2) { in += (double) x * x; out += (double) y * y; }
	}
	return (float) std::sqrt(out / in);
}

static void testBandPass() {
	check(near(bandCentreHz(0.f), 20.f, 1e-3f) && near(bandCentreHz(0.5f), 640.f, 0.1f) && near(bandCentreHz(1.f), 20480.f, 5.f), "band-pass: FILTER runs from 20 Hz to 20.48 kHz, 640 Hz in the middle");
	check(near(bandCentreHz(0.6f) / bandCentreHz(0.5f), 2.f, 1e-3f), "band-pass: a tenth of the knob, or 1 V of CV, is an octave");
	check(bandCentreHz(-2.f) == bandCentreHz(0.f) && bandCentreHz(5.f) == bandCentreHz(1.f), "band-pass: beyond the knob's ends it is held there");
	check(near(bandOctaves(0.f), 0.5f, 1e-5f) && near(bandOctaves(1.f), 12.f, 1e-3f) && bandOctaves(0.6f) > bandOctaves(0.5f), "band-pass: WIDTH runs from half an octave to twelve");

	// Wide open, nothing is touched.
	BandPass open;
	Rng r;
	r.seed(4u);
	bool exact = true;
	for (int i = 0; i < 2000; i++) {
		float x = 5.f * r.bipolar();
		exact = exact && open.process(x, 0.3f, 1.f, SR) == x;
	}
	check(exact, "band-pass: with WIDTH at full, what goes in comes out exactly");

	// Narrow, at 640 Hz: that pitch passes, and those far either side do not.
	float at = through(640.f, 0.5f, 0.2f), below = through(80.f, 0.5f, 0.2f), above = through(5120.f, 0.5f, 0.2f);
	check(at > 0.8f && at < 1.3f, "band-pass: a narrow band passes its own pitch about as loud as it came");
	bool level = true;
	for (float w = 0.f; w < 0.9f; w += 0.05f) {
		float g = through(640.f, 0.5f, w);
		level = level && g > 0.8f && g < 1.3f;
	}
	check(level, "band-pass: at any width, the middle of the band comes out within a few dB of what went in");
	check(below < 0.05f * at && above < 0.05f * at, "band-pass: and holds back what is three octaves either side");
	// Moving the centre moves what passes.
	check(through(80.f, 0.2f, 0.2f) > 0.7f && through(640.f, 0.2f, 0.2f) < 0.05f, "band-pass: FILTER moves the band (at 0.2 it sits at 80 Hz)");
	check(through(5120.f, 0.8f, 0.2f) > 0.7f && through(640.f, 0.8f, 0.2f) < 0.05f, "band-pass: and up (at 0.8 it sits at 5.12 kHz)");
	// Wider lets more through.
	float narrow = through(160.f, 0.5f, 0.1f), mid = through(160.f, 0.5f, 0.5f), wide = through(160.f, 0.5f, 0.85f);
	check(narrow < mid && mid < wide && wide > 0.9f && wide < 1.1f, "band-pass: WIDTH lets more through as it opens, two octaves from the centre");
	// The last tenth of the knob fades it out.
	float nearly = through(40.f, 0.9f, 0.95f), justUnder = through(40.f, 0.9f, 0.999f);
	check(through(40.f, 0.9f, 0.9f) < nearly && nearly < justUnder && near(justUnder, 1.f, 0.02f), "band-pass: the top of WIDTH fades the filter out, with no jump at the end");

	// Swept as fast as CV can sweep it, at any engine rate, it stays sane.
	bool sane = true;
	float most = 0.f;
	for (float sr : {44100.f, 48000.f, 192000.f}) {
		BandPass b;
		for (int i = 0; i < 20000; i++) {
			float y = b.process(5.f * r.bipolar(), 0.5f + 0.7f * r.bipolar(), 0.5f + 0.7f * r.bipolar(), sr);
			sane = sane && std::isfinite(y);
			most = std::max(most, std::fabs(y));
		}
	}
	check(sane && most < 60.f, "band-pass: swept at random every sample, at any rate, it stays finite and in bounds");
	BandPass z;
	for (int i = 0; i < 100; i++) z.process(3.f, 0.5f, 0.3f, SR);
	z.reset();
	check(z.process(0.f, 0.5f, 0.3f, SR) == 0.f, "band-pass: reset empties it");
}

static void testPan() {
	float l = 0.f, r = 0.f;
	panGains(0.f, l, r);
	check(near(l, 1.f, 1e-5f) && near(r, 1.f, 1e-5f), "pan: in the middle, each side is as loud as mono");
	panGains(-1.f, l, r);
	check(near(l, 1.4142f, 1e-3f) && near(r, 0.f, 1e-5f), "pan: hard left is all on the left");
	panGains(1.f, l, r);
	check(near(r, 1.4142f, 1e-3f) && near(l, 0.f, 1e-5f), "pan: hard right is all on the right");
	panGains(7.f, l, r);
	check(near(r, 1.4142f, 1e-3f) && near(l, 0.f, 1e-5f), "pan: beyond the range is held at the edge");
	bool steady = true, mirrored = true, moving = true;
	float last = 2.f;
	for (float p = -1.f; p <= 1.f; p += 0.05f) {
		float l2 = 0.f, r2 = 0.f;
		panGains(p, l, r);
		panGains(-p, l2, r2);
		steady = steady && near(l * l + r * r, 2.f, 1e-4f);
		mirrored = mirrored && near(l, r2, 1e-5f) && near(r, l2, 1e-5f);
		moving = moving && l < last;
		last = l;
	}
	check(steady, "pan: the two sides' power adds up to the same everywhere");
	check(mirrored && moving, "pan: left and right mirror each other, and the left falls steadily as it turns right");
}

static void testLoop() {
	check(loopLength(0) == 0 && loopLength(1) == 2 && loopLength(NUM_LOOP_LENGTHS - 1) == 32, "loop: the lengths run from none, through 2, to 32");
	bool rising = true;
	for (int i = 1; i < NUM_LOOP_LENGTHS; i++)
		rising = rising && loopLength(i) > loopLength(i - 1) && loopLength(i) <= Loop::MAX_STEPS;
	check(rising, "loop: each length is longer than the last, and none is longer than the loop can hold");
	check(loopLength(-3) == 0 && loopLength(99) == 32, "loop: a choice outside the range is held at the edge");
	for (int k = 0; k < NUM_VOICES; k++)
		for (int t = 0; t < NUM_TARGETS; t++)
			check(std::strlen(targetName(k, t)) > 0, "loop: everything it can push has a name");
	check(std::strcmp(targetName(HAT, TO_B), "Filter") == 0 && std::strlen(targetName(KICK, 99)) == 0, "loop: a voice's own controls keep their names");

	// A locked loop comes round again.
	Loop a;
	a.seed(42u);
	std::vector<float> first, second;
	for (int i = 0; i < 8; i++) { a.hit(8, 0.f); first.push_back(a.held); }
	for (int i = 0; i < 8; i++) { a.hit(8, 0.f); second.push_back(a.held); }
	bool same = true, varied = false, inRange = true;
	for (int i = 0; i < 8; i++) {
		same = same && first[i] == second[i];
		varied = varied || first[i] != first[0];
		inRange = inRange && first[i] >= -1.f && first[i] <= 1.f;
	}
	check(same, "loop: locked to 8, the ninth hit is the first again");
	check(varied && inRange, "loop: its steps differ from each other, all within -1 to 1");
	check(a.position == 7, "loop: it counts its steps");

	// Two modules do not share a pattern; the same seed gives the same one.
	Loop b, c;
	b.seed(43u);
	c.seed(42u);
	bool differs = false, repeatable = true;
	for (int i = 0; i < Loop::MAX_STEPS; i++) {
		differs = differs || b.value[i] != c.value[i];
		repeatable = repeatable && c.value[i] == a.value[i];
	}
	check(differs && repeatable, "loop: the pattern follows from its seed");

	// Shortening throws away what lay beyond the end; the front is kept.
	Loop d;
	d.seed(7u);
	for (int i = 0; i < 16; i++) d.hit(16, 0.f);
	float before[16];
	for (int i = 0; i < 16; i++) before[i] = d.value[i];
	for (int i = 0; i < 4; i++) d.hit(4, 0.f);
	bool kept = true;
	int replaced = 0;
	for (int i = 0; i < 16; i++) {
		if (i < 4) kept = kept && d.value[i] == before[i];
		else if (d.value[i] != before[i]) replaced++;
	}
	check(kept, "loop: shortened from 16 to 4, the first four steps are kept");
	check(replaced == 12, "loop: and the twelve beyond are drawn again");
	float mid[16];
	for (int i = 0; i < 16; i++) mid[i] = d.value[i];
	for (int i = 0; i < 16; i++) d.hit(16, 0.f);
	bool settled = true;
	for (int i = 0; i < 16; i++) settled = settled && d.value[i] == mid[i];
	check(settled, "loop: lengthening it again changes nothing more");

	// No loop: every hit is a new draw, and going there throws the pattern away.
	Loop e;
	e.seed(9u);
	for (int i = 0; i < 8; i++) e.hit(8, 0.f);
	float locked[8];
	for (int i = 0; i < 8; i++) locked[i] = e.value[i];
	std::vector<float> run;
	for (int i = 0; i < 64; i++) { e.hit(0, 0.f); run.push_back(e.held); }
	bool repeats = true;
	for (int i = 0; i < 32; i++) repeats = repeats && run[i] == run[i + 32];
	check(!repeats, "loop: with no length set it does not come round");
	e.hit(0, 0.f);
	Loop f;
	f.seed(9u);
	for (int i = 0; i < 8; i++) f.hit(8, 0.f);
	f.hit(0, 0.f);
	int gone = 0;
	for (int i = 0; i < 8; i++) gone += f.value[i] != locked[i];
	check(gone == 8, "loop: going to no length throws the locked pattern away");

	// RESET.
	Loop g;
	g.seed(11u);
	g.hit(8, 0.f);
	float one = g.held;
	g.hit(8, 0.f); g.hit(8, 0.f);
	g.restart();
	g.hit(8, 0.f);
	check(g.held == one && g.position == 0, "loop: restarted, the next hit takes the first step");

	// SKIP.
	Loop h;
	h.seed(5u);
	bool never = true, always = true;
	for (int i = 0; i < 200; i++) never = never && h.hit(0, 0.f);
	for (int i = 0; i < 200; i++) always = always && !h.hit(0, 1.f);
	check(never && always, "skip: at 0 no hit is skipped, at 1 every one is");
	int skipped = 0;
	for (int i = 0; i < 4000; i++) skipped += !h.hit(0, 0.3f);
	check(skipped > 1050 && skipped < 1350, "skip: at 0.3 about three hits in ten are skipped");
	Loop j;
	j.seed(6u);
	bool pattern[16], again = true, grows = true;
	for (int i = 0; i < 16; i++) pattern[i] = j.hit(16, 0.4f);
	for (int i = 0; i < 16; i++) again = again && j.hit(16, 0.4f) == pattern[i];
	for (int i = 0; i < 16; i++) {
		bool sounds = j.hit(16, 0.6f); // a step skipped at 0.4 is still skipped at 0.6
		grows = grows && (pattern[i] || !sounds);
	}
	check(again, "skip: in a locked loop the same steps are skipped each time round");
	check(grows, "skip: turning SKIP up only takes more steps away");
	Loop m;
	m.seed(8u);
	m.chance[0] = 0.9f; m.chance[1] = 0.1f; m.value[0] = 0.5f; m.value[1] = -0.5f;
	m.hit(2, 0.5f);
	bool second2 = m.hit(2, 0.5f);
	check(!second2 && m.held == 0.5f, "skip: a skipped step leaves the last hit's push where it was");

	// The push.
	Settings s;
	s.tune = 0.25f; s.decay = 0.5f; s.a = 0.4f; s.b = 0.6f; s.c = 0.1f; s.drive = 0.2f; s.rust = 0.3f; s.level = 0.8f;
	bool untouched = true;
	for (int t = 0; t < NUM_TARGETS; t++) {
		Settings o = pushed(s, t, 0.f, 1.f);
		untouched = untouched && o.tune == s.tune && o.decay == s.decay && o.a == s.a && o.b == s.b && o.c == s.c
			&& o.drive == s.drive && o.rust == s.rust && o.level == s.level;
	}
	check(untouched, "push: with RANDOM at 0 nothing moves");
	check(near(pushed(s, TO_TUNE, 1.f, 1.f).tune, 2.25f, 1e-5f) && near(pushed(s, TO_TUNE, 1.f, -1.f).tune, -1.75f, 1e-5f), "push: TUNE moves up to two octaves either way");
	check(near(pushed(s, TO_TUNE, 0.5f, 1.f).tune, 0.75f, 1e-5f), "push: half the knob is half an octave, for finer steps low down");
	check(near(pushed(s, TO_DECAY, 0.5f, -0.5f).decay, 0.25f, 1e-5f) && near(pushed(s, TO_A, 0.5f, 1.f).a, 0.9f, 1e-5f)
		&& near(pushed(s, TO_B, 1.f, -0.5f).b, 0.1f, 1e-5f) && near(pushed(s, TO_C, 1.f, 0.5f).c, 0.6f, 1e-5f)
		&& near(pushed(s, TO_DRIVE, 1.f, 0.5f).drive, 0.7f, 1e-5f) && near(pushed(s, TO_RUST, 1.f, 0.5f).rust, 0.8f, 1e-5f)
		&& near(pushed(s, TO_LEVEL, 1.f, -0.5f).level, 0.3f, 1e-5f), "push: each of the others moves by the amount times the step");
	check(pushed(s, TO_LEVEL, 1.f, 1.f).level == 1.f && pushed(s, TO_A, 1.f, -1.f).a == 0.f && pushed(s, TO_RUST, 3.f, 9.f).rust == 1.f, "push: nothing goes past the ends of its knob");
	Settings only = pushed(s, TO_B, 1.f, 0.3f);
	check(only.tune == s.tune && only.a == s.a && only.c == s.c && only.level == s.level && only.b != s.b, "push: only the chosen one moves");

	// It is heard: a loop pushing the kick's tune gives hits of different pitch.
	Loop k;
	k.seed(21u);
	k.value[0] = -1.f; k.value[1] = 1.f;
	Settings ks;
	ks.a = 0.f; // no pitch drop
	k.hit(2, 0.f);
	std::vector<float> low = hit(KICK, pushed(ks, TO_TUNE, 0.7f, k.held), 0.3f);
	k.hit(2, 0.f);
	std::vector<float> high = hit(KICK, pushed(ks, TO_TUNE, 0.7f, k.held), 0.3f);
	check(crossings(high, 0.02f, 0.2f) > 3.f * crossings(low, 0.02f, 0.2f), "push: on TUNE, one step of the loop is far higher than another");
}

static void testDuck() {
	check(near(duckSeconds(0.f), 0.02f, 1e-5f) && near(duckSeconds(0.5f), 0.2f, 1e-4f) && near(duckSeconds(1.f), 2.f, 1e-3f), "duck: RECOVER runs from 20 ms to 2 s");
	Duck d;
	bool idle = true;
	for (int i = 0; i < 100; i++) idle = idle && d.process(1.f, 0.2f, SR) == 1.f;
	check(idle, "duck: with no kick the others are left alone");
	d.hit(1.f);
	float g = 1.f, lowest = 1.f, biggestStep = 0.f, last = 1.f;
	int lowestAt = 0;
	std::vector<float> gains;
	for (int i = 0; i < 48000; i++) {
		g = d.process(1.f, 0.2f, SR);
		gains.push_back(g);
		if (g < lowest) { lowest = g; lowestAt = i; }
		biggestStep = std::max(biggestStep, std::fabs(g - last));
		last = g;
	}
	check(lowest < 1e-3f && lowestAt < 0.003f * SR, "duck: at full depth a kick silences the others within 3 ms");
	check(biggestStep < 0.02f, "duck: the push is a slope, not a step");
	int at = (int) (0.002f * SR + 0.2f * SR);
	check(near(gains[at], 0.9f, 0.01f), "duck: they are 90% of the way back after the RECOVER time");
	check(gains[at / 2] < gains[at] && gains[at] < gains[2 * at], "duck: and rising all the way");
	check(gains.back() == 1.f, "duck: in the end they are back exactly");

	Duck h;
	h.hit(1.f);
	float half = 1.f;
	for (int i = 0; i < 480; i++) half = std::min(half, h.process(0.5f, 0.2f, SR));
	check(near(half, 0.5f, 0.01f), "duck: at half depth a kick halves them");
	Duck z;
	z.hit(1.f);
	bool off = true;
	for (int i = 0; i < 4800; i++) off = off && z.process(0.f, 0.2f, SR) == 1.f;
	check(off, "duck: at no depth a kick does nothing");
	Duck soft;
	soft.hit(0.3f);
	float least = 1.f;
	for (int i = 0; i < 480; i++) least = std::min(least, soft.process(1.f, 0.2f, SR));
	check(near(least, 0.7f, 0.01f), "duck: a soft kick pushes less");

	// A second kick while they are still down pushes them down again, without a jump.
	Duck r;
	r.hit(1.f);
	for (int i = 0; i < 2400; i++) r.process(1.f, 0.2f, SR);
	float mid = r.process(1.f, 0.2f, SR);
	r.hit(1.f);
	float next = r.process(1.f, 0.2f, SR), bottom = 1.f;
	for (int i = 0; i < 480; i++) bottom = std::min(bottom, r.process(1.f, 0.2f, SR));
	check(mid > 0.2f && std::fabs(next - mid) < 0.02f && bottom < 1e-3f, "duck: a second kick on the way back pushes them down again smoothly");
	// A soft kick during a hard one's recovery does not lift them early.
	Duck q;
	q.hit(1.f);
	for (int i = 0; i < 480; i++) q.process(1.f, 0.5f, SR);
	float held = q.process(1.f, 0.5f, SR);
	q.hit(0.2f);
	float after = q.process(1.f, 0.5f, SR);
	check(held < 0.2f && std::fabs(after - held) < 0.01f, "duck: a soft kick during a hard one's recovery changes nothing");

	bool sane = true;
	Rng rng;
	rng.seed(3u);
	Duck any;
	for (int i = 0; i < 20000; i++) {
		if (i % 97 == 0) any.hit(2.f * rng.bipolar());
		float x = any.process(2.f * rng.bipolar(), rng.unipolar() * 3.f, i % 2 ? 44100.f : 192000.f);
		sane = sane && std::isfinite(x) && x >= 0.f && x <= 1.f;
	}
	check(sane, "duck: whatever it is given, the gain stays between 0 and 1");
	r.reset();
	check(r.process(1.f, 0.2f, SR) == 1.f, "duck: reset lets them straight back");
}

static void testFaults() {
	// ---- sag
	Sag idle;
	bool none = true;
	for (int i = 0; i < 1000; i++) none = none && idle.process(1.f, SR) == 0.f;
	check(none, "sag: with nothing played the supply is full");
	Settings s;
	s.tune = 0.25f;
	s.decay = 0.5f;
	Settings same = sagged(s, 0.f);
	check(same.tune == s.tune && same.decay == s.decay && same.level == s.level && sagGain(0.f) == 1.f, "sag: no droop changes nothing at all");
	Settings low = sagged(s, 1.f);
	check(near(low.tune, s.tune - 1.f, 1e-6f) && low.decay < s.decay && low.decay > 0.f && near(sagGain(1.f), 0.4f, 1e-6f),
	      "sag: a full droop is an octave down, shorter and quieter");
	check(sagged(s, 0.5f).tune > low.tune && sagged(s, 0.5f).decay > low.decay && sagGain(0.5f) > sagGain(1.f), "sag: half a droop does less");
	check(sagCost(KICK) > sagCost(SNARE) && sagCost(SNARE) > sagCost(HAT) && sagCost(HAT) > 0.f && sagCost(9) == 0.f, "sag: the kick draws most, the hat least");

	Sag one;
	one.hit(KICK, 1.f);
	float first = one.process(1.f, SR), deepest = 0.f, biggestStep = first, last = first;
	std::vector<float> droop;
	for (int i = 0; i < 5 * 48000; i++) {
		float d = one.process(1.f, SR);
		droop.push_back(d);
		deepest = std::max(deepest, d);
		biggestStep = std::max(biggestStep, std::fabs(d - last));
		last = d;
	}
	check(near(deepest, sagCost(KICK), 0.03f), "sag: one kick draws the kick's share");
	check(biggestStep < 0.005f, "sag: the draw is felt as a slope, not a step");
	check(droop[(int) (0.02f * SR)] > 0.9f * deepest, "sag: and is felt within 20 ms");
	check(droop[(int) (0.4f * SR)] < 0.45f * deepest && droop[(int) (0.4f * SR)] > 0.25f * deepest, "sag: the supply is most of the way back after 0.4 s");
	check(droop.back() == 0.f, "sag: and in the end it is exactly full again");

	// a kick every half second against four hits in that time
	Sag sparse, busy;
	float sparseDeep = 0.f, busyDeep = 0.f;
	for (int i = 0; i < 4 * 48000; i++) {
		if (i % 24000 == 0) sparse.hit(KICK, 1.f);
		if (i % 6000 == 0) busy.hit(i % 24000 == 0 ? KICK : (i % 12000 == 0 ? SNARE : HAT), 1.f);
		float a = sparse.process(1.f, SR), b = busy.process(1.f, SR);
		if (i > 2 * 48000) {
			sparseDeep = std::max(sparseDeep, a);
			busyDeep = std::max(busyDeep, b);
		}
	}
	check(busyDeep > 1.25f * sparseDeep && sparseDeep > 0.3f && busyDeep < 0.9f, "sag: a busy pattern pulls the supply lower than a sparse one");
	Sag soft, half, off;
	soft.hit(KICK, 0.3f);
	half.hit(KICK, 1.f);
	off.hit(KICK, 1.f);
	float softDeep = 0.f, halfDeep = 0.f;
	bool offNone = true;
	for (int i = 0; i < 4800; i++) {
		softDeep = std::max(softDeep, soft.process(1.f, SR));
		halfDeep = std::max(halfDeep, half.process(0.5f, SR));
		offNone = offNone && off.process(0.f, SR) == 0.f;
	}
	check(near(softDeep, 0.3f * sagCost(KICK), 0.02f), "sag: a soft hit draws less");
	check(near(halfDeep, 0.5f * deepest, 0.02f), "sag: at half the amount the droop is half");
	check(offNone, "sag: at no amount there is no droop");
	Sag many;
	bool sane = true;
	for (int i = 0; i < 20000; i++) {
		many.hit(i % NUM_VOICES, 3.f);
		float d = many.process(2.f, i % 2 ? 44100.f : 192000.f);
		sane = sane && std::isfinite(d) && d >= 0.f && d <= 1.f && many.drawn <= 1.f;
	}
	check(sane, "sag: hit without rest, the droop stays between 0 and 1");
	many.reset();
	check(many.process(1.f, SR) == 0.f, "sag: reset fills the supply");
	// a refill: full again, but felt as a slope
	Sag again;
	for (int i = 0; i < 20; i++) again.hit(KICK, 1.f);
	float before = 0.f;
	for (int i = 0; i < 960; i++) before = again.process(1.f, SR);
	again.refill();
	float after = again.process(1.f, SR), later = after;
	for (int i = 0; i < 1440; i++) later = again.process(1.f, SR);
	check(before > 0.9f && before - after < 0.01f && after > 0.9f, "sag: a refill is not felt as a step");
	check(later < 0.01f, "sag: but 30 ms on the supply is full");
	again.refill();
	again.hit(KICK, 1.f);
	check(near(again.drawn, sagCost(KICK), 1e-6f), "sag: a hit straight after a refill draws from a full supply");

	// ---- misfire
	Misfire clean;
	bool allNow = true;
	for (int i = 0; i < 1000; i++) {
		float now = 0.f, then = 0.f;
		allNow = allNow && clean.hit(0.f, now) && now == 1.f && !clean.pending && !clean.process(0.001f, then);
	}
	check(allNow, "misfire: at no amount every trigger plays at once, at full strength");

	Misfire every;
	every.rng.seed(7u);
	int late = 0, twice = 0, weak = 0, right = 0;
	bool lateInTime = true, twiceInTime = true, strengths = true;
	for (int i = 0; i < 3000; i++) {
		float now = 0.f, then = 0.f;
		bool played = every.hit(1.f, now);
		bool kept = every.pending;
		float waited = 0.f;
		bool came = false;
		for (int j = 0; j < 100 && !came; j++) {
			came = every.process(0.001f, then);
			waited += 0.001f;
		}
		if (!played) {
			late++;
			lateInTime = lateInTime && kept && came && waited >= 0.005f && waited <= 0.047f && then == 1.f;
		}
		else if (kept) {
			twice++;
			twiceInTime = twiceInTime && came && waited >= 0.02f && waited <= 0.072f && now == 1.f && then >= 0.35f && then <= 0.8f;
		}
		else if (now < 1.f) {
			weak++;
			strengths = strengths && now >= 0.15f && now <= 0.6f && !came;
		}
		else
			right++;
	}
	check(right == 0, "misfire: at full every trigger goes wrong");
	check(late > 800 && twice > 800 && weak > 800, "misfire: about a third each are late, twice and weak");
	check(lateInTime, "misfire: a late hit comes 5 to 45 ms after its trigger, at full strength");
	check(twiceInTime, "misfire: a double's second hit comes 20 to 70 ms behind, softer");
	check(strengths, "misfire: a weak hit is between 15% and 60%");

	Misfire some;
	some.rng.seed(11u);
	int wrong = 0;
	for (int i = 0; i < 4000; i++) {
		float now = 1.f;
		bool played = some.hit(0.25f, now);
		if (!played || some.pending || now < 1.f) wrong++;
	}
	check(wrong > 850 && wrong < 1150, "misfire: at a quarter, a quarter of them go wrong");

	// a new trigger while a hit is being kept: the kept one gives way
	Misfire over;
	over.rng.seed(7u);
	float now = 1.f, then = 1.f;
	for (int i = 0; i < 100 && !over.pending; i++) over.hit(1.f, now);
	bool wasKept = over.pending;
	over.hit(0.f, now);
	check(wasKept && !over.pending && !over.process(1.f, then), "misfire: a new trigger takes the place of a hit still being kept");
	for (int i = 0; i < 100 && !over.pending; i++) over.hit(1.f, now);
	over.reset();
	check(!over.process(1.f, then), "misfire: reset drops a hit being kept");

	// ---- dropout
	check(near(dropoutEvery(1.f), 0.05f, 1e-6f) && near(dropoutEvery(0.5f), 0.2f, 1e-5f) && dropoutEvery(0.1f) > 4.f && std::isfinite(dropoutEvery(0.f)),
	      "dropout: 50 ms apart at full, 0.2 s at half, seconds apart low down");
	Dropout held;
	bool holds = true;
	for (int i = 0; i < 48000; i++) holds = holds && held.process(0.f, SR) == 1.f;
	check(holds, "dropout: at no amount the contact always holds");

	// the share of the time it is out, and how often it changes, over 30 s
	struct Count { float out; int changes, dropouts; bool binary; };
	auto count = [](float amount, uint32_t seed) {
		Dropout d;
		d.rng.seed(seed);
		Count c = {0.f, 0, 0, true};
		float last = 1.f;
		bool wasOpen = false;
		const int n = 30 * 48000;
		for (int i = 0; i < n; i++) {
			float g = d.process(amount, SR);
			c.binary = c.binary && (g == 0.f || g == 1.f);
			c.out += g == 0.f ? 1.f / n : 0.f;
			if (g != last) c.changes++;
			if (d.open && !wasOpen) c.dropouts++;
			last = g;
			wasOpen = d.open;
		}
		return c;
	};
	Count full = count(1.f, 5u), mid = count(0.5f, 5u), little = count(0.2f, 5u);
	check(full.binary && mid.binary, "dropout: the contact either holds or it does not");
	check(full.out > 0.35f && full.out < 0.65f, "dropout: at full it is out about half the time");
	check(mid.out > 0.08f && mid.out < 0.3f, "dropout: at half, somewhere near a sixth of the time");
	check(little.out > 0.f && little.out < 0.05f && little.dropouts >= 5, "dropout: low down, now and then");
	check(near(full.dropouts / 30.f, 1.f / (dropoutEvery(1.f) + 0.058f), 2.f), "dropout: at full they come about as often as it says");
	check(full.changes > 3 * full.dropouts, "dropout: it chatters as it lets go and as it catches");

	Dropout back;
	back.rng.seed(5u);
	for (int i = 0; i < 48000 && !back.open; i++) back.process(1.f, SR);
	bool wasOpen = back.open;
	check(wasOpen && back.process(0.f, SR) == 1.f && !back.open, "dropout: turned to nothing while out, it holds again at once");
	// turned up from low: the long wait drawn there does not have to run out first
	Dropout turned;
	turned.rng.seed(9u);
	for (int i = 0; i < 480; i++) turned.process(0.05f, SR);
	int until = 0;
	while (until < 48000 && !turned.open) { turned.process(1.f, SR); until++; }
	check(until < 24000, "dropout: turning it up is felt at once");
	bool sound = true;
	Rng rng;
	rng.seed(3u);
	Dropout any;
	for (int i = 0; i < 20000; i++) {
		float g = any.process(3.f * rng.bipolar(), i % 2 ? 44100.f : 192000.f);
		sound = sound && (g == 0.f || g == 1.f);
	}
	check(sound, "dropout: whatever it is given, the answer is 0 or 1");
}

static void testSequencer() {
	check(patternFromVolts(0.f) == 0 && patternFromVolts(2.4f) == 0 && patternFromVolts(2.6f) == 1 && patternFromVolts(5.1f) == 2
		&& patternFromVolts(7.6f) == 3 && patternFromVolts(10.f) == 3, "patterns by voltage: 10 V in four equal parts");
	check(patternFromVolts(-3.f) == 0 && patternFromVolts(40.f) == 3, "patterns by voltage: outside 0 to 10 V is held at the ends");

	Sequencer q;
	bool empty = true;
	for (int i = 0; i < 2 * NUM_STEPS; i++)
		empty = empty && q.clock() == 0u;
	check(empty, "sequencer: a new one plays nothing");
	q.restart();

	// kick on 1 and 5, snare on 3, hat on every step, metal on 8
	q.toggle(KICK, 0); q.toggle(KICK, 4); q.toggle(SNARE, 2); q.toggle(METAL, 7);
	for (int i = 0; i < NUM_STEPS; i++) q.toggle(HAT, i);
	const unsigned K = 1u << KICK, S = 1u << SNARE, H = 1u << HAT, M = 1u << METAL;
	const unsigned expect[NUM_STEPS] = {K | H, H, S | H, H, K | H, H, H, H | M};
	bool right = true, counts = true;
	for (int i = 0; i < 3 * NUM_STEPS; i++) {
		right = right && q.clock() == expect[i % NUM_STEPS];
		counts = counts && q.step == i % NUM_STEPS;
	}
	check(right, "sequencer: each clock plays the lanes set on its step, and the pattern comes round");
	check(counts, "sequencer: it counts eight steps");
	q.clock(); q.clock(); q.clock();
	q.restart();
	check(q.clock() == (K | H) && q.step == 0, "sequencer: restarted, the next clock plays the first step");
	q.toggle(KICK, 0);
	q.restart();
	check(q.clock() == H, "sequencer: a second press takes a step off again");
	q.toggle(KICK, 0);
	q.toggle(9, 0); q.toggle(KICK, -1); q.toggle(KICK, 8);
	q.restart();
	check(q.clock() == (K | H), "sequencer: a press outside the grid does nothing");

	// Patterns. With nothing said, a change is heard from the very next step, in place.
	check(q.pattern == 0 && q.wanted() == 0, "patterns: it starts on the first");
	q.choose(1);
	check(q.pattern == 1 && q.clock() == 0u && q.step == 1, "patterns: another one is empty until it is filled, and the count carries on");
	q.toggle(METAL, 2);
	check(q.clock() == M, "patterns: presses go into the pattern on show");
	q.choose(0);
	check(q.clock() == H && q.step == 3, "patterns: and the first is as it was left");
	q.next();
	check(q.pattern == 1, "patterns: next");
	q.previous(); q.previous();
	check(q.pattern == 3, "patterns: previous, round from the first to the last");
	q.next();
	check(q.pattern == 0, "patterns: and next, round from the last to the first");
	q.choose(17);
	check(q.pattern == 3, "patterns: one beyond the last is the last");
	q.choose(-4);
	check(q.pattern == 0, "patterns: one before the first is the first");

	// Copy and clear.
	q.copy(0, 2);
	q.restart();
	q.choose(2);
	bool copied = true;
	for (int i = 0; i < NUM_STEPS; i++) copied = copied && q.clock() == expect[i];
	check(copied, "patterns: a copy plays as the one it was taken from");
	q.toggle(KICK, 1);
	q.choose(0);
	q.restart();
	q.clock();
	check(q.clock() == H, "patterns: and changing the copy leaves the first alone");
	q.clear(2);
	q.choose(2);
	bool cleared = true;
	for (int i = 0; i < NUM_STEPS; i++) cleared = cleared && q.clock() == 0u;
	q.choose(0);
	q.restart();
	check(cleared && q.clock() == (K | H), "patterns: clearing one empties it and no other");
	q.copy(0, 0); q.copy(-1, 2); q.copy(0, 9); q.clear(9);
	q.restart();
	check(q.clock() == (K | H), "patterns: copying or clearing one that does not exist does nothing");

	// A restart is the first step of the first pattern, whichever was playing.
	Sequencer r;
	r.toggle(KICK, 0);
	r.choose(2);
	r.toggle(SNARE, 0);
	for (int i = 0; i < 5; i++) r.clock();
	check(r.pattern == 2 && r.step == 4, "restart: the third pattern, part way through");
	r.restart();
	check(r.pattern == 0 && r.shown() == 0 && r.step == -1, "restart: back to the first pattern, which is the one on show");
	check(r.clock() == (1u << KICK) && r.step == 0, "restart: and the next clock plays its first step");
	r.choose(3);
	r.restart();
	check(r.pattern == 0, "restart: from the last pattern too");
	r.restart();
	check(r.pattern == 0 && r.clock() == (1u << KICK), "restart: on the first already, it stays there");

	// Made to wait for the end of the pattern.
	Sequencer w;
	w.waitForEnd = true;
	w.toggle(KICK, 0);
	w.choose(1);
	check(w.pattern == 1, "waiting: before the first step there is nothing to wait for");
	w.toggle(SNARE, 0);
	w.choose(0);
	const unsigned K2 = 1u << KICK, S2 = 1u << SNARE;
	check(w.clock() == K2, "waiting: the first step plays the pattern chosen");
	w.choose(1);
	check(w.pattern == 0 && w.queued == 1 && w.wanted() == 1, "waiting: chosen mid-pattern, the new one is held back");
	bool held = true;
	for (int i = 1; i < NUM_STEPS; i++) {
		w.clock();
		held = held && w.pattern == 0;
	}
	check(held && w.step == NUM_STEPS - 1, "waiting: the old one plays to its end");
	check(w.clock() == S2 && w.pattern == 1 && w.queued == -1, "waiting: and the new one starts on the first step");
	w.clock();
	w.choose(2);
	w.next();
	check(w.queued == 3, "waiting: next counts on from the one held back");
	w.choose(1);
	check(w.queued == -1 && w.pattern == 1, "waiting: choosing the one already playing calls it off");
	for (int i = 2; i < NUM_STEPS; i++) w.clock();
	w.choose(0);
	check(w.pattern == 0 && w.clock() == K2, "waiting: on the last step there is nothing left to wait for");
	w.clock();
	w.choose(1);
	check(w.queued == 1, "waiting: mid-pattern again, another is held back");
	w.restart();
	check(w.queued == -1 && w.pattern == 0 && w.clock() == K2, "waiting: a restart goes to the first pattern, and the one held back is forgotten");
	w.clock();
	w.choose(1);
	check(w.queued == 1, "waiting: and it waits again after that");
	for (int i = 2; i <= NUM_STEPS; i++) w.clock();
	check(w.pattern == 1 && w.step == 0, "waiting: until the pattern ends");
	w.clock();
	w.choose(0);
	w.waitForEnd = false;
	w.clock();
	check(w.pattern == 0, "waiting: told to wait no longer, it changes at the next step");
}

static void testChain() {
	Sequencer q;
	check(q.isEmpty(0) && q.isEmpty(3) && !q.isEmpty(-1) && !q.isEmpty(4), "empty: a new sequencer's patterns are all empty");
	q.toggle(KICK, 0);
	check(!q.isEmpty(0) && q.isEmpty(1), "empty: one step set and a pattern is no longer empty");
	check(q.nextEmpty(0) == 1, "next empty: after the first it is the second");
	q.copy(0, q.nextEmpty(0));
	check(!q.isEmpty(1) && q.on[1][KICK][0] && q.nextEmpty(0) == 2 && q.nextEmpty(1) == 2, "next empty: the copy fills it, and then it is the third");
	q.copy(0, 3);
	check(q.nextEmpty(3) == 2 && q.nextEmpty(2) == -1, "next empty: it looks round the end, and never at the pattern itself");
	q.copy(0, 2);
	check(q.nextEmpty(0) == -1 && q.nextEmpty(9) == -1, "next empty: with none empty there is none");
	q.toggle(KICK, 0);
	check(q.isEmpty(0), "empty: with its last step taken off, a pattern is empty again");

	// A chain: a different lane on the first step of each pattern, and the kick on the last step of the last.
	Sequencer c;
	for (int p = 0; p < NUM_PATTERNS; p++) {
		c.choose(p);
		c.toggle(p, 0);
	}
	c.toggle(KICK, 7); // into the fourth pattern
	c.choose(1);
	c.setChain(true);
	check(c.pattern == 1 && c.shown() == 1, "chain: switching it on leaves the pattern playing on show");
	c.restart();
	check(c.pattern == 0 && c.shown() == 1, "chain: a restart goes back to the first pattern, whatever is on show");
	bool right = true, places = true;
	for (int n = 0; n < 2 * NUM_PATTERNS * NUM_STEPS; n++) {
		unsigned plays = c.clock();
		int p = (n / NUM_STEPS) % NUM_PATTERNS, i = n % NUM_STEPS;
		unsigned expect = i == 0 ? 1u << p : (p == 3 && i == 7 ? 1u << KICK : 0u);
		right = right && plays == expect;
		places = places && c.pattern == p && c.step == i;
	}
	check(right, "chain: the four patterns play one after another, 32 steps, and round again");
	check(places && c.shown() == 1, "chain: it counts through them, and the one on show does not move");

	// Choosing a pattern in a chain changes what is on show, and where presses go, not what plays.
	c.restart();
	c.clock();
	c.choose(2);
	check(c.pattern == 0 && c.shown() == 2 && c.queued == -1, "chain: choosing a pattern puts it on show and leaves the playing alone");
	c.toggle(METAL, 5);
	check(c.on[2][METAL][5] && !c.on[0][METAL][5], "chain: presses go into the pattern on show");
	c.next();
	check(c.shown() == 3 && c.pattern == 0, "chain: so do next and previous");
	c.waitForEnd = true;
	c.choose(1);
	check(c.shown() == 1 && c.queued == -1, "chain: nothing is ever held back in a chain");
	c.waitForEnd = false;

	// Out of the chain, the pattern on show is the one that plays.
	for (int i = 0; i < 10; i++) c.clock(); // into the second pattern
	c.choose(3);
	c.setChain(false);
	check(c.pattern == 3 && c.shown() == 3 && !c.chain, "chain: switched off, the pattern on show is the one that plays");
	int stepWas = c.step;
	c.clock();
	check(c.step == stepWas + 1 && c.pattern == 3, "chain: and it carries on from the same step, staying in that pattern");
	for (int i = 0; i < 2 * NUM_STEPS; i++) c.clock();
	check(c.pattern == 3, "chain: off, the end of a pattern leads back to its own start");
	c.setChain(false);
	check(c.pattern == 3, "chain: switching it off twice changes nothing");
}

// Runs a clock of `period` samples into a Swing for `steps` steps, as the module does, and
// returns the sample at which each step played.
static std::vector<int> swung(Swing& w, float amount, int period, int steps, int from = 0) {
	std::vector<int> at;
	const float dt = 1.f / SR;
	int index = from;
	for (int i = 0; i < period * steps + period; i++) {
		if (w.process(dt)) { at.push_back(i); index++; }
		if (i % period == 0 && i < period * steps) {
			if (w.flush()) { at.push_back(i); index++; }
			w.mark();
			if (!w.hold(index % 2 == 1, amount)) { at.push_back(i); index++; }
		}
	}
	return at;
}

static void testSwing() {
	check(near(swingPercent(0.f), 50.f, 1e-5f) && near(swingPercent(1.f), 75.f, 1e-5f) && near(swingPercent(0.64f), 66.f, 1e-4f), "swing: the knob runs from 50% to 75%, a triplet feel at about two thirds");
	const int P = 4800;
	Swing even;
	std::vector<int> a = swung(even, 0.f, P, 8);
	bool straight = a.size() == 8;
	for (size_t i = 0; i < a.size(); i++) straight = straight && a[i] == (int) i * P;
	check(straight, "swing: at none, every step plays on its clock");

	// By the second clock it has the time between two, so even the first pair swings.
	Swing full;
	std::vector<int> b = swung(full, 1.f, P, 8);
	bool held = b.size() == 8, onTime = b.size() == 8;
	for (size_t i = 0; i < b.size(); i++) {
		if (i % 2 == 1) held = held && std::abs(b[i] - ((int) i * P + P / 2)) <= 2;
		else onTime = onTime && b[i] == (int) i * P;
	}
	check(held, "swing: at full, the second step of each pair comes half a step late");
	check(onTime, "swing: and the first of each pair stays on its clock");

	Swing triplet;
	std::vector<int> c = swung(triplet, 0.64f, P, 8);
	bool third = c.size() == 8;
	for (size_t i = 3; i < c.size(); i += 2) third = third && std::abs(c[i] - ((int) i * P + (int) (0.32f * P))) <= 2;
	check(third, "swing: at 66%, it comes about a third of a step late");

	// It follows the clock's speed.
	std::vector<int> d = swung(full, 1.f, 1200, 8);
	bool follows = d.size() == 8;
	for (size_t i = 3; i < d.size(); i += 2) follows = follows && std::abs(d[i] - ((int) i * 1200 + 600)) <= 2;
	check(follows, "swing: at a faster clock the delay is shorter to match");

	// The clock stops for a long while and comes back: the old time is kept, so the first held step is not seconds late.
	Swing gap;
	swung(gap, 1.f, P, 4);
	for (int i = 0; i < 20 * P; i++) gap.process(1.f / SR);
	std::vector<int> e = swung(gap, 1.f, P, 4);
	check(e.size() == 4 && std::abs(e[1] - (P + P / 2)) <= 2, "swing: after the clock has stopped and come back, it swings by the time it knew");
	// A clock that really has slowed is taken up one step later.
	Swing slow;
	swung(slow, 1.f, 1200, 4);
	std::vector<int> f = swung(slow, 1.f, P, 6);
	check(f.size() == 6 && std::abs(f[5] - (5 * P + P / 2)) <= 2, "swing: a clock that has really slowed is followed within a couple of steps");

	// A held step the clock catches up with plays at once, not on top of the next but one.
	Swing caught;
	swung(caught, 1.f, P, 4); // knows a long step time
	std::vector<int> g = swung(caught, 1.f, 600, 4, 1); // then a much faster clock, starting on a second step
	bool ordered = g.size() >= 4;
	for (size_t i = 1; i < g.size(); i++) ordered = ordered && g[i] >= g[i - 1];
	check(ordered && g.size() == 4, "swing: every step still plays, in order, when the clock outruns a held one");

	// The same clock counted twice does not upset the time it keeps.
	Swing twice;
	twice.mark();
	for (int i = 0; i < 4800; i++) twice.process(1.f / SR);
	twice.mark();
	for (int i = 0; i < 20; i++) twice.process(1.f / SR);
	twice.mark();
	check(near(twice.period, 0.1f, 1e-3f), "swing: a clock counted twice within a millisecond is one clock");

	Swing h;
	h.mark();
	for (int i = 0; i < 100; i++) h.process(0.001f);
	h.mark();
	check(h.hold(true, 1.f) && h.pending, "swing: a second step is held");
	h.drop();
	bool never = true;
	for (int i = 0; i < 200; i++) never = never && !h.process(0.001f);
	check(never && !h.flush(), "swing: a held step that is dropped never plays");
	check(!h.hold(false, 1.f) && !h.hold(true, 0.f), "swing: a first step, or no swing, is never held");
	h.reset();
	check(h.period == 0.f && !h.hold(true, 1.f), "swing: reset forgets the clock's time");
	h.mark();
	check(!h.hold(true, 1.f), "swing: with only one clock so far there is no time to swing by");
}

static void testExtremes() {
	Rng r;
	r.seed(77u);
	bool ok = true;
	float most = 0.f;
	for (int n = 0; n < 400; n++) {
		int k = n % NUM_VOICES;
		float sr = (n % 3 == 0) ? 44100.f : ((n % 3 == 1) ? 48000.f : 192000.f);
		Settings s;
		s.tune = 4.f * r.bipolar();
		s.decay = 0.5f + 0.5f * r.bipolar();
		s.a = 0.5f + 0.5f * r.bipolar();
		s.b = 0.5f + 0.5f * r.bipolar();
		s.c = 0.5f + 0.5f * r.bipolar();
		s.drive = 0.5f + 0.5f * r.bipolar();
		s.rust = 0.5f + 0.5f * r.bipolar();
		s.level = 1.f;
		if (n % 7 == 0) { s.tune = 9.f; s.a = s.b = s.c = 1.5f; } // beyond the panel's range, as CV can push it
		if (n % 11 == 0) { s.tune = -9.f; s.a = s.b = s.c = -0.5f; }
		Voice v = make(k, 1000u + n);
		v.trigger(1.f, s);
		for (int i = 0; i < 6000; i++) {
			float x = v.process(s, sr);
			ok = ok && std::isfinite(x);
			most = std::max(most, std::fabs(x));
			if (i == 3000) v.trigger(0.7f, s);
		}
	}
	check(ok, "any settings, any engine rate: finite");
	check(most < 20.f, "any settings: within 20 V");
}

// ---------------------------------------------------------------- the later additions

// A voice run on with whatever is fed to it.
static std::vector<float> run(Voice& v, const Settings& s, float seconds, const Feed& f = Feed(), float sr = SR) {
	std::vector<float> out((size_t) (seconds * sr + 0.5f));
	for (float& x : out)
		x = v.process(s, sr, f);
	return out;
}
// The same, with a sine from outside at IN.
static std::vector<float> runWithSine(Voice& v, const Settings& s, float seconds, float hz, float sr = SR) {
	std::vector<float> out((size_t) (seconds * sr + 0.5f));
	Feed f;
	f.plugged = true;
	for (size_t i = 0; i < out.size(); i++) {
		f.in = std::sin(6.2831853f * hz * i / sr);
		out[i] = v.process(s, sr, f);
	}
	return out;
}
static bool same(const std::vector<float>& a, const std::vector<float>& b) {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++) if (a[i] != b[i]) return false;
	return true;
}
// How much of one frequency a stretch of sound holds.
static float partial(const std::vector<float>& x, float hz, float fromS, float toS, float sr = SR) {
	size_t from = (size_t) (fromS * sr), to = std::min(x.size(), (size_t) (toS * sr));
	double re = 0, im = 0;
	for (size_t i = from; i < to; i++) {
		re += x[i] * std::cos(6.283185307 * hz * i / sr);
		im += x[i] * std::sin(6.283185307 * hz * i / sr);
	}
	return to > from ? (float) (2.0 * std::sqrt(re * re + im * im) / (to - from)) : 0.f;
}

static void testAtRest() {
	// With nothing new set, and whatever is fed to it, a voice sounds as it does with nothing fed to it at all.
	for (int k = 0; k < NUM_VOICES; k++) {
		Settings s;
		s.drive = 0.3f;
		s.rust = 0.2f;
		std::vector<float> plain = hit(k, s, 0.5f);
		Voice v = make(k);
		v.trigger(1.f, s);
		Feed f;
		f.gate = true;  // HOLD is off, so a high trigger holds nothing
		f.bend = 0.8f;  // FM is at nothing
		f.in = 0.7f;    // nothing is plugged in
		check(same(run(v, s, 0.5f, f), plain), std::string(voiceName(k)) + ": with nothing new set, what is fed to it changes nothing");
		// CLICK without FILTER, and an effect chosen with RUST at nothing, change nothing either
		Settings t = s;
		t.click = 1.f;
		check(same(hit(k, t, 0.5f), plain), std::string(voiceName(k)) + ": CLICK does nothing while FILTER is open");
		for (int e = CHORUS; e < NUM_EFFECTS; e++) {
			Settings u;
			u.drive = 0.3f;
			Settings clean = u;
			u.effect = e;
			check(same(hit(k, u, 0.5f), hit(k, clean, 0.5f)), std::string(voiceName(k)) + ": " + effectName(e) + " at nothing leaves the sound alone");
		}
	}
	check(std::string(effectName(RUSTS)) == "Rust" && std::string(effectName(CHORUS)) == "Chorus"
	      && std::string(effectName(FLANGE)) == "Flange" && std::string(effectName(PHASE)) == "Phase", "the effects have their names");
}

static void testHold() {
	for (int k = 0; k < NUM_VOICES; k++) {
		const std::string name = voiceName(k);
		Settings s;
		s.decay = 0.3f;
		s.hold = true;
		if (k == SNARE)
			s.a = 0.8f;
		Feed high;
		high.gate = true;
		Voice v = make(k);
		v.trigger(1.f, s);
		std::vector<float> held = run(v, s, 2.f, high);
		check(rms(held, 1.8f, 2.f) > 0.3f * rms(held, 0.05f, 0.25f) && rms(held, 1.8f, 2.f) > 0.05f, name + ": held, it is still sounding two seconds on");
		check(v.env == 1.f && v.holding, name + ": and its envelope has not moved");
		// let go: it dies by DECAY
		std::vector<float> after = run(v, s, 4.f);
		const float want = decaySeconds(k, s.decay) * 8.f / 6.f; // to -80 dB
		check(near(lasts(after), want, 0.05f * want + 0.002f), name + string_f(": let go, it dies as DECAY says (%.3f s, want %.3f)", lasts(after), want));
		check(!v.sounding() && !v.holding, name + ": and is then over");
		// a short trigger is a plain hit, a millisecond longer
		Voice w = make(k);
		w.trigger(1.f, s);
		std::vector<float> brief = run(w, s, 0.001f, high);
		std::vector<float> rest = run(w, s, 4.f);
		Settings off = s;
		off.hold = false;
		const float plain = lasts(hit(k, off, 4.f));
		check(near(0.001f + lasts(rest), plain, 0.0015f), name + string_f(": a short trigger plays a plain hit (%.4f s against %.4f)", 0.001f + lasts(rest), plain));
	}
	// The kick, held, is a note at the pitch TUNE says.
	for (float tune : {0.f, 1.f, -1.f}) {
		Settings s;
		s.hold = true;
		s.tune = tune;
		Feed high;
		high.gate = true;
		Voice v = make(KICK);
		v.trigger(1.f, s);
		std::vector<float> out = run(v, s, 3.f, high);
		const float want = baseHz(KICK) * std::pow(2.f, tune);
		check(near(crossings(out, 2.f, 3.f), want, 1.5f), string_f("the kick held at TUNE %+.0f is at %.1f Hz (want %.1f)", tune, crossings(out, 2.f, 3.f), want));
	}
	// A hit that is not held (the sequencer's) plays plain though HOLD is on.
	{
		Settings s;
		s.hold = true;
		Settings off = s;
		off.hold = false;
		Voice v = make(METAL);
		v.trigger(1.f, s);
		check(same(run(v, s, 1.f), hit(METAL, off, 1.f)), "with HOLD on, a hit whose trigger is not high plays as it always did");
	}
	// Held, then hit again while still held: it goes on being held.
	{
		Settings s;
		s.hold = true;
		Feed high;
		high.gate = true;
		Voice v = make(HAT);
		v.trigger(1.f, s);
		run(v, s, 0.5f, high);
		v.trigger(1.f, s);
		run(v, s, 0.5f, high);
		check(v.env == 1.f && v.holding, "a held voice hit again goes on being held");
	}
}

static void testChoke() {
	for (int k = 0; k < NUM_VOICES; k++) {
		const std::string name = voiceName(k);
		Settings s;
		s.decay = 1.f;
		Voice v = make(k);
		v.trigger(1.f, s);
		std::vector<float> before = run(v, s, 0.05f);
		const float age = v.age;
		v.choke();
		std::vector<float> after = run(v, s, 0.1f);
		check(lasts(after) <= CHOKE_SECONDS + 1.f / SR && lasts(after) > 0.8f * CHOKE_SECONDS, name + string_f(": choked, it is silent within 5 ms (%.2f ms)", lasts(after) * 1000.f));
		check(!v.sounding() && !v.choking, name + ": and is over");
		check(v.age > age, name + ": a choke starts no new hit");
		// what it had left to play, had it not been choked
		Voice w = make(k);
		w.trigger(1.f, s);
		run(w, s, 0.05f);
		check(rms(run(w, s, 0.1f), 0.02f, 0.1f) > 0.05f, name + ": unchoked it would have gone on");
		// and the next hit is whole
		v.trigger(1.f, s);
		Voice fresh = make(k);
		fresh.trigger(1.f, s);
		const float a = peak(run(v, s, 0.05f)), b = peak(run(fresh, s, 0.05f));
		check(near(a, b, 0.25f * b), name + ": the hit after a choke is whole");
	}
	// No click: the kick's steepest step while it closes is no steeper than while it rang.
	{
		Settings s;
		s.decay = 1.f;
		s.a = 0.f; // no pitch drop, so a steady sine
		Voice v = make(KICK);
		v.trigger(1.f, s);
		std::vector<float> before = run(v, s, 0.05f);
		v.choke();
		std::vector<float> after = run(v, s, 0.01f);
		float steepBefore = 0.f, steepAfter = std::fabs(after[0] - before.back());
		for (size_t i = 4800 / 4; i < before.size(); i++) steepBefore = std::max(steepBefore, std::fabs(before[i] - before[i - 1]));
		for (size_t i = 1; i < after.size(); i++) steepAfter = std::max(steepAfter, std::fabs(after[i] - after[i - 1]));
		check(steepAfter <= 1.05f * steepBefore, string_f("a choke does not click (steepest step %.4f, %.4f while ringing)", steepAfter, steepBefore));
	}
	// A silent voice is not choked, and a hit after it plays as ever.
	{
		Settings s;
		Voice v = make(SNARE);
		v.choke();
		check(!v.choking && !v.sounding(), "a choke on a silent voice does nothing");
		v.trigger(1.f, s);
		check(same(run(v, s, 0.5f), hit(SNARE, s, 0.5f)), "and the next hit plays as it always did");
	}
	// A choke lets go of a held voice, in the attack too.
	{
		Settings s;
		s.hold = true;
		Feed high;
		high.gate = true;
		Voice v = make(METAL);
		v.trigger(1.f, s);
		run(v, s, 1.f, high);
		v.choke();
		std::vector<float> after = run(v, s, 0.1f, high);
		check(near(lasts(after), CHOKE_SECONDS, 1.5f / SR) && !v.sounding(), "a choke shuts a held voice, at full level, in 5 ms though its trigger is still high");
		v.trigger(1.f, s);
		v.choke(); // before the attack is done
		check(lasts(run(v, s, 0.1f, high)) <= CHOKE_SECONDS + 2.f / SR, "and one caught in its attack");
	}
}

static void testIn() {
	for (int k = 0; k < NUM_VOICES; k++) {
		const std::string name = voiceName(k);
		Settings s;
		s.decay = 0.6f;
		s.level = 1.f;
		if (k == SNARE) s.b = 0.5f;
		Settings alone = s;
		alone.own = false;
		const float hz = k == SNARE ? snareToneHz(s.b) : (k == HAT ? 12000.f : 500.f);
		// no hit, no sound
		Voice v = make(k);
		check(peak(runWithSine(v, alone, 0.1f, hz)) == 0.f, name + ": a sound at IN is not heard until the voice is hit");
		v.trigger(1.f, alone);
		std::vector<float> out = runWithSine(v, alone, 0.4f, hz);
		const float top = peak(out);
		check(finite(out) && near(top, levelVolts(1.f), 0.2f * levelVolts(1.f)),
		      name + string_f(": hit, it comes through as loud as the voice's own sound (%.2f V against %.2f)", top, levelVolts(1.f)));
		// it dies with the hit
		check(rms(out, 0.3f, 0.4f) < 0.5f * rms(out, 0.005f, 0.05f), name + ": and dies away with the hit");
		// its own sound left out and nothing coming in: silence, though it is sounding
		Voice q = make(k);
		q.trigger(1.f, alone);
		Feed empty;
		empty.plugged = true;
		check(peak(run(q, alone, 0.1f, empty)) < 1e-6f && q.sounding(), name + ": with its own sound left out and silence at IN, nothing is heard");
		// its own sound kept and silence coming in: as ever
		Voice r = make(k);
		r.trigger(1.f, s);
		check(same(run(r, s, 0.4f, empty), hit(k, s, 0.4f)), name + ": with silence at IN and its own sound kept, it sounds as it always did");
		// both together are more than either
		Voice b = make(k);
		b.trigger(1.f, s);
		std::vector<float> both = runWithSine(b, s, 0.4f, hz);
		check(difference(both, out) > 0.5f * rms(hit(k, s, 0.4f)), name + string_f(": kept, its own sound is there beside the one from outside (%.3f against %.3f)", difference(both, out), rms(hit(k, s, 0.4f))));
	}
	// The snare's TONE tunes what comes in; the hat's FILTER takes the bottom off it.
	{
		Settings s;
		s.own = false;
		s.decay = 1.f;
		s.b = 0.8f;
		Voice a = make(SNARE), b = make(SNARE);
		a.trigger(1.f, s);
		b.trigger(1.f, s);
		const float at = rms(runWithSine(a, s, 0.2f, snareToneHz(0.8f)), 0.02f, 0.2f), under = rms(runWithSine(b, s, 0.2f, snareToneHz(0.8f) / 8.f), 0.02f, 0.2f);
		check(at > 10.f * under, string_f("the snare's TONE tunes what comes in (%.3f at it, %.3f three octaves under)", at, under));
		Settings h;
		h.own = false;
		h.decay = 1.f;
		h.b = 0.8f;
		Voice c = make(HAT), d = make(HAT);
		c.trigger(1.f, h);
		d.trigger(1.f, h);
		const float above = rms(runWithSine(c, h, 0.2f, 15000.f), 0.02f, 0.2f), below = rms(runWithSine(d, h, 0.2f, 200.f), 0.02f, 0.2f);
		check(above > 10.f * below, string_f("the hat's FILTER takes the bottom off what comes in (%.3f above, %.3f below)", above, below));
	}
	// What comes in meets the damage like the voice's own sound.
	{
		Settings s;
		s.own = false;
		s.decay = 1.f;
		Settings rusty = s;
		rusty.rust = 0.8f;
		Voice a = make(KICK), b = make(KICK);
		a.trigger(1.f, s);
		b.trigger(1.f, rusty);
		std::vector<float> clean = runWithSine(a, s, 0.2f, 300.f), rusted = runWithSine(b, rusty, 0.2f, 300.f);
		check(changes(rusted, 0.02f, 0.2f) < 0.5f * changes(clean, 0.02f, 0.2f), "RUST holds what comes in as it holds the voice's own sound");
	}
}

static void testFm() {
	check(fmCycles(0.f) == 0.f && near(fmCycles(1.f), 2.f, 1e-6f) && near(fmCycles(0.5f), 0.5f, 1e-6f) && near(fmCycles(7.f), 2.f, 1e-6f),
	      "FM pushes the oscillators up to two cycles either way, slowly at first");
	// It moves the phase, not the pitch: a steady push leaves the voice where TUNE has it.
	for (float push : {1.f, -1.f}) {
		Settings s;
		s.hold = true;
		s.fm = 1.f;
		Feed f;
		f.gate = true;
		f.bend = push;
		Voice v = make(KICK);
		v.trigger(1.f, s);
		std::vector<float> out = run(v, s, 3.f, f);
		check(near(crossings(out, 2.f, 3.f), baseHz(KICK), 1.5f), string_f("a steady push of %+.0f leaves the kick's pitch where it was (%.1f Hz)", push, crossings(out, 2.f, 3.f)));
	}
	// A silent neighbour bends nothing, and FM at nothing is not bent.
	for (int k = 0; k < NUM_VOICES; k++) {
		Settings s;
		s.fm = 1.f;
		Settings off;
		check(same(hit(k, s, 0.5f), hit(k, off, 0.5f)), std::string(voiceName(k)) + ": a silent neighbour bends nothing");
	}
	// At audio rate, the neighbour's pitch appears either side of the voice's own, as strong as the
	// arithmetic of FM says: for a push of b radians the first pair stands at J1(b) of the whole.
	{
		Settings s;
		s.hold = true;
		s.tune = 2.f;
		s.fm = 0.2f; // 0.08 of a cycle: 0.503 radians, for which J1 is 0.2435 and J0 0.9377
		Settings off = s;
		off.fm = 0.f;
		const float carrier = baseHz(KICK) * 4.f, neighbour = 70.f;
		std::vector<float> bent(3 * (size_t) SR), straight(bent.size());
		Voice a = make(KICK), b = make(KICK);
		a.trigger(1.f, s);
		b.trigger(1.f, off);
		Feed f;
		f.gate = true;
		for (size_t i = 0; i < bent.size(); i++) {
			f.bend = std::sin(6.2831853f * neighbour * i / SR);
			bent[i] = a.process(s, SR, f);
			straight[i] = b.process(off, SR, f);
		}
		const float up = partial(bent, carrier + neighbour, 2.f, 3.f), down = partial(bent, carrier - neighbour, 2.f, 3.f);
		const float left = partial(bent, carrier, 2.f, 3.f);
		const float none = partial(straight, carrier + neighbour, 2.f, 3.f), whole = partial(straight, carrier, 2.f, 3.f);
		check(near(up / whole, 0.2435f, 0.01f) && near(down / whole, 0.2435f, 0.01f) && near(left / whole, 0.9377f, 0.01f) && none < 0.01f * whole,
		      string_f("bent at audio rate, the kick has the neighbour's pitch either side of its own (%.4f and %.4f of the whole, %.4f left in the middle; %.4f unbent)",
		               down / whole, up / whole, left / whole, none / whole));
		check(finite(bent), "and stays finite");
	}
	// The strength does not depend on how the pitches lie: a neighbour far above the voice bends it as hard.
	{
		Settings s;
		s.hold = true;
		s.fm = 0.2f;
		Voice v = make(KICK);
		v.trigger(1.f, s);
		Feed f;
		f.gate = true;
		std::vector<float> bent(3 * (size_t) SR);
		const float carrier = baseHz(KICK), neighbour = 1900.f;
		for (size_t i = 0; i < bent.size(); i++) {
			f.bend = std::sin(6.2831853f * neighbour * i / SR);
			bent[i] = v.process(s, SR, f);
		}
		const float up = partial(bent, neighbour + carrier, 2.f, 3.f), mid = partial(bent, carrier, 2.f, 3.f);
		check(near(up / mid, 0.2435f / 0.9377f, 0.02f), string_f("a neighbour 35 times higher bends it as hard (%.3f of the middle, want %.3f)", up / mid, 0.2435f / 0.9377f));
	}
	// Every voice is bent: its sound changes when a neighbour pushes it.
	for (int k = 0; k < NUM_VOICES; k++) {
		Settings s;
		s.decay = 0.6f;
		if (k == SNARE) s.a = 0.2f; // mostly the drum body, which is what is bent
		if (k == HAT) s.a = 1.f;    // the squares
		Settings bentS = s;
		bentS.fm = 0.7f;
		Voice a = make(k), b = make(k);
		a.trigger(1.f, s);
		b.trigger(1.f, bentS);
		std::vector<float> plain(9600), bent(9600);
		Feed f;
		for (size_t i = 0; i < plain.size(); i++) {
			f.bend = 0.8f * std::sin(6.2831853f * 333.f * i / SR);
			plain[i] = a.process(s, SR, f);
			bent[i] = b.process(bentS, SR, f);
		}
		check(finite(bent) && difference(plain, bent) > 0.3f * rms(plain), std::string(voiceName(k)) + string_f(": a neighbour pushing it changes its sound (%.2f of it)", difference(plain, bent) / rms(plain)));
		// (the hat comes out louder: its squares, pushed about, have more in them for its high-pass to let through)
		check(near(rms(bent), rms(plain), 0.5f * rms(plain)), std::string(voiceName(k)) + string_f(": and leaves it within half as loud again (%.3f against %.3f)", rms(bent), rms(plain)));
	}
	// A neighbour far too loud pushes half as far again and no further.
	{
		Settings s;
		s.fm = 0.5f;
		Feed loud, most;
		loud.bend = 40.f;
		most.bend = 1.5f;
		Voice a = make(METAL), b = make(METAL);
		a.trigger(1.f, s);
		b.trigger(1.f, s);
		check(same(run(a, s, 0.2f, loud), run(b, s, 0.2f, most)), "a neighbour far too loud pushes half as far again and no further");
	}
	// Every voice has what its neighbour hears: its sound before the damage.
	for (int k = 0; k < NUM_VOICES; k++) {
		Settings s;
		s.drive = 1.f;
		s.rust = 0.9f;
		Voice v = make(k);
		v.trigger(1.f, s);
		float top = 0.f;
		for (int i = 0; i < 4800; i++) {
			v.process(s, SR);
			top = std::max(top, std::fabs(v.raw));
		}
		check(top > 0.3f && top < 3.f, std::string(voiceName(k)) + string_f(": what a neighbour hears of it is around +-1 (%.2f)", top));
		run(v, s, 8.f);
		check(v.raw == 0.f, std::string(voiceName(k)) + ": and nothing once it is over");
	}
}

static void testFilterAndClick() {
	check(near(voiceFilterHz(0.f), 60.f, 0.01f) && near(voiceFilterHz(1.f), 20000.f, 1.f) && near(voiceFilterHz(0.5f), std::sqrt(60.f * 20000.f), 1.f),
	      "FILTER rests anywhere from 60 Hz to 20 kHz");
	check(near(clickSeconds(0.f), 0.005f, 1e-5f) && near(clickSeconds(1.f), 0.15f, 1e-4f), "CLICK's fall is from 5 ms to 150 ms");
	for (int k = 0; k < NUM_VOICES; k++) {
		const std::string name = voiceName(k);
		Settings open;
		open.decay = 0.7f;
		if (k == SNARE) open.a = 0.9f;
		Settings shut = open;
		shut.filter = k == KICK ? 0.f : 0.25f;
		Settings clicked = shut;
		clicked.click = 1.f;
		std::vector<float> a = hit(k, open, 0.6f), b = hit(k, shut, 0.6f), c = hit(k, clicked, 0.6f);
		check(finite(b) && finite(c), name + ": filtered, it stays finite");
		if (k != KICK) {
			check(rms(b, 0.f, 0.1f) < 0.7f * rms(a, 0.f, 0.1f), name + string_f(": FILTER low darkens it (%.3f against %.3f)", rms(b, 0.f, 0.1f), rms(a, 0.f, 0.1f)));
			// the click: bright at first, then as dark as without it
			check(rms(c, 0.f, 0.02f) > 2.f * rms(b, 0.f, 0.02f), name + string_f(": CLICK opens it for the hit (%.3f against %.3f)", rms(c, 0.f, 0.02f), rms(b, 0.f, 0.02f)));
			check(near(rms(c, 0.45f, 0.6f), rms(b, 0.45f, 0.6f), 0.25f * rms(b, 0.45f, 0.6f) + 1e-4f),
			      name + string_f(": and it has closed again half a second on (%.4f against %.4f)", rms(c, 0.45f, 0.6f), rms(b, 0.45f, 0.6f)));
		}
		else {
			// the kick at 55 Hz is under even the lowest FILTER; its click of harmonics is what goes
			Settings sq = open;
			sq.c = 1.f;
			Settings sqShut = sq;
			sqShut.filter = 0.1f;
			check(brightness(hit(k, sqShut, 0.6f), 1000.f) < 0.5f * brightness(hit(k, sq, 0.6f), 1000.f), name + ": FILTER low takes the edge off its square");
		}
	}
	// CLICK's fall takes the time it says, and a harder hit opens further.
	for (float click : {0.f, 0.5f, 1.f}) {
		Settings s;
		s.filter = 0.2f;
		s.click = click;
		s.decay = 1.f;
		Voice v = make(METAL);
		v.trigger(1.f, s);
		run(v, s, clickSeconds(click));
		check(near(v.clickEnv, 0.1f, 0.01f), string_f("CLICK %.1f has come nine tenths of the way back in %.0f ms (%.3f left)", click, clickSeconds(click) * 1000.f, v.clickEnv));
	}
	{
		Settings s;
		s.filter = 0.2f;
		s.click = 1.f;
		Voice hard = make(METAL), softly = make(METAL);
		hard.trigger(1.f, s);
		softly.trigger(0.2f, s);
		hard.process(s, SR);
		softly.process(s, SR);
		check(hard.clickFilter.setHz > 2.f * softly.clickFilter.setHz && near(hard.clickFilter.setHz, 20000.f, 500.f),
		      string_f("a full hit throws it right open, a soft one less far (%.0f Hz, %.0f Hz)", hard.clickFilter.setHz, softly.clickFilter.setHz));
		// with CLICK at nothing it rests where FILTER says
		Settings r = s;
		r.click = 0.f;
		Voice rest = make(METAL);
		rest.trigger(1.f, r);
		rest.process(r, SR);
		check(near(rest.clickFilter.setHz, voiceFilterHz(0.2f), 0.5f), "with CLICK at nothing it stays where FILTER rests");
	}
	// FILTER moved back to full mid-hit takes the filter out again.
	{
		Settings s;
		s.decay = 1.f;
		s.filter = 0.3f;
		Voice v = make(METAL);
		v.trigger(1.f, s);
		run(v, s, 0.05f);
		check(v.filtering, "the filter is in the path while FILTER is below full");
		Settings open = s;
		open.filter = 1.f;
		run(v, open, 0.01f);
		check(!v.filtering && v.clickFilter.low == 0.f, "and out of it when FILTER is full");
	}
}

static void testEffects() {
	for (int e = CHORUS; e < NUM_EFFECTS; e++) {
		const std::string name = effectName(e);
		for (int k = 0; k < NUM_VOICES; k++) {
			const std::string voice = voiceName(k);
			Settings clean;
			clean.decay = 0.6f;
			clean.level = 1.f;
			Settings wet = clean;
			wet.effect = e;
			wet.rust = 1.f;
			std::vector<float> a = hit(k, clean, 1.5f), b = hit(k, wet, 1.5f);
			check(finite(b), voice + ", " + name + " at full: finite");
			check(peak(b) <= 1.34f * std::max(peak(a), levelVolts(1.f)), voice + ", " + name + string_f(" at full: within the voice's level (%.2f V against %.2f)", peak(b), peak(a)));
			double diff = 0, all = 0;
			for (size_t i = 0; i < 9600; i++) { diff += (double) (a[i] - b[i]) * (a[i] - b[i]); all += (double) a[i] * a[i]; }
			check(diff > 0.02 * all, voice + ", " + name + string_f(" at full: it is heard (%.3f of the sound has changed)", (float) std::sqrt(diff / all)));
			check(rms(b, 0.f, 0.3f) > 0.4f * rms(a, 0.f, 0.3f), voice + ", " + name + string_f(" at full: the voice is not lost (%.3f against %.3f)", rms(b, 0.f, 0.3f), rms(a, 0.f, 0.3f)));
			// a little of it is a little
			Settings some = clean;
			some.effect = e;
			some.rust = 0.05f;
			std::vector<float> c = hit(k, some, 1.5f);
			double small = 0;
			for (size_t i = 0; i < 9600; i++) small += (double) (a[i] - c[i]) * (a[i] - c[i]);
			if (e == AGE) // a tape moves the sound in time, so it is judged by its loudness and not sample against sample
				check(near(rms(c, 0.f, 0.3f), rms(a, 0.f, 0.3f), 0.12f * rms(a, 0.f, 0.3f)), voice + ", " + name + ": a little of it changes little");
			else
				check(small < 0.05 * diff + 1e-9, voice + ", " + name + ": a little of it changes little");
		}
		// Hits match: the sweep starts again at each, and nothing is left over from the last.
		{
			Settings s;
			s.effect = e;
			s.rust = 0.8f;
			Voice v = make(KICK);
			v.trigger(1.f, s);
			std::vector<float> first = run(v, s, 1.5f);
			check(!v.sounding(), name + ": a kick through it is over within a second and a half");
			v.trigger(1.f, s);
			if (e == AGE) { // the tape has moved on, so the next hit meets its waver somewhere else
				std::vector<float> second = run(v, s, 1.5f);
				check(near(rms(second, 0.f, 0.3f), rms(first, 0.f, 0.3f), 0.1f * rms(first, 0.f, 0.3f)) && std::fabs(second[0]) < 0.05f,
				      name + ": the next hit is as loud as the first, and starts from nothing");
			}
			else
				check(same(run(v, s, 1.5f), first), name + ": the next hit is the same as the first");
		}
		// It rings on a moment after the hit is over, and then stops for good.
		{
			Settings s;
			s.effect = e;
			s.rust = 1.f;
			s.decay = 0.f;
			Settings dry = s;
			dry.rust = 0.f;
			const float plain = lasts(hit(HAT, dry, 1.f)), with = lasts(hit(HAT, s, 1.f));
			check(with >= plain && with <= plain + Damage::tail(e) + 2.f / SR, name + string_f(": it rings on no longer than a tenth of a second (%.3f s against %.3f)", with, plain));
		}
	}
	// The three are three different sounds.
	{
		std::vector<float> out[NUM_EFFECTS];
		for (int e = 0; e < NUM_EFFECTS; e++) {
			Settings s;
			s.effect = e;
			s.rust = 0.7f;
			out[e] = hit(METAL, s, 0.5f);
		}
		bool differ = true;
		for (int a = 0; a < NUM_EFFECTS; a++)
			for (int b = a + 1; b < NUM_EFFECTS; b++)
				differ = differ && !same(out[a], out[b]);
		check(differ, "rust, chorus, flange and phase are four different sounds");
	}
	// The flanger's sweep: its notches move. A steady tone through it changes level as the delay sweeps.
	{
		Settings s;
		s.own = false;
		s.hold = true;
		s.effect = FLANGE;
		s.rust = 1.f;
		Voice v = make(KICK);
		v.trigger(1.f, s);
		std::vector<float> out((size_t) SR);
		Feed f;
		f.plugged = f.gate = true;
		for (size_t i = 0; i < out.size(); i++) {
			f.in = 0.3f * std::sin(6.2831853f * 1000.f * i / SR);
			out[i] = v.process(s, SR, f);
		}
		float low = 1e9f, high = 0.f;
		for (float from = 0.05f; from < 0.9f; from += 0.02f) {
			float r = rms(out, from, from + 0.02f);
			low = std::min(low, r);
			high = std::max(high, r);
		}
		check(high > 2.f * low, string_f("the flanger's notches sweep through a steady tone (%.3f to %.3f)", low, high));
	}
	// Nothing runs away at other rates, or with everything at once.
	for (float sr : {22050.f, 44100.f, 96000.f, 192000.f, 768000.f})
		for (int e = CHORUS; e < NUM_EFFECTS; e++) {
			Settings s;
			s.effect = e;
			s.rust = 1.f;
			s.drive = 1.f;
			s.filter = 0.4f;
			s.click = 1.f;
			s.fm = 1.f;
			s.hold = true;
			Voice v = make(HAT);
			v.trigger(1.f, s);
			Feed f;
			f.gate = f.plugged = true;
			std::vector<float> out((size_t) (0.3f * sr));
			for (size_t i = 0; i < out.size(); i++) {
				f.in = f.bend = (i % 97) / 48.5f - 1.f;
				out[i] = v.process(s, sr, f);
			}
			check(finite(out) && peak(out) < 3.f * levelVolts(1.f), string_f("%s with everything on at %.0f Hz stays finite and in bounds (%.2f V)", effectName(e), sr, peak(out)));
		}
}

static void testLanes() {
	Sequencer q;
	bool plain = true;
	for (int k = 0; k < NUM_VOICES; k++)
		plain = plain && q.length[k] == NUM_STEPS && q.divide[k] == 1 && q.laneStep[k] == -1;
	check(plain && q.count == -1, "a new sequencer's lanes all go round the eight steps, on every clock");
	// as they are, every lane is where the pattern is
	for (int k = 0; k < NUM_VOICES; k++)
		q.on[0][k][(3 * k + 1) % NUM_STEPS] = true;
	bool together = true;
	for (int n = 0; n < 100; n++) {
		unsigned plays = q.clock();
		for (int k = 0; k < NUM_VOICES; k++)
			together = together && q.laneStep[k] == q.step && (((plays >> k) & 1u) != 0) == (q.step == (3 * k + 1) % NUM_STEPS);
	}
	check(together, "and each lane's step is the pattern's");

	// Lengths of 3, 5 and 8 drift apart and meet again after 120 steps.
	Sequencer r;
	r.setLength(KICK, 3);
	r.setLength(SNARE, 5);
	for (int k = 0; k < 3; k++)
		r.on[0][k][0] = true;
	std::vector<int> met;
	int kicks = 0, snares = 0, hats = 0;
	for (int n = 0; n < 241; n++) {
		unsigned plays = r.clock();
		kicks += plays & 1u;
		snares += (plays >> 1) & 1u;
		hats += (plays >> 2) & 1u;
		if ((plays & 7u) == 7u)
			met.push_back(n);
	}
	check(met.size() == 3 && met[0] == 0 && met[1] == 120 && met[2] == 240, "lanes of 3, 5 and 8 steps meet again after 120");
	check(kicks == 81 && snares == 49 && hats == 31, string_f("each has gone round by its own length (%d, %d, %d hits)", kicks, snares, hats));
	// the steps past a lane's length are kept
	Sequencer kept;
	kept.on[0][KICK][6] = true;
	kept.setLength(KICK, 4);
	bool played = false;
	for (int n = 0; n < 32; n++)
		played = played || (kept.clock() & 1u);
	check(!played && kept.on[0][KICK][6], "a step past a lane's length is not played, and is kept");
	kept.setLength(KICK, 8);
	played = false;
	for (int n = 0; n < 8; n++)
		played = played || (kept.clock() & 1u);
	check(played, "and plays again when the lane is its full length");

	// A division: the lane takes every fourth clock.
	Sequencer d;
	d.setDivide(KICK, 4);
	d.on[0][KICK][1] = true;
	d.on[0][HAT][0] = true;
	std::vector<int> kickAt, steps;
	int hatHits = 0;
	for (int n = 0; n < 64; n++) {
		unsigned plays = d.clock();
		if (plays & 1u)
			kickAt.push_back(n);
		hatHits += (plays >> HAT) & 1u;
		steps.push_back(d.laneStep[KICK]);
	}
	check(kickAt.size() == 2 && kickAt[0] == 4 && kickAt[1] == 36, "a lane dividing by four plays its second step on the fifth clock, and again 32 on");
	check(steps[0] == 0 && steps[3] == 0 && steps[4] == 1 && steps[7] == 1 && steps[31] == 7 && steps[32] == 0, "it stays on each step for four clocks");
	check(hatHits == 8, "while the other lanes go round eight times");
	// division and length together
	Sequencer both;
	both.setDivide(SNARE, 2);
	both.setLength(SNARE, 3);
	both.on[0][SNARE][2] = true;
	std::vector<int> at;
	for (int n = 0; n < 18; n++)
		if (both.clock() & 2u)
			at.push_back(n);
	check(at.size() == 3 && at[0] == 4 && at[1] == 10 && at[2] == 16, "a lane of three steps dividing by two comes round every six clocks");

	// A restart brings every lane back to its first step.
	both.restart();
	bool back = both.count == -1;
	for (int k = 0; k < NUM_VOICES; k++)
		back = back && both.laneStep[k] == -1;
	both.on[0][SNARE][0] = true;
	check(back && (both.clock() & 2u) && both.laneStep[SNARE] == 0, "a restart brings every lane back to its first step");

	// The limits.
	Sequencer lim;
	lim.setLength(KICK, 0);
	lim.setLength(SNARE, 99);
	lim.setDivide(HAT, 0);
	lim.setDivide(METAL, 99);
	lim.setLength(-1, 3);
	lim.setDivide(NUM_VOICES, 3);
	check(lim.length[KICK] == 1 && lim.length[SNARE] == NUM_STEPS && lim.divide[HAT] == 1 && lim.divide[METAL] == Sequencer::MOST_DIVIDE, "lengths are held to 1 to 8 and divisions to 1 to 4");
	lim.on[0][KICK][0] = true;
	int ones = 0;
	for (int n = 0; n < 16; n++)
		ones += lim.clock() & 1u;
	check(ones == 16, "a lane of one step plays it on every clock");
	// Whatever the lanes are set to, the count comes round where every lane is at its start.
	bool whole = Sequencer::ROUND % NUM_STEPS == 0;
	for (int by = 1; by <= Sequencer::MOST_DIVIDE; by++)
		for (int len = 1; len <= NUM_STEPS; len++)
			whole = whole && Sequencer::ROUND % (by * len) == 0;
	check(whole, "the count of clocks comes round only where every lane is at its start");
	Sequencer far;
	far.setLength(KICK, 7);
	far.setDivide(KICK, 3);
	for (int n = 0; n < Sequencer::ROUND; n++)
		far.clock();
	check(far.count == Sequencer::ROUND - 1 && far.step == NUM_STEPS - 1, "after a whole round the count is at its end");
	far.clock();
	check(far.count == 0 && far.step == 0 && far.laneStep[KICK] == 0, "and then at its start, every lane with it");

	// In a chain a lane with a place of its own reads it from whichever pattern is playing.
	Sequencer c;
	c.setChain(true);
	c.setDivide(KICK, 4);
	c.on[0][KICK][1] = true; // clocks 4 to 7: pattern 1 is playing
	c.on[1][KICK][2] = true; // clocks 8 to 11: pattern 2
	c.on[0][KICK][3] = true; // clocks 12 to 15: pattern 2 is playing, so this is not read
	std::vector<int> chained;
	for (int n = 0; n < 32; n++)
		if (c.clock() & 1u)
			chained.push_back(n);
	check(chained.size() == 2 && chained[0] == 4 && chained[1] == 8, "in a chain a divided lane reads its step from the pattern playing");
}

static void testRecord() {
	// A hit on time is put on the step playing.
	Sequencer q;
	for (int n = 0; n < 3; n++)
		q.clock(); // step 2
	check(q.record(SNARE, false) == 2 && q.on[0][SNARE][2] && !q.skipNext[SNARE], "a hit just after a step is put on that step");
	check(!(q.clock() & 2u), "and the next step plays as it was");
	// A hit late in the step is put on the next, which does not then play it again.
	check(q.record(KICK, true) == 4 && q.on[0][KICK][4] && q.skipNext[KICK], "a hit more than halfway to the next step is put on the next");
	check(!(q.clock() & 1u) && !q.skipNext[KICK], "which does not play it a second time");
	for (int n = 0; n < 7; n++)
		q.clock();
	check(q.clock() & 1u, "but does the next time round");
	// only ever added
	q.on[0][HAT][5] = true;
	check(q.record(HAT, false) == 4, "a hit is put where the pattern is");
	check(q.on[0][HAT][5] && q.on[0][HAT][4], "and takes no step off");
	// At the end of the pattern the next step is the first.
	Sequencer e;
	for (int n = 0; n < 8; n++)
		e.clock();
	check(e.record(METAL, true) == 0 && e.on[0][METAL][0], "late on the last step, it is put on the first");
	// Before the first clock it is put on the first step, which does not play it again.
	Sequencer b;
	check(b.record(KICK, false) == 0 && b.on[0][KICK][0] && b.skipNext[KICK], "before the first clock it is put on the first step");
	check(!(b.clock() & 1u), "which does not play it again");
	// A restart forgets the step to be left out.
	Sequencer f;
	f.clock();
	f.record(KICK, true);
	f.restart();
	f.on[0][KICK][0] = true;
	check(f.clock() & 1u, "a restart forgets the step that was to be left out");

	// A lane with a length of its own: the step after its last is its first.
	Sequencer l;
	l.setLength(HAT, 3);
	for (int n = 0; n < 3; n++)
		l.clock(); // lane step 2
	check(l.record(HAT, true) == 0 && l.on[0][HAT][0] && !l.on[0][HAT][3], "in a lane of three steps, late on the third goes to the first");
	// A divided lane: its steps are longer, and the nearest is found over the whole of one.
	Sequencer d;
	d.setDivide(SNARE, 2);
	d.clock(); // count 0: the lane's step 0 begins
	check(d.record(SNARE, false) == 0 && d.record(SNARE, true) == 0 && !d.skipNext[SNARE], "in a lane dividing by two, the first clock of a step belongs to it");
	d.clock(); // count 1: its second half
	check(d.record(SNARE, false) == 1 && d.skipNext[SNARE], "and its second clock belongs to the next");
	check(!(d.clock() & 2u), "which then does not play it again");
	Sequencer t;
	t.setDivide(KICK, 4);
	int got[8];
	for (int n = 0; n < 4; n++) {
		t.clock();
		got[2 * n] = t.record(KICK, false);
		got[2 * n + 1] = t.record(KICK, true);
	}
	check(got[0] == 0 && got[1] == 0 && got[2] == 0 && got[3] == 0 && got[4] == 1 && got[5] == 1 && got[6] == 1 && got[7] == 1,
	      "in a lane dividing by four, the first two clocks of a step belong to it and the last two to the next");

	// In a chain it goes into the pattern playing; late on a pattern's last step, into the one about to play.
	Sequencer c;
	c.setChain(true);
	for (int n = 0; n < 10; n++)
		c.clock(); // pattern 2, step 1
	check(c.record(KICK, false) == 1 && c.on[1][KICK][1] && !c.on[0][KICK][1], "in a chain a hit goes into the pattern playing");
	for (int n = 0; n < 6; n++)
		c.clock(); // pattern 2, step 7
	check(c.upcoming() == 2 && c.record(HAT, true) == 0 && c.on[2][HAT][0] && !c.on[1][HAT][0], "late on a pattern's last step, into the one about to play");
	// A pattern waiting its turn: a late hit goes into it if it starts at the next step.
	Sequencer w;
	w.clock();
	w.choose(3);
	check(w.upcoming() == 3 || w.pattern == 3, "a pattern chosen is the one the next clock plays");
	Sequencer ww;
	ww.waitForEnd = true;
	ww.clock();
	ww.clock();
	ww.choose(2);
	check(ww.queued == 2 && ww.upcoming() == 0, "unless it is waiting for this one to end");
	for (int n = 0; n < 6; n++)
		ww.clock();
	check(ww.upcoming() == 2, "which it is about to on the last step");
	check(q.record(-1, false) == -1 && q.record(NUM_VOICES, true) == -1, "a lane that is not there records nothing");

	// Which step is nearer, as the swing shares the time out.
	check(!nearerNext(0.3f, 0.f, true, 0.f), "with no tempo known, a hit belongs to the step playing");
	check(!nearerNext(0.049f, 0.1f, true, 0.f) && nearerNext(0.051f, 0.1f, true, 0.f) && !nearerNext(0.049f, 0.1f, false, 0.f) && nearerNext(0.051f, 0.1f, false, 0.f),
	      "with even steps, halfway is half a step");
	check(!nearerNext(0.074f, 0.1f, true, 1.f) && nearerNext(0.076f, 0.1f, true, 1.f), "at full swing the first step of a pair is long: halfway is three quarters of an even step");
	check(!nearerNext(0.024f, 0.1f, false, 1.f) && nearerNext(0.026f, 0.1f, false, 1.f), "and the second is short: halfway is a quarter");
}


static void loudness() {
	std::printf("\n%-6s %-22s %7s %7s\n", "voice", "settings", "peak V", "RMS V");
	for (int k = 0; k < NUM_VOICES; k++) {
		for (int variant = 0; variant < 5; variant++) {
			Settings s;
			const char* what = "at rest";
			if (variant == 1) { s.a = 0.f; what = "first control at 0"; }
			if (variant == 2) { s.a = 1.f; what = "first control at 1"; }
			if (variant == 3) { s.b = 1.f; s.c = 1.f; what = "second and third at 1"; }
			if (variant == 4) { s.drive = 1.f; what = "full drive"; }
			std::vector<float> out = hit(k, s, 1.f);
			std::printf("%-6s %-22s %7.2f %7.2f\n", voiceName(k), what, peak(out), rms(out, 0.f, 0.1f));
		}
	}
}

// ---------------------------------------------------------------- ratchets

// Plays a pattern for `clocks` clocks of `period` samples with swing `amount`,
// as the module does it, and returns the sample of every hit of `lane`.
static std::vector<int> ratcheted(Sequencer& q, int lane, float amount, int period, int clocks) {
	Swing w;
	Ratchets r;
	std::vector<int> at;
	const float dt = 1.f / 48000.f;
	for (int n = 0; n < clocks * period; n++) {
		unsigned plays = r.process(dt);
		const int before = q.count;
		if (w.process(dt))
			plays |= q.clock();
		if (n % period == 0) {
			if (w.flush())
				plays |= q.clock();
			w.mark();
			if (!w.hold((q.step + 1) % 2 == 1, amount))
				plays |= q.clock();
		}
		if (q.count != before)
			for (int k = 0; k < NUM_VOICES; k++)
				if (q.struck[k] >= 0)
					r.start(k, q.struck[k], stepSeconds(w.period, q.divide[k], q.step % 2 == 1, amount));
		if ((plays >> lane) & 1u)
			at.push_back(n);
	}
	return at;
}

static void testRatchets() {
	// A step's number: one until set, kept while the step is off, copied and cleared with its pattern.
	{
		Sequencer q;
		bool allOne = true;
		for (int p = 0; p < NUM_PATTERNS; p++)
			for (int k = 0; k < NUM_VOICES; k++)
				for (int i = 0; i < NUM_STEPS; i++)
					allOne = allOne && q.hits[p][k][i] == 1;
		check(allOne, "ratchet: every step of a new sequencer sounds once");
		q.setHits(KICK, 2, 3);
		check(q.on[0][KICK][2] && q.hitsAt(KICK, 2) == 3, "ratchet: a number over one sets the step");
		q.toggle(KICK, 2);
		check(!q.on[0][KICK][2] && q.hitsAt(KICK, 2) == 3, "ratchet: a step taken off keeps its number");
		q.toggle(KICK, 2);
		check(q.on[0][KICK][2] && q.hitsAt(KICK, 2) == 3, "ratchet: and has it again when set");
		q.setHits(SNARE, 1, 1);
		check(!q.on[0][SNARE][1], "ratchet: a number of one does not set a step");
		q.setHits(HAT, 0, 99);
		q.setHits(HAT, 1, -4);
		check(q.hitsAt(HAT, 0) == Sequencer::MOST_HITS && q.hitsAt(HAT, 1) == 1, "ratchet: the number is held between one and eight");
		q.copy(0, 2);
		check(q.hits[2][KICK][2] == 3 && q.on[2][KICK][2], "ratchet: a copied pattern takes the numbers with it");
		q.clear(0);
		check(q.hits[0][KICK][2] == 1 && q.hits[2][KICK][2] == 3, "ratchet: a cleared pattern's steps sound once again");
		q.choose(2);
		q.clock();
		q.clock();
		q.clock();
		check(q.struck[KICK] == 3 && q.struck[SNARE] == 0, "ratchet: the clock says how many times each lane's step sounds");
		q.setDivide(SNARE, 2);
		q.clock();
		check(q.struck[SNARE] == -1 && q.struck[KICK] == 0, "ratchet: and which lanes the clock was not for");
	}
	// How long a step lasts.
	{
		check(stepSeconds(0.f, 1, false, 0.f) == 0.f, "ratchet: with the clock's pace unknown a step has no length");
		check(std::fabs(stepSeconds(0.1f, 1, false, 0.f) - 0.1f) < 1e-6f, "ratchet: an even step lasts the clock's step");
		check(std::fabs(stepSeconds(0.1f, 1, false, 1.f) - 0.15f) < 1e-6f, "ratchet: the step before a swung one is long");
		check(std::fabs(stepSeconds(0.1f, 1, true, 1.f) - 0.05f) < 1e-6f, "ratchet: a swung step is short");
		check(std::fabs(stepSeconds(0.1f, 2, true, 1.f) - 0.2f) < 1e-6f, "ratchet: a lane taking every second step has steps twice as long, swung or not");
		check(std::fabs(stepSeconds(0.1f, 3, false, 0.6f) - 0.33f) < 1e-6f, "ratchet: a lane taking every third step goes from an even step to a swung one");
	}
	// Played: the hits of a step fall evenly through it.
	{
		const int period = 6000; // an eighth of a second at 48 kHz
		for (int hits = 2; hits <= Sequencer::MOST_HITS; hits++) {
			Sequencer q;
			q.setHits(KICK, 2, hits);
			q.toggle(KICK, 4);
			std::vector<int> at = ratcheted(q, KICK, 0.f, period, 8);
			bool ok = (int) at.size() == hits + 1 && at[0] == 2 * period && at.back() == 4 * period;
			float worst = 0.f;
			for (int i = 0; ok && i < hits; i++)
				worst = std::max(worst, std::fabs(at[i] - (2 * period + i * (float) period / hits)));
			check(ok && worst <= 1.5f, string_f("ratchet: %d hits fall evenly through the step (within %.1f samples)", hits, worst));
		}
	}
	// Until two clocks have come there is no pace to space them by.
	{
		Sequencer q;
		q.setHits(KICK, 0, 4);
		q.setHits(KICK, 1, 4);
		std::vector<int> at = ratcheted(q, KICK, 0.f, 6000, 2);
		check(at.size() == 5 && at[0] == 0 && at[1] == 6000 && at[2] == 7500, "ratchet: the very first step sounds once, and the second in full");
	}
	// Swing: a swung step's hits are closer, and the one before it wider, and none runs over.
	{
		const int period = 6000;
		Sequencer q;
		q.setHits(HAT, 2, 4);
		q.setHits(HAT, 3, 4);
		q.toggle(HAT, 4);
		std::vector<int> at = ratcheted(q, HAT, 1.f, period, 8);
		// step 2 at 12000, step 3 held to 21000, step 4 at 24000
		bool ok = at.size() == 9 && at[0] == 12000 && at[4] == 21000 && at[8] == 24000;
		check(ok, "ratchet: with swing, each step still starts where the swing puts it");
		if (ok) {
			check(std::abs((at[1] - at[0]) - 2250) <= 2 && std::abs((at[3] - at[2]) - 2250) <= 2, "ratchet: the long step before a swung one spreads its hits through all of it");
			check(std::abs((at[5] - at[4]) - 750) <= 2 && std::abs((at[7] - at[6]) - 750) <= 2, "ratchet: a swung step fits its hits into what is left");
		}
	}
	// A lane of its own length and division ratchets through its own, longer step.
	{
		const int period = 6000;
		Sequencer q;
		q.setDivide(SNARE, 2);
		q.setHits(SNARE, 1, 4);
		std::vector<int> at = ratcheted(q, SNARE, 0.f, period, 8);
		bool ok = at.size() == 4 && at[0] == 2 * period;
		for (int i = 0; ok && i < 4; i++)
			ok = std::abs(at[i] - (2 * period + i * 3000)) <= 2;
		check(ok, "ratchet: a lane taking every second step spreads four hits over two of the clock's steps");
	}
	// What is left of a step is dropped when the lane's next one comes, and when asked.
	{
		Ratchets r;
		r.start(KICK, 4, 0.1f);
		check(r.left[KICK] == 3, "ratchet: four hits leave three to come");
		r.start(KICK, 0, 0.1f);
		check(r.left[KICK] == 0, "ratchet: the lane's next step drops what was left");
		r.start(KICK, 8, 0.1f);
		r.start(SNARE, 2, 0.1f);
		r.reset();
		bool none = true;
		for (int n = 0; n < 9600; n++)
			none = none && r.process(1.f / 48000.f) == 0u;
		check(none, "ratchet: after a reset none is left to play");
		r.start(HAT, 8, 0.008f);
		check(r.left[HAT] == 3, "ratchet: hits are never closer than two milliseconds: fewer are played");
		r.start(HAT, 8, 0.003f);
		check(r.left[HAT] == 0, "ratchet: and a step too short for two sounds once");
		r.start(METAL, 3, 0.03f);
		int count = 0, lanes = 0;
		for (int n = 0; n < 4800; n++) {
			unsigned due = r.process(1.f / 48000.f);
			if (due) {
				count++;
				lanes |= due;
			}
		}
		check(count == 2 && lanes == (1 << METAL), "ratchet: each lane's hits are its own");
	}
}

// AGE: the fifth thing RUST's knob can be.
static void testAge() {
	check(NUM_EFFECTS == 5 && std::string(effectName(AGE)) == "Age" && std::string(effectName(RUSTS)) == "Rust", "AGE is the fifth effect");
	check(near(ageHz(0.f), 20000.f, 1.f) && near(ageHz(1.f), 1500.f, 1.f), "AGE's low-pass runs from 20 kHz to 1.5 kHz");
	{
		Damage d;
		bool same = true;
		for (int i = 0; i < 4800 && same; i++) {
			float x = 0.8f * std::sin(i * 0.3f);
			same = d.process(x, 0.f, 0.f, SR, AGE) == x;
		}
		check(same, "AGE at nothing leaves the sound alone");
	}
	// how much of a sine comes through, once it has settled
	// (by how much of that pitch there is, so that the hiss is not counted)
	auto through = [](float hz, float age) {
		Damage d;
		double re = 0, im = 0;
		for (int i = 0; i < 48000; i++) {
			float x = 0.3f * std::sin(6.2831853f * hz * i / SR);
			float y = d.process(x, 0.f, age, SR, AGE);
			if (i >= 24000 && i < 24480) { // a hundredth of a second: the waver hardly moves in it
				re += y * std::cos(6.2831853 * hz * i / SR);
				im += y * std::sin(6.2831853 * hz * i / SR);
			}
		}
		return (float) (std::sqrt(re * re + im * im) / 240. / 0.3);
	};
	check(through(6000.f, 1.f) < 0.1f * through(200.f, 1.f), string_f("AGE at full takes 6 kHz 20 dB or more below 200 Hz (%.3f, %.3f)", through(6000.f, 1.f), through(200.f, 1.f)));
	check(through(200.f, 1.f) > 0.9f && through(200.f, 1.f) < 3.f, string_f("and a quiet sound comes up against the tape's ceiling, by no more than three times (%.2f)", through(200.f, 1.f)));
	check(through(6000.f, 0.3f) / through(200.f, 0.3f) > 3.f * through(6000.f, 1.f) / through(200.f, 1.f), "less AGE takes less of the top off");
	check(near(through(200.f, 0.02f), 1.f, 0.03f) && near(through(6000.f, 0.02f), 1.f, 0.15f), string_f("a touch of AGE leaves the sound nearly as it was (%.3f, %.3f)", through(200.f, 0.02f), through(6000.f, 0.02f)));
	{
		// a loud sound meets the tape's ceiling, and the pitch wavers
		Damage d;
		float most = 0;
		int ups = 0;
		bool below = false;
		for (int i = 0; i < 96000; i++) {
			float y = d.process(std::sin(6.2831853f * 400.f * i / SR), 0.f, 1.f, SR, AGE);
			most = std::max(most, std::fabs(y));
			if (y < -0.3f) below = true;
			if (i >= 48000 && below && y > 0.3f) { ups++; below = false; }
		}
		check(most <= 1.15f, string_f("AGE keeps a full-size sound near its size (%.2f)", most));
		check(ups >= 396 && ups <= 404, "AGE's waver does not move the pitch off, only about");
		// hiss: it is there under a sound and gone without one
		Damage quiet;
		float under = 0, alone = 0;
		for (int i = 0; i < 48000; i++) {
			float y = quiet.process(i < 24000 ? 0.5f : 0.f, 0.f, 1.f, SR, AGE);
			if (i >= 12000 && i < 24000) under = std::max(under, std::fabs(y - 0.5f * 0.f));
			if (i >= 44000) alone = std::max(alone, std::fabs(y));
		}
		check(alone < 1e-3f, string_f("AGE's hiss dies with the sound (%.5f)", alone));
	}
	{
		// the hiss alone: a steady level in, and what comes out moves about it
		Damage d;
		float low = 1e9f, high = -1e9f;
		for (int i = 0; i < 48000; i++) {
			float y = d.process(0.4f, 0.f, 1.f, SR, AGE);
			if (i >= 24000) {
				low = std::min(low, y);
				high = std::max(high, y);
			}
		}
		check(high - low > 0.05f, string_f("AGE adds hiss under a sound (%.3f)", high - low));
	}
	for (int kind = 0; kind < NUM_VOICES; kind++) {
		Settings s;
		s.rust = 0.8f;
		s.effect = AGE;
		Voice v = make(kind);
		v.trigger(1.f, s);
		bool ok = true;
		float most = 0;
		int n = 0;
		for (; n < 48000 * 8 && v.sounding(); n++) {
			float y = v.process(s, SR);
			ok = ok && std::isfinite(y);
			most = std::max(most, std::fabs(y));
		}
		check(ok && most > 0.5f && most <= levelVolts(s.level) * 1.25f && n < 48000 * 8, string_f("%s with AGE sounds, stays near its level and ends (%.2f V)", voiceName(kind), most));
	}
	// the supply: a draw by share is what a voice's own hit is
	{
		Sag a, b;
		a.hit(KICK, 0.7f);
		b.draw(sagCost(KICK) * 0.7f);
		check(a.drawn == b.drawn && a.drawn > 0.f, "a draw on the supply by share is the same as a voice's hit");
	}
}

// A lane on its own plays what a lane of the sequencer's does.
// SHIFT: a pattern's steps a place earlier or later, round the end.
static void testShift() {
	Sequencer q;
	q.toggle(KICK, 0);
	q.toggle(KICK, 4);
	q.setHits(SNARE, 2, 3);
	q.toggle(HAT, 7);
	q.choose(1);
	q.toggle(METAL, 5); // in the second pattern, which is to be left alone
	q.choose(0);
	const Sequencer was = q;
	auto same = [](const Sequencer& a, const Sequencer& b, int p) {
		bool ok = true;
		for (int k = 0; k < NUM_VOICES; k++)
			for (int i = 0; i < NUM_STEPS; i++)
				ok = ok && a.on[p][k][i] == b.on[p][k][i] && a.hits[p][k][i] == b.hits[p][k][i];
		return ok;
	};
	auto count = [](const Sequencer& a, int p, int k) {
		int n = 0;
		for (int i = 0; i < NUM_STEPS; i++)
			n += a.on[p][k][i];
		return n;
	};
	q.shift(0, 1);
	check(q.on[0][KICK][1] && q.on[0][KICK][5] && count(q, 0, KICK) == 2, "shift: a step later puts every hit one place on");
	check(q.on[0][SNARE][3] && q.hits[0][SNARE][3] == 3 && q.hits[0][SNARE][2] == 1 && count(q, 0, SNARE) == 1, "shift: a step's ratchet goes with it");
	check(q.on[0][HAT][0] && count(q, 0, HAT) == 1, "shift: the last step comes round to the first");
	check(same(q, was, 1) && same(q, was, 2) && same(q, was, 3), "shift: the other patterns are left as they were");
	q.restart();
	const unsigned first = q.clock(), second = q.clock();
	check(first == (1u << HAT) && second == (1u << KICK), "shift: and it plays so, the kick now on the second step");
	q.shift(0, -1);
	check(same(q, was, 0), "shift: a step earlier puts it back");
	q.shift(0, -1);
	check(q.on[0][KICK][7] && q.on[0][KICK][3] && count(q, 0, KICK) == 2 && q.on[0][HAT][6], "shift: earlier again, the first step goes round to the last");
	q.shift(0, 1);
	for (int n = 0; n < NUM_STEPS; n++)
		q.shift(0, 1);
	check(same(q, was, 0), "shift: eight steps later is where it began");
	q.shift(0, 9);
	Sequencer one = was;
	one.shift(0, 1);
	check(same(q, one, 0), "shift: nine places is one");
	q.shift(0, -17);
	q.shift(0, 8);
	check(same(q, was, 0), "shift: and seventeen back is one back");
	q.shift(-1, 1);
	q.shift(NUM_PATTERNS, 1);
	q.shift(0, 0);
	check(same(q, was, 0) && same(q, was, 1), "shift: a pattern that does not exist, or no places, changes nothing");

	// A lane with a length of its own goes round that length, and what lies past it stays.
	Sequencer s;
	s.setLength(HAT, 3);
	s.toggle(HAT, 2);
	s.toggle(HAT, 6);
	s.toggle(KICK, 7);
	s.shift(0, 1);
	check(s.on[0][HAT][0] && !s.on[0][HAT][2] && !s.on[0][HAT][3] && s.on[0][HAT][6] && count(s, 0, HAT) == 2, "shift: a lane of three steps goes round its three, and a step past its end stays");
	check(s.on[0][KICK][0] && count(s, 0, KICK) == 1, "shift: while a lane of eight beside it goes round eight");
	s.shift(0, -1);
	s.shift(0, -1);
	check(s.on[0][HAT][1] && s.on[0][HAT][6] && count(s, 0, HAT) == 2 && s.on[0][KICK][6], "shift: and the same going earlier");
	s.setLength(SNARE, 1);
	s.toggle(SNARE, 0);
	s.shift(0, 1);
	check(s.on[0][SNARE][0] && count(s, 0, SNARE) == 1, "shift: a lane of one step has nowhere to go");

	// An expander's lane does the same.
	Lane lane;
	lane.toggle(2, 7);
	lane.setHits(2, 7, 4);
	lane.toggle(0, 3);
	lane.shift(2, 1);
	check(lane.on[2][0] && lane.hitsAt(2, 0) == 4 && !lane.on[2][7] && lane.hitsAt(2, 7) == 1 && lane.on[0][3], "shift: a lane on its own goes round too, with its ratchets, one pattern at a time");
	lane.shift(2, -2);
	check(lane.on[2][6] && lane.hitsAt(2, 6) == 4 && !lane.on[2][0], "shift: and earlier");
	lane.setLength(4);
	lane.shift(0, 1);
	check(lane.on[0][0] && !lane.on[0][3], "shift: round its own length");
	lane.shift(9, 1);
	lane.shift(-1, 1);
	check(lane.on[0][0] && lane.on[2][6], "shift: a pattern that does not exist changes nothing");
}

static void testLane() {
	Lane fresh;
	bool empty = true;
	for (int p = 0; p < NUM_PATTERNS; p++) empty = empty && fresh.isEmpty(p);
	check(empty && fresh.length == NUM_STEPS && fresh.divide == 1 && fresh.laneStep == -1, "a new lane is empty, eight steps long, taking every clock");
	Rng r;
	r.seed(2024u);
	bool same = true, sameRecord = true, sameSteps = true;
	int clocks = 0, records = 0;
	for (int lane = 0; lane < NUM_VOICES; lane++) {
		Sequencer q;
		Lane one;
		for (int n = 0; n < 30000; n++) {
			uint32_t x = r.next();
			const int p = q.shown(), s = (x >> 12) % NUM_STEPS;
			switch (x % 19u) {
				case 0: q.toggle(lane, s); one.toggle(p, s); break;
				case 1: q.setHits(lane, s, 1 + (x >> 16) % 8); one.setHits(p, s, 1 + (x >> 16) % 8); break;
				case 2: q.setLength(lane, (int) ((x >> 8) % 10)); one.setLength((int) ((x >> 8) % 10)); break;
				case 3: q.setDivide(lane, (int) ((x >> 8) % 6)); one.setDivide((int) ((x >> 8) % 6)); break;
				case 4: q.choose((x >> 8) % 4); break;
				case 5: q.setChain((x >> 8) & 1); break;
				case 6: q.waitForEnd = (x >> 8) & 1; break;
				case 7: if ((x >> 8) % 16 == 0) { q.restart(); one.restart(); } break;
				case 8: {
					const bool later = (x >> 8) & 1;
					const int count = q.count, pattern = q.pattern, upcoming = q.upcoming();
					const int a = q.record(lane, later), b = one.record(count, pattern, upcoming, later);
					sameRecord = sameRecord && a == b;
					records++;
					break;
				}
				case 9: { const int from = (x >> 8) % 4, to = (x >> 10) % 4; q.copy(from, to); one.copy(from, to); break; }
				case 10: if ((x >> 8) % 24 == 0) { const int c = (x >> 14) % 4; q.clear(c); one.clear(c); } break;
				case 11: { const int c = (x >> 8) % 4, by = (int) ((x >> 10) % 21) - 10; q.shift(c, by); one.shift(c, by); break; }
				default: {
					q.clock();
					const int struck = one.clock(q.count, q.pattern);
					same = same && struck == q.struck[lane] && one.laneStep == q.laneStep[lane];
					clocks++;
				}
			}
			for (int pp = 0; pp < NUM_PATTERNS && sameSteps; pp++)
				for (int i = 0; i < NUM_STEPS && sameSteps; i++)
					sameSteps = one.on[pp][i] == q.on[pp][lane][i] && one.hits[pp][i] == q.hits[pp][lane][i];
		}
	}
	check(same, string_f("a lane on its own plays what the sequencer's lane does (%d clocks)", clocks));
	check(sameRecord, string_f("and REC puts a hit on the same step (%d hits)", records));
	check(sameSteps, "and its steps and ratchets are the same after every change");
	Lane l;
	l.setHits(2, 3, 4);
	check(l.on[2][3] && l.hitsAt(2, 3) == 4 && !l.isEmpty(2) && l.isEmpty(1), "a ratchet sets its step");
	l.plain(2);
	check(l.on[2][3] && l.hitsAt(2, 3) == 1, "taking the ratchets off leaves the steps");
	check(l.clock(-1, 0) == -1 && l.clock(0, 7) == -1, "a lane given no count, or no such pattern, plays nothing");
	l.setDivide(2);
	check(l.clock(3, 2) == -1 && l.clock(6, 2) == 1 && l.laneStep == 3, "a lane taking every second clock is at its fourth step on the seventh");
}

int main(int argc, char** argv) {
	testNamesAndRanges();
	testEveryVoice();
	testKick();
	testSnare();
	testHat();
	testMetal();
	testDamage();
	testOverload();
	testPan();
	testBandPass();
	testLoop();
	testDuck();
	testFaults();
	testSequencer();
	testChain();
	testSwing();
	testExtremes();
	testAtRest();
	testHold();
	testChoke();
	testIn();
	testFm();
	testFilterAndClick();
	testEffects();
	testLanes();
	testRecord();
	testRatchets();
	testAge();
	testLane();
	testShift();
	if (argc > 1 && std::strcmp(argv[1], "-v") == 0)
		loudness();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
