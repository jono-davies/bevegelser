// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Dræn's engine. Where a saw is has to be where its knob, the
// chord, V/OCT and TUNE say, to a tenth of a cent; what is at nothing has to
// be out of the path; and nothing may blow up.
#include "../src/drone/Draen.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace draen;

static const double PI = 3.14159265358979323846;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}
static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0, double e = 0) {
	char buffer[320];
	std::snprintf(buffer, sizeof buffer, format, a, b, c, d, e);
	return buffer;
}
static double cents(double a, double b) { return 1200.0 * std::log2(a / b); }
static double hzOf(double volts) { return FREQ_C4 * std::pow(2.0, volts); }

// A drone with the filter wide open and nothing moving.
static Input plain() {
	Input in;
	in.cutoff = 1.f;
	in.volume = 0.8944272f; // LEVEL at one
	return in;
}
static void chord(Input& in, int preset) {
	for (int i = 0; i < SAWS; i++)
		in.semis[i] = (float) PRESETS[preset].semis[i];
}
static void only(Input& in, int saw) {
	for (int i = 0; i < SAWS; i++)
		in.on[i] = i == saw;
}
static void run(Drone& d, const Input& in, float sr, int n, std::vector<float>* l = NULL, std::vector<float>* r = NULL) {
	for (int i = 0; i < n; i++) {
		float a, b;
		d.process(in, sr, a, b);
		if (l)
			l->push_back(a);
		if (r)
			r->push_back(b);
	}
}
// What each saw played, in Hz, over a stretch: from how far each went round.
static void played(Drone& d, const Input& in, float sr, double seconds, double hz[SAWS]) {
	const int n = (int) (seconds * sr);
	double start[SAWS], last[SAWS];
	long wraps[SAWS] = {};
	for (int i = 0; i < SAWS; i++)
		start[i] = last[i] = d.phase[i];
	for (int s = 0; s < n; s++) {
		float a, b;
		d.process(in, sr, a, b);
		for (int i = 0; i < SAWS; i++) {
			if (d.phase[i] < last[i])
				wraps[i]++;
			last[i] = d.phase[i];
		}
	}
	for (int i = 0; i < SAWS; i++)
		hz[i] = (wraps[i] + last[i] - start[i]) / (n / (double) sr);
}
static double rms(const std::vector<float>& x, size_t from = 0) {
	double sum = 0.0;
	for (size_t i = from; i < x.size(); i++)
		sum += (double) x[i] * x[i];
	return x.size() > from ? std::sqrt(sum / (x.size() - from)) : 0.0;
}
static double peak(const std::vector<float>& x) {
	double most = 0.0;
	for (float v : x)
		most = std::max(most, (double) std::fabs(v));
	return most;
}
// How much of one frequency is in a sound (its amplitude).
static double partial(const std::vector<float>& x, double hz, double sr, size_t from = 0) {
	double re = 0.0, im = 0.0;
	const size_t n = x.size() - from;
	for (size_t i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2.0 * PI * i / (n - 1));
		re += w * x[from + i] * std::cos(2.0 * PI * hz * i / sr);
		im += w * x[from + i] * std::sin(2.0 * PI * hz * i / sr);
	}
	return 4.0 * std::sqrt(re * re + im * im) / n;
}
// The pitch of a sound that crosses nothing once a cycle, going up.
static double pitchOf(const std::vector<float>& x, double sr, size_t from = 0) {
	double first = -1.0, last = -1.0;
	int count = 0;
	for (size_t i = from + 1; i < x.size(); i++) {
		if (x[i - 1] < 0.f && x[i] >= 0.f) {
			const double at = (double) (i - 1) + (double) -x[i - 1] / ((double) x[i] - x[i - 1]);
			if (first < 0.0)
				first = at;
			last = at;
			count++;
		}
	}
	return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}
static bool onScale(float volts, int scale, int root) { return std::fabs(quantise(volts, scale, root) - volts) < 1e-4f; }

// ---------------------------------------------------------------- tests

TEST(laws) {
	check(glideSeconds(0.f) == 0.f && std::fabs(glideSeconds(1.f) - 20.f) < 1e-4f, "GLIDE: from at once to 20 s");
	check(std::fabs(fadeSeconds(0.f) - 0.005f) < 1e-6f && std::fabs(fadeSeconds(1.f) - 20.f) < 1e-3f, "FADE: from 5 ms to 20 s");
	check(beatHz(0.f) == 0.f && std::fabs(beatHz(1.f) - 4.f) < 1e-5f && tangleDepth(0.f) == 0.f, "BEAT: a step is from nothing to 4 Hz; TANGLE from nothing");
	check(std::fabs(cutoffHz(0.f) - 20.f) < 1e-3f && std::fabs(cutoffHz(1.f) - 20000.f) < 1.f && std::fabs(hzOf(cutoffOctaves(0.5f)) - cutoffHz(0.5f)) < 0.1, "CUTOFF: 20 Hz to 20 kHz");
	check(std::fabs(resDamping(0.f) - 2.f) < 1e-6f && std::fabs(resDamping(0.8f)) < 1e-5f && resDamping(1.f) < -0.1f, "RES: nothing held back at four fifths, and it sings beyond");
	check(std::fabs(lfoHz(0.f) - 1.f / 300.f) < 1e-6f && std::fabs(lfoHz(1.f) - 20.f) < 1e-3f && lfoBeats(0.f) == 64.f && lfoBeats(1.f) == 0.25f && lfoBeats(0.75f) == 1.f, "the LFOs: a cycle in five minutes to 20 Hz; sixteen bars to a quarter of a beat");
	check(std::fabs(driveGain(1.f) - 31.62f) < 0.05f && driveGain(0.f) == 1.f && std::fabs(levelGain(0.8944272f) - 1.f) < 1e-5f, "DRIVE up to 30 dB; LEVEL");
	check(std::string(toName(TO_TIDE)) == "TIDE" && std::string(shapeName(WANDER)) == "WANDER" && std::string(tuningName(PURE)) == "PURE" && std::string(inTimeName(IN_4_BARS)) == "4 BARS" && inTimeBeats(IN_BAR) == 4,
		"and everything has its name");
}

TEST(tuning) {
	check(std::fabs(pureSemis(7) - 12.0 * std::log2(1.5)) < 1e-5 && std::fabs(pureSemis(4) - 12.0 * std::log2(1.25)) < 1e-5 && pureSemis(0) == 0.f && pureSemis(12) == 12.f && pureSemis(-12) == -12.f,
		"PURE: a fifth is 3:2, a major third 5:4, an octave an octave");
	bool whole = true;
	for (int i = 0; i < SAWS; i++) {
		whole = whole && std::fabs(std::pow(2.0, pureSemis(PRESETS[7].semis[i]) / 12.0) - (i + 1)) < 1e-5;
		whole = whole && std::fabs(std::pow(2.0, pureSemis(PRESETS[19].semis[i]) / 12.0) - 2.0 / (i + 1)) < 1e-5;
	}
	check(whole && std::string(PRESETS[7].name) == "Harmonics" && std::string(PRESETS[19].name) == "Undertones", "the Harmonics chord in PURE is 1, 2, 3, 4, 5 times the root; Undertones a half, a third, a quarter, a fifth of the note an octave over it");
	check(sawSemis(6.6f, EQUAL, false, 0.f, SCALE_OFF, 0) == 7.f && sawSemis(6.6f, FREE, false, 0.f, SCALE_OFF, 0) == 6.6f && std::fabs(sawSemis(6.6f, PURE, false, 0.f, SCALE_OFF, 0) - 7.01955f) < 1e-4f,
		"EQUAL moves in semitones, PURE in semitones made exact, FREE smoothly");
	check(sawSemis(99.f, FREE, false, 0.f, SCALE_OFF, 0) == TUNE_HIGH && sawSemis(-99.f, EQUAL, false, 0.f, SCALE_OFF, 0) == TUNE_LOW, "a TUNE knob goes two octaves under the root and three over");
	check(sawSlide(6.5f, EQUAL, false, 0.f, SCALE_OFF, 0) == 6.5f && sawSlide(7.f, PURE, false, 0.f, SCALE_OFF, 0) == pureSemis(7) && std::fabs(sawSlide(3.5f, PURE, false, 0.f, SCALE_OFF, 0) - 0.5f * (pureSemis(3) + pureSemis(4))) < 1e-5f
			&& sawSlide(3.5f, EQUAL, true, 0.f, SCALE_MAJOR, 0) == 4.f && sawSlide(4.5f, EQUAL, true, 0.f, SCALE_MAJOR, 0) == 4.5f && sawSlide(99.f, EQUAL, false, 0.f, SCALE_OFF, 0) == TUNE_HIGH,
		"while a chord moves a knob the saw slides: between two semitones it is between where each would be, and on one it is exact");
	bool reach = true;
	for (int p = 0; p < NUM_PRESETS; p++)
		for (int i = 0; i < SAWS; i++)
			reach = reach && PRESETS[p].semis[i] >= TUNE_LOW && PRESETS[p].semis[i] <= TUNE_HIGH;
	check(reach, "every chord in the list is in reach of the knobs");
	check(NUM_PRESETS == 20 && std::string(PRESETS[FACTORY[0]].name) == "Octaves" && std::string(PRESETS[FACTORY[4]].name) == "Triad", "twenty chords to choose from, eight of them on the buttons of a new module");
}

