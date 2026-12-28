// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Grund's voice, checked by numbers: that the sub is a clean sine, that the
// top leaves next to nothing at the note whatever is done to it, that a kick
// puts the wave where PHASE says, ducks it and lets it back, and that the
// rest (FALL, slides, FLOOR, IMPLY, EVEN, tuning) is as the manual says.
#include "../src/grund/Voice.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdarg>
#include <limits>
#include <string>
#include <vector>

using namespace grund;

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

static float hzOf(float volts) { return C4 * std::exp2(volts); }
static float voltsOf(float hz) { return std::log2(hz / C4); }
static double dB(double ratio) { return 20. * std::log10(std::max(ratio, 1e-12)); }

// A voice, its knobs and what came out of it.
struct Rig {
	Voice v;
	Controls c;
	Output o;
	float sr;
	std::vector<float> sub, l, r;
	bool keep = false;
	explicit Rig(float rate = 48000.f) : sr(rate) {
		v.setRate(rate);
		c.a = 0.001f;
		c.s = 1.f;
		c.floorHz = 1.f; // out of the way unless a test wants it
	}
	void step() {
		v.process(c, o);
		if (keep) {
			sub.push_back(o.sub);
			l.push_back(o.topL);
			r.push_back(o.topR);
		}
	}
	void run(double seconds) {
		const long n = (long) std::floor(seconds * sr + 0.5);
		for (long i = 0; i < n; i++)
			step();
	}
	void clear() {
		sub.clear();
		l.clear();
		r.clear();
	}
	// a trigger of a millisecond at KICK; says the sample it rose on
	long kickAt = 0;
	void kick() {
		c.kickPatched = true;
		c.kick = 10.f;
		kickAt = (long) sub.size();
		run(0.001);
		c.kick = 0.f;
	}
};

// How much of a tone at one frequency is in a stretch of sound, as its height (under a Hann window).
static double amp(const std::vector<float>& x, long from, long n, double hz, double sr) {
	double re = 0., im = 0., sum = 0.;
	for (long i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2. * PI * (i + 0.5) / n);
		const double th = 2. * PI * hz * i / sr;
		re += w * x[(size_t) (from + i)] * std::cos(th);
		im += w * x[(size_t) (from + i)] * std::sin(th);
		sum += w;
	}
	return 2. * std::sqrt(re * re + im * im) / sum;
}

// The place in its cycle (0 to 1) a sine at a known pitch was at on the sample `ref`.
static double phaseAt(const std::vector<float>& x, long from, long n, double hz, double sr, long ref) {
	double si = 0., co = 0.;
	for (long i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2. * PI * (i + 0.5) / n);
		const double th = 2. * PI * hz * (double) (from + i - ref) / sr;
		si += w * x[(size_t) (from + i)] * std::sin(th);
		co += w * x[(size_t) (from + i)] * std::cos(th);
	}
	double p = std::atan2(co, si) / (2. * PI);
	return p - std::floor(p);
}

// The pitch of a plain tone, from where it crosses nothing going up.
static double pitchOf(const std::vector<float>& x, long from, long n, double sr) {
	double first = -1., last = -1.;
	long count = 0;
	for (long i = from + 1; i < from + n; i++) {
		const float a = x[(size_t) (i - 1)], b = x[(size_t) i];
		if (a < 0.f && b >= 0.f) {
			const double at = (double) (i - 1) + (double) (-a) / (double) (b - a);
			if (first < 0.)
				first = at;
			last = at;
			count++;
		}
	}
	return count > 1 ? (double) (count - 1) * sr / (last - first) : 0.;
}

static double rms(const std::vector<float>& x, long from, long n) {
	double sum = 0.;
	for (long i = 0; i < n; i++)
		sum += (double) x[(size_t) (from + i)] * x[(size_t) (from + i)];
	return std::sqrt(sum / n);
}

static void fft(std::vector<std::complex<double>>& a) {
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; i++) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
			std::swap(a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const std::complex<double> wl = std::polar(1., -2. * PI / (double) len);
		for (size_t i = 0; i < n; i += len) {
			std::complex<double> w(1., 0.);
			for (size_t k = 0; k < len / 2; k++) {
				const std::complex<double> u = a[i + k], t = a[i + k + len / 2] * w;
				a[i + k] = u + t;
				a[i + k + len / 2] = u - t;
				w *= wl;
			}
		}
	}
}

TEST(at_rest) {
	Rig r;
	r.keep = true;
	r.c.kickPatched = true;
	r.run(0.2);
	bool quiet = true;
	for (size_t i = 0; i < r.sub.size(); i++)
		quiet = quiet && r.sub[i] == 0.f && r.l[i] == 0.f && r.r[i] == 0.f;
	check(quiet && r.o.room == 1.f && r.o.env == 0.f, "with no gate yet every output is at nothing, and ROOM is free");
	r.c.gate = true;
	r.run(0.2);
	check(r.o.env == 1.f, "a gate, and the envelope is up");
	r.c.gate = false;
	r.c.r = 0.05f;
	r.run(1.0);
	check(r.o.env == 0.f && r.o.sub == 0.f && r.o.topL == 0.f && r.o.topR == 0.f, "let go, it dies away to nothing exactly");
}

