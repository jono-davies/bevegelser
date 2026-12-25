// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Resonans: a bank of tuned resonators. Plain C++, no Rack, so that it can be
// tested by itself. Levels are in units of 5 V: 1.0 is a Rack audio signal at
// full height.
#pragma once
#include <cstdint>
#include <vector>

namespace resonans {

const int MAX_RESONATORS = 8;
const int CHORD_RESONATORS = 3;
const int NUM_CHORDS = 12;
// NOTES: with one note at V/OCT, the strings a line of notes is shared among.
const int NOTE_STRINGS = MAX_RESONATORS;

// Pitch is in volts per octave with C4 at 0. A resonator can sit anywhere
// from C0 to C8.
const float LOW_PITCH = -4.f;
const float HIGH_PITCH = 4.f;

// The most one resonator can put out, and the most the whole bank can.
const float CEILING = 1.2f;
const float OUT_CEILING = 2.f;

// ---------------------------------------------------------------- mappings

float pitchHz(float pitch);
// DECAY: the time for a ring to fall by 60 dB, and whether it never does.
float decaySeconds(float decay);
bool decayForever(float decay);
// What is kept of the fundamental on each trip round the loop.
float keptPerTrip(float decay, float hz);
// DAMP: how many times the pitch the loop's low-pass sits at.
float dampSpan(float damp);
// DAMP's other way: the note dies before its overtones. The loop's losses
// are leant over so that this harmonic is the one kept longest; the lean is
// how far.
const int OVERTONE = 4;
float overtoneLean(float over);
float detuneCents(float detune);
const char* chordName(int chord);
// Semitones above the root for the second (1) and third (2) resonators.
int chordSteps(int chord, int which);

// RUST: how many steps are kept of each period (0 is all of them), and how
// many bits.
int rustSteps(float rust);
float rustBits(float rust);
// How hard DRIVE pushes the sound into the loop.
float driveGain(float drive);
// The shape in the loop. It never makes anything larger, so a ring cannot grow.
float overdrive(float x, float drive);
// BOW: the size a bowed string is brought to and kept at.
float bowLevel(float bow, float drive);
// PREPARE. How high the bridge sits that the string buzzes against, and how
// loud the string must be before it throws off what is lying on it.
float buzzHeight(float buzz);
float rattleHeight(float rattle);
// PLACE: where along the string it is struck, as a share of its length (a
// sixteenth of the way from the end to the middle), and how much of that is
// heard (the first eighth of the knob brings it in; at nothing the strike is
// as it always was).
float placeShare(float place);
float placeDepth(float place);
// NOTES: the time a damped string takes to fall by 60 dB, and DECAY's value
// for it.
const float DAMPED_SECONDS = 0.15f;
float dampedDecay();
// A soft limit: nothing below the knee is touched, nothing passes the top.
float ceiling(float x, float knee, float top);
// Where a resonator sits: -1 left, 0 centre, 1 right. A centred one is at 1.0
// in both.
void panGains(float position, float& left, float& right);

// ---------------------------------------------------------------- parts

struct Rng {
	uint32_t state = 0x9e3779b9u;
	void seed(uint32_t s) { state = s ? s : 0x9e3779b9u; }
	uint32_t next() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	// -1 to 1
	float bipolar() { return (float) (next() >> 8) * (2.f / 16777216.f) - 1.f; }
};

// What one resonator is asked for.
struct Tone {
	float pitch = 0.f; // volts per octave, C4 at 0
	float decay = 0.5f;
	float damp = 0.4f;  // how much sooner the top dies than the note
	float over = 0.f;   // how much sooner the note dies than its overtones
	float drive = 0.f;
	float rust = 0.f;
	float bow = 0.f;    // the string is kept sounding at this size
	float shape = 0.5f; // the bow's sound, as for a strike
	float buzz = 0.f;   // a bridge the string buzzes against
	float rattle = 0.f; // something loose lying on the string
	bool hold = false;
};

// One string: a delay a period long, with a low-pass in its loop. The length
// and the loop's gain are worked out together, from everything that is in the
// loop, so that the note rings at exactly the pitch asked for and dies away in
// exactly the time asked for.
struct Resonator {
	void setSampleRate(float sampleRate);
	void reset();
	// Fires the exciter. strength 1 is a full strike. shape runs from a dull
	// thump (0), through a click (0.5), to a period of noise (1). place is
	// where on the string, as the PLACE knob has it; 0 is nowhere in particular.
	void strike(float strength, float shape, float place = 0.f);
	float process(float in, const Tone& tone);

