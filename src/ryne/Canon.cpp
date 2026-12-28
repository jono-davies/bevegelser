// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Canon.hpp"
#include <algorithm>
#include <cmath>

namespace ryne {

namespace {

inline long floorDiv(long a, long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
inline int wrap(long a, int p) {
	const long m = a % p;
	return (int) (m < 0 ? m + p : m);
}
inline int gcd(int a, int b) {
	while (b) {
		const int r = a % b;
		a = b;
		b = r;
	}
	return a;
}

// For each length: which bits of the register feed it, and which of the loop's kin go to make a
// place's note and thin its hits. The kin were chosen, of all there are, for the most even use of
// the eight notes and the most even eighths of density.
struct Recipe {
	int bits, feedback, noteKin[2], hitKin[2];
};
const Recipe RECIPES[LENGTHS] = {
	{3, 0x03, {3, 3}, {3, 3}},
	{4, 0x03, {3, 7}, {7, 5}},
	{5, 0x05, {3, 5}, {7, 11}},
	{6, 0x03, {3, 31}, {5, 15}},
	{7, 0x03, {3, 9}, {5, 31}},
	{8, 0x1d, {19, 61}, {23, 31}},
};

struct Loop {
	int length = 0, forms = 0;
	int pace[18] = {};
	unsigned char bit[MOST] = {}, note[MOST] = {}, thin[MOST] = {};
};

struct Tables {
	Loop loop[LENGTHS];
	Tables() {
		for (int w = 0; w < LENGTHS; w++) {
			const Recipe& r = RECIPES[w];
			Loop& l = loop[w];
			const int P = (1 << r.bits) - 1;
			l.length = P;
			// run the register once round
			unsigned char raw[MOST];
			unsigned s = 1;
			for (int i = 0; i < P; i++) {
				raw[i] = (unsigned char) (s & 1u);
				unsigned x = s & (unsigned) r.feedback, parity = 0;
				while (x) {
					parity ^= x & 1u;
					x >>= 1;
				}
				s = (s >> 1) | (parity << (r.bits - 1));
			}
			// the one place from which every second step is every step
			int from = 0;
			for (int k = 0; k < P; k++) {
				bool same = true;
				for (int p = 0; p < P && same; p++)
					same = raw[(k + 2 * p) % P] == raw[(k + p) % P];
				if (same) {
					from = k;
					break;
				}
			}
			for (int p = 0; p < P; p++)
				l.bit[p] = raw[(from + p) % P];
			for (int p = 0; p < P; p++) {
				l.note[p] = (unsigned char) (l.bit[p] + 2 * l.bit[(r.noteKin[0] * p) % P] + 4 * l.bit[(r.noteKin[1] * p) % P]);
				l.thin[p] = (unsigned char) (4 * (1 - l.bit[p]) + 2 * l.bit[(r.hitKin[0] * p) % P] + l.bit[(r.hitKin[1] * p) % P]);
			}
			// the paces that give another loop of the full length, one from each family of doublings
			bool seen[MOST + 1] = {};
			for (int d = 1; d < P; d++) {
				if (seen[d])
					continue;
				int x = d;
				while (!seen[x]) {
					seen[x] = true;
					x = (2 * x) % P;
				}
				if (gcd(d, P) == 1 && l.forms < 18)
					l.pace[l.forms++] = d;
			}
		}
	}
};

const Tables& tables() {
	static const Tables t;
	return t;
}

inline int which_(int which) { return std::max(0, std::min(LENGTHS - 1, which)); }
inline const Loop& loopOf(int which) { return tables().loop[which_(which)]; }
inline int spot(const Loop& l, int form, long place) {
	form = std::max(0, std::min(l.forms - 1, form));
	return wrap((long) l.pace[form] * (long) wrap(place, l.length), l.length);
}

const int SCALE_LENGTH[SCALES - 1] = {7, 7, 5, 5, 7, 6, 2};
const int SCALE_NOTES[SCALES - 1][7] = {
	{0, 2, 4, 5, 7, 9, 11}, // major
	{0, 2, 3, 5, 7, 8, 10}, // minor
	{0, 2, 4, 7, 9},        // major pentatonic
	{0, 3, 5, 7, 10},       // minor pentatonic
	{0, 2, 3, 5, 7, 9, 10}, // Dorian
	{0, 2, 4, 6, 8, 10},    // whole tone
	{0, 7},                 // fifths and octaves
};

} // namespace

int lengthOf(int which) { return loopOf(which).length; }
int formsOf(int which) { return loopOf(which).forms; }
int paceOf(int which, int form) {
	const Loop& l = loopOf(which);
	return l.pace[std::max(0, std::min(l.forms - 1, form))];
}
int bitAt(int which, int form, long place) {
	const Loop& l = loopOf(which);
	return l.bit[spot(l, form, place)];
}
int noteAt(int which, int form, long place) {
	const Loop& l = loopOf(which);
	return l.note[spot(l, form, place)];
}
bool hitAt(int which, int form, long place, int density) {
	const Loop& l = loopOf(which);
	return l.thin[spot(l, form, place)] < std::max(1, std::min(8, density));
}

int placeOfStart(int which, float start) {
	const int P = lengthOf(which);
	if (!(start == start))
		start = 0.f;
	start -= std::floor(start);
	return std::min(P - 1, (int) (start * (float) P));
}

What whatIs(int which, int form, int divide, int from) {
	const Loop& l = loopOf(which);
	const int P = l.length, bits = RECIPES[which_(which)].bits;
	const int d = std::max(1, std::min(DIVIDE_MOST, divide));
	What w;
	const int r = d % P;
	w.period = r == 0 ? 1 : P / gcd(r, P);
	w.round = (long) d * w.period;
	if (r == 0) {
		w.kind = HELD;
		return w;
	}
	int x = 1;
	for (int i = 0; i < bits; i++) {
		if (r == x) {
			w.kind = SAME;
			return w;
		}
		if (r == P - x) {
			w.kind = BACKWARDS;
			return w;
		}
		x = (2 * x) % P;
	}
	if (w.period == P) {
		w.kind = OTHER;
		return w;
	}
	// a shorter kin: how long it truly is from this place (the loop of 7 in the 63, read from the
	// loop's own beginning, is one note)
	w.kind = KIN;
	const int most = w.period;
	for (int q = 1; q <= most; q++) {
		if (most % q)
			continue;
		bool same = true;
		for (int u = 0; u < most && same; u++) {
			const int a = spot(l, form, (long) d * u + from), b = spot(l, form, (long) d * (u + q) + from);
			same = l.note[a] == l.note[b] && l.thin[a] == l.thin[b];
		}
		if (same) {
			w.period = q;
			break;
		}
	}
	w.round = (long) d * w.period;
	if (w.period == 1)
		w.kind = HELD;
	return w;
}

const char* scaleName(int scale) {
	static const char* const NAMES[SCALES] = {"major", "minor", "major pentatonic", "minor pentatonic", "Dorian", "whole tone", "fifths and octaves", "eight even steps"};
	return NAMES[std::max(0, std::min(SCALES - 1, scale))];
}

float noteVolts(int scale, int note) {
	scale = std::max(0, std::min(SCALES - 1, scale));
	note = std::max(0, std::min(LEVELS - 1, note));
	if (scale == EVEN_STEPS)
		return 1.25f * (float) note;
	const int length = SCALE_LENGTH[scale];
	return (float) (note / length) + (float) SCALE_NOTES[scale][note % length] / 12.f;
}

Canon::Canon() { reset(); }

void Canon::setRate(float r) {
	if (r > 0.f)
		rate = r;
}

void Canon::reset() {
	t = 0;
	pending = true;
	for (int v = 0; v < VOICES; v++) {
		hit[v] = tied[v] = false;
		gateLeft[v] = 0;
		lastStep[v] = 0;
		lastDivide[v] = 0;
	}
	// (the note of each voice's last hit is kept, so that a pitch does not jump at RESET)
	endLeft = meetLeft = differLeft = 0;
	meetTied = differTied = false;
}

int Canon::placeAt(const Controls& c, int voice, long count) {
	const int P = lengthOf(c.length);
	const long d = std::max(1, std::min(DIVIDE_MOST, c.divide[voice]));
	const long lag = std::max(0, std::min(LAG_MOST, c.lag[voice]));
	return wrap(d * (floorDiv(count, d) - lag) + placeOfStart(c.length, c.start), P);
}

long Canon::stepStart(const Controls& c, int voice, long count) {
	const long d = std::max(1, std::min(DIVIDE_MOST, c.divide[voice]));
	return d * floorDiv(count, d);
}

void Canon::process(const Controls& c, bool clock, Output& out) {
	if (sinceClock >= 0 && sinceClock < (long) (rate * 30.f))
		sinceClock++;
	for (int v = 0; v < VOICES; v++)
		if (gateLeft[v] > 0)
			gateLeft[v]--;
	if (endLeft > 0)
		endLeft--;
	if (meetLeft > 0)
		meetLeft--;
	if (differLeft > 0)
		differLeft--;

	if (clock) {
		const bool first = pending;
		if (pending)
			pending = false;
		else
			t += c.back ? -1 : 1;
		if (sinceClock > 0 && !first)
			period = sinceClock;
		sinceClock = 0;

		const long ms = std::max(1L, (long) (0.001f * rate + 0.5f));
		const int mode = std::max(0, std::min(2, c.gateLength));
		// (until two clocks have come, how long a step is is not known: a short gate)
		const long clockLong = period > 0 ? period : 5 * ms;
		const int P = lengthOf(c.length);

		for (int v = 0; v < VOICES; v++) {
			const int d = std::max(1, std::min(DIVIDE_MOST, c.divide[v]));
			const long step = floorDiv(t, d);
			if (!first && step == lastStep[v] && d == lastDivide[v])
				continue;
			lastStep[v] = step;
			lastDivide[v] = d;
			const int place = placeAt(c, v, t);
			hit[v] = hitAt(c.length, c.form, place, c.density[v]);
			tied[v] = false;
			if (hit[v]) {
				note[v] = noteAt(c.length, c.form, place);
				sounded[v] = true;
				if (mode == 2)
					tied[v] = true;
				else
					gateLeft[v] = mode == 0 ? ms : std::max(ms, period > 0 ? (clockLong * d) / 2 : clockLong);
			}
			else
				gateLeft[v] = 0;
		}

		if (!first && wrap(t, P) == 0)
			endLeft = ms;
		const bool meet = hit[0] && hit[1] && hit[2] && hit[3];
		const bool differ = hit[0] != hit[1];
		meetTied = meet && mode == 2;
		differTied = differ && mode == 2;
		meetLeft = meet && mode != 2 ? (mode == 0 ? ms : std::max(ms, period > 0 ? clockLong / 2 : clockLong)) : 0;
		differLeft = differ && mode != 2 ? (mode == 0 ? ms : std::max(ms, period > 0 ? clockLong / 2 : clockLong)) : 0;
	}

	for (int v = 0; v < VOICES; v++) {
		out.gate[v] = tied[v] || gateLeft[v] > 0;
		out.note[v] = note[v];
		out.sounded[v] = sounded[v];
	}
	out.end = endLeft > 0;
	out.meet = meetTied || meetLeft > 0;
	out.differ = differTied || differLeft > 0;
}

} // namespace ryne