TEST(the_sub) {
	double worst = -200.;
	bool level = true;
	for (int n = -4; n <= 0; n++) {
		Rig r;
		r.c.pitch = (float) n;
		r.c.gate = true;
		r.run(0.3);
		r.keep = true;
		r.run(2.0);
		const double hz = hzOf((float) n);
		const double a1 = amp(r.sub, 0, (long) r.sub.size(), hz, r.sr);
		level = level && std::fabs(a1 - SUB_VOLTS) < 0.01;
		for (int h = 2; h <= 8; h++)
			worst = std::max(worst, dB(amp(r.sub, 0, (long) r.sub.size(), hz * h, r.sr) / a1));
	}
	std::printf("  (the sub from C0 to C4: its harmonics %.0f dB down at worst)\n", -worst);
	check(level, "the sub at full is a tone of 5 V at the note");
	check(worst < -80., f("its harmonics are more than 80 dB down (%.0f dB)", -worst));
}

// What the top leaves at the note itself, against the sub's full level, in dB.
static double topAtTheNote(float split, int kind, float drive, float reese, float wave, float volts, float res = 0.f) {
	Rig r;
	r.c.sub = 0.f;
	r.c.top = 1.f;
	r.c.split = split;
	r.c.kind = kind;
	r.c.drive = drive;
	r.c.reese = reese;
	r.c.wave = wave;
	r.c.cutoff = 9.f;
	r.c.res = res;
	r.c.pitch = volts;
	r.c.gate = true;
	r.run(0.3);
	r.keep = true;
	r.run(1.0);
	std::vector<float> mono(r.l.size());
	for (size_t i = 0; i < mono.size(); i++)
		mono[i] = 0.5f * (r.l[i] + r.r[i]);
	return dB(amp(mono, 0, (long) mono.size(), hzOf(volts), r.sr) / SUB_VOLTS);
}

TEST(the_top_leaves_the_bottom_alone) {
	double worst = -200., worstLow = -200., worstFour = -200.;
	for (int kind = 0; kind < 3; kind++)
		for (int n = 0; n < 6; n++) {
			const float volts = -3.f + (float) n * 0.4f; // C1 to C3
			worst = std::max(worst, topAtTheNote(2.f, kind, 1.f, 50.f, (float) (n % 2), volts));
			worstLow = std::max(worstLow, topAtTheNote(1.5f, kind, 1.f, 50.f, (float) (n % 2), volts));
			worstFour = std::max(worstFour, topAtTheNote(4.f, kind, 1.f, 50.f, (float) (n % 2), volts));
		}
	const double ringing = topAtTheNote(2.f, 0, 1.f, 50.f, 0.f, -2.f, 1.f);
	std::printf("  (the top at the note, DRIVE and REESE full, against the sub at full: SPLIT 1.5, %.0f dB under; SPLIT 2, %.0f dB; SPLIT 4, %.0f dB; RES full at SPLIT 2, %.0f dB)\n", -worstLow, -worst, -worstFour, -ringing);
	check(worst < -40., f("with SPLIT at twice the note the top is more than 40 dB under the sub at the note, at every note and KIND (%.0f dB)", -worst));
	check(worstFour < worst, "further with SPLIT higher");
	check(worstLow < -15., f("and with SPLIT at its lowest still well under (%.0f dB)", -worstLow));
	check(ringing < -40., f("a ringing filter does not change that (%.0f dB)", -ringing));

	// REESE: the top beats and the bottom does not
	Rig r;
	r.c.reese = 50.f;
	r.c.top = 1.f;
	r.c.pitch = -2.f;
	r.c.gate = true;
	r.run(0.5);
	r.keep = true;
	r.run(10.0);
	std::vector<float> left(r.l.size());
	for (size_t i = 0; i < left.size(); i++)
		left[i] = r.sub[i] + r.l[i];
	double lo = 1e9, hi = -1e9, tlo = 1e9, thi = -1e9;
	const long w = 24000;
	for (long at = 0; at + w <= (long) left.size(); at += w) {
		const double a = dB(amp(left, at, w, hzOf(-2.f), r.sr));
		lo = std::min(lo, a);
		hi = std::max(hi, a);
	}
	for (long at = 0; at + 2400 <= (long) left.size(); at += 2400) {
		const double a = dB(rms(r.l, at, 2400));
		tlo = std::min(tlo, a);
		thi = std::max(thi, a);
	}
	std::printf("  (REESE full for ten seconds: the level at the note moves %.3f dB; the top's own level moves %.1f dB)\n", hi - lo, thi - tlo);
	check(hi - lo < 0.1, f("with REESE full the level at the note does not move by a tenth of a decibel (%.3f dB)", hi - lo));
	check(thi - tlo > 1.5, f("while the top beats (%.1f dB)", thi - tlo));

	// with REESE at nothing the two saws are one, and the two sides alike
	Rig one;
	one.c.reese = 30.f;
	one.c.gate = true;
	one.run(0.7);
	one.c.reese = 0.f;
	one.run(1.0);
	one.keep = true;
	one.run(0.2);
	double diff = 0.;
	for (size_t i = 0; i < one.l.size(); i++)
		diff = std::max(diff, (double) std::fabs(one.l[i] - one.r[i]));
	check(diff < 0.01, f("REESE back at nothing: the second saw falls into step with the first (the sides differ by %.4f V)", diff));
}

