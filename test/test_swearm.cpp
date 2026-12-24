// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for the Swearm engine: where the seven saws sit, their beating held
// to a clock, a gate that gathers them, the spread into a chord, the wander
// that repeats, and the grit, drive, filter, sub, envelope and LFOs round
// them, each measured against what it says it does.
#include "../src/swarm/Swearm.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace swearm;

static const double PI = 3.14159265358979323846;
static const float SR = 48000.f;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}
static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char buffer[320];
	std::snprintf(buffer, sizeof(buffer), format, a, b, c, d);
	return buffer;
}

// A module's worth: the shared part, one voice, and a clock if asked for.
struct Rig {
	Common common;
	Voice voice;
	VoiceInput in;
	float sr = SR;
	int speed[NUM_LFOS] = {LFO_OFF, LFO_OFF, LFO_OFF};
	bool sync = false;
	long clockEvery = 0; // samples between pulses; 0 is no clock
	long at = 0;
	std::vector<float> l, r;

	Rig() {
		in.cutoff = cutoffOctaves(1.f);
		in.spread = 0.f;
		in.width = 0.f;
	}
	void play(long n) {
		l.clear();
		r.clear();
		for (long i = 0; i < n; i++) {
			const float volts = clockEvery > 0 && at % clockEvery < 48 ? 10.f : 0.f;
			common.process(1.f / sr, clockEvery > 0, volts, speed, sync);
			float a = 0.f, b = 0.f;
			voice.process(in, common, sr, a, b);
			l.push_back(a);
			r.push_back(b);
			at++;
		}
	}
};

static float volts(double hz) { return (float) std::log2(hz / FREQ_C4); }

// How much of one frequency there is, in volts of a sine, under a Hann window.
static double sizeAt(const std::vector<float>& x, double hz, double sr = SR, size_t from = 0) {
	double re = 0, im = 0, sum = 0;
	const size_t n = x.size() - from;
	for (size_t i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / n);
		re += w * x[from + i] * std::cos(2.0 * PI * hz * i / sr);
		im += w * x[from + i] * std::sin(2.0 * PI * hz * i / sr);
		sum += w;
	}
	return 2.0 * std::sqrt(re * re + im * im) / sum;
}
static double rms(const std::vector<float>& x, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, x.size());
	double s = 0;
	for (size_t i = from; i < to; i++)
		s += (double) x[i] * x[i];
	return to > from ? std::sqrt(s / (to - from)) : 0.0;
}
static float most(const std::vector<float>& x, size_t from = 0, size_t to = (size_t) -1) {
	to = std::min(to, x.size());
	float top = 0.f;
	for (size_t i = from; i < to; i++)
		top = std::max(top, std::fabs(x[i]));
	return top;
}
static double apart(const std::vector<float>& a, size_t ia, const std::vector<float>& b, size_t ib, size_t n) {
	double top = 0;
	for (size_t i = 0; i < n; i++)
		top = std::max(top, (double) std::fabs(a[ia + i] - b[ib + i]));
	return top;
}

TEST(laws) {
	check(outerCents(0.f) == 0.f && std::fabs(outerCents(0.25f) - 17.19f) < 0.01f && outerCents(0.5f) == 100.f && outerCents(1.f) == 100.f, f("the detune: gentle, then fast, to a semitone at half (%.2f at a quarter)", outerCents(0.25f)));
	bool rising = true;
	for (int i = 1; i <= 50; i++)
		rising = rising && outerCents(i * 0.01f) > outerCents((i - 1) * 0.01f);
	check(rising, "and it only ever rises");
	check(sawSemis(MIDDLE, 0.5f, 4, 7) == 0.f && std::fabs(sawSemis(6, 0.5f, 4, 7) - 1.f) < 1e-6f && std::fabs(sawSemis(5, 0.5f, 4, 7) - 0.55f) < 1e-6f && std::fabs(sawSemis(4, 0.5f, 4, 7) - 0.2f) < 1e-6f,
		"the pairs at 0.2, 0.55 and 1 of it");
	check(std::fabs(sawSemis(0, 0.5f, 4, 7) + 1.06f) < 1e-6f && std::fabs(sawSemis(2, 0.5f, 4, 7) + 0.212f) < 1e-6f, "the lower of each pair a little further out");
	static const float chord[SAWS] = {-12.f, -5.f, -9.f, 0.f, 3.f, 7.f, 12.f};
	bool all = true;
	for (int i = 0; i < SAWS; i++)
		all = all && sawSemis(i, 1.f, 3, 7) == chord[i];
	check(all, "at full SPREAD: octaves, fifths and thirds, over two octaves");
	float how = 0.f;
	const float third = 0.5f + 1.f / 6.f + 1e-4f;
	check(std::fabs(sawSemis(6, third, 4, 7, how) - 12.f) < 1e-3f && how > 0.999f && std::fabs(sawSemis(5, third, 4, 7, how) - 0.55f) < 1e-2f && how < 0.01f, "the outer pair goes first");
	check(sawSemis(5, 0.5f + 2.f / 6.f + 1e-4f, 4, 7, how) > 6.99f && std::fabs(sawSemis(4, 0.5f + 2.f / 6.f, 4, 7, how) - 0.2f) < 1e-2f, "then the middle pair, then the inner");
	check(inTimeBeats(IN_FREE) == 0 && inTimeBeats(IN_BEAT) == 1 && inTimeBeats(IN_BAR) == 4 && inTimeBeats(IN_4_BARS) == 16, "IN TIME: a beat to four bars");
	check(std::fabs(cutoffHz(0.f) - 20.f) < 1e-3f && std::fabs(cutoffHz(1.f) - 20000.f) < 1.f && std::fabs(cutoffOctaves(0.5f) - std::log2(632.4555f / FREQ_C4)) < 1e-4f, "CUTOFF: 20 Hz to 20 kHz");
	check(std::fabs(attackSeconds(0.f) - 0.001f) < 1e-7f && std::fabs(attackSeconds(1.f) - 5.f) < 1e-3f && std::fabs(decaySeconds(0.f) - 0.005f) < 1e-7f && std::fabs(decaySeconds(1.f) - 10.f) < 1e-3f, "the envelope's times");
	check(bloomSeconds(0.f) == 0.f && bloomSeconds(0.001f) > 0.0099f && std::fabs(bloomSeconds(1.f) - 8.f) < 1e-3f, "BLOOM: at once, then 10 ms to 8 s");
	check(driveGain(0.f) == 1.f && std::fabs(driveGain(1.f) - 31.62f) < 0.01f, "DRIVE: up to 30 dB");
	check(gritBlep(0.f) == 1.f && gritBlep(0.25f) == 0.5f && gritBlep(0.5f) == 0.f && gritHold(0.5f) == 1.f && std::fabs(gritHold(1.f) - 12.f) < 1e-3f, "GRIT: the correction goes, then the hold comes");
}