TEST(in_key) {
	// The triads and sevenths of C major, from the one Triad and the one Seventh.
	const int roots[7] = {0, 2, 4, 5, 7, 9, 11};
	const int thirds[7] = {4, 3, 3, 4, 4, 3, 3}, fifths[7] = {7, 7, 7, 7, 7, 7, 6}, sevenths[7] = {11, 10, 10, 11, 10, 10, 10};
	bool triads = true, sevens = true;
	for (int n = 0; n < 7; n++) {
		const float note = roots[n] / 12.f;
		triads = triads && keyed(16, note, SCALE_MAJOR, 0) == 12 + thirds[n] && keyed(7, note, SCALE_MAJOR, 0) == fifths[n] && keyed(19, note, SCALE_MAJOR, 0) == 12 + fifths[n] && keyed(-12, note, SCALE_MAJOR, 0) == -12 && keyed(0, note, SCALE_MAJOR, 0) == 0;
		sevens = sevens && keyed(11, note, SCALE_MAJOR, 0) == sevenths[n] && keyed(10, note, SCALE_MAJOR, 0) == sevenths[n];
	}
	check(triads, "IN KEY, C major: the Triad is major on C, F and G, minor on D, E and A, diminished on B");
	check(sevens, "and the Seventh is the scale's own on each: major on C and F, minor elsewhere");
	check(keyed(3, 0.f, SCALE_MAJOR, 0) == 4 && keyed(15, 2 / 12.f, SCALE_MAJOR, 0) == 15, "a minor chord is made the scale's too: major on C, left minor on D");
	check(keyed(2, 4 / 12.f, SCALE_MAJOR, 0) == 1 && keyed(5, 5 / 12.f, SCALE_MAJOR, 0) == 6, "a second and a fourth are the scale's: a semitone over E, a sharp fourth over F");
	check(keyed(4, 2 / 12.f + 1.f, SCALE_MAJOR, 2) == 4 && keyed(4, 4 / 12.f - 2.f, SCALE_MAJOR, 2) == 3, "in any octave, and with any ROOT (D major: major on D, minor on E)");
	// Every chord, on every note of every scale, lands on the scale.
	bool landed = true, same = true;
	for (int scale = SCALE_MAJOR; scale < NUM_SCALES; scale++) {
		for (int root = 0; root < 12; root += 5) {
			for (int note = -12; note < 12; note++) {
				if (!onScale(note / 12.f, scale, root))
					continue;
				for (int p = 0; p < NUM_PRESETS; p++)
					for (int i = 0; i < SAWS; i++)
						landed = landed && onScale((note + keyed(PRESETS[p].semis[i], note / 12.f, scale, root)) / 12.f, scale, root);
			}
		}
	}
	for (int s = -24; s <= 36; s++)
		same = same && keyed(s, 0.25f, SCALE_OFF, 0) == s && keyed(s, 0.25f, SCALE_CHROMATIC, 3) == s;
	check(landed, "every chord in the list, on every note of every scale, is made of that scale's notes");
	check(same, "with the scale off, or chromatic, nothing is moved");
	check(keyed(4, 0.f, SCALE_MINOR_PENTATONIC, 0) == 3 && keyed(11, 0.f, SCALE_MINOR_PENTATONIC, 0) == 10, "in a five-note scale each saw goes to the nearest note of it");
	check(sawSemis(16.f, EQUAL, true, 2 / 12.f, SCALE_MAJOR, 0) == 15.f && sawSemis(16.f, FREE, true, 2 / 12.f, SCALE_MAJOR, 0) == 16.f && std::fabs(sawSemis(16.f, PURE, true, 2 / 12.f, SCALE_MAJOR, 0) - pureSemis(15)) < 1e-6f,
		"IN KEY works in EQUAL and PURE, and does nothing in FREE");
}

TEST(pitch) {
	// Each saw where its knob, V/OCT and TUNE say, as it actually goes round.
	double worst = 0.0, shown = 0.0;
	for (float sr : {44100.f, 48000.f, 96000.f}) {
		for (float voct : {-3.f, -1.f, 0.5f, 2.f}) {
			Drone d;
			Input in = plain();
			chord(in, 5); // Seventh
			in.voct = voct;
			in.tune = 0.25f;
			double hz[SAWS];
			run(d, in, sr, 64);
			played(d, in, sr, 1.0, hz);
			for (int i = 0; i < SAWS; i++) {
				const double want = hzOf(voct + 0.25 + PRESETS[5].semis[i] / 12.0);
				if (want > 0.44 * sr)
					continue; // held under the top
				worst = std::max(worst, std::fabs(cents(hz[i], want)));
				shown = std::max(shown, std::fabs(cents(d.hz[i], want)));
			}
		}
	}
	check(worst < 0.1, f("every saw is where it should be, at 44.1, 48 and 96 kHz, from C1 to C6 (out by %.4f cents at most)", worst));
	check(shown < 0.1, "and the screen is told the same");
	Drone d;
	Input in = plain();
	double hz[SAWS];
	run(d, in, 48000.f, 64);
	played(d, in, 48000.f, 1.0, hz);
	check(std::fabs(cents(hz[0], 65.4064)) < 0.1 && std::fabs(cents(hz[4], 65.4064)) < 0.1, f("with nothing patched and the knobs at nothing, all five are on C2 (%.3f Hz)", hz[0]));
	in.scale = SCALE_MAJOR;
	in.root = 0;
	in.voct = 0.11f; // a little over C#4: to the D
	in.tune = -1.f;
	in.semis[1] = 7.f;
	Drone q;
	run(q, in, 48000.f, 64);
	played(q, in, 48000.f, 1.0, hz);
	check(std::fabs(cents(hz[0], hzOf(2 / 12.0 - 1.0))) < 0.1 && std::fabs(cents(hz[1], hzOf(9 / 12.0 - 1.0))) < 0.1, "V/OCT goes through the quantiser, and TUNE is added after");
}