TEST(the_kick_sets_the_wave) {
	double worst = 0.;
	for (int n = 0; n < 12; n++)
		for (int p = 0; p < 8; p++) {
			Rig r;
			r.keep = true;
			r.c.pitch = -3.f + (float) n / 6.f;
			r.c.duck = 0.f;
			r.c.phase = (float) p / 8.f;
			r.c.kickPatched = true;
			r.c.gate = true;
			r.run(0.1 + 0.00731 * (n * 8 + p));
			r.kick();
			r.run(0.2);
			const double hz = hzOf(r.c.pitch);
			const long from = r.kickAt + LATENCY + 300;
			const double got = phaseAt(r.sub, from, 7200, hz, r.sr, r.kickAt + LATENCY);
			double off = got - (double) p / 8.;
			off -= std::floor(off + 0.5);
			worst = std::max(worst, std::fabs(off) * 360.);
		}
	std::printf("  (the sub's place at a kick, twelve notes and eight settings of PHASE: within %.3f degrees)\n", worst);
	check(worst < 1., f("at a kick the sub is at PHASE to within a degree (%.3f)", worst));

	// a made-up kick, added to the sub: the same every time with LOCK, and not without
	double spread[2] = {0., 0.};
	for (int lock = 0; lock < 2; lock++) {
		Rig r;
		r.keep = true;
		r.c.pitch = voltsOf(55.f);
		r.c.duck = 0.f;
		r.c.lock = lock == 1;
		r.c.phase = 0.2f;
		r.c.kickPatched = true;
		r.c.gate = true;
		r.run(0.3);
		double lo = 1e9, hi = 0.;
		for (int k = 0; k < 100; k++) {
			r.kick();
			const long at = r.kickAt;
			r.run(0.2127);
			double peak = 0.;
			for (long i = 288; i < 3840; i++) {
				const double t = (double) i / r.sr;
				const double drum = 5. * std::sin(2. * PI * 50. * t) * std::exp(-t / 0.08);
				peak = std::max(peak, std::fabs(drum + r.sub[(size_t) (at + i)]));
			}
			lo = std::min(lo, peak);
			hi = std::max(hi, peak);
		}
		spread[lock] = dB(hi / lo);
	}
	std::printf("  (a hundred kicks against a 55 Hz bass: the peak of the two together varies %.3f dB with LOCK, %.1f dB without)\n", spread[1], spread[0]);
	check(spread[1] < 0.05, f("with LOCK every kick meets the same bass (the peak varies %.3f dB)", spread[1]));
	check(spread[0] > 2., f("without it the peak wanders (%.1f dB)", spread[0]));

	// the restart itself, with no duck to hide it
	double step = 0., own = 0.;
	for (int p = 0; p < 16; p++) {
		Rig r;
		r.keep = true;
		r.c.pitch = voltsOf(55.f);
		r.c.duck = 0.f;
		r.c.phase = (float) p / 16.f;
		r.c.kickPatched = true;
		r.c.gate = true;
		r.run(0.3 + 0.0013 * p);
		for (size_t i = 4800; i + 1 < r.sub.size(); i++)
			own = std::max(own, (double) std::fabs(r.sub[i + 1] - r.sub[i]));
		r.kick();
		r.run(0.02);
		for (size_t i = (size_t) r.kickAt; i + 1 < r.sub.size(); i++)
			step = std::max(step, (double) std::fabs(r.sub[i + 1] - r.sub[i]));
	}
	std::printf("  (a restart with DUCK at nothing, 55 Hz: the largest step from one sample to the next is %.2f%% of the sub's height; the wave's own is %.2f%%)\n", 100. * step / SUB_VOLTS, 100. * own / SUB_VOLTS);
	check(step < 0.03 * SUB_VOLTS, f("a restart with no duck is a dip, not a click: no step over 3%% of the sub's height (%.2f%%)", 100. * step / SUB_VOLTS));

	Rig off;
	off.c.lock = false;
	off.c.kickPatched = true;
	off.c.gate = true;
	off.run(0.1);
	const long before = off.v.restarts();
	off.kick();
	check(off.v.restarts() == before && off.o.room < 1.f, "with LOCK off a kick ducks and does not move the wave");
}