	bool asleep() const { return sleeping; }
	// How hard it is ringing, for a light.
	float level = 0.f;
	// The pitch it is at now, after gliding.
	float pitchNow = 0.f;

private:
	void update(const Tone& tone);
	void startStrike();
	float read(float length) const;
	void refresh();

	std::vector<float> buffer;
	int mask = 0;
	int at = 0;
	float sampleRate = 0.f;

	bool started = false;
	bool sleeping = true;
	int untilUpdate = 0;
	int silent = 0;

	float delay = 2.f;
	float delayStep = 0.f;
	float loop = 0.f;   // gain round the loop
	float inGain = 1.f; // keeps a long ring from being louder than a short one
	float lowG = 0.f, lowState = 0.f;
	// What is in the delay, added up: its average is taken off what goes
	// round, so that the loop cannot drift off centre.
	double sum = 0.0;
	int untilRefresh = 0;
	// What the loop was last worked out for, so that it is only done again
	// when something has changed.
	float madePitch = 0.f, madeDamp = -1.f, madeDecay = -1.f, madeOver = -1.f, madeWant = 2.f;
	// DAMP's other way: two more readings of the delay, either side of the
	// first, taken off it.
	float lean = 0.f, leanGap = 0.f;
	float keptNow = 1.f; // what is kept each trip of what lasts longest
	bool madeHold = false, made = false;
	float inG = 0.f, inState1 = 0.f, inState2 = 0.f; // keeps what is under the note out
	float pre = 1.f, post = 1.f;
	float driveNow = 0.f;
	// What DRIVE's shape takes out of the ring is put back, so that a driven
	// ring lasts as long as a clean one: how big the ring was going into the
	// shape and coming out of it, lately. Under HOLD the note itself (picked
	// out by a narrow filter at the pitch) is kept the size it was when HOLD
	// began.
	float wentIn = 0.f, cameOut = 0.f, lately = 0.f, makeUp = 1.f;
	float keptIn = 0.f, keptOut = 0.f; // each as DAMP will leave it next time round
	float meanIn = 0.f, meanOut = 0.f; // and what of each is steady, which will be taken off
	float sized = 0.f;                 // how big the ring is, for the bow
	float perSample = 0.f, turn = 0.f; // of a period, and of a circle
	float band1 = 0.f, band2 = 0.f, band3 = 0.f;
	float inA = 0.f, inB = 0.f, note = 0.f, noteLately = 0.f, pinned = -1.f;
	int noteFor = 0;
	bool shaping = false, measuring = false;
	// BOW: a small strike on every period, sized to bring the ring to the
	// size asked for and keep it there.
	bool bowing = false;
	float bowAim = 0.f, bowNow = 0.f, bowEase = 0.f, bowTrim = 1.f;
	float bowWidth = 0.75f, bowNoise = 0.f;
	// Where in the period the bow is. It is kept going whether or not the bow
	// is doing anything, and closely, so that when the bow comes back to a
	// string that is still ringing it comes back in step with it.
	double bowPhase = 0.0, perTrip = 0.0;
	// PREPARE: the bridge, and what lies on the string.
	float bridge = 0.f, last = 0.f, chatter = 4.f, chatterMost = 4.f, chatterAt = 0.f;
	bool touching = false;
	float fall = 0.f, closing = 1.f, knock = 0.f, knockDepth = 0.f;
	int knockLength = 0, knockLeft = 0;
	bool flying = false;
	float height = 0.f, rising = 0.f, before1 = 0.f, before2 = 0.f;
	bool stepping = false; // RUST's steps
	float stepRate = 1.f, stepPhase = 0.f, stepSum = 0.f, stepValue = 0.f;
	int stepCount = 0;
	float grid = 0.f; // RUST's bit depth; 0 is off
	float open = 1.f;  // the way in, shut by HOLD
	float openTarget = 1.f;