TEST(pure_and_beat) {
	Drone d;
	Input in = plain();
	chord(in, 7); // Harmonics
	in.tuning = PURE;
	in.voct = -1.f;
	double hz[SAWS];
	run(d, in, 48000.f, 64);
	played(d, in, 48000.f, 2.0, hz);
	double worst = 0.0;
	for (int i = 0; i < SAWS; i++)
		worst = std::max(worst, std::fabs(hz[i] / hz[0] - (i + 1)));
	check(worst < 2e-6, f("PURE: the five saws of Harmonics are 1, 2, 3, 4 and 5 times the root (out by %.8f at most)", worst));

	// BEAT is in Hz: the same shift whatever is played.
	bool same = true;
	double out = 0.0;
	for (float voct : {-2.f, 1.f}) {
		Drone b;
		Input at = plain();
		chord(at, 1); // Fifths
		at.voct = voct;
		at.beat = 0.5f; // a step of 1 Hz
		run(b, at, 48000.f, 64);
		played(b, at, 48000.f, 2.0, hz);
		for (int i = 0; i < SAWS; i++) {
			const double shift = hz[i] - hzOf(voct + PRESETS[1].semis[i] / 12.0);
			out = std::max(out, std::fabs(shift - BEAT_STEPS[i]));
			same = same && std::fabs(shift - BEAT_STEPS[i]) < 2e-3;
		}
	}
	check(same, f("BEAT at half: the saws are 0, +1, -1, +2 and -2 Hz from their notes, at C2 and at C5 alike (out by %.5f Hz at most)", out));

	// IN TIME: a whole number of cycles in the bar, in step with the clock.
	Drone t;
	Input timed = plain();
	chord(timed, 1);
	timed.beat = 0.2739f; // a step of 0.3 Hz: 0.6 of a cycle in a bar of 2 s, so one
	timed.inTime = IN_BAR;
	timed.clockConnected = true;
	const float sr = 48000.f;
	const int pulse = 24000; // 120 beats a minute
	auto beats = [&](int count, double cycles[SAWS]) {
		double start[SAWS], last[SAWS];
		long wraps[SAWS] = {};
		for (int i = 0; i < SAWS; i++)
			start[i] = last[i] = t.phase[i];
		for (int s = 0; s < count * pulse; s++) {
			timed.clock = s % pulse < 480 ? 10.f : 0.f;
			float a, b;
			t.process(timed, sr, a, b);
			for (int i = 0; i < SAWS; i++) {
				if (t.phase[i] < last[i])
					wraps[i]++;
				last[i] = t.phase[i];
			}
		}
		for (int i = 0; i < SAWS; i++)
			cycles[i] = wraps[i] + last[i] - start[i];
	};
	double settle[SAWS], bar[SAWS];
	beats(4, settle);
	beats(4, bar);
	bool whole = t.clock.locked;
	double off = 0.0;
	for (int i = 0; i < SAWS; i++) {
		const double extra = bar[i] - 2.0 * hzOf(-2.0 + PRESETS[1].semis[i] / 12.0);
		off = std::max(off, std::fabs(extra - BEAT_STEPS[i]));
		whole = whole && std::fabs(extra - BEAT_STEPS[i]) < 2e-3;
	}
	check(whole, f("IN TIME, 1 BAR: each saw gains or loses a whole number of cycles in the bar: 0, +1, -1, +2, -2 (out by %.5f of a cycle)", off));
	timed.beat = 0.f;
	beats(4, bar);
	check(std::fabs(bar[1] - 2.0 * hzOf(-2.0 - 0.0)) < 2e-3 && t.lockCycles[1] == 0.f, "and with BEAT at nothing there is no shift at all, clock or no clock");
}

TEST(poly) {
	Drone d;
	Input in = plain();
	chord(in, 5); // the knobs are somewhere else: they are to be left out of it
	in.channels = 3;
	in.notes[0] = 0.f;
	in.notes[1] = 4 / 12.f;
	in.notes[2] = 7 / 12.f;
	in.tune = -1.f;
	double hz[SAWS];
	run(d, in, 48000.f, 64);
	played(d, in, 48000.f, 1.0, hz);
	const double want[SAWS] = {hzOf(-1.0), hzOf(4 / 12.0 - 1.0), hzOf(7 / 12.0 - 1.0), hzOf(0.0), hzOf(4 / 12.0)};
	double worst = 0.0;
	for (int i = 0; i < SAWS; i++)
		worst = std::max(worst, std::fabs(cents(hz[i], want[i])));
	check(worst < 0.1, f("three channels at V/OCT: the first three saws play them, and the last two the first two again an octave up (out by %.4f cents)", worst));
	in.channels = 5;
	in.notes[3] = 1.05f;
	in.notes[4] = -1.f;
	in.scale = SCALE_MINOR;
	in.notes[1] = 4 / 12.f; // E, which C minor has not: to E flat
	Drone q;
	run(q, in, 48000.f, 64);
	played(q, in, 48000.f, 1.0, hz);
	check(std::fabs(cents(hz[1], hzOf(3 / 12.0 - 1.0))) < 0.1 && std::fabs(cents(hz[3], hzOf(1.0 + 0.0 - 1.0))) < 0.1 && std::fabs(cents(hz[4], hzOf(-2.0))) < 0.1, "five channels: a saw each, each through the quantiser");
	in.channels = 1;
	in.voct = 0.f;
	in.scale = SCALE_OFF;
	{
		Drone s;
		Input sl = in;
		sl.semis[2] = 6.5f;
		sl.slide = true;
		run(s, sl, 48000.f, 64);
		played(s, sl, 48000.f, 1.0, hz);
		const double sliding = cents(hz[2], hzOf(-1.0 + 6.5 / 12.0));
		sl.slide = false;
		Drone r;
		run(r, sl, 48000.f, 64);
		played(r, sl, 48000.f, 1.0, hz);
		check(std::fabs(sliding) < 0.1 && std::fabs(cents(hz[2], hzOf(-1.0 + 7.0 / 12.0))) < 0.1, "a knob between two semitones: the saw is between them while a chord is moving it, and on the nearer one otherwise");
	}
	Drone m;
	run(m, in, 48000.f, 64);
	played(m, in, 48000.f, 1.0, hz);
	check(std::fabs(cents(hz[2], hzOf(-1.0 + 11 / 12.0))) < 0.1, "and with one channel the knobs are back");
}

TEST(glide) {
	const float sr = 48000.f;
	Drone d;
	Input in = plain();
	in.glide = std::sqrt(0.1f); // two seconds
	in.voct = -1.f;
	run(d, in, sr, 4800);
	in.voct = 0.f;
	run(d, in, sr, 48000);
	const float half = d.note[0];
	run(d, in, sr, 47000);
	const float nearly = d.note[0];
	run(d, in, sr, 2000);
	check(std::fabs(half + 0.5f) < 0.01f && nearly < -0.005f && d.note[0] == 0.f, f("GLIDE at two seconds: an octave's move is half done after one (%.3f V) and done at two", half));
	in.glide = 0.f;
	in.voct = 1.f;
	run(d, in, sr, BLOCK + 1);
	check(d.note[0] == 1.f, "GLIDE at nothing: at once");
	// with a note for each saw, each glides
	in.glide = std::sqrt(0.05f);
	in.channels = 2;
	in.notes[0] = 1.f;
	in.notes[1] = 1.f;
	run(d, in, sr, 96000);
	in.notes[1] = 2.f;
	run(d, in, sr, 24000);
	check(std::fabs(d.note[1] - 1.5f) < 0.01f && d.note[0] == 1.f && std::fabs(d.note[3] - 2.5f) < 0.01f, "with a channel for each saw, each note glides on its own");
}

