// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Eft's ladder: from the note a sound is, the note its next echo is. A step
// can be a number of semitones, of notes of a scale, of notes of a chord, or
// of Hz (when there is no note to work out). The scales and the chords are
// Dræn's, used as they are. Plain C++11, no Rack code (see
// test/test_eft.cpp). Notes are volts, 1 V/oct with C4 at 0 V.
#pragma once

namespace eft {

enum By { SEMITONES, SCALE, CHORD, HZ, NUM_BY };
const char* byName(int by);

// What an echo does once it is more than FAR octaves from the note it began as.
enum Past { PAST_ON, PAST_STOP, PAST_BACK, NUM_PAST };
const char* pastName(int past);
const float FAR = 2.f;

const int NUM_SCALES = 8;         // Dræn's, without its "off": 0 is chromatic, 1 major
const char* scaleName(int scale);
int numChords();
const char* chordName(int chord);
const float HZ_MOST = 500.f;
float stepHz(float turn);         // -1 to 1: fine near the middle, HZ_MOST at the ends

struct Key {
	int by = SEMITONES;
	int scale = 1;
	int chord = 4;     // the triad
	int root = 0;      // 0 (C) to 11 (B)
	float step = 7.f;  // semitones, notes of the scale, notes of the chord, or Hz
	int past = PAST_ON;
};

struct Ladder {
	bool rungs[12];    // which of the twelve notes over the root are rungs
	int count = 12;
	int by = -1, which = -1, root = -1;

	Ladder();
	void set(const Key& k);
	bool on(int semis) const;       // is this note (in semitones from C4) a rung
	int nearest(float volts) const; // the nearest rung, in semitones from C4; of two as near, the lower
	// The note one step on from `note`, for a sound that began as `origin`.
	float next(float note, float origin, const Key& k) const;
	// About how many semitones a step is, for gaps that are tied to the pitch.
	float about(const Key& k) const;
};

// The note `count` steps on from `note`.
float rung(float note, const Key& k, int count);

} // namespace eft