TEST(the_duck) {
	Rig r;
	r.keep = true;
	r.c.pitch = -1.f;
	r.c.kickPatched = true;
	r.c.duck = 0.75f;
	r.c.ret = 0.15f;
	r.c.gate = true;
	r.run(0.2);
	check(r.o.room == 1.f, "before a kick ROOM is free");
	r.kick();
	r.run(0.001);
	check(std::fabs(r.o.room - 0.25f) < 0.01f, f("2 ms after a kick the voice is down by DUCK (ROOM %.3f of free)", r.o.room));
	const double bottom = amp(r.sub, (long) r.sub.size() - 1, 1, 0., r.sr); // not used: the level is read below
	(void) bottom;
	r.run(0.075);
	check(std::fabs(r.o.room - 0.625f) < 0.01f, f("half way through RETURN it is half way back (%.3f)", r.o.room));
	r.run(0.0751);
	check(r.o.room == 1.f, "and after RETURN it is free again");

	// the sound follows
	Rig s;
	s.keep = true;
	s.c.pitch = 0.f;
	s.c.kickPatched = true;
	s.c.duck = 1.f;
	s.c.ret = 0.2f;
	s.c.gate = true;
	s.run(0.2);
	s.kick();
	s.run(0.001 + 1. / 48000.);
	check(s.o.room < 1e-4f && std::fabs(s.o.sub) < 0.001f && std::fabs(s.o.topL) < 0.001f, f("DUCK at full: silence at the bottom (ROOM %.5f, the sub %.5f V)", s.o.room, s.o.sub));
	s.c.duckSubOnly = true;
	float topMost = 0.f, subMost = 0.f;
	for (int i = 0; i < 48; i++) {
		s.step();
		topMost = std::max(topMost, std::fabs(s.o.topL));
		subMost = std::max(subMost, std::fabs(s.o.sub));
	}
	check(subMost < 0.01f && topMost > 0.1f, f("\"Duck the sub only\": the top plays through (%.2f V while the sub is at %.4f V)", topMost, subMost));

	// a kick while it is still coming back does not let it jump up
	Rig k;
	k.c.kickPatched = true;
	k.c.duck = 1.f;
	k.c.ret = 0.3f;
	k.c.gate = true;
	k.run(0.1);
	k.kick();
	k.run(0.1);
	float was = k.o.room, rise = 0.f, least = 1.f;
	const float from = was;
	k.c.kick = 10.f;
	for (int i = 0; i < 97; i++) {
		k.step();
		rise = std::max(rise, k.o.room - was);
		was = k.o.room;
		least = std::min(least, was);
	}
	check(from > 0.1f && from < 0.9f && rise == 0.f && least < 1e-4f, f("a second kick on the way back takes it down from where it was (%.2f), with no jump up", from));
}

TEST(the_fall) {
	Rig r;
	r.keep = true;
	r.c.pitch = -2.f;
	r.c.kickPatched = true;
	r.c.duck = 0.f;
	r.c.fall = 2.f;
	r.c.fallTime = 0.06f;
	r.c.gate = true;
	r.run(0.2);
	const float note = hzOf(-2.f);
	check(std::fabs(1200.f * std::log2(r.o.hz / note)) < 0.01f, "before a kick the pitch is the note");
	r.c.kick = 10.f;
	r.step();
	check(std::fabs(1200.f * std::log2(r.o.hz / (4.f * note))) < 1.f, f("at a kick with FALL at two octaves the pitch is two octaves up (%.2f Hz for a note of %.2f)", r.o.hz, note));
	r.c.kick = 0.f;
	r.run(0.03);
	check(std::fabs(std::log2(r.o.hz / note) - 0.5f) < 0.01f, "half way through TIME it has a quarter of the way left");
	r.run(0.03);
	check(std::fabs(1200.f * std::log2(r.o.hz / note)) < 1.f, "after TIME it is at the note to within a cent");
	r.clear();
	r.run(1.0);
	const double heard = pitchOf(r.sub, 0, (long) r.sub.size(), r.sr);
	check(std::fabs(1200. * std::log2(heard / note)) < 1., f("and the sub is heard there (%.3f Hz)", heard));

	// nothing at KICK: none of it
	Rig n;
	n.c.fall = 4.f;
	n.c.duck = 1.f;
	n.c.kick = 10.f; // a voltage with no cable is nothing
	n.c.gate = true;
	n.run(0.1);
	bool none = n.o.room == 1.f && n.o.hz == hzOf(-2.f) && !n.o.kicked;
	const long starts = n.v.restarts();
	n.c.gate = false;
	n.run(0.01);
	n.c.gate = true;
	n.step();
	none = none && n.o.hz == hzOf(-2.f) && n.o.room == 1.f && n.v.restarts() == starts + 1;
	check(none, "with nothing at KICK there is no fall, no duck, and the wave is moved only by a new note");
}