TEST(chords) {
	Chords c;
	bool factory = true;
	for (int n = 0; n < CHORDS; n++)
		for (int i = 0; i < SAWS; i++)
			factory = factory && c.chord[n].tune[i] == (float) PRESETS[FACTORY[n]].semis[i] && c.chord[n].level[i] == 1.f && c.chord[n].on[i] == 1.f;
	check(factory, "a new module's eight chords are the eight from the list, every saw on and all the way up");
	Chord between = c.at(1.5f); // Fifths to Sus 2
	check(between.tune[0] == -6.f && between.tune[1] == 3.5f && between.tune[4] == 19.f && c.at(-3.f).tune[0] == -12.f && c.at(99.f).tune[4] == 28.f, "between two chords is the tuning between them, and there is nothing past the ends");

	Chord knobs = c.chord[0];
	knobs.tune[2] = 0.3f; // the player has moved one
	check(!c.follow(0.f, 1.f, 0.01f, knobs) && knobs.tune[2] == 0.3f, "opening a patch moves nothing");
	check(!c.follow(0.0004f, 1.f, 0.01f, knobs) && knobs.tune[2] == 0.3f, "nor does a voltage that is not moving");
	// to chord 2 (Fifths) over a second
	bool moved = true;
	for (int s = 0; s < 50; s++)
		moved = c.follow(1.f, 1.f, 0.01f, knobs) && moved;
	const float half = knobs.tune[2];
	for (int s = 0; s < 55; s++)
		c.follow(1.f, 1.f, 0.01f, knobs);
	check(moved && std::fabs(half - (0.3f + 0.5f * 6.7f)) < 0.02f && knobs.tune[2] == 7.f && knobs.tune[4] == 19.f && !c.moving, f("a chord button: the knobs slide there over the GLIDE time (half way at half: %.2f), from where the player had them", half));
	check(!c.follow(1.f, 1.f, 0.01f, knobs), "and then are left alone");
	knobs.tune[1] = 5.5f;
	knobs.level[3] = 0.25f;
	knobs.on[4] = 0.f;
	c.store(1, knobs);
	c.follow(0.f, 0.f, 0.01f, knobs);
	check(knobs.tune[1] == 0.f && knobs.level[3] == 1.f && knobs.on[4] == 1.f, "with GLIDE at nothing a chord is there at once");
	for (int s = 0; s < 60; s++)
		c.follow(1.f, 1.f, 0.01f, knobs);
	const bool late = knobs.on[4] == 0.f;
	for (int s = 0; s < 50; s++)
		c.follow(1.f, 1.f, 0.01f, knobs);
	check(knobs.tune[1] == 5.5f && knobs.level[3] == 0.25f && knobs.on[4] == 0.f && late, "STORE keeps the tuning, the levels and which saws are on; a saw goes off half way through the move");
	knobs.tune[1] = -3.f; // moved by hand; the button pressed again
	c.go(1.f, 0.5f, knobs);
	for (int s = 0; s < 25; s++)
		c.follow(1.f, 1.f, 0.01f, knobs);
	const float back = knobs.tune[1];
	for (int s = 0; s < 30; s++)
		c.follow(1.f, 1.f, 0.01f, knobs);
	check(std::fabs(back - 1.25f) < 0.2f && knobs.tune[1] == 5.5f && !c.moving, "a chord's button pressed again brings the chord back, over the GLIDE time");
	c.reset();
	check(c.chord[1].tune[1] == 0.f && c.last < 0.f, "and a reset puts the eight back");
}

TEST(levels) {
	const float sr = 48000.f;
	Drone d;
	Input in = plain();
	chord(in, 5);
	std::vector<float> l, r;
	run(d, in, sr, 4800);
	run(d, in, sr, 48000, &l, &r);
	const double full = rms(l);
	check(full > 1.5 && full < 4.5 && peak(l) <= 12.0, f("five saws in a chord: %.2f V rms, about what one oscillator gives (%.1f V at most)", full, peak(l)));
	chord(in, 8);
	for (int i = 0; i < SAWS; i++)
		in.on[i] = false;
	run(d, in, sr, 4800);
	l.clear();
	run(d, in, sr, 4800, &l);
	check(peak(l) < 1e-3, f("every saw off: silence (%.6f V)", peak(l)));
	// one saw, and FADE
	only(in, 0);
	in.fade = 0.6388f; // a second
	check(std::fabs(fadeSeconds(in.fade) - 1.f) < 0.01f, "(a FADE of a second)");
	run(d, in, sr, 24000);
	const float half = d.gain[0];
	run(d, in, sr, 25000);
	check(std::fabs(half - 0.5f) < 0.01f && d.gain[0] == 1.f, f("ON with FADE at a second: half way up after half of one (%.3f), and there after it", half));
	in.cv[0] = 0.5f;
	in.fade = 0.f;
	run(d, in, sr, 4800);
	l.clear();
	run(d, in, sr, 48000, &l);
	const double halved = rms(l);
	in.cv[0] = 1.f;
	in.level[0] = 0.5f;
	run(d, in, sr, 4800);
	l.clear();
	run(d, in, sr, 48000, &l);
	const double knob = rms(l);
	in.level[0] = 1.f;
	run(d, in, sr, 4800);
	l.clear();
	run(d, in, sr, 48000, &l);
	const double one = rms(l);
	check(std::fabs(halved / one - 0.5) < 0.01 && std::fabs(knob / one - 0.5) < 0.01, f("5 V at a saw's jack halves it, as its LEVEL at half does (%.3f, %.3f)", halved / one, knob / one));
	in.volumeCv = 0.f;
	run(d, in, sr, 4800);
	l.clear();
	run(d, in, sr, 4800, &l);
	in.volumeCv = 1.f;
	in.volume = 0.f;
	std::vector<float> off;
	run(d, in, sr, 4800);
	run(d, in, sr, 4800, &off);
	check(peak(l) < 1e-4 && peak(off) < 1e-4, "0 V at LEVEL's jack shuts the voice, as LEVEL at nothing does");
}

TEST(width) {
	const float sr = 48000.f;
	Drone d;
	Input in = plain();
	chord(in, 5);
	std::vector<float> l, r;
	run(d, in, sr, 4800);
	run(d, in, sr, 24000, &l, &r);
	double apart = 0.0;
	for (size_t i = 0; i < l.size(); i++)
		apart = std::max(apart, (double) std::fabs(l[i] - r[i]));
	check(apart == 0.0, "WIDTH at nothing: both sides the same");
	in.width = 1.f;
	only(in, 3);
	l.clear();
	r.clear();
	run(d, in, sr, 4800);
	run(d, in, sr, 24000, &l, &r);
	const double fourth = rms(l) / rms(r);
	only(in, 4);
	l.clear();
	r.clear();
	run(d, in, sr, 4800);
	run(d, in, sr, 24000, &l, &r);
	const double fifth = rms(l) / rms(r);
	only(in, 0);
	l.clear();
	r.clear();
	run(d, in, sr, 4800);
	run(d, in, sr, 24000, &l, &r);
	check(fourth > 3.0 && fifth < 1 / 3.0 && std::fabs(rms(l) / rms(r) - 1.0) < 1e-3, f("WIDTH all the way: saw 4 far to the left (%.1f to 1), saw 5 far to the right, saw 1 in the middle", fourth));
}

TEST(at_nothing) {
	// BEAT, DRIFT, TANGLE and STARVE at nothing are out of the path: nothing
	// they depend on changes a sample.
	const float sr = 48000.f;
	auto sound = [&](Input in, uint32_t seed, bool clock) {
		Drone d;
		d.seed = seed;
		in.clockConnected = clock;
		std::vector<float> l;
		for (int s = 0; s < 48000; s++) {
			in.clock = s % 12000 < 100 ? 10.f : 0.f;
			float a, b;
			d.process(in, sr, a, b);
			l.push_back(a);
		}
		return l;
	};
	auto differ = [](const std::vector<float>& a, const std::vector<float>& b) {
		double most = 0.0;
		for (size_t i = 0; i < a.size(); i++)
			most = std::max(most, (double) std::fabs(a[i] - b[i]));
		return most;
	};
	Input in = plain();
	chord(in, 5);
	in.cutoff = 0.7f;
	const std::vector<float> plainly = sound(in, 1, false);
	Input other = in;
	other.inTime = IN_BAR;
	check(differ(plainly, sound(other, 99, true)) < 1e-4, f("at nothing they are not there: another pattern of drift, a clock and IN TIME change nothing (%.6f V)", differ(plainly, sound(other, 99, true))));
	const char* names[4] = {"BEAT", "DRIFT", "TANGLE", "STARVE"};
	for (int which = 0; which < 4; which++) {
		Input up = in;
		(which == 0 ? up.beat : which == 1 ? up.drift : which == 2 ? up.tangle : up.starve) = 0.6f;
		const std::vector<float> with = sound(up, 1, false);
		check(differ(plainly, with) > 0.2 && peak(with) <= 12.0, std::string(names[which]) + " turned up is heard");
	}
}

