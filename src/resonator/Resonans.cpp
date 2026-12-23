// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Resonans.hpp"
#include <algorithm>
#include <cmath>
#include <complex>

namespace resonans {

namespace {

const double PI = 3.14159265358979323846;
const float C4_HZ = 261.6256f;
// The slow things (pitch, filter, gains) are worked out this often, in samples.
const int UPDATE_EVERY = 8;
// A change of pitch is taken up over a few milliseconds.
const float GLIDE_SECONDS = 0.001f;
// Under this a ring is taken to have died.
const float SILENCE = 1e-6f;

float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

} // namespace

// ---------------------------------------------------------------- mappings

float pitchHz(float pitch) {
	pitch = std::min(std::max(pitch, LOW_PITCH), HIGH_PITCH);
	return C4_HZ * std::pow(2.f, pitch);
}

float decaySeconds(float decay) { return 0.05f * std::pow(600.f, clamp01(decay)); }
bool decayForever(float decay) { return decay >= 0.999f; }

float keptPerTrip(float decay, float hz) {
	if (decayForever(decay))
		return 1.f;
	// 60 dB down after decaySeconds, and the loop is gone round hz times a second.
	return std::exp(-6.907755f / (hz * decaySeconds(decay)));
}

float dampSpan(float damp) { return 64.f * std::pow(2.f, -5.f * clamp01(damp)); }
float detuneCents(float detune) { return 50.f * clamp01(detune); }

namespace {
struct Chord {
	const char* name;
	int second, third;
};
const Chord CHORDS[NUM_CHORDS] = {
	{"Unison", 0, 0},
	{"Octaves", 12, -12},
	{"Fifths", 7, 12},
	{"Fourths", 5, 10},
	{"Major", 4, 7},
	{"Minor", 3, 7},
	{"Sus 2", 2, 7},
	{"Sus 4", 5, 7},
	{"Seventh", 4, 10},
	{"Minor 7th", 3, 10},
	{"Diminished", 3, 6},
	{"Cluster", 1, 2},
};
} // namespace

const char* chordName(int chord) { return chord >= 0 && chord < NUM_CHORDS ? CHORDS[chord].name : ""; }

int chordSteps(int chord, int which) {
	if (chord < 0 || chord >= NUM_CHORDS)
		return 0;
	return which == 1 ? CHORDS[chord].second : (which == 2 ? CHORDS[chord].third : 0);
}

int rustSteps(float rust) {
	rust = clamp01(rust);
	if (rust <= 0.f)
		return 0;
	// From 64 steps in each period down to 3. Always a whole number, so that
	// the steps come round to the same places on every trip.
	return (int) std::floor(64.f * std::pow(3.f / 64.f, rust) + 0.5f);
}
float rustBits(float rust) { return 14.f - 8.f * clamp01(rust); }

float driveGain(float drive) {
	drive = clamp01(drive);
	return 1.f + 15.f * drive * drive;
}

float overdrive(float x, float drive) {
	if (drive <= 0.f)
		return x;
	// Lopsided: one side flattens sooner than the other. Both sides have a
	// slope of one at nothing and less everywhere else.
	float shaped = x >= 0.f ? std::tanh(1.25f * x) * 0.8f : std::tanh(0.8f * x) * 1.25f;
	float wet = std::min(1.f, drive * 8.f); // the first eighth of the knob fades it in
	return x + wet * (shaped - x);
}

float ceiling(float x, float knee, float top) {
	float size = std::fabs(x);
	if (size <= knee)
		return x;
	float room = top - knee;
	float limited = knee + room * std::tanh((size - knee) / room);
	return x < 0.f ? -limited : limited;
}

void panGains(float position, float& left, float& right) {
	// The same power wherever it sits, and exactly the same both sides in
	// the middle.
	position = std::min(std::max(position, -1.f), 1.f);
	left = std::sqrt(1.f - position);
	right = std::sqrt(1.f + position);
}

// ---------------------------------------------------------------- resonator

void Resonator::setSampleRate(float rate) {
	if (rate == sampleRate && !buffer.empty())
		return;
	sampleRate = rate;
	made = false;
	// Room for the lowest note, and a little over for the interpolation.
	int need = (int) std::ceil(rate / pitchHz(LOW_PITCH)) + 8;
	int size = 64;
	while (size < need)
		size *= 2;
	buffer.assign(size, 0.f);
	mask = size - 1;
	reset();
}

void Resonator::reset() {
	std::fill(buffer.begin(), buffer.end(), 0.f);
	at = 0;
	started = false;
	sleeping = true;
	untilUpdate = 0;
	untilRefresh = 0;
	silent = 0;
	lowState = 0.f;
	sum = 0.0;
	inState1 = inState2 = 0.f;
	wentIn = cameOut = 0.f;
	inA = inB = note = 0.f;
	pinned = -1.f;
	noteFor = 0;
	makeUp = 1.f;
	stepPhase = stepSum = stepValue = 0.f;
	stepCount = 0;
	open = openTarget = 1.f;
	pending = false;
	strikeAt = strikeLength = 0;
	level = 0.f;
}

void Resonator::strike(float strength, float shape) {
	pending = true;
	pendingStrength = std::max(0.f, strength);
	pendingShape = clamp01(shape);
}

void Resonator::startStrike() {
	pending = false;
	float period = std::max(2.f, periodNow);
	// A thump is a wide, rounded pulse, most of a period long; a click is a
	// tenth of one. Past the click, a period of noise is mixed in: a pluck.
	float narrow = std::min(1.f, pendingShape * 2.f);
	float width = period * 0.75f * std::pow(0.1f / 0.75f, narrow);
	pulseLength = std::max(1, (int) std::floor(width + 0.5f));
	noiseMix = std::max(0.f, pendingShape * 2.f - 1.f);
	strikeLength = noiseMix > 0.f ? std::max(pulseLength, (int) std::ceil(period)) : pulseLength;
	strikeAt = 0;
	strikeLevel = pendingStrength;
}

namespace {
// The four weights for reading the delay a part d of a sample past a whole one.
template <typename T>
void readWeights(T d, T h[4]) {
	T d1 = d + T(1), d2 = d - T(1), d3 = d - T(2);
	h[0] = -d * d2 * d3 * T(1.0 / 6.0);
	h[1] = d1 * d2 * d3 * T(0.5);
	h[2] = -d1 * d * d3 * T(0.5);
	h[3] = d1 * d * d2 * T(1.0 / 6.0);
}
} // namespace

// The delay is read between samples, through four of them.
float Resonator::read() const {
	int whole = (int) delay;
	float h[4];
	readWeights(delay - (float) whole, h);
	return buffer[(at - whole + 1) & mask] * h[0] + buffer[(at - whole) & mask] * h[1]
		+ buffer[(at - whole - 1) & mask] * h[2] + buffer[(at - whole - 2) & mask] * h[3];
}

// Adds up what is in the delay afresh. The running total is kept by adding
// what goes in and taking off what comes out; this puts right whatever that
// has let slip, most of all while the pitch was moving.
void Resonator::refresh() {
	int whole = (int) delay;
	double h[4];
	readWeights((double) delay - whole, h);
	// The newest is one behind where the next will be written.
	double total = 0.0;
	for (int back = 1; back <= whole - 1; back++)
		total += buffer[(at - back) & mask];
	// The oldest few are part-way out.
	total += buffer[(at - whole) & mask] * (1.0 - h[0]);
	total += buffer[(at - whole - 1) & mask] * (h[2] + h[3]);
	total += buffer[(at - whole - 2) & mask] * h[3];
	sum = total;
	untilRefresh = whole + 1024;
}

void Resonator::update(const Tone& tone) {
	typedef std::complex<double> Complex;

	float target = std::min(std::max(tone.pitch, LOW_PITCH), HIGH_PITCH);
	if (!started) {
		pitchNow = target;
	}
	else {
		float glide = 1.f - std::exp(-(float) UPDATE_EVERY / (sampleRate * GLIDE_SECONDS));
		pitchNow += (target - pitchNow) * glide;
		if (std::fabs(target - pitchNow) < 1e-6f)
			pitchNow = target;
	}

	periodNow = (float) (sampleRate / (C4_HZ * std::pow(2.0, (double) target)));
	openTarget = tone.hold ? 0.f : 1.f;
	float damp = clamp01(tone.damp), decay = clamp01(tone.decay);
	double hz = C4_HZ * std::pow(2.0, (double) pitchNow);
	hz = std::min(hz, 0.45 * sampleRate);
	double period = sampleRate / hz;

	if (!made || pitchNow != madePitch || damp != madeDamp || decay != madeDecay || tone.hold != madeHold) {
		made = true;
		madePitch = pitchNow;
		madeDamp = damp;
		madeDecay = decay;
		madeHold = tone.hold;
		double w = 2.0 * PI / period;

		// DAMP: a low-pass in the loop, a number of times above the pitch.
		double span = dampSpan(damp);
		double t = std::tan(0.5 * w);
		double gl = span * t;
		double lowPart = gl / (1.0 + gl);
		lowG = (float) lowPart;
		// Nothing far under the note is let in: it would not ring, only
		// crowd the drive and the ceiling.
		double gi = 0.5 * t;
		inG = (float) (gi / (1.0 + gi));

		// How much of the note is to be left after each trip round.
		double keep = tone.hold ? 1.0 : (double) keptPerTrip(decay, (float) hz);

		// Three things sit in the loop besides the delay: the low-pass, the
		// reading of the delay between samples, and the taking off of the
		// delay's average. Each holds the note up or hurries it a little,
		// and takes a little off it or adds a little. So the length of the
		// delay and the gain of the loop are found together, by asking what
		// the whole loop does to a note at exactly this pitch, dying at
		// exactly this rate, and setting the two so that such a note comes
		// round unchanged. The harmonics above it then fall in tune with it.
		double grow = -std::log(keep) / period; // per sample back, for that note
		Complex back = std::polar(std::exp(grow), -w);
		Complex low = lowPart * (1.0 + back) / (1.0 - (1.0 - 2.0 * lowPart) * back);
		double want = period * (1.0 + std::arg(low) / (2.0 * PI));
		Complex round(1.0, 0.0);
		for (int pass = 0; pass < 12; pass++) {
			want = std::min(std::max(want, 2.0), (double) (mask - 4));
			double whole = std::floor(want);
			double h[4];
			readWeights(want - whole, h);
			Complex across = std::polar(std::exp(grow * (whole - 1.0)), -w * (whole - 1.0))
				* (h[0] + back * (h[1] + back * (h[2] + back * h[3])));
			Complex average = back * (1.0 - across) / (want * (1.0 - back));
			round = low * across / (1.0 + average);
			double off = std::arg(round);
			if (std::fabs(off) < 1e-13)
				break;
			want += off / w;
		}
		madeWant = (float) std::min(std::max(want, 2.0), (double) (mask - 4));
		// A hair under, so that what cannot be worked out exactly errs
		// towards dying away, never towards growing.
		loop = (float) ((1.0 - 8e-8) / std::max(std::abs(round), 1e-9));
		// A long ring adds up more of what comes in than a short one does.
		inGain = (float) std::max(0.05, std::sqrt(std::max(0.0, 1.0 - keep * keep)));
	}

	// The delay is moved to its new length over the samples until the next
	// time; once it is as good as there, it is put there exactly.
	float gap = madeWant - delay;
	if (!started || std::fabs(gap) <= madeWant * 2e-6f) {
		delay = madeWant;
		delayStep = 0.f;
	}
	else {
		delayStep = gap / (float) UPDATE_EVERY;
	}

	driveNow = clamp01(tone.drive);
	float push = driveGain(driveNow);
	pre = push;
	post = std::pow(push, -0.4f);
	// The shape only ever takes away. What it has taken, over the last
	// couple of periods, is given back to the whole ring alike, so the ring
	// keeps its size and DECAY still means what it says; what the shape adds
	// in harmonics it adds afresh on every trip. Giving back no more than was
	// taken, it cannot make a ring grow.
	lately = (float) (0.5 / period);
	noteLately = (float) (0.25 / period);
	if (driveNow > 0.f) {
		makeUp = cameOut > 1e-14f ? std::min(3.f, std::sqrt(std::max(1.f, wentIn / cameOut))) : 1.f;
		// That is right for the ring as a whole, but the harmonics the shape
		// makes die sooner than the note, so the note itself still sinks,
		// slowly. Under HOLD, where nothing else can change it, the note is
		// kept the size it was when HOLD began: it is picked out by a narrow
		// band-pass at the pitch, and nudged by at most a hundredth a trip.
		double g = std::tan(PI / period), k = 1.0 / 8.0;
		band1 = (float) (1.0 / (1.0 + g * (g + k)));
		band2 = (float) (g * band1);
		band3 = (float) (g * band2);
		if (!tone.hold)
			pinned = -1.f;
		else if (pinned < 0.f && noteFor > (int) (12.0 * period) && note > 1e-12f)
			pinned = note;
		if (pinned > 0.f && note > 1e-14f) {
			float nudge = 0.1f * (std::sqrt(pinned / note) - 1.f);
			makeUp *= 1.f + std::min(0.01f, std::max(-0.01f, nudge));
		}
	}
	else {
		makeUp = 1.f;
		pinned = -1.f;
		noteFor = 0;
		inA = inB = note = 0.f;
	}

	// RUST, on the way out: only so many steps of each period are kept, each
	// one the average of what fell in it, and only so many bits. The steps
	// are tied to the pitch, so what they add is in tune with the note. (It
	// is not in the loop: there the steps are worn away a little on every
	// trip, so a ring could not last. Out here it sounds much the same and
	// takes nothing from the ring.)
	float rust = clamp01(tone.rust);
	int count = rustSteps(rust);
	bool stepped = count > 0 && period / count >= 2.0;
	if (stepped)
		stepRate = (float) (count / period);
	if (stepped != stepping) {
		stepping = stepped;
		stepPhase = stepSum = 0.f;
		stepCount = 0;
	}
	grid = rust > 0.f ? std::pow(2.f, rustBits(rust) - 1.f) : 0.f;

	started = true;
	untilUpdate = UPDATE_EVERY;
}

float Resonator::process(float in, const Tone& tone) {
	if (sleeping) {
		if (in == 0.f && !pending) {
			level = 0.f;
			return 0.f;
		}
		// Nothing is ringing, so there is nothing to glide from.
		sleeping = false;
		started = false;
		untilUpdate = 0;
	}
	if (untilUpdate <= 0)
		update(tone);
	untilUpdate--;
	if (pending)
		startStrike();

	float moved = delay;
	delay += delayStep;
	moved = delay - moved;
	if (--untilRefresh <= 0)
		refresh();
	float x = read();

	// DAMP
	float v = (x - lowState) * lowG;
	float y = v + lowState;
	lowState = y + v;

	if (driveNow > 0.f) {
		float shaped = overdrive(y, driveNow);
		wentIn += (y * y - wentIn) * lately;
		cameOut += (shaped * shaped - cameOut) * lately;
		float d = y - inB;
		float b = band1 * inA + band2 * d;
		float l = inB + band2 * inA + band3 * d;
		inA = 2.f * b - inA;
		inB = 2.f * l - inB;
		note += (b * b - note) * noteLately;
		if (noteFor < (1 << 30))
			noteFor++;
		y = shaped * makeUp;
	}
	y = ceiling(y, 0.8f, CEILING);

	// The exciter
	float hit = 0.f;
	if (strikeAt < strikeLength) {
		float pulse = 0.f;
		if (strikeAt < pulseLength)
			pulse = 0.5f - 0.5f * std::cos((float) (2.0 * PI) * ((float) strikeAt + 0.5f) / (float) pulseLength);
		float noise = noiseMix > 0.f ? rng.bipolar() : 0.f;
		hit = strikeLevel * (pulse * (1.f - noiseMix) + noise * noiseMix);
		strikeAt++;
	}

	// HOLD shuts the way in, over a few milliseconds.
	if (open != openTarget) {
		float step = 1.f / (0.005f * sampleRate);
		open = openTarget > open ? std::min(openTarget, open + step) : std::max(openTarget, open - step);
	}
	float feed = (in * inGain + hit) * open;
	v = (feed - inState1) * inG;
	float under = v + inState1;
	inState1 = under + v;
	feed -= under;
	v = (feed - inState2) * inG;
	under = v + inState2;
	inState2 = under + v;
	feed = (feed - under) * pre;

	// What goes round, less the average of what is in the delay: anything
	// that repeats every period has no average over one, so the note and its
	// harmonics are untouched, and anything steady is taken out.
	float write = feed + loop * y - (float) (sum / delay);
	buffer[at] = write;
	at = (at + 1) & mask;
	sum += (double) write - (double) x * (1.0 - moved);

	float size = std::fabs(y);
	level = std::max(size, level * (1.f - 8.f / sampleRate));

	// Once a whole trip round the loop has been silent, with nothing coming
	// in, the ring is over: clear it out so that silence is exactly silence.
	if (std::fabs(feed) < SILENCE * 1e-3f && size < SILENCE && strikeAt >= strikeLength) {
		if (++silent > (int) delay + 64) {
			std::fill(buffer.begin(), buffer.end(), 0.f);
			lowState = 0.f;
			sum = 0.0;
			inState1 = inState2 = 0.f;
			wentIn = cameOut = 0.f;
			inA = inB = note = 0.f;
	pinned = -1.f;
	noteFor = 0;
			makeUp = 1.f;
			stepPhase = stepSum = stepValue = 0.f;
			stepCount = 0;
			silent = 0;
			sleeping = true;
			level = 0.f;
			return 0.f;
		}
	}
	else {
		silent = 0;
	}

	float out = y * post;
	if (stepping) {
		stepSum += out;
		stepCount++;
		stepPhase += stepRate;
		if (stepPhase >= 1.f) {
			stepPhase -= 1.f;
			stepValue = stepSum / (float) stepCount;
			stepSum = 0.f;
			stepCount = 0;
		}
		out = stepValue;
	}
	if (grid > 0.f)
		out = std::floor(out * grid + 0.5f) / grid;
	return out;
}

// ---------------------------------------------------------------- bank

Bank::Bank() { seed(1u); }

void Bank::seed(uint32_t seed) {
	for (int k = 0; k < MAX_RESONATORS; k++)
		resonators[k].rng.seed((seed | 1u) * 0x1234567u * (uint32_t) (k + 1));
}

void Bank::setSampleRate(float rate) {
	sampleRate = rate;
	for (Resonator& r : resonators)
		r.setSampleRate(rate);
}

void Bank::reset() {
	for (Resonator& r : resonators)
		r.reset();
	blockLeft = blockRight = 0.f;
}

int Bank::count(const Controls& c) {
	return c.channels >= 2 ? std::min(c.channels, MAX_RESONATORS) : CHORD_RESONATORS;
}

float Bank::pitchOf(const Controls& c, int k) {
	bool chord = c.channels < 2;
	float pitch = chord ? c.pitch[0] + (float) chordSteps(c.chord, k) / 12.f : c.pitch[k];
	// The first is left where it is; after it, alternate ones go sharp and flat.
	float cents = detuneCents(c.detune);
	if (k > 0)
		pitch += (k % 2 == 1 ? cents : -cents) / 1200.f;
	return std::min(std::max(pitch, LOW_PITCH), HIGH_PITCH);
}

float Bank::positionOf(int k, int count, bool chord) {
	if (chord) {
		// The root in the middle, the others either side.
		return k == 1 ? -1.f : (k == 2 ? 1.f : 0.f);
	}
	return count > 1 ? 2.f * (float) k / (float) (count - 1) - 1.f : 0.f;
}

void Bank::strike(int k, float strength, float shape) {
	if (k >= 0 && k < MAX_RESONATORS)
		resonators[k].strike(strength, shape);
}

void Bank::process(float inLeft, float inRight, const Controls& c, float& outLeft, float& outRight) {
	int n = count(c);
	bool chord = c.channels < 2;
	float spread = clamp01(c.spread);
	float wetLeft = 0.f, wetRight = 0.f;

	for (int k = 0; k < MAX_RESONATORS; k++) {
		Resonator& r = resonators[k];
		bool used = k < n;
		if (!used && r.asleep()) {
			r.pending = false;
			continue;
		}
		Tone tone;
		tone.damp = c.damp;
		tone.drive = c.drive;
		tone.rust = c.rust;
		float in = 0.f;
		if (used) {
			place[k] = positionOf(k, n, chord) * spread;
			tone.pitch = pitchOf(c, k);
			tone.decay = c.decay;
			tone.hold = c.hold;
			// Each resonator hears more of the side it sits on.
			in = inLeft * 0.5f * (1.f - place[k]) + inRight * 0.5f * (1.f + place[k]);
		}
		else {
			// One no longer wanted rings out quickly where it was.
			tone.pitch = r.pitchNow;
			tone.decay = std::min(c.decay, 0.3f);
			r.pending = false;
		}
		float y = r.process(in, tone);
		float left, right;
		panGains(place[k], left, right);
		wetLeft += y * left;
		wetRight += y * right;
	}

	float scale = 1.f / std::sqrt((float) n);
	wetLeft *= scale;
	wetRight *= scale;

	// The lopsided drive leaves the sound off centre; take that out.
	if (blockRate != sampleRate) {
		blockRate = sampleRate;
		blockLeft = blockRight = 0.f;
	}
	float block = 1.f - std::exp(-(float) (2.0 * PI) * 8.f / sampleRate);
	blockLeft += (wetLeft - blockLeft) * block;
	blockRight += (wetRight - blockRight) * block;
	if (std::fabs(blockLeft) < 1e-20f)
		blockLeft = 0.f;
	if (std::fabs(blockRight) < 1e-20f)
		blockRight = 0.f;
	wetLeft = ceiling(wetLeft - blockLeft, 1.6f, OUT_CEILING);
	wetRight = ceiling(wetRight - blockRight, 1.6f, OUT_CEILING);

	float mix = clamp01(c.mix);
	outLeft = inLeft * (1.f - mix) + wetLeft * mix;
	outRight = inRight * (1.f - mix) + wetRight * mix;
}

} // namespace resonans