	Rng rng;
	bool pending = false;
	float pendingStrength = 0.f, pendingShape = 0.f;
	int strikeAt = 0, strikeLength = 0, pulseLength = 0;
	float strikeLevel = 0.f, noiseMix = 0.f;
	// a soft strike's noise: how hard, how much of it is dulled, and the dulling
	float noiseLevel = 0.f, noiseSoft = 0.f, noiseEase = 1.f, noiseKept = 0.f;
	float periodNow = 100.f;
	// PLACE: a string struck part-way along is struck twice over, the second
	// time upside down and later by the time the strike takes to reach the
	// near end and come back. So the strike is kept, to be taken off itself.
	std::vector<float> struck;
	float pendingPlace = 0.f, placeDelay = 0.f, placeMix = 0.f, placeScale = 1.f;
	int strikeEnd = 0;

	friend struct Bank;
};

struct Controls {
	// Channels at V/OCT. With none or one, there are three resonators and
	// CHORD places the second and third; with more, one for each channel.
	int channels = 1;
	float pitch[MAX_RESONATORS] = {};
	int chord = 0;
	float detune = 0.f;
	float decay = 0.5f;
	float damp = 0.4f;
	float over = 0.f;
	float drive = 0.f;
	float rust = 0.f;
	float bow = 0.f;
	float shape = 0.5f;
	float buzz = 0.f;
	float rattle = 0.f;
	float spread = 0.5f;
	float mix = 0.5f;
	bool hold = false;
	// NOTES. With none or one channel at V/OCT, each strike (strikeNote)
	// takes a string of its own and the string keeps the pitch it was struck
	// at, so a line of notes rings over itself; and in any case a string that
	// has been damped (damp) dies quickly. Off, everything is as it was.
	bool notes = false;
	// What of pitch[0] is the TUNE knob, so that strings already ringing
	// still follow it.
	float tune = 0.f;
	// Whether anything can strike. With nothing to, the one string follows
	// V/OCT, for sound coming in and for the bow.
	bool trig = false;
	float place = 0.f;
};

struct Bank {
	Resonator resonators[MAX_RESONATORS];

	Bank();
	// Gives each resonator's noise its own start.
	void seed(uint32_t seed);
	void setSampleRate(float sampleRate);
	void reset();
	static int count(const Controls& c);
	// The pitch asked of resonator k, before any gliding.
	static float pitchOf(const Controls& c, int k);
	static float positionOf(int k, int count, bool chord);
	void strike(int k, float strength, float shape, float place = 0.f);
	// NOTES, with one note at V/OCT: strikes a string at that note and says
	// which. A note still ringing is struck again on its own string;
	// otherwise the next string that is silent, or the quietest if none is.
	int strikeNote(const Controls& c, float strength, float shape);
	// The string last struck by strikeNote.
	int current() const { return now; }
	// A damper on a string, until it is next struck.
	void damp(int k);
	bool isDamped(int k) const { return k >= 0 && k < MAX_RESONATORS && damped[k]; }
	// The pitch string k holds in NOTES, less TUNE.
	float heldPitch(int k) const { return k >= 0 && k < MAX_RESONATORS ? held[k] : 0.f; }
	void process(float inLeft, float inRight, const Controls& c, float& outLeft, float& outRight);

private:
	float sampleRate = 0.f;
	float held[MAX_RESONATORS] = {};
	bool damped[MAX_RESONATORS] = {};
	int now = 0, follow = 0;
	bool singleWas = false;
	float place[MAX_RESONATORS] = {};
	float blockLeft = 0.f, blockRight = 0.f, blockRate = 0.f;
};

} // namespace resonans