TEST(tangle_and_drift) {
	const float sr = 48000.f;
	// A saw pushes as hard as it is loud: saw 2 is pushed by saw 1.
	Input in = plain();
	chord(in, 1);
	in.tangle = 0.7f;
	in.on[2] = in.on[3] = in.on[4] = false;
	auto second = [&](const Input& with) {
		Drone d;
		Input solo = with;
		std::vector<float> l;
		run(d, solo, sr, 48000, &l);
		return l;
	};
	Input quiet = in;
	quiet.level[0] = 0.f; // saw 1 silent: saw 2 is left alone
	Input none = quiet;
	none.tangle = 0.f;
	const std::vector<float> a = second(quiet), b = second(none), pushed = second(in);
	double same = 0.0;
	for (size_t i = 0; i < a.size(); i++)
		same = std::max(same, (double) std::fabs(a[i] - b[i]));
	check(same < 1e-4, "TANGLE: a silent saw pushes nothing, so the one after it is as clean as with TANGLE at nothing");
	// pushed, it keeps its pitch on average, and has more in it
	Drone d;
	double hz[SAWS];
	run(d, in, sr, 64);
	played(d, in, sr, 4.0, hz);
	check(std::fabs(cents(hz[1], hzOf(-2.0))) < 5.0, f("a saw that is pushed keeps its pitch on the whole (%.2f cents off)", cents(hz[1], hzOf(-2.0))));
	check(std::fabs(rms(pushed) - rms(b)) > 0.05 || partial(pushed, 3.5 * hzOf(-2.0), sr, 4800) > 3.0 * partial(b, 3.5 * hzOf(-2.0), sr, 4800), "and sounds different");
	// all the way up, with everything on, it is still a sound
	Input all = plain();
	chord(all, 6);
	all.tangle = 1.f;
	std::vector<float> wild;
	Drone w;
	run(w, all, sr, 96000, &wild);
	check(peak(wild) <= 12.0 && rms(wild) > 0.3, f("TANGLE all the way up is loud and wild, and no more than that (%.1f V at most)", peak(wild)));

	// DRIFT: saws 2 to 5 wander, by no more than 20 cents; saw 1 keeps still.
	Drone w2;
	Input dr = plain();
	dr.drift = 1.f;
	double most[SAWS] = {}, least[SAWS] = {};
	run(w2, dr, sr, 64);
	for (int s = 0; s < 60 * 3000; s++) { // a minute, a block at a time
		for (int b = 0; b < BLOCK; b++) {
			float x, y;
			w2.process(dr, sr, x, y);
		}
		for (int i = 0; i < SAWS; i++) {
			const double c = cents(w2.hz[i], 65.4064);
			most[i] = std::max(most[i], c);
			least[i] = std::min(least[i], c);
		}
	}
	bool within = most[0] < 0.01 && least[0] > -0.01;
	for (int i = 1; i < SAWS; i++)
		within = within && most[i] <= 20.01 && least[i] >= -20.01 && most[i] - least[i] > 5.0;
	check(within, f("DRIFT all the way: saw 1 does not move; the others wander, within 20 cents (saw 2 from %.1f to %.1f in a minute)", least[1], most[1]));
}

TEST(starve) {
	const float sr = 48000.f;
	Drone d;
	Input in = plain();
	chord(in, 7); // Harmonics: saw 5 is well over two octaves up
	in.starve = 1.f;
	in.cutoff = 0.8f;
	run(d, in, sr, 5 * 48000);
	const double low = cents(d.hz[0], hzOf(-2.0)), high = cents(d.hz[4], hzOf(-2.0 + 28 / 12.0));
	const float gFull = d.g[0];
	check(low < -15.0 && high < low - 10.0 && high > -140.0 && d.sag > 0.4f, f("STARVE with all five on: they droop, the higher further (saw 1 by %.0f cents, saw 5 by %.0f)", low, high));
	Input open = in;
	open.starve = 0.f;
	Drone o;
	run(o, open, sr, 48000);
	check(gFull < 0.6f * o.g[0] && d.sagLevel < 0.95f && o.sag == 0.f && o.sagLevel == 1.f && std::fabs(cents(o.hz[4], hzOf(-2.0 + 28 / 12.0))) < 0.01,
		"and the filter closes and the level falls; with STARVE at nothing the tuning is exact");
	// one saw alone asks less of it
	Input one = in;
	only(one, 0);
	Drone q;
	run(q, one, sr, 5 * 48000);
	check(q.sag < 0.75f * d.sag, f("one saw alone starves it less (%.2f against %.2f)", q.sag, d.sag));
	// bringing the rest in makes it flinch: for a moment lower than it settles
	run(q, in, sr, 2400);
	float deepest = 0.f;
	for (int s = 0; s < 300; s++) {
		run(q, in, sr, BLOCK);
		deepest = std::max(deepest, q.sag);
	}
	run(q, in, sr, 5 * 48000);
	check(deepest > 1.08f * q.sag, f("bringing the other four in makes it flinch: a sag of %.2f for a moment, settling at %.2f", deepest, q.sag));
}