TEST(notes) {
	check(quantise(0.37f, SCALE_OFF, 0) == 0.37f && std::fabs(quantise(0.37f, SCALE_CHROMATIC, 0) - 4.f / 12.f) < 1e-6f, "the quantiser: off, and chromatic");
	check(std::fabs(quantise(1.f / 12.f, SCALE_MAJOR, 0) - 0.f) < 1e-6f && std::fabs(quantise(3.2f / 12.f, SCALE_MINOR, 0) - 3.f / 12.f) < 1e-6f, "and to a scale");
	int third = 0, fifth = 0;
	chordOver(0.f, SCALE_OFF, 0, third, fifth);
	check(third == 4 && fifth == 7, "with no scale: a major third and a fifth");
	chordOver(0.f, SCALE_MAJOR, 0, third, fifth);
	check(third == 4 && fifth == 7, "C in C major: major");
	chordOver(2.f / 12.f, SCALE_MAJOR, 0, third, fifth);
	check(third == 3 && fifth == 7, "D in C major: minor");
	chordOver(11.f / 12.f - 1.f, SCALE_MAJOR, 0, third, fifth);
	check(third == 3 && fifth == 6, "B in C major: diminished, whatever the octave");
	chordOver(9.f / 12.f, SCALE_MINOR, 9, third, fifth);
	check(third == 3 && fifth == 7, "A in A minor: minor");
	chordOver(2.f / 12.f, SCALE_MAJOR_PENTATONIC, 0, third, fifth);
	check(third == 5 && fifth == 7, "D in C major pentatonic: the nearest notes it has");
}

TEST(one_saw) {
	for (float sr : {44100.f, 48000.f, 96000.f}) {
		Rig rig;
		rig.sr = sr;
		rig.in.mix = 0.f;
		rig.in.pitch = volts(440.0);
		rig.in.cutoff = 8.f;
		rig.play((long) sr);
		double best = 0, bestAt = 0;
		for (double hz = 438.0; hz <= 442.0; hz += 0.05) {
			const double size = sizeAt(rig.l, hz, sr, 4800);
			if (size > best) {
				best = size;
				bestAt = hz;
			}
		}
		check(std::fabs(bestAt - 440.0) < 0.11 && std::fabs(best - 10.0 / PI) < 0.15, f("the middle saw alone at %.0f Hz: A at 440 (%.2f), at a saw's size (%.2f V)", sr, bestAt, best));
		check(most(rig.l, 4800) < 6.6f && most(rig.l, 4800) > 4.5f && rig.l == rig.r, f("5 V, and a little over where the filter rings at its edge; the same on both sides (%.2f)", most(rig.l, 4800)));
	}
	Rig low;
	low.in.mix = 0.f;
	low.in.pitch = 0.f;
	low.play(48000);
	check(sizeAt(low.l, FREQ_C4, SR, 4800) > 3.f, "0 V is C4");
}

TEST(detune) {
	Rig rig;
	rig.in.pitch = volts(440.0);
	rig.in.spread = 0.5f;
	rig.in.mix = 1.f; // the six, without the middle one
	rig.play(4 * 48000);
	bool there = true;
	std::string sizes;
	for (int i = 0; i < SAWS; i++) {
		if (i == MIDDLE)
			continue;
		const double hz = 440.0 * std::pow(2.0, sawSemis(i, 0.5f, 4, 7) / 12.0), size = sizeAt(rig.l, hz, SR, 48000);
		there = there && size > 0.8;
		sizes += f(" %.2f", size);
	}
	check(there && sizeAt(rig.l, 440.0, SR, 48000) < 0.05 && sizeAt(rig.l, 440.0 * std::pow(2.0, 0.8 / 12.0), SR, 48000) < 0.05, "at half SPREAD the six are where the law puts them, and nothing is between (" + sizes + " V)");
	rig.in.mix = 0.5f;
	rig.play(4 * 48000);
	check(sizeAt(rig.l, 440.0, SR, 48000) > 0.8, "with MIX at half the middle one is there too");
	check(rig.voice.level[MIDDLE] == 1.f && rig.voice.level[0] == 1.f, "all seven as loud as each other");
	rig.in.mix = 0.f;
	rig.play(4 * 48000);
	check(sizeAt(rig.l, 440.0 * std::pow(2.0, 1.0 / 12.0), SR, 48000) < 0.01 && rig.voice.level[0] == 0.f, "with MIX at nothing only the middle one");
	// more spread, wider
	Rig less;
	less.in.pitch = volts(440.0);
	less.in.spread = 0.25f;
	less.play(4800);
	check(std::fabs(less.voice.semis[6] - 0.1719f) < 1e-3f && std::fabs(less.voice.semis[0] + 0.1822f) < 1e-3f, f("a quarter of the knob: 17 cents (%.4f, %.4f semitones)", less.voice.semis[6], less.voice.semis[0]));
}

