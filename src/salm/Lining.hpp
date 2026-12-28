// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Salm's engine: a tune taught a line at a time, a precentor who gives each
// line out, and four parts who sing it back slowly, each at its own pace and
// with its own ornaments. It makes pitches and gates, not sound. Plain C++11,
// no Rack code, so it can be tested on its own (see test/test_salm.cpp).
#pragma once
#include <cstdint>

namespace salm {

const int PARTS = 4;
const int MAX_LINES = 8;   // lines to a tune
const int MAX_NOTES = 32;  // notes to a line
const int MAX_SEGS = 8 * MAX_NOTES;
const int VOWELS = 5;      // the vowels a note can be given: fifths of the way up the VOWEL output

const float LEAST_NOTE = 0.03f, MOST_NOTE = 60.f; // seconds a taught note can last
const float BREATH = 0.4f;       // the least a part's gate stays low between two lines
const float PAUSE = 0.8f;        // from the gates falling to the next line being given out, with PRESS at nothing
const float AFTER = 0.6f;        // with JOIN at nothing, how long after the precentor the parts come in
const float REACH = 0.36f;       // volts: an ornament's note is never further than this from the note it graces

struct Rng {
	uint32_t s = 0x2545f491u;
	void seed(uint32_t v) { s = v ? v : 0x2545f491u; }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	float uniform() { return (next() >> 8) * (1.f / 16777216.f); } // 0 to 1
	float bipolar() { return 2.f * uniform() - 1.f; }
};

struct Note {
	float pitch = 0.f;    // volts, 1 V/oct
	float length = 0.5f;  // seconds from its start to the next note's start; for a line's last note, as long as it sounded
	float sounded = 0.4f; // seconds its gate was high
	float vowel = 0.6f;   // 0 to 1
};

struct Line {
	Note notes[MAX_NOTES];
	int count = 0;
	float seconds() const; // how long it takes to give out
};

struct Tune {
	Line lines[MAX_LINES];
	int count = 0;
	void clear() { count = 0; }
};

// The notes an ornament may use: the pitches that have been added, in every
// octave. A pitch added only once is left out of the gracing, so that a note
// a tune touches in passing does not colour all of it, unless that would
// leave fewer than three to grace with.
struct Scale {
	static const int MOST = 24;
	float classes[MOST]; // each 0 to 1: a pitch less its octave
	int uses[MOST];
	int count = 0;
	void clear() { count = 0; }
	void add(float pitch);
	void add(const Line& line);
	void add(const Tune& tune);
	bool has(float pitch) const;   // one of the pitches added, used or not
	bool usable(int i) const;
	// The scale's next note above or below, if it is within REACH.
	bool above(float pitch, float& note) const;
	bool below(float pitch, float& note) const;
	// The scale's notes strictly between two pitches, in the order met going
	// from the first to the second: the `most` nearest the second. Returns how many.
	int between(float from, float to, float* notes, int most) const;
};

// Hears a tune played in: a note at each rise of the gate (or each change of
// pitch while it is held), a line ended by a trigger or by a rest.
struct Ear {
	Line line;             // the line being heard, and then the one just finished
	bool open = false;     // a line is under way
	bool high = false;
	float since = 0.f;     // seconds since the note in hand began
	float low = 0.f;       // seconds the gate has been low
	float moved = 0.f;     // seconds the pitch has been somewhere else while the gate is held
	bool full = false;     // the line has all the notes it can hold: more are not kept
	// what the last sample brought
	bool noteOn = false;   // a note began
	bool lineDone = false; // `line` is finished
	float pitch = 0.f;     // the note in hand, for passing on
	void reset();
	void idle(bool gate) { open = false; high = gate; noteOn = lineDone = false; } // not listening, but not surprised later by a gate already up
	void process(float volts, bool gate, bool end, float rest, float dt);

private:
	void begin(float volts);
	void finish();
};

enum Ornament { PASS, CUT, TURN, LEAN, ORNAMENTS };

// What a part keeps from line to line: the slow one is always the slow one.
struct Character {
	float pace = 0.f;     // -1 (the quickest) to 1 (the slowest)
	float entry = 0.f;    // 0 (first in) to 1 (last in)
	float habit[ORNAMENTS] = {0.6f, 0.6f, 0.6f, 0.6f}; // how much of each ornament, 0.25 to 1
	float level = 1.f;    // how hard it sings beside the others, 0.85 to 1
};

struct Seg {
	float at = 0.f;       // seconds from the plan's start
	float pitch = 0.f;
	short note = 0;       // which note of the line it belongs to
	signed char grace = 0; // 0: the line's own note; 1: an ornament from above; -1: from below
};

// One part's singing of one line, worked out when the line begins.
struct Plan {
	bool valid = false;
	Seg segs[MAX_SEGS];
	int count = 0;
	int notes = 0;            // notes in the line
	float noteAt[MAX_NOTES];  // when each of the line's notes begins, graces before it counted in
	float vowel[MAX_NOTES];   // each note's vowel
	float lastAt = 0.f;       // when the last note begins
	float total = 0.f;        // lastAt and the last note's own length
	double start = 0.;        // when the plan's time begins
	double enter = 0.;        // when the gate rises
	double fall = 0.;         // when it falls
	double gathered = 0.;     // when every part is on the last note
	double lineFall = 0.;     // when the line is over
	int at = 0;               // the segment being sung
	bool doneSent = false;
	int line = 0;             // which line of the tune (-1: one played in)
};

// Works out a singing. `plain` is the line as it was taught, only slower:
// no pace of its own, no ornaments.
void makePlan(Plan& plan, const Line& line, const Scale& scale, const Character& who,
              float stretch, float drift, float grace, Rng& rng, bool plain = false);

struct Controls {
	// the tune, played in
	float pitch = 0.f;
	bool gate = false;
	bool end = false;     // a trigger this sample: the line ends here
	bool learn = false;
	bool sing = false;
	bool reset = false;   // a trigger this sample
	bool fresh = false;   // a trigger this sample: new characters
	float stretch = 3.f;  // 1 to 8
	float drift = 0.12f;  // 0 to 0.4
	float grace = 0.33f;  // 0 to 1
	float join = 0.5f;    // 0 to 1
	float press = 0.f;    // 0 to 1
	float hold = 1.5f;    // seconds
	float rest = 0.8f;    // seconds
	int low = 2;          // parts an octave under: 0, 1 or 2
	bool opening = true;  // the first two lines of the first verse are joined, not given out
};

enum State { IDLE, LEARNING, GIVING, SINGING, GATHERED };

struct Output {
	float partPitch[PARTS] = {};
	float partGate[PARTS] = {};  // volts, 0 to 10: how hard
	float prePitch = 0.f;
	bool preGate = false;
	float vowel = 0.f;           // volts, 0 to 10
	bool line = false;           // the parts are singing
	bool done = false;           // this sample: a line is over
	bool verse = false;          // this sample: the tune begins
	// for the screen
	int state = IDLE;
	int lineIndex = -1;          // the line on show; -1: one played in, or none
	int verseCount = 0;          // verses begun
	float partWhere[PARTS] = {}; // 0 to 1 through the line
	int partGrace[PARTS] = {};   // 1, 0 or -1
	bool partOn[PARTS] = {};
	float preWhere = 0.f;
	bool preOn = false;
};

class Lining {
public:
	Tune tune;
	Scale scale;                  // of the tune and of whatever line is being answered
	Character who[PARTS];
	Rng rng;
	Line shown;                   // the line on the screen
	Lining();
	void setRate(float sampleRate);
	void reset();                 // stop, and forget what is in hand; the tune and the characters stay
	void drawCharacters();
	void tuneChanged();           // after the tune is set from outside
	void process(const Controls& c, Output& out);
	bool singing() const { return active; }
	// What is being played in: the line so far, while one is under way.
	bool hearing() const { return ear.open; }
	const Line& heardSoFar() const { return ear.line; }
	int linesKept() const { return tune.count; }

private:
	float dt = 1.f / 48000.f;
	double now = 0.;
	Ear ear;
	bool wasLearn = false, wasSing = false;
	bool clearOnNote = false;
	// the psalm
	bool active = false;          // going through the tune
	bool stopping = false;        // SING is off: the line in hand is the last
	int lineIx = 0, verseNo = 0, versesBegun = 0;
	bool verseFlag = false;
	double nextAt = 0.;           // when the next line begins; below 0: none
	// the precentor: giving a line out at the pace it was taught, or, in the opening, singing with the parts
	bool giving = false;
	double giveStart = 0.;
	Line given;
	int giveNote = 0;
	float giveNoteAt = 0.f;
	Plan pre;
	float prePitch = 0.f;
	// the parts
	Plan cur[PARTS], next[PARTS];
	float partPitch[PARTS] = {};
	double lastFall[PARTS];
	int shownIndex = -1;
	float vowelOut = 0.6f;
	bool heard = false;           // a note has been played in, so there is a pitch to pass on

	void keep(const Line& line);
	void beginLine(const Controls& c);
	// Sets the four parts to sing `line`. `givenEnd` is when the precentor finishes giving it out.
	void answer(const Line& line, int index, double givenEnd, const Controls& c, bool opening, int openingLine);
	void stopNow();
};

// The tunes that come with it. `which` from 0; false if there is none.
int builtInCount();
const char* builtInName(int which);
bool builtIn(int which, Tune& tune);

} // namespace salm