TEST(filter) {
	const float sr = 48000.f;
	// What it does to a quiet saw at 100 Hz, harmonic by harmonic.
	auto harmonics = [&](float cutoff, int mode, float res, double at[3]) {
		Drone d;
		Input in = plain();
		only(in, 0);
		in.level[0] = 0.05f;
		in.voct = (float) std::log2(100.0 / FREQ_C4);
		in.cutoff = cutoff;
		in.mode = mode;
		in.res = res;
		std::vector<float> l;
		run(d, in, sr, 9600);
		run(d, in, sr, 48000, &l);
		at[0] = partial(l, 100.0, sr);
		at[1] = partial(l, 1600.0, sr);
		at[2] = partial(l, 3200.0, sr);
	};
	const float at400 = std::log(400.f / 20.f) / std::log(1000.f);
	double open[3], shut[3], band[3];
	harmonics(1.f, LOW_PASS, 0.f, open);
	harmonics(at400, LOW_PASS, 0.25f, shut);
	const double first = 20.0 * std::log10(shut[1] / open[1]), second = 20.0 * std::log10(shut[2] / open[2]);
	check(std::fabs(20.0 * std::log10(shut[0] / open[0])) < 1.5 && std::fabs(first + 24.0) < 3.0 && std::fabs(second - first + 12.0) < 1.5,
		f("low-pass at 400 Hz: 100 Hz is left alone, two octaves over it is %.1f dB down and three %.1f: 12 dB an octave", first, second));
	const float at1600 = std::log(1600.f / 20.f) / std::log(1000.f);
	harmonics(at1600, BAND_PASS, 0.25f, band);
	check(band[0] / open[0] < 0.2 && band[1] / open[1] > 0.4 && band[2] / open[2] < band[1] / open[1], f("band-pass at 1600 Hz: what is far under it is taken away (100 Hz to %.2f of what it was), what is at it kept", band[0] / open[0]));

	// It sings, at CUTOFF, and follows 1 V/oct.
	auto sung = [&](float cutoff, float cv, float split, bool key, float voct, float rate, double& right, double& level) {
		Drone d;
		Input in = plain();
		for (int i = 0; i < SAWS; i++)
			in.on[i] = false;
		in.res = 1.f;
		in.cutoff = cutoff;
		in.cutoffCv = cv;
		in.split = split;
		in.key = key;
		in.voct = voct;
		std::vector<float> l, r;
		run(d, in, rate, (int) rate);
		run(d, in, rate, (int) rate, &l, &r);
		right = pitchOf(r, rate);
		level = peak(l);
		return pitchOf(l, rate);
	};
	double right, level;
	const float at220 = std::log(220.f / 20.f) / std::log(1000.f);
	const double a = sung(at220, 0.f, 0.f, false, -2.f, sr, right, level);
	const double up = sung(at220, 1.f, 0.f, false, -2.f, sr, right, level);
	const double up2 = sung(at220, 3.f, 0.f, false, -2.f, sr, right, level);
	check(std::fabs(cents(a, 220.0)) < 3.0 && level > 1.0 && level < 12.0, f("RES all the way with no saws: it sings by itself, at CUTOFF (%.1f Hz for 220, %.1f V)", a, level));
	check(std::fabs(cents(up, 2.0 * a)) < 1.0 && std::fabs(cents(up2, 8.0 * a)) < 2.0, f("and follows 1 V/oct at CUTOFF's jack (an octave: %.1f cents out; three: %.1f)", cents(up, 2.0 * a), cents(up2, 8.0 * a)));
	const double high = sung(at220, 3.f, 0.f, false, -2.f, 96000.f, right, level), low44 = sung(at220, 3.f, 0.f, false, -2.f, 44100.f, right, level);
	check(std::fabs(cents(high, up2)) < 2.0 && std::fabs(cents(low44, up2)) < 2.0, f("at the same pitch whatever the sample rate (%.1f, %.1f and %.1f Hz)", low44, up2, high));
	const double keyed = sung(at220, 0.f, 0.f, true, -1.f, sr, right, level);
	const double unkeyed = sung(at220, 0.f, 0.f, true, -2.f, sr, right, level);
	check(std::fabs(cents(keyed, 2.0 * a)) < 1.0 && std::fabs(cents(unkeyed, a)) < 1.0, "KEY: the cutoff goes up an octave when the root does, and is where the knob says at C2");
	const double left = sung(at220, 0.f, 0.5f, false, -2.f, sr, right, level);
	check(std::fabs(cents(right, left) - 1200.0) < 15.0 && std::fabs(cents(left, a) + 600.0) < 10.0, f("SPLIT at half: the left side half an octave down and the right half an octave up (%.0f cents apart)", cents(right, left)));
	Input quiet = plain();
	for (int i = 0; i < SAWS; i++)
		quiet.on[i] = false;
	quiet.res = 0.7f;
	quiet.cutoff = at220;
	Drone q;
	std::vector<float> still;
	run(q, quiet, sr, 48000);
	run(q, quiet, sr, 48000, &still);
	check(peak(still) < 0.01, "and under four fifths of RES it does not sing");
}

TEST(drive) {
	const float sr = 48000.f;
	Input in = plain();
	chord(in, 5);
	in.cutoff = 0.8f;
	double levels[5];
	std::vector<float> clean, hot;
	for (int n = 0; n < 5; n++) {
		Drone d;
		in.drive = n / 4.f;
		std::vector<float> l;
		run(d, in, sr, 9600);
		run(d, in, sr, 48000, &l);
		levels[n] = rms(l);
		if (n == 0)
			clean = l;
		if (n == 4)
			hot = l;
	}
	double least = levels[0], most = levels[0];
	for (double v : levels) {
		least = std::min(least, v);
		most = std::max(most, v);
	}
	check(20.0 * std::log10(most / least) < 6.0, f("DRIVE changes the sound and not much the loudness: %.2f, %.2f, %.2f, %.2f, %.2f V rms across the knob", levels[0], levels[1], levels[2], levels[3], levels[4]));
	// a single low saw, driven: the top of it is flattened
	Input one = plain();
	only(one, 0);
	auto crest = [&](float drive) {
		Drone d;
		one.drive = drive;
		std::vector<float> l;
		run(d, one, sr, 9600);
		run(d, one, sr, 48000, &l);
		return peak(l) / rms(l);
	};
	const double sharp = crest(0.f), flat = crest(1.f);
	check(flat < 0.8 * sharp, f("driven hard, a saw is squared off (peak over rms %.2f, from %.2f)", flat, sharp));
}

