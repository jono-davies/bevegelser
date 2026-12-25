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
// A softer strike is a duller one: its pulse is wider by this much at the
// softest (1.5 is two and a half times), and what is dulled of a pluck's
// noise is dulled above this harmonic. Neither is tuned by ear.
const float SOFTER_WIDER = 1.5f;
const float SOFTER_HARMONIC = 6.f;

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

float overtoneLean(float over) {
	over = clamp01(over);
	return over * over * over * over;
}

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

float bowLevel(float bow, float drive) {
	// Driven, the string is bowed harder, so that the drive has something to
	// bite on.
	return std::min(1.f, 0.5f * clamp01(bow) * std::pow(driveGain(drive), 0.75f));
}

float placeShare(float place) { return 0.0625f * std::pow(8.f, clamp01(place)); }
float placeDepth(float place) { return std::min(1.f, 8.f * clamp01(place)); }
float dampedDecay() { return std::log(DAMPED_SECONDS / 0.05f) / std::log(600.f); }

float buzzHeight(float buzz) { return 1.2f * std::pow(0.01f / 1.2f, clamp01(buzz)); }
float rattleHeight(float rattle) { return 0.8f * std::pow(0.02f / 0.8f, clamp01(rattle)); }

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
	// Room for the lowest note and the reading beyond it that DAMP's other
	// way takes, and a little over for the interpolation.
	int need = (int) std::ceil(rate / pitchHz(LOW_PITCH) * (1.0 + 0.5 / OVERTONE)) + 8;
	int size = 64;
	while (size < need)
		size *= 2;
	buffer.assign(size, 0.f);
	mask = size - 1;
	// A strike is never longer than a period of the lowest note.
	struck.assign((int) std::ceil(rate / pitchHz(LOW_PITCH)) + 8, 0.f);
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
	bowAim = bowNow = 0.f;
	bowPhase = 0.0;
	bowTrim = 1.f;
	bowing = false;
	keptIn = keptOut = sized = 0.f;
	meanIn = meanOut = 0.f;
	touching = false;
	last = 0.f;
	flying = false;
	knockLeft = 0;
	before1 = before2 = 0.f;
	stepPhase = stepSum = stepValue = 0.f;
	stepCount = 0;
	open = openTarget = 1.f;
	pending = false;
	strikeAt = strikeLength = strikeEnd = 0;
	level = 0.f;
}

void Resonator::strike(float strength, float shape, float place) {
	pending = true;
	pendingStrength = std::max(0.f, strength);
	pendingShape = clamp01(shape);
	pendingPlace = clamp01(place);
}