TEST(chord) {
	Rig rig;
	rig.in.pitch = volts(440.0);
	rig.in.spread = 1.f;
	rig.in.third = 3;
	rig.in.fifth = 7;
	rig.play(3 * 48000);
	bool there = true;
	for (int semis : {-12, -9, -5, 0, 3, 7, 12})
		there = there && sizeAt(rig.l, 440.0 * std::pow(2.0, semis / 12.0), SR, 48000) > 0.6;
	check(there && sizeAt(rig.l, 440.0 * std::pow(2.0, 1.0 / 12.0), SR, 48000) < 0.03 && sizeAt(rig.l, 440.0 * std::pow(2.0, 4.0 / 12.0), SR, 48000) < 0.03,
		"at full SPREAD the seven are a minor chord over two octaves, and not a major one");
	rig.in.third = 4;
	rig.play(3 * 48000);
	check(sizeAt(rig.l, 440.0 * std::pow(2.0, 4.0 / 12.0), SR, 48000) > 0.6 && sizeAt(rig.l, 440.0 * std::pow(2.0, 3.0 / 12.0), SR, 48000) < 0.03, "and a major one when the scale has it");
}

TEST(the_clock) {
	Rig rig;
	rig.clockEvery = 24000;
	rig.play(24000 - 10);
	check(!rig.common.locked, "one pulse is not yet a clock");
	rig.play(24000);
	check(rig.common.locked && std::fabs(rig.common.period - 0.5) < 1e-6, f("two are: half a second (%.6f)", rig.common.period));
	rig.play(24000 * 20);
	check(std::fabs(rig.common.beat - (rig.at - 24000) / 24000.0) < 1e-4, f("the count of beats stays with it (%.5f after 20 more)", rig.common.beat));
	// a clock that is a sample early and a sample late by turns
	Rig shaky;
	long next = 0;
	int pulses = 0;
	for (long i = 0; i < 24000L * 200; i++) {
		if (i == next) {
			pulses++;
			next += pulses % 2 ? 23999 : 24001;
		}
		shaky.common.process(1.f / SR, true, i - (next - (pulses % 2 ? 24001 : 23999)) < 48 ? 10.f : 0.f, shaky.speed, false);
	}
	check(std::fabs(shaky.common.beat - std::floor(shaky.common.beat + 0.5)) < 0.01 || std::fabs(shaky.common.beat - (pulses - 2) - 0.0) < 1.0,
		f("an unsteady one is still followed (%.4f beats after %.0f pulses)", shaky.common.beat, (double) pulses));
	rig.clockEvery = 0;
	rig.play(100);
	check(!rig.common.locked, "the cable out: no clock");
	Rig stops;
	stops.clockEvery = 12000;
	stops.play(48000);
	stops.clockEvery = 100000000; // no more pulses, the cable still in
	stops.at = 48;
	stops.play(12000);
	check(stops.common.locked, "a pulse missed: still going");
	stops.play(12000);
	check(!stops.common.locked, "two and a half missed: stopped");
}

TEST(in_time) {
	// 220 Hz and a clock of half a second: 110 cycles to the beat, so if the
	// beating repeats each beat the whole sound does.
	for (int mode : {(int) IN_BEAT, (int) IN_2_BEATS, (int) IN_BAR}) {
		Rig rig;
		rig.clockEvery = 24000;
		rig.in.pitch = volts(220.0);
		rig.in.spread = 0.3f;
		rig.in.width = 1.f;
		rig.in.inTime = mode;
		rig.play(24000 * 3);
		const long span = 24000L * inTimeBeats(mode);
		rig.play(span * 3);
		const double off = std::max(apart(rig.l, 0, rig.l, span, span), apart(rig.r, span, rig.r, 2 * span, span));
		bool whole = true, enough = true;
		for (int i = 0; i < SAWS; i++) {
			const float cycles = rig.voice.lockCycles[i] * inTimeBeats(mode);
			whole = whole && std::fabs(cycles - std::floor(cycles + 0.5f)) < 1e-4f;
			enough = enough && std::fabs(cycles) >= rankOf(i) - 1e-4f;
		}
		check(off < 0.02 && whole && enough, f("IN TIME over %.0f beats: the sound repeats exactly in that time (to %.4f V), each saw a whole number of cycles from the middle", inTimeBeats(mode), off));
		check(most(rig.l) > 2.f && apart(rig.l, 0, rig.l, span / 2, span / 2) > 1.0, "(and not sooner)");
	}
	{
		Rig rig;
		rig.clockEvery = 24000;
		rig.in.pitch = volts(220.0);
		rig.in.spread = 0.3f;
		rig.play(24000 * 6);
		check(apart(rig.l, 24000, rig.l, 48000, 24000) > 1.0, "in FREE it does not");
	}
	{
		// the least it can be: one, two and three cycles
		Rig rig;
		rig.clockEvery = 24000;
		rig.in.pitch = volts(220.0);
		rig.in.spread = 0.01f;
		rig.in.inTime = IN_BEAT;
		rig.play(24000 * 3);
		check(rig.voice.lockCycles[4] == 1.f && rig.voice.lockCycles[5] == 2.f && rig.voice.lockCycles[6] == 3.f && rig.voice.lockCycles[2] == -1.f && rig.voice.lockCycles[0] == -3.f && rig.voice.lockCycles[MIDDLE] == 0.f,
			"with SPREAD barely up: one, two and three cycles a beat either side");
		check(std::fabs(rig.voice.semis[6] - 12.f * std::log2(226.0 / 220.0)) < 1e-3f, f("which at 220 Hz is 6 Hz out (%.3f semitones)", rig.voice.semis[6]));
		rig.in.spread = 0.f;
		rig.play(4800);
		check(rig.voice.lockCycles[6] == 0.f, "and at nothing they are one saw");
		rig.in.spread = 0.5f;
		rig.play(4800);
		check(rig.voice.lockCycles[6] == 6.f || rig.voice.lockCycles[6] == 7.f, f("further up, more of them (%.0f)", rig.voice.lockCycles[6]));
	}
	{
		// any pitch: how loud it is, moment to moment, still repeats
		Rig rig;
		rig.clockEvery = 24000;
		rig.in.pitch = volts(130.8128);
		rig.in.spread = 0.3f;
		rig.in.inTime = IN_BEAT;
		rig.play(24000 * 3);
		rig.play(24000 * 2);
		double worst = 0, range = 0, low = 1e9;
		for (int w = 0; w < 24; w++) {
			const double a = rms(rig.l, w * 1000, w * 1000 + 1000), b = rms(rig.l, 24000 + w * 1000, 24000 + w * 1000 + 1000);
			worst = std::max(worst, std::fabs(a - b));
			range = std::max(range, a);
			low = std::min(low, a);
		}
		Rig loose;
		loose.clockEvery = 24000;
		loose.in.pitch = volts(130.8128);
		loose.in.spread = 0.3f;
		loose.play(24000 * 5);
		double freeWorst = 0;
		for (int w = 0; w < 24; w++)
			freeWorst = std::max(freeWorst, std::fabs(rms(loose.l, 48000 + w * 1000, 48000 + w * 1000 + 1000) - rms(loose.l, 72000 + w * 1000, 72000 + w * 1000 + 1000)));
		check(freeWorst > 2.0 * worst, f("(in FREE it is %.2f V out from one beat to the next)", freeWorst));
		check(worst < 0.3 && range - low > 1.0, f("at a pitch that does not divide the beat, the swell still repeats (to %.3f V, over a swell of %.2f V)", worst, range - low));
	}
	{
		// and it stays with the clock for as long as the clock runs
		Rig rig;
		rig.clockEvery = 24000;
		rig.in.pitch = volts(220.0);
		rig.in.spread = 0.3f;
		rig.in.inTime = IN_BEAT;
		rig.play(24000 * 4);
		rig.play(24000);
		const std::vector<float> early = rig.l;
		rig.play(24000 * 300);
		rig.play(24000);
		// (to the sample but for where the saws drop, where a thousandth of a cycle shows)
		check(apart(early, 0, rig.l, 0, 24000) < 0.3, f("three hundred beats on, the same beat (to %.4f V)", apart(early, 0, rig.l, 0, 24000)));
	}
}

