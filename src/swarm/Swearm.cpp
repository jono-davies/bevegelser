// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Swearm.hpp"
#include <algorithm>

namespace swearm {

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

void chordOver(float volts, int scale, int root, int& third, int& fifth) {
	third = 4;
	fifth = 7;
	if (scale <= SCALE_CHROMATIC || scale >= NUM_SCALES || !std::isfinite(volts))
		return;
	const int note = (int) std::floor(volts * 12.f + 0.5f);
	// The scale's own, nearest first: a major third before a minor one, a
	// perfect fifth before any other.
	static const int thirds[] = {4, 3, 5, 2}, fifths[] = {7, 6, 8, 5, 9};
	for (int t : thirds) {
		if (inScale(note + t, scale, root)) {
			third = t;
			break;
		}
	}
	for (int f : fifths) {
		if (inScale(note + f, scale, root)) {
			fifth = f;
			break;
		}
	}
}

// ---------------------------------------------------------------- laws

static const float PAIR_AT[3] = {0.2f, 0.55f, 1.f}; // of the outer detune, for the inner, middle and outer pairs
static const float LOWER_FURTHER = 1.06f;           // the lower of a pair is this much further out
static const float PAN_AT[3] = {0.35f, 0.7f, 1.f};

float outerCents(float spread) {
	const float d = clamp01(finite(spread, 0.f) * 2.f);
	return 100.f * (0.25f * d + 0.75f * d * d * d * d);
}

// The detune alone, in semitones.
static float detuneSemis(int saw, float spread) {
	const int rank = rankOf(saw);
	if (rank == 0)
		return 0.f;
	const float cents = outerCents(spread) * PAIR_AT[rank - 1];
	return saw < MIDDLE ? -cents * LOWER_FURTHER / 100.f : cents / 100.f;
}

// The note of the chord a saw goes to, in semitones.
static float chordSemis(int saw, int third, int fifth) {
	switch (saw) {
		case 0: return -12.f;
		case 1: return (float) fifth - 12.f;
		case 2: return (float) third - 12.f;
		case 4: return (float) third;
		case 5: return (float) fifth;
		case 6: return 12.f;
		default: return 0.f;
	}
}

// How far a pair has gone to its note: the outer pair first, the inner last.
static float chordAmount(int rank, float spread) {
	if (rank == 0)
		return 0.f;
	const float c = clamp01((finite(spread, 0.f) - 0.5f) * 2.f);
	return smooth(clamp01(c * 3.f - (float) (3 - rank)));
}

float sawSemis(int saw, float spread, int third, int fifth, float& chord) {
	saw = saw < 0 ? 0 : (saw >= SAWS ? SAWS - 1 : saw);
	chord = chordAmount(rankOf(saw), spread);
	return (1.f - chord) * detuneSemis(saw, spread) + chord * chordSemis(saw, third, fifth);
}

int inTimeBeats(int inTime) {
	static const int beats[NUM_IN_TIME] = {0, 1, 2, 4, 8, 16};
	return inTime >= 0 && inTime < NUM_IN_TIME ? beats[inTime] : 0;
}

const char* inTimeName(int inTime) {
	static const char* const names[NUM_IN_TIME] = {"FREE", "1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS"};
	return inTime >= 0 && inTime < NUM_IN_TIME ? names[inTime] : "";
}

float cutoffHz(float knob) { return 20.f * std::pow(1000.f, clamp01(finite(knob, 1.f))); }
float cutoffOctaves(float knob) { return std::log2(cutoffHz(knob) / FREQ_C4); }
float attackSeconds(float knob) { return 0.001f * std::pow(5000.f, clamp01(finite(knob, 0.f))); }
float decaySeconds(float knob) { return 0.005f * std::pow(2000.f, clamp01(finite(knob, 0.f))); }
float bloomSeconds(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return knob <= 0.f ? 0.f : 0.01f * std::pow(800.f, knob);
}
float driveGain(float knob) { return std::pow(10.f, 1.5f * clamp01(finite(knob, 0.f))); }
float gritBlep(float knob) { return clamp01(1.f - 2.f * clamp01(finite(knob, 0.f))); }
float gritHold(float knob) {
	knob = clamp01(finite(knob, 0.f));
	return knob <= 0.5f ? 1.f : std::pow(12.f, (knob - 0.5f) * 2.f);
}

// ---------------------------------------------------------------- what the voices share

const float LFO_FREE_HZ[NUM_LFOS][3] = {{0.05f, 0.21f, 1.3f}, {0.08f, 0.37f, 2.1f}, {0.03f, 0.13f, 0.9f}};
const float LFO_SYNC_CYCLES[NUM_LFOS][3] = {{1.f / 16.f, 1.f / 4.f, 1.f}, {1.f / 8.f, 1.f / 2.f, 2.f}, {1.f / 32.f, 1.f / 8.f, 1.f / 2.f}};

static inline uint32_t scramble(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

void Common::reset() {
	const uint32_t kept = pattern;
	*this = Common();
	pattern = kept;
}

float Common::place(int saw, int step) const {
	if (saw == MIDDLE)
		return 0.f; // the middle saw stays where the note is
	step = ((step % WANDER_STEPS) + WANDER_STEPS) % WANDER_STEPS;
	const uint32_t h = scramble(pattern ^ scramble((uint32_t) (saw * WANDER_STEPS + step) + 0x9e3779b9U));
	return (h >> 8) * (2.f / 16777216.f) - 1.f;
}

float Common::lfoRate(int i, int speed, bool sync) const {
	speed = speed < 0 ? 0 : (speed > 2 ? 2 : speed);
	if (sync && locked)
		return (float) (LFO_SYNC_CYCLES[i][speed] * rate);
	return LFO_FREE_HZ[i][speed];
}

void Common::process(float dt, bool clockConnected, float clockVolts, const int speed[NUM_LFOS], bool sync) {
	// The clock. Its period is the time between the last two pulses; the
	// count of beats is steered a little at each pulse so that it stays in
	// step with them for as long as they come.
	if (clockConnected) {
		bool edge = false;
		if (!clockHigh && clockVolts >= 1.f) {
			clockHigh = true;
			edge = true;
		}
		else if (clockHigh && !(clockVolts > 0.5f))
			clockHigh = false;
		since += dt;
		if (edge) {
			if (haveLast && since > 0.0005 && since < 20.0) {
				if (period > 0.0) {
					const double late = beat - std::floor(beat + 0.5); // how far past a whole beat the count is
					rate = std::max(0.5, std::min(1.5, 1.0 - late)) / since;
				}
				else {
					beat = 0.0;
					freeStep = 0.0;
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
		clockHigh = haveLast = false;
		period = since = 0.0;
	}
	locked = period > 0.0;
	beatStep = locked ? rate * dt : 0.0;
	beat += beatStep;

	// The LFOs.
	for (int i = 0; i < NUM_LFOS; i++) {
		if (speed[i] < 0) {
			lfoPhase[i] = 0.0;
			lfo[i] = 0.f;
			continue;
		}
		const int sp = speed[i] > 2 ? 2 : speed[i];
		if (sync && locked) {
			const double at = beat * LFO_SYNC_CYCLES[i][sp];
			lfoPhase[i] = at - std::floor(at);
		}
		else {
			lfoPhase[i] += (double) LFO_FREE_HZ[i][sp] * dt;
			lfoPhase[i] -= std::floor(lfoPhase[i]);
		}
		const float p = (float) lfoPhase[i];
		lfo[i] = i == 1 ? (p < 0.5f ? 2.f * p : 2.f - 2.f * p) : 0.5f - 0.5f * (float) std::cos(2.0 * PI * p);
	}

	// The wander: a step is a beat, or half a second with no clock.
	if (!locked)
		freeStep += 2.0 * dt;
	const double at = locked ? beat : freeStep;
	const double whole = std::floor(at);
	const int step = (int) std::fmod(whole, (double) WANDER_STEPS);
	const float u = (float) (at - whole);
	const float bell = 2.f * u * (1.f - u);
	for (int i = 0; i < SAWS; i++)
		push[i] = (place(i, step + 1) - place(i, step)) * bell;
}

// ---------------------------------------------------------------- the drive's filters

// A half-band low-pass of 31 taps (every other one is nothing, but for the
// middle), for going to twice the sample rate and back.
static const float* halfBand() {
	static float taps[DRIVE_TAPS];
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
		const int middle = DRIVE_TAPS / 2;
		const double beta = 8.0;
		double odd = 0.0;
		for (int n = 0; n < DRIVE_TAPS; n++) {
			const int m = n - middle;
			if (m == 0 || m % 2 == 0) {
				taps[n] = 0.f;
				continue;
			}
			const double window = bessel(beta * std::sqrt(1.0 - (double) m * m / ((middle + 1.0) * (middle + 1.0)))) / bessel(beta);
			const double v = std::sin(PI * m / 2.0) / (PI * m) * window;
			taps[n] = (float) v;
			odd += v;
		}
		for (int n = 0; n < DRIVE_TAPS; n++)
			taps[n] = (float) (taps[n] * 0.5 / odd);
		taps[middle] = 0.5f;
		made = true;
	}
	return taps;
}

// ---------------------------------------------------------------- a voice

void Voice::reset() {
	*this = Voice();
}

void Voice::gatherNow() {
	for (int i = 0; i < SAWS; i++) {
		oldPhase[i] = phase[i];
		oldInc[i] = inc[i];
		oldLock[i] = lockCycles[i];
		oldL[i] = gainL[i];
		oldR[i] = gainR[i];
		phase[i] = 0.0;
	}
	oldNorm = norm;
	oldSubPhase = subPhase;
	subPhase = 0.0;
	oldFade = started && env > 1e-4f ? 1.f : 0.f; // from silence there is nothing to fade from
	holdPhase = 1.f;
}

// Everything after the saws, emptied: so that a note from silence begins from nothing.
void Voice::quiet() {
	for (int c = 0; c < 2; c++) {
		hp[c] = held[c] = dc[c] = 0.f;
		for (float& x : s[c]) x = 0.f;
		for (float& x : up[c]) x = 0.f;
		for (float& x : down[c]) x = 0.f;
		for (float& x : dry[c]) x = 0.f;
	}
	holdPhase = 1.f;
}

void Voice::refresh(const VoiceInput& in, const Common& common, float sampleRate, bool exact) {
	const float dt = 1.f / sampleRate;

	// BLOOM: SPREAD opens from nothing after a gate that gathered them.
	float open = 1.f;
	if (in.gather && in.gateConnected) {
		const float seconds = bloomSeconds(in.bloom);
		if (seconds <= 0.f)
			bloomAt = 1.f;
		else if (!exact)
			bloomAt = std::min(1.f, bloomAt + BLOCK * dt / seconds);
		open = smooth(bloomAt);
	}
	else {
		bloomAt = 1.f;
	}
	const float spread = clamp01(finite(in.spread, 0.f)) * open;
	const float pitch = std::max(-8.f, std::min(8.f, finite(in.pitch, 0.f)));
	const double note = (double) FREQ_C4 * std::pow(2.0, (double) pitch);
	const int beats = inTimeBeats(in.inTime);
	const bool timed = beats > 0 && common.locked && common.period > 0.0;
	const double grid = timed ? 1.0 / (beats * common.period) : 0.0; // Hz: one cycle in that many beats
	const float wander = clamp01(finite(in.wander, 0.f)) * (std::pow(2.f, WANDER_CENTS / 1200.f) - 1.f);

	// where each saw is
	double lowest = note;
	for (int i = 0; i < SAWS; i++) {
		const int rank = rankOf(i);
		float chord = 0.f;
		float at = sawSemis(i, spread, in.third, in.fifth, chord);
		float cycles = 0.f;
		if (timed && rank > 0 && spread > 0.f) {
			// IN TIME: its distance from the middle saw is a whole number of
			// cycles in the time, the nearest to where SPREAD has it, and
			// never fewer than its place among the pairs.
			const double hz = note * (std::pow(2.0, (double) detuneSemis(i, spread) / 12.0) - 1.0);
			const double whole = std::max((double) rank, std::floor(std::fabs(hz) / grid + 0.5));
			cycles = (float) ((hz < 0.0 ? -whole : whole) / beats) * (1.f - chord);
			at = chord * chordSemis(i, in.third, in.fifth);
		}
		const double hz = note * std::pow(2.0, (double) at / 12.0) * (1.0 + (double) (wander * common.push[i]));
		inc[i] = std::max(0.0, std::min(0.45, hz * dt));
		lockCycles[i] = cycles;
		const double sounding = std::max(1.0, hz + (double) cycles * common.rate);
		semis[i] = (float) (12.0 * std::log2(sounding / note));
		lowest = std::min(lowest, sounding);
	}

	// how loud each is, and where: the pairs to either side, the outer ones furthest
	const float mix = clamp01(finite(in.mix, 0.5f)), width = clamp01(finite(in.width, 0.f));
	const float middle = std::min(1.f, 2.f * (1.f - mix)), round = std::min(1.f, 2.f * mix);
	float sum = 0.f, squares = 0.f, re = 0.f, im = 0.f;
	for (int i = 0; i < SAWS; i++) {
		const int rank = rankOf(i);
		const float gain = rank == 0 ? middle : round;
		float pan = 0.f;
		if (rank > 0)
			pan = ((i < MIDDLE) == (rank % 2 == 1) ? -1.f : 1.f) * width * PAN_AT[rank - 1];
		gainL[i] = gain * std::sqrt(1.f - pan);
		gainR[i] = gain * std::sqrt(1.f + pan);
		level[i] = gain;
		sum += gain;
		squares += gain * gain;
		re += gain * (float) std::cos(2.0 * PI * phase[i]);
		im += gain * (float) std::sin(2.0 * PI * phase[i]);
	}
	// Saws in line add to far more than saws that are not, so the level comes
	// down as they come into line: at most about 1.6 times one saw.
	coherence = sum > 0.f ? std::sqrt(re * re + im * im) / sum : 0.f;
	const float most = squares > 0.f ? sum / std::sqrt(squares) : 1.f; // 1 for one saw, 2.65 for seven alike
	const float target = squares > 0.f ? 1.f / (std::sqrt(squares) * (1.f + 0.65f * coherence * (most - 1.f) / 1.6458f)) : 0.f;
	if (exact) {
		norm = target;
		normStep = 0.f;
	}
	else {
		normStep = (target - norm) / BLOCK;
	}

	// GRIT, the sub and the high-pass under the lowest saw
	const float grit = clamp01(finite(in.grit, 0.f));
	blep = gritBlep(grit);
	holdStep = 1.f / gritHold(grit);
	subInc = std::min(0.45, 0.5 * note * dt);
	subStep = (0.9f * clamp01(finite(in.sub, 0.f)) - subGain) / BLOCK;
	hpA = 1.f - std::exp(-2.f * (float) PI * (float) std::max(5.0, 0.2 * lowest) * dt);

	// DRIVE
	const float drive = clamp01(finite(in.drive, 0.f));
	driveAmount = std::min(1.f, drive / 0.02f);
	driveGainNow = driveGain(drive);
	driveBias = 0.15f * drive;
	driveLevel = 0.5f / soft(0.5f * driveGainNow);
	dcA = 1.f - std::exp(-2.f * (float) PI * 10.f * dt);

	// the filter, which the envelope opens
	const float octaves = finite(in.cutoff, 6.f) + ENV_OCTAVES * clamp01(finite(in.env, 0.f)) * envelope();
	const float hz = std::max(20.f, std::min(std::min(20000.f, 0.45f * sampleRate), FREQ_C4 * std::pow(2.f, std::max(-6.f, std::min(8.f, octaves)))));
	const float gTo = std::tan((float) PI * hz * dt), kTo = 3.88f * clamp01(finite(in.resonance, 0.f));
	if (exact && !started) {
		g = gTo;
		k = kTo;
		subGain += subStep * BLOCK;
		gStep = kStep = subStep = 0.f;
	}
	else {
		gStep = (gTo - g) / BLOCK;
		kStep = (kTo - k) / BLOCK;
	}

	// the envelope's rates: the attack reaches the top in its time, the others fall 60 dB in theirs
	aCoef = 1.f - std::exp(-1.609f / (attackSeconds(in.attack) * sampleRate));
	dCoef = 1.f - std::exp(-6.908f / (decaySeconds(in.decay) * sampleRate));
	rCoef = 1.f - std::exp(-6.908f / (decaySeconds(in.release) * sampleRate));
	openCoef = 1.f - std::exp(-1.f / (0.002f * sampleRate));
	sustain = clamp01(finite(in.sustain, 1.f));
}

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

void Voice::process(const VoiceInput& in, const Common& common, float sampleRate, float& left, float& right) {
	// the gate
	const bool gate = in.gateConnected && in.gate;
	bool exact = !started;
	if (gate && !gateWas) {
		stage = 1;
		if (in.gather) {
			gatherNow();
			oldFadeStep = 1.f / std::max(1.f, GATHER_SECONDS * sampleRate);
			bloomAt = bloomSeconds(in.bloom) > 0.f ? 0.f : 1.f;
			exact = true;
		}
	}
	else if (!gate && gateWas) {
		stage = 0;
	}
	gateWas = gate;
	if (exact || blockAt == 0) {
		refresh(in, common, sampleRate, exact);
		blockAt = 0;
	}
	blockAt = (blockAt + 1) % BLOCK;
	started = true;

	// the envelope
	if (!in.gateConnected) {
		env += (1.f - env) * openCoef;
	}
	else if (stage == 1) {
		env += (1.25f - env) * aCoef;
		if (env >= 1.f) {
			env = 1.f;
			stage = 2;
		}
	}
	else if (stage == 2) {
		env += (sustain - env) * dCoef;
	}
	else {
		env -= env * rCoef;
		if (env < 1e-5f)
			env = 0.f;
	}

	// the saws
	const double beatStep = common.beatStep;
	float l = 0.f, r = 0.f;
	for (int i = 0; i < SAWS; i++) {
		double d = inc[i] + (double) lockCycles[i] * beatStep;
		d = d < 0.0 ? 0.0 : (d > 0.45 ? 0.45 : d);
		double p = phase[i] + d;
		if (p >= 1.0)
			p -= 1.0;
		phase[i] = p;
		float saw = (float) (p + p - 1.0);
		if (blep > 0.f)
			saw -= blep * corner(p, d);
		l += saw * gainL[i];
		r += saw * gainR[i];
	}
	l *= norm;
	r *= norm;
	norm += normStep;
	subPhase += subInc;
	if (subPhase >= 1.0)
		subPhase -= 1.0;
	float sub = (float) std::sin(2.0 * PI * subPhase);
	if (oldFade > 0.f) {
		// the swarm as it was before the gate gathered it, on its way out
		float ol = 0.f, orr = 0.f;
		for (int i = 0; i < SAWS; i++) {
			double d = oldInc[i] + (double) oldLock[i] * beatStep;
			d = d < 0.0 ? 0.0 : (d > 0.45 ? 0.45 : d);
			double p = oldPhase[i] + d;
			if (p >= 1.0)
				p -= 1.0;
			oldPhase[i] = p;
			float saw = (float) (p + p - 1.0);
			if (blep > 0.f)
				saw -= blep * corner(p, d);
			ol += saw * oldL[i];
			orr += saw * oldR[i];
		}
		oldSubPhase += subInc;
		if (oldSubPhase >= 1.0)
			oldSubPhase -= 1.0;
		const float f = smooth(oldFade);
		l += (ol * oldNorm - l) * f;
		r += (orr * oldNorm - r) * f;
		sub += ((float) std::sin(2.0 * PI * oldSubPhase) - sub) * f;
		oldFade -= oldFadeStep;
	}

	// silent and let go: the saws run on, and nothing else is worked out
	if (in.gateConnected && stage == 0 && env <= 0.f) {
		g += gStep;
		k += kStep;
		subGain += subStep;
		if (!idle)
			quiet();
		idle = true;
		left = right = 0.f;
		return;
	}
	idle = false;

	float side[2] = {l, r};
	const float* taps = halfBand();
	// the high-pass under the lowest saw
	for (int c = 0; c < 2; c++) {
		hp[c] += hpA * (side[c] - hp[c]);
		side[c] -= hp[c];
	}
	// GRIT's second half: held, as an old machine would hold it
	holdPhase += holdStep;
	if (holdPhase >= 1.f) {
		holdPhase -= 1.f;
		held[0] = side[0];
		held[1] = side[1];
	}
	else {
		side[0] = held[0];
		side[1] = held[1];
	}
	// DRIVE, at twice the sample rate; with none, the same wait and nothing else
	const int half = DRIVE_TAPS / 2 + 1; // 16
	upAt = (upAt + half - 1) % half;
	downAt = (downAt + DRIVE_TAPS - 2) % DRIVE_TAPS;
	const float rest = soft(driveBias);
	for (int c = 0; c < 2; c++) {
		const float waited = dry[c][dryAt];
		dry[c][dryAt] = side[c];
		if (driveAmount <= 0.f) {
			up[c][upAt] = side[c];
			down[c][downAt] = down[c][(downAt + 1) % DRIVE_TAPS] = 0.f;
			side[c] = waited;
			continue;
		}
		up[c][upAt] = side[c];
		// two samples for one: the even taps, then the middle one
		float first = 0.f;
		for (int j = 0; j < half; j++)
			first += taps[2 * j] * up[c][(upAt + j) % half];
		first *= 2.f;
		const float second = up[c][(upAt + (DRIVE_TAPS / 2) / 2) % half];
		const float a = (soft(driveGainNow * first + driveBias) - rest) * driveLevel;
		const float b = (soft(driveGainNow * second + driveBias) - rest) * driveLevel;
		// `first` is the earlier of the two
		down[c][(downAt + 1) % DRIVE_TAPS] = a;
		float out = 0.5f * down[c][(downAt + 1 + DRIVE_TAPS / 2) % DRIVE_TAPS];
		for (int j = 0; j < DRIVE_TAPS; j += 2)
			out += taps[j] * down[c][(downAt + 1 + j) % DRIVE_TAPS];
		down[c][downAt] = b;
		dc[c] += dcA * (out - dc[c]);
		side[c] = waited + (out - dc[c] - waited) * driveAmount;
	}
	dryAt = (dryAt + 1) % DRIVE_DELAY;

	// the filter: four stages and the way back round them
	const float G = g / (1.f + g), G2 = G * G;
	for (int c = 0; c < 2; c++) {
		float* st = s[c];
		const float state = (1.f - G) * (G2 * G * st[0] + G2 * st[1] + G * st[2] + st[3]);
		float u = (side[c] * (1.f + 0.3f * k) - k * state) / (1.f + k * G2 * G2);
		u = 3.f * soft(u / 3.f);
		for (int j = 0; j < 4; j++) {
			const float v = (u - st[j]) * G;
			u = v + st[j];
			st[j] = u + v;
		}
		side[c] = u;
	}
	g += gStep;
	k += kStep;

	// the sub, under it all; then the envelope
	const float under = sub * subGain;
	subGain += subStep;
	const float loud = FULL_SCALE * (env > 1.f ? 1.f : env);
	left = (side[0] + under) * loud;
	right = (side[1] + under) * loud;
	if (!std::isfinite(left) || !std::isfinite(right)) {
		quiet();
		left = right = 0.f;
	}
	left = left > CEILING ? CEILING : (left < -CEILING ? -CEILING : left);
	right = right > CEILING ? CEILING : (right < -CEILING ? -CEILING : right);
}

} // namespace swearm