TEST(lfos) {
	const float sr = 48000.f;
	const float oneHz = std::log(300.f) / std::log(6000.f);
	check(std::fabs(lfoHz(oneHz) - 1.f) < 1e-3f, "(an LFO at 1 Hz)");
	// shapes
	const char* said[NUM_SHAPES] = {"sine", "triangle", "ramp", "square", "steps", "wander"};
	for (int shape = 0; shape < NUM_SHAPES; shape++) {
		Drone d;
		Input in = plain();
		in.lfoRate[0] = oneHz;
		in.lfoShape[0] = shape;
		std::vector<float> v;
		for (int s = 0; s < 8 * 48000; s++) {
			float a, b;
			d.process(in, sr, a, b);
			v.push_back(d.lfo[0]);
		}
		double low = 1.0, high = -1.0, jump = 0.0, mean = 0.0;
		int changes = 0;
		for (size_t i = 0; i < v.size(); i++) {
			low = std::min(low, (double) v[i]);
			high = std::max(high, (double) v[i]);
			mean += v[i] / v.size();
			if (i > 0) {
				jump = std::max(jump, (double) std::fabs(v[i] - v[i - 1]));
				changes += v[i] != v[i - 1];
			}
		}
		bool ok = low >= -1.0001 && high <= 1.0001;
		if (shape == SINE || shape == TRIANGLE)
			ok = ok && low < -0.999 && high > 0.999 && jump < 0.001 && std::fabs(mean) < 0.01 && std::fabs(v[12000] - 1.f) < 0.01f;
		if (shape == RAMP)
			ok = ok && jump > 1.9 && std::fabs(v[24000]) < 0.01f && v[36000] > 0.49f;
		if (shape == SQUARE)
			ok = ok && (changes == 15 || changes == 16) && v[100] == 1.f && v[30000] == -1.f;
		if (shape == STEPS)
			ok = ok && changes >= 6 && changes <= 8 && high - low > 0.5;
		if (shape == WANDER)
			ok = ok && jump < 0.001 && high - low > 0.5;
		check(ok, std::string("the ") + said[shape] + f(": from %.2f to %.2f", low, high));
	}
	// to CUTOFF: three octaves either way at full depth
	{
		Drone d;
		Input in = plain();
		in.cutoff = 0.5f;
		in.lfoRate[1] = oneHz;
		in.lfoTo[1] = TO_CUTOFF;
		in.lfoDepth[1] = 0.5f;
		double least = 1e9, most = 0.0;
		for (int s = 0; s < 3 * 48000; s++) {
			float a, b;
			d.process(in, sr, a, b);
			const double hz = std::atan((double) d.g[0]) * 2.0 * sr / PI;
			least = std::min(least, hz);
			most = std::max(most, hz);
		}
		check(std::fabs(cents(most, cutoffHz(0.5f)) - 1800.0) < 30.0 && std::fabs(cents(least, cutoffHz(0.5f)) + 1800.0) < 30.0, f("an LFO to CUTOFF at half depth swings it an octave and a half either side of the knob (%.0f to %.0f Hz)", least, most));
	}
	// to PITCH, and two to one place add
	{
		Drone d;
		Input in = plain();
		in.lfoRate[0] = in.lfoRate[2] = oneHz;
		in.lfoTo[0] = TO_PITCH;
		in.lfoDepth[0] = 1.f;
		double least = 0.0, most = 0.0;
		auto swing = [&]() {
			least = most = 0.0;
			for (int s = 0; s < 3 * 48000; s++) {
				float a, b;
				d.process(in, sr, a, b);
				most = std::max(most, cents(d.hz[3], 65.4064));
				least = std::min(least, cents(d.hz[3], 65.4064));
			}
		};
		swing();
		const bool one = std::fabs(most - 100.0) < 1.0 && std::fabs(least + 100.0) < 1.0;
		in.lfoTo[2] = TO_PITCH;
		in.lfoDepth[2] = 0.5f;
		swing();
		check(one && std::fabs(most - 150.0) < 2.0, f("an LFO to PITCH at full depth is a semitone either way; a second at half adds to it (%.0f cents)", most));
	}
	// TIDE
	{
		Drone d;
		Input in = plain();
		in.lfoRate[0] = oneHz;
		in.lfoTo[0] = TO_TIDE;
		in.lfoDepth[0] = 1.f;
		run(d, in, sr, 48000);
		double least[SAWS], most[SAWS], when[SAWS];
		for (int i = 0; i < SAWS; i++) {
			least[i] = 2.0;
			most[i] = 0.0;
			when[i] = 0.0;
		}
		for (int s = 0; s < 48000; s++) {
			float a, b;
			d.process(in, sr, a, b);
			for (int i = 0; i < SAWS; i++) {
				if (d.tide[i] < least[i]) {
					least[i] = d.tide[i];
					when[i] = s / 48000.0;
				}
				most[i] = std::max(most[i], (double) d.tide[i]);
			}
		}
		bool turned = true;
		for (int i = 0; i < SAWS; i++) {
			turned = turned && least[i] < 0.01 && most[i] > 0.99;
			if (i > 0) {
				double gap = when[i] - when[i - 1];
				gap -= std::floor(gap);
				turned = turned && std::fabs(gap - 0.2) < 0.01;
			}
		}
		check(turned, "TIDE at full depth: each saw falls to nothing and comes back once a cycle, a fifth of a cycle after the one before");
		in.lfoDepth[0] = 0.5f;
		run(d, in, sr, 48000);
		float low = 2.f;
		for (int s = 0; s < 48000; s++) {
			float a, b;
			d.process(in, sr, a, b);
			low = std::min(low, d.tide[2]);
		}
		check(std::fabs(low - 0.5f) < 0.01f, "at half depth each falls to half");
	}
	// NEXT
	{
		Drone d;
		Input in = plain();
		in.lfoRate[0] = oneHz;
		in.lfoRate[1] = oneHz;
		in.lfoTo[0] = TO_NEXT;
		in.lfoDepth[0] = 0.5f;
		float least = 1e9f, most = 0.f;
		for (int s = 0; s < 3 * 48000; s++) {
			float a, b;
			d.process(in, sr, a, b);
			least = std::min(least, d.lfoRateNow[1]);
			most = std::max(most, d.lfoRateNow[1]);
		}
		check(std::fabs(most - 2.f) < 0.01f && std::fabs(least - 0.5f) < 0.01f && d.lfoRateNow[2] == 1.f / 300.f * std::pow(6000.f, 0.5f), f("NEXT at half depth: LFO 1 moves LFO 2's rate an octave either way (%.2f to %.2f Hz), and leaves LFO 3 alone", least, most));
	}
	// SYNC
	{
		Drone d;
		Input in = plain();
		in.sync = true;
		in.clockConnected = true;
		in.lfoRate[0] = 0.75f; // a beat
		in.lfoRate[1] = 0.5f;  // a bar
		in.lfoShape[0] = RAMP;
		in.lfoShape[1] = RAMP;
		const int pulse = 24000;
		float atPulse = 9.f, half = 9.f, bar = 9.f;
		for (int s = 0; s < 12 * pulse; s++) {
			in.clock = s % pulse < 480 ? 10.f : 0.f;
			float a, b;
			d.process(in, sr, a, b);
			if (s == 8 * pulse + 2)
				atPulse = d.lfo[0];
			if (s == 8 * pulse + pulse / 2)
				half = d.lfo[0];
			if (s == 11 * pulse)
				bar = d.lfo[1];
		}
		check(d.clock.locked && std::fabs(atPulse + 1.f) < 0.01f && std::fabs(half) < 0.01f && std::fabs(std::fabs(bar) - 0.f) < 0.01f && std::fabs(d.lfoRateNow[0] - 2.f) < 0.01f,
			f("SYNC: a cycle a beat begins on the beat (%.3f there, %.3f half way), and a cycle a bar is half done two beats in", atPulse, half));
	}
}

TEST(nothing_blows_up) {
	// Everything at its worst, at every rate, and at random.
	uint32_t seed = 12345;
	auto dice = [&]() {
		seed = seed * 1664525u + 1013904223u;
		return (seed >> 8) / 16777216.f;
	};
	double most = 0.0;
	bool finite = true;
	int runs = 0;
	for (float sr : {22050.f, 44100.f, 48000.f, 96000.f, 192000.f}) {
		for (int n = 0; n < 14; n++) {
			Drone d;
			Input in = plain();
			const bool worst = n < 2;
			for (int i = 0; i < SAWS; i++) {
				in.semis[i] = worst ? (i % 2 ? 36.f : -24.f) : -24.f + 60.f * dice();
				in.level[i] = worst ? 1.f : dice();
			}
			in.voct = worst ? (n ? 5.f : -5.f) : -4.f + 8.f * dice();
			in.tuning = n % 3;
			in.beat = worst ? 1.f : dice();
			in.drift = worst ? 1.f : dice();
			in.tangle = worst ? 1.f : dice();
			in.starve = worst ? 1.f : dice();
			in.cutoff = worst ? (n ? 1.f : 0.f) : dice();
			in.cutoffCv = worst ? (n ? 10.f : -10.f) : 0.f;
			in.res = worst ? 1.f : dice();
			in.drive = worst ? 1.f : dice();
			in.split = worst ? 1.f : dice();
			in.width = dice();
			in.mode = n % 2;
			in.key = n % 4 == 0;
			for (int j = 0; j < NUM_LFOS; j++) {
				in.lfoRate[j] = worst ? 1.f : dice();
				in.lfoDepth[j] = worst ? 1.f : dice();
				in.lfoShape[j] = (n + j) % NUM_SHAPES;
				in.lfoTo[j] = worst ? (j == 0 ? TO_CUTOFF : j == 1 ? TO_RES : TO_NEXT) : (int) (dice() * NUM_TO);
			}
			for (int s = 0; s < (int) (2.f * sr); s++) {
				if (s == (int) sr && worst)
					in.voct = -in.voct; // and thrown from one end to the other
				float a, b;
				d.process(in, sr, a, b);
				finite = finite && std::isfinite(a) && std::isfinite(b);
				most = std::max(most, (double) std::max(std::fabs(a), std::fabs(b)));
			}
			runs++;
		}
	}
	check(finite && most <= CEILING + 1e-3, f("%.0f patches at the worst and at random, from 22 to 192 kHz: always a number, never over %.0f V (%.2f at most)", runs, CEILING, most));
	// not a number in: a number out
	Drone d;
	Input bad = plain();
	bad.voct = NAN;
	bad.cutoffCv = INFINITY;
	bad.semis[2] = NAN;
	bad.level[1] = NAN;
	bad.tangle = NAN;
	bad.lfoDepth[0] = NAN;
	bad.lfoTo[0] = 99;
	bad.lfoShape[1] = -4;
	bad.scale = 77;
	std::vector<float> l;
	run(d, bad, 48000.f, 48000, &l);
	bool numbers = true;
	for (float v : l)
		numbers = numbers && std::isfinite(v);
	check(numbers, "and what is not a number going in does not come out as one");
}

