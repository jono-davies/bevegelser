// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tíd's time. There is always a click, steady, its own or one patched in, and
// a player who hears it and plays along. The player has a beat of its own in
// its head, a place and a tempo, and each beat it hears how far it was from
// the click and mends some of that. What pulls it off is a tempo that wanders,
// a hand that errs, loudness, and the shape of a phrase.
//
// Nothing here draws a series of offsets and adds them to beats, and nothing
// answers to more than one other player: see tid-spec.md, "What is its own".
// No Rack code.
#pragma once
#include <cstdint>

namespace tid {

const int OUTS = 5;
enum Out { BAR, BEAT, EIGHTH, TRIPLET, SIXTEENTH };
const int PLAYERS = 8;
const int MARKS = 32; // beats remembered, for the screen

// TEMPO's knob, 0 to 1, as beats a minute: 20 to 300.
double tempoOf(float knob);
float knobOfTempo(double tempo);

struct Controls {
	bool run = true;
	double tempo = 120.0;  // beats a minute, where the click is Tíd's own
	bool clocked = false;  // a cable at CLOCK
	int pulses = 1;        // pulses to the beat there
	float follow = 0.5f;   // the knob, 0 to 1
	float feel = 0.f;      // -1 behind the beat to 1 ahead of it
	float wander = 0.f;    // 0 to 1
	float loose = 0.f;     // 0 to 1
	float lean = 0.f;      // -1 drags when loud to 1 rushes when loud
	float shape = 0.f;     // 0 to 1
	int phrase = 4;        // bars
	int beats = 4;         // to the bar
	float swing = 0.f;     // 0 even to 1 three to one
	bool swingEases = true;
	int player = 0;        // 0 to PLAYERS - 1
	bool newTake = false;  // a new take each time, from `take`
	uint32_t take = 1;
	bool carryOn = false;  // with a cable at CLOCK and no pulses, go on alone at `tempo`
	int pulseLength = 0;   // 0: 1 ms, 1: 5 ms, 2: half the step
};

struct Input {
	bool clock = false; // a pulse at CLOCK, this sample
	bool reset = false;
	float loud = 0.f;   // the sound at IN, rectified, in volts
};

struct Output {
	bool click = false;
	bool out[OUTS] = {};
	bool reset = false;
	float tempo = 0.f; // how far the player's tempo is from the click's, 1 V a doubling
	float off = 0.f;   // how far the last beat fell from the click: 5 V half a beat late
};

struct Mark {
	float off = 0.f;   // in beats: under 0 is early
	float ratio = 1.f; // the player's tempo over the click's
	bool bar = false;
};

class Player {
public:
	Player();
	void setRate(double rate);
	// As if RUN had just gone on: the next sample it sets out afresh.
	void restart() { wasRun = false; }
	void process(const Controls& c, const Input& in, Output& out);

	bool playing() const { return state == PLAYING; }
	bool waiting() const { return state == WAITING; }
	bool external() const { return source == EXTERNAL; }
	double playerTempo() const { return lastPeriod > 0.0 ? 60.0 / lastPeriod : 0.0; }
	double clickTempo() const { return clickPeriod > 0.0 ? 60.0 / clickPeriod : 0.0; }
	double offSeconds() const { return lastOff * clickPeriod; }
	double offBeats() const { return lastOff; }
	int bar() const { return bars; }           // bars begun since it set out
	int beatInBar() const { return shownBeat; } // 0 for the first
	int phraseBeats() const { return shownPhraseLength; }
	int beatInPhrase() const { return shownPhraseBeat; }
	long beatsPlayed() const { return played; }
	long fired(int o) const { return firedCount[o]; }
	int marks() const { return markCount; }
	const Mark& mark(int back) const { return markRing[((markHead - 1 - back) % MARKS + MARKS) % MARKS]; }

	// FOLLOW's knob as the share of an error taken off the next beat.
	static double followGain(float knob);
	// Where in the beat the off-beat eighth falls: 0.5 is even, 0.75 three to one.
	static double swingAt(float knob, double tempo, bool eases);

private:
	enum State { STOPPED, WAITING, PLAYING };
	enum Source { INTERNAL, EXTERNAL };
	struct Event {
		double time = 0.0;
		double off[OUTS] = {};
		uint8_t mask = 0;
		bool beat = false, bar = false;
		int barPos = 0, phrasePos = 0;
		float fell = 0.f, ratio = 1.f;
	};
	static const int EVENTS = 24;
	static const int PULSES = 32;

	void begin(const Controls& c);
	void startInternal(const Controls& c);
	void takeFirst(const Controls& c);
	void pulse(const Controls& c);
	void toInternal(const Controls& c);
	void halt(State to);
	void decide(const Controls& c);
	void strikeNow(const Controls& c);
	void advanceCounters(const Controls& c);
	void fireClick(const Controls& c);
	void add(const Controls& c, double time, uint8_t mask, double period, bool beat, bool bar, float fell, float ratio);
	void fire(const Event& e);
	void pushMark(float off, float ratio, bool bar);
	double clickAt(long n) const;
	double length(const Controls& c, int o, double period) const;
	double shapeAt(const Controls& c) const;
	double stallAfter(const Controls& c) const;
	void seed(const Controls& c);
	double uniform();
	double tri();
	double gauss();

	double rate = 48000.0;
	long frame = 0;
	double now = 0.0;
	State state = STOPPED;
	Source source = INTERNAL;
	bool wasRun = false, started = false, paced = false;

	// the click
	double clickPeriod = 0.5, clickBeatTime = 0.0, nextClick = 0.5, clickOff = -1.0;
	long clickIndex = 0;
	double pulseTimes[PULSES] = {};
	int pulseHead = 0, pulsesInARow = 0, beatPulse = 0;
	double lastPulse = -1e9, extPeriod = 0.5;
	bool extKnown = false;

	// the player
	long index = 0;        // the beat next to be thought about
	double beatTime = 0.0; // when it is meant to fall
	double base = 0.5, lastPeriod = 0.5, lastBeatFire = 0.0;
	double wanderState = 0.0, creep = 0.0, memory = 1.0 / 32.0, habit[6] = {};
	double loud = 0.0;
	int barBeat = 0, phraseBeat = 0;
	uint32_t rng = 1;

	Event events[EVENTS];
	int eventCount = 0;
	double offTime[OUTS] = {-1.0, -1.0, -1.0, -1.0, -1.0};
	double resetOff = -1.0;
	float tempoVolts = 0.f, offVolts = 0.f;
	double lastOff = 0.0;

	Mark markRing[MARKS];
	int markHead = 0, markCount = 0;
	int bars = 0, shownBeat = 0, shownPhraseBeat = 0, shownPhraseLength = 16;
	long played = 0, firedCount[OUTS] = {};
};

} // namespace tid
