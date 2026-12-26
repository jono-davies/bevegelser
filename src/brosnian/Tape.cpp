// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Tape.hpp"
#include <algorithm>
#include <cmath>

namespace brosnian {

int samplesOf(float seconds, float rate) {
	return std::max(1, (int) std::lround((double) seconds * rate));
}

void Tape::get(float r_) {
	rate = std::isfinite(r_) && r_ >= 1000.f ? r_ : 48000.f;
	capacity = samplesOf(LONGEST, rate);
	l.assign(capacity, 0.f);
	r.assign(capacity, 0.f);
	length = 0;
}

void Tape::remake(float to) {
	if (!(std::isfinite(to) && to >= 1000.f))
		to = 48000.f;
	if (to == rate && capacity)
		return;
	if (!length || !capacity) {
		get(to);
		return;
	}
	Tape made;
	made.get(to);
	const double ratio = (double) rate / to;
	const int n = std::max(1, std::min(made.capacity, (int) std::lround(length / ratio)));
	for (int i = 0; i < n; i++)
		read(std::min((double) i * ratio, (double) length - 1e-6), made.l[i], made.r[i]);
	made.length = n;
	l.swap(made.l);
	r.swap(made.r);
	capacity = made.capacity;
	length = n;
	rate = to;
}

void Tape::read(double pos, int round, float& outL, float& outR) const {
	if (round <= 0 || round > capacity) {
		outL = outR = 0.f;
		return;
	}
	int i1 = (int) std::floor(pos);
	const float f = (float) (pos - i1);
	i1 %= round;
	if (i1 < 0)
		i1 += round;
	if (f == 0.f) {
		outL = l[i1];
		outR = r[i1];
		return;
	}
	const int i0 = i1 ? i1 - 1 : round - 1, i2 = i1 + 1 < round ? i1 + 1 : 0, i3 = i2 + 1 < round ? i2 + 1 : 0;
	const float* side[2] = {l.data(), r.data()};
	float out[2];
	for (int c = 0; c < 2; c++) {
		const float a = side[c][i0], b = side[c][i1], d = side[c][i2], e = side[c][i3];
		const float c1 = 0.5f * (d - a), c2 = a - 2.5f * b + 2.f * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - d);
		out[c] = ((c3 * f + c2) * f + c1) * f + b;
	}
	outL = out[0];
	outR = out[1];
}

float Tape::held(float v) {
	const float size = std::fabs(v);
	if (!(size > HELD))
		return std::isfinite(v) ? v : 0.f;
	const float over = HELD + (MOST - HELD) * std::tanh((size - HELD) / (MOST - HELD));
	return v < 0.f ? -over : over;
}

void Tape::add(double pos, double step, float inL, float inR) {
	if (length <= 0)
		return;
	int i0 = (int) std::floor(pos);
	const float f = (float) (pos - i0);
	i0 %= length;
	if (i0 < 0)
		i0 += length;
	const int i1 = i0 + 1 < length ? i0 + 1 : 0;
	// slower than it was recorded, each sample is passed more than once: each pass adds its share
	const float share = (float) std::min(1.0, std::fabs(step));
	const float w0 = (1.f - f) * share, w1 = f * share;
	l[i0] = held(l[i0] + inL * w0);
	r[i0] = held(r[i0] + inR * w0);
	if (w1 > 0.f) {
		l[i1] = held(l[i1] + inL * w1);
		r[i1] = held(r[i1] + inR * w1);
	}
}

} // namespace brosnian