TEST(gather) {
	auto note = [](Rig& rig, long on, long off) {
		rig.in.gate = true;
		rig.play(on);
		std::vector<float> l = rig.l;
		rig.in.gate = false;
		rig.play(off);
		return l;
	};
	for (int gathered = 1; gathered >= 0; gathered--) {
		Rig rig;
		rig.in.gateConnected = true;
		rig.in.gather = gathered == 1;
		rig.in.pitch = volts(220.0);
		rig.in.spread = 0.4f;
		rig.in.width = 1.f;
		rig.in.release = 0.f;
		rig.in.attack = 0.f;
		rig.play(1000);
		const std::vector<float> a = note(rig, 12000, 7003), b = note(rig, 12000, 9001), c = note(rig, 12000, 5000);
		const double off = std::max(apart(a, 0, b, 0, 12000), apart(a, 0, c, 0, 12000));
		if (gathered)
			check(off == 0.0, f("GATHER: every note begins the same way, to the sample (%.6f V apart)", off));
		else
			check(off > 1.0, "without it they run free, and no two notes are alike");
		if (gathered) {
			check(most(a) < 1.75f * FULL_SCALE && most(a, 0, 480) > 1.2f * FULL_SCALE, f("gathered, the seven hit as one saw, held to about 1.6 of one (%.2f V)", most(a)));
			check(rig.voice.coherence < 0.9f, "and then come apart");
		}
	}
	{
		// a gate while it sounds: the swarm it was is faded out, not cut
		Rig rig;
		rig.in.gateConnected = true;
		rig.in.gather = true;
		rig.in.pitch = volts(55.0);
		rig.in.spread = 0.4f;
		rig.in.attack = 0.f;
		rig.in.sub = 1.f;
		rig.in.cutoff = cutoffOctaves(0.45f);
		rig.in.gate = true;
		rig.play(30000);
		float before = 0.f;
		for (size_t i = 1; i < rig.l.size(); i++)
			before = std::max(before, std::fabs(rig.l[i] - rig.l[i - 1]));
		rig.in.gate = false;
		rig.play(37);
		rig.in.gate = true;
		rig.play(2000);
		float after = 0.f;
		for (size_t i = 1; i < rig.l.size(); i++)
			after = std::max(after, std::fabs(rig.l[i] - rig.l[i - 1]));
		check(after < 2.f * before + 0.05f, f("gathered again while sounding: no step bigger than the sound's own (%.3f V against %.3f V)", after, before));
	}
}

