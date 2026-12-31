// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Skiddaw's engine: a frame of sixty-one musical stones. Each stone is a slab
// of rock with a note, reckoned from its size as a bar free at both ends: five
// ways of bending and two of twisting, each a pitch that dies at its own pace.
// A set of stones is the same every time. No Rack code in here.
#pragma once
#include <cstdint>

namespace skiddaw {

const int NUM_STONES = 61;   // five octaves, C to C
const int NUM_SETS = 8;
const int MAX_RINGING = 32;  // above this the quietest is let go
const int NUM_BEND = 5;
const int NUM_TWIST = 2;
const int NUM_MODES = NUM_BEND + NUM_TWIST;
const float C3 = 130.8128f;  // the lowest stone's note with TUNE at its middle

enum Rock { HORNFELS, LIMESTONE, GRANITE, SLATE, NUM_ROCKS };

struct RockKind {
	const char* name;
	float speed;    // of sound along the slab, m/s
	float shear;    // of a twist, m/s
	float quality;  // how many swings a ring lasts, more or less
	float thick;    // of a slab, metres
	float tilt;     // brighter or softer at the top
};
const RockKind& rockKind(int rock);

struct Knobs {
	float tune = 0.f;          // octaves, by the stones' size
	float found = 1.f / 3.f;   // 0 sawn and chosen, 1 as the fell left them
	int rock = HORNFELS;
	int set = 0;               // which of the eight
	float chip = 0.5f;         // 0 tuned from the middle, 1 from the ends
	float ring = 0.677f;       // 0 a tenth of the rock's ring, 1 three times it
	float rest = 0.f;          // 0 on ropes, 1 flat on a bench
	float hard = 0.5f;         // 0 felt, 1 steel
	float where = 0.2f;        // 0 the middle of the stone, 1 its end
	float edge = 0.15f;        // 0 on the middle line, 1 at the edge
	float width = 0.8f;
	float level = 0.7f;
	bool dampOnFall = false;   // a gate's fall stops its stone
};

// A stone as it lies on the frame.
struct Stone {
	float hz = C3;             // its note as it sounds
	float cents = 0.f;         // how far out it is
	float length = 1.f, width = 0.08f, thick = 0.0275f; // metres
	float ratio[NUM_MODES] = {}; // each mode against the note: five of bending, two of twisting
	float gain[NUM_MODES] = {};  // how much of each it gives
	float ringScale = 1.f;     // longer or shorter in the ring than a stone of its size
	bool dull = false;         // a hairline crack
	float pan = 0.f;           // its place on the frame, -1 to 1
};

struct Heard {
	float l = 0.f, r = 0.f;
	float env = 0.f; // volts, 0 to 10
};

// RING's knob as a multiple of the rock's own ring.
float ringTimes(float knob);
// How many stones of a set are dull at this FOUND.
int dullCount(float found);
// The stone at a place on the frame, 0 the lowest.
Stone makeStone(int index, const Knobs& k);
// How long a mode of a stone rings, to a thousandth of its loudness, in seconds, with nobody's hand on it.
float ringOf(const Stone& s, int mode, const Knobs& k);
// A free bar's bending shape at a place along it (0 one end, 1 the other), 1 at the ends.
double bendShape(int mode, double place);
// How long the mallet stays on a stone at C4, in seconds.
float contactTime(float hard, float vel);
// The stone a pitch names: 0 V is C4, and a note off the frame is the same note nearest to it.
int stoneOf(float volts);
bool isSharp(int index);

// A roll: two mallets, hand to hand, while a gate is high.
struct Roll {
	float wait = 0.f;
	int hand = 0;
	bool was = false;
	void reset() { wait = 0.f; hand = 0; was = false; }
	// True on a sample where a mallet falls, with how hard in `vel`.
	bool process(bool on, float pace, float asked, float sampleTime, float& vel);
};

class Frame {
public:
	Frame();
	void setRate(float rate);
	void reset();
	// Takes the knobs in; the stones are made again if the set has changed.
	void set(const Knobs& k);
	void strike(int stone, float vel); // vel 0 to 1
	void release(int stone);           // its gate fell
	void process(const Knobs& k, bool hand, Heard& out);

	const Stone& stone(int i) const { return stones[i]; }
	float level(int i) const { return rings[i].active ? rings[i].level : 0.f; }
	bool isRinging(int i) const { return rings[i].active && !rings[i].letGo; }
	int ringing() const;
	// True once after a dull stone has been struck.
	bool tookDull() {
		const bool d = dullStruck;
		dullStruck = false;
		return d;
	}
	int last = -1; // the stone last struck

private:
	struct Ring {
		float x[NUM_MODES] = {}, y[NUM_MODES] = {};
		float c[NUM_MODES] = {}, s[NUM_MODES] = {}, r[NUM_MODES] = {};
		float in[NUM_MODES] = {}, g[NUM_MODES] = {};
		int pulseLeft = 0, pulseLen = 1;
		float pulseSize = 0.f;
		float level = 0.f;
		float rattle = 0.f;
		float pl = 0.7f, pr = 0.7f;
		bool active = false, damped = false, letGo = false, below = false;
	};
	void control();
	void tuneRing(int i);
	void still(int i);

	Stone stones[NUM_STONES];
	Ring rings[NUM_STONES];
	int live[NUM_STONES];
	int numLive = 0;
	Knobs knobs;
	bool built = false;
	bool hand = false;
	bool dullStruck = false;
	float rate = 48000.f;
	int tick = 0;
	float env = 0.f, envFall = 0.f;
};

} // namespace skiddaw
