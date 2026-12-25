// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Draen.hpp"
#include <algorithm>

namespace draen {

static const double PI = 3.14159265358979323846;

static inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
static inline float smooth(float x) { return x * x * (3.f - 2.f * x); }
static inline float finite(float x, float otherwise) { return std::isfinite(x) ? x : otherwise; }
// Close to tanh, and exactly +-1 from 3 outwards.
static inline float soft(float x) {
	if (x >= 3.f)
		return 1.f;
	if (x <= -3.f)
		return -1.f;
	const float x2 = x * x;
	return x * (27.f + x2) / (27.f + 9.f * x2);
}
static inline uint32_t scramble(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}
// -1 to 1, the same for the same two numbers.
static inline float chance(uint32_t a, uint32_t b) { return (scramble(a ^ scramble(b + 0x9e3779b9U)) >> 8) * (2.f / 16777216.f) - 1.f; }

// ---------------------------------------------------------------- pitch

static const bool SCALES[NUM_SCALES][12] = {
	{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, // off (not used)
	{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, // chromatic
	{1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}, // major
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // natural minor
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1}, // harmonic minor
	{1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0}, // dorian
	{1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // phrygian
	{1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0}, // major pentatonic
	{1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0}, // minor pentatonic
};

const char* scaleName(int scale) {
	static const char* const names[NUM_SCALES] = {"Off", "Chromatic", "Major", "Minor", "Harmonic minor", "Dorian",
	                                              "Phrygian", "Major pentatonic", "Minor pentatonic"};
	return scale >= 0 && scale < NUM_SCALES ? names[scale] : "";
}

const char* noteName(int note) {
	static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return names[((note % 12) + 12) % 12];
}

static inline bool inScale(int note, int scale, int root) { return SCALES[scale][(((note - root) % 12) + 12) % 12]; }

float quantise(float volts, int scale, int root) {
	if (scale <= SCALE_OFF || scale >= NUM_SCALES || !std::isfinite(volts))
		return volts;
	float semis = volts * 12.f;
	int nearest = (int) std::floor(semis + 0.5f);
	// Look outwards from the nearest semitone; on a tie the lower note wins.
	for (int d = 0; d <= 6; d++) {
		int below = nearest - d, above = nearest + d;
		bool belowOk = inScale(below, scale, root), aboveOk = inScale(above, scale, root);
		if (belowOk && aboveOk)
			return (std::fabs(semis - below) <= std::fabs(above - semis) + 1e-3f ? below : above) / 12.f;
		if (belowOk)
			return below / 12.f;
		if (aboveOk)
			return above / 12.f;
	}
	return nearest / 12.f;
}

const char* tuningName(int tuning) {
	static const char* const names[NUM_TUNINGS] = {"EQUAL", "PURE", "FREE"};
	return tuning >= 0 && tuning < NUM_TUNINGS ? names[tuning] : "";
}

float pureSemis(int semis) {
	// The twelve as ratios of small whole numbers.
	static const double ratios[12] = {1.0, 16.0 / 15.0, 9.0 / 8.0, 6.0 / 5.0, 5.0 / 4.0, 4.0 / 3.0, 45.0 / 32.0, 3.0 / 2.0, 8.0 / 5.0, 5.0 / 3.0, 9.0 / 5.0, 15.0 / 8.0};
	const int octave = (int) std::floor(semis / 12.0);
	const int within = semis - 12 * octave;
	return (float) (12.0 * octave + 12.0 * std::log2(ratios[within]));
}

int keyed(int semis, float noteVolts, int scale, int root) {
	if (scale <= SCALE_CHROMATIC || scale >= NUM_SCALES || !std::isfinite(noteVolts))
		return semis;
	const int note = (int) std::floor(noteVolts * 12.f + 0.5f);
	auto nearest = [&]() { return (int) std::floor(quantise((float) (note + semis) / 12.f, scale, root) * 12.f + 0.5f) - note; };
	int notes[12], count = 0, at = -1;
	const int place = (((note - root) % 12) + 12) % 12;
	for (int n = 0; n < 12; n++) {
		if (!SCALES[scale][n])
			continue;
		if (n == place)
			at = count;
		notes[count++] = n;
	}
	const int octave = (int) std::floor(semis / 12.0);
	const int within = semis - 12 * octave;
	// How many notes of a seven-note scale each interval is: a second one, a
	// third two. The tritone is neither a fourth nor a fifth.
	static const int steps[12] = {0, 1, 1, 2, 2, 3, -1, 4, 5, 5, 6, 6};
	if (count != 7 || at < 0 || steps[within] < 0)
		return nearest();
	const int to = at + steps[within];
	return notes[to % 7] + 12 * (to / 7) - notes[at] + 12 * octave;
}

float sawSemis(float knob, int tuning, bool inKey, float noteVolts, int scale, int root) {
	knob = std::max(TUNE_LOW, std::min(TUNE_HIGH, finite(knob, 0.f)));
	if (tuning == FREE)
		return knob;
	int whole = (int) std::floor(knob + 0.5f);
	if (inKey)
		whole = keyed(whole, noteVolts, scale, root);
	return tuning == PURE ? pureSemis(whole) : (float) whole;
}

float sawSlide(float knob, int tuning, bool inKey, float noteVolts, int scale, int root) {
	knob = std::max(TUNE_LOW, std::min(TUNE_HIGH, finite(knob, 0.f)));
	const float under = std::floor(knob), share = knob - under;
	const float a = sawSemis(under, tuning, inKey, noteVolts, scale, root);
	if (share <= 0.f)
		return a;
	return a + share * (sawSemis(under + 1.f, tuning, inKey, noteVolts, scale, root) - a);
}

// ---------------------------------------------------------------- chords

const ChordPreset PRESETS[] = {
	{"Octaves", {-12, 0, 0, 12, 24}},
	{"Fifths", {-12, 0, 7, 12, 19}},
	{"Sus 2", {0, 7, 12, 14, 19}},
	{"Sus 4", {0, 5, 7, 12, 17}},
	{"Triad", {-12, 0, 7, 16, 19}},
	{"Seventh", {0, 7, 11, 16, 19}},
	{"Ninth", {0, 7, 11, 14, 16}},
	{"Harmonics", {0, 12, 19, 24, 28}},
	{"Unison", {0, 0, 0, 0, 0}},
	{"Minor", {-12, 0, 7, 15, 19}},
	{"Minor seventh", {0, 7, 10, 15, 19}},
	{"Dominant seventh", {0, 7, 10, 16, 19}},
	{"Sixth", {0, 7, 9, 16, 19}},
	{"Minor sixth", {0, 7, 9, 15, 19}},
	{"Add nine", {0, 7, 14, 16, 19}},
	{"Eleventh", {0, 7, 10, 14, 17}},
	{"Fourths", {0, 5, 10, 15, 20}},
	{"Diminished", {0, 3, 6, 9, 12}},
	{"Cluster", {0, 2, 4, 5, 7}},
	{"Undertones", {12, 0, -7, -12, -16}}, // of the note an octave over the root, so that all five are in reach of the knobs
};
const int NUM_PRESETS = (int) (sizeof PRESETS / sizeof PRESETS[0]);
const int FACTORY[CHORDS] = {0, 1, 2, 3, 4, 5, 6, 7};

Chord presetChord(int preset) {
	preset = preset < 0 ? 0 : (preset >= NUM_PRESETS ? NUM_PRESETS - 1 : preset);
	Chord c;
	for (int i = 0; i < SAWS; i++) {
		c.tune[i] = (float) PRESETS[preset].semis[i];
		c.level[i] = 1.f;
		c.on[i] = 1.f;
	}
	return c;
}

// The kinds of chord chordName() knows, as the notes each has over its root
// (a bit for each of the twelve). The order is which is taken first when the
// lowest note is not the root and the notes could be two chords.
struct ChordKind {
	const char* suffix;
	unsigned notes;
	bool rootLowest; // named only with its root as the lowest note
};
#define N(n) (1u << (n))
static const ChordKind KINDS[] = {
	{"", N(0) | N(4) | N(7), false},
	{"m", N(0) | N(3) | N(7), false},
	{"5", N(0) | N(7), false},
	{"sus2", N(0) | N(2) | N(7), false},
	{"sus4", N(0) | N(5) | N(7), false},
	{"dim", N(0) | N(3) | N(6), false},
	{"aug", N(0) | N(4) | N(8), false},
	{"maj7", N(0) | N(4) | N(7) | N(11), false},
	{"m7", N(0) | N(3) | N(7) | N(10), false},
	{"7", N(0) | N(4) | N(7) | N(10), false},
	{"6", N(0) | N(4) | N(7) | N(9), false},
	{"m6", N(0) | N(3) | N(7) | N(9), false},
	{"m(maj7)", N(0) | N(3) | N(7) | N(11), false},
	{"dim7", N(0) | N(3) | N(6) | N(9), false},
	{"m7b5", N(0) | N(3) | N(6) | N(10), false},
	{"7sus4", N(0) | N(5) | N(7) | N(10), false},
	{"add9", N(0) | N(2) | N(4) | N(7), false},
	{"m(add9)", N(0) | N(2) | N(3) | N(7), false},
	{"maj9", N(0) | N(2) | N(4) | N(7) | N(11), false},
	{"m9", N(0) | N(2) | N(3) | N(7) | N(10), false},
	{"9", N(0) | N(2) | N(4) | N(7) | N(10), false},
	{"6/9", N(0) | N(2) | N(4) | N(7) | N(9), false},
	{"9sus4", N(0) | N(2) | N(5) | N(7) | N(10), false},
	{"m11", N(0) | N(3) | N(5) | N(7) | N(10), false},
	// with no fifth
	{"maj7", N(0) | N(4) | N(11), false},
	{"m7", N(0) | N(3) | N(10), false},
	{"7", N(0) | N(4) | N(10), false},
	{"maj9", N(0) | N(2) | N(4) | N(11), false},
	{"m9", N(0) | N(2) | N(3) | N(10), false},
	{"9", N(0) | N(2) | N(4) | N(10), false},
	// five fourths, one on another
	{" 4ths", N(0) | N(5) | N(10) | N(3) | N(8), true},
};
#undef N
static const int NUM_KINDS = (int) (sizeof KINDS / sizeof KINDS[0]);

std::string chordName(const float* semis, int count, float slack) {
	if (!semis || count < 2)
		return "";
	float lowest = 0.f;
	for (int i = 0; i < count; i++) {
		if (!std::isfinite(semis[i]) || std::fabs(semis[i]) > 1000.f)
			return "";
		if (i == 0 || semis[i] < lowest)
			lowest = semis[i];
	}
	unsigned notes = 0;
	for (int i = 0; i < count; i++) {
		const float over = semis[i] - lowest;
		const float whole = std::floor(over + 0.5f);
		if (std::fabs(over - whole) > slack)
			return "";
		notes |= 1u << ((int) whole % 12);
	}
	const int bass = (int) std::floor(lowest + 0.5f);
	int kind = -1, root = 0;
	for (int r = 0; r < 12; r++) {
		if (!(notes >> r & 1u))
			continue;
		const unsigned from = ((notes >> r) | (notes << (12 - r))) & 0xfffu; // the same notes, over this one
		for (int k = 0; k < NUM_KINDS; k++) {
			if (KINDS[k].notes != from || (r > 0 && KINDS[k].rootLowest))
				continue;
			if (r == 0)
				return std::string(noteName(bass)) + KINDS[k].suffix;
			if (kind < 0 || k < kind) {
				kind = k;
				root = r;
			}
		}
	}
	if (kind < 0)
		return "";
	return std::string(noteName(bass + root)) + KINDS[kind].suffix + "/" + noteName(bass);
}

void Chords::reset() {
	for (int n = 0; n < CHORDS; n++)
		chord[n] = presetChord(FACTORY[n]);
	last = -1.f;
	moving = false;
	left = 0.f;
	shadow = target = chord[0];
}

void Chords::store(int n, const Chord& c) {
	if (n >= 0 && n < CHORDS)
		chord[n] = c;
}

Chord Chords::at(float position) const {
	position = std::max(0.f, std::min((float) (CHORDS - 1), finite(position, 0.f)));
	const int a = std::min(CHORDS - 2, (int) std::floor(position));
	const float t = position - (float) a;
	Chord c;
	for (int i = 0; i < SAWS; i++) {
		c.tune[i] = chord[a].tune[i] + t * (chord[a + 1].tune[i] - chord[a].tune[i]);
		c.level[i] = chord[a].level[i] + t * (chord[a + 1].level[i] - chord[a].level[i]);
		c.on[i] = chord[a].on[i] + t * (chord[a + 1].on[i] - chord[a].on[i]);
	}
	return c;
}

void Chords::go(float position, float glide, const Chord& now) {
	position = std::max(0.f, std::min((float) (CHORDS - 1), finite(position, 0.f)));
	last = position;
	target = at(position);
	if (!moving)
		shadow = now;
	left = glide > 0.f ? glide : 0.f;
	moving = true;
}

bool Chords::follow(float position, float glide, float dt, Chord& now) {
	position = std::max(0.f, std::min((float) (CHORDS - 1), finite(position, 0.f)));
	if (last < 0.f) {
		last = position; // where it was when the patch was opened: nothing moves
		return false;
	}
	if (std::fabs(position - last) > 1e-3f) { // a steady voltage is not taken for a moving one
		last = position;
		target = at(position);
		if (!moving)
			shadow = now;
		left = glide > 0.f ? glide : 0.f;
		moving = true;
	}
	if (!moving)
		return false;
	const bool there = left <= dt;
	const float share = there ? 1.f : dt / left;
	left -= dt;
	for (int i = 0; i < SAWS; i++) {
		shadow.tune[i] = there ? target.tune[i] : shadow.tune[i] + share * (target.tune[i] - shadow.tune[i]);
		shadow.level[i] = there ? target.level[i] : shadow.level[i] + share * (target.level[i] - shadow.level[i]);
		shadow.on[i] = there ? target.on[i] : shadow.on[i] + share * (target.on[i] - shadow.on[i]);
		now.tune[i] = shadow.tune[i];
		now.level[i] = shadow.level[i];
		now.on[i] = shadow.on[i] >= 0.5f ? 1.f : 0.f;
	}
	if (there)
		moving = false;
	return true;
}

// ---------------------------------------------------------------- laws

const float BEAT_STEPS[SAWS] = {0.f, 1.f, -1.f, 2.f, -2.f};
const float PAN_AT[SAWS] = {0.f, -0.4f, 0.4f, -0.9f, 0.9f};
static const float DRIFT_SECONDS[SAWS] = {1.f, 9.f, 14.f, 23.f, 37.f}; // a turn of each saw's wander
static const float LOAD_FULL = 0.4f;     // what the five saws together come to, all up
static const float DRIVE_CEILING = 3.f;  // of full scale: where the drive stops
static const float SLEW = 2.5f;          // of full scale: how far a stage of the filter can be asked to move
// A stage of the filter does as it is asked up to full scale, and bends
// from there to SLEW: so a quiet sound, and the filter's own singing, are
// exact, and a loud one drags it about.
static inline float bend(float x) {
	const float size = std::fabs(x);
	if (size <= 1.f)
		return x;
	const float bent = 1.f + (SLEW - 1.f) * soft((size - 1.f) / (SLEW - 1.f));
	return x < 0.f ? -bent : bent;
}
static const float BETA = 0.2f;          // how fast the filter's ringing is held as it grows

float glideSeconds(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return 20.f * knob * knob;
}
float fadeSeconds(float knob) { return 0.005f * std::pow(4000.f, clamp01(finite(knob, 0.f))); }
float beatHz(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return 4.f * knob * knob;
}
float tangleDepth(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return 1.5f * knob * knob;
}
float driveGain(float knob) { return std::pow(10.f, 1.5f * clamp01(finite(knob, 0.f))); }
float cutoffHz(float knob) { return 20.f * std::pow(1000.f, clamp01(finite(knob, 1.f))); }
float cutoffOctaves(float knob) { return std::log2(cutoffHz(knob) / FREQ_C4); }
float resDamping(float knob) {
	knob = clamp01(finite(knob, 0.f));
	if (knob <= 0.8f) {
		const float open = 1.f - knob / 0.8f;
		return 2.f * open * open;
	}
	return -0.12f * (knob - 0.8f) / 0.2f;
}
float levelGain(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return 1.25f * knob * knob;
}
float lfoHz(float knob) { return (1.f / 300.f) * std::pow(6000.f, clamp01(finite(knob, 0.5f))); }
float lfoBeats(float knob) {
	static const float beats[9] = {64.f, 32.f, 16.f, 8.f, 4.f, 2.f, 1.f, 0.5f, 0.25f};
	return beats[(int) std::floor(clamp01(finite(knob, 0.5f)) * 8.f + 0.5f)];
}

int inTimeBeats(int inTime) {
	static const int beats[NUM_IN_TIME] = {0, 1, 4, 16};
	return inTime >= 0 && inTime < NUM_IN_TIME ? beats[inTime] : 0;
}
const char* inTimeName(int inTime) {
	static const char* const names[NUM_IN_TIME] = {"FREE", "1 BEAT", "1 BAR", "4 BARS"};
	return inTime >= 0 && inTime < NUM_IN_TIME ? names[inTime] : "";
}
const char* shapeName(int shape) {
	static const char* const names[NUM_SHAPES] = {"SINE", "TRIANGLE", "RAMP", "SQUARE", "STEPS", "WANDER"};
	return shape >= 0 && shape < NUM_SHAPES ? names[shape] : "";
}
const char* toName(int to) {
	static const char* const names[NUM_TO] = {"OFF", "CUTOFF", "RES", "SPLIT", "DRIVE", "TANGLE", "BEAT", "WIDTH", "STARVE", "PITCH", "TIDE", "NEXT"};
	return to >= 0 && to < NUM_TO ? names[to] : "";
}

// ---------------------------------------------------------------- the clock

// As Swearm's: the period is the time between the last two pulses, and the
// count of beats is steered a little at each pulse so that it stays in step.
void Clock::process(float dt, bool connected, float volts) {
	if (connected) {
		bool edge = false;
		if (!high && volts >= 1.f) {
			high = true;
			edge = true;
		}
		else if (high && !(volts > 0.5f))
			high = false;
		since += dt;
		if (edge) {
			if (haveLast && since > 0.0005 && since < 20.0) {
				if (period > 0.0) {
					const double late = beat - std::floor(beat + 0.5); // how far past a whole beat the count is
					rate = std::max(0.5, std::min(1.5, 1.0 - late)) / since;
				}
				else {
					beat = 0.0;
					rate = 1.0 / since;
				}
				period = since;
			}
			haveLast = true;
			since = 0.0;
		}
		// it has stopped: two pulses missed
		if (period > 0.0 && since > std::max(2.5 * period, 0.05)) {
			period = 0.0;
			haveLast = false;
		}
		if (since > 20.0)
			haveLast = false;
	}
	else {
		high = haveLast = false;
		period = since = 0.0;
	}
	locked = period > 0.0;
	beatStep = locked ? rate * dt : 0.0;
	beat += beatStep;
}

// ---------------------------------------------------------------- back from twice the sample rate

// A half-band low-pass of 31 taps (every other one is nothing, but for the
// middle).
static const float* halfBand() {
	static float taps[TAPS];
	static bool made = false;
	if (!made) {
		auto bessel = [](double x) {
			double sum = 1.0, term = 1.0;
			for (int k = 1; k < 30; k++) {
				term *= (x / (2.0 * k)) * (x / (2.0 * k));
				sum += term;
			}
			return sum;
		};
		const int middle = TAPS / 2;
		const double beta = 8.0;
		double odd = 0.0;
		for (int n = 0; n < TAPS; n++) {
			const int m = n - middle;
			if (m % 2 == 0) {
				taps[n] = 0.f;
				continue;
			}
			const double window = bessel(beta * std::sqrt(1.0 - (double) m * m / ((middle + 1.0) * (middle + 1.0)))) / bessel(beta);
			const double v = std::sin(PI * m / 2.0) / (PI * m) * window;
			taps[n] = (float) v;
			odd += v;
		}
		for (int n = 0; n < TAPS; n++)
			taps[n] = (float) (taps[n] * 0.5 / odd);
		taps[middle] = 0.5f;
		made = true;
	}
	return taps;
}

// ---------------------------------------------------------------- the drone

void Drone::reset() {
	const uint32_t kept = seed;
	*this = Drone();
	seed = kept;
}

float Drone::shapeAt(int lfoIndex, int shape, double p, uint32_t cycle, uint32_t salt) const {
	const uint32_t who = seed ^ (uint32_t) (lfoIndex * 7919 + salt * 104729 + 17);
	switch (shape) {
		case TRIANGLE: return (float) (p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0));
		case RAMP: return (float) (2.0 * p - 1.0);
		case SQUARE: return p < 0.5 ? 1.f : -1.f;
		case STEPS: return chance(who, cycle);
		case WANDER: {
			const float a = chance(who, cycle), b = chance(who, cycle + 1);
			return a + (b - a) * smooth((float) p);
		}
		default: return (float) std::sin(2.0 * PI * p);
	}
}

void Drone::runLfos(const Input& in, float dt) {
	float next[NUM_LFOS] = {};
	for (int j = 0; j < NUM_LFOS; j++)
		if (in.lfoTo[j] == TO_NEXT)
			next[(j + 1) % NUM_LFOS] += LFO_NEXT_OCTAVES * clamp01(finite(in.lfoDepth[j], 0.f)) * lfo[j];
	for (int i = 0; i < NUM_LFOS; i++) {
		if (in.sync && clock.locked) {
			// In step with the clock: a cycle is a whole number of beats
			// and begins on one.
			const double cycles = 1.0 / lfoBeats(in.lfoRate[i]);
			const double at = clock.beat * cycles;
			const double whole = std::floor(at);
			lfoPhase[i] = at - whole;
			lfoCycle[i] = (uint32_t) (int64_t) whole;
			lfoRateNow[i] = (float) (cycles * clock.rate);
		}
		else {
			const float hz = lfoHz(in.lfoRate[i]) * (next[i] != 0.f ? std::pow(2.f, next[i]) : 1.f);
			lfoRateNow[i] = hz;
			lfoPhase[i] += (double) hz * dt;
			if (lfoPhase[i] >= 1.0) {
				lfoPhase[i] -= std::floor(lfoPhase[i]);
				lfoCycle[i]++;
			}
		}
		const int shape = in.lfoShape[i] < 0 || in.lfoShape[i] >= NUM_SHAPES ? SINE : in.lfoShape[i];
		lfo[i] = shapeAt(i, shape, lfoPhase[i], lfoCycle[i], 0);
	}
}

void Drone::refresh(const Input& in, float sampleRate, bool exact) {
	const float dt = BLOCK / sampleRate;
	const float steps = 2.f * BLOCK; // of the sound, at twice the sample rate, before this is worked out again

	// what the LFOs add, by where each is sent
	float mod[NUM_TO] = {};
	for (int j = 0; j < NUM_LFOS; j++) {
		const int to = in.lfoTo[j];
		if (to > TO_OFF && to < NUM_TO && to != TO_TIDE && to != TO_NEXT)
			mod[to] += clamp01(finite(in.lfoDepth[j], 0.f)) * lfo[j];
	}

	// The notes. With one channel at V/OCT every saw stands over one root;
	// with more, each saw has a channel of its own, and those left over take
	// the channels round again an octave up.
	const int scale = in.scale < 0 || in.scale >= NUM_SCALES ? SCALE_OFF : in.scale;
	const bool together = in.channels < 2;
	const int channels = std::min(SAWS, std::max(1, in.channels));
	const float root = quantise(std::max(-8.f, std::min(8.f, finite(in.voct, 0.f))), scale, in.root);
	const float glide = glideSeconds(in.glide);
	for (int i = 0; i < SAWS; i++) {
		float to = root;
		if (!together)
			to = quantise(std::max(-8.f, std::min(8.f, finite(in.notes[i % channels], 0.f))), scale, in.root) + (float) (i / channels);
		if (exact || glide <= 0.f) {
			note[i] = noteTo[i] = to;
			continue;
		}
		if (to != noteTo[i]) {
			noteTo[i] = to;
			noteRate[i] = std::fabs(to - note[i]) / glide;
		}
		const float step = noteRate[i] * dt;
		note[i] = std::fabs(to - note[i]) <= step ? to : note[i] + (to > note[i] ? step : -step);
	}

	// The supply. The louder the saws are together the further it falls, and
	// it falls further for a moment when the load jumps.
	const float starve = clamp01(finite(in.starve, 0.f) + LFO_KNOB * mod[TO_STARVE]);
	if (starve > 0.f) {
		const float load = loadFast / LOAD_FULL, jump = std::max(0.f, loadFast - loadSlow) / LOAD_FULL;
		sag = starve * std::min(1.5f, load + 1.5f * jump);
	}
	else {
		sag = 0.f;
	}
	const float sagged = std::min(1.f, sag);
	sagLevel = 1.f - 0.3f * sagged;

	// where each saw is
	const float beat = clamp01(finite(in.beat, 0.f) + LFO_KNOB * mod[TO_BEAT]);
	const float stepHz = beatHz(beat);
	const int beats = inTimeBeats(in.inTime);
	const bool timed = beats > 0 && clock.locked && clock.period > 0.0 && stepHz > 0.f;
	const double whole = timed ? std::max(1.0, std::floor((double) stepHz * beats * clock.period + 0.5)) : 0.0;
	const float drift = clamp01(finite(in.drift, 0.f));
	const float tune = std::max(-6.f, std::min(6.f, finite(in.tune, 0.f)));
	const float pitchMod = LFO_PITCH_SEMIS * mod[TO_PITCH] / 12.f;
	for (int i = 0; i < SAWS; i++) {
		const float semis = !together ? 0.f : (in.slide ? sawSlide(in.semis[i], in.tuning, in.inKey, root, scale, in.root) : sawSemis(in.semis[i], in.tuning, in.inKey, root, scale, in.root));
		const float over = together ? semis : 12.f * (note[i] - note[0]);
		float cents = 0.f;
		if (i > 0 && drift > 0.f) {
			driftAt[i] += (double) dt / DRIFT_SECONDS[i];
			const double at = std::floor(driftAt[i]);
			const float a = chance(seed + (uint32_t) i * 31u, (uint32_t) (int64_t) at), b = chance(seed + (uint32_t) i * 31u, (uint32_t) (int64_t) at + 1u);
			cents += DRIFT_CENTS * drift * (a + (b - a) * smooth((float) (driftAt[i] - at)));
		}
		if (sag > 0.f)
			cents -= sag * (40.f + 50.f * clamp01((over + 12.f) / 48.f)); // the higher ones droop further
		double f = (double) FREQ_C4 * std::pow(2.0, (double) note[i] + tune + semis / 12.0 + pitchMod + cents / 1200.0);
		if (timed)
			lockCycles[i] = (float) (BEAT_STEPS[i] * whole / beats);
		else {
			lockCycles[i] = 0.f;
			f += (double) BEAT_STEPS[i] * stepHz;
		}
		f = std::max(1.0, std::min(0.45 * sampleRate, f));
		inc[i] = f / (2.0 * sampleRate);
		hz[i] = (float) std::max(1.0, f + (double) lockCycles[i] * clock.rate);
	}

	// how loud each is, and where
	const float width = clamp01(finite(in.width, 0.f) + LFO_KNOB * mod[TO_WIDTH]);
	fadeStep = 1.f / (fadeSeconds(in.fade) * 2.f * sampleRate);
	for (int i = 0; i < SAWS; i++) {
		gainTo[i] = clamp01(finite(in.level[i], 0.f)) * (in.on[i] ? 1.f : 0.f) * clamp01(finite(in.cv[i], 0.f));
		if (exact)
			gain[i] = gainTo[i];
		const float pan = PAN_AT[i] * width;
		panL[i] = std::sqrt(1.f - pan);
		panR[i] = std::sqrt(1.f + pan);
		tideTo[i] = 1.f;
	}
	// TIDE: an LFO fanned across the five, each a fifth of a cycle behind
	// the one before.
	for (int j = 0; j < NUM_LFOS; j++) {
		if (in.lfoTo[j] != TO_TIDE)
			continue;
		const float depth = clamp01(finite(in.lfoDepth[j], 0.f));
		const int shape = in.lfoShape[j] < 0 || in.lfoShape[j] >= NUM_SHAPES ? SINE : in.lfoShape[j];
		for (int i = 0; i < SAWS; i++) {
			float v;
			if (shape == STEPS || shape == WANDER) {
				v = shapeAt(j, shape, lfoPhase[j], lfoCycle[j], (uint32_t) i + 1u); // each its own line
			}
			else {
				double p = lfoPhase[j] - (double) i / SAWS;
				if (p < 0.0)
					p += 1.0;
				v = shapeAt(j, shape, p, lfoCycle[j], 0);
			}
			tideTo[i] *= 1.f - depth * (0.5f + 0.5f * v);
		}
	}
	for (int i = 0; i < SAWS; i++) {
		if (exact)
			tide[i] = tideTo[i];
		loud[i] = gain[i] * tide[i];
	}
	tangle = tangleDepth(clamp01(finite(in.tangle, 0.f) + LFO_KNOB * mod[TO_TANGLE]));

	// DRIVE, with the level brought back after: by what it does to a sound
	// half of full scale.
	const float drive = clamp01(finite(in.drive, 0.f) + LFO_KNOB * mod[TO_DRIVE]);
	driveTo = driveGain(drive);
	driveLevelTo = soft(0.5f / DRIVE_CEILING) / soft(0.5f * driveTo / DRIVE_CEILING);

	// the filter, a side each
	const float res = clamp01(finite(in.res, 0.f) + LFO_KNOB * mod[TO_RES]) * (1.f - 0.6f * sagged);
	const float kTo = resDamping(res);
	float octaves = cutoffOctaves(in.cutoff) + finite(in.cutoffCv, 0.f) + LFO_CUTOFF_OCTAVES * mod[TO_CUTOFF] - STARVE_OCTAVES * sagged;
	if (in.key)
		octaves += note[0] + tune - KEY_AT;
	const float split = clamp01(finite(in.split, 0.f) + LFO_KNOB * mod[TO_SPLIT]);
	mode = in.mode == BAND_PASS ? BAND_PASS : LOW_PASS;
	for (int c = 0; c < 2; c++) {
		const float at = std::max(-8.f, std::min(8.f, octaves + (c == 0 ? -split : split)));
		const float f = std::max(20.f, std::min(std::min(20000.f, 0.45f * sampleRate), FREQ_C4 * std::pow(2.f, at)));
		const float gTo = std::tan((float) PI * f / (2.f * sampleRate));
		if (exact) {
			g[c] = gTo;
			gStep[c] = 0.f;
		}
		else {
			gStep[c] = (gTo - g[c]) / steps;
		}
	}
	if (exact) {
		k = kTo;
		kStep = 0.f;
		driveNow = driveTo;
		driveLevel = driveLevelTo;
	}
	else {
		kStep = (kTo - k) / steps;
	}
	volumeTo = levelGain(in.volume) * clamp01(finite(in.volumeCv, 0.f));
	if (exact)
		volume = volumeTo;
}

// What takes the corner off a saw where it falls: `t` is where it is in its
// cycle and `dt` how far it moves in a step.
static inline float corner(double t, double dt) {
	if (dt <= 1e-9)
		return 0.f;
	if (t < dt) {
		t /= dt;
		return (float) (t + t - t * t - 1.0);
	}
	if (t > 1.0 - dt) {
		t = (t - 1.0) / dt;
		return (float) (t * t + t + t + 1.0);
	}
	return 0.f;
}

// Nothing leaves louder than CEILING: as it was up to two thirds of that, and
// bent over above.
static inline float ceiling(float volts) {
	const float knee = CEILING * 2.f / 3.f, room = CEILING - knee;
	const float size = std::fabs(volts);
	if (size <= knee)
		return volts;
	const float bent = knee + room * soft((size - knee) / room);
	return volts < 0.f ? -bent : bent;
}

void Drone::process(const Input& in, float sampleRate, float& left, float& right) {
	const float dt = 1.f / sampleRate;
	clock.process(dt, in.clockConnected, in.clock);
	runLfos(in, dt);
	const bool exact = !started;
	if (exact || blockAt == 0) {
		refresh(in, sampleRate, exact);
		blockAt = 0;
	}
	blockAt = (blockAt + 1) % BLOCK;
	started = true;

	const float tideCoef = 1.f - std::exp(-1.f / (0.005f * 2.f * sampleRate));
	const float fastCoef = 1.f - std::exp(-1.f / (0.03f * 2.f * sampleRate));
	const float slowCoef = 1.f - std::exp(-1.f / (1.5f * 2.f * sampleRate));
	const float rampCoef = 1.f - std::exp(-1.f / (0.002f * 2.f * sampleRate));
	const double beatStep = 0.5 * clock.beatStep;
	const bool driven = driveTo > 1.0001f || driveNow > 1.0001f;

	for (int half = 0; half < 2; half++) {
		// the saws
		float side[2] = {0.f, 0.f}, all = 0.f;
		float before = was[SAWS - 1];
		for (int i = 0; i < SAWS; i++) {
			if (gain[i] != gainTo[i])
				gain[i] = std::fabs(gainTo[i] - gain[i]) <= fadeStep ? gainTo[i] : gain[i] + (gainTo[i] > gain[i] ? fadeStep : -fadeStep);
			tide[i] += (tideTo[i] - tide[i]) * tideCoef;
			const float a = gain[i] * tide[i] * sagLevel;
			double d = inc[i] + (double) lockCycles[i] * beatStep;
			if (tangle > 0.f)
				d *= 1.0 + (double) (tangle * before); // pushed by the saw before it, as hard as that one is loud
			d = d < 0.0 ? 0.0 : (d > 0.45 ? 0.45 : d);
			double p = phase[i] + d;
			if (p >= 1.0)
				p -= 1.0;
			phase[i] = p;
			const float saw = ((float) (p + p - 1.0) - corner(p, d)) * a;
			was[i] = before = saw;
			side[0] += saw * panL[i];
			side[1] += saw * panR[i];
			all += saw;
		}
		side[0] *= SAW_GAIN;
		side[1] *= SAW_GAIN;
		const float load = std::fabs(all) * SAW_GAIN;
		loadFast += (load - loadFast) * fastCoef;
		loadSlow += (load - loadSlow) * slowCoef;

		// the drive, then the filter
		driveNow += (driveTo - driveNow) * rampCoef;
		driveLevel += (driveLevelTo - driveLevel) * rampCoef;
		k += kStep;
		for (int c = 0; c < 2; c++) {
			float x = side[c];
			if (driven) {
				// brought in over the first of the knob's travel, so that at
				// nothing it is not in the path
				const float shaped = DRIVE_CEILING * soft(x * driveNow / DRIVE_CEILING);
				x += std::min(1.f, (driveNow - 1.f) / 0.07f) * (shaped - x);
			}
			x += 3e-5f * chance(0x51ed27u, (uint32_t) (phase[0] * 4294967295.0)); // a breath of noise, for the filter to start singing from
			g[c] += gStep[c];
			const float gNow = g[c];
			// What holds the ringing back grows with the ringing itself. It
			// is worked out from where this step is going to be, found by
			// trying the step once with where the last one was.
			float damp = k + BETA * bpWas[c] * bpWas[c];
			float hp = (x - (damp + gNow) * s1[c] - s2[c]) / (1.f + damp * gNow + gNow * gNow);
			const float ahead = gNow * bend(hp) + s1[c];
			damp = k + BETA * ahead * ahead;
			hp = (x - (damp + gNow) * s1[c] - s2[c]) / (1.f + damp * gNow + gNow * gNow);
			// The two stages can only be asked to move so far in a step, and
			// bend as they near it.
			const float v1 = gNow * bend(hp);
			const float bp = v1 + s1[c];
			s1[c] = bp + v1;
			const float v2 = gNow * bend(bp);
			const float lp = v2 + s2[c];
			s2[c] = lp + v2;
			if (!(std::fabs(s1[c]) < 100.f) || !(std::fabs(s2[c]) < 100.f))
				s1[c] = s2[c] = 0.f;
			bpWas[c] = bp;
			down[c][downAt] = (mode == BAND_PASS ? bp : lp) * (driven ? driveLevel : 1.f);
		}
		downAt = (downAt + 1) % TAPS;
	}

	// back to the sample rate
	const float* taps = halfBand();
	float out[2] = {0.f, 0.f};
	for (int c = 0; c < 2; c++) {
		int at = downAt;
		for (int n = 0; n < TAPS; n++) {
			at = at == 0 ? TAPS - 1 : at - 1;
			if (taps[n] != 0.f)
				out[c] += taps[n] * down[c][at];
		}
	}
	volume += (volumeTo - volume) * (1.f - std::exp(-1.f / (0.002f * sampleRate)));
	left = ceiling(out[0] * FULL_SCALE * volume);
	right = ceiling(out[1] * FULL_SCALE * volume);
	if (!std::isfinite(left) || !std::isfinite(right))
		left = right = 0.f;
}

} // namespace draen