TEST(bloom) {
	Rig rig;
	rig.in.gateConnected = true;
	rig.in.gather = true;
	rig.in.pitch = volts(220.0);
	rig.in.spread = 0.5f;
	rig.in.bloom = 0.5f; // 0.28 s
	rig.in.attack = 0.f;
	rig.play(100);
	rig.in.gate = true;
	rig.play(480);
	check(rig.voice.semis[6] < 0.01f && rig.voice.coherence > 0.98f, f("BLOOM: just after the gate the seven are one saw (%.4f semitones out)", rig.voice.semis[6]));
	rig.play((long) (0.5f * bloomSeconds(0.5f) * SR) - 480);
	check(rig.voice.semis[6] > 0.02f && rig.voice.semis[6] < 0.5f, f("half way through its time, part open (%.3f)", rig.voice.semis[6]));
	rig.play((long) (0.6f * bloomSeconds(0.5f) * SR));
	check(std::fabs(rig.voice.semis[6] - 1.f) < 1e-4f, "after it, where SPREAD is set");
	rig.in.gate = false;
	rig.play(10);
	rig.in.gate = true;
	rig.in.bloom = 0.f;
	rig.play(32);
	check(std::fabs(rig.voice.semis[6] - 1.f) < 1e-4f, "with BLOOM at nothing it is there at once");
	rig.in.gather = false;
	rig.in.bloom = 1.f;
	rig.in.gate = false;
	rig.play(10);
	rig.in.gate = true;
	rig.play(32);
	check(std::fabs(rig.voice.semis[6] - 1.f) < 1e-4f, "and with GATHER off BLOOM does nothing");
	// a chord fans out from the one note
	Rig fan;
	fan.in.gateConnected = true;
	fan.in.gather = true;
	fan.in.spread = 1.f;
	fan.in.bloom = 0.3f;
	fan.in.gate = true;
	fan.play(64);
	check(std::fabs(fan.voice.semis[6]) < 0.05f, "a chord starts as one note");
	fan.play((long) (1.1f * bloomSeconds(0.3f) * SR));
	check(std::fabs(fan.voice.semis[6] - 12.f) < 1e-3f && std::fabs(fan.voice.semis[5] - 7.f) < 1e-3f, "and fans out to itself");
}

TEST(wander) {
	Common common;
	common.pattern = 12345;
	bool inside = true, loops = true, still = true;
	for (int i = 0; i < SAWS; i++) {
		for (int s = 0; s < WANDER_STEPS; s++)
			inside = inside && std::fabs(common.place(i, s)) <= 1.f;
		loops = loops && common.place(i, WANDER_STEPS) == common.place(i, 0);
	}
	for (int s = 0; s < WANDER_STEPS; s++)
		still = still && common.place(MIDDLE, s) == 0.f;
	Common other;
	other.pattern = 54321;
	check(inside && loops && still && other.place(0, 3) != common.place(0, 3), "the pattern: sixteen places for each saw, the last leading back to the first, the middle saw left alone, and another pattern another path");

	// 220 Hz and a step of a twentieth of a second: 11 cycles a step
	Rig rig;
	rig.clockEvery = 2400;
	rig.in.pitch = volts(220.0);
	rig.in.spread = 0.2f;
	rig.in.wander = 1.f;
	rig.in.inTime = IN_BAR;
	rig.in.width = 1.f;
	rig.play(2400 * 4);
	float far = 0.f;
	std::vector<float> first;
	const long loop = 2400L * WANDER_STEPS;
	for (int pass = 0; pass < 2; pass++) {
		rig.l.clear();
		std::vector<float> all;
		for (long i = 0; i < loop; i += 16) {
			rig.play(16);
			all.insert(all.end(), rig.l.begin(), rig.l.end());
			far = std::max(far, std::fabs(rig.voice.semis[6] - 12.f * (float) std::log2((220.0 + rig.voice.lockCycles[6] * 20.0) / 220.0)));
		}
		if (pass == 0)
			first = all;
		else
			check(apart(first, 0, all, 0, (size_t) loop) < 0.1, f("WANDER with IN TIME: sixteen steps on, the saws are back and the sound is the same (to %.4f V)", apart(first, 0, all, 0, (size_t) loop)));
	}
	check(far > 0.1f && far <= 0.41f, f("a saw is pushed as far as %.0f cents on the way", far * 100.f));
	check(apart(first, 0, first, 2400 * 4, 2400 * 4) > 1.0, "(and a bar on, within the loop, it is not the same)");
	Rig none = Rig();
	none.clockEvery = 2400;
	none.in.pitch = volts(220.0);
	none.in.spread = 0.2f;
	none.in.inTime = IN_BAR;
	none.play(2400 * 4);
	none.play(2400 * 8);
	check(apart(none.l, 0, none.l, 2400 * 4, 2400 * 4) < 0.02, "(as with no WANDER it would be)");
	// another pattern, another sound; the same one, the same
	auto with = [](uint32_t pattern) {
		Rig r;
		r.common.pattern = pattern;
		r.in.spread = 0.2f;
		r.in.wander = 1.f;
		r.play(48000);
		return r.l;
	};
	const std::vector<float> a = with(7), b = with(7), c = with(8);
	check(a == b && apart(a, 0, c, 0, 48000) > 1.0, "NEW: another pattern is another sound, and a pattern is always the same one");
	// with no clock a step is half a second
	Rig freeRun;
	freeRun.in.wander = 1.f;
	freeRun.play(12000);
	const float quarter = freeRun.common.push[6];
	freeRun.play(12000 - 1);
	check(std::fabs(freeRun.common.push[6]) < 0.01f * std::fabs(quarter) + 1e-4f && quarter != 0.f, "with no clock, a step every half second");
}

