// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Ryne's loop and its four voices. The loop is that of a shift register with
// the feedback that takes it through every state but one, started at the place
// from which reading every second step is reading every step. Each voice
// listens to the loop every so many clocks and holds what it hears, and the
// arithmetic of the loop does the rest: at half the pace a voice has the same
// line at half speed, at a pace that divides the length a shorter loop that is
// kin to it. Nothing here is by chance. No Rack code.
#pragma once

namespace ryne {

const int VOICES = 4;
const int LENGTHS = 6;  // loops of 7, 15, 31, 63, 127 and 255 steps
const int MOST = 255;
const int LEVELS = 8;   // the notes a place in the loop can have
const int SCALES = 8;
const int EVEN_STEPS = 7; // the last of the scales: eight even steps of voltage
const int DIVIDE_MOST = 16, LAG_MOST = 16;

int lengthOf(int which);
int formsOf(int which);                       // how many loops there are of that length
int paceOf(int which, int form);              // the pace at which the first loop is read to give this one
int bitAt(int which, int form, long place);   // the loop itself, a one or a nought
int noteAt(int which, int form, long place);  // 0 to 7
bool hitAt(int which, int form, long place, int density); // density in eighths, 1 to 8

enum Kind { SAME, KIN, OTHER, BACKWARDS, HELD };
struct What {
	Kind kind = SAME;
	int period = 1;  // steps before the voice's line comes round
	long round = 1;  // clocks before it does
};
// What a voice is that listens every so many clocks, when the loop is read from a place. (The
// place matters only to a shorter kin: from a few places a kin is one note and no more.)
What whatIs(int which, int form, int divide, int from);
int placeOfStart(int which, float start); // START, 0 to 1 of the way round, as a place

const char* scaleName(int scale);
float noteVolts(int scale, int note); // above the root; for the even steps, from 0 V

struct Controls {
	int length = 3;       // which of the six
	int form = 0;
	float start = 0.f;    // where in the loop RESET goes, 0 to 1 of the way round
	int divide[VOICES] = {1, 2, 4, 3};
	int lag[VOICES] = {0, 0, 0, 0};
	int density[VOICES] = {4, 4, 4, 4};
	bool back = false;
	int gateLength = 1;   // 0 a trigger of 1 ms, 1 half the step, 2 the whole step
};

struct Output {
	bool gate[VOICES] = {};
	int note[VOICES] = {};      // the note of the voice's last hit
	bool sounded[VOICES] = {};  // whether it has hit since RESET
	bool end = false, meet = false, differ = false;
};

class Canon {
public:
	Canon();
	void setRate(float rate);
	void reset();
	void process(const Controls& c, bool clock, Output& out);

	long count() const { return t; }      // clocks since RESET, less those gone back
	bool begun() const { return !pending; }
	// The place in the loop a voice reads when the count is t, with the knobs as they are.
	static int placeAt(const Controls& c, int voice, long t);
	// The count at which the step a voice is in at t began.
	static long stepStart(const Controls& c, int voice, long t);

private:
	float rate = 48000.f;
	long t = 0;
	bool pending = true;
	long sinceClock = -1, period = 0; // in samples; a period of 0 is not yet known
	long lastStep[VOICES] = {};
	int lastDivide[VOICES] = {};
	bool hit[VOICES] = {}, tied[VOICES] = {};
	long gateLeft[VOICES] = {};
	int note[VOICES] = {};
	bool sounded[VOICES] = {};
	long endLeft = 0, meetLeft = 0, differLeft = 0;
	bool meetTied = false, differTied = false;
};

} // namespace ryne
