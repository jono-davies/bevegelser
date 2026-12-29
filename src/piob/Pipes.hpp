// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Pìob's engine: a chanter of nine notes that cannot stop, whose notes are
// parted by gracing; three drones; and one bag whose pressure is the tuning
// of all four reeds. No Rack code.
#pragma once
#include <cstdint>

namespace piob {

const int NOTES = 9; // low G, low A, B, C, D, E, F, high G, high A
enum Note { LOW_G, LOW_A, B, C, D, E, F, HIGH_G, HIGH_A };
enum Reed { CHANTER, TENOR1, TENOR2, BASS, REEDS };
enum Scale { NOW, OLD, EQUAL, SCALES };

const float C4 = 261.6256f;   // 0 V
const float LOW_A_VOLTS = 0.75f; // the A above middle C is written low A

// The bag. Pressure is 1 at the mark the piper holds it to.
const float MARK = 1.f;
const float CHOKE_LINE = 0.75f; // under this the chanter reed cuts out
const float CHANTER_IN = 0.78f; // and it comes back over this
const float DRONES_IN = 0.35f, DRONES_OUT = 0.3f;
const float BASS_SHUT = 1.25f, TENORS_SHUT = 1.3f, DRONES_BACK = 1.15f; // overblown, a drone shuts off
const float FILL = 0.8f, EMPTY = 0.6f; // seconds: how fast the piper fills the bag, and it empties
const float BREATH = 4.2f;             // seconds to a round of blowing and breathing

// How far each reed moves with pressure, in cents for the whole of the mark.
// The chanter sharpens as it rises. That the drones fall is a guess.
const float LEAN[REEDS] = {60.f, -13.f, -17.f, -30.f};
const float WARM_CENTS = 30.f;   // the most the chanter climbs as it warms
const float WARM_TIME = 100.f;   // seconds: it is 95% of the way in five minutes
const float COOL_TIME = 200.f;

const int CHANTER_PARTIALS = 48, DRONE_PARTIALS = 64;

struct Rng {
	uint32_t state = 0x1234abcdu;
	void seed(uint32_t s) { state = s ? s : 0x1234abcdu; }
	uint32_t next() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	float uniform() { return (next() >> 8) * (1.f / 16777216.f); }
	float bipolar() { return 2.f * uniform() - 1.f; }
};

// The nearest of the nine notes to a written pitch in volts, brought into range by octaves.
// A pitch half way between two goes to the upper.
int nearestNote(float volts);
// A note's frequency over low A's.
double ratio(int note, int scale);
const char* noteName(int note);

// The ornaments. A movement is some short notes played before the melody note is settled on.
enum Ornament {
	PLAIN, GRACE_G, GRACE_D, GRACE_E, GRACE_A, STRIKE,
	DOUBLING, HALF_DOUBLING, THROW, GRIP, TAORLUATH, BIRL, ORNAMENTS
};
const char* ornamentName(int kind);

struct Step {
	int note;
	float seconds;
};
struct Movement {
	int kind = PLAIN;
	int count = 0;
	Step steps[8];
	void add(int note, float seconds) {
		if (count < 8) {
			steps[count].note = note;
			steps[count].seconds = seconds;
			count++;
		}
	}
};
// The rule: what parts `from` and `to`. `cut` is a gracenote's length. `turn` is
// flipped each time a choice between two heavy movements is made, so that they take turns.
Movement choose(int from, int to, bool accented, float grace, float cut, bool& turn);

struct Controls {
	float pitch = LOW_A_VOLTS; // V/OCT, as written
	bool gate = false;
	bool gatePatched = false;  // with no cable a change of pitch is a note
	bool accent = false;
	bool accentPatched = false;
	bool play = false;
	float pressure = 0.f;      // volts added to the bag: 5 V is the whole of the mark
	float tune = 0.f;          // semitones
	int scale = NOW;
	float reed = 0.5f, bright = 0.5f, chanter = 1.f;
	float grace = 1.f / 3.f, cut = 0.044f, hand = 1.f;
	float steady = 1.f, warm = 0.f;
	float slide[3] = {0.f, 0.f, 0.f}; // cents: tenor 1, tenor 2, bass
	float tenors = 0.6f, bass = 0.6f, drone = 0.5f;
};

struct Output {
	float chanter = 0.f, tenor[2] = {0.f, 0.f}, bass = 0.f; // volts
	float lowA = 0.f;      // the chanter's low A as it stands, 1 V/oct
	float pressure = 0.f;  // 1 at the mark
	bool choke = false;    // air in the bag and the chanter silent
	bool note = false;     // one sample: a note of the tune began
	bool cut = false;      // one sample: a gracenote began
	// for the screen and the tests
	int melody = LOW_A, sounding = LOW_A, ornament = PLAIN;
	bool gracing = false;
	bool on[REEDS] = {false, false, false, false};
	float hz[REEDS] = {0.f, 0.f, 0.f, 0.f};
	float warmCents = 0.f;

	// The pipes as one or two channels: chanter and bass in the middle, a tenor to each side.
	void mix(bool stereo, float& left, float& right) const;
};

class Pipes {
public:
	Rng rng;

	Pipes();
	void setRate(float rate);
	void reset();
	void process(const Controls& c, Output& out);

private:
	float rate = 48000.f, dt = 1.f / 48000.f;
	// the tune
	bool started = false, wasGate = false, pending = false, everStruck = false;
	float settle = 0.f, lowFor = 0.f, gap = 0.f, candidateFor = 0.f;
	int held = LOW_A, candidate = LOW_A;
	// the fingers
	int melody = LOW_A, sounding = LOW_A, ornament = PLAIN;
	Step queue[10];
	int queued = 0, at = 0;
	float left = 0.f;
	bool turn = false;
	// the bag
	// (the slow ones are kept in doubles: a float stops short of where it is going)
	double fill = 0., lean = 0., wander = 0., warmth = 0., breath = 0.;
	float pressure = 0.f, wanderTo = 0.f, wanderFor = 0.f;
	// the reeds
	bool on[REEDS], shut[REEDS];
	float gain[REEDS];
	double phase[REEDS];
	double logHz = 0.;
	bool logSet = false;
	float cur[REEDS][2][DRONE_PARTIALS], to[REEDS][2][DRONE_PARTIALS];
	int live[REEDS], want[REEDS], shrink[REEDS];
	int clock = 0;
	int shapedNote = -1;

	void strike(int note, bool accented, const Controls& c);
	void shapeChanter(float hz, const Controls& c);
	void shapeDrone(int reed, float hz, const Controls& c);
	float sing(int reed, float hz, float smooth);
};

} // namespace piob