TEST(width_and_sub) {
	Rig mono, wide;
	for (Rig* rig : {&mono, &wide}) {
		rig->in.pitch = volts(220.0);
		rig->in.spread = 0.4f;
		rig->in.sub = 0.f;
	}
	wide.in.width = 1.f;
	mono.play(96000);
	wide.play(96000);
	const double powerMono = rms(mono.l) * rms(mono.l) + rms(mono.r) * rms(mono.r), powerWide = rms(wide.l) * rms(wide.l) + rms(wide.r) * rms(wide.r);
	check(mono.l == mono.r && apart(wide.l, 0, wide.r, 0, 96000) > 1.0, "WIDTH: at nothing both sides are the same; at full they are not");
	check(std::fabs(powerWide / powerMono - 1.0) < 0.2, f("and as loud either way (%.2f)", powerWide / powerMono));
	const double outer = 220.0 * std::pow(2.0, sawSemis(6, 0.4f, 4, 7) / 12.0);
	check(sizeAt(wide.r, outer, SR, 48000) > 5.0 * sizeAt(wide.l, outer, SR, 48000) || sizeAt(wide.l, outer, SR, 48000) > 5.0 * sizeAt(wide.r, outer, SR, 48000), "the outer saws all the way to a side");
	wide.in.sub = 1.f;
	wide.in.cutoff = cutoffOctaves(0.f);
	wide.in.drive = 1.f;
	wide.play(96000);
	std::vector<float> across(96000);
	for (size_t i = 0; i < across.size(); i++)
		across[i] = wide.l[i] - wide.r[i];
	check(std::fabs(sizeAt(wide.l, 110.0, SR, 48000) - 4.5) < 0.1 && sizeAt(across, 110.0, SR, 48000) < 0.01,
		f("SUB: a sine an octave down, in the middle, whole whatever the filter and the drive do (%.2f V)", sizeAt(wide.l, 110.0, SR, 48000)));
}

TEST(grit) {
	// A saw high enough that its upper harmonics fold back: the thirteenth of 3520 Hz comes down to 2240 Hz.
	auto folded = [](float grit) {
		Rig rig;
		rig.in.mix = 0.f;
		rig.in.pitch = volts(3520.0);
		rig.in.grit = grit;
		rig.in.cutoff = 8.f;
		rig.play(48000);
		return sizeAt(rig.l, 2240.0, SR, 4800);
	};
	const double clean = folded(0.f), half = folded(0.25f), plain = folded(0.5f);
	check(plain > 0.15 && clean < plain / 4.0 && half > clean && half < plain, f("GRIT: the saws fold back as plain saws do (%.3f V), where at nothing they hardly do (%.3f V)", plain, clean));
	Rig held;
	held.in.mix = 0.f;
	held.in.pitch = volts(220.0);
	held.in.grit = 1.f;
	held.in.cutoff = 8.f;
	held.play(48000);
	Rig not_;
	not_.in.mix = 0.f;
	not_.in.pitch = volts(220.0);
	not_.in.cutoff = 8.f;
	not_.play(48000);
	check(std::fabs(held.voice.holdStep - 1.f / 12.f) < 1e-5f && sizeAt(held.l, 4000.0 - 220.0, SR, 4800) > 20.0 * sizeAt(not_.l, 4000.0 - 220.0, SR, 4800) && std::fabs(rms(held.l) / rms(not_.l) - 1.0) < 0.3,
		f("at full each sample is held for twelve, which puts copies of the note round 4 kHz (%.3f V)", sizeAt(held.l, 4000.0 - 220.0, SR, 4800)));
}

TEST(drive) {
	auto shape = [](float drive, float& top) {
		Rig rig;
		rig.in.mix = 0.f;
		rig.in.pitch = volts(110.0);
		rig.in.drive = drive;
		rig.in.cutoff = 8.f;
		rig.play(48000);
		top = most(rig.l, 4800);
		return rms(rig.l, 4800) / top;
	};
	float none = 0.f, full = 0.f, some = 0.f;
	const double a = shape(0.f, none), b = shape(0.5f, some), c = shape(1.f, full);
	check(std::fabs(a - 0.5) < 0.1 && c > a + 0.15 && b > a && b < c, f("DRIVE: a saw at nothing (%.3f), squarer as it goes (%.3f, %.3f)", a, b, c));
	check(full < 1.2f * FULL_SCALE && full > 0.4f * FULL_SCALE && some < 1.3f * FULL_SCALE, f("and no louder for it (%.2f V, %.2f V)", some, full));
	// nothing stands in the output after the lopsided clipping
	Rig rig;
	rig.in.mix = 0.f;
	rig.in.pitch = volts(110.0);
	rig.in.drive = 1.f;
	rig.play(96000);
	double mean = 0;
	for (size_t i = 48000; i < 96000; i++)
		mean += rig.l[i];
	check(std::fabs(mean / 48000.0) < 0.02, f("nothing left standing (%.4f V)", mean / 48000.0));
	// turning it up from nothing makes no step
	Rig sweep;
	sweep.in.mix = 0.f;
	sweep.in.pitch = volts(55.0);
	sweep.in.cutoff = cutoffOctaves(0.4f);
	sweep.play(24000);
	float before = 0.f, during = 0.f;
	for (size_t i = 4801; i < sweep.l.size(); i++)
		before = std::max(before, std::fabs(sweep.l[i] - sweep.l[i - 1]));
	for (int i = 0; i < 24000; i++) {
		sweep.in.drive = 0.05f * i / 24000.f;
		sweep.play(1);
		static float last = 0.f;
		if (i > 0)
			during = std::max(during, std::fabs(sweep.l[0] - last));
		last = sweep.l[0];
	}
	check(during < 1.5f * before, f("turned up from nothing: no step bigger than the sound's own (%.4f V against %.4f V)", during, before));
}

