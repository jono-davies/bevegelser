// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Chain.hpp"
#include <algorithm>
#include <cmath>

namespace sweng {

namespace {
const float PI = 3.14159265f;
// The slowest swing of four weights hung in a row from a led end, against one weight on one spring.
const float SLOWEST = 0.3473f; // 2 sin(pi / 18)
const float THROW = 1.176f;
const float SET[SETS][FILTERS - 1] = {
	{3.f, 3.f, 3.f, 3.f},           // minor thirds
	{3.f, 4.f, 5.f, 3.f},           // a minor chord
	{4.f, 3.f, 5.f, 4.f},           // a major chord
	{4.f, 4.f, 4.f, 4.f},           // major thirds
	{5.f, 5.f, 5.f, 5.f},           // fourths
	{7.f, 5.f, 7.f, 5.f},           // fifths and octaves
	{12.f, 7.02f, 4.98f, 3.86f},    // the harmonics, first to fifth
	{7.f, 7.f, 7.f, 7.f},           // fifths
	{12.f, 12.f, 12.f, 12.f},       // octaves
};
const char* const SET_NAME[SETS] = {"MINOR THIRDS", "MINOR CHORD", "MAJOR CHORD", "MAJOR THIRDS", "FOURTHS", "FIFTHS AND OCTAVES", "HARMONICS", "FIFTHS", "OCTAVES"};
const float BEATS[8] = {8.f, 4.f, 2.f, 1.f, 0.5f, 1.f / 3.f, 0.25f, 0.125f}; // beats to a swing
const float PAN[FILTERS] = {0.f, -0.7f, 0.7f, -0.35f, 0.35f};

float clampf(float a, float lo, float hi) { return a < lo ? lo : (a > hi ? hi : a); }
} // namespace

const float* setOf(int which) { return SET[std::max(0, std::min(SETS - 1, which))]; }
const char* setName(int which) { return SET_NAME[std::max(0, std::min(SETS - 1, which))]; }
int setFor(float span) { return std::max(0, std::min(SETS - 1, (int) (clampf(span, 0.f, 1.f) * (float) SETS))); }

float swingHz(const Knobs& k) {
	const float pace = clampf(k.pace, 0.f, 1.f);
	if (k.beat > 0.f)
		return clampf(1.f / (k.beat * BEATS[std::min(7, (int) (pace * 7.999f))]), 0.02f, 60.f);
	return 0.1f * std::pow(500.f, pace);
}

float dampOf(float damp) { return 0.01f * std::pow(150.f, clampf(damp, 0.f, 1.f)); }

void Chain::setRate(float r) {
	rate = r;
	reset();
}

void Chain::reset() {
	for (int i = 0; i < FILTERS; i++) {
		x[i] = v[i] = 0.f;
		s1[i] = s2[i] = 0.f;
		g[i] = 0.01f;
		level[i] = 0.f;
	}
	placed = false;
	env = 0.f;
	tick = 0;
}

void Chain::process(float in, float side, const Knobs& k, bool strike, Heard& heard) {
	const float dt = 1.f / rate;
	if (!std::isfinite(in))
		in = 0.f;
	in = clampf(in, -24.f, 24.f);
	if (!std::isfinite(side))
		side = 0.f;

	// the sound's loudness leans on the first filter
	const float loud = std::min(1.5f, std::fabs(side) * 0.2f);
	env += (loud > env ? 1.f - std::exp(-dt / 0.005f) : 1.f - std::exp(-dt / 0.15f)) * (loud - env);
	const float shift = clampf(k.shift, -10.f, 10.f);
	float lead = clampf(k.lead, -8.f, 8.f);
	if (k.notes)
		lead = std::floor(lead * 12.f + 0.5f) / 12.f;
	lead += clampf(k.push, -1.f, 1.f) * 4.f * env;

	// where each would rest
	rest[0] = lead;
	if (k.notes) {
		const float* set = setOf(setFor(k.span));
		for (int i = 1; i < FILTERS; i++)
			rest[i] = rest[i - 1] + set[i - 1] / 12.f;
	}
	else {
		const float step = 2.f * clampf(k.span, 0.f, 1.f);
		for (int i = 1; i < FILTERS; i++)
			rest[i] = rest[i - 1] + step;
	}
	if (!placed) {
		placed = true;
		for (int i = 0; i < FILTERS; i++)
			x[i] = rest[i];
	}

	// the row: the first is led, each of the rest is pulled by the one before and the one after
	const float w1 = 2.f * PI * swingHz(k);
	const float w0 = w1 / SLOWEST;
	const float drag = 2.f * dampOf(k.damp) * w1;
	if (strike) {
		// a blow's speed, such that with DAMP at the bottom the far filter is thrown as far as the knob says
		const float far = clampf(k.strike, -1.f, 1.f) * 3.f * THROW * w1;
		for (int i = 1; i < FILTERS; i++)
			v[i] += far * (float) i / (float) (FILTERS - 1);
	}
	x[0] = lead;
	v[0] = 0.f;
	float pull[FILTERS];
	for (int i = 1; i < FILTERS; i++) {
		pull[i] = (x[i - 1] + (rest[i] - rest[i - 1])) - x[i];
		if (i + 1 < FILTERS)
			pull[i] -= (x[i] + (rest[i + 1] - rest[i])) - x[i + 1];
	}
	for (int i = 1; i < FILTERS; i++) {
		v[i] += (w0 * w0 * pull[i] - drag * v[i]) * dt;
		x[i] += v[i] * dt;
		if (!(x[i] > -40.f && x[i] < 40.f)) { // never, but if it has run away it is put back
			x[i] = rest[i];
			v[i] = 0.f;
		}
	}

	// the filters, each at its weight's place
	if (--tick < 0) {
		tick = 7;
		for (int i = 0; i < FILTERS; i++)
			g[i] = std::tan(PI * clampf(C4 * std::pow(2.f, x[i] + shift), 16.f, std::min(18000.f, 0.45f * rate)) / rate);
	}
	const float q = 0.6f * std::pow(130.f, clampf(k.res, 0.f, 1.f));
	const float kk = 1.f / q;
	const float lift = k.kind == PEAKS ? kk * 0.5f * std::sqrt(q) : 1.f / (float) FILTERS;
	const float lv = clampf(k.level, 0.f, 1.f) * 2.f;
	const float gain = lv * lv;
	float l = 0.f, r = 0.f;
	for (int i = 0; i < FILTERS; i++) {
		const float v1 = (s1[i] + g[i] * (in - s2[i])) / (1.f + g[i] * (g[i] + kk));
		const float v2 = s2[i] + g[i] * v1;
		s1[i] = 2.f * v1 - s1[i];
		s2[i] = 2.f * v2 - s2[i];
		if (!std::isfinite(s1[i]) || !std::isfinite(s2[i]))
			s1[i] = s2[i] = 0.f;
		float y = (k.kind == PEAKS ? v1 : (k.kind == LOW ? v2 : in - kk * v1 - v2)) * lift * gain;
		y = 10.f * std::tanh(y * 0.1f);
		heard.out[i] = y;
		heard.pos[i] = clampf(x[i] + shift, -10.f, 10.f);
		heard.from[i] = clampf(x[i] - rest[i], -10.f, 10.f);
		level[i] += 0.0008f * (std::fabs(y) - level[i]);
		const float at = (PAN[i] + 1.f) * 0.25f * PI;
		l += y * std::cos(at) * 1.4142f;
		r += y * std::sin(at) * 1.4142f;
	}
	heard.l = 11.f * std::tanh(l / 11.f);
	heard.r = 11.f * std::tanh(r / 11.f);
}

} // namespace sweng
