// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Endebyrdnes.hpp"
#include <cmath>

namespace endeb {

const char* modeName(int mode) {
	static const char* const names[NUM_MODES] = {"Forward", "Reverse", "Ping-pong", "Random", "Random walk"};
	return mode >= 0 && mode < NUM_MODES ? names[mode] : "";
}
const char* modeShort(int mode) {
	static const char* const names[NUM_MODES] = {"FWD", "REV", "PONG", "RAND", "WALK"};
	return mode >= 0 && mode < NUM_MODES ? names[mode] : "";
}

// Each scale: its name, its name on the panel, and which of the twelve notes above the root it has.
// New scales go at the end: a patch saves the scale as its place in this list.
static const struct { const char* name; const char* shortName; bool notes[12]; } SCALES[NUM_SCALES] = {
	{"Chromatic", "CHROMATIC", {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
	{"Major", "MAJOR", {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}},
	{"Natural minor", "MINOR", {1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0}},
	{"Harmonic minor", "HARM MIN", {1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1}},
	{"Dorian", "DORIAN", {1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0}},
	{"Phrygian", "PHRYGIAN", {1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0}},
	{"Lydian", "LYDIAN", {1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1}},
	{"Mixolydian", "MIXOLYD", {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0}},
	{"Major pentatonic", "MAJ PENT", {1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0}},
	{"Minor pentatonic", "MIN PENT", {1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0}},
	{"Blues", "BLUES", {1, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0}},
	{"Whole tone", "WHOLE", {1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0}},
	{"Locrian", "LOCRIAN", {1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0}},
	{"Melodic minor", "MEL MIN", {1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 1}},
	{"Phrygian dominant", "PHRYG DOM", {1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0}},
	{"Double harmonic (Byzantine)", "BYZANTINE", {1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1}},
	{"Hungarian minor", "HUNG MIN", {1, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1}},
	{"Ukrainian Dorian", "UKR DOR", {1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0}},
	{"Neapolitan minor", "NEAP MIN", {1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1}},
	{"Persian", "PERSIAN", {1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 0, 1}},
	{"Enigmatic", "ENIGMATIC", {1, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1}},
	{"Lydian dominant (acoustic)", "LYD DOM", {1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0}},
	{"Altered (super Locrian)", "ALTERED", {1, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0}},
	{"Bebop dominant", "BEBOP", {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1}},
	{"Diminished (whole-half)", "DIM W-H", {1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1}},
	{"Diminished (half-whole)", "DIM H-W", {1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0}},
	{"Messiaen's third mode", "MESSIAEN3", {1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1}},
	{"Augmented", "AUGMENTED", {1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1}},
	{"Prometheus", "PROMETH", {1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1, 0}},
	{"Tritone", "TRITONE", {1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 0}},
	{"Hirajoshi", "HIRAJOSHI", {1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0}},
	{"In-sen", "IN-SEN", {1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0}},
	{"Iwato", "IWATO", {1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0}},
	{"Yo", "YO", {1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0}},
	{"Pelog (approximate)", "PELOG", {1, 1, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0}},
	{"Egyptian (suspended pentatonic)", "EGYPTIAN", {1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0}},
};

const char* scaleName(int scale) { return scale >= 0 && scale < NUM_SCALES ? SCALES[scale].name : ""; }
const char* scaleShort(int scale) { return scale >= 0 && scale < NUM_SCALES ? SCALES[scale].shortName : ""; }
const char* noteName(int note) {
	static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return names[((note % 12) + 12) % 12];
}

bool inScale(int note, int scale, int root) {
	if (scale < 0 || scale >= NUM_SCALES)
		return true;
	return SCALES[scale].notes[(((note - root) % 12) + 12) % 12];
}

int snapToScale(int note, int scale, int root) {
	for (int d = 0; d <= 6; d++) {
		if (inScale(note - d, scale, root))
			return note - d;
		if (inScale(note + d, scale, root))
			return note + d;
	}
	return note;
}

// The scale's notes as steps above its root, and how many there are.
static int degrees(int scale, int* out) {
	int n = 0;
	for (int i = 0; i < 12; i++)
		if (inScale(i, scale, 0))
			out[n++] = i;
	return n;
}

int scaleNoteAt(int row, int octave, int scale, int root) {
	int deg[12];
	int n = degrees(scale, deg);
	int base = octave * 12 + (((root % 12) + 12) % 12);
	int oct = row >= 0 ? row / n : -((-row + n - 1) / n);
	return base + 12 * oct + deg[row - oct * n];
}

int scaleRow(int note, int octave, int scale, int root) {
	int deg[12];
	int n = degrees(scale, deg);
	int base = octave * 12 + (((root % 12) + 12) % 12);
	int d = snapToScale(note, scale, root) - base;
	int oct = d >= 0 ? d / 12 : -((-d + 11) / 12);
	int rem = d - 12 * oct;
	for (int i = 0; i < n; i++)
		if (deg[i] == rem)
			return oct * n + i;
	return oct * n;
}

int stepNote(const Step& step, int pass) {
	int n = step.accCount < 0 ? 0 : (step.accCount > MAX_ACC ? MAX_ACC : step.accCount);
	int k = ((pass % (n + 1)) + (n + 1)) % (n + 1);
	if (k == 0)
		return step.note;
	// the kth in order: above the step's note from the nearest up, then below it from the nearest down
	int last = step.note;
	bool above = true;
	for (int i = 0; i < k; i++) {
		int best = 0;
		bool found = false;
		if (above) {
			for (int j = 0; j < n; j++)
				if (step.acc[j] > last && (!found || step.acc[j] < best)) { best = step.acc[j]; found = true; }
			if (!found) {
				above = false;
				last = step.note;
			}
		}
		if (!above)
			for (int j = 0; j < n; j++)
				if (step.acc[j] < last && (!found || step.acc[j] > best)) { best = step.acc[j]; found = true; }
		if (!found)
			return step.note;
		last = best;
	}
	return last;
}

void removeAcc(Step& step, int note) {
	for (int i = 0; i < step.accCount; i++)
		if (step.acc[i] == note) {
			for (int j = i; j + 1 < step.accCount; j++)
				step.acc[j] = step.acc[j + 1];
			step.accCount--;
			i--;
		}
}

void snapStep(Step& step, int scale, int root) {
	step.note = snapToScale(step.note, scale, root);
	int n = step.accCount < 0 ? 0 : (step.accCount > MAX_ACC ? MAX_ACC : step.accCount);
	int kept = 0;
	for (int i = 0; i < n; i++) {
		int note = snapToScale(step.acc[i], scale, root);
		bool taken = note == step.note;
		for (int j = 0; j < kept; j++)
			taken = taken || step.acc[j] == note;
		if (!taken)
			step.acc[kept++] = note;
	}
	step.accCount = kept;
}

bool toggleAcc(Step& step, int note) {
	if (note == step.note)
		return false;
	for (int i = 0; i < step.accCount; i++)
		if (step.acc[i] == note) {
			removeAcc(step, note);
			return true;
		}
	if (step.accCount >= MAX_ACC)
		return false;
	step.acc[step.accCount++] = note;
	return true;
}

static const int RATIOS[NUM_RATES] = {-16, -8, -6, -4, -3, -2, 1, 2, 3, 4, 6, 8, 16};
int rateRatio(int rate) { return RATIOS[rate < 0 ? 0 : (rate >= NUM_RATES ? NUM_RATES - 1 : rate)]; }
const char* rateName(int rate) {
	static const char* const names[NUM_RATES] = {"\xc3\xb7" "16", "\xc3\xb7" "8", "\xc3\xb7" "6", "\xc3\xb7" "4", "\xc3\xb7" "3", "\xc3\xb7" "2",
	                                             "\xc3\x97" "1", "\xc3\x97" "2", "\xc3\x97" "3", "\xc3\x97" "4", "\xc3\x97" "6", "\xc3\x97" "8", "\xc3\x97" "16"};
	return names[rate < 0 ? 0 : (rate >= NUM_RATES ? NUM_RATES - 1 : rate)];
}

bool ClockScaler::clock(int rate) {
	bool late = seen && stalled();
	if (!seen || late)
		stallEndAge = 0.f; // the first pulse after the clock was stopped
	// The wait since the last pulse is the clock's time, unless the clock had
	// stopped. With no time known yet, any wait is taken, so a clock slower
	// than the half second that counts as stopped is still learnt. A wait far
	// longer than the time known is taken for a stop once; if the next is as
	// long, the clock is simply slower.
	bool learn = seen && since > 0.0005f && since < 10.f && (!late || period <= 0.f || afterGap);
	if (learn)
		period = since;
	afterGap = late && !learn;
	seen = true;
	since = 0.f;
	return begin(rate);
}

bool ClockScaler::stalled() const {
	if (!seen)
		return true;
	float limit = period > 0.f ? 2.5f * period : 0.5f;
	return since > (limit < 0.1f ? 0.1f : limit);
}

bool ClockScaler::begin(int rate) {
	pending = 0; // steps of the last clock that have not come yet are dropped
	int ratio = rateRatio(rate);
	if (ratio < 0) {
		int n = -ratio;
		if (skip > n - 1)
			skip = n - 1;
		if (skip > 0) {
			skip--;
			return false;
		}
		skip = n - 1;
		return true;
	}
	skip = 0;
	if (ratio > 1 && period > 0.f) {
		// The further steps are spread across the time the last clock took.
		gap = period / ratio;
		wait = gap;
		pending = ratio - 1;
	}
	return true;
}

bool ClockScaler::process(float dt) {
	if (since < 100.f)
		since += dt;
	if (stallEndAge < 1e6f)
		stallEndAge += dt;
	if (pending > 0) {
		wait -= dt;
		if (wait <= 0.f) {
			wait += gap;
			pending--;
			return true;
		}
	}
	return false;
}

void Player::reset() {
	restart = true;
	pingDir = 1;
	current = -1; // nothing has played yet: the display shows no playhead until the next clock
	for (int i = 0; i < MAX_STEPS; i++)
		passes[i] = 0; // accumulators and every-Nth ratchets start again
}

void Player::stop() {
	gate = false;
	held = false;
	gateLeft = 0.f;
	ratchetsLeft = 0;
}

int Player::nextStep(int length, int mode) {
	if (length < 1)
		length = 1;
	if (length > MAX_STEPS)
		length = MAX_STEPS;
	if (restart || current < 0) {
		pingDir = 1;
		if (mode == MODE_REVERSE)
			return length - 1;
		if (mode == MODE_RANDOM)
			return (int) (rng.uniform() * length) % length;
		return 0;
	}
	int at = current >= length ? length - 1 : current;
	switch (mode) {
		case MODE_REVERSE:
			return current >= length ? length - 1 : (at + length - 1) % length;
		case MODE_PINGPONG: {
			if (length == 1)
				return 0;
			if (current >= length) { // the sequence was shortened past it
				pingDir = -1;
				return length - 1;
			}
			int n = at + pingDir;
			if (n >= length) {
				pingDir = -1;
				n = length - 2;
			}
			else if (n < 0) {
				pingDir = 1;
				n = 1;
			}
			return n;
		}
		case MODE_RANDOM:
			return (int) (rng.uniform() * length) % length;
		case MODE_WALK:
			return (at + (rng.uniform() < 0.5f ? length - 1 : 1)) % length;
		default:
			return current >= length ? 0 : (at + 1) % length;
	}
}

void Player::clock(const Step* steps, int length, int mode, int scale, int root, float gateLength) {
	if (seenClock && sinceClock > 0.0005f && sinceClock < 10.f)
		period = sinceClock;
	seenClock = true;
	sinceClock = 0.f;

	current = nextStep(length, mode);
	restart = false;
	ratchetsLeft = 0; // a clock that comes early cuts the last step's ratchets short
	const Step& st = steps[current];
	int pass = passes[current]++; // counted whether or not the step sounds, so patterns keep their length
	if (passes[current] >= 12252240)
		passes[current] = 0; // divisible by every cycle length there can be (1 to 17), so nothing jumps
	bool plays = st.active && (st.prob >= 1.f || rng.uniform() < st.prob);
	if (!plays) {
		// A rest: a gate that was holding until this clock ends here.
		if (held)
			stop();
		return;
	}
	pitch = noteVolts(snapToScale(stepNote(st, pass), scale, root));
	vel = 10.f * (st.vel < 0.f ? 0.f : (st.vel > 1.f ? 1.f : st.vel));
	trigLeft = TRIGGER_SECONDS;
	float share = gateLength * st.gate;
	int hits = st.ratchet < 1 ? 1 : (st.ratchet > MAX_RATCHET ? MAX_RATCHET : st.ratchet);
	// The ratchet has its own chance of happening; when it does not, the step is one plain note.
	if (hits > 1 && st.ratchetProb < 1.f && rng.uniform() >= st.ratchetProb)
		hits = 1;
	// Ratchets on every Nth pass only: the passes before it are plain notes.
	if (hits > 1 && st.ratchetEvery > 1 && pass % st.ratchetEvery != st.ratchetEvery - 1)
		hits = 1;
	if (hits > 1) {
		// Ratchets: the step is cut into equal slots and sounds in each. Every
		// one gets its own trigger and a gate that drops before the next; at
		// full length only the last runs on into the next step.
		float slot = period / hits;
		ratchetFull = share >= 0.995f;
		float g = slot * (ratchetFull ? 0.9f : (share < 0.f ? 0.f : share));
		if (g < 0.001f)
			g = 0.001f;
		if (g > slot * 0.9f)
			g = slot * 0.9f;
		ratchetGate = g;
		ratchetGap = slot;
		ratchetWait = slot;
		ratchetsLeft = hits - 1;
		held = false;
		gateLeft = g;
		gate = true;
		return;
	}
	if (share >= 0.995f) {
		// Full length: the gate runs into the next step, so two such notes
		// in a row are tied (the trigger still fires for each).
		gate = true;
		held = true;
		gateLeft = 0.f;
	}
	else {
		held = false;
		gateLeft = period * (share < 0.f ? 0.f : share);
		if (gateLeft < 0.001f)
			gateLeft = 0.001f;
		gate = true;
	}
}

void Player::process(float dt) {
	sinceClock += dt;
	if (trigLeft > 0.f)
		trigLeft -= dt;
	if (ratchetsLeft > 0) {
		ratchetWait -= dt;
		if (ratchetWait <= 0.f) {
			ratchetWait += ratchetGap;
			ratchetsLeft--;
			trigLeft = TRIGGER_SECONDS;
			gate = true;
			held = ratchetsLeft == 0 && ratchetFull;
			gateLeft = held ? 0.f : ratchetGate;
		}
	}
	if (gate && !held) {
		gateLeft -= dt;
		if (gateLeft <= 0.f)
			gate = false;
	}
	// The clock has stopped: let go of a held note after two missed pulses.
	if (gate && held && sinceClock > 3.f * period + 0.05f)
		stop();
}

} // namespace endeb
