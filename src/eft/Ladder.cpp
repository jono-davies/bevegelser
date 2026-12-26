// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Ladder.hpp"
#include "../drone/Draen.hpp"
#include <cmath>

namespace eft {

static const float NEARLY = 0.01f; // of an octave: a note this far past FAR is still at it

const char* byName(int by) {
	static const char* const names[NUM_BY] = {"SEMITONES", "SCALE", "CHORD", "HZ"};
	return by >= 0 && by < NUM_BY ? names[by] : "";
}

const char* pastName(int past) {
	static const char* const names[NUM_PAST] = {"Goes on", "Stops there", "Comes back an octave"};
	return past >= 0 && past < NUM_PAST ? names[past] : "";
}

const char* scaleName(int scale) { return scale >= 0 && scale < NUM_SCALES ? draen::scaleName(scale + 1) : ""; }
int numChords() { return draen::NUM_PRESETS; }
const char* chordName(int chord) { return chord >= 0 && chord < draen::NUM_PRESETS ? draen::PRESETS[chord].name : ""; }

float stepHz(float turn) {
	if (!(turn > -1.f))
		turn = -1.f;
	else if (turn > 1.f)
		turn = 1.f;
	return HZ_MOST * turn * turn * turn;
}

Ladder::Ladder() {
	for (int i = 0; i < 12; i++)
		rungs[i] = true;
}

void Ladder::set(const Key& k) {
	const int w = k.by == SCALE ? k.scale : (k.by == CHORD ? k.chord : 0);
	if (k.by == by && w == which && k.root == root)
		return;
	by = k.by;
	which = w;
	root = k.root;
	const int r = ((root % 12) + 12) % 12;
	for (int i = 0; i < 12; i++)
		rungs[i] = false;
	if (by == SCALE && w >= 0 && w < NUM_SCALES) {
		// a note of the scale is one the scale leaves where it is
		for (int i = 0; i < 12; i++) {
			const float v = (float) (r + i) / 12.f;
			rungs[i] = std::fabs(draen::quantise(v, w + 1, r) - v) < 1e-4f;
		}
	}
	else if (by == CHORD && w >= 0 && w < draen::NUM_PRESETS) {
		for (int i = 0; i < draen::SAWS; i++)
			rungs[((draen::PRESETS[w].semis[i] % 12) + 12) % 12] = true;
	}
	else {
		for (int i = 0; i < 12; i++)
			rungs[i] = true;
	}
	count = 0;
	for (int i = 0; i < 12; i++)
		count += rungs[i] ? 1 : 0;
	if (count == 0) {
		rungs[0] = true;
		count = 1;
	}
}

bool Ladder::on(int semis) const {
	const int r = ((root % 12) + 12) % 12;
	return rungs[(((semis - r) % 12) + 12) % 12];
}

int Ladder::nearest(float volts) const {
	const float semis = volts * 12.f;
	const int mid = (int) std::floor(semis + 0.5f);
	for (int d = 0; d <= 12; d++) {
		const int below = mid - d, above = mid + d;
		const bool b = on(below), a = on(above);
		if (b && a)
			return std::fabs(semis - (float) below) <= std::fabs((float) above - semis) + 1e-3f ? below : above;
		if (b)
			return below;
		if (a)
			return above;
	}
	return mid;
}

float Ladder::next(float note, float origin, const Key& k) const {
	if (!std::isfinite(note))
		note = 0.f;
	if (!std::isfinite(origin))
		origin = note;
	if (k.by == HZ)
		return note;
	const float step = std::isfinite(k.step) ? (k.step > 48.f ? 48.f : (k.step < -48.f ? -48.f : k.step)) : 0.f;
	float stay = note, to;
	if (k.by == SEMITONES)
		to = note + step / 12.f;
	else {
		int n = nearest(note);
		stay = (float) n / 12.f;
		int steps = (int) std::floor(step + 0.5f);
		const int dir = steps < 0 ? -1 : 1;
		if (steps < 0)
			steps = -steps;
		for (int i = 0; i < steps; i++) {
			do
				n += dir;
			while (!on(n));
		}
		to = (float) n / 12.f;
	}
	if (k.past == PAST_STOP) {
		if (std::fabs(to - origin) > FAR + NEARLY)
			to = stay;
	}
	else if (k.past == PAST_BACK) {
		for (int i = 0; i < 16 && to - origin > FAR + NEARLY; i++)
			to -= 1.f;
		for (int i = 0; i < 16 && to - origin < -FAR - NEARLY; i++)
			to += 1.f;
	}
	return to > 10.f ? 10.f : (to < -10.f ? -10.f : to);
}

float Ladder::about(const Key& k) const {
	const float step = std::isfinite(k.step) ? (k.step > 48.f ? 48.f : (k.step < -48.f ? -48.f : k.step)) : 0.f;
	if (k.by == SEMITONES)
		return step;
	if (k.by == HZ)
		return 0.f;
	return std::floor(step + 0.5f) * 12.f / (float) (count > 0 ? count : 12);
}

float rung(float note, const Key& k, int count) {
	Ladder l;
	l.set(k);
	const float origin = note;
	for (int i = 0; i < count; i++)
		note = l.next(note, origin, k);
	return note;
}

} // namespace eft