TEST(filter) {
	auto harmonic = [](float cutoff, float res, int n) {
		Rig rig;
		rig.in.mix = 0.f;
		rig.in.pitch = volts(110.0);
		rig.in.cutoff = cutoff;
		rig.in.resonance = res;
		rig.play(48000);
		return sizeAt(rig.l, 110.0 * n, SR, 9600);
	};
	const float at1k = (float) std::log2(1000.0 / FREQ_C4);
	const double open2 = harmonic(8.f, 0.f, 2), open36 = harmonic(8.f, 0.f, 36), open9 = harmonic(8.f, 0.f, 9);
	const double shut2 = harmonic(at1k, 0.f, 2), shut36 = harmonic(at1k, 0.f, 36), shut9 = harmonic(at1k, 0.f, 9);
	const double passed = 20.0 * std::log10(shut2 / open2), corner = 20.0 * std::log10(shut9 / open9), stopped = 20.0 * std::log10(shut36 / open36);
	check(std::fabs(passed) < 1.0 && corner < -8.0 && corner > -16.0 && stopped < -42.0 && stopped > -54.0,
		f("the filter at 1 kHz: %.1f dB at 220 Hz, %.1f dB at 990 Hz, %.1f dB two octaves up (24 dB an octave)", passed, corner, stopped));
	const double rung = harmonic((float) std::log2(990.0 / FREQ_C4), 1.f, 9), flat = harmonic((float) std::log2(990.0 / FREQ_C4), 0.f, 9);
	check(rung > 4.0 * flat, f("RES lifts what is at the corner (%.1f dB)", 20.0 * std::log10(rung / flat)));
	Rig loud;
	loud.in.pitch = volts(55.0);
	loud.in.spread = 0.5f;
	loud.in.resonance = 1.f;
	loud.in.drive = 1.f;
	bool sound = true;
	for (int i = 0; i < 96000; i++) {
		loud.in.cutoff = -4.f + 12.f * (i % 9600) / 9600.f;
		loud.play(1);
		sound = sound && std::isfinite(loud.l[0]) && std::fabs(loud.l[0]) <= CEILING;
	}
	check(sound, "swept end to end at full RES and DRIVE it stays inside the ceiling");
	// the envelope opens it
	auto bright = [](float env) {
		Rig rig;
		rig.in.mix = 0.f;
		rig.in.pitch = volts(110.0);
		rig.in.cutoff = cutoffOctaves(0.2f); // 80 Hz
		rig.in.env = env;
		rig.in.gateConnected = true;
		rig.in.gate = true;
		rig.in.attack = 0.f;
		rig.in.sustain = 1.f;
		rig.play(48000);
		return sizeAt(rig.l, 1100.0, SR, 9600);
	};
	check(bright(1.f) > 30.0 * bright(0.f) && bright(0.5f) > 3.0 * bright(0.f) && bright(1.f) > 3.0 * bright(0.5f), f("ENV: the envelope opens the filter, by as much as five octaves (%.4f V, %.3f V)", bright(0.f), bright(1.f)));
}

TEST(envelope) {
	Rig rig;
	rig.in.gateConnected = true;
	rig.in.attack = 0.5f; // 70.7 ms
	rig.in.decay = 0.5f;  // 224 ms
	rig.in.sustain = 0.5f;
	rig.in.release = 0.5f;
	rig.in.mix = 0.f;
	rig.play(4800);
	check(most(rig.l) == 0.f && rig.voice.envelope() == 0.f, "with a cable in GATE and no gate: silence");
	rig.in.gate = true;
	const long attack = (long) (attackSeconds(0.5f) * SR), decay = (long) (decaySeconds(0.5f) * SR);
	rig.play(attack * 9 / 10);
	const float nearly = rig.voice.envelope();
	rig.play(attack * 2 / 10);
	check(nearly > 0.85f && nearly < 1.f && rig.voice.stage == 2, f("ATTACK: at the top in its time (%.3f a tenth before)", nearly));
	rig.play(decay);
	check(std::fabs(rig.voice.envelope() - 0.5f) < 0.002f, f("DECAY: down to SUSTAIN in its time (%.4f)", rig.voice.envelope()));
	rig.play(48000);
	check(std::fabs(rig.voice.envelope() - 0.5f) < 1e-4f && std::fabs(most(rig.l, 24000) - 2.7f) < 0.5f, "and held there while the gate is");
	rig.in.gate = false;
	rig.play(decay);
	check(rig.voice.envelope() < 0.5f * 0.0015f && rig.voice.envelope() > 0.f, f("RELEASE: 60 dB down in its time (%.5f)", rig.voice.envelope()));
	rig.play(decay);
	rig.play(100);
	check(rig.voice.envelope() == 0.f && most(rig.l) == 0.f, "and then nothing at all");
	Rig open;
	open.in.mix = 0.f;
	open.play(4800);
	check(open.voice.envelope() > 0.999f && most(open.l, 2400) > 4.5f, "with nothing in GATE it stands open");
	open.in.gateConnected = true;
	open.play(48000);
	check(open.voice.envelope() < 0.01f, "a cable put in, with no gate, lets it fall");
}

TEST(lfos) {
	Rig rig;
	rig.play(48000);
	check(rig.common.lfo[0] == 0.f && rig.common.lfo[1] == 0.f && rig.common.lfo[2] == 0.f, "the LFOs off: nothing");
	rig.speed[0] = LFO_FAST;
	rig.speed[1] = LFO_MEDIUM;
	int tops = 0;
	float last = 0.f, lowest = 1.f, highest = 0.f;
	bool rising = false;
	for (int i = 0; i < 480000; i++) {
		rig.play(1);
		const float v = rig.common.lfo[0];
		if (v > last)
			rising = true;
		else if (v < last) {
			tops += rising;
			rising = false;
		}
		last = v;
		lowest = std::min(lowest, rig.common.lfo[1]);
		highest = std::max(highest, rig.common.lfo[1]);
	}
	check(tops == 13 && lowest >= 0.f && lowest < 0.001f && highest > 0.999f && highest <= 1.f, f("free: the fast one at 1.3 Hz (%.0f times in ten seconds), each from nothing to all", tops));
	check(std::fabs(rig.common.lfoRate(0, LFO_FAST, false) - 1.3f) < 1e-6f, "and says so");
	// with SYNC, a cycle is a whole number of beats and begins on one
	Rig clocked;
	clocked.clockEvery = 24000;
	clocked.sync = true;
	clocked.speed[0] = LFO_FAST;   // a cycle a beat
	clocked.speed[1] = LFO_MEDIUM; // a cycle in two beats
	clocked.play(24000 * 4 + 1);
	const float onBeat = clocked.common.lfo[0], onBeat2 = clocked.common.lfo[1]; // three beats after the clock was found
	clocked.play(12000);
	const float half = clocked.common.lfo[0];
	clocked.play(12000);
	check(onBeat < 0.001f && half > 0.999f && clocked.common.lfo[0] < 0.001f, f("SYNC: the fast one from nothing on a beat to all between them (%.4f, %.4f)", onBeat, half));
	check(onBeat2 > 0.999f && clocked.common.lfo[1] < 0.001f && std::fabs(clocked.common.lfoRate(1, LFO_MEDIUM, true) - 1.f) < 1e-3f, "the middle one a cycle in two beats");
	// what they do is the module's to add; here only that SPREAD moves the saws as it is moved
	Rig moved;
	moved.in.spread = 0.3f;
	moved.play(64);
	const float still = moved.voice.semis[6];
	moved.in.spread = 0.3f + LFO_SPREAD_DEPTH;
	moved.play(64);
	check(moved.voice.semis[6] > still + 0.5f, "and SPREAD follows what is added to it");
}

