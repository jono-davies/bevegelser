// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Parts.hpp"
#include "../wanian/Wanian.hpp"
#include <algorithm>
#include <cmath>

namespace eft {

static const double PI = 3.14159265358979323846;

// ---------------------------------------------------------------- the line

void Line::resize(int samples) {
	if (samples < 4 * GRAIN)
		samples = 4 * GRAIN;
	samples = ((samples + GRAIN - 1) / GRAIN) * GRAIN;
	size = samples;
	sound.assign((size_t) size, 0.f);
	marks.assign((size_t) (size / GRAIN), Mark());
	w = 0;
}

void Line::clear() {
	std::fill(sound.begin(), sound.end(), 0.f);
	std::fill(marks.begin(), marks.end(), Mark());
	w = 0;
}

void Line::write(float x, const Mark& m) {
	if (size <= 0)
		return;
	if (++w >= size)
		w = 0;
	sound[(size_t) w] = x;
	Mark& at = marks[(size_t) (w / GRAIN)];
	if (w % GRAIN == 0)
		at = m;
	else {
		// the note is the one that sounds
		if (m.gate & SOUNDING) {
			at.note = m.note;
			at.origin = m.origin;
			at.flat = m.flat;
		}
		at.gate |= m.gate;
	}
}

float Line::read(double delay) const {
	if (size <= 0)
		return 0.f;
	if (!(delay >= 2.0))
		delay = 2.0;
	else if (delay > (double) (size - 4))
		delay = (double) (size - 4);
	const double pos = (double) w - delay;
	const double whole = std::floor(pos);
	const float f = (float) (pos - whole);
	int i = (int) whole;
	if (i < 0)
		i += size;
	int a = i - 1, c = i + 1;
	if (a < 0)
		a += size;
	if (c >= size)
		c -= size;
	int d = c + 1;
	if (d >= size)
		d -= size;
	const float y0 = sound[(size_t) a], y1 = sound[(size_t) i], y2 = sound[(size_t) c], y3 = sound[(size_t) d];
	const float c1 = 0.5f * (y2 - y0);
	const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
	const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
	return ((c3 * f + c2) * f + c1) * f + y1;
}

const Mark& Line::mark(double delay) const {
	static const Mark none;
	if (size <= 0)
		return none;
	if (!(delay >= 0.0))
		delay = 0.0;
	else if (delay > (double) (size - 1))
		delay = (double) (size - 1);
	int i = w - (int) delay;
	if (i < 0)
		i += size;
	return marks[(size_t) (i / GRAIN)];
}

// ---------------------------------------------------------------- the chirp

void Chirp::clear() {
	for (int i = 0; i < ONES; i++)
		s[i] = 0.f;
	for (int i = 0; i < TWOS; i++)
		z1[i] = z2[i] = 0.0;
}

void Chirp::set(float to, float sampleRate) {
	if (!(sampleRate >= 1.f))
		sampleRate = 48000.f;
	if (!(to > -1.f))
		to = -1.f;
	else if (to > 1.f)
		to = 1.f;
	if (to == amount && sampleRate == rate)
		return;
	const int was = way;
	amount = to;
	rate = sampleRate;
	way = to > 0.f ? 1 : (to < 0.f ? -1 : 0);
	if (way != was)
		clear();
	const double sr = sampleRate;
	if (way > 0) {
		// one corner for all 64: under it the sound is late by 1 / (pi * corner) seconds a section
		const double from = std::min((double) CHIRP_FALL_FROM, 0.25 * sr);
		const double corner = from * std::pow((double) CHIRP_FALL_TO / from, (double) to);
		const double t = std::tan(PI * corner / sr);
		c = (float) (-(1.0 - t) / (1.0 + t));
	}
	else if (way < 0) {
		// The wait is to grow evenly from nothing at 0 Hz to its most at
		// `top`: a two-pole all-pass is late by one cycle's worth, spread about
		// its own frequency, so the sections are set closer together the higher
		// they are, and each is as wide as its neighbours are far.
		const double from = std::min((double) CHIRP_RISE_FROM, 0.42 * sr);
		const double top = from * std::pow(std::min((double) CHIRP_RISE_TO, from) / from, (double) -to);
		for (int i = 0; i < TWOS; i++) {
			const double x = ((double) i + 0.5) / (double) TWOS;
			const double f = top * std::sqrt(x);
			const double apart = top / (2.0 * (double) TWOS * std::sqrt(x));
			const double r = std::exp(-PI * 1.6 * apart / sr);
			a1[i] = -2.0 * r * std::cos(2.0 * PI * f / sr);
			a2[i] = r * r;
		}
	}
}

float Chirp::process(float x) {
	if (way > 0) {
		const float k = c;
		for (int i = 0; i < ONES; i++) {
			const float y = k * x + s[i];
			s[i] = x - k * y;
			x = y;
		}
		return x;
	}
	if (way < 0) {
		double v = x;
		for (int i = 0; i < TWOS; i++) {
			const double y = a2[i] * v + z1[i];
			z1[i] = a1[i] * (v - y) + z2[i];
			z2[i] = v - a2[i] * y;
			v = y;
		}
		return (float) v;
	}
	return x;
}

// ---------------------------------------------------------------- the turn

// Two chains of six one-pole all-passes whose phases stay a quarter turn
// apart from 0.0004 to 0.44 of the sample rate (19 Hz to 21 kHz at 48 kHz).
// The corners were found by a search of this project's own: from corners
// evenly spaced in log frequency, a descent on the worst error (the second
// chain's corners are the first's mirrored about the middle of the band).
// The first chain is a quarter turn behind the second to within 0.54 of a
// degree, which leaves the sideband that is not wanted 46 dB down.
static const float TURN_A[Turn::SECTIONS] = {-0.9989479175f, -0.9905863735f, -0.9523650277f, -0.7842965098f, -0.2429513361f, 0.5436968679f};
static const float TURN_B[Turn::SECTIONS] = {-0.9961131400f, -0.9786001522f, -0.8966479945f, -0.5748080395f, 0.1642236995f, 0.8520298964f};
static const float TURN_SIGN = -1.f;

void Turn::clear() {
	for (int i = 0; i < SECTIONS; i++)
		sa[i] = sb[i] = 0.f;
}

float Turn::process(float x, double turnsAStep) {
	float a = x, b = x;
	for (int i = 0; i < SECTIONS; i++) {
		float y = TURN_A[i] * a + sa[i];
		sa[i] = a - TURN_A[i] * y;
		a = y;
		y = TURN_B[i] * b + sb[i];
		sb[i] = b - TURN_B[i] * y;
		b = y;
	}
	angle += turnsAStep;
	angle -= std::floor(angle);
	const double w = 2.0 * PI * angle;
	return b * (float) std::cos(w) + TURN_SIGN * a * (float) std::sin(w);
}

// ---------------------------------------------------------------- the supply

void Supply::process(float left, float right, float sag, float recover, float sampleRate) {
	if (!(sampleRate >= 1.f))
		sampleRate = 48000.f;
	if (sampleRate != setRate) {
		setRate = sampleRate;
		const double sr = sampleRate;
		up = 1.0 - std::exp(-1.0 / (0.005 * sr));
		down = 1.0 - std::exp(-1.0 / (0.15 * sr));
		fall = 1.0 - std::exp(-1.0 / ((double) wanian::FALL_SECONDS * sr));
		slew = 1.0 - std::exp(-1.0 / (0.004 * sr));
		setRecover = -1.f;
	}
	recover = recover > 0.f ? (recover < 1.f ? recover : 1.f) : 0.f;
	if (recover != setRecover) {
		setRecover = recover;
		fill = 1.0 - std::exp(-1.0 / ((double) wanian::recoverSeconds(recover) * (double) sampleRate));
	}
	float peak = std::max(std::fabs(left), std::fabs(right)) / 5.f;
	if (!(peak >= 0.f))
		peak = 0.f;
	else if (peak > 100.f)
		peak = 100.f;
	loud += (peak > loud ? up : down) * (peak - loud);
	if (!(loud >= 1e-9))
		loud = 0.0;
	const double want = wanian::asked((float) loud, sag, false);
	drawn += (want > drawn ? fall : fill) * (want - drawn);
	if (!(drawn > 0.0))
		drawn = 0.0;
	else if (drawn > 1.0)
		drawn = 1.0;
	if (want < 1e-6 && drawn < 1e-6)
		drawn = 0.0; // full is exactly full
	felt += (drawn - felt) * slew;
	if (!(felt >= 1e-6))
		felt = 0.0;
	else if (felt > 1.0)
		felt = 1.0;
}

} // namespace eft