TEST(notes_and_slides) {
	Rig r;
	r.c.glide = 0.06f;
	r.c.pitch = -2.f;
	r.run(0.01);
	const long zero = r.v.restarts();
	r.c.gate = true;
	r.step();
	check(r.v.restarts() == zero + 1 && r.o.hz == hzOf(-2.f), "a new gate starts the wave from its beginning, at the note");
	r.run(0.1);
	r.c.pitch = -1.f;
	r.step();
	check(r.o.hz < hzOf(-1.9f), "a pitch that changes while the gate is held does not jump");
	r.run(0.03 - 1. / 48000.);
	check(std::fabs(std::log2(r.o.hz / hzOf(-2.f)) - 0.5f) < 0.01f, "half way through GLIDE it is half way there");
	r.run(0.03 + 2. / 48000.);
	check(r.o.hz == hzOf(-1.f) && r.v.restarts() == zero + 1, "after GLIDE it is there, and the wave was not restarted");

	// let go: the pitch stays while the note dies, whatever V/OCT does
	r.c.gate = false;
	r.c.pitch = 0.f;
	r.run(0.02);
	check(r.o.hz == hzOf(-1.f), "with the gate let go the pitch stays where it was");
	r.c.gate = true;
	r.step();
	check(r.o.hz == hzOf(0.f) && r.v.restarts() == zero + 2, "and the next gate jumps to the new note");

	// a pitch that arrives a moment after its gate belongs to it
	r.c.gate = false;
	r.run(0.02);
	r.c.gate = true;
	r.run(5. / 48000.);
	r.c.pitch = -1.5f;
	r.step();
	check(r.o.hz == hzOf(-1.5f), "a pitch that comes five samples after its gate is taken at once");

	// SLIDE
	r.c.gate = false;
	r.run(0.02);
	const long now = r.v.restarts();
	r.c.slide = true;
	r.c.pitch = -2.5f;
	r.c.gate = true;
	r.step();
	check(r.v.restarts() == now && r.o.hz > hzOf(-1.6f), "a gate at SLIDE: the next note does not jump or restart the wave");
	r.run(0.0605);
	check(r.o.hz == hzOf(-2.5f), "and glides to its pitch in GLIDE's time");
	r.c.slide = false;

	Rig g;
	g.c.glide = 0.f;
	g.c.gate = true;
	g.run(0.05);
	g.c.pitch = -1.f;
	g.step();
	check(g.o.hz == hzOf(-1.f), "GLIDE at nothing: a held note's pitch jumps");

	Rig m;
	m.c.startAtNote = false;
	const long first = m.v.restarts();
	m.c.gate = true;
	m.run(0.01);
	check(m.v.restarts() == first, "\"Start the wave at each note\" off: a gate does not restart it");
}

TEST(envelopes_and_accent) {
	Rig r;
	r.c.a = 0.05f;
	r.c.d = 0.2f;
	r.c.s = 0.5f;
	r.c.r = 0.1f;
	r.c.gate = true;
	r.run(0.025);
	check(std::fabs(r.o.env - 0.5f) < 0.01f, "half way through A the envelope is half way up");
	r.run(0.0252);
	check(r.o.env > 0.98f, "after A it is up");
	r.run(0.2);
	check(std::fabs(r.o.env - 0.5f) < 0.012f, f("after D it is at S (%.3f for 0.5)", r.o.env));
	r.c.gate = false;
	r.run(0.1);
	check(r.o.env < 0.011f && r.o.env > 0.f, "after R it is nearly gone");
	r.run(0.2);
	check(r.o.env == 0.f, "and then gone");

	// the filter's own
	Rig e;
	e.keep = true;
	e.c.fAtt = 0.01f;
	e.c.fDec = 0.1f;
	e.c.cutoff = 0.f;
	e.c.env = 1.f;
	e.c.top = 1.f;
	e.c.sub = 0.f;
	e.c.drive = 0.f;
	e.c.reese = 0.f;
	e.c.pitch = -2.f;
	e.c.gate = true;
	e.run(0.01);
	check(e.o.fenv > 0.99f, "the filter's envelope is up after F.ATT");
	e.run(0.1);
	check(std::fabs(e.o.fenv - std::exp(-4.f)) < 0.003f, f("and after F.DEC it is nearly down (%.3f), the gate still held", e.o.fenv));
	e.run(0.5);
	check(e.o.fenv == 0.f && e.o.env == 1.f, "then at nothing, while the note sounds on");
	e.run(0.4);
	const double hz = hzOf(-2.f) * 12.;
	const double bright = amp(e.l, 480, 2400, hz, e.sr), dull = amp(e.l, 43200, 4800, hz, e.sr);
	std::printf("  (the top's twelfth harmonic, CUTOFF down and ENV full: %.0f dB louder in the note's first 60 ms than a second in)\n", dB(bright / dull));
	check(dB(bright / dull) > 20., f("the top is brighter while its envelope is up (%.0f dB at the twelfth harmonic)", dB(bright / dull)));

	double level[2];
	for (int k = 0; k < 2; k++) {
		Rig a;
		a.keep = true;
		a.c.accent = (float) k;
		a.c.gate = true;
		a.run(0.5);
		level[k] = rms(a.sub, 12000, 12000);
	}
	check(std::fabs(dB(level[1] / level[0]) - 12.04) < 0.1, f("ACCENT at nothing is 12 dB under ACCENT at full (%.2f dB)", dB(level[1] / level[0])));
}

