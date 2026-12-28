// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Belhring's ringing: methods read from place notation, a ringer that goes
// from row to row by them and takes the conductor's calls, a record of the
// rows rung so that it can say whether the ringing is true, and a band that
// strikes a bell at each pulse of a clock. No Rack code.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace belhring {

const int MOST = 8, LEAST = 4;   // bells
const int HISTORY = 12;          // rows kept for the screen
const int SCALES = 7;
const float PACE_LEAST = 30.f, PACE_MOST = 1200.f; // blows a minute

// One change: which neighbouring places change over. Bit i is places i and i+1, counted from 0.
struct Change {
	uint8_t swaps = 0;
};

// A place where a call can be made: at so many changes into the lead (the lead's length for the lead end), a
// bob or a single puts its changes in place of the last ones before it.
struct CallPoint {
	int at = 0;
	std::vector<Change> bob, single;
};

struct Method {
	std::string name;
	int stage = 0; // how many bells it moves
	std::vector<Change> lead;
	std::vector<CallPoint> points;
	bool valid() const { return stage >= 3 && !lead.empty(); }
};

// Place notation, as ringers write it: x or - for every pair changing over, figures for the places made, a dot
// between changes, a comma between halves that are each read forwards and then back. False if it is not that.
bool readNotation(const std::string& text, int stage, std::vector<Change>& out);
// A method from its notation and its calls. The calls are "at:bob:single" for each place a call can be made,
// with ; between them; at 0 is the lead end; a call left empty is one the method does not have.
bool makeMethod(const std::string& name, int stage, const std::string& notation, const std::string& calls, Method& out);
// A method typed in: its calls are at the lead end. An empty call is one it does not have.
bool makeTyped(const std::string& name, int stage, const std::string& notation, const std::string& bob, const std::string& single, Method& out);

int builtinCount(int stage);                  // the methods built in for so many bells
const char* builtinName(int stage, int index);
const char* builtinNotation(int stage, int index);
bool builtin(int stage, int index, Method& out);

const char* scaleName(int scale);
float scaleVolts(int scale, int degree);       // so many notes up the scale, in volts
float paceOf(float knob);                      // 0..1 to blows a minute
long extentOf(int stage);                      // how many rows there can be

// What a pulse brings: a bell to strike, or a rest.
struct Blow {
	int bell = -1;        // 0 the treble; -1 for the rest of an open handstroke lead
	int place = 0;        // where in the row it strikes, from 0
	bool rowStart = false, leadStart = false, cameRound = false, hand = false;
};

class Ringer {
public:
	Ringer();
	void reset(int bells, bool cover); // in rounds, at the head of a lead
	void setMethod(const Method& m);   // taken up at the next lead end; ignored if it is for another number of bells
	void setCalling(const std::string& calling); // p, b and s, one for each place a call can be made, rung round
	void call(int which);              // 1 a bob, 2 a single: made at the next place a call can be
	void swap(int place);              // the bells in this place and the next change over at the next handstroke, if standing
	Blow next(bool go, bool gapOpen);  // one pulse

