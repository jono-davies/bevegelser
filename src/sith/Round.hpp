// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Síð's round: a melody in which every move from one note to another is made
// once, and once only, before it comes round. No Rack dependencies.
#pragma once

namespace sith {

const int MOST_NOTES = 12;
const int MOST_STEPS = MOST_NOTES * MOST_NOTES * MOST_NOTES;
const int SCALES = 9;

struct Plan {
	int count = 7;          // how many notes, 2 to MOST_NOTES, lowest first
	int home = 0;           // which of them the round starts from and comes back to
	int reach = 2;          // the furthest a move may go, in notes; count - 1 is every move
	int first = 1;          // the size of move spent first; the others follow, nearest in size first
	int phrase = 6;         // about how many notes before it turns for home; 0 is never
	bool downFirst = false; // of two moves the same size, the one down is spent before the one up
	bool repeats = false;   // a note to itself is a move too
	int depth = 2;          // 2: every move once. 3: every run of three notes once, and REACH is not read
	bool operator==(const Plan& o) const {
		return count == o.count && home == o.home && reach == o.reach && first == o.first && phrase == o.phrase
			&& downFirst == o.downFirst && repeats == o.repeats && depth == o.depth;
	}
};

struct Round {
	int length = 0;
	unsigned char note[MOST_STEPS];
};

// The round a plan gives. The same plan gives the same round.
void make(const Plan& plan, Round& round);

const char* scaleName(int scale);
// The i-th note of a scale going up from its root, in semitones; below 0 it goes down under the root.
int scaleNote(int scale, int i);

} // namespace sith
