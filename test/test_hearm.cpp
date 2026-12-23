// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for Hearm's sound engine (src/drum). `test_hearm -v` also prints how loud each voice is.
#include "../src/drum/Hearm.hpp"
#include <algorithm>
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
	if (argc > 1 && std::strcmp(argv[1], "-v") == 0)
		loudness();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