TEST(floor_imply_even) {
	// FLOOR: a ladder of semitones across a floor of 40 Hz
	double jump = 0.;
	double last = 0.;
	for (int semi = 0; semi <= 30; semi++) {
		Rig r;
		r.keep = true;
		r.c.floorHz = 40.f;
		const float hz = 19.f * std::exp2((float) semi / 12.f);
		r.c.pitch = voltsOf(hz);
		r.c.gate = true;
		r.run(0.2);
		r.clear();
		r.run(1.0);
		const double level = dB(rms(r.sub, 0, (long) r.sub.size()));
		if (semi > 0)
			jump = std::max(jump, std::fabs(level - last));
		last = level;
	}
	std::printf("  (FLOOR at 40 Hz, semitones from 19 to 107 Hz: the sub's level changes by %.3f dB at most from one to the next)\n", jump);
	check(jump < 0.5, f("across the floor the sub's level changes by less than half a decibel from note to note (%.3f)", jump));
	{
		Rig r;
		r.keep = true;
		r.c.floorHz = 40.f;
		r.c.pitch = voltsOf(30.f);
		r.c.gate = true;
		r.run(0.2);
		r.clear();
		r.run(1.0);
		const double at1 = amp(r.sub, 0, 48000, 30., r.sr), at2 = amp(r.sub, 0, 48000, 60., r.sr);
		check(at1 < 0.001 && std::fabs(at2 - SUB_VOLTS) < 0.01 && std::fabs(r.o.subHz - 60.f) < 0.01f, f("a note of 30 Hz under a floor of 40 has its sub at 60 (%.3f V at 30, %.3f V at 60)", at1, at2));
		r.c.pitch = voltsOf(19.f);
		r.run(0.2);
		check(std::fabs(r.o.subHz - 76.f) < 0.01f, "and a note of 19 Hz has it at 76, two octaves up");
		r.c.pitch = voltsOf(60.f);
		r.run(0.2);
		r.clear();
		r.run(1.0);
		check(std::fabs(amp(r.sub, 0, 48000, 60., r.sr) - SUB_VOLTS) < 0.01 && amp(r.sub, 0, 48000, 120., r.sr) < 0.001, "a note well over the floor is left alone");
	}

	// IMPLY
	{
		Rig r;
		r.keep = true;
		r.c.imply = 1.f;
		r.c.pitch = -2.f;
		r.c.gate = true;
		r.run(0.2);
		r.clear();
		r.run(1.0);
		const double hz = hzOf(-2.f);
		const double a1 = amp(r.sub, 0, 48000, hz, r.sr), a2 = amp(r.sub, 0, 48000, 2. * hz, r.sr), a3 = amp(r.sub, 0, 48000, 3. * hz, r.sr);
		double peak = 0.;
		for (float v : r.sub)
			peak = std::max(peak, (double) std::fabs(v));
		std::printf("  (IMPLY full: %.0f dB less at the note than at nothing; %.2f V at twice and %.2f V at three times it; peak %.2f V)\n", -dB(a1 / SUB_VOLTS), a2, a3, peak);
		check(dB(a1 / SUB_VOLTS) < -60., "IMPLY at full leaves more than 60 dB less at the note");
		check(std::fabs(a2 - 2.5) < 0.01 && std::fabs(a3 - 2.5) < 0.01, "and puts its second and third harmonics there, alike");
		check(peak <= SUB_VOLTS, "no higher than the sub was");
		r.c.imply = 0.5f;
		r.clear();
		r.run(1.0);
		check(std::fabs(amp(r.sub, 0, 48000, hz, r.sr) - 2.5) < 0.01 && std::fabs(amp(r.sub, 0, 48000, 2. * hz, r.sr) - 1.25) < 0.01, "half way, half of each");
	}

	// EVEN
	{
		double level[2][2];
		for (int e = 0; e < 2; e++)
			for (int k = 0; k < 2; k++) {
				Rig r;
				r.keep = true;
				r.c.even = (float) e;
				r.c.pitch = voltsOf(k ? 160.f : 30.f);
				r.c.gate = true;
				r.run(0.2);
				r.clear();
				r.run(0.5);
				level[e][k] = dB(rms(r.sub, 0, (long) r.sub.size()));
			}
		std::printf("  (EVEN full: a note of 30 Hz is %.2f dB over one of 160 Hz, and %.2f V high)\n", level[1][0] - level[1][1], SUB_VOLTS * std::pow(10., 4.5 / 20.));
		check(std::fabs(level[0][0] - level[0][1]) < 0.01, "EVEN at nothing: every note the same level");
		check(std::fabs(level[1][0] - level[1][1] - 9.) < 0.05, f("EVEN at full: 9 dB between 30 Hz and 160 Hz (%.2f)", level[1][0] - level[1][1]));
		check(std::fabs(level[1][0] - level[0][0] - 4.5) < 0.05, "half of it up at the bottom and half down at the top");
	}
	float at = 0.f;
	const float v = subShape(0.25, 30.f, 40.f, 0.f, 0.f, &at);
	check(std::fabs(v) < 1e-5f && at == 60.f, "the shape the screen draws is the one that sounds");
}