TEST(survives_anything) {
	uint32_t seed = 99;
	auto next = [&]() {
		seed ^= seed << 13;
		seed ^= seed >> 17;
		seed ^= seed << 5;
		return (seed >> 8) * (1.f / 16777216.f);
	};
	const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 1e30f, -1e30f};
	bool sound = true;
	for (float sr : {11025.f, 44100.f, 48000.f, 192000.f}) {
		Rig rig;
		rig.sr = sr;
		for (int round = 0; round < 300; round++) {
			auto any = [&](float low, float high) { return next() < 0.04f ? bad[(int) (next() * 4.99f)] : low + (high - low) * next() * (next() < 0.1f ? 3.f : 1.f); };
			VoiceInput& in = rig.in;
			in.pitch = any(-6.f, 6.f);
			in.spread = any(0.f, 1.f);
			in.mix = any(0.f, 1.f);
			in.width = any(0.f, 1.f);
			in.wander = any(0.f, 1.f);
			in.bloom = any(0.f, 0.3f);
			in.sub = any(0.f, 1.f);
			in.grit = any(0.f, 1.f);
			in.drive = any(0.f, 1.f);
			in.cutoff = any(-5.f, 8.f);
			in.resonance = any(0.f, 1.f);
			in.env = any(0.f, 1.f);
			in.attack = any(0.f, 0.3f);
			in.decay = any(0.f, 0.3f);
			in.sustain = any(0.f, 1.f);
			in.release = any(0.f, 0.3f);
			in.third = (int) (next() * 40.f) - 20;
			in.fifth = (int) (next() * 40.f) - 20;
			in.gather = next() < 0.5f;
			in.inTime = (int) (next() * 8.f) - 1;
			in.gate = next() < 0.5f;
			in.gateConnected = next() < 0.7f;
			rig.clockEvery = next() < 0.3f ? 0 : 1 + (long) (next() * 30000.f);
			rig.sync = next() < 0.5f;
			for (int i = 0; i < NUM_LFOS; i++)
				rig.speed[i] = (int) (next() * 4.f) - 1;
			rig.play(700);
			for (size_t i = 0; i < rig.l.size(); i++)
				sound = sound && std::isfinite(rig.l[i]) && std::isfinite(rig.r[i]) && std::fabs(rig.l[i]) <= CEILING && std::fabs(rig.r[i]) <= CEILING;
		}
		// and it still plays afterwards
		rig.in = VoiceInput();
		rig.clockEvery = 0;
		rig.play((long) sr);
		rig.play((long) sr / 2);
		sound = sound && rms(rig.l) > 0.5 && most(rig.l) <= CEILING;
	}
	check(sound, "whatever is asked of it, at any sample rate, what comes out is sound, inside the ceiling, and it plays on after");
}

TEST(cost) {
	for (int kind = 0; kind < 3; kind++) {
		const int voices = kind == 0 ? 1 : 16;
		Common common;
		std::vector<Voice> voice(voices);
		VoiceInput in;
		in.spread = 0.6f;
		in.width = 1.f;
		in.wander = 0.5f;
		in.sub = 0.5f;
		in.gateConnected = false;
		if (kind == 2) {
			in.drive = 0.7f;
			in.grit = 0.7f;
			in.resonance = 0.6f;
			in.inTime = IN_BAR;
		}
		int speed[NUM_LFOS] = {LFO_FAST, LFO_FAST, LFO_FAST};
		const int seconds = 4;
		double sum = 0;
		auto t0 = std::chrono::steady_clock::now();
		for (long i = 0; i < 48000L * seconds; i++) {
			common.process(1.f / SR, true, i % 12000 < 48 ? 10.f : 0.f, speed, true);
			for (int v = 0; v < voices; v++) {
				in.pitch = -2.f + v * 0.25f;
				float a, b;
				voice[v].process(in, common, SR, a, b);
				sum += a + b;
			}
		}
		const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		std::printf("  %s: %.1f%% of one core (%.2f)\n", kind == 0 ? "one voice" : (kind == 1 ? "sixteen voices" : "sixteen voices, with drive, grit and the clock"), 100.0 * took / seconds, sum);
		check(took < seconds * (kind == 0 ? 0.05 : 0.5), "it costs well under half a core for sixteen voices");
	}
}

int main() {
	RUN(laws);
	RUN(notes);
	RUN(one_saw);
	RUN(detune);
	RUN(chord);
	RUN(the_clock);
	RUN(in_time);
	RUN(gather);
	RUN(bloom);
	RUN(wander);
	RUN(width_and_sub);
	RUN(grit);
	RUN(drive);
	RUN(filter);
	RUN(envelope);
	RUN(lfos);
	RUN(survives_anything);
	RUN(cost);
	return report();
}
