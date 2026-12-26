// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Folm's engine: a hand that plays a chord, or a line of single notes. It
// makes no sound. Notes and gates go in; for each of eight channels a pitch,
// a gate and a loudness come out, the notes rolled or strummed one after
// another, the soft ones later than the loud ones as a piano's keys are,
// each finger with habits of its own, and no two chords quite alike. Plain
// C++11, no Rack code, so it can be tested on its own (see
// test/test_folm.cpp). Voltages follow Rack: 1 V/oct with C4 at 0 V.
#pragma once
#include "../drone/Draen.hpp" // the scales, IN KEY, the list of chords and their names
#include <cmath>
#include <cstdint>

namespace folm {

const int NOTES = 8;    // the most notes in a chord, and the channels out
const int FINGERS = 10; // two hands: 0 to 4 the left, little finger to thumb; 5 to 9 the right, thumb to little finger

enum Mode { HAND, STRUM, NUM_MODES };
enum Direction { RISE, FALL, ALT, INWARD, OUTWARD, PLAYED, NUM_DIRECTIONS };
const char* modeName(int mode);
const char* directionName(int direction);

const float GATHER = 0.001f;        // seconds: notes that arrive within this are one chord
const float DIP = 0.002f;           // seconds a gate is dropped for, so that a note still sounding sounds again
const float NEW_NOTE = 1.f / 120.f; // volts: a tenth of a semitone; further than this is another note

// ---------------------------------------------------------------- laws

float spanSeconds(float knob);   // the roll, first note to last: nothing to 1 s
float lengthSeconds(float knob); // the least a note sounds: 10 ms to 4 s
float bassSeconds(float knob);   // how far the lowest note is from the rest: over nothing, the bass first; under, after
float curvePower(float curve);   // -1 the roll gathers speed, 0 even, 1 it settles
// How long a piano's key takes for a note this loud (0 to 1): 160 ms at the
// softest, 25 ms at the hardest, an inverse power of the hammer's speed.
float travelSeconds(float loudness);
// How late a note this loud is for its touch: nothing at the loudest.
float touchSeconds(float loudness, float touch);
// The notes of a chord from the list, over its root, in semitones: lowest
// first, none twice, and past its own notes on upward in octaves. Returns
// how many (`count`, held to 1..NOTES).
int chordNotes(int chord, int count, int* semis);

// What a hand is like: each finger a little late, a little strong or weak,
// more or less steady, and slow or quick to lift. From one number, so that
// the same number is the same player.
struct Habits {
	float late[FINGERS];   // seconds, the quickest finger at nothing
	float strong[FINGERS]; // a share of the loudness, added: about -0.19 to 0.04
	float steady[FINGERS]; // how far it strays, of what LOOSE gives: 1 or more
	float lift[FINGERS];   // seconds it is slow to let go
};
Habits habitsOf(uint32_t player);
// Which finger takes each note of a chord, the notes given lowest first, in
// volts. Five or fewer within a tenth are the right hand, thumb lowest;
// more, or wider, are two hands, parted at the widest gap.
void fingersFor(const float* volts, int count, int* finger);

// ---------------------------------------------------------------- the player

struct Input {
	// the jacks
	float volts[NOTES] = {};
	int channels = 0;      // of V/OCT; one or none is a root, for a chord built inside or a single line
	bool gate[NOTES] = {};
	int gateChannels = 0;  // one plays every note; more, each its own
	bool back = false;     // a second gate, that plays the notes the other way
	float vel[NOTES] = {}; // 0 to 1
	int velChannels = 0;   // none: FORCE alone says
	bool pedal = false;
	// the roll
	int mode = HAND;
	int direction = RISE;
	float span = 0.45f;
	float curve = 0.f;
	float bass = 0.f;
	// the touch
	float force = 0.7f;
	float voice = 0.f;     // -1 the lowest note brought out, 1 the highest
	float swell = 0.f;     // loudness along the roll: under nothing falling, over it rising
	float touch = 0.5f;
	float fingers = 0.5f;
	float loose = 0.3f;
	float backAmount = 0.5f; // STRUM: how much lighter the back stroke is, and how much less it catches
	// held notes
	float length = 0.4f;
	bool tie = false;
	int outChannels = NOTES;
	// a chord built inside
	int chord = -1;        // -1 none: a single line; or one of draen::PRESETS
	int notes = 5;
	int scale = draen::SCALE_OFF;
	int root = 0;
	bool inKey = false;
};

struct Output {
	float volts[NOTES] = {};
	bool gate[NOTES] = {};
	float vel[NOTES] = {}; // 0 to 1
	bool trig = false;     // a note began on this sample
	// The notes of a roll in the order they are played: the first struck is
	// 0, the next 1, whichever way the roll goes.
	bool inTurn[NOTES] = {};    // the note with this turn began on this sample
	float turnVolts[NOTES] = {}; // its pitch, held until another has that turn
	float hand = 0.f;      // where the hand is in the roll, 0 to 1
};

// The last chord as it was played, for the screen.
struct Played {
	int count = 0;
	float at[NOTES] = {};    // seconds after the chord was played
	float loud[NOTES] = {};  // 0 to 1
	float volts[NOTES] = {}; // lowest first
	int finger[NOTES] = {};
	bool tied[NOTES] = {};   // held from the chord before, not struck
	float took = 0.f;        // the latest of them
	bool back = false;
	unsigned serial = 0;     // one more for each chord
};

struct Player {
	Played played;
	uint32_t player = 1;

	Player() { reset(); }
	void reset();                 // silence, and the same wander again from the start
	void setPlayer(uint32_t seed); // another hand
	void process(const Input& in, float sampleTime, Output& out);

	// ---- state; public so that the tests can look
	struct Voice {
		float volts = 0.f, vel = 0.f;
		bool gate = false;
		int owner = -1;        // the note whose gate holds it
		bool letGo = true;     // its note's gate has fallen
		long since = 0;        // samples since it was struck
		long silent = 0;       // samples since it fell
		int lift = 0, liftLeft = 0;
		// a note about to sound on it
		bool arming = false;
		int dipLeft = 0;
		float nextVolts = 0.f, nextVel = 0.f;
		int nextLift = 0;
		bool nextLetGo = false;
		int nextTurn = 0;
	};
	struct Event {
		bool live = false;
		long in = 0;
		int voice = 0;
		float volts = 0.f, vel = 0.f;
		int lift = 0;
		bool letGo = false;
		int turn = 0;          // which it is of the roll's notes, in the order they are struck
	};
	Voice voice[NOTES];
	Event event[NOTES];   // one for each note
	int noteVoice[NOTES];
	bool was[NOTES], pending[NOTES];
	float struck[NOTES], seen[NOTES];
	long still[NOTES];
	bool backWas = false, backPending = false, pedalWas = false;
	long gatherLeft = -1;
	bool flip = false;    // ALT: the next chord goes the other way
	int walkFinger = 3;   // a single line: the finger the last note had, 1 the thumb to 5
	float walkVolts = 0.f;
	bool walked = false;
	Habits habits;
	uint32_t rng = 1;
	float strayTime[FINGERS], strayLoud[FINGERS], straySpan = 0.f, strayForce = 0.f;
	double handAt = 0.0, handSpan = 0.0;
	float turnVolts[NOTES];

private:
	float uniform();
	float normal();
	void release(int note);
	int pick(int channels) const;
	void plan(const Input& in, const float* want, const bool* high, const float* velIn, int n, bool together, float sampleTime);
};

} // namespace folm