TEST(in_tune) {
	double worst = 0.;
	const float rates[3] = {44100.f, 48000.f, 96000.f};
	for (float rate : rates)
		for (int n = -4; n <= 1; n++) {
			Rig r(rate);
			r.keep = true;
			r.c.pitch = (float) n;
			r.c.gate = true;
			r.run(0.2);
			r.clear();
			r.run(3.0);
			const double heard = pitchOf(r.sub, 0, (long) r.sub.size(), rate);
			worst = std::max(worst, std::fabs(1200. * std::log2(heard / (double) hzOf((float) n))));
		}
	std::printf("  (C0 to C5 at 44.1, 48 and 96 kHz: within %.4f cents)\n", worst);
	check(worst < 1., f("in tune to within a cent (%.4f)", worst));
}

TEST(aliases) {
	double worst = -200.;
	for (int kind = 0; kind < 3; kind++)
		for (int wave = 0; wave < 2; wave++) {
			Rig r;
			r.keep = true;
			r.c.pitch = -1.f; // C3
			r.c.sub = 0.f;
			r.c.top = 1.f;
			r.c.drive = 1.f;
			r.c.kind = kind;
			r.c.wave = (float) wave;
			r.c.reese = 0.f;
			r.c.cutoff = 9.f;
			r.c.gate = true;
			r.run(0.5);
			r.clear();
			const size_t N = 65536;
			r.run((double) N / 48000.);
			std::vector<std::complex<double>> a(N);
			for (size_t i = 0; i < N; i++) {
				const double x = 2. * PI * (double) i / (double) N;
				const double w = 0.35875 - 0.48829 * std::cos(x) + 0.14128 * std::cos(2. * x) - 0.01168 * std::cos(3. * x);
				a[i] = w * r.l[i];
			}
			fft(a);
			const double bin = (double) hzOf(-1.f) * (double) N / 48000.;
			double most = 0., stray = 0.;
			for (size_t i = 8; i < N * 20000 / 48000; i++) {
				const double m = std::abs(a[i]);
				const double h = (double) i / bin;
				const bool harmonic = std::fabs(h - std::floor(h + 0.5)) * bin < 7.;
				if (harmonic)
					most = std::max(most, m);
				else
					stray = std::max(stray, m);
			}
			const double under = dB(stray / most);
			if (under > worst)
				worst = under;
		}
	std::printf("  (C3 with DRIVE full, every KIND, saw and square: what is not a harmonic is %.0f dB under the loudest that is, at worst)\n", -worst);
	check(worst < -60., f("aliases under the top are more than 60 dB down (%.0f)", -worst));
}

TEST(what_is_a_kick) {
	Rig r;
	r.c.kickPatched = true;
	int kicks = 0;
	for (int i = 0; i < 48000; i++) {
		r.c.kick = i % 4800 >= 2400 && i % 4800 < 2448 ? 10.f : 0.f;
		r.step();
		kicks += r.o.kicked;
	}
	check(kicks == 10, f("ten triggers are ten kicks (%d)", kicks));
	kicks = 0;
	for (int i = 0; i < 9600; i++) {
		r.c.kick = (i < 48 || (i >= 480 && i < 528)) ? 10.f : 0.f;
		r.step();
		kicks += r.o.kicked;
	}
	check(kicks == 1, "a second trigger 10 ms after the first is not another kick");
	kicks = 0;
	for (int i = 0; i < 9600; i++) {
		r.c.kick = (i < 48 || (i >= 1920 && i < 1968)) ? 10.f : 0.f;
		r.step();
		kicks += r.o.kicked;
	}
	check(kicks == 2, "one 40 ms after is");
	kicks = 0;
	for (int i = 0; i < 48000; i++) {
		const double t = (double) i / 48000.;
		r.c.kick = (float) (8. * std::sin(2. * PI * 48. * t) * std::exp(-t / 0.12));
		r.step();
		kicks += r.o.kicked;
	}
	check(kicks == 1, f("the sound of a kick, 48 Hz dying over a third of a second, is one kick (%d)", kicks));

	Rig h;
	h.c.kick = 10.f;
	h.run(0.01);
	h.c.kickPatched = true;
	kicks = 0;
	for (int i = 0; i < 4800; i++) {
		h.step();
		kicks += h.o.kicked;
	}
	check(kicks == 0, "a jack that is high when its cable goes in is not a kick");
	h.c.kick = 0.f;
	h.run(0.05);
	h.c.kick = 10.f;
	h.step();
	check(h.o.kicked, "once it has been low, it is");
}