TEST(cost_and_aliasing) {
	const float sr = 48000.f;
	// A saw at 2100 Hz: what folds back, against the saw itself.
	Drone d;
	Input in = plain();
	only(in, 0);
	in.voct = (float) std::log2(2100.0 / FREQ_C4);
	std::vector<float> l;
	run(d, in, sr, 4800);
	run(d, in, sr, 96000, &l);
	const double note = partial(l, 2100.0, sr);
	double folded = 0.0;
	for (int h = 12; h < 60; h++) {
		double at = std::fmod(2100.0 * h, 48000.0);
		if (at > 24000.0)
			at = 48000.0 - at;
		if (at < 100.0 || at > 20000.0 || std::fmod(at + 1.0, 2100.0) < 2.0)
			continue;
		folded = std::max(folded, partial(l, at, sr));
	}
	const double dB = 20.0 * std::log10(folded / note);
	check(dB < -55.0, f("a saw at 2100 Hz: the loudest thing that folds back is %.0f dB under it", dB));

	Drone all;
	Input busy = plain();
	chord(busy, 6);
	busy.beat = 0.4f;
	busy.drift = 0.5f;
	busy.tangle = 0.3f;
	busy.starve = 0.3f;
	busy.res = 0.5f;
	busy.drive = 0.4f;
	busy.cutoff = 0.6f;
	busy.width = 1.f;
	for (int j = 0; j < NUM_LFOS; j++) {
		busy.lfoTo[j] = j == 0 ? TO_CUTOFF : j == 1 ? TO_TIDE : TO_NEXT;
		busy.lfoDepth[j] = 0.5f;
	}
	const int N = 480000;
	float a = 0.f, b = 0.f, sum = 0.f;
	auto t0 = std::chrono::steady_clock::now();
	for (int s = 0; s < N; s++) {
		all.process(busy, sr, a, b);
		sum += a;
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / N;
	std::printf("  everything on: %.0f ns a sample, %.2f%% of one core at 48 kHz (%g)\n", each * 1e9, each * 48000.0 * 100.0, (double) sum * 0.0);
	check(each * 48000.0 < 0.05, "everything on costs a few hundredths of a core at most");
}

static std::string named(std::initializer_list<float> notes, float slack = 0.2f) {
	std::vector<float> v(notes);
	return chordName(v.data(), (int) v.size(), slack);
}

TEST(chord_names) {
	// the twenty in the menu, over C
	static const char* const want[] = {"", "C5", "Csus2", "Csus4", "C", "Cmaj7", "Cmaj9", "C", "", "Cm", "Cm7", "C7", "C6", "Cm6", "Cadd9",
		"C9sus4", "C 4ths", "Cdim7", "", "Fm/G#"};
	bool all = NUM_PRESETS == 20;
	std::string wrong;
	for (int p = 0; p < NUM_PRESETS && p < 20; p++) {
		float notes[SAWS];
		for (int i = 0; i < SAWS; i++)
			notes[i] = -24.f + (float) PRESETS[p].semis[i];
		const std::string got = chordName(notes, SAWS);
		if (got != want[p]) {
			all = false;
			wrong += std::string(" ") + PRESETS[p].name + ": " + got;
		}
	}
	check(all, "each of the twenty chords has its name over C, and Octaves, Unison and Cluster have none" + wrong);
	check(named({0, 4, 7}) == "C" && named({0, 3, 7}) == "Cm" && named({0, 3, 6}) == "Cdim" && named({0, 4, 8}) == "Caug" && named({0, 3, 7, 11}) == "Cm(maj7)"
			&& named({0, 3, 6, 10}) == "Cm7b5" && named({0, 5, 7, 10}) == "C7sus4" && named({0, 2, 3, 7}) == "Cm(add9)" && named({0, 2, 3, 7, 10}) == "Cm9"
			&& named({0, 2, 4, 7, 10}) == "C9" && named({0, 2, 4, 7, 9}) == "C6/9" && named({0, 3, 5, 7, 10}) == "Cm11",
		"the other kinds: " + named({0, 3, 6}) + " " + named({0, 4, 8}) + " " + named({0, 3, 7, 11}) + " " + named({0, 3, 6, 10}) + " " + named({0, 5, 7, 10}) + " " + named({0, 2, 3, 7}));
	check(named({0, 4, 11}) == "Cmaj7" && named({0, 3, 10}) == "Cm7" && named({0, 4, 10}) == "C7" && named({0, 14, 16, 22}) == "C9",
		"a seventh or a ninth with no fifth is still one: " + named({0, 4, 11}) + " " + named({0, 14, 16, 22}));
	check(named({2, 5, 9}) == "Dm" && named({-10, -7, -3, 14}) == "Dm" && named({37, 41, 44, 48}) == "C#maj7" && named({-1, 3, 6}) == "B",
		"on any root, in any octave: " + named({2, 5, 9}) + " " + named({37, 41, 44, 48}) + " " + named({-1, 3, 6}));
	check(named({4, 7, 12}) == "C/E" && named({7, 12, 16}) == "C/G" && named({-5, 0, 3, 7}) == "Cm/G" && named({10, 12, 16, 19}) == "C7/A#" && named({2, 7}) == "G5/D",
		"with another note than the root lowest, both are given: " + named({4, 7, 12}) + " " + named({-5, 0, 3, 7}) + " " + named({10, 12, 16, 19}) + " " + named({2, 7}));
	check(named({0, 4, 7, 9}) == "C6" && named({9, 12, 16, 19}) == "Am7" && named({0, 2, 7}) == "Csus2" && named({7, 12, 14}) == "Gsus4" && named({0, 3, 7, 9}) == "Cm6" && named({9, 12, 15, 19}) == "Am7b5",
		"the same notes are named from the lowest: C6 and Am7, Csus2 and Gsus4, Cm6 and Am7b5");
	check(named({5, 10, 15, 20, 25}) == "F 4ths" && named({10, 15, 20, 25, 29}) != "F 4ths/A#", "fourths are named only from the bottom of the stack: " + named({10, 15, 20, 25, 29}));
	check(named({0}) == "" && named({0, 12, 24}) == "" && named({0, 4}) == "" && named({0, 1, 2}) == "" && named({0, 2, 4, 5, 7}) == "", "one note, a bare third and a cluster have no name");
	// pure intervals are a chord still; a saw a third of a semitone out is not
	const float pure[] = {0.f, pureSemis(4), pureSemis(7), pureSemis(10)};
	check(chordName(pure, 4) == "C7" && named({0, 4.15f, 7}) == "C" && named({0, 4.3f, 7}) == "" && named({0, 3.7f, 7}) == "" && named({0, 4.15f, 7}, 0.1f) == "",
		"notes within a fifth of a semitone of their places are taken for them, and no further");
	check(named({0.4f, 4.4f, 7.4f}) == "C" && named({0.6f, 4.6f, 7.6f}) == "C#" && named({11.7f, 15.7f, 18.7f}) == "C", "a chord that is off the notes as a whole is named by the nearest");
	const float bad[] = {0.f, NAN, 7.f};
	const float huge[] = {0.f, 1e30f, 7.f};
	check(chordName(bad, 3) == "" && chordName(huge, 3) == "" && chordName(NULL, 3) == "" && chordName(pure, 0) == "" && chordName(pure, 1) == "", "and nonsense has no name");
}

int main() {
	RUN(laws);
	RUN(tuning);
	RUN(in_key);
	RUN(pitch);
	RUN(pure_and_beat);
	RUN(poly);
	RUN(glide);
	RUN(chords);
	RUN(chord_names);
	RUN(levels);
	RUN(width);
	RUN(at_nothing);
	RUN(tangle_and_drift);
	RUN(starve);
	RUN(filter);
	RUN(drive);
	RUN(lfos);
	RUN(nothing_blows_up);
	RUN(cost_and_aliasing);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