	int bells() const { return n; }
	int stage() const { return m; }
	const uint8_t* row() const { return now; }
	int placeOf(int bell) const;
	int blowsStruck() const { return blow; }   // of the row being rung
	bool handstroke() const { return hand; }
	bool isTrue() const { return truth; }
	long rung() const { return rungRows; }     // rows since it was last where it started
	long lastTouch() const { return lastRows; } // how many rows the touch before this one was
	long extent() const { return extentOf(m); }
	int leadNumber() const { return leads; }
	int leadPlace() const { return leadPos; }
	int leadLength() const { return (int) method.lead.size(); }
	int armed() const { return armedCall; }    // 0, 1 a bob, 2 a single
	bool swapArmed() const { return armedSwap >= 0; }
	bool takesCalls() const { return !method.points.empty(); }
	int calling() const { return activeCall; } // the call being made now
	bool standing() const { return stood; }
	const std::string& methodName() const { return method.name; }
	const std::string& nextName() const { return pendingName; }
	// the rows for the screen: 0 is the row being rung, 1 the one before it
	int historyCount() const { return histCount; }
	const uint8_t* historyRow(int back) const;
	bool historyHand(int back) const;

private:
	int n = 6, m = 6;
	uint8_t now[MOST] = {}, home[MOST] = {};
	int blow = 0;
	bool hand = false, rested = false, stood = true;
	Method method, pending;
	bool hasPending = false;
	std::string pendingName;
	int leadPos = 0, leads = 0;
	long changes = 0, rungRows = 0, lastRows = 0;
	bool truth = true, leadFlag = true, roundFlag = false;
	int armedCall = 0, activeCall = 0, activeFrom = 0, activeTo = 0, armedSwap = -1;
	std::vector<Change> activeChanges;
	std::string callingText;
	size_t callingAt = 0;
	std::vector<uint8_t> record;
	uint8_t hist[HISTORY][MOST] = {};
	bool histHandFlag[HISTORY] = {};
	int histHead = 0, histCount = 0;

	void startRow(bool go);
	void apply(Change c);
	long rank() const;
	bool seen(long r) const { return (record[(size_t) (r >> 3)] >> (r & 7)) & 1; }
	void mark(long r) { record[(size_t) (r >> 3)] |= (uint8_t) (1 << (r & 7)); }
	void beginTouch();
	void remember();
};

struct Controls {
	int bells = 6;
	bool cover = false, go = false, gapOpen = false;
	bool clocked = false;   // a pulse at the clock is a blow; with none it keeps its own time
	float pace = 240.f;     // blows a minute with no clock
	float gate = 0.5f;      // how much of a blow the gate is high: 1 is tied
	float strike = 0.f;     // how unevenly the band strikes
	int watch = 0;          // the bell whose place is at PATH, 0 the treble
	float tune = -1.f;      // the tenor's note in volts
	int scale = 0;
	float voct = 0.f;       // added to every bell
	int ringChannels = 0;   // a cable of the bells' own notes, the treble first
	float ring[16] = {};
};

struct Input {
	bool clock = false, reset = false, bob = false, single = false, swap = false; // true for the one sample
	int place = 0;          // the pair SWAP changes over: this place and the next
};

struct Output {
	float voct = 0.f, path = 0.f;
	bool gate = false, row = false, lead = false, rounds = false, hand = false, isTrue = true;
	bool bell[MOST] = {};
	bool cameRound = false; // true for the one sample it comes back to where it began
	int struck = -1;        // the bell struck on this sample, or -1
};

class Band {
public:
	Band();
	void setRate(float sampleRate);
	void reset(uint32_t seed);            // in rounds; each ringer's habits drawn afresh
	void setMethod(const Method& m);      // for when the bells are that many
	void setCalling(const std::string& calling) { ringer.setCalling(calling); }
	void process(const Controls& c, const Input& in, Output& out);
	const Ringer& ring() const { return ringer; }
	float noteOf(const Controls& c, int bell) const;
	float periodNow() const { return period; }

private:
	Ringer ringer;
	float rate = 48000.f;
	uint32_t rng = 1;
	int bells = 0;
	bool cover = false;
	Method wanted;
	bool wantedNew = false;
	float phase = 0.f, period = 12000.f;
	long sincePulse = 0;
	bool pulsed = false, paced = false;
	// the blow waiting to be struck
	Blow waiting;
	bool isWaiting = false;
	float waitLeft = 0.f;
	// what is sounding
	float voct = 0.f, path = 0.f;
	float gateLeft = 0.f, gateLow = 0.f;
	bool tied = false, hand = false;
	float bellLeft[MOST] = {}, rowLeft = 0.f, leadLeft = 0.f, roundsLeft = 0.f;
	float habit[MOST][2] = {};

	float chance();
	void strike(const Controls& c, const Blow& b, Output& out);
};

} // namespace belhring