// How much of a rounded pulse is at the note itself, for a pulse this share
// of a period wide and of a given area: all of it when it is narrow, less as
// it widens.
static float atTheNote(float share) {
	float under = 1.f - share * share;
	if (std::fabs(under) < 1e-3f)
		return 0.5f;
	float turn = (float) PI * share;
	return (turn < 1e-4f ? 1.f : std::sin(turn) / turn) / under;
}
void Resonator::startStrike() {
	pending = false;
	float period = std::max(2.f, periodNow);
	// A thump is a wide, rounded pulse, most of a period long; a click is a
	// tenth of one. Past the click, a period of noise is mixed in: a pluck.
	float narrow = std::min(1.f, pendingShape * 2.f);
	float thump = period * 0.75f;
	float width = thump * std::pow(0.1f / 0.75f, narrow);
	int hardLength = std::max(1, (int) std::floor(width + 0.5f));
	// A softer strike is a duller one as well as a quieter one, as a hammer
	// that meets the string slowly stays on it longer: the pulse is wider,
	// up to two and a half times, though never wider than a thump. Its
	// height is then such that the note itself is as loud as the strength
	// says, and it is what lies above the note that falls away. A full
	// strike is what it always was.
	float soft = 1.f - std::min(1.f, pendingStrength);
	pulseLength = std::max(hardLength, (int) std::floor(std::min(thump, width * (1.f + SOFTER_WIDER * soft)) + 0.5f));
	strikeLevel = pendingStrength;
	if (pulseLength != hardLength)
		strikeLevel *= ((float) hardLength * atTheNote((float) hardLength / period)) / ((float) pulseLength * atTheNote((float) pulseLength / period));
	noiseMix = std::max(0.f, pendingShape * 2.f - 1.f);
	// And a pluck's noise loses its top the same way, above the sixth harmonic.
	noiseLevel = pendingStrength;
	noiseSoft = soft;
	noiseEase = 1.f - std::exp(-(float) (2.0 * PI) * SOFTER_HARMONIC / period);
	noiseKept = 0.f;
	strikeLength = noiseMix > 0.f ? std::max(pulseLength, (int) std::ceil(period)) : pulseLength;
	strikeLength = std::min(strikeLength, (int) struck.size());
	strikeAt = 0;
	// PLACE. Struck a share of the way along, the string gets the strike and
	// then, once it has been to the near end and back, the same upside down:
	// so every harmonic that has a still point at that place is missing, the
	// fourth and eighth for a quarter of the way along, all the even ones in
	// the middle. From the middle to a sixth of the way the note itself is
	// kept as loud as it was; nearer the end than that it thins, as it does.
	placeMix = placeDepth(pendingPlace);
	strikeEnd = strikeLength;
	if (placeMix > 0.f) {
		placeDelay = std::max(1.f, placeShare(pendingPlace) * period);
		double turn = 2.0 * PI * placeDelay / period;
		double atNote = std::sqrt(1.0 + placeMix * placeMix - 2.0 * placeMix * std::cos(turn));
		placeScale = (float) (1.0 / std::max(1.0, atNote));
		strikeEnd = strikeLength + (int) std::ceil(placeDelay) + 1;
	}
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
float Resonator::read(float length) const {
	int whole = (int) length;
	float h[4];
	readWeights(length - (float) whole, h);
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
	float damp = clamp01(tone.damp), decay = clamp01(tone.decay), over = clamp01(tone.over);
	double hz = C4_HZ * std::pow(2.0, (double) pitchNow);
	hz = std::min(hz, 0.45 * sampleRate);
	double period = sampleRate / hz;

	if (!made || pitchNow != madePitch || damp != madeDamp || decay != madeDecay || over != madeOver || tone.hold != madeHold) {
		made = true;
		madePitch = pitchNow;
		madeDamp = damp;
		madeDecay = decay;
		madeOver = over;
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

		// DAMP's other way. The delay is read twice more, an eighth of a
		// period either side of the first reading, and those are taken off
		// it. Being even either side, that holds nothing up and hurries
		// nothing, so every harmonic stays in tune; but it takes most from
		// the note and least from its fourth harmonic.
		double leaning = overtoneLean(over);
		double gap = period / (2.0 * OVERTONE);
		if (gap < 1.0 || period - gap < 4.0)
			leaning = 0.0;
		double least = leaning > 0.0 ? 2.0 + gap : 2.0;
		double most = leaning > 0.0 ? (double) (mask - 5) - gap : (double) (mask - 4);

		// How much is to be left after each trip round, of what lasts longest.
		double keep = tone.hold ? 1.0 : (double) keptPerTrip(decay, (float) hz);
		keptNow = (float) keep;

		// Several things sit in the loop besides the delay: the low-pass, the
		// reading of the delay between samples, the taking off of the delay's
		// average, and DAMP's other way. Each holds the note up or hurries it
		// a little, and takes a little off it or adds a little. So the length
		// of the delay and the gain of the loop are found together, by asking
		// what the whole loop does to a note at exactly this pitch, dying at
		// exactly this rate, and setting the two so that such a note comes
		// round unchanged. The harmonics above it then fall in tune with it.
		double grow = -std::log(keep) / period; // per sample back, for that note
		// What the loop does to harmonic n of such a note, with the delay at
		// a given length.
		auto roundAt = [&](int n, double length) -> Complex {
			double wn = w * n;
			Complex back = std::polar(std::exp(grow), -wn);
			Complex low = lowPart * (1.0 + back) / (1.0 - (1.0 - 2.0 * lowPart) * back);
			auto across = [&](double d) -> Complex {
				double whole = std::floor(d);
				double h[4];
				readWeights(d - whole, h);
				return std::polar(std::exp(grow * (whole - 1.0)), -wn * (whole - 1.0)) * (h[0] + back * (h[1] + back * (h[2] + back * h[3])));
			};
			Complex centre = across(length);
			Complex average = back * (1.0 - centre) / (length * (1.0 - back));
			Complex through = centre;
			if (leaning > 0.0)
				through -= 0.5 * leaning * (across(length - gap) + across(length + gap));
			return low * through / (1.0 + average);
		};
		Complex back = std::polar(std::exp(grow), -w);
		Complex low = lowPart * (1.0 + back) / (1.0 - (1.0 - 2.0 * lowPart) * back);
		double want = period * (1.0 + std::arg(low) / (2.0 * PI));
		const double first = std::min(std::max(want, least), most);
		Complex round(1.0, 0.0);
		for (int pass = 0; pass < 12; pass++) {
			want = std::min(std::max(want, least), most);
			round = roundAt(1, want);
			double off = std::arg(round);
			if (std::fabs(off) < 1e-13)
				break;
			want += off / w;
		}
		want = std::min(std::max(want, least), most);
		// A ring that is all but gone after one trip round (a low note with
		// DECAY short) is hardly a note dying at a rate, and for it that
		// search can run off to a length that is nothing like the period.
		// Then the period itself is used, less what the low-pass holds up,
		// and the loop keeps only what DECAY says: such a ring is over
		// before its pitch could be heard to be a hair out.
		bool lost = std::fabs(want - first) > 0.25 * period;
		double size = std::abs(round);
		if (leaning > 0.0 && !lost) {
			// The loop no longer loses least at the note itself. Find the
			// harmonic it does lose least at, put that one exactly in tune,
			// and set the gain by it: DECAY is then how long the last of the
			// ring lasts, and nothing can grow. (It is never one above the
			// fourth: the lean takes the same from those as from the ones as
			// far below it, and everything else in the loop takes more.)
			int last = OVERTONE, best = 1;
			for (int n = 2; n <= last && w * n < 0.9 * PI; n++) {
				double here = std::abs(roundAt(n, want));
				if (here > size) {
					size = here;
					best = n;
				}
			}
			if (best > 1) {
				for (int pass = 0; pass < 8; pass++) {
					double off = std::arg(roundAt(best, want));
					if (std::fabs(off) < 1e-13)
						break;
					want = std::min(std::max(want + off / (w * best), least), most);
				}
			}
			size = 0.0;
			for (int n = 1; n <= last && w * n < 0.9 * PI; n++)
				size = std::max(size, std::abs(roundAt(n, want)));
			lost = std::fabs(want - first) > 0.25 * period;
		}
		if (lost) {
			want = first;
			// (DAMP's other way can as much as double what goes round.)
			size = (1.0 + leaning) / std::max(keep, 1e-6);
		}
		madeWant = (float) want;
		lean = (float) leaning;
		leanGap = (float) gap;
		// A hair under, so that what cannot be worked out exactly errs
		// towards dying away, never towards growing.
		loop = (float) ((1.0 - 8e-8) / std::max(size, 1e-9));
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

	perSample = (float) (1.0 / period);
	perTrip = 1.0 / period;
	turn = (float) (2.0 * PI / period);

	// PREPARE. A bridge the string buzzes against. While the string is past
	// it, what is past it chatters: the harder the string met the bridge, the
	// faster. Each touch comes at the same place in every period, so what the
	// chatter adds is in tune with the note, and it moves down as the ring
	// dies away, until the string no longer reaches the bridge.
	float buzz = clamp01(tone.buzz), loose = clamp01(tone.rattle);
	bridge = buzz > 0.f ? buzzHeight(buzz) : 0.f;
	chatterMost = (float) (0.4 * period);
	if (bridge <= 0.f) {
		touching = false;
		last = 0.f;
	}
	// And something loose lying on the string. It stays there until the
	// string drops away under it faster than it can fall, which a string
	// swinging more than a certain height does; then it is thrown, and knocks
	// the string where it lands. How fast it falls is set by the pitch, so
	// the same swing throws it off a low string and a high one.
	if (loose > 0.f) {
		float lift = rattleHeight(loose);
		fall = lift * turn * turn;
		closing = 2.f * lift * turn;
		knock = 0.35f + 0.45f * loose;
		knockLength = std::max(2, (int) (period / 16.0));
	}
	else {
		fall = 0.f;
		flying = false;
		knockLeft = 0;
		before1 = before2 = 0.f;
	}

	// DRIVE's shape, the bridge and the knocks only ever take away, and much
	// of what they leave is harmonics that DAMP will take on the next trip.
	// So the ring is measured going in and coming out, each as DAMP will
	// leave it, and what has been lost over the last couple of periods is
	// given back to the whole ring alike. The ring then keeps its size and
	// DECAY still means what it says, and what the shape adds in harmonics it
	// adds afresh on every trip. Giving back no more than was taken, it
	// cannot make a ring grow.
	lately = (float) (0.5 / period);
	noteLately = (float) (0.25 / period);
	shaping = driveNow > 0.f || bridge > 0.f || fall > 0.f;
	if (shaping) {
		float in = wentIn - meanIn * meanIn, out = cameOut - meanOut * meanOut;
		makeUp = out > 1e-14f ? std::min(3.f, std::sqrt(std::max(1.f, in / out))) : 1.f;
		// That is right for the ring as a whole, but the harmonics so made
		// die sooner than the note, so the note itself still sinks, slowly.
		// Under HOLD, where nothing else can change it, the note is kept the
		// size it was when HOLD began: it is picked out by a narrow band-pass
		// at the pitch, and nudged by at most a hundredth a trip.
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
		keptIn = keptOut = meanIn = meanOut = 0.f;
	}

	// BOW. The exciter's pulse, once in every period: each one lands on the
	// last, a trip round later, so they add up to a steady note at exactly
	// the pitch. How big the pulses are is worked out from how big the ring
	// is and how big it is wanted: enough to make up what dies away on each
	// trip, and a share of what is still missing. HOLD shuts the bow out with
	// everything else.
	float bow = clamp01(tone.bow);
	if (bow > 0.f && !tone.hold) {
		float shape = clamp01(tone.shape);
		float narrow = std::min(1.f, shape * 2.f);
		float width = 0.75f * std::pow(0.1f / 0.75f, narrow);
		bowWidth = std::min(0.9f, std::max(width, (float) (2.0 / period)));
		bowNoise = std::max(0.f, shape * 2.f - 1.f);
		bowEase = 1.f - std::exp(-1.f / (0.005f * sampleRate));
		// What a pulse of that width, once a period, comes to: how much of
		// the note is in it, which adds up trip after trip, and how big it
		// is by itself, which is all there is of it once DECAY is short.
		float reach = 0.8f * pre;
		float inPulse = std::sin((float) PI * bowWidth) / ((float) PI * (1.f - bowWidth * bowWidth));
		float adds = std::max(0.05f, inPulse * (1.f - bowNoise)) * reach;
		float lost = 1.f - keptNow;
		float again = 1.f / (1.f - 0.7f * keptNow); // the harmonics come round a few times too
		float plain = reach * std::sqrt(0.75f * bowWidth * (1.f - bowNoise) * (1.f - bowNoise) * again * again
			+ 0.2f * bowNoise * bowNoise / (lost * (2.f - lost) + 1e-3f));
		float aim = bowLevel(bow, driveNow);
		float size = std::sqrt(2.f * sized);
		float trips = std::max(12.f, 0.12f * (float) hz);
		// Enough to hold the ring at the size wanted, and a share of what is
		// still missing.
		float holds = aim * lost / std::sqrt(adds * adds + lost * lost * plain * plain);
		float need = (aim - size) / (trips * adds) + holds;
		// That sum takes the ring for something simpler than it is, so the
		// answer is slowly put right by how far the ring is from the size
		// wanted, unless the bow is already doing all or nothing.
		float wrong = std::min(1.f, std::max(-1.f, (aim - size) / aim));
		if (!(bowAim >= 1.f && wrong > 0.f) && !(bowAim <= 0.f && wrong < 0.f)) {
			bowTrim *= 1.f + wrong * (float) UPDATE_EVERY / sampleRate;
			bowTrim = std::min(20.f, std::max(0.05f, bowTrim));
		}
		bowAim = std::min(1.f, std::max(0.f, need * bowTrim));
	}
	else {
		bowAim = 0.f;
	}
	bowing = bowAim > 0.f || bowNow > 1e-6f;
	if (!bowing)
		bowNow = 0.f;
	measuring = shaping || bow > 0.f;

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
		if (in == 0.f && !pending && !(tone.bow > 0.f && !tone.hold)) {
			level = 0.f;
			return 0.f;
		}
		// Nothing is ringing, so there is nothing to glide from.
		sleeping = false;
		started = false;
		untilUpdate = 0;
		bowPhase = 0.0;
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
	float x = read(delay);
	float through = x;
	if (lean > 0.f)
		through -= 0.5f * lean * (read(delay - leanGap) + read(delay + leanGap));

	// DAMP
	float v = (through - lowState) * lowG;
	float y = v + lowState;
	lowState = y + v;

	if (measuring)
		sized += (y * y - sized) * lately;
	if (shaping) {
		float shaped = y;
		if (bridge > 0.f) {
			if (y > bridge) {
				if (!touching) {
					touching = true;
					chatterAt = 0.f;
					float met = std::max(0.f, y - last) / (bridge * turn);
					chatter = std::min(chatterMost, 4.f + 20.f * std::tanh(met / 6.f));
				}
				shaped = bridge + (y - bridge) * std::cos((float) (2.0 * PI) * chatter * chatterAt);
				chatterAt += perSample;
			}
			else {
				touching = false;
			}
			last = y;
		}
		if (fall > 0.f) {
			float speed = shaped - before1;
			if (!flying) {
				if (shaped - 2.f * before1 + before2 < -fall) {
					flying = true;
					height = shaped;
					rising = speed;
				}
			}
			else {
				rising -= fall;
				height += rising;
				if (height <= shaped) {
					// It lands: a knock, the harder the faster they met.
					flying = false;
					knockDepth = knock * std::min(1.f, std::max(0.f, speed - rising) / closing);
					knockLeft = knockLength;
				}
			}
			before2 = before1;
			before1 = shaped;
			if (knockLeft > 0) {
				int into = std::max(0, knockLength - knockLeft);
				float window = 0.5f - 0.5f * std::cos((float) (2.0 * PI) * ((float) into + 0.5f) / (float) knockLength);
				shaped *= 1.f - knockDepth * window;
				knockLeft--;
			}
		}
		if (driveNow > 0.f)
			shaped = overdrive(shaped, driveNow);
		float w = (y - keptIn) * lowG;
		float left = w + keptIn;
		keptIn = left + w;
		wentIn += (left * left - wentIn) * lately;
		meanIn += (left - meanIn) * lately;
		w = (shaped - keptOut) * lowG;
		left = w + keptOut;
		keptOut = left + w;
		cameOut += (left * left - cameOut) * lately;
		meanOut += (left - meanOut) * lately;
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
	if (strikeAt < strikeEnd) {
		if (strikeAt < strikeLength) {
			float pulse = 0.f;
			if (strikeAt < pulseLength)
				pulse = 0.5f - 0.5f * std::cos((float) (2.0 * PI) * ((float) strikeAt + 0.5f) / (float) pulseLength);
			float noise = 0.f;
			if (noiseMix > 0.f) {
				noise = rng.bipolar();
				noiseKept += (noise - noiseKept) * noiseEase;
				noise += (noiseKept - noise) * noiseSoft;
			}
			hit = strikeLevel * pulse * (1.f - noiseMix) + noiseLevel * noise * noiseMix;
		}
		if (placeMix > 0.f) {
			if (strikeAt < strikeLength)
				struck[strikeAt] = hit;
			float back = (float) strikeAt - placeDelay, again = 0.f;
			if (back >= 0.f) {
				int whole = (int) back;
				float a = whole < strikeLength ? struck[whole] : 0.f;
				float b = whole + 1 < strikeLength ? struck[whole + 1] : 0.f;
				again = a + (b - a) * (back - (float) whole);
			}
			hit = (hit - placeMix * again) * placeScale;
		}
		strikeAt++;
	}
	bowPhase += perTrip;
	if (bowPhase >= 1.0)
		bowPhase -= 1.0;
	if (bowing) {
		bowNow += (bowAim - bowNow) * bowEase;
		float into = ((float) bowPhase - 0.5f) / bowWidth + 0.5f;
		float pulse = into > 0.f && into < 1.f ? 0.5f - 0.5f * std::cos((float) (2.0 * PI) * into) : 0.f;
		float noise = bowNoise > 0.f ? rng.bipolar() : 0.f;
		hit += bowNow * (pulse * (1.f - bowNoise) + noise * bowNoise);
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
	// Nothing absurd is ever let round: should the sum of what is in the
	// delay have been thrown out by a pitch flung about, start it clean.
	if (!(std::fabs(write) < 1e6f)) {
		std::fill(buffer.begin(), buffer.end(), 0.f);
		lowState = 0.f;
		sum = 0.0;
		inState1 = inState2 = 0.f;
		keptIn = keptOut = meanIn = meanOut = 0.f;
		write = 0.f;
		x = 0.f;
	}
	buffer[at] = write;
	at = (at + 1) & mask;
	sum += (double) write - (double) x * (1.0 - moved);

	float size = std::fabs(y);
	level = std::max(size, level * (1.f - 8.f / sampleRate));

	// Once a whole trip round the loop has been silent, with nothing coming
	// in, the ring is over: clear it out so that silence is exactly silence.
	if (std::fabs(feed) < SILENCE * 1e-3f && size < SILENCE && strikeAt >= strikeEnd) {
		if (++silent > (int) (delay + leanGap) + 64) {
			std::fill(buffer.begin(), buffer.end(), 0.f);
			lowState = 0.f;
			sum = 0.0;
			inState1 = inState2 = 0.f;
			wentIn = cameOut = 0.f;
			keptIn = keptOut = sized = 0.f;
			meanIn = meanOut = 0.f;
			inA = inB = note = 0.f;
			pinned = -1.f;
			noteFor = 0;
			makeUp = 1.f;
			touching = false;
			last = 0.f;
			flying = false;
			knockLeft = 0;
			before1 = before2 = 0.f;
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
	for (int k = 0; k < MAX_RESONATORS; k++) {
		held[k] = 0.f;
		damped[k] = false;
	}
	now = follow = 0;
	singleWas = false;
}

int Bank::count(const Controls& c) {
	if (c.channels >= 2)
		return std::min(c.channels, MAX_RESONATORS);
	return c.notes ? NOTE_STRINGS : CHORD_RESONATORS;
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

void Bank::strike(int k, float strength, float shape, float where) {
	if (k >= 0 && k < MAX_RESONATORS) {
		resonators[k].strike(strength, shape, where);
		damped[k] = false;
	}
}

int Bank::strikeNote(const Controls& c, float strength, float shape) {
	const float want = c.pitch[0] - c.tune;
	if (!singleWas) {
		// The first note in NOTES: the strings of the chord stay where they are.
		for (int k = 0; k < MAX_RESONATORS; k++)
			held[k] = want + (float) chordSteps(c.chord, k) / 12.f;
		now = 0;
		singleWas = true;
	}
	int pick = -1;
	// A note that is still ringing is struck again on its own string (within
	// five cents or so: the same key).
	for (int i = 0; i < NOTE_STRINGS && pick < 0; i++) {
		int k = (now + i) % NOTE_STRINGS;
		const Resonator& r = resonators[k];
		if ((!r.sleeping || r.pending) && std::fabs(held[k] - want) < 0.004f)
			pick = k;
	}
	// Otherwise the next that is silent, the last one used first.
	for (int i = 0; i < NOTE_STRINGS && pick < 0; i++) {
		int k = (now + i) % NOTE_STRINGS;
		if (resonators[k].sleeping && !resonators[k].pending)
			pick = k;
	}
	// And with every string ringing, the quietest gives way.
	if (pick < 0) {
		pick = 0;
		for (int k = 1; k < NOTE_STRINGS; k++)
			if (resonators[k].level < resonators[pick].level)
				pick = k;
	}
	now = pick;
	held[now] = want;
	// The pitch may come a moment after its trigger, through a quantiser or
	// a cable or two: the string listens for two milliseconds more.
	follow = (int) (0.002f * sampleRate);
	strike(now, strength, shape, c.place);
	return now;
}

void Bank::damp(int k) {
	if (k >= 0 && k < MAX_RESONATORS)
		damped[k] = true;
}

void Bank::process(float inLeft, float inRight, const Controls& c, float& outLeft, float& outRight) {
	int n = count(c);
	bool chord = c.channels < 2;
	// NOTES, with one note at V/OCT: each string has a pitch of its own.
	bool single = c.notes && chord;
	float spread = clamp01(c.spread);
	float wetLeft = 0.f, wetRight = 0.f;

	if (single) {
		if (!singleWas) {
			// The strings of the chord stay where they are.
			for (int k = 0; k < MAX_RESONATORS; k++)
				held[k] = c.pitch[0] - c.tune + (float) chordSteps(c.chord, k) / 12.f;
			now = follow = 0;
		}
		if (!c.trig || follow > 0) {
			held[now] = c.pitch[0] - c.tune;
			if (follow > 0)
				follow--;
		}
	}
	singleWas = single;
	if (!c.notes)
		for (int k = 0; k < MAX_RESONATORS; k++)
			damped[k] = false;
	const float short_ = dampedDecay();

	for (int k = 0; k < MAX_RESONATORS; k++) {
		Resonator& r = resonators[k];
		bool used = k < n;
		if (!used && r.asleep()) {
			r.pending = false;
			continue;
		}
		Tone tone;
		tone.damp = c.damp;
		tone.over = c.over;
		tone.drive = c.drive;
		tone.rust = c.rust;
		tone.buzz = c.buzz;
		tone.rattle = c.rattle;
		float in = 0.f;
		if (used) {
			// In NOTES only the string last struck is bowed, and hears
			// what comes in.
			bool live = !single || k == now;
			tone.bow = live ? c.bow : 0.f;
			tone.shape = c.shape;
			place[k] = positionOf(k, n, chord && !single) * spread;
			if (single) {
				float cents = detuneCents(c.detune);
				float pitch = c.tune + held[k] + (k > 0 ? (k % 2 == 1 ? cents : -cents) / 1200.f : 0.f);
				tone.pitch = std::min(std::max(pitch, LOW_PITCH), HIGH_PITCH);
			}
			else {
				tone.pitch = pitchOf(c, k);
			}
			tone.decay = c.notes && damped[k] ? std::min(c.decay, short_) : c.decay;
			tone.hold = c.hold;
			// Each resonator hears more of the side it sits on.
			if (live)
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

	// In NOTES a string is as loud as it is by itself: there is mostly one
	// being struck at a time, and the rest are dying away under it.
	float scale = single ? 1.f : 1.f / std::sqrt((float) n);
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
