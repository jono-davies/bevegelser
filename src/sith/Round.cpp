// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Round.hpp"
#include <algorithm>
#include <cstdlib>

namespace sith {

namespace {
const int SCALE_LEN[SCALES] = {7, 7, 7, 5, 5, 7, 6, 4, 4};
const int SCALE[SCALES][7] = {
	{0, 2, 4, 5, 7, 9, 11}, // major
	{0, 2, 3, 5, 7, 8, 10}, // minor
	{0, 2, 3, 5, 7, 9, 10}, // dorian
	{0, 2, 4, 7, 9},        // major pentatonic
	{0, 3, 5, 7, 10},       // minor pentatonic
	{0, 2, 3, 5, 7, 8, 11}, // harmonic minor
	{0, 2, 4, 6, 8, 10},    // whole tone
	{0, 4, 7, 11},          // major seventh chord
	{0, 3, 7, 10},          // minor seventh chord
};
const char* const SCALE_NAME[SCALES] = {"MAJOR", "MINOR", "DORIAN", "MAJOR PENTATONIC", "MINOR PENTATONIC", "HARMONIC MINOR", "WHOLE TONE", "MAJOR SEVENTH", "MINOR SEVENTH"};

// The graph walked: a node is a note (depth 2) or a pair of notes (depth 3), and an exit is a move.
const int MOST_NODES = MOST_NOTES * MOST_NOTES;
struct Graph {
	int nodes = 0;
	int exits[MOST_NODES];                 // how many
	short to[MOST_NODES][MOST_NOTES];      // where each goes, in the order they are to be spent
	unsigned char note[MOST_NODES][MOST_NOTES]; // the note each lands on
	bool used[MOST_NODES][MOST_NOTES];
	int kept[MOST_NODES];                  // the exit kept till last, which leads back toward the start; -1 at the start
};

inline int clampi(int a, int lo, int hi) { return a < lo ? lo : (a > hi ? hi : a); }
} // namespace

const char* scaleName(int scale) { return SCALE_NAME[clampi(scale, 0, SCALES - 1)]; }
int scaleNote(int scale, int i) {
	scale = clampi(scale, 0, SCALES - 1);
	const int n = SCALE_LEN[scale];
	const int octave = i >= 0 ? i / n : -((n - 1 - i) / n);
	return SCALE[scale][i - octave * n] + 12 * octave;
}

void make(const Plan& asked, Round& round) {
	Plan p = asked;
	p.count = clampi(p.count, 2, MOST_NOTES);
	p.home = clampi(p.home, 0, p.count - 1);
	p.depth = p.depth == 3 ? 3 : 2;
	p.reach = p.depth == 3 ? p.count - 1 : clampi(p.reach, 1, p.count - 1);
	p.first = clampi(p.first, 1, p.count - 1);
	const int k = p.count;
	Graph g; // about 8 kB
	auto allowed = [&](int a, int b) { return a == b ? p.repeats : std::abs(a - b) <= p.reach; };
	// how soon a move is spent: the size nearest FIRST first, then the smaller, then up or down as asked
	auto rank = [&](int a, int b) {
		const int size = std::abs(a - b);
		return (std::abs(size - p.first) * 2 + (size > p.first ? 1 : 0)) * 2 + ((b < a) != p.downFirst ? 1 : 0);
	};

	int start = 0;
	if (p.depth == 2) {
		g.nodes = k;
		for (int a = 0; a < k; a++) {
			g.exits[a] = 0;
			for (int b = 0; b < k; b++)
				if (allowed(a, b)) {
					g.to[a][g.exits[a]] = (short) b;
					g.note[a][g.exits[a]++] = (unsigned char) b;
				}
		}
		start = p.home;
	}
	else {
		g.nodes = k * k;
		for (int a = 0; a < k; a++)
			for (int b = 0; b < k; b++) {
				const int n = a * k + b;
				g.exits[n] = 0;
				if (!allowed(a, b))
					continue;
				for (int c = 0; c < k; c++)
					if (allowed(b, c)) {
						g.to[n][g.exits[n]] = (short) (b * k + c);
						g.note[n][g.exits[n]++] = (unsigned char) c;
					}
			}
		// it starts having just come home from the nearest note
		const int from = p.repeats ? p.home : (p.home > 0 ? p.home - 1 : 1);
		start = from * k + p.home;
	}
	for (int n = 0; n < g.nodes; n++) {
		const int a = p.depth == 2 ? n : n % k;
		// insertion sort of the exits by rank
		for (int i = 1; i < g.exits[n]; i++)
			for (int j = i; j > 0 && rank(a, g.note[n][j]) < rank(a, g.note[n][j - 1]); j--) {
				std::swap(g.to[n][j], g.to[n][j - 1]);
				std::swap(g.note[n][j], g.note[n][j - 1]);
			}
		for (int i = 0; i < g.exits[n]; i++)
			g.used[n][i] = false;
		g.kept[n] = -1;
	}
	// The exit each node keeps till last. If every node but the start keeps one, and following the kept
	// exits from any node leads to the start, then a walk that spends any other exit first spends them all.
	if (p.depth == 2) {
		for (int a = 0; a < k; a++) {
			if (a == p.home)
				continue;
			const int toward = a > p.home ? a - 1 : a + 1; // a step toward home
			for (int i = 0; i < g.exits[a]; i++)
				if (g.to[a][i] == toward)
					g.kept[a] = i;
		}
	}
	else {
		// breadth first from the start, backwards along the exits
		short queue[MOST_NODES];
		bool seen[MOST_NODES];
		for (int n = 0; n < g.nodes; n++)
			seen[n] = false;
		int head = 0, tail = 0;
		queue[tail++] = (short) start;
		seen[start] = true;
		while (head < tail) {
			const int at = queue[head++];
			for (int n = 0; n < g.nodes; n++) {
				if (seen[n])
					continue;
				for (int i = 0; i < g.exits[n]; i++)
					if (g.to[n][i] == at) {
						g.kept[n] = i;
						seen[n] = true;
						queue[tail++] = (short) n;
						break;
					}
			}
		}
	}

	// the walk
	round.length = 0;
	int at = start, sincePhrase = 1;
	while (round.length < MOST_STEPS) {
		round.note[round.length++] = (unsigned char) (p.depth == 2 ? at : at % k);
		// Which exit: with the phrase long enough, home if it can be had; before that, anywhere but home.
		const bool turn = p.depth == 2 && p.phrase > 0 && sincePhrase >= p.phrase;
		int pick = -1, fallback = -1;
		for (int i = 0; i < g.exits[at]; i++) {
			if (g.used[at][i] || i == g.kept[at])
				continue;
			const bool goesHome = p.depth == 2 && g.to[at][i] == p.home && at != p.home;
			if (turn && goesHome) {
				pick = i;
				break;
			}
			if (!turn && goesHome && p.phrase > 0) {
				if (fallback < 0)
					fallback = i;
				continue;
			}
			if (pick < 0)
				pick = i;
			if (!turn)
				break;
		}
		if (pick < 0)
			pick = fallback;
		if (pick < 0 && g.kept[at] >= 0 && !g.used[at][g.kept[at]])
			pick = g.kept[at];
		if (pick < 0) {
			round.length--; // back at the start with nothing left: the round begins again from here
			break;
		}
		g.used[at][pick] = true;
		at = g.to[at][pick];
		const int note = p.depth == 2 ? at : at % k;
		sincePhrase = note == p.home ? 1 : sincePhrase + 1;
	}
}

} // namespace sith
