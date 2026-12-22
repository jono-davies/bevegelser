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

static const bool SCALES[NUM_SCALES][12] = {
	{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, // chromatic
	{1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}, // major
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // natural minor
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1}, // harmonic minor
	{1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0}, // dorian
	{1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // phrygian
	{1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1}, // lydian
	{1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0}, // mixolydian
	{1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0}, // major pentatonic
	{1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0}, // minor pentatonic
	{1, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0}, // blues
	{1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0}, // whole tone
};

const char* scaleName(int scale) {
	static const char* const names[NUM_SCALES] = {"Chromatic", "Major", "Natural minor", "Harmonic minor", "Dorian", "Phrygian",
	                                              "Lydian", "Mixolydian", "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone"};
	return scale >= 0 && scale < NUM_SCALES ? names[scale] : "";
}
const char* scaleShort(int scale) {
	static const char* const names[NUM_SCALES] = {"CHROMATIC", "MAJOR", "MINOR", "HARM MIN", "DORIAN", "PHRYGIAN",
	                                              "LYDIAN", "MIXOLYD", "MAJ PENT", "MIN PENT", "BLUES", "WHOLE"};
	return scale >= 0 && scale < NUM_SCALES ? names[scale] : "";
}
const char* noteName(int note) {
	static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return names[((note % 12) + 12) % 12];
}

bool inScale(int note, int scale, int root) {
	if (scale < 0 || scale >= NUM_SCALES)
		return true;
	return SCALES[scale][(((note - root) % 12) + 12) % 12];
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

void Player::reset() {
	restart = true;
	pingDir = 1;
	current = -1; // nothing has played yet: the display shows no playhead until the next clock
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
	bool plays = st.active && (st.prob >= 1.f || rng.uniform() < st.prob);
	if (!plays) {
		// A rest: a gate that was holding until this clock ends here.
		if (held)
			stop();
		return;
	}
	pitch = noteVolts(snapToScale(st.note, scale, root));
	vel = 10.f * (st.vel < 0.f ? 0.f : (st.vel > 1.f ? 1.f : st.vel));
	trigLeft = TRIGGER_SECONDS;
	float share = gateLength * st.gate;
	int hits = st.ratchet < 1 ? 1 : (st.ratchet > MAX_RATCHET ? MAX_RATCHET : st.ratchet);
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