TEST(whatever_comes_in) {
	const float bad[6] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 1e30f, -1e30f, 0.f};
	bool finite = true;
	float subMost = 0.f, topMost = 0.f;
	for (int round = 0; round < 12; round++) {
		Rig r(round % 2 ? 44100.f : 96000.f);
		Controls& c = r.c;
		c.kickPatched = true;
		c.top = 1.f;
		c.sub = 1.f;
		c.even = 1.f;
		c.res = 1.f;
		c.drive = 1.f;
		c.env = 1.f;
		c.cutoff = round % 3 == 0 ? 9.f : 0.f;
		c.kind = round % 3;
		c.wave = (float) (round % 2);
		c.reese = 50.f;
		c.split = round % 2 ? 1.5f : 4.f;
		c.fall = 4.f;
		c.floorHz = 20.f;
		for (long i = 0; i < 60000; i++) {
			c.gate = (i / 3000) % 2 == 0;
			c.kick = (i / 2100) % 2 ? 10.f : 0.f;
			c.pitch = -5.f + (float) ((i / 1700) % 9);
			if (round >= 6) {
				const float b = bad[(i / 500 + round) % 6];
				float* into[] = {&c.pitch, &c.accent, &c.glide, &c.imply, &c.floorHz, &c.even, &c.wave, &c.reese, &c.split, &c.drive, &c.cutoff, &c.res, &c.env, &c.kick, &c.duck, &c.phase, &c.fall, &c.sub, &c.top};
				*into[(i / 500) % 19] = b;
			}
			r.step();
			finite = finite && std::isfinite(r.o.sub) && std::isfinite(r.o.topL) && std::isfinite(r.o.topR) && std::isfinite(r.o.room) && std::isfinite(r.o.env);
			if (std::isfinite(r.o.sub))
				subMost = std::max(subMost, std::fabs(r.o.sub));
			if (std::isfinite(r.o.topL))
				topMost = std::max(topMost, std::max(std::fabs(r.o.topL), std::fabs(r.o.topR)));
			if (round >= 6 && i % 500 == 499) {
				const bool patched = c.kickPatched;
				c = Controls();
				c.kickPatched = patched;
				c.top = c.sub = c.even = c.res = c.drive = 1.f;
			}
		}
	}
	std::printf("  (every knob at its ends, and nonsense at every input: the sub reached %.2f V and the top %.2f V)\n", subMost, topMost);
	check(finite, "whatever comes in, every output is a number");
	check(subMost <= 8.5f, f("the sub stays within 8.5 V (%.2f)", subMost));
	check(topMost <= RAIL, f("the top stays within 12 V (%.2f)", topMost));
	check(Voice::rail(40.f) == RAIL && Voice::rail(-40.f) == -RAIL && Voice::rail(3.f) == 3.f, "and L and R are held within 12 V");
}

TEST(what_it_costs) {
	Rig r;
	r.c.kickPatched = true;
	r.c.top = 1.f;
	const auto start = std::chrono::steady_clock::now();
	double sink = 0.;
	for (int i = 0; i < 48000 * 10; i++) {
		r.c.gate = i % 12000 < 9000;
		r.c.kick = i % 24000 < 48 ? 10.f : 0.f;
		r.step();
		sink += r.o.sub + r.o.topL;
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (one voice at 48 kHz: %.2f%% of one core; sum %.1f)\n", 100. * seconds / 10., sink);
	check(seconds / 10. < 0.05, "it costs under 5% of a core");
}

int main() {
	RUN(at_rest);
	RUN(the_sub);
	RUN(the_top_leaves_the_bottom_alone);
	RUN(the_kick_sets_the_wave);
	RUN(the_duck);
	RUN(the_fall);
	RUN(notes_and_slides);
	RUN(envelopes_and_accent);
	RUN(floor_imply_even);
	RUN(in_tune);
	RUN(aliases);
	RUN(what_is_a_kick);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("grund: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
